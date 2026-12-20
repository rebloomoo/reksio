// the engine's waits on the network, game by game, in a headless muted chrome (not part of ctest: it needs
// chrome and a dist with the games). each walk opens a page with ?stalllog, plays (the game by itself, the
// engine's monkey, or the walk's own steps) and lists every wait the engine had (Module.fileWaits) with what
// the page's queue knew of the file then (BloomooBundle.stalls, web/bundle.js): planned (in a job still to
// go), flight (on its way), came (the background had brought it) or unknown (nothing ever named it).
// a scene's own start is a wait as before when nothing fetched it ahead (the first scene of a page); past
// that, a walk asserts no wait of 100 ms or more, or what its own check says (rikn-paryz: the room held, no wait in it).
//   chrome --headless=new --mute-audio --remote-debugging-port=9481 --user-data-dir=DIR about:blank &
//   node tests/web/stalls_e2e.js build/web/dist 9481 8981 [--only GAME] [--walk NAME[,NAME]] [--measure] [--json FILE]
'use strict';
if (process.argv.includes('--help') || process.argv.includes('-h')) {
  console.log(`usage: node tests/web/stalls_e2e.js [DIST] [CDP_PORT] [PORT] [--only GAME] [--walk NAME[,NAME]] [--measure] [--json FILE]
       [--rooms all|ROOM,ROOM] [--sweep GAME] [--reach]
--rooms: ric's arcade rooms one by one, each loaded from E2E_RIC_SAVE made that room; a room's first entry after
the load may wait (its start, the line's bandwidth), every later entry of a room and every other room none
the engine's waits on the network per walk, in a headless muted chrome. not in ctest. defaults: build/web/dist,
9481, 8981. --measure: list only, assert nothing. --json FILE: every walk's waits and stall log.

environment:
  E2E_KBPS, E2E_RTT  the line (default 8000 kbit/s, 40 ms; E2E_KBPS=0 unthrottled)
  E2E_SCENES         --sweep / --scenes: these scenes only (a comma list); each wait is listed with its scene, first
                     entry or a later one, and the board (a cnv no scene owns) read last there
  E2E_PHONE=1        a phone: 390 x 844 at density 3, touch, its cpu at a quarter
--scenes GAME: every scene entered from a scene that links to it (tools/preload_harness.sh runs them one by one)

example:
  chrome --headless=new --mute-audio --remote-debugging-port=9481 --user-data-dir=/tmp/st about:blank &
  node tests/web/stalls_e2e.js build/web/dist 9481 8981 --only ric`);
  process.exit(0);
}
const assert = require('assert');
const fs = require('fs');
const path = require('path');
const { spawn } = require('child_process');

const args = process.argv.slice(2);
const opt = (name) => { const i = args.indexOf(name); if (i < 0) return null; const v = args[i + 1]; args.splice(i, 2); return v; };
const flag = (name) => { const i = args.indexOf(name); if (i < 0) return false; args.splice(i, 1); return true; };
const ONLY = opt('--only'), WALK = opt('--walk'), JSONOUT = opt('--json'), MEASURE = flag('--measure'), SWEEP = opt('--sweep');
// --rooms: ric's arcade rooms, each by a load of the save made that room (E2E_RIC_SAVE), the player on it for
// E2E_PLAY_MS; a comma list of rooms (lower case) for some of them only
const ROOMS = opt('--rooms');
const SCENES = opt('--scenes');
const PLAY = +(process.env.E2E_PLAY_MS || 30000);
const DIST = path.resolve(args[0] || path.join(__dirname, '../../build/web/dist'));
const CDP = args[1] || '9481', PORT = +(args[2] || 8981);
const KBPS = process.env.E2E_KBPS === undefined ? 8000 : +process.env.E2E_KBPS, RTT = +(process.env.E2E_RTT || 40);
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const log = (...a) => console.log('[stalls]', ...a);

let seq = 0, ws;
const waiting = new Map(), listeners = new Set();
function send(method, params, sessionId) {
  return new Promise((resolve, reject) => {
    const id = ++seq;
    waiting.set(id, { resolve, reject });
    ws.send(JSON.stringify({ id, method, params: params || {}, sessionId }));
  });
}

// the scenes the page went through, with the page's time
const WATCH = `self.__sc = [];
(function f() {
  var M = self.Module, s = '';
  try { s = M && M._bloomoo_scene && M.UTF8ToString ? M.UTF8ToString(M._bloomoo_scene()) : ''; } catch (e) {}
  if (s && s !== '-' && (!__sc.length || __sc[__sc.length - 1][1] !== s)) __sc.push([Math.round(performance.now()), s]);
  // the game's first picture: the first frame its clock runs in
  if (!self.__first && M && M.gameMs > 0) self.__first = Math.round(performance.now());
  // each scene's first picture: the first frame of the scene whose game clock ran on past the change (a held switch
  // or a read that waits on the network stops the loop, so no frame comes before it)
  var last = __sc.length ? __sc[__sc.length - 1] : null, g = M && M.gameMs || 0;
  if (last && last !== self.__picOf) {
    if (self.__picG === undefined || self.__picFor !== last) self.__picFor = last, self.__picG = g;
    else if (g > self.__picG) (self.__pics || (self.__pics = [])).push([Math.round(performance.now()), last[1]]), self.__picOf = last;
  }
  requestAnimationFrame(f);
})();`;

