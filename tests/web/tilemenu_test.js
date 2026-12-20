// web/tilemenu.js under node: the short messages (which cache a file is in: cachesize_test.js)
'use strict';
if (process.argv.includes('--help') || process.argv.includes('-h')) {
  console.log('usage: node tests/web/tilemenu_test.js\nthe launcher menu\'s short messages (web/tilemenu.js). ctest runs it as web_tilemenu.');
  process.exit(0);
}
const assert = require('assert');
const t = require('../../web/tilemenu.js');

assert.strictEqual(t.short('that is a save of another game.'), 'save of another game');
assert.strictEqual(t.short('that is a state: hold "Load state" to load it.'), 'a state, not a save');
assert.strictEqual(t.short('That file is too big to be a save.'), 'too big for a save');
assert.strictEqual(t.short('bad zip'), 'not a save');
// a disc's own store by its idbfs name, and the record of them
assert.deepEqual(t.discOfStore('/save-rikwa-disc-45f53c61-3d4ab6e9b1528f6a'), { id: 'rikwa', tag: '45f53c61-3d4ab6e9b1528f6a' });
assert.strictEqual(t.discOfStore('/save-rikwa'), null);
assert.strictEqual(t.discOfStore('/save-rikwa-disc-'), null);
assert.strictEqual(t.discOfStore('bloomoo-states-rikwa-disc-45f53c61-0'), null);
assert.deepEqual(t.withDiscStore({}, 'rikwa', 'b'), { rikwa: ['b'] });
assert.deepEqual(t.withDiscStore({ rikwa: ['b'], riu: ['x'] }, 'rikwa', 'a'), { rikwa: ['a', 'b'], riu: ['x'] }, 'sorted');
assert.deepEqual(t.withDiscStore({ rikwa: ['a'] }, 'rikwa', 'a'), { rikwa: ['a'] }, 'nothing twice');
assert.deepEqual(t.withDiscStore(null, 'riu', 'a'), { riu: ['a'] });
console.log('tilemenu ok');
