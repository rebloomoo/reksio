// web/bundle.js's loader against a stub static host that misbehaves: its start packs (whole, by byte
// ranges, read as they come, cut short, on a host without ranges or without the packs), single
// GETs that drop, come short or give a false 404, at most four of a scene's own at once, an empty list. every case must end (sink.end
// once) with every file handed over once, whole.
// node tests/web/load_test.js
'use strict';
if (process.argv.includes('--help') || process.argv.includes('-h')) {
  console.log(`usage: node tests/web/load_test.js
web/bundle.js's loader against a stub server that misbehaves. ctest runs it as web_bundle_loader.

  -h, --help  this text

example:
  node tests/web/load_test.js`);
  process.exit(0);
}
const assert = require('assert');
const http = require('http');
const path = require('path');
const zlib = require('zlib');
const B = require(path.join(__dirname, '../../web/bundle.js'));
B.setStall(400);
// the pauses between tries, short for the test
const Net = require(path.join(__dirname, '../../web/net.js'));
Net.first = 5;
Net.most = 40;

function u32(n) { const b = Buffer.alloc(4); b.writeUInt32LE(n); return b; }
function frame(name, data) {
  const n = Buffer.from(name);
  return Buffer.concat([u32(n.length), n, u32(data.length), Buffer.from('0123456789abcdef'), data]);
}
const END = Buffer.concat([u32(0), u32(2), Buffer.from('{}')]);
// a pack as assetpack writes it (formats/bundle.h packBytes): "BMZ1", each frame header as a stored block, each
// file as a piece deflated on its own and sync flushed, the end frame as the final stored block
function stored(d, final) {
  const h = Buffer.from([final ? 1 : 0, d.length & 255, d.length >> 8, ~d.length & 255, (~d.length >> 8) & 255]);
  return Buffer.concat([h, d]);
}
function pack(list) {
  const parts = [Buffer.from('BMZ1'), stored(Buffer.from('BMB1'))], at = [];
  let n = parts[0].length + parts[1].length;
  for (const p of list) {
    at.push(n);
    const hdr = stored(frame(p, files[p]).subarray(0, 4 + Buffer.byteLength(p) + 4 + 16));
    const z = files[p].length ? zlib.deflateRawSync(files[p], { finishFlush: zlib.constants.Z_SYNC_FLUSH }) : stored(Buffer.alloc(0));
    parts.push(hdr, z);
    n += hdr.length + z.length;
  }
  at.push(n);
  parts.push(stored(END, true));
  return { bytes: Buffer.concat(parts), at, list };
}
// the manifest's line of a pack
function packLine(name, p) { return ['pack', name, 'cafe', p.at[p.list.length], ...p.list.flatMap((f, i) => [f, p.at[i]])].join('\t'); }
const files = {};
for (let i = 0; i < 8; i++) files['dane/f' + i + '.ann'] = Buffer.alloc(30000 + i, 65 + i);

let mode = {}, hits = [], inflight = 0, most = 0;
// a pack's files, taken out of `files`: the host has them in the pack alone
const held = {};
const srv = http.createServer((req, res) => {
  // the requests open at once, and the most of them seen
  most = Math.max(most, ++inflight);
  let open = true;
  const done = () => { if (open) open = false, inflight--; };
  res.on('finish', done);
  res.on('close', done);
  req.resume();
  req.on('end', () => {
    const u = new URL(req.url, 'http://x');
    hits.push(req.method + ' ' + u.pathname);
    if (u.pathname.startsWith('/data/packs/')) {
      const name = decodeURIComponent(u.pathname.slice('/data/packs/'.length, -'.bmz'.length));
      const pk = mode.packs && mode.packs[name];
      if (!pk) { res.writeHead(404); return res.end(); }
      // a byte range, unless the host knows none
      const m = !mode.noRange && /^bytes=(\d+)-(\d+)$/.exec(req.headers.range || '');
      const z = m ? pk.bytes.subarray(+m[1], +m[2] + 1) : pk.bytes;
      hits[hits.length - 1] += m ? ' ' + m[1] + '-' + m[2] : '';
      const head = { 'Content-Length': z.length };
      if (m) head['Content-Range'] = 'bytes ' + m[1] + '-' + m[2] + '/' + pk.bytes.length;
      if (mode.slowPack === name) { res.writeHead(m ? 206 : 200, head); return dribble(res, z, true); }
      // cut after half of it, once per pack
      if (mode.cutPack && !mode.cutPack[name]) {
        mode.cutPack[name] = 1;
        res.writeHead(m ? 206 : 200, head);
        res.write(z.subarray(0, z.length >> 1));
        return setTimeout(() => res.destroy(), 20);
      }
      res.writeHead(m ? 206 : 200, head);
      return res.end(z);
    }
    const p = u.pathname.slice('/data/'.length);
    // the first tries of each file: a false 404, a 503 with a Retry-After, a dropped line, a body
    // cut under its Content-Length, a short body that says it is whole
    const tries = mode.flaky ? (mode.flaky[p] = (mode.flaky[p] || 0) + 1) : 99;
    if (files[p] && tries === 1) { res.writeHead(404); return res.end(); }
    if (files[p] && tries === 2) { res.writeHead(503, { 'Retry-After': '0' }); return res.end(); }
    if (files[p] && tries === 3) return res.destroy();
    if (files[p] && tries === 4) {
      res.writeHead(200, { 'Content-Length': files[p].length });
      res.write(files[p].subarray(0, 1000));
      return setTimeout(() => res.destroy(), 20);
    }
    if (files[p] && tries === 5) { res.writeHead(200, { 'Content-Length': 1000 }); return res.end(files[p].subarray(0, 1000)); }
    if (files[p] && mode.slow) return dribble(res, files[p]);
    if (files[p] && !mode.noSingles) { res.writeHead(200); return res.end(files[p]); }
    res.writeHead(404);
    res.end();
  });
});

