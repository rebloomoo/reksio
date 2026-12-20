// web/disc.js under node: the disc reader a worker thread of the threaded build asks (src/platform/isofs_web.cpp Ask),
// fed an image file. the reader's own text runs in a worker_threads worker, with FileReaderSync standing in as a
// synchronous read of the file; this thread asks as a wasm worker thread does (the block in a shared memory, atomics)
//   node tests/web/disc_test.js [DISC_FOLDER]
// a real disc of that folder (default: next to the repository, or BLOOMOO_DISCS) is read too when it is there
'use strict';
if (process.argv.includes('--help') || process.argv.includes('-h')) {
  console.log(`usage: node tests/web/disc_test.js [DISC_FOLDER]
the page's disc reader (web/disc.js) over an image file: the ask block of isofs_web.cpp answered with the file's bytes,
straight into a shared memory, by the reader's own text in a worker. a made image always, and "Reksio i UFO
[piklib71].iso" from DISC_FOLDER (default BLOOMOO_DISCS, else the folder next to the repository) when it is there.
ctest runs it as web_disc.`);
  process.exit(0);
}
const assert = require('assert');
const fs = require('fs');
const os = require('os');
const path = require('path');
const { Worker } = require('worker_threads');
const d = require('../../web/disc.js');

assert.strictEqual(d.discPath(3, 'Reksio i UFO [piklib71].iso'), 'webdisc:3/Reksio i UFO [piklib71].iso');
assert.strictEqual(d.discPath(0, 'a\nb.iso'), 'webdisc:0/a b.iso');
assert.strictEqual(d.discPath(1, ''), 'webdisc:1/disc.iso');
// a margin of 256 mb kept beside the copy
const MB = 1048576;
assert.strictEqual(d.roomFor(600 * MB, { quota: 900 * MB, usage: 100 * MB }), false);
assert.strictEqual(d.roomFor(600 * MB, { quota: 2000 * MB, usage: 100 * MB }), true);
assert.strictEqual(d.roomFor(1, null), false);

// a made image: 20 sectors, each sector's bytes its number and place, "CD001" at sector 16 as iso9660 has it
const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'bloomoo-disc-'));
const made = path.join(tmp, 'made.iso');
{
  const b = Buffer.alloc(20 * 2048);
  for (let i = 0; i < b.length; i++) b[i] = (Math.floor(i / 2048) * 7 + i) & 0xff;
  b[16 * 2048] = 1;
  b.write('CD001', 16 * 2048 + 1, 'latin1');
  fs.writeFileSync(made, b);
}

