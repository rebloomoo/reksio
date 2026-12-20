// web/noswipe.js: sideways wheels and edge touches are cancelled, the rest not, back comes back
'use strict';
if (process.argv.includes('--help') || process.argv.includes('-h')) {
  console.log('usage: node tests/web/noswipe_test.js\n\nweb/noswipe.js with a fake window. no flags, no environment variables.');
  process.exit(0);
}
const assert = require('assert');
const path = require('path');
const factory = require(path.join(__dirname, '../../web/noswipe.js'));
const on = {};
const add = (t, f) => { on[t] = f; };
const pushed = [];
const win = { addEventListener: add, innerWidth: 400, location: { href: 'http://h/' } };
const doc = { addEventListener: add, removeEventListener: () => {} };
factory(win, doc, { pushState: (s, t, u) => pushed.push(u) });
const cancelled = (type, ev) => { let c = false; on[type]({ ...ev, preventDefault() { c = true; } }); return c; };
assert(cancelled('wheel', { deltaX: 30, deltaY: 1 }), 'sideways');
assert(!cancelled('wheel', { deltaX: 1, deltaY: 30 }), 'up and down stays');
assert(!on.touchstart, 'a touch is never cancelled where it starts, the click at the edge stays');
assert.strictEqual(pushed.length, 1, 'one entry at the start');
on.pointerdown({});
assert.strictEqual(pushed.length, 2, 'again at the first touch');
on.popstate({});
assert.strictEqual(pushed.length, 3, 'back comes back');
console.log('noswipe: ok');
