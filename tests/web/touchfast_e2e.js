// touches end to end on phone and tablet shaped pages (not part of ctest):
//   1. taps at known picture points land exactly there (Module.launcherMouse), iphone and ipad, portrait and
//      landscape, fit and integer scaling
//   2. a finger landing and moving off fast: the hand follows it every frame and never goes back to where it landed,
//      in
//      the launcher and in a game (bloomoo_mouse_at, the game's own mouse), each frame's finger against the hand
//   3. ric's magic (a scene that warps the pointer back to its middle and draws its wand from the moves): a tap puts
//      the wand under the finger (VARICURSORX / VARICURSORY)
//   python3 tools/serve.py 8913 build/web/dist &
//   chrome --headless=new --mute-audio --remote-debugging-port=9413 --user-data-dir=/tmp/tf about:blank &
//   node tests/web/touchfast_e2e.js http://127.0.0.1:8913 [http://127.0.0.1:9413] [OUT_DIR]
'use strict';
if (process.argv.includes('--help') || process.argv.includes('-h')) {
  console.log(`usage: node tests/web/touchfast_e2e.js BASE_URL [CDP_URL] [OUT_DIR]
a fast one finger drag in the launcher and in a game, as an iphone in landscape. not in ctest.
cdp default http://127.0.0.1:9413, out default a new temp folder (the frames, as json).

  -h, --help  this text

environment:
  E2E_GAME     the game (default rikn)
  E2E_NOTAPS   leave out part 1 (the taps at known points)
  E2E_NOMAGIC  leave out part 3 (ric's magic)

example:
  python3 tools/serve.py 8913 build/web/dist &
  chrome --headless=new --mute-audio --remote-debugging-port=9413 --user-data-dir=/tmp/tf about:blank &
  node tests/web/touchfast_e2e.js http://127.0.0.1:8913`);
  process.exit(0);
}
const assert = require('assert');
const fs = require('fs');
const path = require('path');

const BASE = process.argv[2];
const CDP = process.argv[3] || 'http://127.0.0.1:9413';
const OUT = process.argv[4] || fs.mkdtempSync(path.join(require('os').tmpdir(), 'touchfast-e2e-'));
const GAME = process.env.E2E_GAME || 'rikn';
if (!BASE) {
  console.error('usage: node touchfast_e2e.js BASE_URL [CDP_URL] [OUT_DIR]');
  process.exit(2);
}
// an iphone 13 on its side
let W = 844, H = 390, DPR = 3;
const UA = 'Mozilla/5.0 (iPhone; CPU iPhone OS 17_0 like Mac OS X) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/17.0 Mobile/15E148 Safari/604.1';
const DEVICES = [['iphone landscape', 844, 390, 3], ['iphone portrait', 390, 844, 3], ['ipad landscape', 1180, 820, 2], ['ipad portrait', 820, 1180, 2]];
async function device(w, h, dpr) {
  W = w, H = h, DPR = dpr;
  await send('Emulation.setDeviceMetricsOverride', { width: W, height: H, deviceScaleFactor: DPR, mobile: true });
}
// the css point over the middle of picture pixel gx, gy (the inverse of the page's mapping)
const cssOf = (gx, gy) => ev(`(() => {
  const b = Module.canvas.getBoundingClientRect(), p = Module.picture;
  return { x: b.left + (p[0] + (${gx} + 0.5) * p[2] / 800) * b.width / p[4], y: b.top + (p[1] + (${gy} + 0.5) * p[3] / 600) * b.height / p[5] };
})()`);
// a tap over picture pixel gx, gy; returns the pixel under where the touch really came (the browser takes whole
// css pixels: on a phone a game pixel is less than one), by the page's mapping of the canvas to the picture
async function tap(gx, gy) {
  const c = await cssOf(gx, gy);
  await ev(`self.__tapAt = null, window.addEventListener('touchstart', (e) => {
    const t = e.touches[0], b = Module.canvas.getBoundingClientRect(), p = Module.picture;
    const dx = (t.clientX - b.left) * p[4] / b.width, dy = (t.clientY - b.top) * p[5] / b.height;
    self.__tapAt = [Math.floor((dx - p[0]) * 800 / p[2]), Math.floor((dy - p[1]) * 600 / p[3])];
  }, { capture: true, passive: true, once: true }), 1`);
  await touch('touchStart', c);
  await sleep(40);
  await touch('touchEnd');
  await sleep(150);
  const at = await ev('self.__tapAt');
  assert.ok(at && Math.abs(at[0] - gx) <= 1 && Math.abs(at[1] - gy) <= 1, `the touch for ${gx},${gy} came at ${at}`);
  return at;
}
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const log = (...a) => console.log('[e2e]', ...a);

