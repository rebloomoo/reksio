// rikn's saves lived in the indexeddb store /save, now it is /save-rikn. run with the new folder
// mounted and restored: the old store is mounted beside it, every file copied where the new one has
// none, the new store written and read back from its database, and only when all files came back
// the same is the old database deleted. anything else leaves it for next time
// (also runs under node, tests/web/savemigrate_test.js)
(function (root) {
  'use strict';
  function files(FS, dir, prefix, out) {
    FS.readdir(dir).forEach(function (n) {
      if (n === '.' || n === '..') return;
      var p = dir + '/' + n, st = FS.stat(p);
      if (FS.isDir(st.mode)) files(FS, p, prefix + n + '/', out);
      else out.push(prefix + n);
    });
    return out;
  }
  function same(a, b) {
    if (a.length !== b.length) return false;
    for (var i = 0; i < a.length; i++) if (a[i] !== b[i]) return false;
    return true;
  }
  // done(text): what happened, '' when there was nothing to do
  function run(FS, IDBFS, oldDir, newDir, done, idb) {
    idb = idb || (typeof indexedDB !== 'undefined' ? indexedDB : null);
    function has(cb) {
      if (!idb || !idb.databases) return cb(true);
      idb.databases().then(function (l) { cb(l.some(function (d) { return d.name === oldDir; })); }, function () { cb(true); });
    }
    has(function (there) {
      if (!there) return done('');
      var mounted = [];
      function finish(text) {
        mounted.forEach(function (d) { try { FS.unmount(d); FS.rmdir(d); } catch (e) {} });
        done(text);
      }
      try {
        FS.mkdir(oldDir);
        FS.mount(IDBFS, {}, oldDir);
        mounted.push(oldDir);
      } catch (e) { return finish('cannot open ' + oldDir + ': ' + e); }
      FS.syncfs(true, function (err) {
        if (err) return finish(oldDir + ' not readable, kept: ' + err);
        var list = files(FS, oldDir, '', []), copied = 0, differ = 0;
        list.forEach(function (f) {
          var to = newDir + '/' + f, have = null;
          try { have = FS.readFile(to); } catch (e) {}
          var data = FS.readFile(oldDir + '/' + f);
          if (have) { if (!same(have, data)) differ++; return; }
          var d = to.slice(0, to.lastIndexOf('/'));
          if (d !== newDir) FS.mkdirTree(d);
          FS.writeFile(to, data);
          copied++;
        });
        FS.syncfs(false, function (err2) {
          if (err2) return finish('could not store the copies, ' + oldDir + ' kept: ' + err2);
          var text = oldDir + ' -> ' + newDir + ': ' + list.length + ' files, ' + copied + ' copied, ' + differ + ' already there and different';
          if (differ) return finish(text + ', ' + oldDir + ' kept');
          // what the new database really holds now, each file against the old
          stored(idb, newDir, list.map(function (f) { return newDir + '/' + f; }), function (got) {
            var bad = 0;
            list.forEach(function (f, i) { if (!got || !got[i] || !same(got[i], FS.readFile(oldDir + '/' + f))) bad++; });
            if (bad) return finish(text + ', ' + bad + ' not stored right, ' + oldDir + ' kept');
            mounted.forEach(function (d) { try { FS.unmount(d); FS.rmdir(d); } catch (e) {} });
            mounted = [];
            // idbfs keeps its connection open, which would block the delete
            if (IDBFS.dbs && IDBFS.dbs[oldDir]) {
              IDBFS.dbs[oldDir].close();
              delete IDBFS.dbs[oldDir];
            }
            if (idb && idb.deleteDatabase) idb.deleteDatabase(oldDir);
            done(text + ', ' + oldDir + ' deleted');
          });
        });
      });
    });
  }
  // the files' bytes as idbfs keeps them (store FILE_DATA, by path); null when it cannot be read
  function stored(idb, db, keys, cb) {
    var r;
    try { r = idb.open(db); } catch (e) { return cb(null); }
    r.onerror = function () { cb(null); };
    r.onsuccess = function () {
      var d = r.result, out = [], left = keys.length;
      if (!left) { d.close(); return cb(out); }
      try {
        var st = d.transaction(['FILE_DATA'], 'readonly').objectStore('FILE_DATA');
        keys.forEach(function (k, i) {
          var q = st.get(k);
          q.onerror = function () { if (!--left) { d.close(); cb(out); } };
          q.onsuccess = function () {
            out[i] = q.result && q.result.contents;
            if (!--left) { d.close(); cb(out); }
          };
        });
      } catch (e) { d.close(); cb(null); }
    };
  }
  var api = { run: run };
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  else root.BloomooSaveMigrate = api;
})(typeof self !== 'undefined' ? self : this);