// the queue's cases: a slow line, an answer comes in 4 kb every 15 ms
function dribble(res, data, headed) {
  if (!headed) res.writeHead(200, { 'Content-Length': data.length });
  let at = 0;
  const step = () => {
    if (res.destroyed || at >= data.length) return res.end();
    res.write(data.subarray(at, at + 4096));
    at += 4096;
    // the last piece ends it at once (the lanes' count sees an answer over when its last byte went)
    if (at >= data.length) return res.end();
    setTimeout(step, 15);
  };
  step();
}

function run(names, sizes = false, tail = undefined) {
  return new Promise((resolve) => {
    const got = new Map(), when = new Map();
    let ends = 0;
    // sub-millisecond: on localhost a tail file can come within the millisecond the start's last file came in
    const { performance } = require('perf_hooks');
    const t0 = performance.now();
    B.load({ at: 'http://127.0.0.1:' + srv.address().port + '/', base: 'data', tail,
      files: names.map((s) => ({ s, h: '0123456789abcdef', n: sizes ? (files[s] || held[s]).length : undefined })) }, {
      file: (i, bytes) => {
        assert.ok(!got.has(i), 'file ' + i + ' handed over twice');
        got.set(i, Buffer.from(bytes));
        when.set(i, performance.now() - t0);
      },
      end: () => {
        ends++;
        const ms = performance.now() - t0;
        setTimeout(() => resolve({ got, when, ends, ms }), 50);
      },
    });
  });
}

const names = Object.keys(files);
async function check(label, m, wantAll = true, sizes = false) {
  mode = m;
  hits = [];
  const r = await run(names, sizes);
  assert.strictEqual(r.ends, 1, label + ': one end');
  if (wantAll) {
    assert.strictEqual(r.got.size, names.length, label + ': all files');
    names.forEach((n, i) => assert.ok(r.got.get(i).equals(files[n]), label + ' ' + n));
  }
  return { ...r, hits };
}