// the pack of a disc's game files (packCopy, as the copier worker writes discs/files.bin): the header, each copy from
// the image to its place, every piece read back; a handle that reads back otherwise fails the copy
{
  assert.strictEqual(d.keptKind({ name: 'a.iso', size: 5, version: 2 }), 'files');
  assert.strictEqual(d.keptKind({ name: 'a.iso', size: 5 }), 'image', 'a whole image of before');
  assert.strictEqual(d.keptKind({ name: 'a.iso' }), '');
  assert.strictEqual(d.keptKind(null), '');
  // a disc's own folder's record (discs/<key>/kept.json): whole only with its header's size and hash
  assert.strictEqual(d.keptKind({ name: 'a.iso', label: 'A 2004-01-01', size: 5, at: 1, headerSize: 8, headerHash: 3, version: 3 }), 'disc');
  assert.strictEqual(d.keptKind({ name: 'a.iso', size: 5, version: 3 }), '', 'a record without its header');
  // fnv-1a 32 as the record keeps it
  assert.strictEqual(d.fnv32(new Uint8Array(0)), 0x811c9dc5);
  assert.strictEqual(d.fnv32(Buffer.from('a')), 0xe40c292c);
  assert.strictEqual(d.fnv32(Buffer.from('BDP1')), d.fnv32(Uint8Array.from([66, 68, 80, 49])));
  // the rows: the most recent first, one of no time last
  assert.deepStrictEqual(d.byRecent([{ k: 'a', at: 1 }, { k: 'b', at: 3 }, { k: 'c' }, { k: 'd', at: 2 }]).map((x) => x.k), ['b', 'd', 'a', 'c']);
  const img = fs.readFileSync(made);
  const handle = (bad) => {
    const h = { buf: Buffer.alloc(0), flushed: false };
    h.truncate = (n) => { h.buf = Buffer.alloc(n); };
    h.write = (b, o) => {
      const end = o.at + b.length;
      if (end > h.buf.length) h.buf = Buffer.concat([h.buf, Buffer.alloc(end - h.buf.length)]);
      Buffer.from(b).copy(h.buf, o.at);
      return b.length;
    };
    h.read = (b, o) => {
      const n = h.buf.copy(Buffer.from(b.buffer, b.byteOffset, b.length), 0, o.at, o.at + b.length);
      if (bad && o.at >= 100) b[0] ^= 1;
      return n;
    };
    h.flush = () => { h.flushed = true; };
    return h;
  };
  const rs = (f, a, b) => new Uint8Array(f.subarray(a, b));
  const header = Uint8Array.from([66, 68, 80, 49, 1, 2, 3]);
  // two pieces of the made image: sector 16 whole, 100 bytes of sector 3, at their places in the pack
  const copies = [16 * 2048, 2048, header.length, 3 * 2048 + 5, 100, header.length + 2048];
  const seen = [];
  const h = handle(false);
  d.packCopy(img, header, copies, h, rs, (done, total) => seen.push([done, total]));
  assert.ok(h.flushed);
  assert.strictEqual(h.buf.length, header.length + 2148);
  assert.ok(h.buf.subarray(0, header.length).equals(Buffer.from(header)));
  assert.ok(h.buf.subarray(header.length, header.length + 2048).equals(img.subarray(16 * 2048, 17 * 2048)));
  assert.ok(h.buf.subarray(header.length + 2048).equals(img.subarray(3 * 2048 + 5, 3 * 2048 + 105)));
  assert.deepStrictEqual(seen[seen.length - 1], [2148, 2148]);
  assert.throws(() => d.packCopy(img, header, copies, handle(true), rs), /reads back otherwise/, 'a piece that reads back otherwise');
  assert.throws(() => d.packCopy(img, header, [img.length - 10, 100, 7], handle(false), rs), /read short/, 'past the image');
  // the copier's own text parses (the worker is made from it)
  new Function(d.copierSource());
}

// the ask block of isofs_web.cpp in a shared memory as the wasm's: at 64, the place for the bytes at 4096
const mem = { buffer: new SharedArrayBuffer(1 << 20) };
const CTL = 64, TO = 4096;
function ask(id, off, n) {
  const i32 = new Int32Array(mem.buffer);
  new Uint8Array(mem.buffer).fill(0, TO, TO + n + 16);
  i32[CTL / 4 + 1] = id;
  new Float64Array(mem.buffer, CTL + 8, 1)[0] = off;
  i32[CTL / 4 + 4] = n;
  i32[CTL / 4 + 5] = TO;
  i32[CTL / 4 + 6] = 0;
  Atomics.store(i32, CTL / 4, 1);
  Atomics.notify(i32, CTL / 4);
}
function answered(timeout) {
  const i32 = new Int32Array(mem.buffer);
  const t0 = Date.now();
  while (Atomics.load(i32, CTL / 4) === 1) {
    if (Date.now() - t0 > timeout) return null;
    Atomics.wait(i32, CTL / 4, 1, 100);
  }
  const ok = i32[CTL / 4 + 6];
  Atomics.store(i32, CTL / 4, 0);
  return ok;
}
const bytes = (n) => Buffer.from(new Uint8Array(mem.buffer, TO, n));

