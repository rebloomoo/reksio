// a static host's start packs, end to end (not part of ctest: it needs a built dist, and chrome for the page):
//   chrome --headless=new --mute-audio --remote-debugging-port=9481 --user-data-dir=/tmp/pk about:blank &
//   node tests/web/packs_e2e.js DIST [options]
// DIST is build/web/dist, or a copy tools/webmode.py took the packs' loose files out of.
// 1. the layout, from the dist alone: each game's "pack" lines are the start packs of its manifest (the boot's
//    start, each scene's start less the boot's and what another scene's start names, the game's own folder only),
//    a file in one pack at most; every pack's bytes are its files' frames at the offsets its line gives, each
//    range inflating on its own to the file the index names (size, hash, and the same bytes as --ref's copy);
//    a pack is no bigger than its files and their frames; on a trimmed copy a pack's file is not there loose and
//    every other file of the index is.
// 2. the page on a static host (tools/serve.py over DIST: files and byte ranges, as such a host does), each game from a cold browser on a slow line: until the boot's start came nothing but the boot's
//    start is asked for (its pack whole, in one request, and the start files no pack holds); no file comes
//    twice (no url twice, no byte of a pack twice, no pack file by its own url); a file the engine waits for
//    out of a pack that is not there yet costs its own bytes at the line's rate, not its pack's; a worker
//    thread's read of a start file that left memory comes out of its pack by its bytes.
// 3. a host without byte ranges (python's http.server): the first game still starts, its boot pack read once.
//
// options:
//   --cdp PORT     chrome's debugging port (default 9481)
//   --port PORT    where the dist is served (default 8981)
//   --ref DIST     the dist whose loose files the packs' bytes are checked against (default DIST, where it has them)
//   --games a,b    only these games (default: all the dist has)
//   --kbps N       the line, kbit/s (default 8000); --rtt MS its round trip (default 40)
//   --layout       only part 1 (no chrome)
//   --out FILE     what each game's start brought, as json
'use strict';
if (process.argv.includes('--help') || process.argv.includes('-h')) {
  console.log('usage: node tests/web/packs_e2e.js DIST [options]\n' +
    require('fs').readFileSync(__filename, 'utf8').split('\n').filter((l) => l.startsWith('//')).map((l) => l.slice(3)).join('\n'));
  process.exit(0);
}
const assert = require('assert');
const crypto = require('crypto');
const fs = require('fs');
const path = require('path');
const zlib = require('zlib');
const { spawn } = require('child_process');

const args = process.argv.slice(2);
function opt(name, def) {
  const i = args.indexOf(name);
  return i >= 0 && i + 1 < args.length ? args[i + 1] : def;
}
if (!args[0] || args[0].startsWith('--')) {
  console.error('usage: node tests/web/packs_e2e.js DIST [--cdp PORT] [--port PORT] [--ref DIST] [--games a,b] [--kbps N] [--rtt MS] [--layout] [--out FILE]');
  process.exit(2);
}
const DIST = path.resolve(args[0]);
const CDP = opt('--cdp', '9481'), PORT = +opt('--port', '8981');
const REF = path.resolve(opt('--ref', DIST));
const KBPS = +opt('--kbps', '8000'), RTT = +opt('--rtt', '40');
const OUT = opt('--out', '');
const SERVE = path.join(__dirname, '../../tools/serve.py');
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const log = (...a) => console.log('[packs]', ...a);
const GAMES = opt('--games', fs.readdirSync(path.join(DIST, 'data')).join(',')).split(',')
  .filter((g) => fs.existsSync(path.join(DIST, 'data', g, 'manifest.txt')));

