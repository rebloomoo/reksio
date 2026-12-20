// web/cachesize.js over fake caches: each data folder's files in a cache of its own, the indexes and what was
// cached before that in the first; the size record follows the puts and drops, a count sets it, a clearing drops
// the folder's cache and zeroes it, and without a record nothing is written until a count makes one
'use strict';
if (process.argv.includes('--help') || process.argv.includes('-h')) {
  console.log('usage: node tests/web/cachesize_test.js\nthe data caches and their size record (web/cachesize.js) over fake caches. ctest runs it as web_cachesize.');
  process.exit(0);
}
const assert = require('assert');

// name -> Map(url -> response); puts: the writes of each url
const all = new Map(), puts = [];
let failPut = null;
const key = (k) => new URL(k.url || k, 'http://h/').href;
global.caches = {
  open: async (name) => {
    if (!all.has(name)) all.set(name, new Map());
    const m = all.get(name);
    return {
      match: async (k) => (m.has(key(k)) ? m.get(key(k)).clone() : undefined),
      put: async (k, r) => { if (failPut && failPut.test(key(k))) throw new Error('quota'); puts.push(key(k)); m.set(key(k), r); },
      delete: async (k) => m.delete(key(k)),
      keys: async () => [...m.keys()].map((url) => ({ url })),
    };
  },
  keys: async () => [...all.keys()],
  delete: async (name) => all.delete(name),
};
const S = require('../../web/cachesize.js');
const file = (n, h) => new Response(new Uint8Array(n), { headers: h || {} });
const names = (name) => [...(all.get(name) || new Map()).keys()].map((u) => u.slice('http://h/'.length)).sort();