let ws, seq = 0;
const waiting = new Map();
function send(method, params = {}) {
  const id = ++seq;
  ws.send(JSON.stringify({ id, method, params }));
  return new Promise((res, rej) => {
    const timer = setTimeout(() => { waiting.delete(id); rej(new Error(method + ': no answer')); }, 60000);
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
    await sleep(50);
  }
}
const touch = (type, f) => send('Input.dispatchTouchEvent', { type, touchPoints: f ? [{ x: f.x, y: f.y, id: 1, radiusX: 5, radiusY: 5, force: 1 }] : [] });

// every frame: where the finger is (game pixels, as the page maps it) and where the hand is. HAND is an expression
// giving [x, y] or null
function recorder(hand) {
  return `(() => {
    const at = (t) => {
      const b = Module.canvas.getBoundingClientRect(), p = Module.picture;
      const dx = (t.clientX - b.left) * p[4] / b.width, dy = (t.clientY - b.top) * p[5] / b.height;
      return [Math.floor((dx - p[0]) * 800 / p[2]), Math.floor((dy - p[1]) * 600 / p[3])];
    };
    self.__finger = null;
    self.__frames = [];
    const f = (e) => { self.__finger = e.touches.length ? at(e.touches[0]) : null; };
    ['touchstart', 'touchmove', 'touchend'].forEach((t) => window.addEventListener(t, f, { capture: true, passive: true }));
    const tick = () => {
      if (self.__frames.length < 2000) self.__frames.push([performance.now(), self.__finger, ${hand}]);
      requestAnimationFrame(tick);
    };
    requestAnimationFrame(tick);
    return 1;
  })()`;
}

// a finger landing at x, y (css pixels) and right away moving dx a frame for n frames, then lifting there
async function fastDrag(x, y, dx, n) {
  await ev('self.__frames.length = 0, 1');
  const f = { x, y };
  await touch('touchStart', f);
  for (let i = 0; i < n; i++) {
    await sleep(16);
    f.x += dx;
    await touch('touchMove', f);
  }
  await sleep(300);
  await touch('touchEnd');
  await sleep(300);
  return ev('self.__frames.splice(0)');
}

// from the first frame the hand is off the landing on, as long as the finger is down: never back at the landing,
// never behind the finger by more than a few of its steps
function check(frames, what) {
  const down = frames.filter((r) => r[1] && r[2]);
  assert.ok(down.length > 10, what + ': frames with the finger down: ' + down.length);
  const land = down[0][1];
  let off = false, worst = 0;
  for (const [t, finger, hand] of down) {
    if (hand[0] > land[0] + 12) off = true;
    if (off) assert.ok(hand[0] > land[0] + 6, `${what}: the hand back at the landing ${land} at ${t.toFixed(0)} ms: ${hand} (finger ${finger})`);
    worst = Math.max(worst, finger[0] - hand[0]);
  }
  assert.ok(off, what + ': the hand never left the landing');
  log(what + ': the hand never went back, at most ' + worst + ' px behind the finger');
  return worst;
}

(async () => {
  const tab = await (await fetch(CDP + '/json/new?about:blank', { method: 'PUT' })).json();
  ws = new WebSocket(tab.webSocketDebuggerUrl);
  await new Promise((r, j) => { ws.onopen = r; ws.onerror = j; });
  ws.onmessage = (m) => {
    const d = JSON.parse(m.data);
    if (d.id && waiting.has(d.id)) {
      const w = waiting.get(d.id);
      waiting.delete(d.id);
      d.error ? w.rej(new Error(w.method + ': ' + d.error.message)) : w.res(d.result);
    }
  };
  let failed = false;
  try {
    await send('Page.enable');
    await send('Runtime.enable');
    await send('Emulation.setUserAgentOverride', { userAgent: UA, platform: 'iPhone' });
    await send('Emulation.setDeviceMetricsOverride', { width: W, height: H, deviceScaleFactor: DPR, mobile: true });
    await send('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 5 });

    // 1. taps at known points: exactly there, every device shape, fit and integer
    for (const scaling of process.env.E2E_NOTAPS ? [] : [1, 0]) {
      await send('Page.navigate', { url: 'about:blank' });
      await sleep(100);
      await send('Page.navigate', { url: BASE + '/?nosw' });
      await sleep(300);
      await ev(`localStorage.setItem('bloomooSettings', JSON.stringify({ scaling: ${scaling} })), 1`);
      for (const [name, w, h, dpr] of DEVICES) {
        await device(w, h, dpr);
        await send('Page.navigate', { url: BASE + '/?nosw' });
        await until('typeof Module !== "undefined" && Module.canvas && Module.canvas.width > 400 && !!Module.gameChosen && Module.pictureShown', 60000, 'the launcher drawn');
        await sleep(400);
        for (const [gx, gy] of [[20, 20], [400, 300], [779, 41], [123, 577], [650, 450]]) {
          const at = await tap(gx, gy);
          const m = await ev('Module.launcherMouse && Module.launcherMouse.slice()');
          assert.deepStrictEqual(m, at, `${name}, ${scaling ? 'fit' : 'integer'}: a tap at ${at} put the hand at ${m}`);
        }
        log(`${name}, ${scaling ? 'fit' : 'integer'}: taps exactly under the finger`);
      }
    }
    await device(844, 390, 3);

    // 2. a fast drag, the launcher
    await send('Page.navigate', { url: BASE + '/?nosw' });
    await until('typeof Module !== "undefined" && Module.canvas && Module.canvas.width > 400 && !!Module.gameChosen && Module.pictureShown', 60000, 'the launcher drawn');
    await sleep(500);
    await ev(recorder('Module.launcherMouse && Module.launcherMouse[0] > -1000 ? Module.launcherMouse.slice() : null'));
    // across the empty top of the picture, left to right
    let frames = await fastDrag(W * 0.3, H * 0.08, 14, 20);
    fs.writeFileSync(path.join(OUT, 'launcher.json'), JSON.stringify(frames));
    check(frames, 'launcher');

    // and in a game
    await send('Page.navigate', { url: BASE + '/?nosw&game=' + GAME });
    await sleep(300);
    await until('typeof Module !== "undefined" && Module.gameMs > 6000 && !!Module.picture && !!Module._bloomoo_mouse_at', 120000, 'the game running');
    await ev(recorder('(() => { const m = Module._bloomoo_mouse_at(); return m < 0 ? null : [m >> 16, m & 0xffff]; })()'));
    for (let i = 0; i < 3; i++) {
      frames = await fastDrag(W * 0.3, H * (0.3 + 0.15 * i), 14, 20);
      fs.writeFileSync(path.join(OUT, `game-${i}.json`), JSON.stringify(frames));
      check(frames, `${GAME} drag ${i + 1}`);
      await sleep(500);
    }

    // 3. ric's magic: the wand under each tap
    if (!process.env.E2E_NOMAGIC) {
      await send('Page.navigate', { url: BASE + '/?nosw&game=ric' });
      await sleep(300);
      await until('typeof Module !== "undefined" && Module.gameMs > 6000 && !!Module.picture && !!Module._bloomoo_var_int', 120000, 'ric running');
      await ev("Module.ccall('bloomoo_goto', null, ['string'], ['MAGIC']), 1");
      const vx = "Module.ccall('bloomoo_var_int', 'number', ['string'], ['VARICURSORX'])";
      const vy = "Module.ccall('bloomoo_var_int', 'number', ['string'], ['VARICURSORY'])";
      await until(`${vx} !== -99999`, 30000, 'magic entered');
      await sleep(3000);
      for (const [gx, gy] of [[600, 150], [200, 400], [420, 330], [700, 500]]) {
        const t = await tap(gx, gy);
        const at = [await ev(vx), await ev(vy)];
        assert.deepStrictEqual(at, t, `magic: a tap at ${t} put the wand at ${at}`);
      }
      log('magic: the wand under every tap');

      // 4. the same scene with a desktop mouse: the pointer locked at a click, the wand moved by the moves (as a
      // mouse under SetCursorPos), the engine's mouse back at the middle after each; let go for the save box and
      // for another scene
      // a desktop page of its own (a page loaded as a touch screen takes no mouse)
      await send('Emulation.setTouchEmulationEnabled', { enabled: false });
      await send('Emulation.setDeviceMetricsOverride', { width: 1200, height: 900, deviceScaleFactor: 1, mobile: false });
      await send('Emulation.setUserAgentOverride', { userAgent: '' });
      await send('Page.navigate', { url: 'about:blank' });
      await sleep(100);
      await send('Page.navigate', { url: BASE + '/?nosw&game=ric' });
      await sleep(300);
      await until('typeof Module !== "undefined" && Module.gameMs > 6000 && !!Module.picture && !!Module._bloomoo_var_int', 120000, 'ric running');
      await ev("Module.ccall('bloomoo_goto', null, ['string'], ['MAGIC']), 1");
      await until(`${vx} !== -99999`, 30000, 'magic entered');
      await sleep(3000);
      const mouse = (type, x, y, more = {}) => send('Input.dispatchMouseEvent', Object.assign({ type, x, y, button: 'none' }, more));
      const locked = () => ev('!!document.pointerLockElement');
      await send('Page.bringToFront');
      await mouse('mouseMoved', 600, 450);
      await sleep(300);
      await until('Module.pointerLockWanted === 1', 5000, 'the lock wanted in magic');
      await mouse('mousePressed', 600, 450, { button: 'left', clickCount: 1 });
      await mouse('mouseReleased', 600, 450, { button: 'left', clickCount: 1 });
      await sleep(400);
      assert.ok(await locked(), 'magic: the pointer locked at the click');
      const k = await ev('(() => { const b = Module.canvas.getBoundingClientRect(), p = Module.picture; return 800 * p[4] / (p[2] * b.width); })()');
      const w0 = [await ev(vx), await ev(vy)];
      let x = 600;
      for (let i = 0; i < 6; i++) {
        x += 15;
        await mouse('mouseMoved', x, 450);
        await sleep(60);
      }
      await sleep(200);
      const w1 = [await ev(vx), await ev(vy)];
      const want = Math.min(800, w0[0] + 90 * k);
      assert.ok(Math.abs(w1[0] - want) <= 2 && w1[1] === w0[1], `magic: a mouse moved the wand from ${w0} to ${w1}, ${want} wanted`);
      assert.deepStrictEqual(await ev('(m => [m >> 16, m & 0xffff])(Module._bloomoo_mouse_at())'), [400, 300], 'magic: the mouse back at the warp');
      await ev('Module.showSaveBox(), 1');
      await sleep(300);
      assert.ok(!(await locked()), 'magic: the save box lets go of the pointer');
      await ev('document.querySelector("#savebox .close").click(), 1');
      await until('Module.pointerLockWanted === 1', 5000, 'the lock wanted again once the box is closed');
      await ev("Module.ccall('bloomoo_goto', null, ['string'], ['START']), 1");
      await until('Module.pointerLockWanted === 0', 10000, 'the lock let go out of magic');
      await sleep(300);
      assert.ok(!(await locked()), 'out of magic: the pointer free');
      log('magic: a mouse locked, moving the wand by its moves; free for the save box and another scene');
    }
  } catch (e) {
    failed = true;
    console.error('[e2e] FAIL', e.message);
  }
  log('frames in', OUT);
  try { await fetch(CDP + '/json/close/' + tab.id); } catch (e) {}
  ws.close();
  process.exit(failed ? 1 : 0);
})();