// ---- the game's index.txt and manifest.txt
function tabs(l) { return l.replace(/\r$/, '').split('\t'); }
function loadGame(g) {
  const home = path.join(DIST, 'data', g);
  const v = { dir: g, files: new Map(), sizes: new Map(), hashes: new Map(), stored: new Map(), manifest: new Map(), refs: new Map(),
    built: new Map(), pixels: new Map(), scenes: [], boot: [], packs: [] };
  for (const l of fs.readFileSync(path.join(home, 'index.txt'), 'utf8').split('\n')) {
    const c = tabs(l);
    if (c.length < 3) continue;
    const n = c[0].toLowerCase();
    v.files.set(n, c[1]);
    v.sizes.set(n, +c[2]);
    v.stored.set(c[1], +c[2]);
    if (c.length > 3) v.hashes.set(c[1], c[3]);
  }
  for (const l of fs.readFileSync(path.join(home, 'manifest.txt'), 'utf8').split('\n')) {
    const c = tabs(l);
    if (c.length < 2) continue;
    const rest = c.slice(2);
    if (c[0] === 'start' || c[0] === 'application' || c[0] === 'episode') v.boot.push(c[1]);
    if (c[0] === 'scene' || c[0] === 'application' || c[0] === 'episode') v.manifest.set(c[1], rest);
    if (c[0] === 'scene') v.scenes.push(c[1]);
    if (c[0] === 'file') v.refs.set(c[1], rest);
    if (c[0] === 'built') v.built.set(c[1], new Set([...(v.built.get(c[1]) || []), ...rest]));
    if (c[0] === 'pixels') v.pixels.set(c[1], [...(v.pixels.get(c[1]) || []), ...rest]);
    if (c[0] === 'pack') {
      const p = { name: c[1], hash: c[2], end: +c[3], files: [], at: [] };
      for (let i = 4; i + 1 < c.length; i += 2) { p.files.push(c[i]); p.at.push(+c[i + 1]); }
      p.at.push(p.end);
      v.packs.push(p);
    }
  }
  return v;
}
// formats::expandNamed and expandScene
function expandNamed(v, list, tables, cap = 8 << 20) {
  list = list.slice();
  const have = new Set(list);
  let extra = 0;
  const given = list.length;
  for (let i = 0; i < list.length; i++) {
    if (tables && i < given && !tables(list[i])) continue;
    const more = v.refs.get(list[i]);
    if (!more) continue;
    const add = [];
    let bytes = 0;
    for (const f of more) if (!have.has(f)) { add.push(f); bytes += v.sizes.get(f) || 0; }
    if (extra + bytes > cap) continue;
    extra += bytes;
    for (const f of add) { have.add(f); list.push(f); }
  }
  return list;
}
// an entry's start (Runtime::prepared, the boot in app_main.cpp): what loading it reads, less what only names
// built at run time reach; as stored paths. `pixels`: with the copies its stubs' pixels lie in (Vfs::withPixels:
// what a request asks for; a pack holds the game's own files, and those copies are an earlier game's)
function start(v, name, pixels) {
  const m = v.manifest.get(name);
  if (!m) return [];
  const cnv = m.find((f) => f.endsWith('.cnv')) || '';
  const all = expandNamed(v, m, (f) => { const ext = f.slice(f.lastIndexOf('.') + 1); return f === cnv || ext === 'class' || ext === 'seq'; });
  const built = v.built.get(name);
  const out = [];
  const add = (f) => { if (v.files.has(f) && !out.includes(v.files.get(f))) out.push(v.files.get(f)); };
  for (const f of all) {
    if (built && built.has(f)) continue;
    add(f);
    if (pixels) for (const x of v.pixels.get(f) || []) add(x.toLowerCase());
  }
  return out;
}
function bootStart(v, pixels) {
  const out = [];
  for (const b of v.boot) for (const s of start(v, b, pixels)) if (!out.includes(s)) out.push(s);
  return out;
}

