// a save state's mouse on the web, end to end (not part of ctest): the state keeps where the game's mouse was
// (state.json mouseX / mouseY) for the desktop app, which warps there; a page with a mouse leaves the game's mouse
// where its pointer is, a touch screen's (no mouse) puts it at the state's point: saved at one
// point, the pointer elsewhere, loaded: the game's mouse at the pointer (mouse) or the saved point (touch) from the
// first frame
//   python3 tools/serve.py 8915 build/web/dist &
//   chrome --headless=new --mute-audio --remote-debugging-port=9415 --user-data-dir=/tmp/sm about:blank &
//   node tests/web/statemouse_e2e.js http://127.0.0.1:8915 [http://127.0.0.1:9415]
'use strict';
if (process.argv.includes('--help') || process.argv.includes('-h')) {
  console.log(`usage: node tests/web/statemouse_e2e.js BASE_URL [CDP_URL]
a save state's mouse after a load on the web: a mouse page keeps the pointer, a touch page lands at the saved point.
not in ctest. cdp default http://127.0.0.1:9415.

  -h, --help  this text

environment:
  E2E_GAME  the game (default rikn)

example:
  python3 tools/serve.py 8915 build/web/dist &
  chrome --headless=new --mute-audio --remote-debugging-port=9415 --user-data-dir=/tmp/sm about:blank &
  node tests/web/statemouse_e2e.js http://127.0.0.1:8915`);
  process.exit(0);
}
const assert = require('assert');

const BASE = process.argv[2];
const CDP = process.argv[3] || 'http://127.0.0.1:9415';
const GAME = process.env.E2E_GAME || 'rikn';
if (!BASE) {
  console.error('usage: node statemouse_e2e.js BASE_URL [CDP_URL]');
  process.exit(2);
}
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const log = (...a) => console.log('[e2e]', ...a);

