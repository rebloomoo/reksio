// the threaded build's memory on a phone: its maximum stays small enough for ios, the page's probe
// asks for the same, and the built game-mt.js too when there is one
'use strict';
if (process.argv.includes('--help') || process.argv.includes('-h')) {
  console.log('usage: node tests/web/memory_test.js [game-mt.js]\n\nchecks -sMAXIMUM_MEMORY against web/index.html. no flags, no environment variables.');
  process.exit(0);
}
const assert = require('assert');
const fs = require('fs');
const path = require('path');
const root = path.join(__dirname, '../..');
const cmake = fs.readFileSync(path.join(root, 'CMakeLists.txt'), 'utf8');
const max = +/-sMAXIMUM_MEMORY=(\d+)/.exec(cmake)[1];
assert(max <= 1 << 30, 'ios refuses a shared memory of 2 GB');
const page = fs.readFileSync(path.join(root, 'web/index.html'), 'utf8');
const probe = +/maximum: (\d+), shared: true/.exec(page)[1];
assert.strictEqual(probe * 65536, max, 'the page probes what the build asks for');
const built = process.argv[2];
if (built && fs.existsSync(built)) {
  const m = /new WebAssembly\.Memory\(\{initial:[^,]+,maximum:(\d+),shared:true\}\)/.exec(fs.readFileSync(built, 'utf8'));
  assert(m && +m[1] * 65536 === max, 'the built script asks for it');
}
console.log('memory: ok');