// ---- 1. the layout
const FINAL = Buffer.from([1, 0, 0, 255, 255]);
function sha(b) { return crypto.createHash('sha256').update(b).digest('hex'); }
function layout(g) {
  const v = loadGame(g), own = (s) => s.startsWith(g + '/');
  // the packs the manifest's own lines call for (formats::startPacks)
  const boot = bootStart(v).filter(own), inBoot = new Set(boot), uses = new Map(), starts = new Map();
  for (const s of v.scenes) {
    starts.set(s, start(v, s).filter(own));
    for (const f of starts.get(s)) uses.set(f, (uses.get(f) || 0) + 1);
  }
  const want = new Map();
  if (boot.length >= 2) want.set('_boot', boot);
  for (const s of [...v.scenes].sort((a, b) => (a < b ? -1 : a > b ? 1 : 0))) {
    const mine = starts.get(s).filter((f) => !inBoot.has(f) && uses.get(f) === 1);
    if (mine.length >= 2) want.set(s, mine);
  }
  assert.deepStrictEqual(v.packs.map((p) => p.name), [...want.keys()], g + ': the packs are the boot\'s and the scenes\' start packs');
  const held = new Map();
  let bytes = 0, plain = 0, checked = 0;
  const isStatic = v.packs.some((p) => !fs.existsSync(path.join(DIST, 'data', p.files[p.files.length - 1])));
  for (const p of v.packs) {
    assert.deepStrictEqual(p.files, want.get(p.name), `${g} ${p.name}: its scene's start files, in the start's order, and nothing else`);
    const d = fs.readFileSync(path.join(DIST, 'data', g, 'packs', p.name + '.bmz'));
    assert.strictEqual(d.subarray(0, 4).toString(), 'BMZ1', `${g} ${p.name}: a pack`);
    let files = 0, frames = 0;
    p.files.forEach((f, i) => {
      assert.ok(!held.has(f), `${g}: ${f} in two packs (${held.get(f)}, ${p.name})`);
      held.set(f, p.name);
      // the file's own range of the pack: its frame
      const fr = zlib.inflateRawSync(Buffer.concat([d.subarray(p.at[i], p.at[i + 1]), FINAL]));
      const n = fr.readUInt32LE(0);
      assert.strictEqual(fr.subarray(4, 4 + n).toString(), f, `${g} ${p.name}: the frame at ${p.at[i]}`);
      const size = fr.readUInt32LE(4 + n), body = fr.subarray(4 + n + 4 + 16);
      assert.strictEqual(size, v.stored.get(f), `${g} ${p.name} ${f}: the index's size`);
      assert.strictEqual(body.length, size, `${g} ${p.name} ${f}: all of it`);
      assert.strictEqual(fr.subarray(4 + n + 4, 4 + n + 4 + 16).toString(), v.hashes.get(f), `${g} ${p.name} ${f}: the index's hash`);
      const ref = path.join(REF, 'data', f);
      if (fs.existsSync(ref)) { assert.strictEqual(sha(body), sha(fs.readFileSync(ref)), `${g} ${p.name} ${f}: the dist's bytes`); checked++; }
      files += size;
      // a frame's header and its stored blocks' own
      frames += 5 + 4 + n + 4 + 16 + 5 * (1 + Math.ceil(size / 65535));
    });
    // the whole stream reads as one, and ends where the line says
    const all = zlib.inflateRawSync(d.subarray(4));
    assert.strictEqual(all.subarray(0, 4).toString(), 'BMB1');
    assert.ok(d.length - p.end < 200, `${g} ${p.name}: the end frame at ${p.end} of ${d.length}`);
    // no bigger than its files: the scene's start and the frames around it
    assert.ok(d.length <= files + frames + 13 + 200, `${g} ${p.name}: ${d.length} bytes for ${files} of files`);
    bytes += d.length;
    plain += files;
  }
  // a static copy: a pack's file is in its pack alone, every other file of the index is a file
  // (but what the launcher reads by its own url, a game's hover sound: tools/webmode.py leaves that one)
  let loose = 0;
  const launcher = new Set();
  try {
    for (const l of fs.readFileSync(path.join(DIST, 'data/launcher/index.txt'), 'utf8').split('\n')) if (tabs(l)[1]) launcher.add(tabs(l)[1]);
  } catch (e) {}
  if (isStatic)
    for (const [s] of v.stored) {
      const there = fs.existsSync(path.join(DIST, 'data', s));
      if (launcher.has(s)) assert.ok(there, `${g}: ${s} is the launcher's and not there`);
      else if (held.has(s)) assert.ok(!there, `${g}: ${s} is in ${held.get(s)} and loose too`);
      else { assert.ok(there, `${g}: ${s} is in no pack and not there`); loose++; }
    }
  log(`${g}: ${v.packs.length} start packs, ${held.size} files, ${(plain / 1e6).toFixed(1)} MB in ${(bytes / 1e6).toFixed(1)} MB` +
    `, ${checked} checked against the dist's copy` + (isStatic ? `, ${loose} files loose` : ' (a whole dist: every file loose too)'));
  return { v, held, boot: bootStart(v, true), isStatic };
}

