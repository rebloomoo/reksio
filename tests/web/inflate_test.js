// web/inflate.js against node's zlib: stored, fixed and dynamic blocks, fed in random pieces,
// a cut stream fails, a real pack too when one is given (node tests/web/inflate_test.js [pack])
'use strict';
if (process.argv.includes('--help') || process.argv.includes('-h')) {
  console.log(`usage: node tests/web/inflate_test.js [PACK]

web/inflate.js (the raw deflate fallback for browsers without DecompressionStream) against node's
zlib: stored, fixed and dynamic blocks fed in pieces, a cut stream, web/bundle.js's unpack through
it. with PACK (a .bmz) that pack too, timed.`);
  process.exit(0);
}
const zlib = require('zlib');
const fs = require('fs');
const path = require('path');
const Inflate = require(path.join(__dirname, '../../web/inflate.js'));

let seed = 12345;
function rnd(n) { seed = (seed * 1103515245 + 12345) >>> 0; return seed % n; }

function run(deflated, pieces) {
  const z = new Inflate.Inflater(), outs = [];
  for (let at = 0; at < deflated.length;) {
    const k = pieces ? 1 + rnd(pieces) : deflated.length;
    outs.push(...z.push(deflated.subarray(at, at + k), false));
    at += k;
  }
  outs.push(...z.push(null, true));
  return Buffer.concat(outs.map(b => Buffer.from(b)));
}

let fails = 0;
function check(name, data, opts) {
  const d = zlib.deflateRawSync(data, opts);
  // a byte at a time decodes a block again for every byte: only on small inputs
  for (const pieces of data.length < 5000 ? [0, 1, 7] : [0, 1000, 4096, 70000]) {
    let got;
    try { got = run(d, pieces); } catch (e) { got = e; }
    if (!(got instanceof Buffer) || !got.equals(data)) {
      fails++;
      console.log('FAIL', name, 'pieces', pieces, got instanceof Buffer ? 'differs' : String(got));
    }
  }
}

const text = Buffer.from('the quick brown fox jumps over the lazy dog. '.repeat(5000));
const noise = Buffer.alloc(300000);
for (let i = 0; i < noise.length; i++) noise[i] = rnd(256);
const mixed = Buffer.concat([text, noise.subarray(0, 100000), Buffer.alloc(200000, 7), text]);
check('empty', Buffer.alloc(0), {});
check('one byte', Buffer.from([65]), {});
for (const level of [0, 1, 6, 9]) {
  check('text l' + level, text, { level });
  check('noise l' + level, noise, { level });
  check('mixed l' + level, mixed, { level });
}
check('fixed', Buffer.from('abcabcabcabc hello hello'), { strategy: zlib.constants.Z_FIXED });
check('huffman only', mixed, { strategy: zlib.constants.Z_HUFFMAN_ONLY });
check('rle', mixed, { strategy: zlib.constants.Z_RLE });

// a cut stream errors at the end, after giving what it had
{
  const d = zlib.deflateRawSync(mixed);
  let threw = false;
  try { run(d.subarray(0, d.length >> 1), 4096); } catch (e) { threw = true; }
  if (!threw) { fails++; console.log('FAIL cut stream did not error'); }
}

// a real pack ("BMZ1" and raw deflate) against zlib
if (process.argv[2]) {
  const p = fs.readFileSync(process.argv[2]).subarray(4);
  const want = zlib.inflateRawSync(p);
  const t = Date.now();
  const got = run(p, 65536);
  const ms = Date.now() - t;
  if (!got.equals(want)) { fails++; console.log('FAIL pack', process.argv[2]); }
  else console.log('pack ok', (want.length / 1e6).toFixed(1), 'MB in', ms, 'ms');
}

// web/bundle.js's unpack with no DecompressionStream: the fallback, on a pack made here
{
  const files = [];
  for (let i = 0; i < 40; i++) files.push(i % 3 ? text.subarray(i * 100, i * 100 + 5000 + i) : noise.subarray(i * 1000, i * 1000 + 20000));
  const body = Buffer.concat([Buffer.from('BMZ1'), zlib.deflateRawSync(Buffer.concat(files))]);
  const native = globalThis.DecompressionStream;
  delete globalThis.DecompressionStream;
  globalThis.self = globalThis;
  delete require.cache[require.resolve(path.join(__dirname, '../../web/inflate.js'))];
  require(path.join(__dirname, '../../web/inflate.js'));
  const B = require(path.join(__dirname, '../../web/bundle.js'));
  if (!B.canZ) { fails++; console.log('FAIL bundle.js cannot inflate without DecompressionStream'); }
  let at = 0;
  const src = new ReadableStream({
    pull(ctl) {
      if (at >= body.length) return ctl.close();
      const k = 1 + rnd(9000);
      ctl.enqueue(new Uint8Array(body.subarray(at, at + k)));
      at += k;
    },
  });
  B.unpack(src, () => {}).then(async (rs) => {
    const r = rs.getReader(), outs = [];
    for (;;) {
      const x = await r.read();
      if (x.done) break;
      outs.push(Buffer.from(x.value));
    }
    globalThis.DecompressionStream = native;
    if (!Buffer.concat(outs).equals(Buffer.concat(files))) { fails++; console.log('FAIL bundle.js unpack through the fallback'); }
    done();
  }, (e) => { fails++; console.log('FAIL bundle.js unpack', String(e)); done(); });
}

function done() {
  if (fails) { console.log(fails, 'failed'); process.exit(1); }
  console.log('inflate ok');
}
