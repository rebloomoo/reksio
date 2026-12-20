// the page's bundle parser (web/bundle.js): node tests/web/bundle_test.js [file.bmz or .bmb]
// with a file, it parses that one (a pack) and lists it
'use strict';
if (process.argv.includes('--help') || process.argv.includes('-h')) {
  console.log(`usage: node tests/web/bundle_test.js [FILE]
the page's bundle parser (web/bundle.js). with FILE (.bmz, .bmb, a pack)
it parses that one and lists it. ctest runs it as web_bundle_parser.

  -h, --help  this text

example:
  node tests/web/bundle_test.js build/web/dist/data/packs/start.bmz`);
  process.exit(0);
}
const assert = require('assert');
const fs = require('fs');
const path = require('path');
const zlib = require('zlib');
const { Parser, unpack, canZ } = require(path.join(__dirname, '../../web/bundle.js'));

function u32(n) { const b = Buffer.alloc(4); b.writeUInt32LE(n); return b; }
function frame(name, data, hash) {
  const n = Buffer.from(name);
  return Buffer.concat([u32(n.length), n, u32(data.length), Buffer.from((hash || '').padEnd(16, '0').slice(0, 16)), data]);
}
function end(skipped) {
  const t = Buffer.from(JSON.stringify({ skipped }));
  return Buffer.concat([u32(0), u32(t.length), t]);
}
function parse(chunks) {
  const files = [], progress = [];
  const p = new Parser({
    file: (name, hash, bytes) => files.push({ name, hash, data: Buffer.from(bytes) }),
    progress: (name, got, size) => progress.push([name, got, size]),
  });
  for (const c of chunks) p.push(new Uint8Array(c));
  return { p, files, progress };
}
function split(buf, sizes) {
  const out = [];
  let i = 0, k = 0;
  while (i < buf.length) {
    const n = sizes[k++ % sizes.length];
    out.push(buf.subarray(i, i + n));
    i += n;
  }
  return out;
}

// a byte stream delivered in the given chunks, as fetch's body would
function body(chunks) {
  let i = 0;
  return new ReadableStream({
    pull(ctl) {
      if (i < chunks.length) ctl.enqueue(new Uint8Array(chunks[i++]));
      else ctl.close();
    },
  });
}
// unpack + parse, the way bundle.js's loader reads a response
async function parseBody(chunks) {
  const files = [];
  let wire = 0, cut = null;
  const p = new Parser({ file: (name, hash, bytes) => files.push({ name, hash, data: Buffer.from(bytes) }) });
  try {
    const r = (await unpack(body(chunks), (n) => { wire += n; })).getReader();
    for (;;) {
      const { done, value } = await r.read();
      if (done) break;
      p.push(value);
    }
  } catch (e) {
    cut = e;
  }
  return { p, files, wire, cut };
}

if (process.argv[2]) {
  parseBody([fs.readFileSync(process.argv[2])]).then((r) => {
    for (const f of r.files) console.log(f.hash, f.data.length, f.name);
    console.log(r.p.complete() ? 'complete' : 'cut short' + (r.p.error ? ' (' + r.p.error + ')' : ''), 'skipped:', r.p.skipped,
      'wire', r.wire);
    process.exit(r.p.complete() ? 0 : 1);
  });
  return;
}

const big = Buffer.alloc(200000);
for (let i = 0; i < big.length; i++) big[i] = (i * 7) & 255;
const stream = Buffer.concat([
  Buffer.from('BMB1'),
  frame('dane/game/a.ann', Buffer.from('hello'), '0123456789abcdef'),
  frame('empty.txt', Buffer.alloc(0), 'ffffffffffffffff'),
  frame('wavs/zażółć.ogg', big, 'aaaaaaaaaaaaaaaa'),
  end(['../etc/passwd', 'nope.ann']),
]);

function check(r, label) {
  assert.ok(r.p.complete(), label + ': complete');
  assert.deepStrictEqual(r.files.map((f) => f.name), ['dane/game/a.ann', 'empty.txt', 'wavs/zażółć.ogg'], label);
  assert.strictEqual(r.files[0].data.toString(), 'hello');
  assert.strictEqual(r.files[0].hash, '0123456789abcdef');
  assert.strictEqual(r.files[1].data.length, 0);
  assert.ok(r.files[2].data.equals(big), label + ': big file intact');
  assert.deepStrictEqual(r.p.skipped, ['../etc/passwd', 'nope.ann']);
}

// whole, byte by byte, and odd chunk sizes so every field crosses a boundary somewhere
check(parse([stream]), 'one chunk');
check(parse(split(stream, [1])), 'single bytes');
for (const sizes of [[2], [3], [5, 1, 7], [4096], [13, 65536, 1], [17, 3, 29, 1000]])
  check(parse(split(stream, sizes)), 'chunks ' + sizes.join(','));
// every split point for the two first frames
const head = stream.subarray(0, 60);
for (let i = 1; i < head.length; i++) {
  const r = parse([stream.subarray(0, i), stream.subarray(i)]);
  check(r, 'split at ' + i);
}

// progress reports the file being received
{
  const r = parse(split(stream, [50000]));
  const last = r.progress.filter((x) => x[0] === 'wavs/zażółć.ogg').pop();
  assert.deepStrictEqual(last, ['wavs/zażółć.ogg', big.length, big.length]);
  assert.ok(r.progress.some((x) => x[1] < x[2]), 'partial progress seen');
}

