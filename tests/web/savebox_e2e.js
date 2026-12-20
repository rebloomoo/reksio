// the save box (web/saves.js) on phone, tablet and desktop shaped pages, portrait and landscape (not part of ctest):
//   1. the panel is 470 css px wide where there is room, never wider than the screen, and its middle is the visual
//      viewport's middle within a pixel
//   2. a swipe on the states list scrolls the list alone: the page stays (window.scrollY 0, the visual viewport not
//      moved), and the page's guard (web/index.html) lets that move through. at the list's ends, on the backdrop and
//      on a panel with nothing to scroll the move is cancelled, so ios has nothing to hand on to the page
//   python3 tools/serve.py 8913 build/web/dist &
//   chrome --headless=new --mute-audio --remote-debugging-port=9413 --user-data-dir=/tmp/sb about:blank &
//   node tests/web/savebox_e2e.js http://127.0.0.1:8913 [http://127.0.0.1:9413]
'use strict';
if (process.argv.includes('--help') || process.argv.includes('-h')) {
  console.log(`usage: node tests/web/savebox_e2e.js BASE_URL [CDP_URL]
the save box's place, width and swipes on phone, tablet and desktop shapes. not in ctest.
cdp default http://127.0.0.1:9413.

  -h, --help  this text

example:
  python3 tools/serve.py 8913 build/web/dist &
  chrome --headless=new --mute-audio --remote-debugging-port=9413 --user-data-dir=/tmp/sb about:blank &
  node tests/web/savebox_e2e.js http://127.0.0.1:8913`);
  process.exit(0);
}
const assert = require('assert');