srv.listen(0, '127.0.0.1', async () => {
  try {
    // a file no pack holds: a GET of its own, each once
    let r = await check('plain', {});
    assert.deepStrictEqual(r.hits.slice().sort(), names.map((n) => 'GET /data/' + n).sort());
    // a scene's own files: four GETs at once at most (the host's other two connections are an urgent get's,
    // rikn's cutscenes' music held the title film back with all six taken)
    {
      for (let i = 0; i < 8; i++) files['dane/g' + i + '.ann'] = Buffer.alloc(100000 + i, 97 + i);
      const big = Object.keys(files).filter((n) => /\/g\d/.test(n));
      mode = { slow: true };
      hits = [];
      most = 0;
      const got = new Map();
      await new Promise((resolve) => B.load({ at: 'http://127.0.0.1:' + srv.address().port + '/', base: 'data',
        files: big.map((s) => ({ s, h: '0123456789abcdef', n: files[s].length })) }, {
        file: (i, bytes) => { assert.ok(!got.has(i), 'lanes: file ' + i + ' twice'); got.set(i, Buffer.from(bytes)); },
        end: resolve,
      }));
      assert.strictEqual(got.size, big.length, 'lanes: every file');
      big.forEach((n, i) => assert.ok(got.get(i).equals(files[n]), 'lanes: ' + n));
      assert.strictEqual(most, 4, 'lanes: four at once');
      for (const n of big) delete files[n];
    }
    // single GETs that fail every way first: each file tried until it comes whole, never handed on
    // before (a cut or short one would fail the byte check in check())
    r = await check('flaky singles', { flaky: {} }, true, true);
    for (const n of names) assert.strictEqual(r.hits.filter((h) => h === 'GET /data/' + n).length, 6, n + ': five failures, then whole');

    // ---- a static host's start packs. the files they hold are not there as files (noSingles answers 404)
    files['dane/zero.ann'] = Buffer.alloc(0);
    // noise: it does not shrink, so the pack's bytes on the line are its files'
    let seed = 1;
    for (let i = 0; i < 6; i++) files['dane/p' + i + '.ann'] = Buffer.from(Array.from({ length: 60000 + i }, () => (seed = (Math.imul(seed, 1103515245) + 12345) >>> 0) >>> 24));
    const P = ['dane/p0.ann', 'dane/p1.ann', 'dane/zero.ann', 'dane/p2.ann', 'dane/p3.ann', 'dane/p4.ann', 'dane/p5.ann'];
    const loose = Object.keys(files).filter((n) => !P.includes(n));
    const hold = (n) => { const d = files[n]; delete files[n]; return d; };
    const pk = pack(P);
    B.packs('data', packLine('P', pk) + '\n' + packLine('GONE', pack(['dane/f6.ann', 'dane/f7.ann'])) + '\n');
    for (const n of P) held[n] = hold(n);
    const same = (r, list, label) => {
      assert.strictEqual(r.ends, 1, label + ': one end');
      assert.strictEqual(r.got.size, list.length, label + ': every file');
      list.forEach((n, i) => assert.ok(r.got.get(i).equals(held[n] || files[n]), label + ' ' + n));
    };
    const url = 'GET /data/packs/P.bmz';
    const range = (from, to) => url + ' ' + pk.at[from] + '-' + (pk.at[to] - 1);
    // a scene's start: its pack whole in one request, beside it the files no pack holds, each once
    mode = { packs: { P: pk } };
    hits = [];
    r = await run([...P, 'dane/f0.ann', 'dane/f1.ann']);
    same(r, [...P, 'dane/f0.ann', 'dane/f1.ann'], 'start pack');
    assert.deepStrictEqual(hits.slice().sort(), [url, 'GET /data/dane/f0.ann', 'GET /data/dane/f1.ann'].sort());
    // read as it comes: on a slow line each file is handed over when its own last byte is in, in the pack's
    // order, the first long before the pack's end
    mode = { packs: { P: pk }, slowPack: 'P' };
    hits = [];
    r = await run(P);
    same(r, P, 'progressive');
    const times = P.map((n, i) => r.when.get(i));
    assert.deepStrictEqual(times.slice().sort((a, b) => a - b), times, 'progressive: in the pack\'s order ' + times);
    assert.ok(times[0] < r.ms / 3 && times[3] < r.ms * 3 / 4, 'progressive: handed over as they come ' + times + ' of ' + r.ms);
    // a scene's tail (what its start does not wait for) is asked for once its start came, never beside it
    mode = { packs: { P: pk }, slowPack: 'P' };
    hits = [];
    r = await run([...P, 'dane/f0.ann', 'dane/f1.ann', 'dane/f2.ann'], false, ['dane/f1.ann', 'dane/f2.ann']);
    same(r, [...P, 'dane/f0.ann', 'dane/f1.ann', 'dane/f2.ann'], 'tail');
    assert.ok(r.when.get(8) > Math.max(...P.map((n, i) => r.when.get(i))), 'tail: after the start');
    assert.ok(r.when.get(7) < r.when.get(6), 'tail: a start file of its own beside the pack');
    // some of a pack: a byte range per run of neighbours, nothing else of it over the line
    mode = { packs: { P: pk }, noSingles: true };
    hits = [];
    r = await run(['dane/p2.ann', 'dane/p3.ann']);
    same(r, ['dane/p2.ann', 'dane/p3.ann'], 'range');
    assert.deepStrictEqual(hits, [range(3, 5)]);
    // the empty file between two wanted ones comes along (less than a request), a file far off is its own run
    hits = [];
    r = await run(['dane/p5.ann', 'dane/p1.ann', 'dane/p2.ann']);
    same(r, ['dane/p5.ann', 'dane/p1.ann', 'dane/p2.ann'], 'runs');
    assert.deepStrictEqual(hits.slice().sort(), [range(1, 4), range(6, 7)].sort());
    assert.deepStrictEqual(B.packRuns(['dane/p5.ann', 'dane/p1.ann', 'dane/p2.ann', 'dane/f0.ann']).map((x) => [x.from, x.to, x.k]), [[6, 7, 0], [1, 4, 1]]);
    // an empty file alone
    hits = [];
    r = await run(['dane/zero.ann']);
    same(r, ['dane/zero.ann'], 'empty file');
    assert.deepStrictEqual(hits, [range(2, 3)]);
    // a pack cut short: what came whole stays, the rest is asked for again from the first file still missing
    mode = { packs: { P: pk }, cutPack: {}, noSingles: true };
    hits = [];
    r = await run(P, true);
    same(r, P, 'cut pack');
    assert.strictEqual(hits.length, 2, 'cut pack: asked again once ' + hits);
    assert.strictEqual(hits[0], url);
    assert.ok(P.some((n, i) => i > 0 && hits[1] === range(i, P.length)), 'cut pack: the rest by its range ' + hits[1]);
    // an urgent get of a pack's file (the engine waits for it): its own bytes by a range, nothing as a file
    hits = [];
    {
      const at = 'http://127.0.0.1:' + srv.address().port + '/';
      const b = await B.queue.urgent(at + 'data/dane/p4.ann?h=0123456789abcdef', { known: true, size: held['dane/p4.ann'].length });
      assert.ok(Buffer.from(b).equals(held['dane/p4.ann']), 'urgent from a pack: its bytes');
      assert.deepStrictEqual(hits, [range(5, 6)]);
    }
    // a pack the host does not have (a dist made without it): asked three times, then its files as files
    mode = { packs: { P: pk } };
    for (const again of [false, true]) {
      hits = [];
      r = await run(['dane/f6.ann', 'dane/f7.ann']);
      same(r, ['dane/f6.ann', 'dane/f7.ann'], 'no such pack');
      assert.deepStrictEqual(hits.filter((h) => h.includes('/packs/')).length, again ? 0 : 3, 'no such pack: ' + hits);
      assert.deepStrictEqual(hits.filter((h) => h.includes('/dane/')).sort(), ['GET /data/dane/f6.ann', 'GET /data/dane/f7.ann']);
    }
    // a host that knows no ranges answers with the whole pack: read from its start to the last file wanted, and
    // from then on a pack's files are one request from its start
    mode = { packs: { P: pk }, noRange: true, noSingles: true };
    hits = [];
    r = await run(['dane/p3.ann']);
    same(r, ['dane/p3.ann'], 'no ranges');
    assert.deepStrictEqual(hits, [url]);
    hits = [];
    r = await run(['dane/p5.ann', 'dane/p0.ann']);
    same(r, ['dane/p5.ann', 'dane/p0.ann'], 'no ranges, two files');
    assert.deepStrictEqual(hits, [url]);
    for (const n of P) files[n] = held[n];
    // an empty list asks for nothing and ends
    mode = {};
    hits = [];
    const e = await new Promise((res) => B.load({ at: 'http://127.0.0.1:' + srv.address().port + '/', files: [] },
      { file: () => assert.fail('no files'), end: () => res(true) }));
    assert.ok(e);
    assert.deepStrictEqual(hits, []);
    // the queue. on a slow line (4 kb every 15 ms per answer): the current scene's later files (the
    // engine's background loads, req.bg) and the next scenes (Q.ahead) share its slots
    {
      const at = 'http://127.0.0.1:' + srv.address().port + '/';
      const Q = B.queue;
      const req = (list, extra) => Object.assign({ at, base: 'data', files: list.map((s) => ({ s, h: '0123456789abcdef' })) }, extra);
      const tick = () => new Promise((r) => setTimeout(r, 10));
      // the slots in use, every 10 ms while `busy()`
      async function watch(busy) {
        const seen = [];
        while (busy()) {
          let c = 0, n = 0;
          Q.running.forEach((j) => (j.current ? c++ : n++));
          seen.push([c, n, Q.cur.length]);
          await tick();
        }
        return seen;
      }
      function current(lists) {
        const got = new Map();
        let ends = 0;
        lists.forEach((list, k) => B.load(req(list, { bg: 1 }), {
          file: (i, bytes) => { const key = k + ':' + i; assert.ok(!got.has(key), 'current: ' + key + ' twice'); got.set(key, bytes.length); },
          end: () => { ends++; },
        }));
        return { got, done: () => ends === lists.length };
      }
      const job = (key, list) => ({ key, req: req(list) });
      mode = { slow: true };

      // no next scene: every slot serves the current scene
      let cur = current([[names[0]], [names[1]], [names[2]], [names[3]]]);
      let seen = await watch(() => !cur.done());
      assert.strictEqual(Math.max(...seen.map((s) => s[0])), Q.slots, 'no next scenes: all ' + Q.slots + ' slots for the current scene');
      assert.strictEqual(cur.got.size, 4, 'current: every file');

      // with next scenes: the current scene's own work goes first, every slot, the next scenes after it (the
      // current scene's start, then its folder, then the linked scenes)
      cur = current([[names[0]], [names[1]], [names[2]], [names[3]], [names[4]]]);
      Q.ahead([job('A', [names[5]]), job('B', [names[6]]), job('C', [names[7]])]);
      seen = await watch(() => !cur.done());
      assert.ok(seen.every((s) => s[1] === 0 || s[2] === 0), 'no next scene started while current work waits: ' + JSON.stringify(seen.filter((s) => s[1] && s[2])));
      // the next scenes, once it is through
      for (let i = 0; i < 400 && (Q.running.length || Q.plan.length); i++) await tick();
      assert.ok(Q.stats.ahead.some((a) => a[0] === 'A'), 'the next scenes after the current one');
      assert.ok(seen.every((s) => s[0] + s[1] <= Q.slots), 'never more than the slots');
      assert.strictEqual(cur.got.size, 5, 'current: every file before the next scenes');
      for (let i = 0; i < 400 && Q.running.length; i++) await tick();

      // the current scene done: the next scenes take every slot
      Q.stats.ahead = [];
      Q.ahead([job('D', [names[0]]), job('E', [names[1]]), job('F', [names[2]]), job('G', [names[3]])]);
      seen = await watch(() => Q.running.length > 0 || Q.plan.length > 0);
      assert.strictEqual(Math.max(...seen.map((s) => s[1])), Q.slots, 'nothing current: all slots for the next scenes');
      assert.deepStrictEqual(Q.stats.ahead.map((a) => a[0]).sort(), ['D', 'E', 'F', 'G']);

      // an urgent get first: it cuts the next scenes (asked again after), never the current scene's
      hits = [];
      Q.stats.ahead = [];
      const cut0 = Q.stats.cut;
      // (the next scenes on their way first: current work that comes later waits for a slot, never cuts them)
      Q.ahead([job('H', [names[6]]), job('I', [names[7]])]);
      await new Promise((r) => setTimeout(r, 20));
      cur = current([[names[4], names[5]]]);
      await new Promise((r) => setTimeout(r, 20));
      const t0 = Date.now();
      const u = await Q.urgent(at + 'data/dane/f3.ann', { known: true });
      const ms = Date.now() - t0;
      assert.ok(Buffer.from(u).equals(files['dane/f3.ann']), 'urgent: its bytes');
      assert.ok(Q.stats.cut - cut0 >= 1, 'urgent: the next scenes cut');
      for (let i = 0; i < 400 && (!cur.done() || Q.running.length); i++) await tick();
      assert.strictEqual(cur.got.size, 2, 'current: every file around the urgent one');
      assert.deepStrictEqual(Q.stats.ahead.map((a) => a[0]).sort(), ['H', 'I'], 'the cut next scenes went on');
      assert.ok(ms < 1500, 'urgent: not behind the background (' + ms + ' ms)');
      // a plan without them drops what was still to go
      Q.ahead([]);
      assert.strictEqual(Q.plan.length, 0);

      // a next scene a value read at run time names (append 3, riu's menu: the save's chapter): its start to the
      // front, the same scene's far job further back taken out, its later files at the end
      Q.holds++;
      Q.ahead([job('X', [names[0]]), Object.assign(job('Y', [names[1]]), { board: true }), Object.assign(job('Z', [names[2]]), { board: true })]);
      Q.ahead([job('Z', [names[2]]), Object.assign(job('Z rest', [names[3]]), { later: true })], 3);
      assert.deepStrictEqual(Q.plan.map((j) => j.key), ['Z', 'X', 'Y', 'Z rest'], 'read at run time: first');
      Q.plan = [];
      Q.holds--;

      // a scene's request cuts every background load, a sure next scene's start too unless it brings some of the
      // request's files
      const cutBy = [];
      Q.cuts.push({ first: true, files: ['a'], cut: () => cutBy.push('a') }, { first: true, files: ['b'], cut: () => cutBy.push('b') }, { cut: () => cutBy.push('bg') });
      Q.hold([{ s: 'a' }]);
      assert.deepStrictEqual(cutBy, ['b', 'bg'], 'the hold cuts what is not for its own files');
      Q.cuts.splice(-3, 3);
      Q.release();
    }
    console.log('bundle loader: ok');
    srv.close();
    process.exit(0);
  } catch (err) {
    console.error(err);
    process.exit(1);
  }
});
