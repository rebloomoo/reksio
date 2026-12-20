// which game the page starts: the url's, the only one, or the box asks
'use strict';
if (process.argv.includes('--help') || process.argv.includes('-h')) {
  console.log(`usage: node tests/web/launcher_test.js
which game the page starts (web/launcher.js). ctest runs it as web_launcher.

  -h, --help  this text

example:
  node tests/web/launcher_test.js`);
  process.exit(0);
}
const assert = require('assert');
const path = require('path');
const L = require(path.join(__dirname, '../../web/launcher.js'));

const two = [{ id: 'rikn', title: 'A', dir: '', save: '/save' }, { id: 'rikwa', title: 'B', dir: 'rikwa', save: '/save-rikwa' }];
assert.equal(L.chosen(two, ''), null);
assert.equal(L.chosen(two, '?scene=X'), null);
assert.equal(L.chosen(two, '?game=rikwa').id, 'rikwa');
assert.equal(L.chosen(two, '?nosw&game=RIKN&x=1').id, 'rikn');
assert.equal(L.chosen(two, '?game=nosuch'), null);
assert.equal(L.chosen([two[1]], '').id, 'rikwa');
assert.equal(L.chosen([two[1]], '?game=rikn').id, 'rikwa');
let got = null;
L.run(two, '?game=rikn', null, (g) => { got = g; });
assert.equal(got.id, 'rikn');
// no game known: the engine asks and calls back
got = null;
const mod = {};
L.run(two, '', mod, (g) => { got = g; });
assert.equal(got, null);
mod.gameChosen('rikwa');
assert.equal(got.id, 'rikwa');
// a reload stays in the game picked, nothing else does, and the url always comes first
const store = (v) => ({ v, get() { return this.v; }, set(x) { this.v = x; } });
const once = store('rikwa');
assert.equal(L.entry('?nosw', 'reload', once), '?game=rikwa');
assert.equal(once.v, '', 'used up');
assert.equal(L.entry('?nosw', 'reload', once), '?nosw', 'the next refresh is the launcher');
assert.equal(L.entry('?game=rikn', 'reload', store('rikwa')), '?game=rikn');
let s = store('rikwa');
assert.equal(L.entry('?nosw', 'navigate', s), '?nosw');
assert.equal(s.v, '', 'the launcher again forgets the pick');
assert.equal(L.entry('', 'reload', store('')), '');
assert.equal(L.entry('?x', 'reload', null), '?x');
console.log('launcher_test ok');
