// the launcher and a game over a line that fails (tests/web/flaky_serve.js), end to end in a headless
// muted chrome (not part of ctest, it needs chrome and a dist with both games):
//   chrome --headless=new --mute-audio --remote-debugging-port=9447 --user-data-dir=/tmp/fe about:blank &
//   node tests/web/flaky_e2e.js DIST [CDP_PORT] [PORT]
// without the service worker and with it, each in a fresh browser context: the launcher comes, a
// game picked in it reaches a scene, the page never reloads or shows an error, the note shows while
// one download keeps failing and goes once it came, every file the engine was handed is the dist's
// own, whole, and a file no index names is missing at once
'use strict';
if (process.argv.includes('--help') || process.argv.includes('-h')) {
  console.log(`usage: node tests/web/flaky_e2e.js [DIST] [CDP_PORT] [PORT]
the launcher and a game over a failing line in a headless muted chrome. not in ctest. defaults:
build/web/dist, 9447, 8795.

  -h, --help  this text

example:
  chrome --headless=new --mute-audio --remote-debugging-port=9447 --user-data-dir=/tmp/fe about:blank &
  node tests/web/flaky_e2e.js build/web/dist 9447 8795`);
  process.exit(0);
}
const assert = require('assert');
const fs = require('fs');
const path = require('path');
const { spawn } = require('child_process');

const DIST = path.resolve(process.argv[2] || path.join(__dirname, '../../build/web/dist'));
const CDP = process.argv[3] || '9447', PORT = +(process.argv[4] || 8795);
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const log = (...a) => console.log('[flaky]', ...a);

let seq = 0, ws;
const waiting = new Map(), listeners = new Set();
function send(method, params, sessionId) {
  return new Promise((resolve, reject) => {
    const id = ++seq;
    waiting.set(id, { resolve, reject });
    ws.send(JSON.stringify({ id, method, params: params || {}, sessionId }));
  });
}
async function connect() {
  const v = await (await fetch(`http://127.0.0.1:${CDP}/json/version`)).json();
  ws = new WebSocket(v.webSocketDebuggerUrl);
  await new Promise((r) => { ws.onopen = r; });
  ws.onmessage = (e) => {
    const m = JSON.parse(e.data);
    if (m.id && waiting.has(m.id)) {
      const w = waiting.get(m.id);
      waiting.delete(m.id);
      m.error ? w.reject(new Error(m.error.message)) : w.resolve(m.result);
    } else listeners.forEach((l) => l(m));
  };
}

// what the engine is handed, from the first moment of each document: each file's name, length and
// hash (fnv-1a), as bundle.js's sink and net.js's downloads give it; and whether the note showed
const WATCH = `(() => {
  const seen = self.__seen = [];
  self.__note = { shown: false };
  const fnv = (b) => { let h = 0x811c9dc5; for (let i = 0; i < b.length; i++) { h ^= b[i]; h = Math.imul(h, 16777619); } return h >>> 0; };
  let bb, bn;
  Object.defineProperty(self, 'BloomooBundle', { configurable: true, get: () => bb, set: (v) => {
    bb = v;
    const load = v.load;
    v.load = (req, sink) => load(req, Object.assign({}, sink, { file: (i, bytes) => { seen.push(['data/' + req.files[i].s, bytes.length, fnv(bytes)]); return sink.file(i, bytes); } }));
  } });
  Object.defineProperty(self, 'BloomooNet', { configurable: true, get: () => bn, set: (v) => {
    bn = v;
    v.log = (u, n, why) => console.log('net: again', u, n, why);
    const get = v.get;
    v.get = (u, o) => get(u, o).then((b) => { if (b && /(^|\\/)data\\//.test(u)) seen.push([String(u), b.length, fnv(b)]); return b; });
  } });
  setInterval(() => { const n = document.getElementById('netdown'); if (n && n.style.display !== 'none') self.__note.shown = true; }, 20);
  try { sessionStorage.setItem('loads', String(+(sessionStorage.getItem('loads') || 0) + 1)); } catch (e) {}
})();`;

