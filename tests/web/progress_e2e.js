// the "downloading..." text on a cold start over a slow line, end to end in a headless muted chrome (not part
// of ctest: it needs chrome and a dist with the games). over tools/serve.py, the line throttled by the devtools
// (8 mbit, 40 ms by default), the service worker's requests too; each case in a browser context of its own
// (no cache, no worker). the launcher, each game by its url, and each game picked in the launcher (from the click):
//   the text moves within FIRST ms of the first byte the page got;
//   while bytes arrive it never stands longer than FLAT ms;
//   it never goes back, is not past HALF when half of the bytes have come, and is 100 with the picture.
// what the text shows is #loading's data-ink (what is drawn), each change with its time; the bytes are the
// devtools' Network.dataReceived of the page and of its worker.
// --ref DIST runs the same starts on another dist and only measures. --timeline prints each case's requests
// beside the text.
//   chrome --headless=new --mute-audio --remote-debugging-port=9483 --user-data-dir=/tmp/pg about:blank &
//   node tests/web/progress_e2e.js build/web/dist 9483 8983 [--ref DIST] [--only GAME] [--timeline]
'use strict';
if (process.argv.includes('--help') || process.argv.includes('-h')) {
  console.log(`usage: node tests/web/progress_e2e.js [DIST] [CDP_PORT] [PORT] [--ref DIST] [--only CASE] [--timeline]
the "downloading..." text on a cold throttled start, in a headless muted chrome. not in ctest. defaults:
build/web/dist, 9483, 8983. --ref DIST: the same starts on another dist, measured only (the numbers before).
--only CASE: launcher, a game's id (its url) or pick-<id> (the launcher's click), or several with commas. --timeline: each case's requests beside the text.

  -h, --help  this text

environment:
  E2E_KBPS, E2E_RTT  the line (default 8000 kbit/s, 40 ms)
  E2E_PHONE=1        a phone: 390 x 844 at density 3, touch, its cpu at a quarter

example:
  chrome --headless=new --mute-audio --remote-debugging-port=9483 --user-data-dir=/tmp/pg about:blank &
  node tests/web/progress_e2e.js build/web/dist 9483 8983`);
  process.exit(0);
}
const assert = require('assert');
const fs = require('fs');
const path = require('path');
const { spawn } = require('child_process');

const args = process.argv.slice(2);
const flag = (name) => { const i = args.indexOf(name); if (i < 0) return false; args.splice(i, 1); return true; };
const opt = (name) => { const i = args.indexOf(name); if (i < 0) return null; const v = args[i + 1]; args.splice(i, 2); return v; };
const REF = opt('--ref'), ONLY = opt('--only'), TIMELINE = flag('--timeline');
const DIST = path.resolve(REF || args[0] || path.join(__dirname, '../../build/web/dist'));
const CDP = args[1] || '9483', PORT = +(args[2] || 8983);
const KBPS = +(process.env.E2E_KBPS || 8000), RTT = +(process.env.E2E_RTT || 40), PHONE = process.env.E2E_PHONE === '1';
// ms: the first change after the first byte, the longest stand while bytes arrive (a phone's cpu at a quarter
// takes longer over each piece); the most the text shows with half of the bytes still to come, and what it ends
// at, in percent
const FIRST = PHONE ? 1000 : 500, FLAT = PHONE ? 1500 : 750, HALF = 90, END = 100;
// bytes further apart than this are not one stretch of arriving
const QUIET = 300;
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const log = (...a) => console.log('[progress]', ...a);

let seq = 0, ws;
const waiting = new Map(), listeners = new Set();
function send(method, params, sessionId) {
  return new Promise((resolve, reject) => {
    const id = ++seq;
    waiting.set(id, { resolve, reject });
    ws.send(JSON.stringify({ id, method, params: params || {}, sessionId }));
  });
}
const line = (sessionId) => send('Network.emulateNetworkConditions', { offline: false, latency: RTT, downloadThroughput: KBPS * 1000 / 8, uploadThroughput: 4e6 / 8 }, sessionId);

// each change of the drawn text with its time (ms since the epoch); '' is the text gone
const WATCH = `self.__ink = [];
new MutationObserver(function () {
  var e = document.getElementById('loading');
  var v = !e || e.style.display === 'none' ? '' : e.dataset.ink || '';
  if (!__ink.length || __ink[__ink.length - 1][1] !== v) __ink.push([performance.timeOrigin + performance.now(), v]);
}).observe(document, { subtree: true, attributes: true, attributeFilter: ['data-ink', 'style'] });`;