// serveAsk on this thread: the file's bytes at the offset, ok; past the file's end, not ok and nothing written;
// a file not there yet, null and still asked
const fd = fs.openSync(made, 'r');
const readSync = (f, off, n) => {
  const b = Buffer.alloc(Math.max(0, Math.min(n, fs.fstatSync(f.fd).size - off)));
  fs.readSync(f.fd, b, 0, b.length, off);
  return b.buffer.slice(b.byteOffset, b.byteOffset + b.length);
};
const files = { 0: { fd } };
assert.strictEqual(d.serveAsk(mem, CTL, files, readSync), false, 'nothing asked');
ask(0, 16 * 2048, 2048);
assert.strictEqual(d.serveAsk(mem, CTL, files, readSync), true);
assert.strictEqual(answered(10), 1);
assert.strictEqual(bytes(6).toString('latin1', 1), 'CD001');
ask(0, 19 * 2048 + 100, 3000);
assert.strictEqual(d.serveAsk(mem, CTL, files, readSync), true);
assert.strictEqual(answered(10), 0, 'past the end');
assert.ok(bytes(3000).every((x) => x === 0), 'nothing written past the end');
ask(5, 0, 16);
assert.strictEqual(d.serveAsk(mem, CTL, files, readSync), null, 'a file still to come');
assert.strictEqual(Atomics.load(new Int32Array(mem.buffer), CTL / 4), 1, 'still asked');
Atomics.store(new Int32Array(mem.buffer), CTL / 4, 0);

// the reader's own text in a worker: FileReaderSync and self as a browser's worker has them, a "file" a path and
// the range slice() gives
const shim = `
const { parentPort } = require('worker_threads');
const fs = require('fs');
const self = globalThis;
self.postMessage = (m) => parentPort.postMessage(m);
parentPort.on('message', (m) => { if (self.onmessage) self.onmessage({ data: m.memory ? { memory: { buffer: m.memory }, ctl: m.ctl } : m }); });
class F { constructor(p, a, b) { this.p = p; this.a = a || 0; this.b = b === undefined ? fs.statSync(p).size : b; }
  slice(a, b) { return new F(this.p, this.a + a, Math.min(this.b, this.a + b)); } }
self.FileOf = (p) => new F(p);
self.FileReaderSync = class { readAsArrayBuffer(f) {
  const fd = fs.openSync(f.p, 'r'), n = Math.max(0, f.b - f.a), b = Buffer.alloc(n);
  fs.readSync(fd, b, 0, n, f.a); fs.closeSync(fd); return b.buffer.slice(b.byteOffset, b.byteOffset + n); } };
parentPort.on('message', (m) => { if (m.path !== undefined) self.onmessage({ data: { id: m.id, file: self.FileOf(m.path) } }); });
`;
const ufo = path.join(process.argv[2] || process.env.BLOOMOO_DISCS || path.resolve(__dirname, '../../..'), 'Reksio i UFO [piklib71].iso');
const w = new Worker(shim + d.readerSource(), { eval: true });
w.postMessage({ memory: mem.buffer, ctl: CTL });

// a game's data by its names (disc.js isGameData): tests/data/gamezip_names.tsv, which the desktop's
// dropzip::isGameData is checked against too (tests/test_dropzip.cpp)
{
  let cases = 0;
  for (const l of fs.readFileSync(path.join(__dirname, '../data/gamezip_names.tsv'), 'utf8').split('\n')) {
    if (!l || l[0] === '#') continue;
    const tab = l.indexOf('\t');
    assert.ok(tab > 0, l);
    assert.strictEqual(d.isGameData(l.slice(tab + 1).split('|')), l.slice(0, tab) === 'game', l);
    cases++;
  }
  assert.ok(cases >= 20);
}

// a zip's names from its central directory alone, read by slices as a File's: one folder around the game, none, the
// page's own save zips; a cut zip or no zip at all is null
async function zipCases() {
  const saves = require('../../web/saves.js');
  const enc = new TextEncoder();
  const zipOf = (names) => saves.writeZip(names.map((n) => ({ name: n, data: enc.encode('x'.repeat(300) + n) })));
  const slices = (b) => { let reads = 0; const f = (a, z) => { reads++; return Promise.resolve(b.subarray(a, z)); }; f.reads = () => reads; return f; };
  const names = ['RiKN/dane/Application.def', 'RiKN/bloomoodll.dll', 'RiKN/dane/Main/x.ann'];
  const top = await zipOf(names);
  const r = slices(top);
  assert.deepStrictEqual(await d.zipNames(top.length, r), names);
  assert.ok(r.reads() <= 2, 'the end record and the directory only: ' + r.reads());
  assert.strictEqual(d.isGameData(await d.zipNames(top.length, slices(top))), true);
  const flat = await zipOf(names.map((n) => n.slice(5)));
  assert.strictEqual(d.isGameData(await d.zipNames(flat.length, slices(flat))), true);
  const save = await zipOf(['common/save/slot1.dta', '.bloomoo-game']);
  assert.strictEqual(d.isGameData(await d.zipNames(save.length, slices(save))), false);
  const state = await zipOf(['state.json', 'state.bin']);
  assert.strictEqual(d.isGameData(await d.zipNames(state.length, slices(state))), false);
  assert.strictEqual(await d.zipNames(top.length - 10, slices(top.subarray(0, top.length - 10))), null);
  assert.strictEqual(await d.zipNames(5000, slices(new Uint8Array(5000))), null);
  assert.strictEqual(await d.zipNames(4, slices(new Uint8Array(4))), null);
  console.log('disc: a game zip known by its names');
}

