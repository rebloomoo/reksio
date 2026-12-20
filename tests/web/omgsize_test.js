// the built wasm's run switches stay small enough for webkit's omg tier: it takes a gigabyte and more compiling an
// asyncify function past 25 kb of wasm (rikwa's RTYPE in ios 26.1's safari: Variable::call 27.7 kb and Array::call
// 31.2 kb, 1.8 gb in the page's process and 5.2 gb threaded against 0.47 gb with each in two halves; with
// JSC_maximumOMGCandidateCost=25000 the page never passed 0.37 gb, with 30000 0.87 gb, with 35000 1.75 gb).
// buildweb.sh runs it on both builds
'use strict';
if (process.argv.length < 4 || process.argv.includes('--help') || process.argv.includes('-h')) {
  console.log(`usage: node tests/web/omgsize_test.js GAME.wasm GAME.js.symbols

the bodies of Variable's, Array's and Animo's run switches (call, callImpl, callLater) in a built wasm, each under
20 kb. no flags, no environment variables.`);
  process.exit(process.argv.includes('--help') || process.argv.includes('-h') ? 0 : 1);
}
const assert = require('assert');
const fs = require('fs');
const d = fs.readFileSync(process.argv[2]);
const LIMIT = 20000;
function leb(p) {
  let r = 0, s = 0, b;
  do { b = d[p++]; r += (b & 0x7f) * 2 ** s; s += 7; } while (b & 0x80);
  return [r, p];
}
// the imported functions come first in the index space, then the code section's bodies in order
let p = 8, imports = 0;
const sizes = [];
while (p < d.length) {
  const id = d[p++];
  let n; [n, p] = leb(p);
  const end = p + n;
  if (id === 2) {
    let c, q; [c, q] = leb(p);
    for (let i = 0; i < c; i++) {
      let l; [l, q] = leb(q); q += l; [l, q] = leb(q); q += l;
      const kind = d[q++];
      if (kind === 0) { imports++; [, q] = leb(q); }
      else if (kind === 1) { q++; const f = d[q++]; [, q] = leb(q); if (f & 1) [, q] = leb(q); }
      else if (kind === 2) { const f = d[q++]; [, q] = leb(q); if (f & 1) [, q] = leb(q); }
      else if (kind === 3) q += 2;
      else { q++; [, q] = leb(q); }
    }
  } else if (id === 10) {
    let c, q; [c, q] = leb(p);
    for (let i = 0; i < c; i++) { let s; [s, q] = leb(q); sizes.push(s); q += s; }
  }
  p = end;
}
// the map's names are demangled; the wasm optimizer may leave a piece of one under the same name, or put callImpl
// into call
const want = /^bloomoo::objects::((Variable|Array|Animo)::call\w*)\(/;
const seen = new Set();
for (const l of fs.readFileSync(process.argv[3], 'utf8').split('\n')) {
  const c = l.indexOf(':'), m = want.exec(l.slice(c + 1));
  if (c < 0 || !m) continue;
  const size = sizes[+l.slice(0, c) - imports];
  seen.add(m[1]);
  assert(size < LIMIT, m[1] + ': ' + size + ' bytes of wasm, webkit\'s omg tier needs it under ' + LIMIT);
}
for (const n of ['Variable::call', 'Variable::callLater', 'Array::call', 'Array::callLater', 'Animo::callLater'])
  assert(seen.has(n), n + ' found');
console.log('omgsize: ok');
