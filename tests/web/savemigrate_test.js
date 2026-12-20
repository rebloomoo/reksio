// rikn's saves from the store /save into /save-rikn: nothing lost, the old one goes only after a
// read back; a fake FS and a fake indexeddb
'use strict';
if (process.argv.includes('--help') || process.argv.includes('-h')) {
  console.log('usage: node tests/web/savemigrate_test.js\n\nweb/savemigrate.js with a fake FS and indexeddb. no flags, no environment variables.');
  process.exit(0);
}
const assert = require('assert');
const path = require('path');
const M = require(path.join(__dirname, '../../web/savemigrate.js'));

function world(oldFiles, newFiles, opts = {}) {
  const files = new Map(), dirs = new Set(['/']);
  const db = new Map();  // name -> Map(path -> contents)
  const put = (root, f) => { for (const [k, v] of Object.entries(f)) files.set(root + '/' + k, Uint8Array.from(v)); };
  const addDirs = (p) => { for (let d = path.dirname(p); d !== '/'; d = path.dirname(d)) dirs.add(d); };
  put('/save-rikn', newFiles);
  for (const k of files.keys()) addDirs(k);
  dirs.add('/save-rikn');
  if (oldFiles) db.set('/save', new Map(Object.entries(oldFiles).map(([k, v]) => ['/save/' + k, Uint8Array.from(v)])));
  db.set('/save-rikn', new Map());
  const FS = {
    mkdir: (d) => dirs.add(d), rmdir: (d) => dirs.delete(d), mkdirTree: (d) => { dirs.add(d); addDirs(d + '/x'); }, unmount: (d) => { for (const k of [...files.keys()]) if (k.startsWith(d + '/')) files.delete(k); },
    mount: () => {},
    syncfs: (populate, cb) => {
      if (populate) { for (const [k, v] of db.get('/save') || []) { files.set(k, v); addDirs(k); } }
      else if (!opts.storeFails) for (const [k, v] of files) if (k.startsWith('/save-rikn/')) db.get('/save-rikn').set(k, opts.corrupt ? Uint8Array.of(0) : v);
      cb(opts.storeFails && !populate ? new Error('full') : null);
    },
    readdir: (d) => {
      const out = new Set();
      for (const k of [...files.keys(), ...dirs]) if (k.startsWith(d + '/')) out.add(k.slice(d.length + 1).split('/')[0]);
      return [...out];
    },
    stat: (p) => ({ mode: files.has(p) ? 1 : 2 }), isDir: (m) => m === 2,
    readFile: (p) => { if (!files.has(p)) throw new Error('no file'); return files.get(p); },
    writeFile: (p, d) => files.set(p, d),
  };
  const idb = {
    databases: async () => [...db.keys()].map((name) => ({ name })),
    deleteDatabase: (n) => db.delete(n),
    open: (n) => {
      const r = {};
      setTimeout(() => {
        r.result = { close() {}, transaction: () => ({ objectStore: () => ({ get: (k) => {
          const q = {};
          setTimeout(() => { q.result = db.get(n).has(k) ? { contents: db.get(n).get(k) } : undefined; q.onsuccess(); });
          return q;
        } }) }) };
        r.onsuccess();
      });
      return r;
    },
  };
  return { FS, idb, db, files };
}
const run = (w) => new Promise((res) => M.run(w.FS, {}, '/save', '/save-rikn', res, w.idb));

(async () => {
  // moved
  let w = world({ 'common/save/slot1.dta': [1, 2], 'a.ini': [3] }, {});
  let r = await run(w);
  assert.match(r, /2 copied.*\/save deleted/);
  assert.deepEqual([...w.db.get('/save-rikn').get('/save-rikn/common/save/slot1.dta')], [1, 2]);
  assert.ok(!w.db.has('/save'));
  // again: nothing to do
  assert.equal(await run(w), '');
  // no old store at all
  w = world(null, {});
  assert.equal(await run(w), '');
  // a different file already there: the new one stays, and so does the old store
  w = world({ 's.dta': [1], 't.dta': [2] }, { 's.dta': [9] });
  r = await run(w);
  assert.match(r, /kept/);
  assert.ok(w.db.has('/save'));
  assert.deepEqual([...w.files.get('/save-rikn/s.dta')], [9]);
  assert.deepEqual([...w.files.get('/save-rikn/t.dta')], [2]);
  // storing fails: the old store stays
  w = world({ 's.dta': [1] }, {}, { storeFails: true });
  r = await run(w);
  assert.match(r, /kept/);
  assert.ok(w.db.has('/save'));
  // the read back disagrees: the old store stays
  w = world({ 's.dta': [1] }, {}, { corrupt: true });
  r = await run(w);
  assert.match(r, /not stored right.*kept/);
  assert.ok(w.db.has('/save'));
  console.log('savemigrate_test ok');
})().catch((e) => { console.error(e); process.exit(1); });
