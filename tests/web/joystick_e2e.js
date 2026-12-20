// the two finger joystick overlay (web/joystick.js) end to end, with real touch events, in a
// chrome started with --remote-debugging-port (not part of ctest):
//   python3 tools/serve.py 8911 build/web/dist &
//   node tests/web/joystick_e2e.js http://127.0.0.1:8911 [http://127.0.0.1:9333] [OUT_DIR]
// (E2E_DPR=1 for a plain density screen, 2 by default). it opens its own tab and checks the
// overlay shows for a two finger drag, centred where the drag started, the dead zone as big as
// the classifier's, the direction being sent lit; on as soon as two fingers land, a quick lift of
// them is space; gone on release; a fourth finger changes nothing; and that a touch landing on it still reaches the canvas
'use strict';
if (process.argv.includes('--help') || process.argv.includes('-h')) {
  console.log(`usage: node tests/web/joystick_e2e.js BASE_URL [CDP_URL] [OUT_DIR]
the two finger joystick overlay end to end in a chrome with --remote-debugging-port. not in ctest.
cdp default http://127.0.0.1:9333, out default a new temp folder.

  -h, --help  this text

environment:
  E2E_DPR       screen density (default 2)
  E2E_W, E2E_H  screen size (default 1024, 768)

example:
  python3 tools/serve.py 8911 build/web/dist &
  node tests/web/joystick_e2e.js http://127.0.0.1:8911`);
  process.exit(0);
}
const assert = require('assert');
const fs = require('fs');
const path = require('path');

const BASE = process.argv[2];
const CDP = process.argv[3] || 'http://127.0.0.1:9333';
const OUT = process.argv[4] || require('./tmpdirs').mkTemp('joystick-e2e-');
const DPR = +(process.env.E2E_DPR || 2);
// the page size; E2E_W=951 E2E_H=669 E2E_DPR=3 is the duo, 912 420 3 the air
const W = +(process.env.E2E_W || 1024), H = +(process.env.E2E_H || 768);
if (!BASE) {
  console.error('usage: node joystick_e2e.js BASE_URL [CDP_URL] [OUT_DIR]');
  process.exit(2);
}
const URL_ = BASE + '/?nosw&game=rikn';
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const log = (...a) => console.log('[e2e]', ...a);

let ws, seq = 0;
const waiting = new Map();
// every step has its time (E2E_STEP_MS, 60 s by default): a page that stops answering (a frozen main thread, no
// frame for a screenshot) fails the run with the step's name instead of holding it for ever
const STEP_MS = +(process.env.E2E_STEP_MS || 60000);
function send(method, params = {}) {
  const id = ++seq;
  ws.send(JSON.stringify({ id, method, params }));
  return new Promise((res, rej) => {
    const timer = setTimeout(() => {
      waiting.delete(id);
      rej(new Error(`${method}: no answer in ${STEP_MS} ms` + (params.expression ? ' (' + params.expression.slice(0, 80) + ')' : '')));
    }, STEP_MS);
    waiting.set(id, { res: (v) => { clearTimeout(timer); res(v); }, rej: (e) => { clearTimeout(timer); rej(e); }, method });
  });
}
async function ev(expr) {
  const r = await send('Runtime.evaluate', { expression: expr, awaitPromise: true, returnByValue: true });
  if (r.exceptionDetails) throw new Error(expr.slice(0, 80) + ': ' + JSON.stringify(r.exceptionDetails).slice(0, 400));
  return r.result.value;
}
async function until(expr, ms, what) {
  const t0 = Date.now();
  for (;;) {
    let v = null;
    try { v = await ev(expr); } catch (e) {}
    if (v) return v;
    if (Date.now() - t0 > ms) throw new Error('timed out: ' + (what || expr));
    await sleep(30);
  }
}
async function shot(name) {
  const d = (await send('Page.captureScreenshot', { format: 'png' })).data;
  const f = path.join(OUT, name + '.png');
  fs.writeFileSync(f, Buffer.from(d, 'base64'));
  return f;
}

// fingers: [{id, x, y}], the ones down now (css pixels)
const pts = (fs) => fs.map((f) => ({ x: f.x, y: f.y, id: f.id, radiusX: 5, radiusY: 5, force: 1 }));
const touch = (type, fs) => send('Input.dispatchTouchEvent', { type, touchPoints: pts(fs) });
// all the fingers move by dx, dy over ms, one step a frame
async function drag(fs, dx, dy, ms) {
  const n = Math.max(1, Math.round(ms / 16)), from = fs.map((f) => ({ x: f.x, y: f.y }));
  for (let i = 1; i <= n; i++) {
    fs.forEach((f, j) => { f.x = from[j].x + dx * i / n; f.y = from[j].y + dy * i / n; });
    await touch('touchMove', fs);
    await sleep(16);
  }
}
const shown = "(() => { const e = document.getElementById('joystick'); return !!e && e.style.display !== 'none'; })()";
const hidden = "(() => { const e = document.getElementById('joystick'); return !e || e.style.display === 'none'; })()";
// every call the engine made since the last reset: [on, keys]
const calls = () => ev('window.__joy.splice(0)');

