// the save box's slot "load" on the web, end to end (not part of ctest): with 1, 2, 3 and 5 states (the list scrolls
// from 3 on, two and a half rows in view) a mouse's click and a finger's tap on a slot's "load" load that state, the
// finger wobbling a pixel or two as a real one does; with 5 the list scrolled to its end first.
// chrome over its devtools port, and
// webkit too when playwright-core is at hand (PLAYWRIGHT_CORE=path of its package)
//   python3 tools/serve.py 8915 build/web/dist &
//   chrome --headless=new --mute-audio --remote-debugging-port=9415 --user-data-dir=/tmp/sl about:blank &
//   node tests/web/stateload_e2e.js http://127.0.0.1:8915 [http://127.0.0.1:9415]
'use strict';
if (process.argv.includes('--help') || process.argv.includes('-h')) {
  console.log(`usage: node tests/web/stateload_e2e.js BASE_URL [CDP_URL]
the save box's slot "load" with 1, 2, 3 and 5 states, a mouse's click and a finger's tap, in chrome (cdp default
http://127.0.0.1:9415) and, with PLAYWRIGHT_CORE set to a playwright-core package (and WEBKIT_PATH to its webkit
when the revision differs), in webkit. not in ctest.

  -h, --help  this text

environment:
  E2E_GAME        the game (default rikn)
  COUNTS          the numbers of states (default 1,2,3,5)
  PLAYWRIGHT_CORE playwright-core's folder: webkit as well
  WEBKIT_PATH     webkit's executable for it
  CHROME=0        webkit alone`);
  process.exit(0);
}
const assert = require('assert');
const BASE = process.argv[2];
const CDP = process.argv[3] || 'http://127.0.0.1:9415';
const GAME = process.env.E2E_GAME || 'rikn';
const COUNTS = (process.env.COUNTS || '1,2,3,5').split(',').map(Number);
if (!BASE) {
  console.error('usage: node stateload_e2e.js BASE_URL [CDP_URL]');
  process.exit(2);
}
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const log = (...a) => console.log('[e2e]', ...a);

// what each browser does: ev (an expression's value), touch (a finger's tap with a wobble at x, y), click
async function chromeDriver(touch) {
  const tab = await (await fetch(CDP + '/json/new?about:blank', { method: 'PUT' })).json();
  const ws = new WebSocket(tab.webSocketDebuggerUrl);
  await new Promise((r, j) => { ws.onopen = r; ws.onerror = j; });
  let seq = 0;
  const waiting = new Map();
  ws.onmessage = (m) => {
    const d = JSON.parse(m.data);
    if (d.id && waiting.has(d.id)) {
      const w = waiting.get(d.id);
      waiting.delete(d.id);
      d.error ? w.rej(new Error(w.method + ': ' + d.error.message)) : w.res(d.result);
    }
  };
  const send = (method, params = {}) => new Promise((res, rej) => {
    const id = ++seq;
    waiting.set(id, { res, rej, method });
    ws.send(JSON.stringify({ id, method, params }));
  });
  await send('Page.enable');
  await send('Runtime.enable');
  if (touch) {
    await send('Emulation.setDeviceMetricsOverride', { width: 844, height: 390, deviceScaleFactor: 3, mobile: true });
    await send('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 5 });
  } else {
    await send('Emulation.setDeviceMetricsOverride', { width: 1200, height: 900, deviceScaleFactor: 1, mobile: false });
  }
  return {
    name: 'chrome',
    async go(url) { await send('Page.navigate', { url }); },
    async ev(expr) {
      const r = await send('Runtime.evaluate', { expression: expr, awaitPromise: true, returnByValue: true });
      if (r.exceptionDetails) throw new Error(expr.slice(0, 80) + ': ' + JSON.stringify(r.exceptionDetails).slice(0, 300));
      return r.result.value;
    },
    async tap(x, y) {
      await send('Input.dispatchTouchEvent', { type: 'touchStart', touchPoints: [{ x, y, id: 1 }] });
      await sleep(30);
      await send('Input.dispatchTouchEvent', { type: 'touchMove', touchPoints: [{ x: x + 1, y: y + 2, id: 1 }] });
      await sleep(30);
      await send('Input.dispatchTouchEvent', { type: 'touchEnd', touchPoints: [] });
    },
    async click(x, y) {
      await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y });
      await send('Input.dispatchMouseEvent', { type: 'mousePressed', x, y, button: 'left', clickCount: 1 });
      await send('Input.dispatchMouseEvent', { type: 'mouseReleased', x, y, button: 'left', clickCount: 1 });
    },
    async close() {
      try { await fetch(CDP + '/json/close/' + tab.id); } catch (e) {}
      ws.close();
    },
  };
}
let webkit = null;
async function webkitDriver(touch) {
  if (!webkit) webkit = await require(process.env.PLAYWRIGHT_CORE).webkit.launch(process.env.WEBKIT_PATH ? { executablePath: process.env.WEBKIT_PATH } : {});
  const ctx = await webkit.newContext(touch ? { viewport: { width: 844, height: 390 }, deviceScaleFactor: 2, hasTouch: true, isMobile: true } : { viewport: { width: 1200, height: 900 } });
  const page = await ctx.newPage();
  return {
    name: 'webkit',
    async go(url) { await page.goto(url); },
    async ev(expr) { return page.evaluate(expr); },
    // playwright's webkit has a tap only (no moves between)
    async tap(x, y) { await page.touchscreen.tap(x, y); },
    async click(x, y) { await page.mouse.click(x, y); },
    async close() { await ctx.close(); },
  };
}