(async () => {
  // which cache a key lives in
  assert.strictEqual(S.folderOf('data/rikn/dane/x.img?h=1'), 'rikn');
  assert.strictEqual(S.folderOf({ url: 'http://h/data/shared/s.ogg?h=2' }), 'shared');
  for (const k of ['data/rikn/index.txt', 'data/rikn/manifest.txt', 'data/index.txt', 'data/a.ann?h=1', S.KEY, 'game.wasm']) assert.strictEqual(S.folderOf(k), '', k);
  // a file of the game that is called like an index is a file of the game
  assert.strictEqual(S.folderOf('data/rikn/dane/index.txt?h=3'), 'rikn');

  // no record: the puts go in, each into its folder's cache, nothing is recorded
  await S.put('data/rikn/a?h=1', file(100), 100);
  await S.flush();
  assert.deepStrictEqual(names(S.DATA + '-rikn'), ['data/rikn/a?h=1']);
  assert.strictEqual(await S.read(), null);
  assert.strictEqual(S.known(), null);
  // a count makes it, in the first cache; one that began before another write does not
  assert.strictEqual(await S.set('rikn', 100, -1), true);
  assert.deepStrictEqual(await S.read(), { seq: 0, dirs: { rikn: 100 } });
  assert.deepStrictEqual(names(S.DATA), [S.KEY]);
  assert.strictEqual(await S.set('rikn', 1, -1), false);
  assert.strictEqual(await S.set('rikn', 1, 5), false);
  assert.deepStrictEqual((await S.read()).dirs, { rikn: 100 });

  // puts and drops of one moment are one write of the record, a little later on their own
  const before = puts.length;
  await Promise.all([S.put('data/rikn/b?h=2', file(50), 50), S.put('data/shared/s?h=3', file(7), 7), S.put('data/rikwa/w?h=4', file(30), 30)]);
  assert.strictEqual(await S.drop('data/rikn/a?h=1', 100), true);
  // one that is not there takes nothing off
  assert.strictEqual(await S.drop('data/rikn/none?h=9', 999), false);
  assert.deepStrictEqual((await S.read()).dirs, { rikn: 100 }, 'not yet');
  // this page's own copy has them before the write. a folder the record does not have stays out: its changes
  // alone are not its size
  assert.deepStrictEqual(S.known(), { rikn: 50 });
  await new Promise((r) => setTimeout(r, S.FLUSH_MS + 100));
  assert.deepStrictEqual(await S.read(), { seq: 1, dirs: { rikn: 50 } });
  assert.strictEqual(puts.length - before, 4, 'three files and the record once');
  assert.deepStrictEqual((await S.folders()).sort(), ['rikn', 'rikwa', 'shared']);
  assert.deepStrictEqual((await S.keys()).map((r) => r.url.slice(9)).sort(), [S.KEY, 'data/rikn/b?h=2', 'data/rikwa/w?h=4', 'data/shared/s?h=3']);

  // a count that ran over that write is for doing again; one from the new record sets its folder, the others
  // as they were
  assert.strictEqual(await S.set('rikwa', 30, 0), false);
  assert.strictEqual(await S.set('rikwa', 30, 1), true);
  assert.strictEqual(await S.set('shared', 7, 2), true);
  assert.deepStrictEqual(await S.read(), { seq: 3, dirs: { rikn: 50, rikwa: 30, shared: 7 } });

  // files cached before the folders had caches: found in the first cache, dropped from there, and a clearing
  // takes those it is given with the folder's own cache; the index beside them stays
  const old = await caches.open(S.DATA);
  await old.put('data/rikn/old?h=5', file(9));
  await old.put('data/rikn/old2?h=6', file(9));
  await old.put('data/rikn/index.txt', file(3));
  assert.ok(await S.match('data/rikn/old?h=5'));
  assert.ok(await S.match('data/rikn/b?h=2'));
  assert.strictEqual(await S.match('data/rikn/none?h=9'), undefined);
  assert.strictEqual(await S.drop('data/rikn/old2?h=6', 0), true);
  assert.strictEqual(await S.clear('rikn', ['http://h/data/rikn/old?h=5']), true);
  assert.deepStrictEqual(names(S.DATA), [S.KEY, 'data/rikn/index.txt']);
  assert.strictEqual(all.has(S.DATA + '-rikn'), false, 'the whole cache gone');
  assert.deepStrictEqual(names(S.DATA + '-rikwa'), ['data/rikwa/w?h=4'], "another game's stays");
  assert.deepStrictEqual(names(S.DATA + '-shared'), ['data/shared/s?h=3'], 'what they share stays');
  assert.deepStrictEqual((await S.read()).dirs, { rikn: 0, shared: 7, rikwa: 30 });
  // none there: nothing dropped, the record as it was
  assert.strictEqual(await S.clear('riu', []), false);
  // never below nothing (a record that was wrong)
  await S.put('data/rikn/c?h=7', file(5), 5);
  await S.flush();
  await S.drop('data/rikn/c?h=7', 50);
  await S.flush();
  assert.strictEqual((await S.read()).dirs.rikn, 0);

  // a record that is no record counts as none
  await old.put(S.KEY, new Response('garbage'));
  assert.strictEqual(await S.read(), null);
  await old.put(S.KEY, new Response('{"dirs":7}'));
  assert.strictEqual(await S.read(), null);
  assert.strictEqual(await S.set('rikn', 3, -1), true);
  assert.deepStrictEqual(await S.read(), { seq: 0, dirs: { rikn: 3 } });

  // a failed put counts nothing and throws on
  failPut = /\/data\//;
  await assert.rejects(S.put('data/rikn/x?h=1', file(10), 10));
  await S.flush();
  assert.deepStrictEqual((await S.read()).dirs, { rikn: 3 });

  // the bytes of an entry by its headers: the worker's own, the bundle loader's length, never a packed answer's
  assert.strictEqual(await S.bytes(file(10, { 'X-Bytes': '10', 'Content-Length': '4', 'Content-Encoding': 'br' })), 10);
  assert.strictEqual(await S.bytes(file(10, { 'Content-Length': '10' })), 10);
  let read = 0;
  const packed = { headers: new Headers({ 'Content-Length': '4', 'Content-Encoding': 'gzip' }), blob: async () => { read++; return { size: 10 }; } };
  assert.strictEqual(await S.bytes(packed), 10);
  assert.strictEqual(await S.bytes({ headers: new Headers(), blob: packed.blob }), 10);
  assert.strictEqual(read, 2);
  console.log('cachesize ok');
})().catch((e) => { console.error(e); process.exit(1); });