// ---- chrome
let ws, seq = 0;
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
// the first frame the game's clock runs in
const WATCH = `(function f() {
  var M = self.Module;
  if (!self.__first && M && M.gameMs > 0) self.__first = performance.now();
  requestAnimationFrame(f);
})();`;
// a tab on the slow line, every request of it written down: {url, range, sent, end, bytes, failed}
async function tab(ctx) {
  const { targetId } = await send('Target.createTarget', { url: 'about:blank', browserContextId: ctx });
  const { sessionId } = await send('Target.attachToTarget', { targetId, flatten: true });
  const t = { sessionId, targetId, reqs: new Map(), errors: [] };
  listeners.add((m) => {
    if (m.sessionId !== sessionId) return;
    const p = m.params;
    if (m.method === 'Network.requestWillBeSent')
      t.reqs.set(p.requestId, { url: p.request.url, pri: p.request.initialPriority, range: p.request.headers.Range || p.request.headers.range || '', sent: p.timestamp, end: 0, bytes: 0, failed: false });
    const r = p && t.reqs.get(p.requestId);
    if (!r) return;
    if (m.method === 'Network.responseReceived') r.status = p.response.status;
    if (m.method === 'Network.dataReceived') r.bytes += p.encodedDataLength;
    if (m.method === 'Network.loadingFinished') r.end = p.timestamp;
    if (m.method === 'Network.loadingFailed') { r.end = p.timestamp; r.failed = true; }
  });
  listeners.add((m) => {
    if (m.sessionId === sessionId && m.method === 'Runtime.exceptionThrown')
      t.errors.push(m.params.exceptionDetails.exception?.description || m.params.exceptionDetails.text);
  });
  await send('Network.enable', {}, sessionId);
  await send('Runtime.enable', {}, sessionId);
  await send('Page.enable', {}, sessionId);
  await send('Page.addScriptToEvaluateOnNewDocument', { source: WATCH }, sessionId);
  if (KBPS > 0)
    await send('Network.emulateNetworkConditions', { offline: false, latency: RTT, downloadThroughput: KBPS * 1000 / 8, uploadThroughput: 4e6 / 8 }, sessionId);
  return t;
}
async function ev(t, expr) {
  const r = await send('Runtime.evaluate', { expression: expr, awaitPromise: true, returnByValue: true }, t.sessionId);
  if (r.exceptionDetails) throw new Error(expr.slice(0, 80) + ': ' + JSON.stringify(r.exceptionDetails).slice(0, 400));
  return r.result.value;
}
async function until(t, expr, ms, what) {
  for (const t0 = Date.now(); Date.now() - t0 < ms;) {
    if (await ev(t, expr).catch(() => false)) return;
    await sleep(50);
  }
  throw new Error('timed out: ' + what);
}
// a data request: {stored} a file by its own url, {pack, from, to} bytes of a pack (to: -1 the whole of it)
function dataOf(r, base) {
  if (!r.url.startsWith(base + '/data/')) return null;
  const u = new URL(r.url);
  const p = decodeURIComponent(u.pathname.slice('/data/'.length));
  const m = /^([^/]+)\/packs\/(.+)\.bmz$/.exec(p);
  if (!m) return { stored: p };
  const rg = /^bytes=(\d+)-(\d+)$/.exec(r.range);
  return { pack: m[1] + '/' + m[2], from: rg ? +rg[1] : 0, to: rg ? +rg[2] + 1 : -1 };
}