// cut short: the files that were complete stay, the one being received never shows up
const ends = [];
{
  let o = 4;
  for (const f of [frame('dane/game/a.ann', Buffer.from('hello')), frame('empty.txt', Buffer.alloc(0)), frame('wavs/zażółć.ogg', big)])
    ends.push(o += f.length);
}
for (const cut of [3, 10, 30, ends[0] - 1, ends[0], ends[1], ends[2] - 100000, ends[2] - 1, ends[2], stream.length - 20]) {
  const r = parse(split(stream.subarray(0, cut), [7]));
  assert.ok(!r.p.complete(), 'cut ' + cut + ' not complete');
  assert.ok(!r.p.error, 'cut ' + cut + ' is no error');
  assert.strictEqual(r.files.length, ends.filter((e) => e <= cut).length, 'cut ' + cut);
}
// cut right after the last frame, before the end marker
{
  const r = parse([stream.subarray(0, stream.length - end(['../etc/passwd', 'nope.ann']).length)]);
  assert.strictEqual(r.files.length, 3);
  assert.ok(!r.p.complete());
}

// not a bundle at all (an html 404 page)
{
  const r = parse([Buffer.from('<!doctype html>')]);
  assert.strictEqual(r.files.length, 0);
  assert.ok(r.p.error);
}
// absurd name length
{
  const r = parse([Buffer.concat([Buffer.from('BMB1'), u32(1 << 30)])]);
  assert.ok(r.p.error);
}
// empty bundle with no trailer text
{
  const r = parse([Buffer.concat([Buffer.from('BMB1'), u32(0), u32(0)])]);
  assert.ok(r.p.complete());
  assert.strictEqual(r.files.length, 0);
}
console.log('bundle parser: ok');

// the deflated form (BMZ1): the api glues pieces (each file deflated alone and sync flushed, or
// stored blocks when it does not shrink) between stored frame headers; packs deflate whole
function stored(b, final) {
  const out = [];
  let i = 0;
  do {
    const c = b.subarray(i, i + 65535);
    i += c.length;
    const h = Buffer.alloc(5);
    h[0] = final && i >= b.length ? 1 : 0;
    h.writeUInt16LE(c.length, 1);
    h.writeUInt16LE(c.length ^ 0xffff, 3);
    out.push(h, c);
  } while (i < b.length);
  return Buffer.concat(out);
}
function piece(b) { return zlib.deflateRawSync(b, { level: 9, finishFlush: zlib.constants.Z_SYNC_FLUSH }); }
const text = Buffer.from('the same words again and again, '.repeat(4000));
const noise = Buffer.alloc(150000);
for (let i = 0, x = 1; i < noise.length; i++) noise[i] = (x = (x * 1103515245 + 12345) >>> 0) >>> 24;
const entries = [['dane/a.ann', text, true], ['wavs/b.ogg', noise, false], ['empty.txt', Buffer.alloc(0), false], ['c.img', Buffer.from('hello'), true]];
const plainAll = Buffer.concat([Buffer.from('BMB1'), ...entries.map(([n, d]) => frame(n, d, 'abcdefabcdef0123')), end(['x'])]);
const glued = Buffer.concat([Buffer.from('BMZ1'), stored(Buffer.from('BMB1')),
  ...entries.map(([n, d, z]) => Buffer.concat([stored(frameHead(n, d)), z ? piece(d) : stored(d)])),
  stored(end(['x']), true)]);
function frameHead(n, d) { return frame(n, d, 'abcdefabcdef0123').subarray(0, frame(n, d, 'abcdefabcdef0123').length - d.length); }
const whole = Buffer.concat([Buffer.from('BMZ1'), zlib.deflateRawSync(plainAll, { level: 9 })]);

function checkZ(r, label) {
  assert.ok(!r.cut, label + ': ' + r.cut);
  assert.ok(r.p.complete(), label + ': complete');
  assert.deepStrictEqual(r.files.map((f) => f.name), entries.map((e) => e[0]), label);
  r.files.forEach((f, i) => assert.ok(f.data.equals(entries[i][1]), label + ' ' + f.name));
  assert.deepStrictEqual(r.p.skipped, ['x']);
}

(async () => {
  assert.ok(canZ, 'node has DecompressionStream deflate-raw');
  assert.ok(glued.length < plainAll.length * 0.6, 'deflated');
  for (const [label, buf] of [['glued', glued], ['whole', whole], ['plain', plainAll]]) {
    for (const sizes of [[buf.length], [1], [3], [7, 1, 4096], [65536]]) {
      const r = await parseBody(split(buf, sizes));
      checkZ(r, label + ' chunks ' + sizes.join(','));
      assert.strictEqual(r.wire, buf.length, label + ': wire bytes are the bytes sent');
    }
  }
  // cut short: the files whose last byte came are kept, the stream reports the cut
  for (const buf of [glued, whole]) {
    let prev = -1;
    for (const at of [2, 6, 20, Math.floor(buf.length / 3), Math.floor(buf.length * 0.9), buf.length - 3]) {
      const r = await parseBody(split(buf.subarray(0, at), [997]));
      assert.ok(!r.p.complete(), 'cut at ' + at);
      assert.ok(r.files.length >= prev, 'more of the stream, never fewer files');
      prev = r.files.length;
      r.files.forEach((f, i) => assert.ok(f.data.equals(entries[i][1]), 'cut file intact'));
    }
    assert.ok(prev >= 3, 'files before the cut came through');
  }
  // garbage after the magic is an error, no files and no hang
  const bad = await parseBody([Buffer.concat([Buffer.from('BMZ1'), Buffer.from([0xff, 0xff, 0xff, 0xff, 0xff])])]);
  assert.ok(bad.cut || !bad.p.complete());
  assert.strictEqual(bad.files.length, 0);
  console.log('deflated bundles: ok');
})().catch((e) => {
  console.error(e);
  process.exit(1);
});