(async () => {
  const tab = await (await fetch(CDP + '/json/new?about:blank', { method: 'PUT' })).json();
  ws = new WebSocket(tab.webSocketDebuggerUrl);
  await new Promise((r, j) => { ws.onopen = r; ws.onerror = j; });
  const consoleLines = [];
  ws.onmessage = (m) => {
    const d = JSON.parse(m.data);
    if (d.id && waiting.has(d.id)) {
      const w = waiting.get(d.id);
      waiting.delete(d.id);
      d.error ? w.rej(new Error(w.method + ': ' + d.error.message)) : w.res(d.result);
    } else if (d.method === 'Runtime.consoleAPICalled') consoleLines.push(d.params.args.map((a) => a.value).join(' '));
  };
  try {
    await send('Page.enable');
    await send('Runtime.enable');
    await send('Emulation.setDeviceMetricsOverride', { width: W, height: H, deviceScaleFactor: DPR, mobile: false });
    await send('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 10 });
    if (process.env.E2E_ALIASING) await send('Page.addScriptToEvaluateOnNewDocument', { source: `localStorage.setItem('bloomooSettings', JSON.stringify({ aliasing: ${+process.env.E2E_ALIASING} }))` });
    await send('Page.navigate', { url: URL_ });
    await sleep(300);
    await until("typeof Module !== 'undefined' && Module.gameMs > 4000 && !!Module.joystick && !!Module.picture", 90000, 'game running');
    // a touch screen and no settings: fit, the largest the shape allows, centred (video.cpp pictureRect)
    {
      const pw = Math.round(W * DPR), ph = Math.round(H * DPR), k = Math.min(pw / 800, ph / 600);
      const dw = Math.round(800 * k), dh = Math.round(600 * k);
      assert.deepStrictEqual(await ev('Module.picture'), [Math.floor((pw - dw) / 2), Math.floor((ph - dh) / 2), dw, dh, pw, ph], 'touch: fit by default');
    }
    // record what the engine tells the page, and the touches the canvas gets
    await ev(`(() => {
      window.__joy = [];
      const f = Module.joystick;
      Module.joystick = function (on, ox, oy, x, y, keys, dead, gw) { window.__joy.push([on, keys]); window.__gw = gw; window.__dead = dead; return f.apply(this, arguments); };
      window.__canvasTouches = 0;
      Module.canvas.addEventListener('touchstart', () => window.__canvasTouches++);
      return 1;
    })()`);
    await sleep(500);

    // 1. a two finger tap: the overlay at once, space, nothing left of it
    await ev('self.__keys = []; Module.gestureKey = (k, d) => { if (k) __keys.push([k, d]); }; 1');
    let fs = [{ id: 1, x: 400, y: 400 }];
    await touch('touchStart', fs);
    await sleep(30);
    fs.push({ id: 2, x: 500, y: 400 });
    await touch('touchStart', fs);
    await until(shown, 200, 'on as the second finger lands');
    await sleep(40);
    await touch('touchEnd', []);
    await sleep(400);
    assert.ok(!(await calls()).at(-1)[0], 'off again');
    assert.ok(await ev(hidden));
    // the first finger's click on landing comes first and stays (the owner's choice)
    assert.deepStrictEqual(await ev('__keys.filter((k) => k[0])'), [[0x39, 1], [0x39, 0]], 'space, nothing else');
    log('two finger tap: overlay at once, space');

    // 2. a pinch out: no key, fullscreen asked for once it lifts, the overlay gone with the fingers
    fs = [{ id: 1, x: 450, y: 400 }, { id: 2, x: 550, y: 400 }];
    await touch('touchStart', fs.slice(0, 1));
    await touch('touchStart', fs);
    for (let i = 1; i <= 10; i++) {
      fs[0].x = 450 - 8 * i;
      fs[1].x = 550 + 8 * i;
      await touch('touchMove', fs);
      await sleep(16);
    }
    await touch('touchEnd', []);
    await sleep(300);
    assert.ok((await calls()).every((c) => !c[0] || c[1] === 0), 'no key from a pinch');
    assert.ok(await ev(hidden));
    log('pinch: no keys');

    // 3. a two finger drag to the right: shown, right lit, centred on where it started
    // off the game pixel grid on purpose, so the base has to come from the touches themselves
    const mx = Math.round(W / 2) - 7, my = Math.round(H / 2) + 3;
    fs = [{ id: 1, x: mx - 50, y: my - 4 }, { id: 2, x: mx + 50, y: my + 4 }];
    await touch('touchStart', fs.slice(0, 1));
    await sleep(20);
    await touch('touchStart', fs);
    await sleep(40);
    await drag(fs, 120, 0, 250);
    await until(shown, 1000, 'overlay shown');
    await until("document.getElementById('joystick').dataset.keys === '2'", 1000, 'right lit');
    const geo = await ev(`(() => {
      const e = document.getElementById('joystick'), r = e.getBoundingClientRect(), b = Module.canvas.getBoundingClientRect();
      const p = Module.picture, cs = getComputedStyle(e);
      return { r: [r.left, r.top, r.width, r.height], k: p[2] / window.__gw * b.width / p[4], dead: window.__dead,
               pe: cs.pointerEvents, op: +cs.opacity, z: cs.zIndex,
               bufW: e.width, top: document.elementFromPoint(r.left + r.width / 2, r.top + r.height / 2) === Module.canvas };
    })()`);
    log('overlay', JSON.stringify(geo));
    // exactly on the midpoint the two fingers had when the second one landed
    const cx = geo.r[0] + geo.r[2] / 2, cy = geo.r[1] + geo.r[3] / 2;
    assert.ok(Math.abs(cx - mx) <= 0.5 && Math.abs(cy - my) <= 0.5, 'centred where the fingers landed: ' + cx + ',' + cy + ' vs ' + mx + ',' + my);
    // the base is three dead zones each way, the dead zone as the classifier has it (24)
    assert.ok(Math.abs(geo.r[2] - Math.ceil(6 * geo.dead * geo.k)) <= 1, 'dead zone at the classifier\'s size: ' + geo.r[2] + ' vs ' + 6 * geo.dead * geo.k);
    assert.strictEqual(geo.bufW, Math.round(Math.ceil(6 * geo.dead * geo.k) * DPR), 'drawn at the device pixel ratio');
    assert.strictEqual(geo.pe, 'none');
    // no background: the corner is empty; the drawn parts are see-through
    const px = await ev(`(() => { const e = document.getElementById('joystick'), d = e.getContext('2d'), c = e.width / 2;
      return [d.getImageData(1, 1, 1, 1).data[3], d.getImageData(c, c, 1, 1).data[3]]; })()`);
    assert.ok(px[0] === 0, 'no background behind the buttons');
    assert.ok(px[1] >= 70 && px[1] <= 110, 'semi transparent fill: ' + px[1]);
    assert.ok(geo.top, 'the canvas is what is under the overlay');
    // the dead zone circle ends at its radius: sampled along the up left diagonal (no arrow,
    // no knob there) just inside and just outside it
    const ring = await ev(`(() => {
      const e = document.getElementById('joystick'), d = e.getContext('2d'), c = e.width / 2;
      const rad = ${geo.dead * geo.k * DPR}, at = (f) => { const o = Math.round(c - rad * f / Math.SQRT2); return d.getImageData(o, o, 1, 1).data[0]; };
      return [at(0.9), at(1.1)];
    })()`);
    log('dead zone inside / outside:', JSON.stringify(ring));
    assert.ok(ring[0] > 20 && ring[1] < 5, 'dead zone drawn at the classifier\'s radius');
    await shot('1-right');

    // 4. and down as well: both lit
    await drag(fs, 0, 100, 200);
    await until("document.getElementById('joystick').dataset.keys === '10'", 1000, 'right and down lit');
    const shotPath = await shot('2-right-down');
    log('right + down lit, screenshot', shotPath);

    // 5. a stray third finger long after, on the overlay: the joystick goes on, the canvas
    // gets the touch
    const before = await ev('window.__canvasTouches');
    const third = { id: 3, x: cx + 20, y: cy - 20 };
    fs.push(third);
    await sleep(300);
    await touch('touchStart', fs);
    await sleep(100);
    assert.strictEqual(await ev('window.__canvasTouches'), before + 1, 'a touch on the overlay reaches the canvas');
    assert.ok(await ev(shown), 'a stray third finger leaves it running');

    // 6. a fourth and fifth finger: not there
    const keysBefore = await ev("document.getElementById('joystick').dataset.keys");
    await ev('__keys.length = 0, 1');
    fs.push({ id: 4, x: 200, y: 200 });
    await touch('touchStart', fs);
    fs.push({ id: 5, x: 260, y: 200 });
    await touch('touchStart', fs);
    await sleep(200);
    await touch('touchEnd', [fs[4]]);
    await touch('touchEnd', [fs[3]]);
    await sleep(100);
    assert.ok(await ev(shown), 'still on after a fourth and fifth');
    assert.strictEqual(await ev("document.getElementById('joystick').dataset.keys"), keysBefore);
    assert.deepStrictEqual(await ev('__keys'), [], 'nothing came of them');
    await touch('touchEnd', []);
    await sleep(300);
    log('fourth and fifth finger ignored');
    await calls();

    // 7. a drag up, one finger lifted: still shown, the knob where it was, up still lit; the
    // finger left steers on; gone only when the last one is up
    fs = [{ id: 1, x: Math.round(W * 0.55), y: Math.round(H * 0.6) }, { id: 2, x: Math.round(W * 0.55) + 80, y: Math.round(H * 0.6) }];
    await touch('touchStart', fs.slice(0, 1));
    await touch('touchStart', fs);
    await sleep(40);
    await drag(fs, 0, -Math.round(H * 0.2), 250);
    await until("document.getElementById('joystick').dataset.keys === '4'", 1000, 'up lit');
    const knob = "(() => { const e = document.getElementById('joystick'); return e.getContext('2d').getImageData(0, 0, e.width, e.height).data.join(','); })()";
    const knobBefore = await ev(knob);
    // cdp lifts the fingers a touchEnd names; the others stay down
    await touch('touchEnd', [fs[0]]);
    await sleep(150);
    assert.ok(await ev(shown), 'still shown with one finger left');
    assert.strictEqual(await ev("document.getElementById('joystick').dataset.keys"), '4', 'up still held');
    await touch('touchMove', [fs[1]]);
    await sleep(100);
    assert.strictEqual(await ev(knob), knobBefore, 'the knob does not jump when a finger lifts');
    await drag([fs[1]], 0, Math.round(H * 0.35), 300);  // back down past the start: down lit
    await until("document.getElementById('joystick').dataset.keys === '8'", 1000, 'down lit with one finger');
    // one finger driving: a quick tap of a second finger is space, press and release, and nothing
    // else: the joystick stays, the keys as they were, the knob where it was, no click
    await ev('__keys.length = 0, 1');
    const heldKeys = await ev("document.getElementById('joystick').dataset.keys");
    const knobTap = await ev(knob);
    const other = { id: 3, x: Math.round(W * 0.15), y: Math.round(H * 0.3) };
    for (let n = 1; n <= 2; n++) {
      await ev('__keys.length = 0, 1');
      await touch('touchStart', [fs[1], other]);
      assert.ok(await ev(shown), 'still shown as the second finger lands');
      assert.strictEqual(await ev(knob), knobTap, 'no nudge as it lands');
      await touch('touchEnd', [other]);
      await until('__keys.length === 2', 1000, 'space pressed and released, tap ' + n);
      assert.deepStrictEqual(await ev('__keys.filter((k) => k[0])'), [[0x39, 1], [0x39, 0]], 'space, nothing else');
      assert.ok(await ev(shown), 'still a joystick after the tap');
      assert.strictEqual(await ev("document.getElementById('joystick').dataset.keys"), heldKeys, 'the keys as they were');
      assert.strictEqual(await ev(knob), knobTap, 'the knob where it was');
    }
    await touch('touchEnd', []);
    await until(hidden, 200, 'hidden when the last finger is up');
    const seen = await calls();
    log('engine calls for the up drag:', JSON.stringify(seen));
    assert.ok(seen.some((c) => c[0] && c[1] === 4) && seen.some((c) => c[0] && c[1] === 8) && !seen[seen.length - 1][0]);
    assert.ok(seen.every((c) => !c[0] || c[1] === 0 || c[1] === 4 || c[1] === 8), 'only up or down was ever lit');
    // a third finger far away, right after the two: space, not a three finger touch
    {
      const gs = [{ id: 1, x: 300, y: 300 }, { id: 2, x: 380, y: 300 }];
      await ev('__keys.length = 0, 1');
      await touch('touchStart', gs.slice(0, 1));
      await touch('touchStart', gs);
      const far = { id: 3, x: W - 40, y: H - 40 };
      await touch('touchStart', [...gs, far]);
      await until('__keys.length === 1', 300, 'far third: space at once');
      assert.ok(await ev(shown), 'the joystick goes on');
      await touch('touchEnd', [far]);
      await touch('touchEnd', []);
      await until(hidden, 300, 'off');
      await sleep(100);
    }
    // the owner's steps, with either finger lifted
    await ev('self.__diag = 0; const sd = Module.showDiag; Module.showDiag = (o, d) => { __diag++; return sd(o, d); }; 1');
    const keys = "document.getElementById('joystick').dataset.keys";
    const spaceTap = async (held, what) => {
      const before = await ev(knob), lit = await ev(keys);
      await ev('__keys.length = 0, 1');
      const f = { id: 3 + (spaceTap.n = (spaceTap.n || 0) + 1) % 2, x: held[0].x + 40, y: held[0].y + 100 };
      await touch('touchStart', [...held, f]);
      await sleep(60);
      await touch('touchEnd', [f]);
      await until('__keys.length === 2', 1000, 'space by ' + what);
      assert.deepStrictEqual(await ev('__keys'), [[0x39, 1], [0x39, 0]], 'only space, by ' + what);
      assert.ok(await ev(shown), 'still shown after ' + what);
      assert.strictEqual(await ev(keys), lit, 'the keys after ' + what);
      assert.strictEqual(await ev(knob), before, 'no recentre, no nudge: ' + what);
    };
    for (const lift of [0, 1]) {
      const gs = [{ id: 1, x: Math.round(W * 0.55), y: Math.round(H * 0.6) }, { id: 2, x: Math.round(W * 0.55) + 80, y: Math.round(H * 0.6) }];
      await touch('touchStart', gs.slice(0, 1));
      await touch('touchStart', gs);
      // 1. held still: the joystick
      await until(shown, 200, 'two fingers are the joystick at once');
      await sleep(250);  // past the moment a third would make it a three finger touch
      assert.strictEqual(await ev(keys), '0');
      // 2. a third finger's taps
      await spaceTap(gs, 'a third finger');
      await spaceTap(gs, 'a third finger again');
      await sleep(40);
      await drag(gs, 0, -Math.round(H * 0.2), 200);
      await until(keys + " === '4'", 1000, 'it works after the taps');
      await spaceTap(gs, 'a third finger on a pushed stick');
      // 3. either one lifts: the other drives
      const kept = gs[1 - lift];
      await touch('touchEnd', [gs[lift]]);
      await sleep(100);
      assert.ok(await ev(shown), 'shown with one finger, finger ' + lift + ' lifted');
      assert.strictEqual(await ev(keys), '4');
      // 4. a second finger's taps
      await spaceTap([kept], 'a second finger');
      await spaceTap([kept], 'a second finger again');
      await drag([kept], 0, Math.round(H * 0.35), 200);
      await until(keys + " === '8'", 1000, 'the finger left drives, finger ' + lift + ' lifted');
      // 5. a second finger that stays: no space, and it stays the joystick
      await ev('__keys.length = 0, 1');
      const stays = { id: 5, x: kept.x + 40, y: kept.y + 100 };
      await touch('touchStart', [kept, stays]);
      await sleep(800);
      assert.ok(await ev(shown), 'a second finger held');
      await touch('touchEnd', [stays]);
      await sleep(100);
      assert.deepStrictEqual(await ev('__keys'), [], 'no space from a held one, no click');
      assert.ok(await ev(shown), 'still shown');
      await spaceTap([kept], 'a second finger after that');
      // far away: space from the moment it lands until it lifts, and it steers nothing
      const far = { id: 6, x: kept.x > W / 2 ? 40 : W - 40, y: kept.y > H / 2 ? 40 : H - 40 };
      const before = await ev(knob);
      await ev('__keys.length = 0, 1');
      await touch('touchStart', [kept, far]);
      await until('__keys.length === 1', 300, 'space as it lands');
      await sleep(700);
      assert.deepStrictEqual(await ev('__keys'), [[0x39, 1]], 'held while it is down');
      assert.strictEqual(await ev(knob), before, 'it steers nothing');
      await touch('touchEnd', [far]);
      await until('__keys.length === 2', 500, 'up as it lifts');
      assert.ok(await ev(shown));
      await touch('touchEnd', []);
      await until(hidden, 300, 'over when the last finger is up');
      await sleep(100);
    }
    assert.strictEqual(await ev('__diag'), 0, 'no debug overlay came of any of it');
    // the touch screen's keys: none in a mouse scene
    assert.equal(await ev("document.querySelectorAll('.keyctl').length"), 0, 'none in a mouse scene');
    // a keyboard scene with ?touchkeys: stick, space, digits, each to the game as a key, together
    const box = (sel) => ev(`(() => { const b = document.querySelector(${JSON.stringify(sel)}).getBoundingClientRect(); return [b.left + b.width / 2, b.top + b.height / 2, b.width]; })()`);
    const shownKeys = `[...document.querySelectorAll('.keyctl')].filter((c) => c.style.display !== 'none').map((c) => c.id === 'keystick' ? 'stick' : c.dataset.key).sort().join(' ')`;
    const loadScene = async (q, want) => {
      await send('Page.navigate', { url: BASE + '/?nosw&' + q + '&touchkeys' });
      await sleep(500);
      await until(`typeof Module !== 'undefined' && Module.gameMs > 2000 && ${shownKeys} === ${JSON.stringify(want)}`, 60000, q + ': ' + want);
      await ev('self.__keys = []; self.__sent = []; Module._bk = Module._bloomoo_key; Module._bloomoo_key = (k, d, s) => { __keys.push([k, d]); __sent.push([k, d, s]); Module._bk(k, d, s); }; 1');
    };
    // wegorze: the stick and space, no digits
    await loadScene('game=rikn&scene=WEGORZE', 'space stick');
    await shot('keys');
    const margins = `(() => { const r = (q) => document.querySelector(q).getBoundingClientRect(), ins = Module.safeInsets, W = Module.viewW, H = Module.viewH, st = r('#keystick'), sp = r('.keyctl[data-key=space]');
      return { stickRight: W - st.right, spaceLeft: sp.left, stickBottom: H - ins[3] - st.bottom, stickY: (st.top + st.bottom) / 2, spaceY: (sp.top + sp.bottom) / 2 }; })()`;
    const mg = await ev(margins);
    log('margins', JSON.stringify(mg));
    assert.ok(mg.stickRight > 0 && mg.stickRight === mg.spaceLeft, 'one mirrored margin: ' + JSON.stringify(mg));
    assert.strictEqual(mg.stickY + 2, mg.spaceY, 'space 2 below the stick');
    assert.strictEqual(mg.stickBottom, 12, 'the bottom margin');
    // what is drawn, not the boxes: the middle of each canvas's ink on the page, with a bottom inset and as a
    // home screen app
    const inkY = (q) => `(() => { const c = document.querySelector(${JSON.stringify(q)}), d = c.getContext('2d').getImageData(0, 0, c.width, c.height).data, b = c.getBoundingClientRect(), k = c.width / b.width; let t = 1e9, u = -1;
      for (let y = 0; y < c.height; y++) for (let x = 0; x < c.width; x++) if (d[(y * c.width + x) * 4 + 3] > 0) { t = Math.min(t, y); u = Math.max(u, y); }
      return b.top + (t + u + 1) / 2 / k; })()`;
    const drawnLevel = async (what) => {
      const a = await ev(inkY('#keystick')), b = await ev(inkY('.keyctl[data-key=space]'));
      log('drawn middles', what, a, b);
      assert.ok(Math.abs(a + 2 - b) <= 1, 'space 2 below the stick, ' + what + ': ' + a + ' ' + b);
    };
    await drawnLevel('plain');
    await ev(`(() => { const st = document.createElement('style'); st.textContent = '#safearea{padding:0 40px 34px 40px !important}'; document.head.appendChild(st); })(), 1`);
    await sleep(300);
    assert.strictEqual(await ev('Module.safeInsets[3]'), 34);
    await drawnLevel('a bottom inset of 34');
    const appScript = await send('Page.addScriptToEvaluateOnNewDocument', { source: "Object.defineProperty(navigator, 'standalone', { value: true })" });
    await loadScene('game=rikn&scene=WEGORZE', 'space stick');
    assert.ok(await ev("document.documentElement.hasAttribute('data-app')"));
    await drawnLevel('as a home screen app');
    await ev(`(() => { const st = document.createElement('style'); st.textContent = '#safearea{padding:47px 0 34px 0 !important}'; document.head.appendChild(st); })(), 1`);
    await sleep(300);
    await drawnLevel('as a home screen app with its insets');
    log('app view', JSON.stringify(await ev('[Module.viewH, innerHeight, Module.safeInsets]')));
    await send('Page.removeScriptToEvaluateOnNewDocument', { identifier: appScript.identifier });
    await loadScene('game=rikn&scene=WEGORZE', 'space stick');
    // all four arrows on the stick, at any screen density: ink in each of the four sides
    const sides = await ev(`(() => { const c = document.querySelector('#keystick'), q = c.getContext('2d'), w = c.width, at = (x, y) => q.getImageData(x, y, 1, 1).data[3] > 0;
      return [at(Math.round(w * 0.1), w >> 1), at(Math.round(w * 0.9), w >> 1), at(w >> 1, Math.round(w * 0.1)), at(w >> 1, Math.round(w * 0.9)), at(w >> 1, w >> 1)]; })()`);
    assert.deepStrictEqual(sides, [true, true, true, true, true], 'left right up down and the knob, in their places');
    // two fingers: one joystick, the fixed one back after
    const stickShown = "getComputedStyle(document.querySelector('#keystick')).display !== 'none'";
    await touch('touchStart', [{ id: 1, x: W / 2 - 30, y: H / 2 }]);
    await touch('touchStart', [{ id: 1, x: W / 2 - 30, y: H / 2 }, { id: 2, x: W / 2 + 30, y: H / 2 }]);
    await until(shown, 300, 'two fingers');
    await until(`!(${stickShown})`, 300, 'only that one joystick while two fingers drive it');
    for (let i = 1; i <= 5; i++) {
      await touch('touchMove', [{ id: 1, x: W / 2 - 30 + i * 20, y: H / 2 }, { id: 2, x: W / 2 + 30 + i * 20, y: H / 2 }]);
      await sleep(30);
    }
    await touch('touchEnd', []);
    await until(stickShown, 500, 'the fixed one back');
    await sleep(100);
    const [sx, sy, sw] = await box('#keystick');
    // space first, then the letters as on a keyboard, whatever order the scene names them in
    const order = await ev(`(() => { Module.keyControls(1, 1, '', 'XZ'); const at = (k) => document.querySelector('.keyctl[data-key="' + k + '"]').getBoundingClientRect().left; Module.measure(); const r = [at('space'), at('Z'), at('X')]; Module.keyControls(1, 1, '', ''); return r; })()`);
    assert.ok(order[0] < order[1] && order[1] < order[2], 'space, z, x: ' + order);
    const [bpx, bpy] = await box('.keyctl[data-key=space]');
    // a press is one direction, the side it landed on, even on the diagonal; a drag can be two
    const keyOf = "document.querySelector('#keystick').dataset.keys";
    await touch('touchStart', [{ id: 1, x: sx + sw * 0.3, y: sy - sw * 0.28 }]);
    await sleep(150);
    assert.deepStrictEqual(await ev('__keys'), [[0xcd, 1]], 'a press near the diagonal: right only');
    assert.strictEqual(await ev(keyOf), '2');
    await touch('touchMove', [{ id: 1, x: sx + sw * 0.3, y: sy - sw * 0.34 }]);
    await until(`${keyOf} === '6'`, 500, 'dragged: right and up');
    assert.deepStrictEqual(await ev('__keys'), [[0xcd, 1], [0xc8, 1]], 'the diagonal after a drag');
    await touch('touchEnd', []);
    await sleep(100);
    assert.strictEqual(await ev(keyOf), '0', 'let go');
    // a press in the middle sends nothing
    await ev('__keys.length = 0, 1');
    await touch('touchStart', [{ id: 1, x: sx, y: sy }]);
    await sleep(100);
    assert.deepStrictEqual(await ev('__keys'), [], 'the middle sends nothing');
    await touch('touchEnd', []);
    await sleep(100);
    await ev('__keys.length = 0, 1');
    await touch('touchStart', [{ id: 1, x: sx + sw * 0.4, y: sy }]);
    await until(`${keyOf} === '2'`, 500, 'one finger: right');
    await touch('touchStart', [{ id: 1, x: sx + sw * 0.4, y: sy }, { id: 2, x: bpx, y: bpy }]);
    await sleep(100);
    assert.deepStrictEqual(await ev('__keys'), [[0xcd, 1], [0x39, 1]], 'right and space held together');
    assert.ok(await ev(hidden), 'no two finger joystick from them');
    await touch('touchEnd', []);
    await sleep(100);
    assert.deepStrictEqual((await ev('__keys')).slice(2).sort(), [[0x39, 0], [0xcd, 0]].sort(), 'all let go');
    // a tick on press and on lift of each control, for a finger only, none for moving around
    await ev(`self.__keysBefore = __keys.slice(); self.__ticks = 0; self.__vib = []; navigator.vibrate = (v) => { __vib.push(v); return true; };
      self.__haptic = Module.haptic; Module.haptic = () => { __ticks++; __haptic(); }; 1`);
    const ticks = () => ev('__ticks');
    await touch('touchStart', [{ id: 1, x: bpx, y: bpy }]);
    await until('__ticks === 1', 300, 'a tick on pressing space');
    await touch('touchEnd', []);
    await until('__ticks === 2', 300, 'a tick on lifting off space');
    await touch('touchStart', [{ id: 1, x: sx + sw * 0.4, y: sy }]);
    await until('__ticks === 3', 300, 'a tick on pressing the stick');
    await touch('touchMove', [{ id: 1, x: sx, y: sy + sw * 0.4 }]);
    await touch('touchMove', [{ id: 1, x: sx - sw * 0.4, y: sy }]);
    await sleep(100);
    assert.strictEqual(await ticks(), 3, 'none for a direction change');
    await touch('touchEnd', []);
    await until('__ticks === 4', 300, 'a tick on lifting off the stick');
    assert.deepStrictEqual(await ev('__vib'), [5, 5, 5, 5], 'the shortest vibration, each time');
    await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x: bpx, y: bpy });
    await send('Input.dispatchMouseEvent', { type: 'mousePressed', x: bpx, y: bpy, button: 'left', clickCount: 1 });
    await send('Input.dispatchMouseEvent', { type: 'mouseReleased', x: bpx, y: bpy, button: 'left', clickCount: 1 });
    await sleep(100);
    assert.strictEqual(await ticks(), 4, 'nothing for a mouse');
    await touch('touchStart', [{ id: 1, x: W / 2, y: H / 2 }]);
    await sleep(30);
    await touch('touchStart', [{ id: 1, x: W / 2, y: H / 2 }, { id: 2, x: W / 2 + 100, y: H / 2 }]);
    await until('__ticks === 5', 500, 'a tick as the two finger joystick comes on');
    await sleep(60);
    await touch('touchEnd', []);
    await until('__ticks === 6', 500, 'a tick as it goes');
    await sleep(200);
    assert.strictEqual(await ticks(), 6, 'one each');
    await ev('Module.haptic = __haptic, __keys = __keysBefore, 1');
    // a finger elsewhere stays the mouse, two on the picture are still the joystick
    await touch('touchStart', [{ id: 1, x: W / 2, y: H / 2 }]);
    await sleep(60);
    await touch('touchEnd', []);
    await sleep(100);
    assert.strictEqual((await ev('__keys')).length, 4, 'no key from a finger elsewhere');
    await touch('touchStart', [{ id: 1, x: W / 2 - 30, y: H / 2 }]);
    await touch('touchStart', [{ id: 1, x: W / 2 - 30, y: H / 2 }, { id: 2, x: W / 2 + 30, y: H / 2 }]);
    await until(shown, 300, 'two fingers still work');
    await touch('touchEnd', []);
    // labirynty: the stick and 1 2 3, no 4 and no space; a digit with the stick
    await loadScene('game=rikwa&scene=LABIRYNTY', '1 2 3 stick');
    const dg = await ev(`(() => { const b = document.querySelector('.keyctl[data-key="1"]').getBoundingClientRect(), st = document.querySelector('#keystick').getBoundingClientRect(); return [b.left, Module.viewW - st.right, b.top - Module.safeInsets[1]]; })()`);
    assert.strictEqual(dg[0], dg[1], 'the digits start at the same margin');
    assert.strictEqual(dg[2], 12, 'the top margin');
    const [lx, ly, lw] = await box('#keystick');
    const [nx, ny] = await box('.keyctl[data-key="2"]');
    await touch('touchStart', [{ id: 1, x: lx + lw * 0.4, y: ly }]);
    await touch('touchStart', [{ id: 1, x: lx + lw * 0.4, y: ly }, { id: 3, x: nx, y: ny }]);
    await sleep(100);
    assert.deepStrictEqual(await ev('__keys'), [[0xcd, 1], [3, 1]], 'right and 2 held together');
    await touch('touchEnd', []);
    // a scene with only space: slon
    await loadScene('game=rikn&scene=SLON', 'space');
    // rikn's dorozka: space only in the cheat difficulty (dorozka.cnv:451 ONKEYUP^SPACE={@IF("SGAMEDIFFICULTY","_",
    // ""CHEAT"",...)}), its button only then (GameProfile::touchKeysIf). the difficulty is the save slot's, which
    // menusloty.cnv gives SGAMEDIFFICULTY on the way in: here the page sets it (bloomoo_setvar) and goes from there.
    // E2E_DOROZKA=0 skips it
    if (process.env.E2E_DOROZKA !== '0') {
      const sceneNow = "Module.ccall('bloomoo_scene', 'string', [], [])";
      const viaMenu = async (difficulty, want) => {
        await loadScene('game=rikn&scene=MENUSLOTY', '');
        await ev(`Module.ccall('bloomoo_setvar', null, ['string', 'string'], ['SGAMEDIFFICULTY', ${JSON.stringify(difficulty)}]), Module.ccall('bloomoo_goto', null, ['string'], ['DOROZKA']), 1`);
        await until(`${sceneNow} === 'DOROZKA' && ${shownKeys} === ${JSON.stringify(want)}`, 60000, 'dorozka ' + difficulty + ': ' + want);
      };
      await viaMenu('CHEAT', 'space stick');
      await shot('dorozka-cheat');
      // the button is space to the game, and the scene's handler does its cheat: the bang (BFITMP29, then BFITMP28's
      // ANNBUM^PLAY("BUM")). bum.ann's one event is named "bum" in lower case; a native run (--events
      // "60:var:SGAMEDIFFICULTY=CHEAT;60:goto:DOROZKA;400:key:57;406:keyup:57") has ANNBUM at "bum 0 0 0" (event,
      // frame, image, visible) until the key comes up, then frames 1 to 5 shown (some 20 frames), then ONFINISHED^BUM
      // hides it on "bum 5 5 0", where it stays. so: frame 0 before the tap, a frame past 0 after it, at any time
      const bum = `Module.ccall('bloomoo_animo_state', 'string', ['string'], ['ANNBUM']).split(' ')`;
      const before = await ev(bum);
      assert.ok(before[0].toUpperCase() === 'BUM' && before[1] === '0', 'dorozka cheat: no bang before the tap: ' + before.join(' '));
      const [dx, dy] = await box('.keyctl[data-key=space]');
      await ev('__keys.length = 0, 1');
      await touch('touchStart', [{ id: 1, x: dx, y: dy }]);
      await sleep(120);
      await touch('touchEnd', []);
      await sleep(100);
      assert.deepStrictEqual(await ev('__keys'), [[0x39, 1], [0x39, 0]], 'dorozka cheat: the button sends space');
      await until(`(() => { const b = ${bum}; return b[0].toUpperCase() === 'BUM' && +b[1] > 0; })()`, 10000, 'dorozka cheat: space bangs (ANNBUM past frame 0)');
      log('dorozka CHEAT: space stick, space sent, ANNBUM', await ev(`Module.ccall('bloomoo_animo_state', 'string', ['string'], ['ANNBUM'])`));
      // the other difficulties: no button, for a while after the stick is there
      for (const d of ['NORMAL', 'EASY']) {
        await viaMenu(d, 'stick');
        await sleep(1500);
        assert.strictEqual(await ev(shownKeys), 'stick', 'dorozka ' + d + ': no space');
        log('dorozka ' + d + ': stick');
      }
    }
    // riwc's SAMOCHODZIK reads only the arrows (BEH_ELAPSE's ISKEYDOWN): space's button is up there, an arrow
    // in its place, held while pressed; the far finger and the two finger tap are up too. never space
    {
      await loadScene('game=riwc&scene=SAMOCHODZIK', 'stick up');
      await ev('self.__gk = []; Module.gestureKey = (k, d) => { if (k) __gk.push([k, d]); }; 1');
      const mu = await ev(margins.replace('data-key=space', 'data-key=up'));
      assert.ok(mu.stickRight > 0 && mu.stickRight === mu.spaceLeft, 'up where space goes: ' + JSON.stringify(mu));
      assert.strictEqual(mu.stickY + 2, mu.spaceY, 'up 2 below the stick');
      // its size is space's, its label an arrow: ink at the top middle, none below it
      const upArrow = await ev(`(() => { const c = document.querySelector('.keyctl[data-key=up]'), q = c.getContext('2d'), w = c.width, at = (x, y) => q.getImageData(x, y, 1, 1).data;
        return [c.round, Math.round(c.side), at(w >> 1, Math.round(w * 0.4)).join(), at(w >> 1, Math.round(w * 0.75)).join()]; })()`);
      log('up button', JSON.stringify(upArrow));
      assert.strictEqual(upArrow[0], true, 'round as space');
      assert.notStrictEqual(upArrow[2], upArrow[3], 'an arrow drawn on it');
      await shot('samochodzik');
      const [ux, uy] = await box('.keyctl[data-key=up]');
      await ev('__keys.length = 0, 1');
      await touch('touchStart', [{ id: 1, x: ux, y: uy }]);
      await until('__keys.length === 1', 500, 'up as the button is pressed');
      await sleep(400);
      assert.deepStrictEqual(await ev('__keys'), [[0xc8, 1]], 'up held while pressed');
      await touch('touchEnd', []);
      await until('__keys.length === 2', 500, 'up let go');
      assert.deepStrictEqual(await ev('__keys'), [[0xc8, 1], [0xc8, 0]], 'up, never space');
      // the button's up and the stick's keys are two sources (platform/keymerge.h): up stays down for the game
      // while either holds it, the stick lights and lets go of its own keys only, its knob goes with the finger
      // (the owner: "for samochodziki the up on joystick gets stuck": the stick drew the button's up as its own,
      // and went on drawing it after the button was let go). the button holds up only while a finger is on it
      {
        const STICK = 4, BUTTON = 5, UP = 0xc8, LEFT = 0xcb, RIGHT = 0xcd, DOWN = 0xd0;
        // the up let go above reaches the game a frame later: past it before the hook counts
        await ev('new Promise((r) => requestAnimationFrame(() => requestAnimationFrame(() => r(1))))');
        await ev('self.__told = []; Module.keyTold = (k, d, s) => __told.push([k, d, s]); __keys.length = __sent.length = 0; 1');
        const [sx, sy, sw] = await box('#keystick');
        const stickNow = () => ev(`(() => { const c = document.getElementById('keystick'); return { keys: +c.dataset.keys, knob: c.knob }; })()`);
        // the game's keys, from what it was told; a key told down twice or up twice is a stray one
        const game = async () => {
          const st = {};
          for (const [k, d] of await ev('__told')) {
            assert.notStrictEqual(st[k] || 0, d, 'samochodzik: key ' + k + ' told ' + d + ' twice');
            st[k] = d;
          }
          return (st[LEFT] ? 1 : 0) | (st[RIGHT] ? 2 : 0) | (st[UP] ? 4 : 0) | (st[DOWN] ? 8 : 0);
        };
        const frame = () => ev('new Promise((r) => requestAnimationFrame(() => requestAnimationFrame(() => r(1))))');
        const tan = await ev('Module._bloomoo_diagonal_tan()');
        const r = sw * 0.4;
        const B = { id: 1, x: ux, y: uy };
        await sleep(200);
        await touch('touchStart', [B]);
        await until('__told.length === 1', 500, 'samochodzik: up by the button');
        assert.deepStrictEqual(await stickNow(), { keys: 0, knob: [0, 0] }, 'the button lights nothing on the stick');
        // the stick round twice, each way, a finger held before it moves (no swipe); 15 degree steps, off the
        // sectors' edges
        const S = { id: 2, x: sx + r, y: sy };
        await touch('touchStart', [B, S]);
        await sleep(300);
        let steps = 0;
        for (const turn of [1, -1]) {
          for (let i = 0; i <= 48; i++) {
            const a = turn * i * Math.PI / 12, dx = r * Math.cos(a), dy = r * Math.sin(a);
            S.x = sx + dx;
            S.y = sy + dy;
            await touch('touchMove', [B, S]);
            await frame();
            const want = (dx < 0 && Math.abs(dx) > tan * Math.abs(dy) ? 1 : 0) | (dx > 0 && Math.abs(dx) > tan * Math.abs(dy) ? 2 : 0) |
              (dy < 0 && Math.abs(dy) > tan * Math.abs(dx) ? 4 : 0) | (dy > 0 && Math.abs(dy) > tan * Math.abs(dx) ? 8 : 0);
            const at = `samochodzik sweep ${turn} step ${i}`, now = await stickNow();
            assert.strictEqual(now.keys, want, at + ': the stick lights its own keys');
            assert.ok(Math.abs(now.knob[0] - dx) <= 1 && Math.abs(now.knob[1] - dy) <= 1, at + ': the knob under the finger: ' + now.knob + ' for ' + [dx, dy]);
            assert.strictEqual(await game(), want | 4, at + ': up held, the rest as the stick');
            steps++;
          }
        }
        // the stick let go on its up (the last steps went through it): its keys up at once, the button's up stays
        S.x = sx;
        S.y = sy - r;
        await touch('touchMove', [B, S]);
        await frame();
        assert.strictEqual((await stickNow()).keys, 4, 'the stick on up');
        await ev('__sent.length = 0, 1');
        await touch('touchEnd', [S]);
        assert.deepStrictEqual(await ev('__sent'), [[UP, 0, STICK]], 'the stick lets go of its up as the finger lifts');
        assert.deepStrictEqual(await stickNow(), { keys: 0, knob: [0, 0] }, 'nothing lit on the stick, the knob home');
        await frame();
        assert.strictEqual(await game(), 4, 'the button still holds up');
        const upTold = (await ev('__told')).filter((k) => k[0] === UP);
        assert.deepStrictEqual(upTold, [[UP, 1, BUTTON]], 'up told once for the whole sweep: ' + JSON.stringify(upTold));
        await touch('touchEnd', []);
        await until('__told.length && __told[__told.length - 1][0] === 200 && __told[__told.length - 1][1] === 0', 500, 'samochodzik: up let go with the button');
        assert.strictEqual(await game(), 0, 'no key left down');
        assert.deepStrictEqual(await stickNow(), { keys: 0, knob: [0, 0] }, 'the stick as it was');
        log('samochodzik: up held through', steps, 'stick steps,', (await ev('__told')).length, 'keys told');
        // the stick's up alone: down and up with it, in the pass after the lift
        await ev('__told.length = __sent.length = 0, 1');
        await sleep(200);
        const U = { id: 1, x: sx, y: sy - r };
        await touch('touchStart', [U]);
        await until('__told.length === 1', 500, 'samochodzik: up by the stick');
        await touch('touchEnd', []);
        assert.strictEqual((await stickNow()).keys, 0, 'the stick up: its up not lit');
        await frame();
        assert.deepStrictEqual(await ev('__told'), [[UP, 1, STICK], [UP, 0, STICK]], 'the stick alone: up goes with it');
        // the stick's up first, the button over it and off again: up stays until the stick lets go
        await ev('__told.length = __sent.length = 0, 1');
        await sleep(200);
        const B2 = { id: 2, x: ux, y: uy };
        await touch('touchStart', [U]);
        await sleep(100);
        await touch('touchStart', [U, B2]);
        await sleep(100);
        await touch('touchEnd', [B2]);
        await frame();
        assert.deepStrictEqual(await ev('__sent'), [[UP, 1, STICK], [UP, 1, BUTTON], [UP, 0, BUTTON]], 'each sends its own');
        assert.deepStrictEqual(await ev('__told'), [[UP, 1, STICK]], 'the button let go, the stick holds up');
        assert.strictEqual((await stickNow()).keys, 4, 'the stick still on up');
        await touch('touchEnd', []);
        await until('__told.length === 2', 500, 'samochodzik: up let go with the stick');
        assert.deepStrictEqual(await ev('__told'), [[UP, 1, STICK], [UP, 0, STICK]], 'one up down, one up up');
        await ev('delete Module.keyTold, __keys.length = 0, 1');
      }
      // the two finger tap on the picture
      await sleep(200);
      await touch('touchStart', [{ id: 1, x: W / 2 - 40, y: H / 2 }]);
      await touch('touchStart', [{ id: 1, x: W / 2 - 40, y: H / 2 }, { id: 2, x: W / 2 + 40, y: H / 2 }]);
      await sleep(60);
      await touch('touchEnd', []);
      await until('__gk.length === 2', 1000, 'a two finger tap');
      assert.deepStrictEqual(await ev('__gk'), [[0xc8, 1], [0xc8, 0]], 'a two finger tap is up');
      // a finger far from the steering ones
      await sleep(200);
      await ev('__gk.length = 0, 1');
      const st = [{ id: 1, x: W / 2 - 30, y: H / 2 }, { id: 2, x: W / 2 + 30, y: H / 2 }], farF = { id: 3, x: 40, y: 40 };
      await touch('touchStart', st.slice(0, 1));
      await touch('touchStart', st);
      await sleep(300);
      await touch('touchStart', [...st, farF]);
      await until('__gk.length === 1', 500, 'the far finger');
      await sleep(300);
      assert.deepStrictEqual(await ev('__gk'), [[0xc8, 1]], 'held while it is down');
      await touch('touchEnd', [farF]);
      await until('__gk.length === 2', 1000, 'the far finger lifted');
      await touch('touchEnd', []);
      assert.deepStrictEqual(await ev('__gk'), [[0xc8, 1], [0xc8, 0]], 'the far finger holds up');
      assert.ok(!(await ev('__keys')).some((k) => k[0] === 0x39), 'no space from the page');
      await ev('delete Module.gestureKey, 1');
    }
    // another riwc scene with the stick that names space keeps it: las
    {
      await loadScene('game=riwc&scene=LAS', 'space stick');
      const [px, py] = await box('.keyctl[data-key=space]');
      await touch('touchStart', [{ id: 1, x: px, y: py }]);
      await sleep(100);
      await touch('touchEnd', []);
      await until('__keys.length === 2', 500, 'space by the button');
      assert.deepStrictEqual(await ev('__keys'), [[0x39, 1], [0x39, 0]], 'las keeps space');
    }
    // every live scene that reads keys, entered directly on the phone: the stick where it reads an arrow, a button for
    // each key it uses, nothing else
    // (the keys no player needs left out: riu s67_Wyscigi's players 2-4, ric HILLS' o, rikn KONST_ECZKA's d f
    // r, P). the same table as tests/test_joykeys.cpp; riwc SAMOCHODZIK's action button is up; ric LABIRYNT's digits only
    // for the players its first level has (ARRAYPLAYERS: one, GameProfile::touchDigitsIdle). and none where the
    // scene reads no key (E2E_SCENES=0 skips the sweep)
    if (process.env.E2E_SCENES !== '0') {
      const SCENES = {
        rikn: { BDUSA: 'space stick', DOROZKA: 'stick', DZUNGLA: 'stick', EIFELTOWER: 'space stick', LOTBALONEM: 'space stick',
          ONORIENTEXPRESS: 'stick', SLON: 'space', TARGOWISKO: 'stick', TUNEL: 'stick', WEGORZE: 'space stick',
          WYKOPALISKA: 'space stick', KONST_ECZKA: '', MENUSLOTY: '' },
        rikwa: { BDASH: 'space stick', LABIRYNTY: '1 2 3 stick', MIOTLY: 'space stick', PIRACI: 'space stick', RTYPE: 'X Z stick', MG: '' },
        riwc: { LABIRYNTY: '1 2 stick', LAS: 'space stick', NUREK: 'space stick', PIESZO: 'stick', SAMOCHODZIK: 'stick up',
          SAMOLOCIK: 'stick', SCIGACZ: 'space stick', TUNEL: 'stick', TURNIEJ: 'space stick', START: '' },
        ric: { DRAGON: 'space', FRED: 'stick', LABIRYNT: '1 stick', MIOTLY: 'stick', HILLS: '' },
        riu: { S33_METEORY: 'stick', S44_511_PODKOP: 'space stick', S53_0_PLAT1: 'stick', S55_0_PLAT2: 'stick', S57_0_PLAT3: 'stick',
          S59_0_PLAT4: 'stick', S62_PAKMAN: '1 2 stick', S67_WYSCIGI: 'stick', S71_DROGA: 'stick', S85_SLONCE: 'space stick',
          S86_JAJO: 'space stick', S14_3_PODWORKO: '' },
        risp: { WIOSKA10: '', MENUGLOWNE: '' },
      };
      for (const [game, scenes] of Object.entries(SCENES))
        for (const [scene, want] of Object.entries(scenes)) {
          await loadScene(`game=${game}&scene=${scene}`, want);
          log(`${game} ${scene}: ${want || 'none'}`);
        }
    }
    // none in a mouse scene
    await loadScene('game=rikn&scene=MENUSLOTY', '');
    // a loaded state (the semantic state, as the save box's buttons save and load it: BloomooSaves.page.sem): the
    // game starts again from it and tells the page its keys anew, while the page still shows the keys of the scene
    // left behind. here the page is put in that spot by hand, the scene never changes
    const SEM = 'BloomooSaves.page.sem';
    const stateSave = async () => {
      for (let i = 0; i < 100; i++) {
        const why = await ev(`${SEM}.ask({ op: 'save' }, 3000).then((z) => { self.__stateZip = z; return ''; }, (e) => String(e.message))`);
        if (!why) return;
        if (!/^(the game is loading|a script is running|the game does not answer)/.test(why)) throw new Error('the save refused: ' + why);
        await sleep(50);
      }
      throw new Error('no save point');
    };
    const stateLoad = async () => {
      // (a start that failed after the check: its reason kept, the save box of the game after takes the page's note)
      await ev(`delete Module.semStateLoaded; self.bloomooStateNote = self.__stateFailed = null;
        if (!Module.semStateFailed.kept) { const f = Module.semStateFailed; (Module.semStateFailed = (x) => { self.__stateFailed = x; f(x); }).kept = 1; } 1`);
      assert.strictEqual(await ev(`${SEM}.load(self.__stateZip).then(() => '', (e) => String(e.message))`), '', 'the game takes the state');
      const got = await until('self.__stateFailed || Module.semStateLoaded || self.bloomooStateNote', 120000, 'started from the state');
      assert.ok(typeof got === 'object', 'the load failed: ' + got);
    };
    const backTo = async (stale, want) => {
      await stateSave();
      await ev(`Module.keyControls(${stale}); 1`);
      assert.notStrictEqual(await ev(shownKeys), want, 'the page shows the other scene');
      await stateLoad();
      await until(`${shownKeys} === ${JSON.stringify(want)}`, 3000, 'after the load: ' + want);
    };
    // no keys in the state, the page showing some
    await backTo(`1, 1, '123', 'XZ'`, '');
    // the other way, the page showing none or others
    await loadScene('game=rikn&scene=WEGORZE', 'space stick');
    await backTo(`0, 0, '', ''`, 'space stick');
    await loadScene('game=rikwa&scene=LABIRYNTY', '1 2 3 stick');
    await backTo(`0, 1, '', 'XZ'`, '1 2 3 stick');
    // a real change of scene between the save and the load is not reached here: no test hook changes scene
    // rikn's map: a second finger makes no joystick, a finger held still a second or two twisting is one right click
    await loadScene('game=rikn&scene=MAPA', '');
    await ev(`self.__rc = 0; self.__lc = []; Module.gestureKey = (k, d) => { if (k === -1) __rc++; else if (!k) __lc.push(d); }; 1`);
    await touch('touchStart', [{ id: 1, x: W / 2, y: H / 2 }]);
    await sleep(60);
    await touch('touchEnd', []);
    await sleep(350);
    assert.strictEqual(await ev('__rc'), 0, 'a quick tap: the left only');
    assert.deepStrictEqual(await ev('__lc'), [1, 0], 'the left');
    await ev('__lc.length = 0, 1');
    await touch('touchStart', [{ id: 1, x: W / 2, y: H / 2 }]);
    await until('__rc === 1', 500, 'held: one right click');
    assert.deepStrictEqual(await ev('__lc'), [1], 'the left stays down');
    await sleep(1200);
    assert.strictEqual(await ev('__rc'), 1, 'only one');
    await touch('touchEnd', []);
    await until('__lc.length === 2', 1000, 'the left lets go');
    await ev('__rc = 0, 1');
    await touch('touchStart', [{ id: 1, x: W / 2, y: H / 2 }]);
    await touch('touchMove', [{ id: 1, x: W / 2 + 40, y: H / 2 }]);
    await sleep(1200);
    assert.strictEqual(await ev('__rc'), 0, 'moved past the threshold: no right click');
    await touch('touchEnd', []);
    await sleep(100);
    await touch('touchStart', [{ id: 1, x: W / 2 - 60, y: H / 2 }]);
    await touch('touchStart', [{ id: 1, x: W / 2 - 60, y: H / 2 }, { id: 2, x: W / 2 + 60, y: H / 2 }]);
    await sleep(50);
    assert.strictEqual(await ev(shown), false, 'no joystick on the map');
    for (let d = 10; d <= 60; d += 10) {
      const r = d * Math.PI / 180;
      await touch('touchMove', [{ id: 1, x: W / 2 - 60 * Math.cos(r), y: H / 2 - 60 * Math.sin(r) }, { id: 2, x: W / 2 + 60 * Math.cos(r), y: H / 2 + 60 * Math.sin(r) }]);
      await sleep(30);
    }
    await until('__rc === 1', 500, 'a twist: one right click');
    await sleep(100);
    assert.strictEqual(await ev('__rc'), 1, 'one per gesture');
    await touch('touchEnd', []);
    // three fingers toggle the overlay, close together or wide
    await loadScene('game=rikn&scene=MENUSLOTY', '');
    await ev(`self.__ovs = []; { const d = Module.showDiag; Module.showDiag = (on, x) => { __ovs.push(on); return d(on, x); }; } 1`);
    for (const q of ['MENUSLOTY', 'MAPA', 'WEGORZE']) for (const xs of [[W / 2 - 60, W / 2, W / 2 + 60], [150, W / 2, W - 150]]) {
      if (await ev(`Module.ccall('bloomoo_scene', 'string', [], [])`) !== q) {
        await loadScene('game=rikn&scene=' + q, q === 'WEGORZE' ? 'space stick' : '');
        await ev(`self.__ovs = []; { const d = Module.showDiag; Module.showDiag = (on, x) => { __ovs.push(on); return d(on, x); }; } 1`);
      }
      for (const want of [1, 2, 3, 0]) {
        const f = [];
        for (let i = 0; i < 3; i++) {
          f.push({ id: i + 1, x: xs[i], y: H / 2 });
          await touch('touchStart', f);
          await sleep(15);
        }
        await sleep(40);
        await touch('touchEnd', []);
        await until(`__ovs[__ovs.length - 1] === ${want}`, 1000, 'three fingers at ' + xs + ': overlay ' + want);
        await sleep(100);
      }
    }
    // three fingers leave the mouse where the player had it, in separate events too, and no press if in one
    await loadScene('game=rikn&scene=MENUSLOTY', '');
    await ev(`self.__cl = []; Module.gestureKey = (k, d) => { if (!k) __cl.push(d); }; 1`);
    await touch('touchStart', [{ id: 1, x: 300, y: 300 }]);
    await sleep(30);
    await touch('touchEnd', []);
    await sleep(120);
    const at = await ev('Module._bloomoo_mouse_at()');
    for (const gap of [0, 8, 25]) {
      await ev('__cl.length = 0, 1');
      if (!gap) await touch('touchStart', [{ id: 1, x: 200, y: 200 }, { id: 2, x: 400, y: 200 }, { id: 3, x: 600, y: 200 }]);
      else for (const n of [1, 2, 3]) {
        await touch('touchStart', [{ id: 1, x: 200, y: 200 }, { id: 2, x: 400, y: 200 }, { id: 3, x: 600, y: 200 }].slice(0, n));
        await sleep(gap);
      }
      await sleep(40);
      assert.strictEqual(await ev('Module._bloomoo_mouse_at()'), at, 'three fingers, ' + gap + ' ms apart: the mouse stays');
      await touch('touchEnd', []);
      await sleep(150);
      assert.strictEqual(await ev('Module._bloomoo_mouse_at()'), at, 'and after the lift');
      if (!gap) assert.deepStrictEqual(await ev('__cl'), [], 'landing as one: no press');
      await until(`Module.showDiag`, 100);
      await sleep(50);
    }
    // both hands tapping in turn, far apart, overlapping: no joystick, no overlay
    await loadScene('game=rikn&scene=MENUSLOTY', '');
    await ev(`self.__ov = 0; { const d = Module.showDiag; Module.showDiag = (...a) => { __ov++; return d(...a); }; } 1`);
    for (let i = 0; i < 8; i++) {
      await touch('touchStart', [{ id: 1, x: 100, y: 300 }]);
      await sleep(180);
      await touch('touchStart', [{ id: 1, x: 100, y: 300 }, { id: 2, x: W - 100, y: 300 }]);
      await sleep(40);
      assert.strictEqual(await ev(shown), false, 'two hands: no joystick');
      await touch('touchEnd', []);
      await sleep(40);
    }
    assert.strictEqual(await ev('__ov'), 0, 'two hands: no overlay');
    // a tap is pressed when the finger lands, not at the lift
    await loadScene('game=rikn&scene=MENUSLOTY', '');
    await ev(`self.__cl = []; Module.gestureKey = (k, d) => { if (!k) __cl.push(d); }; 1`);
    await touch('touchStart', [{ id: 1, x: W / 2, y: H / 2 }]);
    await until('__cl.length === 1 && __cl[0] === 1', 120, 'pressed with the finger still down');
    await touch('touchEnd', []);
    await until('__cl.length === 2 && __cl[1] === 0', 1000, 'let go at the lift');
    // rikn's tunnel: a finger on nothing clickable holds up, the stick is still there and two fingers still work
    await loadScene('game=rikn&scene=TUNEL', 'stick');
    await ev(`self.__held = []; Module.gestureKey = (k, d) => { __held.push([k, d]); }; 1`);
    await touch('touchStart', [{ id: 1, x: W / 2, y: H / 2 }]);
    const landedMs = Date.now();
    await until(`__held.some((k) => k[0] === 0xc8 && k[1])`, 150, 'a finger holds up, with no wait for what it may become');
    log('tunnel: up after', Date.now() - landedMs, 'ms');
    await touch('touchEnd', []);
    await until(`__held.some((k) => k[0] === 0xc8 && !k[1])`, 1000, 'the lift lets go');
    assert.ok(await ev(`!__held.some((k) => k[0] === 0)`), 'no click for the game');
    // the ring round the stick holds up here too, only the drawn stick steers
    await ev('__held.length = 0, 1');
    {
      const [rx, ry, rw] = await box('#keystick');
      await touch('touchStart', [{ id: 1, x: rx - rw * 0.7, y: ry }]);
      await until(`__held.some((k) => k[0] === 0xc8 && k[1])`, 300, 'the ring holds up');
      await touch('touchEnd', []);
      await until(`__held.some((k) => k[0] === 0xc8 && !k[1])`, 1000, 'and lets go');
      await ev('__keys.length = 0, __held.length = 0, 1');
      await touch('touchStart', [{ id: 1, x: rx + rw * 0.4, y: ry }]);
      await sleep(120);
      assert.ok(await ev(`!__held.some((k) => k[0] === 0xc8)`), 'the stick itself takes no hold');
      await touch('touchEnd', []);
      await sleep(80);
    }
    await ev('__held.length = 0, 1');
    await touch('touchStart', [{ id: 1, x: W / 2 - 40, y: H / 2 }]);
    await touch('touchStart', [{ id: 1, x: W / 2 - 40, y: H / 2 }, { id: 2, x: W / 2 + 40, y: H / 2 }]);
    await until(shown, 1000, 'two fingers: the joystick');
    await touch('touchEnd', []);
    assert.deepStrictEqual(await ev(`__held.filter((k) => k[0] === 0xc8).reduce((m, k) => k[1], 0)`), 0, 'nothing left held');
    // the two finger joystick over the on screen stick: it wins, the stick lets go with nothing held
    await loadScene('game=rikn&scene=WEGORZE', 'space stick');
    const two = `(() => { const j = document.querySelector('#joystick'); return !!j && j.style.display !== 'none'; })()`;
    const keysHeld = `__keys.reduce((m, k) => (m[k[0]] = k[1], m), {})`;
    const noneHeld = async (what) => {
      const k = await ev(keysHeld);
      assert.ok(Object.values(k).every((d) => !d), what + ': ' + JSON.stringify(k));
    };
    const stickSpot = async () => { const [x, y, w] = await box('#keystick'); return { x, y, w }; };
    let s = await stickSpot();
    // one finger still steers
    await touch('touchStart', [{ id: 1, x: s.x + s.w * 0.4, y: s.y }]);
    await sleep(100);
    assert.strictEqual((await ev(keysHeld))[0xcd], 1, 'one finger holds right');
    assert.strictEqual(await ev(two), false, 'and no two finger joystick');
    // the second one on the stick, long after: the joystick
    await sleep(400);
    await touch('touchStart', [{ id: 1, x: s.x + s.w * 0.4, y: s.y }, { id: 2, x: s.x - s.w * 0.2, y: s.y }]);
    await until(two, 1000, 'two on the stick: the joystick');
    await noneHeld('the stick let go');
    assert.strictEqual(await ev(`document.querySelector('#keystick').style.visibility`), 'hidden', 'the fixed stick goes');
    await touch('touchEnd', []);
    await until(`!${two}`, 1000, 'over at the lift');
    await until(`document.querySelector('#keystick').style.visibility !== 'hidden'`, 1000, 'the fixed stick back');
    await noneHeld('nothing held after');
    // it steers from there, moves on the stick count, nothing is left held
    await ev('__keys.length = 0, 1');
    s = await stickSpot();
    await touch('touchStart', [{ id: 1, x: s.x - 10, y: s.y }]);
    await touch('touchStart', [{ id: 1, x: s.x - 10, y: s.y }, { id: 2, x: s.x + 10, y: s.y }]);
    await until(two, 1000, 'two together on the stick');
    await ev('__keys.length = 0, 1');
    await touch('touchMove', [{ id: 1, x: s.x - 110, y: s.y }, { id: 2, x: s.x - 90, y: s.y }]);
    await until(`Module.joystickLast && Module.joystickLast[5] & 1`, 1000, 'left, from the moved fingers');
    await touch('touchEnd', []);
    await until(`!${two}`, 1000, 'over');
    await noneHeld('nothing held after a steer');
    // a fast swipe: both land in one event, far on in the next, the base where they landed
    await ev('__keys.length = 0, 1');
    s = await stickSpot();
    await touch('touchStart', [{ id: 1, x: s.x - 10, y: s.y }, { id: 2, x: s.x + 10, y: s.y }]);
    await touch('touchMove', [{ id: 1, x: s.x - 110, y: s.y }, { id: 2, x: s.x - 90, y: s.y }]);
    await until(`Module.joystickLast && Module.joystickLast[5] & 1`, 1000, 'left at once');
    assert.ok(Math.abs((await ev('Module.joystickLast[1]')) - s.x / (H / 600)) < 3, 'the base where they landed');
    await noneHeld('the stick holds nothing');
    assert.strictEqual(await ev(`document.querySelector('#keystick').style.visibility`), 'hidden', 'one stick');
    await touch('touchEnd', []);
    await until(`!${two}`, 1000, 'over');
    await noneHeld('nothing after the swipe');
    // the same with the second a moment after the first has moved
    s = await stickSpot();
    await touch('touchStart', [{ id: 1, x: s.x - 10, y: s.y }]);
    await touch('touchMove', [{ id: 1, x: s.x - 60, y: s.y }]);
    await touch('touchStart', [{ id: 1, x: s.x - 60, y: s.y }, { id: 2, x: s.x - 40, y: s.y }]);
    await until(two, 1000, 'the late second finger');
    await noneHeld('the stick let go of what the first did');
    await touch('touchEnd', []);
    await until(`!${two}`, 1000, 'over');
    log('stick', await ev(`document.querySelector('#keystick').getBoundingClientRect().width`), 'pad', await ev(`document.querySelector('.keystickpad').getBoundingClientRect().width`));
    // a three finger tap with one finger on the fixed stick (the phone's bottom right) and two on the picture: the
    // overlay and nothing else (the owner's choice). the engine sees only the two on the picture; before, they made a
    // joystick for the tap, its space at the lift, and the joystick was drawn into the stick's canvas (twoFingerMode
    // painting the stick from inside Module.joystick swapped the context): its right and down arrows a second time
    // over the stick's once it came back. lifted in any order or cancelled (ios cancels the touches of its own three
    // finger gestures): no joystick at any point, no space, the overlay toggled, nothing held, one of each, the stick
    // as it was
    {
      const stickInk = `document.querySelector('#keystick').toDataURL()`;
      const joyInk = `(() => { const j = document.querySelector('#joystick'), d = j.getContext('2d').getImageData(0, 0, j.width, j.height).data; let n = 0; for (let i = 3; i < d.length; i += 4) n += d[i] > 0; return n; })()`;
      const counts = `[document.querySelectorAll('#joystick').length, document.querySelectorAll('#keystick').length, document.querySelectorAll('.keystickpad').length, document.querySelectorAll('.keyctl').length]`;
      const counts0 = await ev(counts);
      // the joystick's canvas is made with its first use, once; the rest as they were
      const sameCounts = async (what) => {
        const c = await ev(counts);
        assert.ok(c[0] <= 1, what + ': one joystick canvas at most: ' + c[0]);
        assert.deepStrictEqual(c.slice(1), counts0.slice(1), what + ': nothing made twice');
      };
      // the engine's own keys (gestures.cpp), each let go as often as pressed; every joystick the engine
      // turns on; the debug overlay's toggles (overlay.cpp tells the page with showDiag)
      await ev(`self.__gk = []; Module.gestureKey = (k, d) => { if (k) __gk.push([k, d]); };
        self.__on = 0; const jf = Module.joystick; Module.joystick = function (on) { if (on) __on++; return jf.apply(this, arguments); };
        self.__ov = []; const sd = Module.showDiag; Module.showDiag = function (o) { __ov.push(o); return sd.apply(this, arguments); }; 1`);
      const engineFree = async (what) => {
        const k = await ev(`__gk.reduce((m, k) => (m[k[0]] = k[1], m), {})`);
        assert.ok(Object.values(k).every((d) => !d), what + ': engine keys ' + JSON.stringify(k));
      };
      await sleep(100);
      const idle = await ev(stickInk);
      const ends = [
        ['all up at once', [['touchEnd', []]]],
        ['the stick finger first', [['touchEnd', 'p'], ['touchEnd', []]]],
        ['the picture fingers first', [['touchEnd', 's'], ['touchEnd', []]]],
        ['one picture finger, then the rest', [['touchEnd', 'sp'], ['touchEnd', []]]],
        ['cancelled', [['touchCancel', []]]],
        ['one up, the rest cancelled', [['touchEnd', 's'], ['touchCancel', []]]],
      ];
      let overlay = 0;
      for (const [what, steps] of ends) {
        const n = ends.findIndex((e) => e[0] === what);
        s = await stickSpot();
        await ev('__keys.length = 0, __gk.length = 0, __on = 0, __ov.length = 0, 1');
        const st = { id: 1, x: s.x + s.w * 0.3, y: s.y }, p1 = { id: 2, x: W / 2 - 50, y: H / 2 }, p2 = { id: 3, x: W / 2 + 50, y: H / 2 };
        await touch('touchStart', [st]);
        await sleep(30);
        await touch('touchStart', [st, p1, p2]);
        // a few frames held, well inside the tap's time
        for (let i = 0; i < 4; i++) {
          await ev('new Promise((r) => requestAnimationFrame(() => requestAnimationFrame(r)))');
          assert.strictEqual(await ev(two), false, what + ': no joystick while held');
        }
        for (const [type, keep] of steps) {
          const left = keep === 'p' ? [p1, p2] : keep === 's' ? [st] : keep === 'sp' ? [st, p2] : [];
          await touch(type, left);
          await sleep(40);
        }
        await until(`document.querySelector('#keystick').style.visibility !== 'hidden'`, 1000, what + ': the fixed stick there');
        await sleep(150);
        assert.strictEqual(await ev('__on'), 0, what + ': no joystick at any point');
        assert.strictEqual(await ev(two), false, what + ': none shown');
        assert.strictEqual(await ev('Module.joystickLast || null'), null, what + ': no joystick left');
        assert.ok(!(await ev('__keys')).some((k) => k[0] === 0x39), what + ': no space from the page: ' + JSON.stringify(await ev('__keys')));
        assert.ok(!(await ev('__gk')).some((k) => k[0] === 0x39), what + ': no space from the engine: ' + JSON.stringify(await ev('__gk')));
        overlay = (overlay + 1) % 4;
        assert.deepStrictEqual(await ev('__ov'), [overlay], what + ': the overlay a mode on, once');
        await noneHeld(what + ': nothing held');
        await engineFree(what);
        await sameCounts(what);
        await shot('three-stick-' + n + '-after');
        assert.ok(await ev(stickInk) === idle, what + ': the fixed stick drawn as before, nothing of a joystick on it');
        assert.strictEqual(await ev(`document.querySelector('#keystick').dataset.keys`), '0', what + ': no arrow lit');
      }
      // a picture of it held, out of the checks' timing
      {
        s = await stickSpot();
        const st = { id: 1, x: s.x + s.w * 0.3, y: s.y }, p1 = { id: 2, x: W / 2 - 50, y: H / 2 }, p2 = { id: 3, x: W / 2 + 50, y: H / 2 };
        await touch('touchStart', [st]);
        await sleep(30);
        await touch('touchStart', [st, p1, p2]);
        await sleep(100);
        await shot('three-stick-held');
        assert.strictEqual(await ev(two), false, 'no joystick in the picture');
        await touch('touchEnd', []);
        await sleep(600);
        await noneHeld('nothing held after the picture');
        await engineFree('after the picture');
      }
      // a finger held on the stick and two on the picture well after it: no tap, the joystick takes over and is drawn
      // in its own canvas (the context swap above), the stick as it was once it comes back
      {
        s = await stickSpot();
        await ev('__keys.length = 0, __gk.length = 0, 1');
        const st = { id: 1, x: s.x + s.w * 0.3, y: s.y }, p1 = { id: 2, x: W / 2 - 50, y: H / 2 }, p2 = { id: 3, x: W / 2 + 50, y: H / 2 };
        await touch('touchStart', [st]);
        await sleep(400);
        await touch('touchStart', [st, p1, p2]);
        await until(two, 1000, 'the joystick from the two on the picture');
        await ev('new Promise((r) => requestAnimationFrame(() => requestAnimationFrame(r)))');
        assert.ok(await ev(joyInk) > 0, 'the joystick drawn in its own canvas');
        await shot('stick-held-then-two');
        await touch('touchEnd', []);
        await until(`!${two}`, 1000, 'over');
        await until(`document.querySelector('#keystick').style.visibility !== 'hidden'`, 1000, 'the fixed stick back');
        await sleep(100);
        await noneHeld('nothing held after the takeover');
        await engineFree('after the takeover');
        await sameCounts('after the takeover');
        assert.ok(await ev(stickInk) === idle, 'the fixed stick as before after the takeover');
      }
      // the same three on the picture over a held joystick, cancelled: keys let go, the stick and the base as before
      await ev('__keys.length = 0, 1');
      const a = { id: 1, x: W / 2 - 50, y: H / 2 }, b = { id: 2, x: W / 2 + 50, y: H / 2 }, c = { id: 3, x: W / 2, y: H / 2 + 80 };
      await touch('touchStart', [a, b]);
      await until(two, 1000, 'two on the picture');
      await drag([a, b], 120, 0, 150);
      await until(`Module.joystickLast && Module.joystickLast[5] & 2`, 1000, 'right held');
      await touch('touchStart', [a, b, c]);
      await sleep(60);
      await touch('touchCancel', []);
      await until(`!${two}`, 1000, 'a cancel ends it');
      await sleep(100);
      await noneHeld('nothing held after the cancel');
      await engineFree('after the cancel');
      await sameCounts('after the cancel');
      assert.ok(await ev(stickInk) === idle, 'the fixed stick as before after the cancel');
      // and the next joystick is a whole one again
      const a2 = { id: 4, x: W / 2 - 50, y: H / 2 }, b2 = { id: 5, x: W / 2 + 50, y: H / 2 };
      await touch('touchStart', [a2, b2]);
      await until(two, 1000, 'the next joystick');
      await drag([a2, b2], 0, 120, 150);
      await until(`Module.joystickLast && Module.joystickLast[5] === 8`, 1000, 'down alone');
      await touch('touchEnd', []);
      await until(`!${two}`, 1000, 'over');
      await sleep(100);
      await noneHeld('nothing held after the next one');
      await engineFree('after the next one');
    }
    // a swipe that lands on one arrow and goes the other way: the landing arrow is let go with the first move
    {
      s = await stickSpot();
      const d = s.w * 0.4;
      for (const [lx, ly, mx, my, landKey, wantKey] of [[0, -d, 0, 40, 0xc8, 0xd0], [0, d, 0, -40, 0xd0, 0xc8], [-d, 0, 40, 0, 0xcb, 0xcd], [d, 0, -40, 0, 0xcd, 0xcb]]) {
        await ev('__keys.length = 0, 1');
        await touch('touchStart', [{ id: 1, x: s.x + lx, y: s.y + ly }]);
        await touch('touchMove', [{ id: 1, x: s.x + lx + mx, y: s.y + ly + my }]);
        await sleep(60);
        const k = await ev('__keys'), opposite = { 0xc8: 0xd0, 0xd0: 0xc8, 0xcb: 0xcd, 0xcd: 0xcb };
        // the arrow it landed on, let go with the first move; the way it went, held
        const land = k[0][0], held = k.reduce((m, x) => (m[x[0]] = x[1], m), {});
        assert.ok(k.length === 3 && k[0][1] === 1 && held[land] === 0 && held[opposite[land]] === 1, 'landed on one arrow, went the other way: ' + JSON.stringify(k));
        await touch('touchEnd', []);
        await sleep(60);
      }
      await noneHeld('nothing after the swipes');
    }
    // something clickable in the ring: the game gets the tap, the stick nothing. what is under the finger comes from
    // the engine's own test; no shipped scene here has one next to the stick, so that answer is stood in for
    {
      await ev(`self.__cl = []; Module.gestureKey = (k, d) => { if (!k) __cl.push(d); }; Module.__ring = Module._bloomoo_ring_wants; Module._bloomoo_ring_wants = () => 1; __keys.length = 0; 1`);
      s = await stickSpot();
      await touch('touchStart', [{ id: 1, x: s.x - s.w * 0.7, y: s.y }]);
      await until('__cl[0] === 1', 300, 'the game has the press');
      assert.deepStrictEqual(await ev('__keys'), [], 'no key from the stick');
      await touch('touchEnd', []);
      await until('__cl[1] === 0', 1000, 'and the lift');
      await ev(`Module._bloomoo_ring_wants = Module.__ring; 1`);
      assert.strictEqual(await ev(`Module._bloomoo_ring_wants(10, 10)`), 0, 'the real test: nothing clickable there');
      await ev(`Module.gestureKey = undefined; 1`);
    }
    // one thumb on a control, the other tapping the picture, overlapping and in turn: every press is the control's,
    // every picture tap a click
    {
      await ev(`self.__cl = []; Module.gestureKey = (k, d) => { if (!k) __cl.push(d); }; __keys.length = 0; 1`);
      const [bx, by] = await box('.keyctl[data-key="space"]');
      s = await stickSpot();
      for (const [cx, cy, key, what] of [[bx, by, 0x39, 'space'], [s.x + s.w * 0.4, s.y, 0xcd, 'the stick']]) {
        await ev('__keys.length = 0, __cl.length = 0, 1');
        for (let i = 0; i < 10; i++) {
          const pic = { id: 2, x: W / 2, y: 200 + (i % 3) * 40 }, ctlF = { id: 1, x: cx, y: cy };
          if (i % 2) {
            await touch('touchStart', [pic]);
            await touch('touchStart', [pic, ctlF]);
            await sleep(30);
            await touch('touchEnd', [pic]);
            await touch('touchEnd', []);
          } else {
            await touch('touchStart', [ctlF]);
            await touch('touchStart', [ctlF, pic]);
            await sleep(30);
            await touch('touchEnd', [ctlF]);
            await touch('touchEnd', []);
          }
          await sleep(60);
        }
        const k = await ev('__keys');
        assert.strictEqual(k.filter((x) => x[0] === key && x[1]).length, 10, what + ': every press: ' + JSON.stringify(k));
        assert.strictEqual(k.filter((x) => x[0] === key && !x[1]).length, 10, what + ': every release');
        assert.strictEqual((await ev('__cl')).filter((d) => d).length, 10, what + ': every picture tap clicks');
        assert.strictEqual(await ev(two), false, what + ': no joystick');
      }
      await ev(`Module.gestureKey = undefined; 1`);
    }
    // a tap counts from close to the middle, and just off the stick
    await ev('__keys.length = 0, 1');
    s = await stickSpot();
    await touch('touchStart', [{ id: 1, x: s.x + s.w * 0.1, y: s.y }]);
    await sleep(80);
    assert.strictEqual((await ev(keysHeld))[0xcd], 1, 'a tap a tenth off the middle: right');
    await touch('touchEnd', []);
    await sleep(80);
    await touch('touchStart', [{ id: 1, x: s.x - s.w * 0.7, y: s.y }]);
    await sleep(80);
    assert.strictEqual((await ev(keysHeld))[0xcb], 1, 'a tap just off the stick: left');
    await touch('touchEnd', []);
    await sleep(80);
    await noneHeld('nothing after the taps');
    // two seconds of a two finger swipe from the stick over the picture and back, one lifting and coming back:
    // the fixed stick never reacts, no key of its own, the joystick all along
    await ev('__keys.length = 0, 1');
    s = await stickSpot();
    await touch('touchStart', [{ id: 1, x: s.x - 10, y: s.y }, { id: 2, x: s.x + 10, y: s.y }]);
    await until(two, 1000, 'the swipe');
    for (let i = 0; i < 40; i++) {
      const a = Math.abs(((i * 40) % 800) - 400) - 400, up = i * 7 % 200;
      if (i === 20) await touch('touchEnd', [{ id: 2, x: s.x + 10 + a, y: s.y - up }]);
      else await touch('touchMove', i > 20 && i < 25 ? [{ id: 2, x: s.x + 10 + a, y: s.y - up }] : [{ id: 1, x: s.x - 10 + a, y: s.y - up }, { id: 2, x: s.x + 10 + a, y: s.y - up }]);
      if (i === 25) await touch('touchStart', [{ id: 1, x: s.x - 10 + a, y: s.y - up }, { id: 2, x: s.x + 10 + a, y: s.y - up }]);
      await sleep(50);
      assert.strictEqual(await ev(two), true, 'still the joystick at step ' + i);
      assert.strictEqual(await ev(`document.querySelector('#keystick').style.visibility`), 'hidden', 'no fixed stick at step ' + i);
      assert.deepStrictEqual(await ev('__keys'), [], 'no key from the fixed stick at step ' + i);
    }
    await touch('touchEnd', []);
    await until(`!${two}`, 1000, 'over');
    await noneHeld('nothing after the long swipe');
    // the stick and space stay two keys
    await ev('__keys.length = 0, 1');
    s = await stickSpot();
    const [spx, spy] = await box('.keyctl[data-key="space"]');
    await touch('touchStart', [{ id: 1, x: s.x + s.w * 0.4, y: s.y }]);
    await touch('touchStart', [{ id: 1, x: s.x + s.w * 0.4, y: s.y }, { id: 3, x: spx, y: spy }]);
    await sleep(100);
    assert.strictEqual(await ev(two), false, 'stick and space: no joystick');
    assert.deepStrictEqual(await ev(keysHeld), { [0xcd]: 1, [0x39]: 1 }, 'right and space held');
    await touch('touchEnd', []);
    // piraci: right held, the finger then going back left a pixel at a time and on over the middle. the knob
    // follows the finger with no jump, right stays until the finger is near the middle, never left on the right
    await loadScene('game=rikwa&scene=PIRACI', 'space stick');
    {
      s = await stickSpot();
      const knob = `document.querySelector('#keystick').knob`, dz = s.w / 6;
      const f = { id: 1, x: s.x + s.w * 0.3, y: s.y + 3 };
      await touch('touchStart', [f]);
      await sleep(300);
      assert.strictEqual(await ev(keyOf), '2', 'held: right');
      await drag([f], 20, 0, 200);
      await sleep(50);
      let last = await ev(knob), lastX = f.x;
      for (let x = f.x; x > s.x - s.w * 0.4; x -= 2) {
        await touch('touchMove', [{ id: 1, x, y: f.y }]);
        // chrome hands a touch's pointermove to the page with the next frame (rAF-aligned input), after the
        // dispatch here has returned: two frames on, this move has reached joystick.js and its paint. read
        // after a fixed 16 ms the knob was sometimes still at the move before, and the next read jumped two
        await ev('new Promise((r) => requestAnimationFrame(() => requestAnimationFrame(r)))');
        const k = await ev(knob), keys = await ev(keyOf), at = x - s.x;
        assert.ok(Math.abs(k[0] - last[0]) <= Math.abs(x - lastX) + 1 && Math.abs(k[1] - last[1]) <= 1,
          'the knob follows, no jump: ' + JSON.stringify([last, k]) + ' finger ' + at);
        if (at > dz / 2 + 1) assert.strictEqual(keys, '2', 'right until near the middle, finger at ' + at);
        if (at > 0) assert.ok(keys === '2' || keys === '0', 'never left on the right, finger at ' + at + ': ' + keys);
        if (at < -dz - 1) assert.strictEqual(keys, '1', 'left past the dead zone, finger at ' + at);
        last = k;
        lastX = x;
      }
      await touch('touchEnd', []);
      await sleep(60);
      // the same for each arrow: held, then back against it
      for (const [ux, uy, key] of [[-1, 0, '1'], [0, -1, '4'], [0, 1, '8']]) {
        const g = { id: 1, x: s.x + ux * s.w * 0.3, y: s.y + uy * s.w * 0.3 };
        await touch('touchStart', [g]);
        await sleep(300);
        assert.strictEqual(await ev(keyOf), key, 'held: ' + key);
        let prev = await ev(knob);
        for (let i = 1; i <= 15; i++) {
          await touch('touchMove', [{ id: 1, x: g.x - ux * 2 * i, y: g.y - uy * 2 * i }]);
          // this move reached the page and its paint (see the knob's check above)
          await ev('new Promise((r) => requestAnimationFrame(() => requestAnimationFrame(r)))');
          const k = await ev(knob);
          assert.ok(Math.hypot(k[0] - prev[0], k[1] - prev[1]) <= 3, 'no jump going back from ' + key + ': ' + JSON.stringify([prev, k]));
          assert.strictEqual(await ev(keyOf), key, 'still ' + key + ' at step ' + i);
          prev = k;
        }
        await touch('touchEnd', []);
        await sleep(60);
      }
    }
    log('ok, screenshots in', OUT);
  } catch (e) {
    console.error(e);
    console.error(consoleLines.slice(-30).join('\n'));
    process.exitCode = 1;
  } finally {
    ws.close();
    await fetch(CDP + '/json/close/' + tab.id).catch(() => {});
  }
})();