// ---- 2. the page on a static host
async function startOf(g, lay, base) {
  const { v, held, boot } = lay;
  const { browserContextId: ctx } = await send('Target.createBrowserContext');
  const t = await tab(ctx);
  await send('Page.navigate', { url: `${base}/?nosw&game=${g}` }, t.sessionId);
  await until(t, 'self.__first > 0', 120000, g + ': the first picture');
  const first = await ev(t, 'self.__first');
  const reqs = () => [...t.reqs.values()].map((r) => ({ r, d: dataOf(r, base) })).filter((x) => x.d);
  // the boot's start: its pack whole in one request, the start files no pack holds each by a GET
  const bootPack = v.packs.find((p) => p.name === '_boot');
  const bootSet = new Set(boot), now = reqs(), t0 = Math.min(...now.map((x) => x.r.sent));
  const packReqs = now.filter((x) => x.d.pack === g + '/_boot');
  // a pack request's files, by its bytes
  const filesOf = (x) => {
    const p = v.packs.find((q) => g + '/' + q.name === x.d.pack);
    return p ? p.files.filter((f, i) => x.d.to < 0 || (p.at[i] >= x.d.from && p.at[i + 1] <= x.d.to)) : [];
  };
  const ofBoot = (x) => (x.d.pack ? x.d.pack === g + '/_boot' || (filesOf(x).length > 0 && filesOf(x).every((f) => bootSet.has(f))) : bootSet.has(x.d.stored));
  if (bootPack) {
    assert.strictEqual(packReqs.length, 1, `${g}: the boot pack in one request (${packReqs.map((x) => x.r.range)})`);
    assert.strictEqual(packReqs[0].d.to, -1, `${g}: the boot pack whole`);
    // (the page lets go of a stream at its end frame: chrome may call that request cut)
    assert.ok(packReqs[0].r.end > 0, `${g}: the boot pack came`);
  }
  // the moment the boot's start was all there
  const bootReqs = now.filter(ofBoot);
  const came = Math.max(...bootReqs.map((x) => x.r.end));
  assert.ok(bootReqs.every((x) => x.r.end > 0 && (x.d.pack || !x.r.failed)), `${g}: every request of the boot's start came`);
  const before = now.filter((x) => x.r.sent < came);
  if (process.env.PACKS_TRACE) for (const x of now) log(g, (x.r.sent - t0).toFixed(2), (x.r.end - t0).toFixed(2), x.r.bytes, x.d.pack || x.d.stored, x.r.range, bootSet.has(x.d.stored) ? 'boot' : '');
  for (const x of before) {
    const what = x.d.stored || x.d.pack;
    const ok = ofBoot(x) || (x.d.stored && (/^[^/]+\/(index|manifest)\.txt$/.test(x.d.stored) || x.d.stored.startsWith('launcher/')));
    assert.ok(ok, `${g}: ${what} asked for before the boot's start came (it is not of the start)`);
    if (x.d.stored) assert.ok(!held.has(x.d.stored), `${g}: ${x.d.stored} lies in ${held.get(x.d.stored)}, asked for as a file`);
  }
  const bootBytes = bootReqs.reduce((a, x) => a + x.r.bytes, 0);
  const bootSize = boot.reduce((a, s) => a + (v.stored.get(s) || 0), 0);
  // what came over the line for it: the start's own bytes and the frames, nothing more (a deflated piece is less)
  assert.ok(bootBytes <= bootSize + 600 * bootReqs.length + 4096, `${g}: ${bootBytes} bytes over the line for a boot start of ${bootSize}`);
  // the game goes on for a while: the scenes ahead, the first scene's later files
  await sleep(6000);
  // a file the engine waits for, out of a pack nothing has asked for yet: its own bytes, at the line's rate
  let urgent = null;
  {
    const asked = new Set(reqs().filter((x) => x.d.pack).map((x) => x.d.pack));
    let pick = null;
    for (const p of v.packs) {
      if (asked.has(g + '/' + p.name) || p.files.length < 3) continue;
      // not the first: what lies before it must not come along. the biggest such file of the biggest pack
      for (let i = 1; i < p.files.length; i++) {
        const n = p.at[i + 1] - p.at[i];
        if (n > 100000 && (!pick || p.end > pick.p.end || (p === pick.p && n > pick.n))) pick = { p, i, n };
      }
    }
    if (pick) {
      const s = pick.p.files[pick.i], seen = new Set(t.reqs.keys());
      const cached = await ev(t, `caches.match(${JSON.stringify('data/' + s + '?h=' + v.hashes.get(s))}).then(function (r) { return !!r; })`);
      if (!cached) {
        // once no scene's own request is on its way (that one is not cut: its files are what the scene reads next)
        await until(t, 'BloomooBundle.queue.holds === 0', 60000, g + ': the scene requests through').catch(() => {});
        const ms = await ev(t, `(function () { var t0 = performance.now();
          return BloomooBundle.queue.urgent(${JSON.stringify('data/' + s + '?h=' + v.hashes.get(s))}, { known: true, size: ${v.stored.get(s)} })
            .then(function (b) { return b && b.length === ${v.stored.get(s)} ? performance.now() - t0 : -1; }); })()`);
        assert.ok(ms >= 0, `${g}: the urgent ${s} came whole`);
        await sleep(200);
        const mine = [...t.reqs.entries()].filter(([id]) => !seen.has(id)).map(([, r]) => ({ r, d: dataOf(r, base) }))
          .filter((x) => x.d && x.d.pack === g + '/' + pick.p.name);
        assert.strictEqual(mine.length, 1, `${g}: one request for the urgent ${s}`);
        assert.deepStrictEqual([mine[0].d.from, mine[0].d.to], [pick.p.at[pick.i], pick.p.at[pick.i + 1]], `${g}: the urgent file's own bytes of ${pick.p.name}`);
        assert.ok(mine[0].r.bytes <= pick.n + 2048, `${g}: ${mine[0].r.bytes} bytes over the line for a file of ${pick.n}`);
        // at the line's rate, with half as much again and a second for the page's turn (the pack is far bigger)
        const line = KBPS > 0 ? pick.n * 8 / KBPS : 0;
        const bound = line * 1.5 + 4 * RTT + 1000, whole = KBPS > 0 ? pick.p.at[pick.i] * 8 / KBPS : 0;
        if (KBPS > 0) assert.ok(ms <= bound, `${g}: the urgent ${s} took ${Math.round(ms)} ms, its ${pick.n} bytes take ${Math.round(line)} at the line's rate`);
        urgent = { file: s, pack: pick.p.name, bytes: pick.n, ms: Math.round(ms), line: Math.round(line), before: Math.round(whole) };
      }
    }
  }
  // a worker thread's read of a start file that is in memory no more (and not in the page's cache): out of its
  // pack by its bytes, as the page's own reads are; never by its own url, which a static host does not have
  let worker = null;
  {
    const bp = v.packs.find((q) => q.name === '_boot');
    let i = -1;
    if (bp) bp.files.forEach((f, k) => { if (k > 0 && !/_cnv\.bin$|cursors\.dat$/.test(f) && (i < 0 || bp.at[k + 1] - bp.at[k] > bp.at[i + 1] - bp.at[i])) i = k; });
    const logical = i >= 0 && [...v.files].find(([, st]) => st === bp.files[i]);
    if (logical && await ev(t, 'typeof Module._bloomoo_worker_read === "function"')) {
      const s = bp.files[i], u = 'data/' + s + '?h=' + v.hashes.get(s), seen = new Set(t.reqs.keys());
      await ev(t, `caches.keys().then(function (ks) { return Promise.all(ks.map(function (k) { return caches.open(k).then(function (c) { return c.delete(${JSON.stringify(u)}); }); })); }).then(function () { return 1; })`);
      await ev(t, `Module.ccall('bloomoo_worker_read', null, ['string'], [${JSON.stringify(logical[0])}])`);
      await until(t, 'Module._bloomoo_worker_read_got() !== -2', 60000, `${g}: the worker's read of ${logical[0]}`);
      const got = await ev(t, 'Module._bloomoo_worker_read_got()');
      const threads = await ev(t, '!!self.crossOriginIsolated');
      assert.strictEqual(got & 0x3fffffff, v.stored.get(s), `${g}: the worker read ${logical[0]} whole`);
      if (threads) assert.ok(got >= 1 << 30, `${g}: the read ran on a worker thread`);
      await sleep(200);
      const mine = [...t.reqs.entries()].filter(([id]) => !seen.has(id)).map(([, r]) => ({ r, d: dataOf(r, base) })).filter((x) => x.d);
      assert.ok(!mine.some((x) => x.d.stored === s), `${g}: the worker asked for ${s} by its own url`);
      const mineP = mine.filter((x) => x.d.pack === g + '/_boot' && x.d.from === bp.at[i] && x.d.to === bp.at[i + 1]);
      assert.strictEqual(mineP.length, 1, `${g}: the worker's file by its bytes of the boot pack (${mine.map((x) => (x.d.pack || x.d.stored) + ' ' + x.r.range)})`);
      // the dup check below: this range came a second time on purpose
      for (const [id, r] of t.reqs) if (r === mineP[0].r) t.reqs.delete(id);
      worker = { file: s, bytes: got & 0x3fffffff, thread: got >= 1 << 30 };
    }
  }
  await sleep(500);
  // no file twice: no url twice, no byte of a pack twice, no pack's file by its own url
  const all = reqs(), urls = new Map(), ranges = new Map();
  for (const x of all) {
    if (x.d.stored) {
      if (/\.txt$/.test(x.d.stored) && !held.has(x.d.stored) && !v.stored.has(x.d.stored)) continue;
      assert.ok(!held.has(x.d.stored), `${g}: ${x.d.stored} lies in ${held.get(x.d.stored)}, asked for as a file`);
      // one cut on its way (the background, by a file the game waited for) may be asked again
      if (x.r.failed) continue;
      // nothing over the line: the browser's own cache answered (a url with its hash is kept)
      if (!x.r.bytes && v.stored.get(x.d.stored) > 0) continue;
      if (urls.has(x.d.stored) && process.env.PACKS_TRACE)
        for (const y of all) if (y.d.stored === x.d.stored) log(g, 'twice', y.d.stored, y.r.sent.toFixed(2), y.r.end.toFixed(2), y.r.bytes, y.r.pri, y.r.failed);
      assert.ok(!urls.has(x.d.stored), `${g}: ${x.d.stored} downloaded twice`);
      urls.set(x.d.stored, 1);
      continue;
    }
    const p = v.packs.find((q) => g + '/' + q.name === x.d.pack);
    assert.ok(p, `${g}: ${x.d.pack} is a pack of the manifest`);
    // what a cut request brought whole: up to the last frame its bytes reached
    let to = x.d.to < 0 ? p.end : x.d.to;
    if (x.r.failed) to = Math.max(x.d.from, ...p.at.filter((a) => a <= x.d.from + x.r.bytes && a <= to));
    if (!ranges.has(p.name)) ranges.set(p.name, []);
    for (const [a, b] of ranges.get(p.name))
      assert.ok(to <= a || x.d.from >= b, `${g}: bytes ${x.d.from}-${to} of ${p.name} downloaded twice (${a}-${b} came before)`);
    if (to > x.d.from) ranges.get(p.name).push([x.d.from, to]);
  }
  assert.deepStrictEqual(t.errors, [], g + ': page errors');
  const out = { game: g, first: Math.round(first), bootBytes, bootSize, bootRequests: bootReqs.length, before: before.length,
    requests: all.length, packs: all.filter((x) => x.d.pack).length, urgent, worker };
  log(`${g}: first picture ${out.first} ms; the boot's start ${bootBytes} bytes in ${bootReqs.length} requests (${bootSize} of files), nothing else before it; ` +
    `${out.requests} requests in all, ${out.packs} of packs, none twice` +
    (worker ? `; a ${worker.thread ? 'worker thread' : 'job'}'s read of ${worker.file} out of the boot pack by its bytes` : '') +
    (urgent ? `; urgent ${urgent.file} (${urgent.bytes} bytes, ${urgent.before * KBPS / 8 | 0} before it in ${urgent.pack}): ${urgent.ms} ms, the line's rate ${urgent.line} ms` : ''));
  await send('Target.disposeBrowserContext', { browserContextId: ctx });
  return out;
}