let ws, seq = 0;
const waiting = new Map();
function send(method, params = {}) {
  const id = ++seq;
  ws.send(JSON.stringify({ id, method, params }));
  return new Promise((res, rej) => {
    const timer = setTimeout(() => { waiting.delete(id); rej(new Error(method + ': no answer')); }, 120000);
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
const mouseAt = () => ev('(m => m < 0 ? null : [m >> 16, m & 0xffff])(Module._bloomoo_mouse_at())');
// the css point over the middle of picture pixel gx, gy
const cssOf = (gx, gy) => ev(`(() => {
  const b = Module.canvas.getBoundingClientRect(), p = Module.picture;
  return { x: b.left + (p[0] + (${gx} + 0.5) * p[2] / 800) * b.width / p[4], y: b.top + (p[1] + (${gy} + 0.5) * p[3] / 600) * b.height / p[5] };
})()`);
const move = (c) => send('Input.dispatchMouseEvent', { type: 'mouseMoved', x: c.x, y: c.y, button: 'none' });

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
    for (const touch of [false, true]) {
      const what = touch ? 'touch' : 'mouse';
      if (touch) {
        await send('Emulation.setDeviceMetricsOverride', { width: 844, height: 390, deviceScaleFactor: 3, mobile: true });
        await send('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 5 });
      } else {
        await send('Emulation.setDeviceMetricsOverride', { width: 1200, height: 900, deviceScaleFactor: 1, mobile: false });
      }
      await send('Page.bringToFront');
      await send('Page.navigate', { url: 'about:blank' });
      await sleep(100);
      await send('Page.navigate', { url: BASE + '/?nosw&game=' + GAME + (process.env.E2E_QUERY || '') });
      await sleep(300);
      await until('typeof Module !== "undefined" && Module.gameMs > 6000 && !!Module.picture && self.BloomooSaves && BloomooSaves.page && BloomooSaves.page.sem', 180000, what + ': the game running');
      // a mouse moves, a finger taps (somewhere with nothing to click: the top left corner's empty row)
      const point = async (gx, gy) => {
        const c = await cssOf(gx, gy);
        if (!touch) return move(c);
        await send('Input.dispatchTouchEvent', { type: 'touchStart', touchPoints: [{ x: c.x, y: c.y, id: 1 }] });
        await sleep(40);
        await send('Input.dispatchTouchEvent', { type: 'touchEnd', touchPoints: [] });
      };
      const at = (p) => `(m => Math.abs((m >> 16) - ${p[0]}) <= 1 && Math.abs((m & 0xffff) - ${p[1]}) <= 1)(Module._bloomoo_mouse_at())`;
      // the save box with a mouse: opened, the pointer moved far over it, closed: the game's mouse is at the
      // pointer on the next frames, not where it was before the box (on the page sdl hears the moves over the box
      // too; MouseKeep makes sure of it at the close)
      if (!touch) {
        await move(await cssOf(100, 100));
        await until(at([100, 100]), 10000, 'mouse: the mouse at 100,100');
        await ev('Module.showSaveBox(), 1');
        await until('!!document.querySelector("#savebox .close")', 5000, 'the box open');
        const far = [700, 520];
        await move(await cssOf(far[0], far[1]));
        await sleep(200);
        await ev('document.querySelector("#savebox .close").click(), 1');
        await until(at(far), 5000, "mouse: the game's mouse at the pointer once the box closed");
        log("mouse: the box closed, the game's mouse at the pointer " + far);
      }
      const saved = [313, 211];
      await point(saved[0], saved[1]);
      await until(at(saved), 10000, what + ': the mouse at the saved point');
      const len = await ev(`BloomooSaves.page.sem.save().then((row) => BloomooSaves.page.sem.zip(row.id)).then((z) => { self.__zip = z; return z.length; })`);
      assert.ok(len > 0, what + ': a state saved');
      // the pointer goes elsewhere, the state loads. a mouse's is over the note's box in the middle: the note is over
      // the kept cursor there
      const away = touch ? [640, 470] : [400, 300];
      await point(away[0], away[1]);
      await until(at(away), 10000, what + ': the mouse away');
      await ev('delete Module.semStateLoaded, 1');
      // the cursor kept with the state (cursor.webp): over every darkened picture of the load and in
      // the one the page holds over the restart, where the started game shows its own: the pointer less its hot point
      // with a mouse, the state's place on a touch screen. taken as the held picture goes up
      await ev(`(() => {
        self.bloomooDimFrames = [0, 0];
        self.bloomooKeptCursor = null;
        self.bloomooWatchLoading = 1;
        self.__held = null;
        const o = new MutationObserver(() => {
          const c = document.getElementById('pictureHeld');
          if (!c || self.__held) return;
          const p = Module.picture, at = self.bloomooLoadingPicture;
          self.__held = { w: c.width, h: c.height, data: Array.from(c.getContext('2d').getImageData(0, 0, c.width, c.height).data),
            pic: p ? Array.from(p) : null, engine: at ? Array.from(at) : null,
            kept: self.bloomooKeptCursor, frames: self.bloomooDimFrames.slice() };
          o.disconnect();
        });
        o.observe(document.documentElement, { childList: true });
        return 1;
      })()`);
      const refused = await ev('BloomooSaves.page.sem.load(self.__zip).then(() => "", (e) => String(e.message))');
      assert.strictEqual(refused, '', what + ': the game takes the state');
      await until('Module.semStateLoaded && Module._bloomoo_mouse_at && Module._bloomoo_mouse_at() >= 0', 300000, what + ': started from the state');
      const kept = await ev(`BloomooSaves.page.sem.read(self.__zip).then(async (s) => {
        const b = await createImageBitmap(new Blob([s.cursor], { type: 'image/webp' }), { premultiplyAlpha: 'none', colorSpaceConversion: 'none' });
        const c = new OffscreenCanvas(b.width, b.height), x = c.getContext('2d');
        x.drawImage(b, 0, 0);
        return { w: b.width, h: b.height, rgba: Array.from(x.getImageData(0, 0, b.width, b.height).data), m: [s.meta.cursorX, s.meta.cursorY, s.meta.cursorHotX, s.meta.cursorHotY] };
      })`);
      const held = await until('self.__held', 5000, what + ': the held picture');
      assert.ok(held.frames[0] > 0 && held.frames[1] === held.frames[0], `${what}: the kept cursor on every darkened picture (${held.frames})`);
      const [cx, cy, hx, hy] = kept.m;
      const target = touch ? [cx, cy] : [away[0] - hx, away[1] - hy];
      assert.deepStrictEqual(held.kept.slice(0, 2), target, what + ': the kept cursor at ' + target);
      // the engine's darkened picture: the cursor's solid pixels there as kept (on the game's 16 bits)
      // where it is under the note's box (its 138 x 18 in the middle) only the box's colours show: its dark box, white
      // letters, their black shadow (0x2104, 0xffff, 0 on the game's 16 bits)
      let solid = 0, same = 0, near = 0, underNote = 0, noteOver = 0;
      for (let y = 0; y < kept.h; y++)
        for (let x = 0; x < kept.w; x++) {
          const i = (y * kept.w + x) * 4;
          if (kept.rgba[i + 3] !== 255) continue;
          const tx = target[0] + x, ty = target[1] + y;
          if (tx < 0 || ty < 0 || tx >= 800 || ty >= 600) continue;
          if (tx >= 331 && tx < 469 && ty >= 291 && ty < 309) {
            underNote++;
            const p = held.engine[ty * 800 + tx];
            if (p === 0x2104 || p === 0xffff || p === 0) noteOver++;
            continue;
          }
          solid++;
          const p = held.engine[ty * 800 + tx];
          if ((p >> 11) === kept.rgba[i] >> 3 && ((p >> 5) & 63) === kept.rgba[i + 1] >> 2 && (p & 31) === kept.rgba[i + 2] >> 3) same++;
          // the held canvas, the picture as presented (scaled): near the cursor's colour at that point
          const P = held.pic, hxp = Math.floor(P[0] + (tx + 0.5) * P[2] / 800), hyp = Math.floor(P[1] + (ty + 0.5) * P[3] / 600), j = (hyp * held.w + hxp) * 4;
          if (Math.abs(held.data[j] - kept.rgba[i]) + Math.abs(held.data[j + 1] - kept.rgba[i + 1]) + Math.abs(held.data[j + 2] - kept.rgba[i + 2]) < 90) near++;
        }
      log(`${what}: kept cursor ${kept.w}x${kept.h} at ${target}: ${same} of ${solid} solid px in the darkened picture as kept (${noteOver} of ${underNote} under the note's box the box's), ${near} near in the held one; ${held.frames[1]} of ${held.frames[0]} darkened pictures with it`);
      assert.ok(solid >= 20 && same === solid, what + ': the kept cursor over the dim');
      if (!touch) assert.ok(underNote >= 20 && noteOver === underNote, what + ': the note over the kept cursor');
      assert.ok(near >= 0.7 * solid, what + ': the kept cursor in the held picture');
      const first = await mouseAt();
      await sleep(1000);
      const later = await mouseAt();
      // a page with a mouse leaves the game's mouse where its pointer is; a touch screen's goes to the state's point
      // (the touch case changed: there is no pointer to keep)
      const want = touch ? saved : away;
      assert.ok(Math.abs(first[0] - want[0]) <= 1 && Math.abs(first[1] - want[1]) <= 1, `${what}: the game's mouse at ${want} after the load, not ${first}`);
      assert.deepStrictEqual(later, first, what + ': and there with no move');
      log(`${what}: after the load the game's mouse is at ${first} (${touch ? 'the saved point' : 'the pointer'})`);
      if (touch) {
        // the box's own load, a finger's tap on the slot's "load":
        // the state's point from the first frame of
        // the game started from it and on every frame after, until a finger moves it; the next tap moves it at once
        const before = [520, 140];
        await point(before[0], before[1]);
        await until(at(before), 10000, 'touch: the mouse at the tap before the box');
        // the box as a phone opens it: four fingers landing together on the picture and lifting (web/joystick.js,
        // pointers.cpp: the save box)
        const fingers = [];
        for (const [gx, gy] of [[250, 250], [330, 250], [410, 250], [490, 250]]) fingers.push(await cssOf(gx, gy));
        await send('Input.dispatchTouchEvent', { type: 'touchStart', touchPoints: fingers.map((c, i) => ({ x: c.x, y: c.y, id: 10 + i })) });
        await sleep(60);
        await send('Input.dispatchTouchEvent', { type: 'touchEnd', touchPoints: [] });
        await until('!!document.querySelector("#savebox .states .sl")', 10000, 'touch: the box with its slots, opened by four fingers');
        await sleep(300);
        const load = await ev(`(() => {
          const b = Array.from(document.querySelectorAll('#savebox .states button.sl')).find((e) => e.textContent === 'Load');
          const r = b.getBoundingClientRect();
          return { x: r.left + r.width / 2, y: r.top + r.height / 2 };
        })()`);
        await ev('delete Module.semStateLoaded, 1');
        await send('Input.dispatchTouchEvent', { type: 'touchStart', touchPoints: [{ x: load.x, y: load.y, id: 2 }] });
        await sleep(40);
        await send('Input.dispatchTouchEvent', { type: 'touchEnd', touchPoints: [] });
        await until('Module.semStateLoaded && Module._bloomoo_mouse_at && Module._bloomoo_mouse_at() >= 0', 300000, 'touch: started from the box\'s load');
        // what a phone's browser may still hand the picture of a touch that never landed on it (the finger on the
        // box's "load" lifting once the box has gone, ios): a touch pointer's release over the canvas, at the tap
        // before the box. sdl makes a landing of it (SDL_SendTouchMotion: a finger it does not know goes down);
        // nothing of it may move the game's mouse
        // (and one at the tap before the box)
        const stray = (c, id) => ev(`(() => {
          for (const type of ['pointermove', 'pointerup'])
            Module.canvas.dispatchEvent(new PointerEvent(type, { pointerType: 'touch', pointerId: ${id}, isPrimary: true, clientX: ${c.x}, clientY: ${c.y},
              button: type === 'pointerup' ? 0 : -1, buttons: 0, bubbles: true }));
          return 1;
        })()`);
        await stray(load, 77);
        await sleep(100);
        await stray(await cssOf(before[0], before[1]), 78);
        // every frame for two seconds
        const seen = await ev(`new Promise((res) => {
          const out = [], t0 = performance.now();
          const f = () => { out.push(Module._bloomoo_mouse_at()); performance.now() - t0 < 2000 ? requestAnimationFrame(f) : res(out); };
          requestAnimationFrame(f);
        })`);
        const off = seen.map((m) => [m >> 16, m & 0xffff]).filter((m) => Math.abs(m[0] - saved[0]) > 1 || Math.abs(m[1] - saved[1]) > 1);
        log(`touch, the box's load: ${seen.length} frames after it, ${off.length} with the mouse off the saved point ${saved}${off.length ? ' (' + off[0] + ')' : ''}`);
        assert.ok(seen.length >= 30, 'touch: frames after the box\'s load');
        assert.deepStrictEqual(off, [], "touch: the game's mouse at the saved point on every frame after the box's load");
        // the next tap: the mouse there at once
        const next = [210, 380];
        await point(next[0], next[1]);
        await until(at(next), 3000, 'touch: the next tap moves the mouse');
        log('touch: the next tap after the load moves the mouse to ' + next);
      }
      if (touch) await send('Emulation.setTouchEmulationEnabled', { enabled: false });
    }
  } catch (e) {
    failed = true;
    console.error('[e2e] FAIL', e.message);
  }
  try { await fetch(CDP + '/json/close/' + tab.id); } catch (e) {}
  ws.close();
  process.exit(failed ? 1 : 0);
})();