(async () => {
  await zipCases();
  try {
    // an ask before its file came: answered once the file's message is in
    ask(0, 16 * 2048 + 1, 5);
    await new Promise((r) => setTimeout(r, 100));
    assert.strictEqual(Atomics.load(new Int32Array(mem.buffer), CTL / 4), 1, 'waits for the file');
    w.postMessage({ id: 0, path: made });
    const t0 = Date.now();
    while (Atomics.load(new Int32Array(mem.buffer), CTL / 4) === 1 && Date.now() - t0 < 5000) await new Promise((r) => setTimeout(r, 5));
    assert.strictEqual(answered(10), 1, 'answered after the file came');
    assert.strictEqual(bytes(5).toString('latin1'), 'CD001');
    // many asks in a row, each sector's own bytes
    for (let s = 0; s < 20; s++) {
      ask(0, s * 2048 + 3, 100);
      assert.strictEqual(answered(5000), 1, 'sector ' + s);
      const want = fs.readFileSync(made).subarray(s * 2048 + 3, s * 2048 + 103);
      assert.ok(bytes(100).equals(want), 'sector ' + s + ' bytes');
    }
    // a real disc: its primary and joliet descriptors and the root's first directory record, as isofs.cpp reads them
    if (fs.existsSync(ufo)) {
      w.postMessage({ id: 1, path: ufo });
      ask(1, 16 * 2048, 2048);
      assert.strictEqual(answered(5000), 1);
      const pvd = Buffer.from(bytes(2048));
      assert.strictEqual(pvd[0], 1);
      assert.strictEqual(pvd.toString('latin1', 1, 6), 'CD001');
      assert.strictEqual(pvd.toString('latin1', 40, 45), 'AIDEM', 'volume id');
      const blocks = pvd.readUInt32LE(80), block = pvd.readUInt16LE(128);
      assert.ok(blocks * block <= fs.statSync(ufo).size && blocks * block > fs.statSync(ufo).size - (1 << 20), 'the volume fills the file');
      ask(1, 17 * 2048, 2048);
      assert.strictEqual(answered(5000), 1);
      const svd = Buffer.from(bytes(2048));
      assert.strictEqual(svd[0], 2, 'supplementary descriptor');
      assert.strictEqual(svd.toString('latin1', 88, 90), '%/', 'joliet escape');
      const root = svd.readUInt32LE(156 + 2), rootLen = svd.readUInt32LE(156 + 10);
      ask(1, root * 2048, Math.min(rootLen, 2048));
      assert.strictEqual(answered(5000), 1);
      const dir = Buffer.from(bytes(Math.min(rootLen, 2048)));
      assert.strictEqual(dir.readUInt32LE(2), root, "the root's . names itself");
      // 8 mb in one ask (isofs_web.cpp's largest piece), the image's last bytes
      ask(1, fs.statSync(ufo).size - 4096, 4096);
      assert.strictEqual(answered(5000), 1);
      const tail = Buffer.alloc(4096), fd2 = fs.openSync(ufo, 'r');
      fs.readSync(fd2, tail, 0, 4096, fs.statSync(ufo).size - 4096);
      fs.closeSync(fd2);
      assert.ok(bytes(4096).equals(tail), 'the last bytes');
      console.log('disc: the ufo disc read through the reader');
    } else {
      console.log('disc: no ' + ufo + ', the made image only');
    }
    console.log('disc ok');
  } finally {
    await w.terminate();
    fs.closeSync(fd);
    fs.rmSync(tmp, { recursive: true, force: true });
  }
})().catch((e) => { console.error(e); process.exit(1); });