// ---- 3. a host without byte ranges
async function noRanges(g, lay, base) {
  const { browserContextId: ctx } = await send('Target.createBrowserContext');
  const t = await tab(ctx);
  await send('Page.navigate', { url: `${base}/?nosw&game=${g}` }, t.sessionId);
  await until(t, 'self.__first > 0', 120000, g + ' without ranges: the first picture');
  await sleep(3000);
  const packs = [...t.reqs.values()].map((r) => ({ r, d: dataOf(r, base) })).filter((x) => x.d && x.d.pack);
  assert.strictEqual(packs.filter((x) => x.d.pack === g + '/_boot').length, 1, g + ' without ranges: the boot pack once');
  assert.deepStrictEqual(t.errors, [], g + ' without ranges: page errors');
  log(`${g} on a host without ranges: first picture ${Math.round(await ev(t, 'self.__first'))} ms, ${packs.length} pack requests`);
  await send('Target.disposeBrowserContext', { browserContextId: ctx });
}

async function serving(cmd, argv, base, work) {
  const server = spawn(cmd, argv, { stdio: 'ignore' });
  try {
    for (let i = 0; i < 100; i++) {
      try { if ((await fetch(base + '/HOSTING.txt')).ok) break; } catch (e) {}
      await sleep(100);
    }
    return await work();
  } finally {
    server.kill();
  }
}

(async () => {
  let code = 0;
  try {
    const lays = {};
    for (const g of GAMES) lays[g] = layout(g);
    if (!args.includes('--layout')) {
      await connect();
      const base = `http://127.0.0.1:${PORT}`, result = { dist: DIST, kbps: KBPS, rtt: RTT, games: [] };
      await serving('python3', [SERVE, String(PORT), DIST], base, async () => {
        for (const g of GAMES) result.games.push(await startOf(g, lays[g], base));
      });
      await sleep(300);
      await serving('python3', ['-m', 'http.server', String(PORT), '--bind', '127.0.0.1', '--directory', DIST], base, () => noRanges(GAMES[0], lays[GAMES[0]], base));
      if (OUT) fs.writeFileSync(OUT, JSON.stringify(result, null, 1));
    }
    log('ok');
  } catch (e) {
    console.error(e);
    code = 1;
  }
  if (ws) ws.close();
  process.exit(code);
})();