async function tab() {
  const { browserContextId } = await send('Target.createBrowserContext');
  const { targetId } = await send('Target.createTarget', { url: 'about:blank', browserContextId, width: 1000, height: 700 });
  const { sessionId } = await send('Target.attachToTarget', { targetId, flatten: true });
  // net: the page's and its worker's requests; t in ms since the epoch
  const t = { sessionId, browserContextId, errors: [], reqs: new Map(), data: [], sessions: new Set([sessionId]), wall: new Map() };
  listeners.add((m) => {
    // this context's service worker: its requests over the same line, counted with the page's
    if (m.method === 'Target.attachedToTarget' && m.params.targetInfo.browserContextId === browserContextId && !t.sessions.has(m.params.sessionId)) {
      const s = m.params.sessionId;
      t.sessions.add(s);
      send('Network.enable', {}, s).then(() => line(s)).catch(() => {}).then(() => send('Runtime.runIfWaitingForDebugger', {}, s)).catch(() => {});
      return;
    }
    if (!t.sessions.has(m.sessionId)) return;
    const p = m.params, key = m.sessionId + ':' + (p && p.requestId);
    if (m.method === 'Network.requestWillBeSent') {
      // the devtools' clock against the wall's, per session
      if (!t.wall.has(m.sessionId)) t.wall.set(m.sessionId, p.wallTime * 1000 - p.timestamp * 1000);
      if (!t.reqs.has(key)) t.reqs.set(key, { u: p.request.url.replace(/^https?:\/\/[^/]+\//, '').split('?')[0] || '/', sw: m.sessionId !== sessionId, sent: p.timestamp * 1000 + t.wall.get(m.sessionId), first: 0, last: 0, bytes: 0 });
    }
    const r = t.reqs.get(key);
    if (!r) return;
    const at = p.timestamp * 1000 + t.wall.get(m.sessionId);
    if (m.method === 'Network.responseReceived') r.cached = !!(p.response.fromServiceWorker || p.response.fromDiskCache);
    if (m.method === 'Network.dataReceived') {
      // what a worker hands on is not the line's
      if (r.cached) return;
      if (!r.first) r.first = at;
      r.bytes += p.encodedDataLength || 0;
      t.data.push([at, p.encodedDataLength || 0]);
    }
    if (m.method === 'Network.loadingFinished' || m.method === 'Network.loadingFailed') r.last = at;
    if (m.method === 'Runtime.exceptionThrown') t.errors.push(p.exceptionDetails.exception?.description || p.exceptionDetails.text);
  });
  await send('Page.enable', {}, sessionId);
  await send('Runtime.enable', {}, sessionId);
  await send('Network.enable', {}, sessionId);
  await line(sessionId);
  if (PHONE) {
    await send('Emulation.setDeviceMetricsOverride', { width: 390, height: 844, deviceScaleFactor: 3, mobile: true }, sessionId);
    await send('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 5 }, sessionId);
    await send('Emulation.setCPUThrottlingRate', { rate: 4 }, sessionId);
  }
  await send('Page.addScriptToEvaluateOnNewDocument', { source: WATCH }, sessionId);
  t.ev = async (expr) => {
    const r = await send('Runtime.evaluate', { expression: expr, returnByValue: true, awaitPromise: true }, sessionId);
    if (r.exceptionDetails) throw new Error(expr.slice(0, 80) + ': ' + (r.exceptionDetails.exception?.description || r.exceptionDetails.text));
    return r.result.value;
  };
  t.until = async (expr, ms, what) => {
    const t0 = Date.now();
    for (;;) {
      try { const v = await t.ev(expr); if (v) return v; } catch (e) {}
      if (Date.now() - t0 > ms) throw new Error('timed out: ' + (what || expr));
      await sleep(100);
    }
  };
  t.go = (q) => send('Page.navigate', { url: `http://127.0.0.1:${PORT}/${q}` }, sessionId);
  t.close = () => send('Target.disposeBrowserContext', { browserContextId });
  return t;
}

const percent = (s) => { const m = /([\d.]+)%/.exec(s); return m ? +m[1] : null; };

// where the picture is on the page and the arts' middles in it (as launcher_e2e's PLACE and ART)
const PLACE = `(() => { const c = Module.canvas, p = Module.picture, b = c.getBoundingClientRect(), sx = b.width / p[4], sy = b.height / p[5];
  return [b.left + p[0] * sx, b.top + p[1] * sy, p[2] / 800 * sx, p[3] / 600 * sy]; })()`;
const ART = { risp: [160, 155], riu: [400, 155], ric: [640, 155], rikn: [400, 411], rikwa: [640, 411], riwc: [160, 411] };
const textGone = '__ink.length && __ink[__ink.length - 1][1] === ""';
const pageNow = 'performance.timeOrigin + performance.now()';

// a cold start of `query` until `done` (the picture that takes the text away); with `pick` the launcher's click on
// that game then, counted from the click to the game's picture
async function start(name, query, done, pick) {
  const t = await tab();
  try {
    await t.go(query);
    await t.until(done, 300000, name + "'s picture");
    await sleep(300);
    let from = 0;
    if (pick) {
      // the launcher looked at for a second, its own downloads over
      await sleep(1000);
      const [l, tp, kx, ky] = await t.ev(PLACE), x = l + ART[pick][0] * kx, y = tp + ART[pick][1] * ky;
      await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y }, t.sessionId);
      await sleep(300);
      from = await t.ev(pageNow);
      await send('Input.dispatchMouseEvent', { type: 'mousePressed', x, y, button: 'left', clickCount: 1 }, t.sessionId);
      await send('Input.dispatchMouseEvent', { type: 'mouseReleased', x, y, button: 'left', clickCount: 1 }, t.sessionId);
      await t.until(`Module.realPicture && Module.gameId === ${JSON.stringify(pick)} && ${textGone}`, 300000, name + "'s picture");
      await sleep(300);
    }
    const ink = (await t.ev('__ink')).filter((x) => x[0] >= from);
    const shown = ink.filter((x) => percent(x[1]) !== null);
    assert.ok(shown.length, name + ': the text never showed');
    const gone = (ink.find((x) => x[0] > shown[shown.length - 1][0]) || [await t.ev(pageNow)])[0];
    // bytes of this load, up to the picture
    const came = t.data.filter((d) => d[0] >= from && d[0] <= gone).sort((a, b) => a[0] - b[0]);
    assert.ok(came.length, name + ': no bytes');
    const data = came.map((d) => d[0]), byte0 = data[0];
    // what the text showed when half of them had come
    let sum = 0;
    const total = came.reduce((a, d) => a + d[1], 0), mid = came.find((d) => (sum += d[1]) >= total / 2)[0];
    // the first change: the first text that is not the page's own 0.0
    const moved = shown.find((x) => percent(x[1]) > 0);
    const first = moved ? moved[0] - byte0 : Infinity;
    // stretches of arriving bytes within each stand of the text
    let flat = 0, flatAt = '', idle = 0;
    const marks = [[byte0, '']].concat(shown.filter((x) => x[0] > byte0), [[gone, '']]);
    for (let i = 1; i < marks.length; i++) {
      const a = marks[i - 1][0], b = marks[i][0];
      idle = Math.max(idle, b - a);
      const d = data.filter((x) => x >= a && x <= b);
      let from = null, prev = null;
      const close = () => { if (from !== null && prev - from > flat) { flat = prev - from; flatAt = marks[i - 1][1] || 'before the text'; } };
      d.forEach((x) => {
        if (prev === null || x - prev > QUIET) { close(); from = x; }
        prev = x;
      });
      close();
    }
    const values = shown.map((x) => percent(x[1]));
    const back = values.some((v, i) => i && v < values[i - 1]);
    const end = values[values.length - 1], half = percent((shown.filter((x) => x[0] <= mid).pop() || shown[0])[1]);
    const out = { name, half, first: Math.round(first), zero: Math.round((moved ? moved[0] : gone) - shown[0][0]), flat: Math.round(flat), flatAt, idle: Math.round(idle), end, back, total: Math.round(gone - byte0) };
    log(name, REF ? '(ref)' : '', 'first change', out.first, 'ms after the first byte, at 0.0 for', out.zero, 'ms, longest stand with bytes', out.flat, 'ms (at "' + flatAt + '"), longest stand', out.idle,
      'ms, at half the bytes', half + '%, ends at', end + '%', back ? 'WENT BACK' : '', 'picture after', out.total, 'ms');
    if (TIMELINE) {
      const rel = (x) => String(Math.round(x - byte0)).padStart(6);
      const rows = [];
      t.reqs.forEach((r) => { if (r.sent >= from - 1000 && r.sent <= gone && !/^(data|blob):/.test(r.u)) rows.push([r.sent, `${rel(r.sent)} ${r.first ? rel(r.first) : '     -'} ${r.last ? rel(r.last) : '     -'} ${String(r.bytes).padStart(8)} ${r.sw ? 'sw ' : r.cached ? 'hit' : '   '} ${r.u}`]); });
      let was = -1;
      // the text every half second, and where it stood
      shown.forEach((x) => { const p = percent(x[1]); if (x[0] - was > 500 || p === end) { rows.push([x[0], `${rel(x[0])} text ${p}%`]); was = x[0]; } });
      rows.push([gone, `${rel(gone)} picture`]);
      console.log('  sent  first   last    bytes     url');
      rows.sort((a, b) => a[0] - b[0]).forEach((r) => console.log(r[1]));
    }
    if (!REF) {
      assert.ok(first <= FIRST, `${name}: the text first moved ${out.first} ms after the first byte`);
      assert.ok(flat <= FLAT, `${name}: the text stood ${out.flat} ms at "${flatAt}" while bytes arrived`);
      assert.ok(!back, name + ': the text went back: ' + values.join(' '));
      assert.ok(half <= HALF, `${name}: the text at ${half}% with half of the bytes still to come`);
      assert.ok(end >= END, `${name}: the text ended at ${end}%`);
      assert.deepStrictEqual(t.errors, [], name + ': no errors');
    }
    return out;
  } finally {
    await t.close();
  }
}

async function main() {
  const v = await (await fetch(`http://127.0.0.1:${CDP}/json/version`)).json();
  ws = new WebSocket(v.webSocketDebuggerUrl);
  await new Promise((r, j) => { ws.onopen = r; ws.onerror = j; });
  ws.onmessage = (e) => {
    const m = JSON.parse(e.data);
    if (m.id && waiting.has(m.id)) {
      const w = waiting.get(m.id);
      waiting.delete(m.id);
      if (m.error) w.reject(new Error(m.error.message)); else w.resolve(m.result);
    } else listeners.forEach((l) => l(m));
  };
  // service workers stop at their start until their line is set (tab())
  await send('Target.setAutoAttach', { autoAttach: true, waitForDebuggerOnStart: true, flatten: true, filter: [{ type: 'service_worker', exclude: false }, { exclude: true }] });
  try { await fetch(`http://127.0.0.1:${PORT}/`); throw new Error('port ' + PORT + ' is taken'); } catch (e) { if (/taken/.test(e.message)) throw e; }
  const server = spawn('python3', [path.join(__dirname, '../../tools/serve.py'), String(PORT), DIST], { stdio: ['ignore', 'ignore', 'ignore'] });
  try {
    for (let i = 0; i < 100; i++) {
      try { await fetch(`http://127.0.0.1:${PORT}/`); break; } catch (e) { await sleep(100); }
    }
    const games = fs.readdirSync(path.join(DIST, 'data')).filter((d) => fs.existsSync(path.join(DIST, 'data', d, 'manifest.txt')));
    const want = ONLY ? ONLY.split(',') : ['launcher'].concat(games, games.filter((g) => ART[g]).map((g) => 'pick-' + g));
    log('line', KBPS, 'kbit/s', RTT, 'ms', PHONE ? 'phone' : 'desk', REF ? 'ref ' + DIST : DIST);
    const res = [];
    for (const g of want) {
      // the launcher's picture takes the text away, a game's first lit one
      const launcher = 'Module.pictureShown && !self.bloomooGame && ' + textGone;
      if (g === 'launcher') res.push(await start(g, '', launcher));
      else if (/^pick-/.test(g)) res.push(await start(g, '', launcher, g.slice(5)));
      else res.push(await start(g, '?game=' + g, 'Module.realPicture && ' + textGone));
    }
    log('case        first  at0.0   flat   idle  half  end');
    res.forEach((r) => log(r.name.padEnd(10), String(r.first).padStart(6), String(r.zero).padStart(6), String(r.flat).padStart(6), String(r.idle).padStart(6), String(r.half).padStart(5), String(r.end).padStart(4)));
    log('ok');
  } finally {
    server.kill();
    ws.close();
  }
}
main().then(() => process.exit(0), (e) => { console.error(e); process.exit(1); });