async function tab() {
  const { browserContextId } = await send('Target.createBrowserContext');
  const { targetId } = await send('Target.createTarget', { url: 'about:blank', browserContextId, width: 1000, height: 700 });
  const { sessionId } = await send('Target.attachToTarget', { targetId, flatten: true });
  const t = { sessionId, errors: [], console: [], navigations: 0, browserContextId };
  listeners.add((m) => {
    if (m.sessionId !== sessionId) return;
    if (m.method === 'Runtime.exceptionThrown') t.errors.push(m.params.exceptionDetails.exception?.description || m.params.exceptionDetails.text);
    if (m.method === 'Runtime.consoleAPICalled') t.console.push(m.params.args.map((a) => a.value).join(' '));
    if (m.method === 'Page.frameNavigated' && !m.params.frame.parentId) t.navigations++;
  });
  await send('Page.enable', {}, sessionId);
  await send('Runtime.enable', {}, sessionId);
  await send('Page.addScriptToEvaluateOnNewDocument', { source: WATCH }, sessionId);
  await send('Page.bringToFront', {}, sessionId);
  t.ev = async (expr) => {
    const r = await send('Runtime.evaluate', { expression: expr, returnByValue: true, awaitPromise: true }, sessionId);
    if (r.exceptionDetails) throw new Error(expr + ': ' + (r.exceptionDetails.exception?.description || r.exceptionDetails.text));
    return r.result.value;
  };
  t.until = async (expr, ms, what) => {
    const t0 = Date.now();
    for (;;) {
      try {
        const v = await t.ev(expr);
        if (v) return v;
      } catch (e) {}
      if (Date.now() - t0 > ms) {
        console.error('console:', t.console.slice(-25).join('\n'), '\nerrors:', t.errors.join('\n'));
        throw new Error('timed out: ' + (what || expr));
      }
      await sleep(200);
    }
  };
  t.click = async (x, y) => {
    await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y }, sessionId);
    await send('Input.dispatchMouseEvent', { type: 'mousePressed', x, y, button: 'left', clickCount: 1 }, sessionId);
    await send('Input.dispatchMouseEvent', { type: 'mouseReleased', x, y, button: 'left', clickCount: 1 }, sessionId);
  };
  t.close = () => send('Target.disposeBrowserContext', { browserContextId });
  return t;
}

let server = null;
async function host(seed, hold) {
  if (server) {
    server.kill();
    await new Promise((r) => server.once('exit', r));
  }
  server = spawn(process.execPath, [path.join(__dirname, 'flaky_serve.js'), DIST, String(PORT), '--rate', '0.25', '--seed', String(seed),
    '--streak', '3', '--stalls', '1', '--hold', hold], { stdio: ['ignore', 'ignore', 'inherit'] });
  for (let i = 0; i < 100; i++) {
    try {
      await fetch(`http://127.0.0.1:${PORT}/__stats`);
      return;
    } catch (e) { await sleep(50); }
  }
  throw new Error('no server');
}
const stats = async () => (await fetch(`http://127.0.0.1:${PORT}/__stats`)).json();

// the arts' middles in the picture (gamepicker.cpp's layout), on the page
const ART = { rikn: [400, 411], rikwa: [640, 411] };
// where the engine put the picture (video.cpp's Module.picture, by the scaling setting)
const toPage = (t, x, y) => t.ev(`(() => { const c = Module.canvas, p = Module.picture, b = c.getBoundingClientRect(), sx = b.width / p[4], sy = b.height / p[5];
  return [b.left + (p[0] + ${x} * p[2] / 800) * sx, b.top + (p[1] + ${y} * p[3] / 600) * sy]; })()`);

function fnv(b) {
  let h = 0x811c9dc5;
  for (let i = 0; i < b.length; i++) { h ^= b[i]; h = Math.imul(h, 16777619); }
  return h >>> 0;
}