const BASE = process.argv[2];
const CDP = process.argv[3] || 'http://127.0.0.1:9413';
if (!BASE) {
  console.error('usage: node savebox_e2e.js BASE_URL [CDP_URL]');
  process.exit(2);
}
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const log = (...a) => console.log('[e2e]', ...a);
// name, width, height, density, a phone or tablet (touch, mobile)
const SHAPES = [['iphone portrait', 390, 844, 3, true], ['iphone landscape', 844, 390, 3, true], ['small phone', 320, 568, 2, true],
  ['ipad portrait', 820, 1180, 2, true], ['ipad landscape', 1180, 820, 2, true], ['desktop', 1440, 900, 2, false], ['desktop small', 1024, 640, 1, false]];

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
const point = (p) => [{ x: p.x, y: p.y, id: 1, radiusX: 3, radiusY: 3, force: 1 }];
// a finger from a to b in n steps; returns how many of its moves the page cancelled
async function swipe(a, b, n = 8) {
  await ev('self.__cancelled = 0, self.__moves = 0, 1');
  await send('Input.dispatchTouchEvent', { type: 'touchStart', touchPoints: point(a) });
  for (let i = 1; i <= n; i++) {
    await sleep(16);
    await send('Input.dispatchTouchEvent', { type: 'touchMove', touchPoints: point({ x: a.x + (b.x - a.x) * i / n, y: a.y + (b.y - a.y) * i / n }) });
  }
  await send('Input.dispatchTouchEvent', { type: 'touchEnd', touchPoints: [] });
  await sleep(200);
  return ev('[self.__cancelled, self.__moves]');
}
const pageStill = async (what) => {
  const at = await ev('[window.scrollX, window.scrollY, visualViewport.offsetLeft, visualViewport.offsetTop, document.scrollingElement.scrollTop]');
  assert.deepStrictEqual(at, [0, 0, 0, 0, 0], what + ': the page moved ' + at);
};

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
    await send('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 5 });
    for (const [name, w, h, dpr, mobile] of SHAPES) {
      await send('Emulation.setDeviceMetricsOverride', { width: w, height: h, deviceScaleFactor: dpr, mobile });
      await send('Page.navigate', { url: BASE + '/?nosw&game=rikn' });
      await sleep(300);
      await until('typeof Module !== "undefined" && Module.gameMs > 3000 && !!Module.showSaveBox', 120000, 'the game running');
      await ev('Module.showSaveBox(), 1');
      await until('!!document.querySelector("#savebox .panel")', 5000, 'the box open');
      await sleep(300);
      // 1. width and middle
      const g = await ev(`(() => {
        const r = document.querySelector('#savebox .panel').getBoundingClientRect(), v = visualViewport;
        return { w: r.width, cx: r.left + r.width / 2, cy: r.top + r.height / 2, vx: v.offsetLeft + v.width / 2, vy: v.offsetTop + v.height / 2, vw: v.width, h: r.height, vh: v.height };
      })()`);
      assert.ok(Math.abs(g.cx - g.vx) <= 1 && Math.abs(g.cy - g.vy) <= 1, `${name}: the panel's middle ${g.cx},${g.cy} against the screen's ${g.vx},${g.vy}`);
      assert.ok(g.w <= g.vw && g.h <= g.vh, `${name}: the panel ${g.w}x${g.h} within the screen ${g.vw}x${g.vh}`);
      if (g.vw >= 470 + 2 * 8) assert.strictEqual(g.w, 470, `${name}: 470 wide where there is room`);
      log(`${name}: ${g.w} wide, in the middle`);

      if (!mobile) {
        await ev('Module.showSaveBox && document.querySelector("#savebox .close").click(), 1');
        continue;
      }
      // 2. swipes. the list gets rows enough to scroll (the slots the box lists, as semShow lays them out) and a
      // listener after the page's guard notes what it cancelled
      await ev(`(() => {
        const st = document.querySelector('#savebox .states');
        st.style.display = '';
        st.textContent = '';
        for (let i = 0; i < 8; i++) {
          const row = document.createElement('div');
          row.className = 'state';
          row.innerHTML = '<img alt=""><div class="side"><div class="what">slot ' + i + '</div><div class="acts"><button>Load</button></div></div>';
          st.appendChild(row);
        }
        const rs = st.children;
        st.style.maxHeight = Math.round(rs[2].offsetTop - rs[0].offsetTop + rs[2].offsetHeight / 2 + 8) + 'px';
        st.scrollTop = 0;
        window.addEventListener('touchmove', (e) => { self.__moves++; if (e.defaultPrevented) self.__cancelled++; }, { passive: true });
        return 1;
      })()`);
      // a phone on its side shows the list only once the panel is scrolled to it: what of it is in view
      const lr = await ev(`(() => {
        const p = document.querySelector('#savebox .panel'), st = document.querySelector('#savebox .states');
        p.scrollTop = p.scrollHeight;
        const r = st.getBoundingClientRect(), pr = p.getBoundingClientRect();
        return { x: r.left + r.width / 2, t: Math.max(r.top, pr.top), b: Math.min(r.bottom, pr.bottom) };
      })()`);
      assert.ok(lr.b - lr.t >= 40, `${name}: the list in view (${lr.t}..${lr.b})`);
      // at its top, a finger going down: nothing above, cancelled (the panel behind it is not handed the swipe)
      let c = await swipe({ x: lr.x, y: lr.t + 10 }, { x: lr.x, y: lr.b - 5 });
      assert.strictEqual(c[0], c[1], `${name}: the list at its top, a swipe down cancelled (${c})`);
      await pageStill(name + ', list top');
      // a finger going up: the list scrolls, the page does not
      c = await swipe({ x: lr.x, y: lr.b - 5 }, { x: lr.x, y: lr.t + 5 });
      assert.strictEqual(c[0], 0, `${name}: a swipe up the list goes through (${c})`);
      const top = await ev('document.querySelector("#savebox .states").scrollTop');
      assert.ok(top > 0, `${name}: the list scrolled (${top})`);
      await pageStill(name + ', list scrolled');
      // at its bottom, a finger going up: cancelled
      await ev('(() => { const s = document.querySelector("#savebox .states"); s.scrollTop = s.scrollHeight; return 1; })()');
      await sleep(100);
      c = await swipe({ x: lr.x, y: lr.b - 5 }, { x: lr.x, y: lr.t + 5 });
      assert.strictEqual(c[0], c[1], `${name}: the list at its bottom, a swipe up cancelled (${c})`);
      await pageStill(name + ', list bottom');
      // the backdrop, both ways: cancelled
      c = await swipe({ x: 4, y: h * 0.3 }, { x: 4, y: h * 0.7 });
      assert.strictEqual(c[0], c[1], `${name}: a swipe on the backdrop cancelled (${c})`);
      c = await swipe({ x: w - 4, y: h * 0.7 }, { x: w - 4, y: h * 0.3 });
      assert.strictEqual(c[0], c[1], `${name}: a swipe up the backdrop cancelled (${c})`);
      await pageStill(name + ', backdrop');
      log(`${name}: the list scrolls alone, the page stays`);
      await ev('document.querySelector("#savebox .close").click(), 1');
    }
  } catch (e) {
    failed = true;
    console.error('[e2e] FAIL', e.message);
  }
  try { await fetch(CDP + '/json/close/' + tab.id); } catch (e) {}
  ws.close();
  process.exit(failed ? 1 : 0);
})();
