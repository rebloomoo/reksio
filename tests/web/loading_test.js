// web/loading.js: the text and its numbers
'use strict';
if (process.argv.includes('--help') || process.argv.includes('-h')) {
  console.log('usage: node tests/web/loading_test.js\n\nweb/loading.js under node. no flags, no environment variables.');
  process.exit(0);
}
const assert = require('assert');
const path = require('path');
const L = require(path.join(__dirname, '../../web/loading.js'));
const sizes = { main: { 'game.js': 100, 'game.wasm': 800, 'game-mt.js': 100, 'game-mt.wasm': 900 }, launcher: { 'launcher/bg.webp': 100 }, boot: { rikn: 1000 } };
let t = [];
let l = L.create(sizes, (x) => t.push(x));
l.plan('game-mt', true);
assert.deepStrictEqual(t, ['downloading... 0.0%']);
l.got('game-mt.wasm', 550);
assert.strictEqual(t.at(-1), 'downloading... 50.0%');
l.got('game-mt.wasm', 427 * 1.1 - 1);  // less than before: nothing goes backwards
assert.strictEqual(t.length, 2);
l.got('game-mt.wasm', 900);
l.got('game-mt.js');
assert.strictEqual(t.at(-1), 'downloading... 90.9%');
l.got('launcher/bg.webp', 1e9);  // more than known counts as all of it
assert.strictEqual(t.at(-1), 'downloading... 99.9%');
// one decimal always, never rounded up to done
t = [];
l = L.create(sizes, (x) => t.push(x));
l.plan('game', true);
l.got('game.wasm', 799);
assert.strictEqual(t.at(-1), 'downloading... 79.9%');
for (const x of t) assert.match(x, /^downloading\.\.\. \d+\.\d%$/);
// the engine's list of a game's first files, after a pick: only those, never backwards
t = [];
l = L.create(sizes, (x) => t.push(x));
l.plan('game', true);
l.got('game.js'); l.got('game.wasm'); l.got('launcher/bg.webp');
assert.strictEqual(t.at(-1), 'downloading... 99.9%');
l = L.create(sizes, (x) => t.push(x));
t.length = 0;
l.boot('a/x.ann\t600\nb/y.ann\t400\n', true);
assert.deepStrictEqual(t, ['downloading... 0.0%']);
l.got('b/y.ann', 400);
assert.strictEqual(t.at(-1), 'downloading... 40.0%');
l.got('z/other.ann', 5000);  // not on the list
assert.strictEqual(t.at(-1), 'downloading... 40.0%');
l.got('a/x.ann', 600);
assert.strictEqual(t.at(-1), 'downloading... 99.9%');
// a start without a launcher: the wasm and its list together, the bar does not go back
t = [];
l = L.create(sizes, (x) => t.push(x));
l.plan('game', false);
l.got('game.wasm', 800);
const at = t.at(-1);
l.boot('a/x.ann\t9000\n');
assert.strictEqual(t.at(-1), at);
// nothing to go by: stays at 0
t = [];
l = L.create({}, (x) => t.push(x));
l.plan('game', true);
l.got('game.js');
assert.deepStrictEqual(t, ['downloading... 0.0%']);
// the corner's running count
let c = L.tally();
assert.strictEqual(c.text('x'), '');
c.need('a/b/one.ann', 100);
c.need('two.ogg', 300);
assert.strictEqual(c.text('a/b/one.ann'), '1/2 one.ann 0.0%');
c.got('a/b/one.ann', 50);
assert.strictEqual(c.text('a/b/one.ann'), '1/2 one.ann 12.5%');
c.got('a/b/one.ann', 100);
assert.strictEqual(c.text('two.ogg'), '2/2 two.ogg 25.0%');
// files joining: the count starts over with what is left and them, it rises again, never stuck high
c.need('three.ogg', 600);
assert.strictEqual(c.text('two.ogg'), '1/2 two.ogg 0.0%');
c.got('two.ogg', 300);
c.got('three.ogg', 600);
const end = c.text('three.ogg');
assert.strictEqual(end, '2/2 three.ogg 100.0%', 'a never past b');
// and the next batch from the start; what wasn't asked for does not count
c.need('four.ogg', 10);
c.got('other', 5);
assert.strictEqual(c.text('four.ogg'), '1/1 four.ogg 0.0%');
// a list that grows on the way: the text goes on from where it is with every byte, slower, never held
t = [];
l = L.create(sizes, (x) => t.push(x));
l.plan('game', true);
l.got('game.js'); l.got('game.wasm', 400);
assert.strictEqual(t.at(-1), 'downloading... 50.0%');
l.need('data/more.bin', 1000);
assert.strictEqual(t.at(-1), 'downloading... 50.0%');
l.got('data/more.bin', 500);
assert.strictEqual(t.at(-1), 'downloading... 66.6%');
l.got('data/more.bin', 1000); l.got('game.wasm'); l.got('launcher/bg.webp');
assert.strictEqual(t.at(-1), 'downloading... 99.9%');
// bytes that came before their file was listed count from the listing on
l = L.create(sizes, (x) => t.push(x));
t.length = 0;
l.got('a.bin', 300);
l.need('a.bin', 400); l.need('b.bin', 100);
assert.deepStrictEqual(t, ['downloading... 0.0%']);
l.got('a.bin', 400);
assert.strictEqual(t.at(-1), 'downloading... 50.0%');
// the other build after a guess: its files count no more
t = [];
l = L.create(sizes, (x) => t.push(x));
l.plan('game-mt', true);
l.got('game-mt.wasm', 450);
l.plan('game', true);
assert.deepStrictEqual(Object.keys(l.state().want).sort(), ['game.js', 'game.wasm', 'launcher/bg.webp']);
l.got('game.js'); l.got('game.wasm'); l.got('launcher/bg.webp');
assert.strictEqual(t.at(-1), 'downloading... 99.9%');
assert.ok(t.every((x, i) => !i || parseFloat(x.slice(15)) > parseFloat(t[i - 1].slice(15))), 'never backwards: ' + t);
// a game's start: its list is not whole until the picture, a share stays for what the engine still asks, and
// the text moves with those bytes too. the picture is 100.0
t = [];
l = L.create(sizes, (x) => t.push(x));
l.plan('game', false);
l.boot('a/w.ann\t100\n');
l.got('game.js'); l.got('game.wasm'); l.got('a/w.ann', 100);
assert.strictEqual(t.at(-1), 'downloading... 80.0%');
l.boot('a/x.ann\t900\n');
l.got('a/x.ann', 450);
const mid = parseFloat(t.at(-1).slice(15));
assert.ok(mid > 80 && mid < 99.9, 'moving on: ' + t.at(-1));
l.got('a/x.ann', 900);
assert.ok(parseFloat(t.at(-1).slice(15)) > mid && parseFloat(t.at(-1).slice(15)) < 99.9, t.at(-1));
l.done();
assert.strictEqual(t.at(-1), 'downloading... 100.0%');
l.got('late.bin', 5);
assert.strictEqual(t.at(-1), 'downloading... 100.0%');
// after a pick: the game's index and manifest are all it knows at first. whole, they are a tenth of the text
t = [];
l = L.create({}, (x) => t.push(x), true);
l.nudge();
l.need('ric/index.txt', 300); l.need('ric/manifest.txt', 100);
l.got('ric/index.txt', 300); l.got('ric/manifest.txt', 100);
assert.strictEqual(t.at(-1), 'downloading... 10.0%');
l.boot('a/x.ann\t3600\n');
l.got('a/x.ann', 1800);
assert.strictEqual(t.at(-1), 'downloading... 45.2%');
// a file cut at 300 of 400 comes from its start again: 700 in all, the text goes on with each byte of them
t = [];
l = L.create({}, (x) => t.push(x));
l.need('a.ogg', 400); l.need('b.ogg', 400);
l.got('a.ogg', 300);
assert.strictEqual(t.at(-1), 'downloading... 37.5%');
l.need('a.ogg', 700);
l.got('a.ogg', 500);
assert.strictEqual(t.at(-1), 'downloading... 53.1%');
l.got('a.ogg', 700); l.got('b.ogg', 400);
assert.strictEqual(t.at(-1), 'downloading... 99.9%');
console.log('loading_test ok');