async function run(label, query, game, seed, hold) {
  await host(seed, hold);
  const t = await tab();
  const t0 = Date.now();
  await send('Page.navigate', { url: `http://127.0.0.1:${PORT}/${query}` }, t.sessionId);
  await t.until('typeof Module !== "undefined" && Module.canvas && Module.canvas.width > 400 && !!Module.gameChosen && Module.pictureShown', 240000, label + ': the launcher');
  log(label, 'launcher up in', Date.now() - t0, 'ms');
  const [x, y] = await toPage(t, ...ART[game]);
  await t.click(x, y);
  await t.until(`Module.gameId === ${JSON.stringify(game)} && Module.realPicture && Module.gameMs > 2000 && !!Module.UTF8ToString(Module._bloomoo_scene())`, 300000, label + ': a scene of ' + game);
  const scene = await t.ev('Module.UTF8ToString(Module._bloomoo_scene())');
  log(label, game, 'in scene', scene, 'after', Date.now() - t0, 'ms');
  // the line is fine again: the note goes once what it was about came
  await t.until('!document.getElementById("netdown") || document.getElementById("netdown").style.display === "none"', 60000, label + ': the note gone');
  if (!await t.ev('__note.shown')) console.error(t.console.filter((c) => /^net:/.test(c)).join('\n'));
  assert.ok(await t.ev('__note.shown'), label + ': the note showed while ' + hold + ' kept failing');
  // a file no index names: missing at once, however bad the line
  const ms = await t.ev(`(async () => { const t0 = performance.now(); const b = await BloomooNet.get('data/${game}/no-such-file.ann'); return b === null ? performance.now() - t0 : -1; })()`);
  assert.ok(ms >= 0 && ms < 1000, label + ': a missing file answered at once (' + ms + ' ms)');
  // one document all along: no reload, no error on the page
  assert.equal(t.navigations, 1, label + ': no navigation after the first');
  assert.equal(await t.ev('sessionStorage.getItem("loads")'), '1', label + ': one load of the page');
  assert.equal(await t.ev('localStorage.getItem("bloomooReload")'), null, label + ': no reload asked for');
  assert.equal(await t.ev('!!document.getElementById("engineStopped")'), false, label + ': the engine did not stop');
  assert.deepEqual(t.errors, [], label + ': no script errors');
  // every file the engine got is the dist's, whole
  const seen = await t.ev('__seen');
  assert.ok(seen.length > 20, label + ': files handed over: ' + seen.length);
  for (const [u, n, h] of seen) {
    const rel = u.slice(u.indexOf('data/')).split('?')[0];
    const want = fs.readFileSync(path.join(DIST, decodeURIComponent(rel)));
    assert.equal(n, want.length, label + ': ' + rel + ' whole');
    assert.equal(h, fnv(want), label + ': ' + rel + ' the same bytes');
  }
  const s = await stats();
  log(label, s.requests, 'requests,', s.faults, 'faults survived:', JSON.stringify(s.kinds), '-', seen.length, 'files checked whole');
  await t.close();
  return s;
}

(async () => {
  await connect();
  const { browserContextIds } = await send('Target.getBrowserContexts');
  for (const id of browserContextIds) await send('Target.disposeBrowserContext', { browserContextId: id }).catch(() => {});
  const all = [];
  all.push(await run('no worker', '?nosw', 'rikn', 1, '/game-mt.wasm:7'));
  all.push(await run('worker', '', 'rikwa', 7, '/data/launcher/index.txt:40'));
  const faults = all.reduce((a, s) => a + s.faults, 0), reqs = all.reduce((a, s) => a + s.requests, 0);
  console.log(`flaky_e2e ok: ${faults} faults over ${reqs} requests survived`);
  server.kill();
  process.exit(0);
})().catch((e) => {
  console.error(e);
  if (server) server.kill();
  process.exit(1);
});