async function run(make, touch) {
  const d = await make(touch);
  const what = `${d.name} ${touch ? 'touch' : 'mouse'}`;
  const until = async (expr, ms, why) => {
    const t0 = Date.now();
    for (;;) {
      let v = null;
      try { v = await d.ev(expr); } catch (e) {}
      if (v) return v;
      if (Date.now() - t0 > ms) throw new Error(what + ': timed out: ' + (why || expr));
      await sleep(50);
    }
  };
  try {
    await d.go(BASE + '/?nosw&game=' + GAME);
    await until('typeof Module !== "undefined" && Module.gameMs > 6000 && !!Module.picture && self.BloomooSaves && BloomooSaves.page && BloomooSaves.page.sem', 180000, 'the game running');
    for (const n of COUNTS) {
      // n states in the box's store, the newest first in its list
      await d.ev(`(async () => {
        const sem = BloomooSaves.page.sem;
        for (const r of await sem.list()) await sem.remove(r.id);
        for (let i = 0; i < ${n}; i++) await sem.save();
        return (await sem.list()).length;
      })()`);
      await d.ev(`Module.showSaveBox(${touch ? '"touch"' : ''}), 1`);
      await until(`document.querySelectorAll('#savebox .states button.sl').length === ${n}`, 10000, n + ' slots in the box');
      await sleep(300);
      // the slot's load: the first one; with the list scrolled, the last one at its end
      const scrolls = await d.ev(`(() => { const s = document.querySelector('#savebox .states'); return s.scrollHeight - s.clientHeight; })()`);
      const which = n >= 5 ? n - 1 : 0;
      if (n >= 5) {
        assert.ok(scrolls > 1, `${what}: ${n} states scroll`);
        await d.ev(`(document.querySelector('#savebox .states').scrollTop = 1e6, 1)`);
        await sleep(200);
      }
      const r = await d.ev(`(() => {
        const b = document.querySelectorAll('#savebox .states button.sl')[${which}], q = b.getBoundingClientRect();
        return { x: q.left + q.width / 2, y: q.top + q.height / 2 };
      })()`);
      // a real finger's wobble on the button, as the page's own handler takes it (index.html: ios gives a touch whose
      // move was cancelled no click; neither browser here hands over a move that small): not cancelled; a swipe on
      // a list with nowhere to go is
      let wobble = null;
      if (touch) wobble = await d.ev(`(() => {
        if (typeof TouchEvent === 'undefined' || typeof Touch === 'undefined') return null;
        const b = document.querySelectorAll('#savebox .states button.sl')[${which}];
        // (webkit has no Touch to make)
        try { new Touch({ identifier: 8, target: b, clientX: 0, clientY: 0 }); } catch (e) { return null; }
        const at = (dx, dy) => new Touch({ identifier: 9, target: b, clientX: ${r.x} + dx, clientY: ${r.y} + dy });
        const send = (type, t) => { const e = new TouchEvent(type, { touches: type === 'touchend' ? [] : [t], changedTouches: [t], targetTouches: type === 'touchend' ? [] : [t], bubbles: true, cancelable: true }); b.dispatchEvent(e); return e.defaultPrevented; };
        send('touchstart', at(0, 0));
        const small = send('touchmove', at(1, 2));
        const far = send('touchmove', at(1, 40));
        send('touchend', at(1, 40));
        return { small, far };
      })()`);
      if (wobble) {
        assert.strictEqual(wobble.small, false, `${what}: ${n} states: a wobble on "load" not cancelled`);
        if (scrolls <= 1) assert.strictEqual(wobble.far, true, `${what}: ${n} states: a swipe with nowhere to scroll cancelled`);
      }
      await d.ev('delete Module.semStateLoaded, 1');
      // the load shows at once:
      // from the click (its capture on the window, before the
      // button's own) the page's animation frames, whether the box is out of sight in each, and every picture the
      // engine hands the page to show (Module.present.upload's whole picture) with the time; the picture shown before
      // the click to see the dim against
      await d.ev(`(() => {
        const w = self.__lw = { click: 0, frames: [], shown: [], before: Module.presentPixels ? Module.presentPixels.slice() : null,
          id: document.querySelectorAll('#savebox .states button.sl')[${which}].closest('.state').semId };
        const pr = Module.present, up = pr.upload;
        let last = null;
        pr.upload = function (px) {
          // the whole picture kept for the first few, whether it is black for each
          if (w.click && px !== last) {
            let lit = 0;
            for (let i = 0; i < px.length; i += 97) if (px[i] & 0xe79c) lit++;
            w.shown.push({ t: performance.now(), px: w.shown.length < 12 ? px.slice() : new Uint16Array(0), black: lit * 50 < px.length / 97 });
          }
          last = px;
          return up.apply(this, arguments);
        };
        // a band each upload: the same picture more than once in a frame is one
        const tick = () => {
          last = null;
          const b = document.getElementById('savebox');
          w.frames.push({ t: performance.now(), hidden: !b || !b.isConnected || getComputedStyle(b).display === 'none', shown: w.shown.length });
          // (on to 30 frames after the started game said it is up)
          if (Module.semStateLoaded && !w.loadedAt) w.loadedAt = w.frames.length;
          if (w.frames.length < 900 && (!w.loadedAt || w.frames.length < w.loadedAt + 30)) requestAnimationFrame(tick);
          else pr.upload = up;
        };
        window.addEventListener('click', () => { if (!w.click) { w.click = performance.now(); requestAnimationFrame(tick); } }, { capture: true, once: true });
        return 1;
      })()`);
      touch ? await d.tap(r.x, r.y) : await d.click(r.x, r.y);
      await until('Module.semStateLoaded && !Module.saveBoxOpen', 60000, `${n} states: slot ${which + 1}'s load ${touch ? 'tapped' : 'clicked'} loads it (list ${scrolls > 1 ? 'scrolls' : 'does not scroll'})`);
      await until('Module.gameMs > 300', 60000, 'the game going on');
      await until('self.__lw.loadedAt && self.__lw.frames.length >= self.__lw.loadedAt + 30 || self.__lw.frames.length >= 900', 30000, 'the frames after the load');
      // a picture with the note: its box in the middle (138 x 18) mostly the box's colour, its letters white; the
      // dim: the rest of the picture is the one before 20% darker (565, (c * 4 + 2) / 5 a channel), but for where
      // the cursor was, or the state's own picture (screenshot.webp) darker, when it was read in time
      const seen = await d.ev(`(async () => {
        const w = self.__lw, before = w.before;
        const s = await BloomooSaves.page.sem.read(await BloomooSaves.page.sem.zip(w.id));
        let shot = null;
        if (s.screenshot) {
          const b = await createImageBitmap(new Blob([s.screenshot], { type: 'image/webp' }), { premultiplyAlpha: 'none', colorSpaceConversion: 'none' });
          const c = new OffscreenCanvas(b.width, b.height), x = c.getContext('2d');
          x.drawImage(b, 0, 0);
          const d = x.getImageData(0, 0, b.width, b.height).data;
          if (b.width === 800 && b.height === 600) {
            shot = new Uint16Array(800 * 600);
            for (let i = 0; i < shot.length; i++) shot[i] = (d[i * 4] >> 3) << 11 | (d[i * 4 + 1] >> 2) << 5 | d[i * 4 + 2] >> 3;
          }
        }
        const dim = (p) => { const r = ((p >> 11) * 4 + 2) / 5 | 0, g = (((p >> 5) & 63) * 4 + 2) / 5 | 0, b = ((p & 31) * 4 + 2) / 5 | 0; return r << 11 | g << 5 | b; };
        const noted = (px) => {
          let box = 0, white = 0;
          for (let y = 291; y < 309; y++) for (let x = 331; x < 469; x++) { const p = px[y * 800 + x]; if (p === 0x2104) box++; else if (p === 0xffff) white++; }
          return box > 1200 && white > 50;
        };
        const firstNote = w.shown.findIndex((s) => s.px.length === 800 * 600 && noted(s.px));
        const darkerOf = (from) => {
          let n = 0, all = 0;
          if (firstNote < 0 || !from || from.length !== 800 * 600) return [0, 1];
          const px = w.shown[firstNote].px;
          for (let y = 0; y < 600; y += 3) for (let x = 0; x < 800; x += 3) {
            if (x >= 331 && x < 469 && y >= 291 && y < 309) continue;
            all++;
            if (px[y * 800 + x] === dim(from[y * 800 + x])) n++;
          }
          return [n, all];
        };
        const [db, all] = darkerOf(before), [ds] = darkerOf(shot);
        const darker = Math.max(db, ds), of = db >= ds ? 'the picture before' : "the state's own picture";
        // no picture handed over from the click to the started game's going on is black
        const black = w.shown.filter((s) => s.black).length;
        const fi = (t) => w.frames.findIndex((f) => f.t >= t);
        const hid = w.frames.findIndex((f) => f.hidden);
        const at = firstNote >= 0 ? w.shown[firstNote].t : 0;
        return { frames: w.frames.length, hidden: hid, hiddenMs: hid >= 0 ? w.frames[hid].t - w.click : -1,
          note: firstNote, noteMs: at ? at - w.click : -1, noteFrame: at ? (fi(at) < 0 ? w.frames.length : fi(at)) : -1,
          darker, all, of, shown: w.shown.length, black };
      })()`);
      log(`${what}: ${n} states: the box out of sight in frame ${seen.hidden} after the click (${seen.hiddenMs.toFixed(1)} ms), the dim with its note handed to the page ${seen.noteMs.toFixed(1)} ms after it (before frame ${seen.noteFrame}), ${seen.darker} of ${seen.all} px ${seen.of} darkened; ${seen.black} of ${seen.shown} pictures since black`);
      assert.strictEqual(seen.black, 0, `${what}: ${n} states: a black picture in the load`);
      assert.ok(seen.hidden === 0, `${what}: ${n} states: the box out of sight in the first frame after the click (${seen.hidden})`);
      assert.ok(seen.note >= 0 && seen.noteFrame <= 1, `${what}: ${n} states: the dim with its note within two frames of the click (${seen.noteFrame})`);
      assert.ok(seen.darker >= 0.95 * seen.all, `${what}: ${n} states: the first dim is a picture darkened (${seen.darker} of ${seen.all})`);
      log(`${what}: ${n} states, a wobble ${wobble ? (wobble.small ? 'cancelled' : 'let be') : 'not tried'}, slot ${which + 1}'s load ${touch ? 'tapped' : 'clicked'}: loaded (the list ${scrolls > 1 ? 'scrolls' : 'does not scroll'})`);
    }
  } finally {
    await d.close();
  }
}

(async () => {
  let failed = false;
  const drivers = process.env.CHROME === '0' ? [] : [chromeDriver];
  if (process.env.PLAYWRIGHT_CORE) drivers.push(webkitDriver);
  for (const make of drivers)
    for (const touch of [false, true]) {
      try {
        await run(make, touch);
      } catch (e) {
        failed = true;
        console.error('[e2e] FAIL', e.message);
      }
    }
  if (webkit) await webkit.close();
  process.exit(failed ? 1 : 0);
})();
