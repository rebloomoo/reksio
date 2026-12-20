// ric's magic on a touch screen, end to end (not part of ctest): a tap far from the last one puts the wand under the
// finger in one step, and the press comes after it, so the spell's route starts at the finger (BFITMP55 sets
// VARILASTX / VARILASTY from the wand).
// each tap lands, wobbles a pixel or two, then drags right; every frame's
// wand, mouse and VARIDOMAGIC / VARILASTX are recorded
//   python3 tools/serve.py 11800 build/web/dist &
//   chrome --headless=new --mute-audio --remote-debugging-port=11801 --user-data-dir=/tmp/mt about:blank &
//   node tests/web/magictap_e2e.js http://127.0.0.1:11800 [http://127.0.0.1:11801]
'use strict';
if (process.argv.includes('--help') || process.argv.includes('-h')) {
  console.log(`usage: node tests/web/magictap_e2e.js BASE_URL [CDP_URL]
ric's magic with a finger: the wand under a fresh tap in one step, the press after it. not in ctest.
cdp default http://127.0.0.1:11801.

  -h, --help  this text`);
  process.exit(0);
}
const assert = require('assert');
const BASE = process.argv[2], CDP = process.argv[3] || 'http://127.0.0.1:11801';
if (!BASE) { console.error('usage: node magictap_e2e.js BASE_URL [CDP_URL]'); process.exit(2); }
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const log = (...a) => console.log('[e2e]', ...a);
let ws, seq = 0;
const waiting = new Map();
const send = (method, params = {}) => new Promise((res, rej) => {
  const id = ++seq;
  waiting.set(id, { res, rej, method });
  ws.send(JSON.stringify({ id, method, params }));
});
async function ev(expr) {
  const r = await send('Runtime.evaluate', { expression: expr, awaitPromise: true, returnByValue: true });
  if (r.exceptionDetails) throw new Error(expr.slice(0, 80) + ': ' + JSON.stringify(r.exceptionDetails).slice(0, 300));
  return r.result.value;
}
async function until(expr, ms, what) {
  const t0 = Date.now();
  for (;;) {
    let v = null;
    try { v = await ev(expr); } catch (e) {}
    if (v) return v;
    if (Date.now() - t0 > ms) throw new Error('timed out: ' + what);
    await sleep(100);
  }
}
const touch = (type, p) => send('Input.dispatchTouchEvent', { type, touchPoints: p ? [{ x: p.x, y: p.y, id: 1 }] : [] });
const cssOf = (gx, gy) => ev(`(() => { const b = Module.canvas.getBoundingClientRect(), p = Module.picture;
  return { x: b.left + (p[0] + (${gx} + 0.5) * p[2] / 800) * b.width / p[4], y: b.top + (p[1] + (${gy} + 0.5) * p[3] / 600) * b.height / p[5] }; })()`);

(async () => {
  const tab = await (await fetch(CDP + '/json/new?about:blank', { method: 'PUT' })).json();
  ws = new WebSocket(tab.webSocketDebuggerUrl);
  await new Promise((r, j) => { ws.onopen = r; ws.onerror = j; });
  ws.onmessage = (m) => {
    const d = JSON.parse(m.data);
    if (d.id && waiting.has(d.id)) { const w = waiting.get(d.id); waiting.delete(d.id); d.error ? w.rej(new Error(w.method + ': ' + d.error.message)) : w.res(d.result); }
  };
  let failed = false;
  try {
    await send('Page.enable');
    await send('Runtime.enable');
    await send('Emulation.setDeviceMetricsOverride', { width: 844, height: 390, deviceScaleFactor: 3, mobile: true });
    await send('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 5 });
    await send('Page.navigate', { url: BASE + '/?nosw&game=ric' });
    await until('typeof Module !== "undefined" && Module.gameMs > 6000 && !!Module._bloomoo_var_int', 180000, 'ric running');
    await ev("Module.ccall('bloomoo_goto', null, ['string'], ['MAGIC']), 1");
    await until("Module.ccall('bloomoo_var_int', 'number', ['string'], ['VARICURSORX']) !== -99999", 30000, 'magic entered');
    await sleep(4000);
    await ev(`self.__f = []; (function t() {
      const v = (n) => Module.ccall('bloomoo_var_int', 'number', ['string'], [n]);
      self.__f.push([v('VARICURSORX'), v('VARICURSORY'), v('VARIDOMAGIC'), v('VARILASTX'), v('VARILASTY')]);
      requestAnimationFrame(t);
    })(); 1`);
    // the last two under a slowing spell (ARRSPEEDFACTOR(0) = 2, as its MULAT leaves it): the same one step
    const taps = [[150, 150], [650, 450], [150, 450], [600, 120], [120, 500], [700, 100]];
    for (const [gx, gy] of taps) {
      if (gx === 120) assert.ok(await ev("Module.ccall('bloomoo_array_set', 'number', ['string', 'number', 'number'], ['ARRSPEEDFACTOR', 0, 2])"), 'the speed factor set');
      const c = await cssOf(gx, gy);
      const at = await ev('self.__f.length');
      await touch('touchStart', c);
      await sleep(16);
      for (const d of [[1, 0], [2, 1], [1, 2], [0, 1]]) { await touch('touchMove', { x: c.x + d[0], y: c.y + d[1] }); await sleep(16); }
      for (let i = 1; i <= 10; i++) { await touch('touchMove', { x: c.x + i * 6, y: c.y }); await sleep(16); }
      await touch('touchEnd');
      await sleep(500);
      const f = (await ev('self.__f.slice(' + at + ')'));
      const before = f[0];
      const moved = f.find((r) => r[0] !== before[0] || r[1] !== before[1]);
      assert.ok(moved, `tap at ${gx},${gy}: the wand moved`);
      // the first frame it moved, it was at the finger: one step, no glide
      assert.ok(Math.abs(moved[0] - gx) <= 2 && Math.abs(moved[1] - gy) <= 2, `tap at ${gx},${gy}: the wand's first step went to ${moved[0]},${moved[1]} (from ${before[0]},${before[1]})`);
      // the press: VARIDOMAGIC on, its route's start at the finger
      const press = f.find((r) => r[2] === 1);
      if (press) {
        assert.ok(f.indexOf(press) >= f.indexOf(moved), `tap at ${gx},${gy}: the press after the wand's step`);
        assert.ok(Math.abs(press[3] - gx) <= 2 && Math.abs(press[4] - gy) <= 2, `tap at ${gx},${gy}: the route starts at ${press[3]},${press[4]}`);
      }
      log(`tap at ${gx},${gy}: the wand there in one step from ${before[0]},${before[1]}` + (press ? `, the route from ${press[3]},${press[4]}` : ', no press (no spell ready)'));
    }
  } catch (e) {
    failed = true;
    console.error('[e2e] FAIL', e.message);
  }
  try { await fetch(CDP + '/json/close/' + tab.id); } catch (e) {}
  ws.close();
  process.exit(failed ? 1 : 0);
})();