async function tab() {
  const { browserContextId } = await send('Target.createBrowserContext');
  const { targetId } = await send('Target.createTarget', { url: 'about:blank', browserContextId, width: 1000, height: 700 });
  const { sessionId } = await send('Target.attachToTarget', { targetId, flatten: true });
  const t = { sessionId, browserContextId, errors: [], console: [], net: [], reqs: new Map() };
  // every response the page took: [node's Date.now(), bytes on the wire, url] (byScene puts them to scenes)
  const urls = new Map();
  listeners.add((m) => {
    if (m.sessionId !== sessionId) return;
    // every request with its files, priority, and when it went out, its first byte and its last (Date.now())
    if (m.method === 'Network.requestWillBeSent' && !t.reqs.has(m.params.requestId)) {
      const u = m.params.request.url.replace(/^https?:\/\/[^/]+\//, '');
      let files = [];
      if (/^api\/bundle/.test(u)) try { files = JSON.parse(m.params.request.postData || '{}').files.map((f) => f.path); } catch (e) {}
      else if (/^data\//.test(u)) files = [decodeURIComponent(u.slice(5).split('?')[0])];
      t.reqs.set(m.params.requestId, { u: u.split('?')[0], files, pri: m.params.request.initialPriority, sent: Date.now(), first: 0, last: 0, bytes: 0, failed: false });
    }
    if (m.method === 'Network.responseReceived' && t.reqs.has(m.params.requestId)) t.reqs.get(m.params.requestId).first = t.reqs.get(m.params.requestId).first || Date.now();
    if (m.method === 'Network.dataReceived' && t.reqs.has(m.params.requestId)) {
      const r = t.reqs.get(m.params.requestId);
      r.first = r.first || Date.now();
      r.bytes += m.params.encodedDataLength || 0;
    }
    if ((m.method === 'Network.loadingFinished' || m.method === 'Network.loadingFailed') && t.reqs.has(m.params.requestId)) {
      const r = t.reqs.get(m.params.requestId);
      r.last = Date.now();
      r.failed = m.method === 'Network.loadingFailed';
    }
    if (m.method === 'Network.requestWillBeSent') {
      urls.set(m.params.requestId, m.params.request.url);
      // what each request asks for: a bundle's files (its body), or the file of a GET under data/
      const u = m.params.request.url.replace(/^https?:\/\/[^/]+\//, '');
      let asked = [];
      if (/^api\/bundle/.test(u)) try { asked = JSON.parse(m.params.request.postData || '{}').files.map((f) => f.path); } catch (e) {}
      else if (/^data\//.test(u) && !/(index|manifest)\.txt/.test(u)) asked = [decodeURIComponent(u.slice(5).split('?')[0])];
      if (asked.length) (t.asked = t.asked || []).push([Date.now(), asked]);
    }
    // the bytes as they come (a cut background load never finishes, its bytes still went over the line)
    if (m.method === 'Network.dataReceived' && m.params.encodedDataLength)
      t.net.push([Date.now(), m.params.encodedDataLength, (urls.get(m.params.requestId) || '').replace(/^https?:\/\/[^/]+\//, '')]);
    if (m.method === 'Runtime.exceptionThrown') t.errors.push(m.params.exceptionDetails.exception?.description || m.params.exceptionDetails.text);
    if (m.method === 'Runtime.consoleAPICalled') t.console.push(m.params.args.map((a) => a.value).join(' '));
  });
  await send('Page.enable', {}, sessionId);
  await send('Runtime.enable', {}, sessionId);
  await send('Network.enable', {}, sessionId);
  if (KBPS > 0) await send('Network.emulateNetworkConditions', { offline: false, latency: RTT, downloadThroughput: KBPS * 1000 / 8, uploadThroughput: 4e6 / 8 }, sessionId);
  // E2E_PHONE=1: a phone (390 x 844 at density 3, touch, a mobile user agent) and its cpu at a quarter
  if (process.env.E2E_PHONE) {
    await send('Emulation.setDeviceMetricsOverride', { width: 390, height: 844, deviceScaleFactor: 3, mobile: true }, sessionId);
    await send('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 5 }, sessionId);
    await send('Emulation.setUserAgentOverride', { userAgent: 'Mozilla/5.0 (Linux; Android 14; Pixel 8) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/130.0.0.0 Mobile Safari/537.36' }, sessionId);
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
      await sleep(200);
    }
  };
  t.go = (q) => send('Page.navigate', { url: `http://127.0.0.1:${PORT}/${q}` }, sessionId);
  t.close = () => send('Target.disposeBrowserContext', { browserContextId });
  t.scene = () => t.ev("(() => { const s = self.__sc; return s.length ? s[s.length - 1][1] : ''; })()");
  // a click in the game's 800 x 600 (Module.picture: x, y, w, h in device pixels)
  t.click = async (gx, gy) => {
    const [x, y] = await t.ev(`(() => { const p = Module.picture, k = devicePixelRatio, b = Module.canvas.getBoundingClientRect();
      return [b.left + (p[0] + ${gx} * p[2] / 800) / k, b.top + (p[1] + ${gy} * p[3] / 600) / k]; })()`);
    await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y }, sessionId);
    await sleep(120);
    await send('Input.dispatchMouseEvent', { type: 'mousePressed', x, y, button: 'left', clickCount: 1 }, sessionId);
    await sleep(60);
    await send('Input.dispatchMouseEvent', { type: 'mouseReleased', x, y, button: 'left', clickCount: 1 }, sessionId);
  };
  t.hover = async (gx, gy) => {
    const [x, y] = await t.ev(`(() => { const p = Module.picture, k = devicePixelRatio, b = Module.canvas.getBoundingClientRect();
      return [b.left + (p[0] + ${gx} * p[2] / 800) / k, b.top + (p[1] + ${gy} * p[3] / 600) / k]; })()`);
    await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y }, sessionId);
  };
  t.key = (k) => t.ev(`Module._bloomoo_key(${k}, 1), setTimeout(() => Module._bloomoo_key(${k}, 0), 60), 1`);
  return t;
}

// the page's queue quiet: nothing of its own on the way, nothing planned
const quiet = '(q => !q.holds && !q.cur.length && !q.plan.length && !q.running.length)(BloomooBundle.queue)';

// one walk: the page at `query`, then `steps` (a function of the tab), or `ms` of the game by itself
async function walk(w) {
  const t = await tab();
  const out = { name: w.name, game: w.game };
  try {
    await t.go(w.query + (w.query.includes('?') ? '&' : '?') + 'stalllog' + (process.env.E2E_TRACE ? '&trace' : ''));
    await t.until(w.launcher ? 'Module.pictureShown' : 'Module.gameMs > 500', 240000, w.name + ': the game runs');
    // a save put into the page's save folder first, then the page again
    if (w.setup) {
      if (!(await w.setup(t))) {
        log(w.name, 'skipped: no save to start from');
        return null;
      }
      await t.go(w.query + (w.query.includes('?') ? '&' : '?') + 'stalllog' + (process.env.E2E_TRACE ? '&trace' : ''));
      await sleep(1000);
      await t.until('Module.gameMs > 500', 240000, w.name + ': the game runs again');
    }
    // the first scene's own start waited as it always did: from here on
    const t0 = await t.ev('performance.now()');
    // the page's queue every 2 s: what runs, what is still planned (E2E_QLOG=1)
    let qlog = [], sampling = !!process.env.E2E_QLOG;
    const sampler = (async () => {
      while (sampling) {
        qlog.push(await t.ev(`(q => [Math.round(performance.now()), q.holds, q.cur.length, q.running.map((j) => (j.current ? 'cur' : j.key)),
          q.plan.map((j) => j.key).slice(0, 8), q.plan.length, (self.__sc.slice(-1)[0] || [])[1]])(BloomooBundle.queue)`).catch(() => null));
        await sleep(2000);
      }
    })();
    if (w.steps) await w.steps(t);
    else await sleep(w.ms || 60000);
    sampling = false;
    await sampler;
    const t1 = await t.ev('performance.now()');
    out.scenes = await t.ev('__sc');
    // from the game's first picture on (a wait the page's start had before it is the boot's)
    const from = Math.min(t0, (await t.ev("self.__first || 0")) || t0);
    out.waits = await t.ev(`(Module.fileWaits || []).filter((w) => w[3] >= ${from} && w[3] <= ${t1})`);
    out.stalls = await t.ev(`BloomooBundle.stalls.filter((s) => s.at >= ${t0} && s.at <= ${t1})`);
    out.errors = t.errors.slice();
    out.clicks = t.clicks || [];
    out.first = await t.ev('self.__first || 0');
    // the page's own start: the wasm, its script, the game's index, manifest and scripts (start, end, bytes), and the
    // first request's files
    out.boot = await t.ev(`performance.getEntriesByType('resource').filter((e) => /game(-mt)?\\.(wasm|js)|index\\.txt|manifest\\.txt|_cnv\\.bin|cursors\\.dat|bundle\\.js|launcher/.test(e.name))
      .map((e) => [e.name.replace(/^https?:\\/\\/[^/]+\\//, '').split('?')[0], Math.round(e.startTime), Math.round(e.responseEnd), e.transferSize])`).catch(() => []);
    out.qlog = qlog;
    out.ahead = await t.ev('BloomooBundle.queue.stats.ahead').catch(() => null);
    out.notes = t.notes || [];
    out.entry = t.entry || null;
    out.picks = t.picks || null;
    out.pickFrom = t.pickFrom || 0;
    out.extra = t.extra || null;
    out.unresolved = t.console.filter((l) => /^prefetch: /.test(l));
    out.cnvReads = await t.ev('Module.cnvReads || []').catch(() => []);
    // the responses in the page's time
    const off = (await t.ev('performance.now()')) - Date.now();
    out.net = t.net.map(([d, b, u]) => [Math.round(d + off), b, u]);
    const pt = (d) => (d ? Math.round(d + off) : 0);
    out.reqs = [...t.reqs.values()].map((r) => ({ ...r, sent: pt(r.sent), first: pt(r.first), last: pt(r.last) }));
    out.pics = await t.ev('self.__pics || []').catch(() => []);
    // a file asked for twice up to the game's first picture (a pick's: the game's first real one) (the page's early
    // start and the engine's own request must split the start between them); past it a next scene's job cut by the
    // scene's own request and asked again (rikn's START to CUTSCENKI, live as well) would count
    const seen = new Map(), upTo = (t.entry && t.entry.from === 'launcher' && t.entry.sceneAt) || out.first || 0;
    out.asked = (t.asked || []).map(([d, list]) => [Math.round(d + off), list]);
    for (const [d, list] of t.asked || []) {
      if (d + off > upTo) continue;
      for (const f of list) seen.set(f, (seen.get(f) || 0) + 1);
    }
    out.twice = [...seen].filter(([, n]) => n > 1).map(([f, n]) => f + ' x' + n);
    if (process.env.E2E_TRACE) out.console = t.console.slice();
  } finally {
    await t.close();
  }
  return out;
}

// the waits that end after the game's first picture (the page's own start, its boot and the first scene's start
// files before that, nothing could fetch ahead): what the first scene reads once it runs counts, as every later scene
function late(o) {
  return o.waits.filter((x) => x[3] > (o.first || 0));
}

function report(o) {
  const big = o.waits.filter((x) => x[1] >= 100);
  log(o.name, 'scenes', o.scenes.map((s) => s[1]).join(' > '));
  log(o.name, 'past the first scene', late(o).filter((x) => x[1] >= 100).length, 'of 100 ms or more');
  log(o.name, 'waits', o.waits.length, '(' + big.length + ' of 100 ms or more), total', o.waits.reduce((a, x) => a + x[1], 0), 'ms');
  for (const x of o.waits) {
    // the queue's note on it: the closest urgent get of that file
    const s = o.stalls.filter((s) => s.kind === 'p0' && x[0].toLowerCase().endsWith(s.file.toLowerCase().replace(/^[^/]+\//, '')))
      .sort((a, b) => Math.abs(a.at - x[3]) - Math.abs(b.at - x[3]))[0];
    const at = o.scenes.filter((c) => c[0] <= x[3]).pop();
    log('  ', x[2], x[1] + ' ms', at ? at[1] : '?', x[0], s ? `[${s.state}${s.key ? ' ' + s.key : ''}${s.cache ? ', from the cache' : ''}, in ${s.scene}]` : '');
  }
  for (const s of o.stalls.filter((s) => s.kind === 'p1' && s.ms >= 100))
    log('   request', s.ms + ' ms', s.files, 'files in', s.scene, JSON.stringify(s.state), 'net', s.net, 'first', s.first.slice(0, 6).join(' '));
}

// --rooms: each wait to the room the game was in then (the last room board it read, Module.cnvReads), and whether that
// was the walk's first room on its first entry (the load's: it may wait for the line); `rooms` the boards that are rooms
function byRoom(o, rooms) {
  const reads = (o.cnvReads || []).map(([f, at]) => [f.split('/').pop().replace(/\.cnv$/, ''), at]).filter(([r]) => rooms.has(r));
  // the entries: a read of a room other than the one the game was in
  const entries = [];
  for (const [r, at] of reads) if (!entries.length || entries[entries.length - 1][0] !== r) entries.push([r, at]);
  const firstEnd = entries.length > 1 ? entries[1][1] : Infinity;
  const rows = o.waits.filter((x) => x[3] > (o.first || 0)).map((x) => {
    const e = entries.filter((e) => e[1] <= x[3]).pop();
    return { file: x[0], ms: x[1], kind: x[2], room: e ? e[0] : '(before a room)', first: !e || x[3] < firstEnd };
  });
  return { entries, rows };
}

// --sweep: each wait to the scene the game was in then (the page's scene list), whether that was the scene's first
// entry in the walk or a later one, and the board it read last there (a cnv no scene owns: a plansza, a room, a
// level; Module.cnvReads); `own` the scenes' own cnvs (lower case paths)
function byScene(o, own) {
  const entries = [];
  for (const [at, s] of o.scenes) entries.push([s, at]);
  const reads = (o.cnvReads || []).filter(([f]) => !own.has(f.toLowerCase()));
  const rows = late(o).map((x) => {
    const e = entries.filter((e) => e[1] <= x[3]);
    const cur = e.length ? e[e.length - 1] : null;
    const n = cur ? e.filter((y) => y[0] === cur[0]).length : 0;
    const b = reads.filter(([, at]) => at <= x[3] && (!cur || at >= cur[1])).pop();
    return { file: x[0], ms: x[1], kind: x[2], scene: cur ? cur[0] : '(before a scene)', entry: n, first: n <= 1,
      board: b ? b[0].split('/').pop() : '' };
  });
  // the scene changes, each with what the page took on the wire while it was the scene, its first read board (a
  // cutscene's table or a room: what the scene was showing) and its waits of 100 ms or more
  // a board read (a cutscene's table, a room's cnv) is a change of its own: rikn's intro is one scene, CUTSCENKI,
  // its cutscenes one board after the other
  const places = entries.map(([s, at]) => [s, at])
    .concat(reads.map(([f, at]) => [null, at, f.split('/').slice(-2).join('/')]))
    .sort((a, b) => a[1] - b[1]);
  let scene = '';
  const changes = [];
  for (const p of places) {
    if (p[0] !== null) scene = p[0];
    const name = p[0] !== null ? p[0] : scene + ' ' + p[2];
    if (changes.length && changes[changes.length - 1].at === p[1]) changes[changes.length - 1].scene = name;
    else changes.push({ scene: name, at: p[1] });
  }
  changes.forEach((c, i) => {
    const end = i + 1 < changes.length ? changes[i + 1].at : Infinity;
    c.bytes = (o.net || []).filter(([t]) => t >= c.at && t < end).reduce((a, x) => a + x[1], 0);
    c.waits = o.waits.filter((x) => x[3] >= c.at && x[3] < end && x[1] >= 100).map((x) => [x[1], x[0]]);
    c.fetched = (o.net || []).filter(([t]) => t >= c.at && t < end).map((x) => x[2]);
  });
  return { entries: entries.map((e) => e[0]), rows, changes };
}

// a jump's timeline (jumpWalk): every request on the line from a second before the jump to the target's first
// picture, in ms from the jump: sent, first byte, last byte, its lane (demand: the engine's own requests and urgent
// gets; prefetch: the background's, asked for at low priority), bytes, files and how many of them are the target's
// start files; the requests of each lane on their way every 250 ms; the waits of 100 ms or more
function timeline(o, game) {
  const e = o.entry, man = fs.readFileSync(path.join(DIST, 'data', game, 'manifest.txt'), 'utf8').split('\n').map((l) => l.split('\t'));
  const stored = new Map(fs.readFileSync(path.join(DIST, 'data', game, 'index.txt'), 'utf8').split('\n').map((l) => l.split('\t'))
    .filter((c) => c.length >= 4).map((c) => [c[0].toLowerCase(), [c[1], +c[2]]]));
  const line = man.find((c) => c[0] === 'scene' && c[1] === e.to) || [];
  const start = new Set(line.slice(2).map((f) => (stored.get(f.toLowerCase()) || [''])[0]).filter(Boolean));
  const startBytes = line.slice(2).reduce((a, f) => a + ((stored.get(f.toLowerCase()) || [0, 0])[1]), 0);
  const end = e.picAt || e.at + 30000;
  const lane = (r) => (r.pri === 'Low' || r.pri === 'VeryLow' ? 'prefetch' : 'demand');
  const rows = (o.reqs || []).filter((r) => r.sent <= end && (!r.last || r.last >= e.at - 1000) && /^(api\/bundle|data\/)/.test(r.u))
    .map((r) => ({ lane: lane(r), sent: r.sent - e.at, first: r.first ? r.first - e.at : null, last: r.last ? r.last - e.at : null,
      bytes: r.bytes, files: r.files.length, start: r.files.filter((f) => start.has(f)).length, u: r.u, failed: r.failed }))
    .sort((a, b) => a.sent - b.sent);
  const conc = [];
  for (let ms = -1000; ms <= end - e.at; ms += 250) {
    const on = rows.filter((r) => r.sent <= ms && (r.last === null || r.last > ms));
    conc.push([ms, on.filter((r) => r.lane === 'demand').length, on.filter((r) => r.lane === 'prefetch').length]);
  }
  const waits = o.waits.filter((x) => x[3] >= e.at && x[1] >= 100).map((x) => [x[3] - e.at, x[1], x[2], x[0]]);
  log(o.name, 'timeline: the jump', e.from, '->', e.to, 'at 0, the scene at', e.sceneAt ? e.sceneAt - e.at : -1, 'ms, its first picture at', e.ms, 'ms;',
    'its start', start.size, 'files', (startBytes / 1e6).toFixed(2), 'MB');
  for (const r of rows)
    log('   req', r.lane.padEnd(8), 'sent', String(r.sent).padStart(6), 'first', String(r.first).padStart(6), 'last', String(r.last).padStart(6),
      (r.bytes / 1e3).toFixed(0).padStart(6) + ' kB', r.files + ' files', r.start ? r.start + ' of the start' : '', r.failed ? 'cut' : '', r.u.slice(0, 60));
  log('   on the line (ms: demand, prefetch)', conc.map((c) => c[0] + ':' + c[1] + ',' + c[2]).join(' '));
  for (const w of waits) log('   wait at', w[0], 'ms,', w[1], 'ms', w[2], w[3]);
  return { rows, conc, waits, startFiles: start.size, startBytes };
}

// clicks every so often at the spots the walk names (or anywhere when it names none), for `ms`
function clicker(spots, ms, every) {
  return async (t) => {
    const end = Date.now() + ms;
    let i = 0;
    while (Date.now() < end) {
      const [x, y] = spots ? spots[i++ % spots.length] : [40 + Math.random() * 720, 40 + Math.random() * 520];
      await t.click(x, y);
      await sleep(every || 1500);
    }
  };
}

// the clickable spots of the screen as the engine finds them (Input::findAt through bloomoo_ring_wants), on a
// 16 px grid, gathered into spots (the middle of each run of cells)
async function spots(t) {
  return t.ev(`(() => {
    const M = Module, out = [], seen = new Set(), on = (x, y) => M._bloomoo_ring_wants(x, y) === 1;
    for (let y = 8; y < 600; y += 16)
      for (let x = 8; x < 800; x += 16) {
        const k = x + ',' + y;
        if (seen.has(k) || !on(x, y)) continue;
        // the cells joined to this one
        const st = [[x, y]], cells = [];
        seen.add(k);
        while (st.length) {
          const [a, b] = st.pop();
          cells.push([a, b]);
          for (const [c, d] of [[a + 16, b], [a - 16, b], [a, b + 16], [a, b - 16]]) {
            const kk = c + ',' + d;
            if (c < 0 || d < 0 || c >= 800 || d >= 600 || seen.has(kk) || !on(c, d)) continue;
            seen.add(kk);
            st.push([c, d]);
          }
        }
        // the cell closest to the middle (a spot that is a ring is still hit on itself)
        const mx = cells.reduce((s, c) => s + c[0], 0) / cells.length, my = cells.reduce((s, c) => s + c[1], 0) / cells.length;
        cells.sort((p, q) => Math.hypot(p[0] - mx, p[1] - my) - Math.hypot(q[0] - mx, q[1] - my));
        out.push([cells[0][0], cells[0][1], cells.length]);
      }
    return out;
  })()`);
}

// a player: in each scene the page's queue is given its time (`think` ms at most, less once it is quiet),
// then one of the scene's clickable spots not clicked yet in it (any once all were) is clicked; `ms` in all.
// `wild` of the clicks go to a point off every spot instead (what a scene's own mouse code picks up: ric's hills,
// clicked through MOUSE and GETGRAPHICSAT), `away` the spots' cells kept clear by that many pixels. `guard` (optional):
// `before(t)` runs before each click, `ok(x, y)` (from `before`'s result) says whether a point may be clicked
function player(ms, think, seed, wild, away, guard) {
  return async (t) => {
    const end = Date.now() + ms, clicked = new Map();
    let s = seed || 1;
    const rnd = () => ((s = (s * 1103515245 + 12345) & 0x7fffffff) >> 8) / (1 << 23);
    let last = '';
    while (Date.now() < end) {
      const sc = await t.scene();
      if (sc !== last) {
        last = sc;
        // a new scene: as long as a player looks at it
        const t0 = Date.now();
        while (Date.now() - t0 < (think || 20000) && !(await t.ev(quiet).catch(() => false))) await sleep(500);
        // the overlay's ahead line then, and whether the page's queue had nothing left to do
        const note = await t.ev('[Module.aheadNote || "", ' + quiet + ']').catch(() => ['', false]);
        t.notes = (t.notes || []).concat([[sc, note[0], note[1], Math.round(Date.now() - t0)]]);
      }
      const ok = guard ? await guard(t) : () => true;
      const sp = (await spots(t).catch(() => [])).filter((p) => ok(p[0], p[1]));
      if (wild && rnd() < wild) {
        // a point at least `away` from every spot
        let x = 0, y = 0;
        for (let k = 0; k < 50; k++) {
          x = 20 + Math.floor(rnd() * 760), y = 20 + Math.floor(rnd() * 560);
          if (ok(x, y) && !sp.some((p) => Math.abs(p[0] - x) < (away || 48) && Math.abs(p[1] - y) < (away || 48))) break;
        }
        await t.click(x, y);
        t.clicks = (t.clicks || []).concat([[sc, x, y, 'w']]);
        await sleep(1500);
        continue;
      }
      if (!sp.length) { await sleep(1000); continue; }
      const done = clicked.get(sc) || new Set();
      clicked.set(sc, done);
      let left = sp.filter((p) => !done.has(p[0] + ',' + p[1]));
      if (!left.length) { done.clear(); left = sp; }
      const p = left[Math.floor(rnd() * left.length)];
      done.add(p[0] + ',' + p[1]);
      await t.click(p[0], p[1]);
      t.clicks = (t.clicks || []).concat([[sc, p[0], p[1]]]);
      await sleep(2500);
    }
  };
}

// a save of the game's folder (E2E_RIC_SAVE: the desktop save-ric of a new game) with the game's sets' first item, where
// a load goes, made `room` (an arcade room): written into the page's save folder (idbfs) for the page to load
function ricSave(room) {
  return async (t) => {
    const dir = process.env.E2E_RIC_SAVE;
    if (!dir || !fs.existsSync(path.join(dir, 'common', 'game0.arr'))) return false;
    const files = [];
    (function walkDir(d, rel) {
      for (const e of fs.readdirSync(d, { withFileTypes: true })) {
        const r = rel ? rel + '/' + e.name : e.name;
        if (e.isDirectory()) walkDir(path.join(d, e.name), r);
        else files.push([r, fs.readFileSync(path.join(d, e.name))]);
      }
    })(dir, '');
    // the array file: u32 count, per item u32 type (2 a string), u32 length, the bytes
    const sets = files.find((f) => f[0].toLowerCase() === 'common/game0.arr');
    const b = sets[1], n = b.readUInt32LE(0), items = [];
    for (let i = 0, at = 4; i < n; i++) {
      const type = b.readUInt32LE(at), len = b.readUInt32LE(at + 4);
      items.push([type, b.subarray(at + 8, at + 8 + len)]);
      at += 8 + len;
    }
    items[0] = [2, Buffer.from(room)];
    const parts = [Buffer.alloc(4)];
    parts[0].writeUInt32LE(n);
    for (const [type, v] of items) {
      const h = Buffer.alloc(8);
      h.writeUInt32LE(type);
      h.writeUInt32LE(v.length, 4);
      parts.push(h, v);
    }
    sets[1] = Buffer.concat(parts);
    // a save made before the intro reached the hills (HILLS' __INIT__ clears it) keeps S_BFIRSTINTRO=TRUE in the ini,
    // and START's __INIT__ then runs G_MENU^NEWGAMESTART and goes to INTRO_1 (Start.cnv BFITMP0): a new game over the
    // save. FALSE, as after the hills, leaves START at its menu with continue armed (G_MENU^SETRESUME)
    const ini = files.find((f) => f[0].toLowerCase() === 'czarodzieje.ini');
    if (ini) ini[1] = Buffer.from(ini[1].toString('latin1').replace(/^S_BFIRSTINTRO=TRUE/m, 'S_BFIRSTINTRO=FALSE'), 'latin1');
    const list = files.map(([r, d]) => [r, d.toString('base64')]);
    return t.ev(`(async () => {
      const FS = Module.FS, root = '/save-ric';
      for (const [r, b64] of ${JSON.stringify(list)}) {
        const p = root + '/' + r;
        FS.mkdirTree(p.slice(0, p.lastIndexOf('/')));
        FS.writeFile(p, Uint8Array.from(atob(b64), (c) => c.charCodeAt(0)));
      }
      await new Promise((res, rej) => FS.syncfs(false, (e) => (e ? rej(e) : res())));
      return true;
    })()`);
  };
}

// START's menu: hidden above the screen at first (M_IPOSY -540). its enter button (BTNMENU, drawn by M_ENTER) runs TOGGLE,
// which slides the menu in (M_ANNSTL moves M_GRPMENU 20 px a frame; TOGGLE does nothing while it moves). then the
// continue (BTNCONTINUE, drawn by M_CONTINUE, armed by START's G_MENU^SETRESUME) runs RESUMEGAME: GAME0.ARR's first item
// is the scene START's _LOADGAME_ goes to (ARCADE for an arcade room) once the menu slid out again; then `then`
function resume(then) {
  return async (t) => {
    const at = (n) => `Module.ccall('bloomoo_object_at', 'number', ['string'], ['G_MENU|${n}'])`;
    // x * 65536 + y, y negative above the screen
    const xy = (v) => {
      const x = Math.round(v / 65536);
      return [x, v - x * 65536];
    };
    const left = `(() => { const s = self.__sc; return s.length && s[s.length - 1][1] !== 'START'; })()`;
    // the button standing still for 2 s
    const still = async (n) => {
      let v = await t.ev(at(n)), k = 0;
      while (k < 8) {
        await sleep(250);
        const w = await t.ev(at(n));
        k = w === v && w >= 0 ? k + 1 : 0;
        v = w;
      }
      return xy(v);
    };
    const press = async (n, what) => {
      const [x, y] = await still(n);
      await t.click(x, y);
      t.clicks = (t.clicks || []).concat([['START', x, y, what]]);
      log('ric-rooms', what, 'clicked at', x, y);
    };
    await t.until(`(${at('M_CONTINUE')}) >= 0`, 60000, 'the menu');
    for (let k = 0; k < 3 && !(await t.ev(left)); k++) {
      if ((await still('M_CONTINUE'))[1] < 0) await press('M_ENTER', 'enter');
      if ((await still('M_CONTINUE'))[1] < 0) continue;
      await press('M_CONTINUE', 'continue');
      const t0 = Date.now();
      while (Date.now() - t0 < 30000 && !(await t.ev(left))) await sleep(250);
    }
    await t.until(left, 60000, 'the load');
    await then(t);
  };
}

// ric's main menu (G_MENU) stays out of a room walk: its enter button (M_ENTER, top right) opens it, and its new game /
// exit buttons left the rooms for the intro and the launcher. a menu found open (M_CONTINUE on the screen) is closed
// with the enter button first
async function ricMenuGuard(t) {
  const at = (n) => t.ev(`Module.ccall('bloomoo_object_at', 'number', ['string'], ['G_MENU|${n}'])`).catch(() => -1);
  const xy = (v) => {
    const x = Math.round(v / 65536);
    return [x, v - x * 65536];
  };
  const c = await at('M_CONTINUE'), e = await at('M_ENTER');
  if (c >= 0 && e >= 0 && xy(c)[1] >= 0) {
    await t.click(...xy(e));
    t.clicks = (t.clicks || []).concat([['menu', ...xy(e), 'close']]);
    await sleep(3000);
  }
  const [ex, ey] = e >= 0 ? xy(e) : [-1000, -1000];
  return (x, y) => Math.abs(x - ex) > 64 || Math.abs(y - ey) > 64;
}

// an intro watched: no click at all, except in the `menus` scenes (rikn's slot menu, where a new game starts the
// intro proper), where a clickable spot is clicked every 3 s until the scene changes; for `ms` or until `end` (a
// scene the intro leads to: the menu, the first played scene) has been the scene for 10 s
function intro(ms, menus, end) {
  return async (t) => {
    const t0 = Date.now();
    let at = 0, endSince = 0;
    while (Date.now() - t0 < ms) {
      const sc = await t.scene();
      if (end && end.includes(sc)) {
        endSince = endSince || Date.now();
        if (Date.now() - endSince > 10000) return;
      } else endSince = 0;
      if (menus && menus.includes(sc)) {
        const sp = await spots(t).catch(() => []);
        if (sp.length) {
          const p = sp[at++ % sp.length];
          await t.click(p[0], p[1]);
          t.clicks = (t.clicks || []).concat([[sc, p[0], p[1], 'menu']]);
        }
        await sleep(3000);
      } else await sleep(500);
    }
  };
}

// --scenes: the page at `from` (the scene that links to `to`), its queue given its time, then a goto to `to`, timed
// to the scene's change (its start in, the hold over); then the player in it for `ms`
function enterFrom(from, to, ms, seed) {
  return async (t) => {
    if (from) {
      await t.until(`(() => { const s = self.__sc; return s.length && s[s.length - 1][1] === ${JSON.stringify(from)}; })()`, 60000, 'the scene ' + from).catch(() => {});
      const t0 = Date.now();
      while (Date.now() - t0 < 25000 && !(await t.ev(quiet).catch(() => false))) await sleep(500);
      await sleep(1000);
    }
    const at = await t.ev('performance.now()');
    if (from) await t.ev(`Module.ccall('bloomoo_goto', null, ['string'], [${JSON.stringify(to)}]), 1`);
    const sceneAt = await t.until(`(() => { const s = self.__sc; const l = s[s.length - 1]; return l && l[1] === ${JSON.stringify(to)} && l[0] >= ${from ? at : 0} ? l[0] : 0; })()`, 120000, 'the scene ' + to)
      .catch(() => 0);
    // a start of its own: to the game's first picture from the page's start
    const first = from ? 0 : await t.ev('self.__first || 0');
    t.entry = { from, to, at: Math.round(at), sceneAt: Math.round(sceneAt), ms: from ? (sceneAt ? Math.round(sceneAt - at) : -1) : Math.round(first) };
    await player(ms, 20000, seed, 0.3, 48)(t);
  };
}

// ric's arcade: a room loaded cold from a save made there (ricSave, resume) and each of its items picked up: once the
// room's cnv was read and its first item shows, `look` ms later the room's ANNOBJECTn of `items` (its _def table's rows
// with a picture, in order) clicked one after the other, `every` ms apart (kretes walks there and takes it: the item's
// talk array <room>\<item>.ARR and its wavs, its inventory picture ITEMS\<item>_BUT.ANN). the waits from the first pick
// on are the walk's (t.pickFrom); the room's own start before it is its entry
function roomItems(room, items, look, every) {
  return async (t) => {
    const cnv = '/' + room.toLowerCase() + '.cnv';
    const readAt = await t.until(`(() => { const r = (Module.cnvReads || []).find(([f]) => f.endsWith(${JSON.stringify(cnv)})); return r ? r[1] : 0; })()`,
      120000, 'the room ' + room);
    const obj = (n) => `Module.ccall('bloomoo_object_at', 'number', ['string'], ['ANNOBJECT${n}'])`;
    const shown = await t.until(`(${obj(items[0])}) >= 0 ? performance.now() : 0`, 120000, 'the room\'s items');
    t.entry = { to: room, at: Math.round(readAt), sceneAt: Math.round(readAt), ms: Math.round(shown - readAt) };
    await sleep(look);
    t.picks = [];
    for (const n of items) {
      const v = await t.ev(obj(n));
      if (v < 0) { log('room', room, 'ANNOBJECT' + n, 'not shown'); continue; }
      const x = Math.round(v / 65536), y = v - x * 65536;
      const when = await t.ev('performance.now()');
      t.pickFrom = t.pickFrom || when;
      await t.click(x, y);
      t.picks.push([n, Math.round(when), x, y]);
      t.clicks = (t.clicks || []).concat([[room, x, y, 'ANNOBJECT' + n]]);
      await sleep(every);
    }
  };
}

// the launcher's pick: the launcher's picture up for `look` ms, then the game's tile clicked (its art's middle, as
// launcher_e2e's ART), timed to the game's first real picture (t.pick: ms from the click); then the game by itself
const ART = { risp: [160, 155], riu: [400, 155], ric: [640, 155], rikn: [400, 411], rikwa: [640, 411], riwc: [160, 411] };
function pickWalk(g, look, ms) {
  return async (t) => {
    await sleep(look);
    // the pointer on the tile a second before the click, as a player's (the page may start the game's start set then)
    await t.hover(...ART[g]);
    await sleep(1000);
    const clickAt = await t.ev('performance.now()');
    await t.click(...ART[g]);
    const at = await t.until(`Module.realPicture && Module.gameId === ${JSON.stringify(g)} ? performance.now() : 0`, 240000, g + "'s first picture").catch(() => 0);
    t.entry = { from: 'launcher', to: g, at: Math.round(clickAt), sceneAt: Math.round(at), ms: at ? Math.round(at - clickAt) : -1 };
    await sleep(ms);
  };
}

// a jump from a menu into a scene nothing fetched ahead yet (the menu's far scenes come last, start files only): the
// page cold at the game, `before(t)` in the scenes before the menu (a save's values given, the intro clicked
// through), the menu looked at for E2E_LOOK ms (3 s), then `go(t)` (a click on the menu's button, or the page's goto);
// timed from the jump to the target's first picture (its first frame with the clock running), with every request on
// the line (t.reqs) for the timeline
const LOOK = +(process.env.E2E_LOOK || 3000);
// `look`: the menu's time instead of E2E_LOOK (a player who clicks at once)
function jumpWalk(menu, to, go, before, look) {
  return async (t) => {
    const sceneIs = (n) => `(() => { const s = self.__sc; return s.length && s[s.length - 1][1] === ${JSON.stringify(n)}; })()`;
    const t0 = Date.now();
    for (let k = 0; !(await t.ev(sceneIs(menu))); k++) {
      if (Date.now() - t0 > 300000) throw new Error('the menu ' + menu + ' never came');
      if (before && k % 8 === 0) await before(t);
      await sleep(200);
    }
    await sleep(look === undefined ? LOOK : look);
    const at = await t.ev('performance.now()');
    await go(t);
    const pic = await t.until(`((self.__pics || []).find((p) => p[1] === ${JSON.stringify(to)} && p[0] >= ${at}) || [0])[0]`, 120000, 'the picture of ' + to).catch(() => 0);
    const sceneAt = await t.ev(`((self.__sc || []).find((s) => s[1] === ${JSON.stringify(to)} && s[0] >= ${at}) || [0])[0]`);
    t.entry = { from: menu, to, at: Math.round(at), sceneAt: Math.round(sceneAt), picAt: Math.round(pic), ms: pic ? Math.round(pic - at) : -1 };
    log('jump', menu, '->', to, 'click to the scene', sceneAt ? Math.round(sceneAt - at) : -1, 'ms, to its first picture', t.entry.ms, 'ms');
    await sleep(5000);
  };
}
// riu: a save with chapters 1 and 2 open (PRZYGODA's VARROZDZIAL1 and 2, chapter 2's last scene VARLEVEL2, as
// s2_0_intro2's DOBUDY, s14_2's DOS14_3 and the chapter's scenes leave them) given to the intro's scenes; the first
// intro clicked through (its MOUSE:ONCLICK=DOINTRO2), the second goes to the menu by itself (COND1: VARROZDZIAL1 is 1;
// a click there would start chapter 1), then the menu's chapter 2 button (BUTTONROZDZIAL2, 160,418 .. 303,572):
// BEHGOTOROZDZIAL(2, "S14_3_PODWORKO")
async function riuChapter2(t) {
  const set = (n, v) => `Module.ccall('bloomoo_setvar', null, ['string', 'string'], ['${n}', '${v}'])`;
  await t.ev(`${set('VARROZDZIAL1', '1')}, ${set('VARROZDZIAL2', '1')}, ${set('VARLEVEL2', 'S14_3_PODWORKO')}, 1`);
  if ((await t.scene()) === 'S1_0_INTRO1') await t.click(400, 300);
}
const pageGoto = (to) => (t) => t.ev(`Module.ccall('bloomoo_goto', null, ['string'], [${JSON.stringify(to)}]), 1`);

// rikn's PARYZ (ARCADE in room paryz) as its start asks for it: ARCADE's line, the paryz board with what its tables
// name, the room's music. stored path -> [logical, bytes, hash], from the dist's manifest and index
function paryzSet() {
  const home = path.join(DIST, 'data', 'rikn');
  const idx = new Map();
  for (const l of fs.readFileSync(path.join(home, 'index.txt'), 'utf8').split('\n')) {
    const c = l.split('\t');
    if (c.length >= 3) idx.set(c[0].toLowerCase(), [c[1], +c[2], c[3] || '']);
  }
  const refs = new Map();
  let arcade = [];
  for (const l of fs.readFileSync(path.join(home, 'manifest.txt'), 'utf8').split('\n')) {
    const c = l.split('\t');
    if (c[0] === 'file') refs.set(c[1], c.slice(2));
    if (c[0] === 'scene' && c[1] === 'ARCADE') arcade = c.slice(2);
  }
  // formats::expandNamed: what a list's tables name, followed while the additions stay under 8 MB; `pick`: which of
  // the given entries are followed (expandScene: the scene's own cnv, its classes and sequences)
  const size = (f) => (idx.get(f) || [0, 0])[1];
  const expand = (given, pick) => {
    const list = given.slice(), seen = new Set(list);
    let extra = 0;
    for (let i = 0; i < list.length; i++) {
      if (pick && i < given.length && !pick(list[i])) continue;
      const add = (refs.get(list[i]) || []).filter((f) => !seen.has(f));
      const b = add.reduce((a, f) => a + size(f), 0);
      if (extra + b > (8 << 20)) continue;
      extra += b;
      for (const f of add) { seen.add(f); list.push(f); }
    }
    return list;
  };
  const cnv = arcade.find((f) => f.endsWith('.cnv'));
  const list = [...expand(arcade, (f) => f === cnv || /\.(class|seq)$/.test(f)), ...expand(['dane/game/przygoda/arcade/paryz.cnv']), 'paryz.wav'];
  const seen = new Set(list);
  const out = {};
  for (const f of list) {
    const e = idx.get(f);
    if (e) out[e[0]] = [f, e[1], e[2]];
  }
  // the stub's pixel copies (pixels lines: the copy stored under shared/)
  for (const l of fs.readFileSync(path.join(home, 'manifest.txt'), 'utf8').split('\n')) {
    const c = l.split('\t');
    if (c[0] === 'pixels' && seen.has(c[1])) {
      const e = idx.get(c[2].toLowerCase());
      if (e) out[e[0]] = [c[2], e[1], e[2]];
    }
  }
  return out;
}

// rikn's new game from the launcher's pick to PARYZ: START, CUTSCENKI's title, MENUSLOTY (2 s, as a player looks, then
// the first slot), the intro's cutscenes (00a, 00b, 01_paryz) watched, or each one clicked away as soon as it takes a
// click (`skip`), then ARCADE in room paryz for 25 s. t.extra: PARYZ's start set and how much of it the page's cache
// held when 01_paryz began and at ARCADE's entry (the cache's own list: what any load put there)
function paryzWalk(skip) {
  return async (t) => {
    const set = paryzSet();
    const files = Object.keys(set);
    const held = async () => t.ev(`(async () => {
      const set = ${JSON.stringify(set)};
      let n = 0, bytes = 0, all = 0, allBytes = 0;
      for (const s of ${JSON.stringify(files)}) {
        const [, b, h] = set[s];
        all++; allBytes += b;
        if (await BloomooCacheSize.match('data/' + s + (h ? '?h=' + h : ''))) { n++; bytes += b; }
      }
      return [Math.round(performance.now()), n, all, bytes, allBytes];
    })()`).catch(() => null);
    t.extra = { files: files.length, bytes: files.reduce((a, s) => a + set[s][1], 0), set: files };
    await sleep(2000);
    await t.hover(...ART.rikn);
    await sleep(1000);
    await t.click(...ART.rikn);
    const t0 = Date.now();
    let slotAt = 0, arcadeAt = 0, at01 = 0;
    while (Date.now() - t0 < 600000) {
      const sc = await t.scene();
      if (!at01) {
        const r = await t.ev("(Module.cnvReads || []).find((r) => /01_paryz/.test(r[0]))").catch(() => null);
        if (r) { at01 = r[1]; t.extra.at01 = await held(); }
      }
      if (sc === 'MENUSLOTY' && !arcadeAt) {
        if (!slotAt) { await sleep(2000); slotAt = Date.now(); }
        if (Date.now() - slotAt < 30000) {
          // the first drawer (the engine's clickable spots, as intro() clicks them; rikn's first slot at 584, 232)
          const sp = await spots(t).catch(() => []);
          const [x, y] = sp.length ? sp[0] : [584, 232];
          await t.click(x, y);
          t.clicks = (t.clicks || []).concat([[sc, x, y, 'slot']]);
          await sleep(3000);
          continue;
        }
      }
      if (sc === 'CUTSCENKI' && skip) {
        await t.click(400, 300);
        t.clicks = (t.clicks || []).concat([[sc, 400, 300, 'skip']]);
        await sleep(1500);
        continue;
      }
      if (sc === 'ARCADE' && !arcadeAt) {
        arcadeAt = Date.now();
        t.extra.atArcade = await held();
      }
      if (arcadeAt && Date.now() - arcadeAt > 25000) break;
      await sleep(300);
    }
  };
}

// the walk's own assertion (the intro's cutscenes before it start cold and may wait): PARYZ's whole start set in the
// cache as ARCADE comes, and no wait of 100 ms or more in ARCADE
function paryzCheck(o) {
  const h = o.extra && o.extra.atArcade;
  assert.ok(h, o.name + ': ARCADE came');
  assert.strictEqual(h[1], h[2], o.name + ": PARYZ's start set held at ARCADE's entry");
  assert.deepStrictEqual(o.byScene.rows.filter((x) => x.scene === 'ARCADE' && x.ms >= 100), [], o.name + ': ARCADE waited on the network');
  assert.deepStrictEqual(o.errors, [], o.name + ': no errors');
}

const WALKS = [
  // riu's menu into chapter 2 (S14_3_PODWORKO), cold
  { name: 'riu-chapter2', game: 'riu', query: '?nosw&game=riu', steps: jumpWalk('MENUGLOWNE', 'S14_3_PODWORKO', (t) => t.click(231, 495), riuChapter2), own: true },
  // the same, the button clicked half a second after the menu came: nothing of chapter 2 ahead yet
  { name: 'riu-chapter2-now', game: 'riu', query: '?nosw&game=riu', steps: jumpWalk('MENUGLOWNE', 'S14_3_PODWORKO', (t) => t.click(231, 495), riuChapter2, 500), own: true },
  // the same in every game: the page cold at a menu, then the page's goto into a scene the menu's preload has not
  // reached (a far one, last in its list, or one it does not link)
  ...[['rikn', 'MENUSLOTY', 'MAPA'], ['rikwa', 'MG', 'PIRACI'], ['riwc', 'START', 'CS_SWIETLANAFUT'], ['ric', 'HILLS', 'CREDITS'],
    ['riu', 'MENUGLOWNE', 'S14_3_PODWORKO'], ['risp', 'MENUGLOWNE', '25PAPUGI']].map(([g, menu, to]) =>
    ({ name: g + '-jump', game: g, query: '?nosw&game=' + g + '&scene=' + menu, steps: jumpWalk(menu, to, pageGoto(to)), own: true })),
  // rikn's new game to PARYZ (ARCADE, room paryz): the intro watched, and each cutscene clicked away
  { name: 'rikn-paryz', game: 'rikn', query: '?nosw', launcher: true, steps: paryzWalk(false), own: true, check: paryzCheck },
  { name: 'rikn-paryz-skip', game: 'rikn', query: '?nosw', launcher: true, steps: paryzWalk(true), own: true, check: paryzCheck },
  // the launcher shown for 2 s, then the game picked
  ...['rikn', 'rikwa', 'riwc', 'ric', 'riu', 'risp'].map((g) => ({ name: g + '-pick', game: g, query: '?nosw', launcher: true, steps: pickWalk(g, 2000, 15000), own: true })),
  // the intros watched, cold, with every scene change and cutscene timed (own: per change bytes and waits)
  { name: 'rikn-intro', game: 'rikn', query: '?nosw&game=rikn', steps: intro(420000, ['MENUSLOTY'], ['ZAJEZDNIA']), own: true },
  { name: 'rikwa-intro', game: 'rikwa', query: '?nosw&game=rikwa', steps: intro(240000, [], ['MG']), own: true },
  { name: 'riwc-intro2', game: 'riwc', query: '?nosw&game=riwc', steps: intro(300000, [], ['START']), own: true },
  { name: 'ric-intro2', game: 'ric', query: '?nosw&game=ric', steps: intro(300000, [], ['HILLS']), own: true },
  { name: 'riu-intro', game: 'riu', query: '?nosw&game=riu', steps: intro(300000, [], ['MENUGLOWNE']), own: true },
  { name: 'risp-intro', game: 'risp', query: '?nosw&game=risp', steps: intro(300000, [], ['MENUGLOWNE']), own: true },
  // the pick to the first picture: the page at the game, 20 s; cold, and warm (a first visit of 60 s before)
  ...['rikn', 'rikwa', 'riwc', 'ric', 'riu', 'risp'].flatMap((g) => [
    { name: g + '-start', game: g, query: '?nosw&game=' + g, ms: 20000, own: true },
    { name: g + '-start-warm', game: g, query: '?nosw&game=' + g, ms: 20000, own: true, setup: async () => { await sleep(60000); return true; } }]),
  // warm: the same, after a first visit that ran the intro for 90 s (the page's caches filled), the page again
  ...['rikn', 'rikwa', 'riwc', 'ric', 'riu', 'risp'].map((g) => ({ name: g + '-intro-warm', game: g, query: '?nosw&game=' + g, own: true,
    setup: async () => { await sleep(90000); return true; },
    steps: intro(300000, g === 'rikn' ? ['MENUSLOTY'] : [], { rikn: ['ZAJEZDNIA'], rikwa: ['MG'], riwc: ['START'], ric: ['HILLS'], riu: ['MENUGLOWNE'], risp: ['MENUGLOWNE'] }[g]) })),
  // ric: a game saved in an arcade room, loaded from the start's menu: the rooms one after the other
  { name: 'ric-rooms', game: 'ric', query: '?nosw&game=ric', setup: ricSave('BIALO'), steps: resume(player(600000, 20000, 9, 0.5, 60, ricMenuGuard)) },
  // ric: the intro by itself into the hills (pagorki); the hills' menu and picks, the arcade's rooms
  { name: 'ric-intro', game: 'ric', query: '?nosw&game=ric', ms: 120000 },
  // the page's start to the game's first picture, and on to the first scene after START
  { name: 'ric-boot', game: 'ric', query: '?nosw&game=ric', ms: 15000 },
  { name: 'rikn-boot', game: 'rikn', query: '?nosw&game=rikn', ms: 15000 },
  { name: 'ric-hills', game: 'ric', query: '?nosw&game=ric&scene=HILLS', steps: player(300000, 20000, 1) },
  { name: 'ric-arcade', game: 'ric', query: '?nosw&game=ric&scene=INTRO_4', steps: player(600000, 20000, 5, 0.85, 120) },
  { name: 'rikn-play', game: 'rikn', query: '?nosw&game=rikn', steps: player(300000, 20000, 2) },
  { name: 'rikn-zajezdnia', game: 'rikn', query: '?nosw&game=rikn&scene=ZAJEZDNIA', steps: player(300000, 20000, 3) },
  { name: 'rikwa-play', game: 'rikwa', query: '?nosw&game=rikwa', steps: player(300000, 20000, 4) },
  { name: 'riwc-intro', game: 'riwc', query: '?nosw&game=riwc', ms: 60000 },
  { name: 'riwc-play', game: 'riwc', query: '?nosw&game=riwc', steps: player(300000, 20000, 6) },
  { name: 'riwc-arcade', game: 'riwc', query: '?nosw&game=riwc&scene=ARCADE', steps: player(300000, 20000, 7) },
  // ric: a room loaded cold from a save made there (E2E_RIC_SAVE), each of its items picked up (E2E_ROOM, E2E_ROOM_ITEMS a
  // comma list of its ANNOBJECT numbers; by default telep_warsztat's 9, the attic: drabina kolo kotwica opona radio
  // sanki stojak szpula tuba)
  { name: 'ric-room-items', game: 'ric', query: '?nosw&game=ric', setup: ricSave(process.env.E2E_ROOM || 'TELEP_WARSZTAT'),
    steps: resume(roomItems(process.env.E2E_ROOM || 'TELEP_WARSZTAT', (process.env.E2E_ROOM_ITEMS || '0,1,2,5,6,7,9,10,11').split(',').map(Number),
      +(process.env.E2E_LOOK_MS || 3000), 7000)) },
  // riu: from its menu, the chapters a player clicks into
  { name: 'riu-play', game: 'riu', query: '?nosw&game=riu', steps: player(300000, 20000, 8, 0.3, 48) },
];

// --reach: no chrome, only the dist's manifests: every goto target of every scene of every game resolved (a scene, an
// episode or a board); what names nothing of the game (no scene, episode, board or file of that name) is listed
if (flag('--reach')) {
  let bad = 0;
  for (const g of fs.readdirSync(path.join(DIST, 'data'))) {
    const p = path.join(DIST, 'data', g, 'manifest.txt');
    if (!fs.existsSync(p)) continue;
    const man = fs.readFileSync(p, 'utf8').split('\n').map((l) => l.split('\t'));
    const count = (k) => man.filter((c) => c[0] === k).reduce((a, c) => a + c.length - 2, 0);
    log(g, 'scenes', man.filter((c) => c[0] === 'scene').length, 'next', count('next'), 'boards', count('fnext'), 'not resolved', count('unresolved'),
      'naming nothing', count('nofile'));
    for (const c of man.filter((c) => c[0] === 'unresolved')) for (const u of c.slice(2)) { log('  ', g, c[1], 'not resolved:', u); bad++; }
    for (const c of man.filter((c) => c[0] === 'nofile')) for (const u of c.slice(2)) log('  ', g, c[1], 'names nothing:', u);
  }
  if (bad) { console.error(bad + ' goto targets not resolved'); process.exit(1); }
  log('ok');
  process.exit(0);
}

(async () => {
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
  try { await fetch(`http://127.0.0.1:${PORT}/`); throw new Error('port ' + PORT + ' is taken'); } catch (e) { if (/taken/.test(e.message)) throw e; }
  const server = spawn('python3', [path.join(__dirname, '../../tools/serve.py'), String(PORT), DIST], { stdio: ['ignore', 'ignore', 'ignore'] });
  const all = [];
  let failed = null;
  try {
    for (let i = 0; i < 100; i++) {
      try { await fetch(`http://127.0.0.1:${PORT}/`); break; } catch (e) { await sleep(100); }
    }
    log('line', KBPS ? KBPS + ' kbit/s ' + RTT + ' ms' : 'unthrottled', DIST);
    // --sweep GAME[,GAME]: every scene of the game's manifest by a start of its own, the player on it for E2E_PLAY_MS;
    // and the manifest's goto targets: none left unresolved (what names nothing of the game is listed apart)
    const walks = SWEEP || ROOMS || SCENES ? [] : WALKS;
    // --scenes GAME: every scene of the game (E2E_SCENES some of them), entered from a scene that links to it (the
    // first whose "next" line names it, its own code's gotos first): the page starts at that one, its queue is given
    // its time (as a player looks at it, 25 s at most), then the page's goto (bloomoo_goto) enters the scene, timed
    // to its first picture, and the player goes on in it for E2E_PLAY_MS. a scene no other one links to starts by
    // itself
    if (SCENES)
      for (const g of SCENES.split(',')) {
        const man = fs.readFileSync(path.join(DIST, 'data', g, 'manifest.txt'), 'utf8').split('\n').map((l) => l.split('\t'));
        const own = new Set(man.filter((c) => c[0] === 'scene').map((c) => (c.slice(2).find((f) => /\.cnv$/.test(f)) || '').toLowerCase()));
        const far = new Map(man.filter((c) => c[0] === 'far').map((c) => [c[1], +c[2]]));
        const nexts = man.filter((c) => c[0] === 'next');
        const pick = process.env.E2E_SCENES ? new Set(process.env.E2E_SCENES.split(',')) : null;
        let k = 0;
        for (const c of man) {
          if (c[0] !== 'scene' || (pick && !pick.has(c[1]))) continue;
          const s = c[1];
          // a near link first (the predecessor's own code), then any
          let from = nexts.find((n) => n[1] !== s && n.slice(2, 2 + (far.has(n[1]) ? far.get(n[1]) : n.length)).includes(s));
          if (!from) from = nexts.find((n) => n[1] !== s && n.slice(2).includes(s));
          const pred = from ? from[1] : null;
          walks.push({ name: g + ':' + s, game: g, scene: s, pred, own, query: '?nosw&game=' + g + '&scene=' + (pred || s),
            steps: enterFrom(pred, s, PLAY, ++k) });
        }
      }
    let roomSet = null;
    if (ROOMS) {
      const dir = process.env.E2E_RIC_SAVE;
      if (!dir) throw new Error('--rooms needs E2E_RIC_SAVE');
      const all = fs.readdirSync(path.join(dir, 'common')).filter((f) => /0\.dta$/i.test(f) && !/^items0/i.test(f))
        .map((f) => f.toLowerCase().replace(/0\.dta$/, '')).sort();
      roomSet = new Set(all);
      const pick = ROOMS === 'all' ? all : ROOMS.split(',');
      let k = 0;
      for (const r of pick)
        walks.push({ name: 'ric-room:' + r, game: 'ric', query: '?nosw&game=ric', setup: ricSave(r.toUpperCase()),
          // E2E_ROOM_CLICKS "x,y;x,y": those points one after the other (a walk's clicks again: miotlisko into DIALOGS)
          steps: resume(process.env.E2E_ROOM_CLICKS
            ? clicker(process.env.E2E_ROOM_CLICKS.split(';').map((p) => p.split(',').map(Number)), PLAY, 4000)
            : player(PLAY, 20000, (++k, +process.env.E2E_ROOM_SEED || k), 0.5, 60, ricMenuGuard)) });
    }
    if (SWEEP)
      for (const g of SWEEP.split(',')) {
        const man = fs.readFileSync(path.join(DIST, 'data', g, 'manifest.txt'), 'utf8').split('\n').map((l) => l.split('\t'));
        const unres = man.filter((c) => c[0] === 'unresolved');
        const none = man.filter((c) => c[0] === 'nofile');
        log(g, 'goto targets not resolved:', unres.reduce((a, c) => a + c.length - 2, 0), 'naming nothing of the game:', none.reduce((a, c) => a + c.length - 2, 0));
        for (const c of unres) for (const u of c.slice(2)) log('  ', g, c[1], 'not resolved:', u);
        for (const c of none) for (const u of c.slice(2)) log('  ', g, c[1], 'names nothing:', u);
        if (!MEASURE && unres.length) failed = failed || new Error(g + ': goto targets not resolved');
        let k = 0;
        const own = new Set(man.filter((c) => c[0] === 'scene').map((c) => (c.slice(2).find((f) => /\.cnv$/.test(f)) || '').toLowerCase()));
        // E2E_SCENES: some of them only (a comma list)
        const pick = process.env.E2E_SCENES ? new Set(process.env.E2E_SCENES.split(',')) : null;
        for (const c of man)
          if (c[0] === 'scene' && c[1] !== 'START' && (!pick || pick.has(c[1])))
            walks.push({ name: g + ':' + c[1], game: g, query: '?nosw&game=' + g + '&scene=' + c[1], steps: player(PLAY, 25000, ++k, 0.3, 48), own });
      }
    for (const w of walks) {
      if ((ONLY && w.game !== ONLY) || (WALK && !WALK.split(',').includes(w.name))) continue;
      // own: true, the scenes' own cnvs from the game's manifest
      if (w.own === true) {
        const man = fs.readFileSync(path.join(DIST, 'data', w.game, 'manifest.txt'), 'utf8').split('\n').map((l) => l.split('\t'));
        w.own = new Set(man.filter((c) => c[0] === 'scene').map((c) => (c.slice(2).find((f) => /\.cnv$/.test(f)) || '').toLowerCase()));
      }
      const o = await walk(w);
      if (!o) continue;
      all.push(o);
      report(o);
      if (roomSet) {
        const b = byRoom(o, roomSet);
        o.rooms = b;
        log(w.name, 'rooms', b.entries.map((e) => e[0]).join(' > ') || '(none read)');
        for (const x of b.rows.filter((x) => x.ms >= 100)) log('   room', x.room, x.first ? 'first entry' : 'later', x.kind, x.ms + ' ms', x.file);
      }
      if (w.launcher && o.entry) log(w.name, 'the pick to the first picture', o.entry.ms, 'ms');
      if (o.entry && o.entry.picAt !== undefined) o.timeline = timeline(o, w.game);
      // a room's items: the waits from the first pick on (the room's start before it is its entry)
      if (o.picks) {
        const pw = o.waits.filter((x) => x[3] >= o.pickFrom);
        o.pickRow = { room: o.entry && o.entry.to, entryMs: o.entry && o.entry.ms, picks: o.picks.length, waits: pw.length,
          big: pw.filter((x) => x[1] >= 100).length, waitMs: pw.reduce((a, x) => a + x[1], 0), files: pw.map((x) => [x[1], x[0]]) };
        log('picks', JSON.stringify(o.pickRow));
      }
      log(w.name, 'first picture', o.first, 'ms; asked twice in the start:', o.twice.length ? o.twice.join(' ') : 'none');
      // the start walks: no file asked for twice up to 5 s past the first picture (asserted unless --measure)
      if (/-start(-warm)?$/.test(w.name) && !MEASURE && o.twice.length) failed = failed || new Error(w.name + ': asked twice: ' + o.twice.join(' '));
      // --scenes: the scene's row: its entry, its waits from the goto on, the bytes, whether its links resolved
      if (w.scene) {
        const e = o.entry || { at: 0, ms: -1 };
        const ws = o.waits.filter((x) => x[3] >= e.at && x[1] >= 100);
        const worst = ws.slice().sort((a, b) => b[1] - a[1])[0];
        const bytes = (o.net || []).filter(([t]) => t >= e.at).reduce((a, x) => a + x[1], 0);
        o.row = { game: w.game, scene: w.scene, from: w.pred, entryMs: e.ms, waits: ws.length, waitMs: ws.reduce((a, x) => a + x[1], 0),
          worst: worst ? [worst[1], worst[0]] : null, bytes, unresolved: o.unresolved.length };
        log('row', JSON.stringify(o.row));
      }
      if (w.own) {
        const b = byScene(o, w.own);
        o.byScene = b;
        log(w.name, 'scenes', b.entries.join(' > ') || '(none)');
        for (const x of b.rows.filter((x) => x.ms >= 100))
          log('   scene', x.scene, x.first ? 'first entry' : 'entry ' + x.entry, x.board ? 'board ' + x.board : '', x.kind, x.ms + ' ms', x.file);
        for (const c of b.changes)
          log('   change', Math.round(c.at) + ' ms', c.scene, (c.bytes / 1e6).toFixed(2) + ' MB', c.waits.length ? 'waits ' + c.waits.map((x) => x[0] + ' ms ' + x[1]).join(', ') : '');
      }
      if (JSONOUT) fs.writeFileSync(JSONOUT, JSON.stringify(all, null, 1));
      if (!MEASURE) {
        try {
          if (w.check) w.check(o);
          else if (o.picks) assert.deepStrictEqual(o.waits.filter((x) => x[3] >= o.pickFrom && x[1] >= 100), [], w.name + ': a pick waited on the network');
          else if (o.rooms) assert.deepStrictEqual(o.rooms.rows.filter((x) => x.ms >= 100 && !x.first), [], w.name + ': a later entry waited on the network');
          else assert.deepStrictEqual(late(o).filter((x) => x[1] >= 100), [], w.name + ': the engine waited on the network');
          assert.deepStrictEqual(o.errors, [], w.name + ': no errors');
        } catch (e) { failed = failed || e; console.error(e.message); }
      }
    }
  } catch (e) {
    failed = e;
  }
  server.kill();
  if (failed) { console.error(failed); process.exit(1); }
  log('ok');
  process.exit(0);
})();
