// the game data's caches, the page's (bundle.js, tilemenu.js) and the service worker's (sw.js) way to them.
// the files of each data folder (data/rikn/..., data/shared/...) are in a cache of that folder's own, so a game's
// data is cleared by dropping one cache, however many files it has; the indexes, the manifests and the size
// record stay in the first one (DATA), where files cached before the folders had their own are still found.
// the size record (cache-sizes: the bytes of each folder): how much there is without walking the caches. every
// writer keeps it as it puts and drops files, a game's menu in the launcher shows its folder's and sets it right
// from a count each time it opens. the record goes with the cache when the browser clears it; a folder it does
// not have is counted once.
// also runs under node (tests/web/cachesize_test.js)
(function (root) {
  'use strict';
  var DATA = 'data-files-2';
  var KEY = 'cache-sizes', LOCK = 'bloomoo-cache-sizes', DIRTY = 'bloomoo-cache-dirty', FLUSH_MS = 250;
  var locks = root.navigator && root.navigator.locks;
  // the page's folder, the worker's too ("/" or "/games/")
  var base = new URL('.', root.location ? root.location.href : 'http://h/');
  function storage() { return root.caches || caches; }

  // the folder whose cache holds a key (a url or a request: "data/rikn/x.bin" of the page's folder is rikn's), ""
  // for DATA itself: a game's index and manifest (the worker's offline start reads them there, a clearing leaves
  // them), the size record, what is no game data
  function folderOf(key) {
    var u;
    try { u = new URL(key.url || key, base); } catch (e) { return ''; }
    if (u.origin !== base.origin || u.pathname.indexOf(base.pathname) !== 0) return '';
    var p = decodeURIComponent(u.pathname.slice(base.pathname.length)), parts = p.split('/');
    return parts[0] !== 'data' || parts.length < 3 || /^data\/[^/]+\/(?:index|manifest)\.txt$/.test(p) ? '' : parts[1];
  }
  // a cache stays open for a second (a scene's files are asked for hundreds at once: an open each was 0.07 ms a
  // file), not longer: one dropped by a clearing in another tab is not written into after that
  var opened = {};
  function nameOf(folder) { return folder ? DATA + '-' + folder : DATA; }
  function cacheOf(folder) {
    var name = nameOf(folder);
    if (!opened[name]) {
      opened[name] = storage().open(name);
      setTimeout(function () { delete opened[name]; }, 1000);
    }
    return opened[name];
  }
  function has(key, o) { return function (c) { return c.match(key, o); }; }
  function gone(key) { return function (c) { return c.delete(key); }; }
  function match(key, o) {
    var f = folderOf(key);
    return cacheOf(f).then(has(key, o)).then(function (r) { return r || !f ? r : cacheOf('').then(has(key, o)); });
  }
  function store(key, res) { return cacheOf(folderOf(key)).then(function (c) { return c.put(key, res); }); }
  function remove(key) {
    var f = folderOf(key), old = cacheOf('').then(gone(key));
    return f ? Promise.all([cacheOf(f).then(gone(key)), old]).then(function (was) { return was[0] || was[1]; }) : old;
  }
  // the folders that have a cache
  function folders() {
    return storage().keys().then(function (ks) {
      return ks.filter(function (k) { return k.indexOf(DATA + '-') === 0; }).map(function (k) { return k.slice(DATA.length + 1); });
    });
  }
  // every request of a folder's cache ("": DATA's); of all of them without one, less those of a cache the browser
  // cannot list (chrome gives up on some ten thousand entries: "Operation too large")
  function keys(folder) {
    if (folder !== undefined) return cacheOf(folder).then(function (c) { return c.keys(); });
    return folders().then(function (fs) {
      return Promise.all(fs.concat('').map(function (f) { return keys(f).catch(function () { return []; }); }));
    }).then(function (ks) { return [].concat.apply([], ks); });
  }

  // one writer of the record at a time, over every tab and the worker; a browser without locks goes without
  function locked(f) {
    return locks ? locks.request(LOCK, f) : Promise.resolve().then(f);
  }
  // a folder's bytes after a change; one the record does not have stays out (not counted yet: its changes alone
  // are not its size)
  function grow(dirs, d) {
    Object.keys(d).forEach(function (k) { if (k in dirs) dirs[k] = Math.max(0, dirs[k] + d[k]); });
  }
  // what this page or worker changed and has not written yet, by folder; written at most every FLUSH_MS (a load
  // brings hundreds of files a second)
  var delta = {}, timer = null, held = null;
  // the record's folders as this page or worker last read or wrote them, its own changes since on top: there
  // without a wait (null: not read yet, or none)
  var known = null;
  // {seq, dirs: {folder: bytes}} or null. seq: one up at every write
  function read() {
    return match(KEY).then(function (r) { return r ? r.json() : null; }).then(function (rec) {
      return rec && rec.dirs && typeof rec.dirs === 'object' && rec.seq >= 0 ? rec : null;
    }, function () { return null; }).then(function (rec) {
      known = rec && Object.assign({}, rec.dirs);
      if (known) grow(known, delta);
      return rec;
    });
  }
  function write(rec) {
    known = rec.dirs;
    return store(KEY, new Response(JSON.stringify(rec), { headers: { 'Content-Type': 'application/json' } }));
  }

  // from a writer's first change until it is in the record a shared lock says so: a count that ends meanwhile
  // would take the file for counted and the record would get it twice (settled, below)
  function hold() {
    if (held || !locks) return;
    var done, p = new Promise(function (r) { done = r; });
    held = done;
    locks.request(DIRTY, { mode: 'shared' }, function () { return p; }).catch(function () {});
  }
  function flush() {
    clearTimeout(timer);
    timer = null;
    var d = delta, done = held;
    delta = {};
    held = null;
    return locked(function () {
      return read().then(function (rec) {
        // no record: nothing to keep right, the next count makes it
        if (!rec || !Object.keys(d).length) return;
        grow(rec.dirs, d);
        rec.seq++;
        return write(rec);
      });
    }).catch(function () {}).then(function () { if (done) done(); });
  }
  function change(key, n) {
    var k = folderOf(key), d = {};
    d[k] = n;
    if (n && k) delta[k] = (delta[k] || 0) + n;
    if (n && known) grow(known, d);
    if (!timer) timer = setTimeout(flush, FLUSH_MS);
  }
  // a data file of n bytes into its cache, counted once it is there
  function put(key, res, n) {
    hold();
    return store(key, res).then(function () { change(key, n); }, function (e) {
      change(key, 0);
      throw e;
    });
  }
  // a data file out of its cache, n bytes less when it was there
  function drop(key, n) {
    hold();
    return remove(key).then(function (was) {
      change(key, was ? -n : 0);
      return was;
    }, function (e) {
      change(key, 0);
      throw e;
    });
  }
  // the bytes of a cached answer without reading them: what its writer said (bundle.js's Content-Length, the
  // worker's X-Bytes), else its blob's size (an entry of before the record, or one unpacked on its way in)
  function bytes(r) {
    var x = r.headers.get('x-bytes'), n = x !== null ? x : r.headers.get('content-encoding') ? null : r.headers.get('content-length');
    return n !== null && /^\d+$/.test(n) ? Promise.resolve(+n) : r.blob().then(function (b) { return b.size; });
  }
  // true when no writer anywhere holds a change it has not written
  function settled() {
    if (!locks || !locks.query) return Promise.resolve(true);
    return locks.query().then(function (q) {
      var named = function (l) { return l.name === DIRTY; };
      return !q.held.some(named) && !q.pending.some(named);
    }, function () { return true; });
  }
  // a count's result, a folder's bytes, into the record, unless the record was written since the count began
  // (since: its seq then, -1 none) or a writer still holds a change: false then, and the count is for doing again
  function set(folder, n, since) {
    return settled().then(function (ok) {
      return ok && locked(function () {
        return read().then(function (rec) {
          if ((rec ? rec.seq : -1) !== since) return false;
          rec = { seq: since + 1, dirs: rec ? rec.dirs : {} };
          rec.dirs[folder] = n;
          return write(rec).then(function () { return true; });
        });
      });
    });
  }
  // a folder's data gone in one call, the record at nothing for it. what DATA still has of it (olds: those keys,
  // of before the folders had caches of their own) goes one by one. true when there was a cache
  function clear(folder, olds) {
    return Promise.all([storage().delete(nameOf(folder))].concat(olds.map(function (k) { return cacheOf('').then(gone(k)); }))).then(function (was) {
      // the dropped one is not this page's open cache any more
      delete opened[nameOf(folder)];
      return flush().then(function () {
        return locked(function () {
          return read().then(function (rec) {
            if (!rec) return;
            rec.dirs[folder] = 0;
            rec.seq++;
            return write(rec);
          });
        });
      }).catch(function () {}).then(function () { return was[0]; });
    });
  }

  var api = { DATA: DATA, KEY: KEY, FLUSH_MS: FLUSH_MS, folderOf: folderOf, cache: cacheOf, match: match, folders: folders, keys: keys,
    put: put, drop: drop, clear: clear, bytes: bytes, read: read, set: set, flush: flush,
    known: function () { return known; } };
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  else root.BloomooCacheSize = api;
})(typeof self !== 'undefined' ? self : this);
