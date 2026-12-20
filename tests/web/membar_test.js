// the debug page's memory bar (web/index.html): the reason of a reload the page asked for comes up only for the
// page that reload made, never from localStorage's kept copy (a threads change of 11-03 led every line after it);
// the bar names how the page before ended, the line's age, and the user agent's os token as the ua's
'use strict';
if (process.argv.includes('--help') || process.argv.includes('-h')) {
  console.log('usage: node tests/web/membar_test.js\n\nruns the memory bar\'s start in a vm against web/index.html. no flags, no environment variables.');
  process.exit(0);
}
const assert = require('assert');
const fs = require('fs');
const path = require('path');
const vm = require('vm');
const page = fs.readFileSync(path.join(__dirname, '../../web/index.html'), 'utf8');

// the memory line no longer reads the kept reason
const memLine = page.slice(page.indexOf('window.memLine = function'), page.indexOf('setInterval(function () {\n    var t = \'\';'));
assert(memLine.length > 100, 'memLine found');
assert(!/bloomooReload/.test(memLine), 'memLine does not read localStorage bloomooReload');
assert(/' ua ' \+/.test(memLine), 'the os token is labelled as the ua\'s');
// reloadPage leaves the reason for the next page only
const reload = page.slice(page.indexOf('function reloadPage(why)'), page.indexOf('Module.reloadForSettings'));
assert(/sessionStorage\.setItem\('bloomooAsked'/.test(reload), 'reloadPage leaves bloomooAsked');

// the bar's start, run as the page runs it: the lines from "var memPeak" up to the pagehide listener
const from = page.indexOf('  var memPeak = 0');
const to = page.indexOf("addEventListener('pagehide', function () { try { sessionStorage.setItem('bloomooMemLeft'", from);
assert(from > 0 && to > from, 'the bar\'s start found');
const code = page.slice(from, to);
function run(store) {
  const shown = [], logged = [];
  const ss = {
    getItem: (k) => (k in store ? store[k] : null),
    setItem: (k, v) => { store[k] = String(v); },
    removeItem: (k) => { delete store[k]; }
  };
  vm.runInNewContext(code, { sessionStorage: ss, show: (t) => shown.push(t), console: { log: (t) => logged.push(t) }, Date });
  return { shown, logged, store };
}
const now = Date.now();
// killed: a line, no pagehide, nothing asked
let r = run({ bloomooMem: 'page x | mem 26 s RTYPE', bloomooMemAt: String(now - 5000) });
assert.strictEqual(r.shown.length, 1);
assert(/killed: no pagehide/.test(r.shown[0]), r.shown[0]);
assert(/5 s ago/.test(r.shown[0]), r.shown[0]);
assert.deepStrictEqual(Object.keys(r.store), [], 'all taken once');
// asked for, with its pagehide: the console only
r = run({ bloomooMem: 'line', bloomooMemAt: String(now), bloomooMemLeft: '1', bloomooAsked: '2026-11-13T18:00:00Z settings: threads changed' });
assert.strictEqual(r.shown.length, 0);
assert(/asked-for reload \(2026-11-13T18:00:00Z settings: threads changed\)/.test(r.logged[0]), r.logged[0]);
// asked for, no pagehide: on the bar, said so
r = run({ bloomooMem: 'line', bloomooAsked: 'x why' });
assert(/asked-for reload \(x why\), no pagehide/.test(r.shown[0]), r.shown[0]);
// a reason kept from days ago in localStorage plays no part: nothing in sessionStorage, nothing shown
r = run({});
assert.strictEqual(r.shown.length + r.logged.length, 0);
console.log('membar: ok');
