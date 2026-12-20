// riu's workshop blueprint on a touch screen, end to end (not part of ctest): S21_0_WARSZTAT's ANIMOPROJEKT opens on
// the hover (ONFOCUSON) and folds on the click (ONCLICK); a tap is a move and a press, so it opened and folded at once.
// a tap now opens it and the next folds it (platform/touchtoggle.h). taps on its middle: open, fold,
// open, then a tap off it folds it, a tap on it opens it again
//   chrome --headless=new --mute-audio --remote-debugging-port=11811 --user-data-dir=/tmp/wt about:blank &
//   node tests/web/workshoptap_e2e.js build/web/dist [http://127.0.0.1:11811] [PORT]
'use strict';
if (process.argv.includes('--help') || process.argv.includes('-h')) {
  console.log(`usage: node tests/web/workshoptap_e2e.js DIST [CDP_URL] [PORT]
riu's workshop blueprint with a finger: a tap opens it, the next folds it. not in ctest. the dist is served on
127.0.0.1:PORT (default 11810) by this script; cdp default http://127.0.0.1:11811.

  -h, --help  this text`);
  process.exit(0);
}
const assert = require('assert');
const fs = require('fs');
const http = require('http');
const path = require('path');
const DIST = path.resolve(process.argv[2] || 'build/web/dist');
const CDP = process.argv[3] || 'http://127.0.0.1:11811';
const PORT = +(process.argv[4] || 11810);
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const log = (...a) => console.log('[e2e]', ...a);
const TYPES = { '.html': 'text/html', '.js': 'text/javascript', '.mjs': 'text/javascript', '.wasm': 'application/wasm',
  '.json': 'application/json', '.css': 'text/css', '.png': 'image/png', '.svg': 'image/svg+xml' };
// a plain file server on the loopback only, with the headers the threaded build needs
const server = http.createServer((q, s) => {
  let p = decodeURIComponent(q.url.split('?')[0]);
  if (p.endsWith('/')) p += 'index.html';
  const f = path.join(DIST, path.normalize(p));
  if (!f.startsWith(DIST) || !fs.existsSync(f) || fs.statSync(f).isDirectory()) { s.writeHead(404); s.end(); return; }
  s.writeHead(200, { 'Content-Type': TYPES[path.extname(f)] || 'application/octet-stream',
    'Cross-Origin-Opener-Policy': 'same-origin', 'Cross-Origin-Embedder-Policy': 'require-corp', 'Cache-Control': 'no-store' });
  fs.createReadStream(f).pipe(s);
});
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
const state = () => ev("Module.ccall('bloomoo_animo_state', 'string', ['string'], ['ANIMOPROJEKT'])");
const eventOf = async () => (await state()).split(' ')[0];

(async () => {
  if (!fs.existsSync(path.join(DIST, 'data/riu'))) { log('no riu in', DIST, '- skipped'); process.exit(77); }
  await new Promise((r) => server.listen(PORT, '127.0.0.1', r));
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
    await send('Page.navigate', { url: `http://127.0.0.1:${PORT}/?nosw&game=riu&scene=S21_0_WARSZTAT` });
    await until("typeof Module !== 'undefined' && !!Module._bloomoo_animo_state && Module.ccall('bloomoo_scene', 'string', [], []) === 'S21_0_WARSZTAT'", 180000, 'the workshop');
    await until("Module.ccall('bloomoo_animo_state', 'string', ['string'], ['ANIMOPROJEKT']) !== ''", 30000, 'the blueprint loaded');
    // the entry's SHOW and the kogut's talk go first
    await sleep(8000);
    const mid = await ev("Module.ccall('bloomoo_object_at', 'number', ['string'], ['ANIMOPROJEKT'])");
    assert.ok(mid >= 0, 'the blueprint is shown');
    const on = { x: Math.floor(mid / 65536), y: mid % 65536 };
    log('blueprint middle', on.x, on.y, 'state', await state());
    const tap = async (gx, gy) => {
      const c = await cssOf(gx, gy);
      await touch('touchStart', c);
      await sleep(60);
      await touch('touchEnd');
      await sleep(700);
      const e = await eventOf();
      log(`tap at ${gx},${gy}: ${e}`);
      return e;
    };
    assert.strictEqual(await tap(on.x, on.y), 'ONFOCUSON', 'the first tap opens it');
    assert.strictEqual(await tap(on.x, on.y), 'ONCLICK', 'the second folds it');
    assert.strictEqual(await tap(on.x, on.y), 'ONFOCUSON', 'the third opens it again');
    assert.strictEqual(await tap(on.x, on.y), 'ONCLICK', 'the fourth folds it');
    assert.strictEqual(await tap(on.x, on.y), 'ONFOCUSON', 'the fifth opens it');
    assert.strictEqual(await tap(200, 300), 'ONFOCUSOFF', 'a tap off it folds it');
    assert.strictEqual(await tap(on.x, on.y), 'ONFOCUSON', 'and the next on it opens it');
  } catch (e) {
    failed = true;
    console.error('[e2e] FAIL', e.message);
  }
  try { await fetch(CDP + '/json/close/' + tab.id); } catch (e) {}
  ws.close();
  server.close();
  process.exit(failed ? 1 : 0);
})();
