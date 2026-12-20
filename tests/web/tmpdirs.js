// temp folders of the e2e suites: made under the system temp dir and removed when the process ends,
// passed or failed (exit, ctrl-c, kill). a chrome profile in one of them (a SingletonSocket link) also
// takes the com.google.Chrome.* folder its chrome made in the user temp dir, which a killed chrome leaves.
// BLOOMOO_KEEP_TMP=1 keeps them for a look afterwards
'use strict';
const fs = require('fs');
const os = require('os');
const path = require('path');

const made = [];
const keep = process.env.BLOOMOO_KEEP_TMP === '1';

// the singleton folders of the profiles at most two levels under dir
function singletons(dir, depth, out) {
  let names;
  try { names = fs.readdirSync(dir); } catch (_) { return out; }
  if (names.includes('SingletonSocket')) {
    try {
      const d = path.dirname(fs.readlinkSync(path.join(dir, 'SingletonSocket')));
      if (/^com\.google\.Chrome\./.test(path.basename(d))) out.push(d);
    } catch (_) {}
  }
  if (depth > 0) {
    for (const n of names) {
      const p = path.join(dir, n);
      try { if (fs.lstatSync(p).isDirectory()) singletons(p, depth - 1, out); } catch (_) {}
    }
  }
  return out;
}

let done = false;
function clean() {
  if (keep || done) return;
  done = true;
  while (made.length) {
    const dir = made.pop();
    for (const s of singletons(dir, 2, [])) {
      try { fs.rmSync(s, { recursive: true, force: true }); } catch (_) {}
    }
    try { fs.rmSync(dir, { recursive: true, force: true }); } catch (_) {}
  }
}

process.on('exit', clean);
for (const sig of ['SIGINT', 'SIGTERM', 'SIGHUP']) {
  process.on(sig, () => { clean(); process.exit(128 + os.constants.signals[sig]); });
}

function mkTemp(prefix) {
  const dir = fs.mkdtempSync(path.join(os.tmpdir(), prefix));
  made.push(dir);
  return dir;
}

module.exports = { mkTemp, keep };

if (require.main === module) {
  console.log(`usage: tests/web/tmpdirs.js --help
a module, not a script: the e2e suites require it for their temp folders
(const { mkTemp } = require('./tmpdirs'); mkTemp('name-')), removed when the process ends.
BLOOMOO_KEEP_TMP=1 keeps them.

  -h, --help  this text`);
}
