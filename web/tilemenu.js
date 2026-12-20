// the launcher's menu of a game, the page's half: the engine draws it in the picture (src/platform/tilemenu.cpp)
// and asks here for what only the page has. that game's saves are read from their store (an idbfs mount of the
// launcher's own, gone again when the menu closes), the save box's ways (web/saves.js) download and load them,
// and its downloaded data in the service worker's cache (sw.js, bundle.js: data/<path>?h=<hash>) is counted and
// cleared (web/cachesize.js has the caches). the saves are never part of the cache and no clearing touches them.
// the short messages also run under node (tests/web/tilemenu_test.js)
(function (root) {
  'use strict';
  // the data caches and their size record: cachesize.js
  var Size = root.BloomooCacheSize || (typeof require !== 'undefined' ? require('./cachesize.js') : null);
  // a message of the save box's, short enough for the row's value
  function short(msg) {
    msg = String(msg || '');
    // the same words as the desktop's (savezip.cpp shortWhy)
    if (/not an all-data save/.test(msg)) return 'not an all-data save';
    if (/is an all-data save/.test(msg)) return 'an all-data save';
    if (/another game|does not have/.test(msg)) return 'save of another game';
    if (/no saves of this game/.test(msg)) return 'no saves of this game';
    if (/newer version/.test(msg)) return 'made by a newer version';
    if (/state/.test(msg)) return 'a state, not a save';
    if (/too big/.test(msg)) return 'too big for a save';
    if (/could not write/.test(msg)) return 'could not write it';
    if (/did not store/.test(msg)) return 'not stored, try again';
    if (/could not read/.test(msg)) return 'could not read it';
    if (/data zip/.test(msg)) return 'not a data zip';
    return 'not a save';
  }

  // a disc's own save store (app_main.cpp webDiscSaves): idbfs's database is named by its mount,
  // "/save-<game>-disc-<tag>". {id, tag} of such a name, null for any other
  function discOfStore(name) {
    var m = /^\/save-([a-z0-9]+)-disc-([0-9a-f]+(?:-[0-9a-f]+)*)$/.exec(String(name || ''));
    return m ? { id: m[1], tag: m[2] } : null;
  }
  // the record of them (localStorage bloomooDiscStores, {game: [tags]}) with one more, sorted, nothing twice
  function withDiscStore(rec, id, tag) {
    var out = {};
    Object.keys(rec || {}).forEach(function (k) { if (Array.isArray(rec[k])) out[k] = rec[k].slice(); });
    var l = out[id] || (out[id] = []);
    if (l.indexOf(tag) < 0) l.push(tag);
    l.sort();
    return out;
  }

  var api = { short: short, discOfStore: discOfStore, withDiscStore: withDiscStore };
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  if (typeof document === 'undefined' || typeof Module === 'undefined') return;
  root.BloomooTileMenu = api;

  // the size record read as the page starts, so a menu has it at once
  if (self.caches) Size.read();

  // the disc stores this browser has: the record, and the databases themselves where the browser lists them
  var DISC_KEY = 'bloomooDiscStores';
  function discRecord() {
    try { return JSON.parse(localStorage.getItem(DISC_KEY) || '{}') || {}; } catch (e) { return {}; }
  }
  function addDiscStore(id, tag) {
    var r = withDiscStore(discRecord(), id, tag);
    try { localStorage.setItem(DISC_KEY, JSON.stringify(r)); } catch (e) {}
  }
  api.addDiscStore = addDiscStore;
  if (self.indexedDB && indexedDB.databases) indexedDB.databases().then(function (list) {
    (list || []).forEach(function (d) { var x = discOfStore(d.name); if (x) addDiscStore(x.id, x.tag); });
  }).catch(function () {});
  // the engine's list of a game's disc stores (tilemenu.cpp discSaveTags): a tag a line
  Module.discStores = function (id) { return (discRecord()[id] || []).join('\n'); };
  // a store's files counted in its database, nothing mounted (the menu's own store stays the one mounted): -1 when
  // it does not read
  function storeFiles(name) {
    return new Promise(function (resolve) {
      var rq;
      try { rq = indexedDB.open(name); } catch (e) { return resolve(-1); }
      // not there: made by this open, gone again
      rq.onupgradeneeded = function () { try { rq.transaction.abort(); } catch (e) {} };
      rq.onerror = function () { resolve(0); };
      rq.onsuccess = function () {
        var db = rq.result, n = 0;
        try {
          var c = db.transaction('FILE_DATA', 'readonly').objectStore('FILE_DATA').openCursor();
          c.onsuccess = function () {
            var at = c.result;
            if (!at) { db.close(); return resolve(n); }
            if (at.value && at.value.contents !== undefined) n++;
            at.continue();
          };
          c.onerror = function () { db.close(); resolve(-1); };
        } catch (e) { db.close(); resolve(0); }
      };
    });
  }
  // the menu up: {id, save, dir, files, bytes, newest, cacheGame, cacheAll, counting, pending, busy, seq, row, text,
  // prepared, gestureAt}
  // reading: the settings' rows going over every game's store (a mount of theirs stays until they are done)
  var cur = null, mounted = '', input = null, writing = 0, reading = 0;

  function savesApi() {
    if (self.BloomooSaves && BloomooSaves.page) return Promise.resolve(BloomooSaves.page);
    return new Promise(function (resolve, reject) {
      var t0 = Date.now();
      if (!self.tileSavesScript) self.tileSavesScript = BloomooNet.run('saves.js', busted('saves.js'));
      (function wait() {
        if (self.BloomooSaves && BloomooSaves.page) return resolve(BloomooSaves.page);
        if (Date.now() - t0 > 20000) return reject(new Error('saves.js did not come'));
        setTimeout(wait, 20);
      })();
    });
  }
  function mount(dir) {
    return new Promise(function (resolve, reject) {
      if (typeof FS === 'undefined' || !self.IDBFS) return reject(new Error('no store'));
      if (mounted && mounted !== dir) unmountNow();
      if (mounted !== dir) {
        try { FS.mkdir(dir); } catch (e) {}
        FS.mount(IDBFS, {}, dir);
        mounted = dir;
      }
      FS.syncfs(true, function (err) { err ? reject(err) : resolve(); });
    });
  }
  function unmountNow() {
    if (!mounted) return;
    try { FS.unmount(mounted); } catch (e) {}
    mounted = '';
  }
  // the store's pushes done first (savequeue.js): a mount going under one would lose it
  function unmount() {
    if (!mounted || (cur && cur.save === mounted)) return;
    if (Module.savePushing || Module.savePending || writing || reading) return setTimeout(unmount, 20);
    unmountNow();
  }
  function status(row, text, at) {
    at = at || cur;
    if (!at) return;
    at.seq++;
    at.row = row;
    at.text = text;
  }
  function readSaves(page, at) {
    var files = page.files(at.save);
    at.files = files.length;
    at.bytes = files.reduce(function (n, f) { return n + f.data.length; }, 0);
    at.newest = files.reduce(function (n, f) { return Math.max(n, Math.floor(+f.date / 1000) || 0); }, 0);
    // the zip is made now, so the press can hand it over inside its gesture (ios's share sheet)
    at.prepared = null;
    return page.pack(at.save, at.id, new Date()).then(function (p) { at.prepared = p; });
  }
  // the row's sizes from the record's bytes of each data folder; false when it has none for this game's
  function show(at, dirs) {
    if (!dirs || !(at.dir in dirs)) return false;
    at.cacheGame = dirs[at.dir];
    at.cacheAll = Object.keys(dirs).reduce(function (n, k) { return n + dirs[k]; }, 0);
    at.counting = false;
    return true;
  }
  // the menu can be closed (a game started) before a clear's count comes back: then nothing to count for
  function countCache() {
    var at = cur;
    if (!at) return Promise.resolve();
    if (!self.caches) {
      at.cacheGame = at.cacheAll = -2;
      at.counting = false;
      return Promise.resolve();
    }
    // this count's number: a clear (or a later count) makes it stale, and a stale count changes nothing any more
    var gen = at.countGen = (at.countGen || 0) + 1, live = function () { return at.countGen === gen; };
    at.cacheGame = at.cacheAll = -1;
    at.counting = true;
    // the size this page already has shows with the menu's first frame
    show(at, Size.known());
    // what this page itself still has to write into the size record first
    return Size.flush().then(function () { return count(at, live, 0); }).catch(function () {
      if (!live()) return;
      at.cacheGame = at.cacheAll = -2;
      at.counting = false;
    });
  }
  function dataUrls(reqs) { return reqs.map(function (r) { return r.url; }).filter(Size.folderOf); }
  // every data file the games' cached indexes name
  function indexed() {
    return Size.cache('').then(function (c) {
      return Promise.all(GAMES.map(function (g) {
        return c.match('data/' + g.dir + '/index.txt', { ignoreSearch: true }).then(function (r) { return r ? r.text() : ''; });
      }));
    }).then(function (texts) {
      var seen = {};
      texts.join('\n').split('\n').forEach(function (l) {
        var f = l.split('\t');
        if (f.length >= 4) seen[new URL('data/' + f[1] + '?h=' + f[3], location.href).href] = 1;
      });
      return Object.keys(seen);
    });
  }
  // a cache's data files as [{c: the cache, u: a url}]: its keys, or `other`'s where the browser cannot list them
  function filesOf(folder, other) {
    return Size.cache(folder).then(function (c) {
      return c.keys().then(dataUrls, other).then(function (us) { return us.map(function (u) { return { c: c, u: u }; }); });
    });
  }
  // what DATA itself still has, of before each folder had a cache of its own. beyond some ten thousand entries
  // chrome cannot list a cache ("Operation too large"): then every file the indexes name is tried
  function oldFiles() { return filesOf('', indexed); }
  // the record's size at once, then the game's files counted behind it: the record set right (a writer that died
  // with its changes, a file put twice), or made where it had none. only then is the count itself seen, growing
  function count(at, live, tries) {
    return Size.read().then(function (rec) {
      if (!live()) return;
      show(at, rec && rec.dirs);
      return Size.folders().then(function (fs) {
        return Promise.all([fs.indexOf(at.dir) < 0 ? [] : filesOf(at.dir), oldFiles()]);
      }).then(function (lists) {
        var all = lists[0].concat(lists[1].filter(function (e) { return Size.folderOf(e.u) === at.dir; })), sum = 0, i = 0, shown = 0;
        // a few at a time, no file's bytes read (Size.bytes). the running total goes to the row about every 150 ms,
        // so a long count is seen growing
        function next() {
          if (i >= all.length || !live()) return null;
          var e = all[i++];
          return e.c.match(e.u).then(function (r) { return r ? Size.bytes(r) : 0; }).then(function (n) {
            sum += n;
            var now = performance.now();
            if (live() && at.counting && now - shown >= 150) {
              shown = now;
              at.cacheGame = at.cacheAll = sum;
            }
          }, function () {}).then(next);
        }
        var lanes = [];
        for (var k = 0; k < 16; k++) lanes.push(Promise.resolve().then(next));
        return Promise.all(lanes).then(function () {
          return live() && Size.set(at.dir, sum, rec ? rec.seq : -1);
        }).then(function (set) {
          if (!live()) return;
          var dirs = Object.assign({}, Size.known());
          dirs[at.dir] = sum;
          show(at, dirs);
          // a writer was at the caches meanwhile (a game in another tab): counted again, a few times
          if (!set && tries < 3) return new Promise(function (r) { setTimeout(r, 2 * Size.FLUSH_MS); }).then(function () { return live() && count(at, live, tries + 1); });
        });
      });
    });
  }
  // this game's data, or every game's and what they share. an index and a manifest stay (the worker's offline
  // start needs them, and they are small)
  function clear(which) {
    var at = cur;
    if (!self.caches || at.busy) return;
    at.busy = true;
    // said at the press; "cleared" only once the files are gone
    status(which, 'clearing...', at);
    // a count still running is stale from here: its sizes are of what is going now
    at.countGen = (at.countGen || 0) + 1;
    // a folder's own cache goes in one call, DATA's old files of it one by one
    Promise.all([oldFiles(), which === 'clearAll' ? Size.folders() : [at.dir]]).then(function (got) {
      var olds = got[0].map(function (e) { return e.u; }), of = function (d) { return function (u) { return Size.folderOf(u) === d; }; };
      if (which !== 'clearAll') olds = olds.filter(of(at.dir));
      var dirs = got[1].concat(olds.map(Size.folderOf)).filter(function (d, i, l) { return l.indexOf(d) === i; });
      return Promise.all(dirs.map(function (d) { return Size.clear(d, olds.filter(of(d))); })).then(function (was) {
        return olds.length || was.some(Boolean);
      });
    }).then(function (any) {
      at.busy = false;
      status(which, any ? 'cleared' : 'nothing to clear', at);
      return countCache();
    }, function () {
      at.busy = false;
      status(which, 'could not clear', at);
    });
  }
  function exportSave() {
    if (!cur.prepared) return status('export', cur.files ? 'still packing' : 'no saves');
    BloomooSaves.page.handOver(cur.prepared, function (t) {
      if (/^Saved/.test(t)) status('export', 'downloaded');
      else if (/^Shared/.test(t)) status('export', 'shared');
    });
  }
  function pick() {
    if (!input) {
      input = document.createElement('input');
      input.type = 'file';
      input.accept = '.zip,application/zip';
      input.style.display = 'none';
      document.documentElement.appendChild(input);
    }
    var at = cur;
    input.value = '';
    input.onchange = function () {
      var f = input.files && input.files[0];
      if (!f || at !== cur) return;
      // the drop's own pane asks (src/platform/gamepicker.cpp, its "load save" of this game)
      if (f.size > (160 << 20)) return status('import', 'too big for a save', at);
      at.busy = true;
      f.arrayBuffer().then(function (b) {
        at.busy = false;
        if (Module.zipDropped) Module.zipDropped(new Uint8Array(b), { forGame: at.id });
      }, function () {
        at.busy = false;
        status('import', 'could not read it', at);
      });
    };
    input.click();
  }
  function replace() {
    var at = cur, p = at.pending;
    if (!p || at.busy) return;
    at.busy = true;
    at.pending = null;
    writing++;
    savesApi().then(function (page) {
      return page.replace(at.save, p.files).then(function () {
        // its state slots from the zip (a zip of before: they stay)
        if (p.states && p.states.has) return page.states.write(at.id, p.states.files);
      }).then(function () { return readSaves(page, at); });
    }).then(function () {
      // the zip's play time of the game; the engine reads the settings again (settingsSeq)
      if (p.play) {
        try { localStorage.setItem('bloomooSettings', JSON.stringify(BloomooSaves.withPlay(pageSettings(), at.id, p.play))); } catch (e) {}
        at.settingsSeq = (at.settingsSeq || 0) + 1;
      }
      writing--;
      at.busy = false;
      status('import', 'loaded ' + p.files.length + (p.files.length === 1 ? ' file' : ' files'), at);
    }, function (e) {
      writing--;
      at.busy = false;
      status('import', short(e && e.message), at);
    });
  }
  // a press the page saw inside its own gesture (index.html, the click on the row): a download or a file picker
  // only a gesture may start. the engine's own press of the same row comes a frame later and is passed over
  var GESTURE_MS = 1500;
  // (shift: the press held it, "play tas recording..."'s movie then plays in enhanced mode)
  function gesture(op, shift) {
    // a touch's own mouse events after it are the same press
    if (!cur || cur.busy || performance.now() - (cur.gestureAt[op] || -1e9) < 800) return;
    cur.gestureAt[op] = performance.now();
    if (op === 'export') exportSave();
    else if (op === 'import' && !cur.pending) pick();
    else if (op === 'tasPlay' && Module.tasPick) Module.tasPick(null, cur.id, !!shift);
  }

  Module.tileMenu = {
    open: function (g) {
      cur = { id: g.id, save: g.save, dir: g.dir, files: -1, bytes: 0, newest: 0, cacheGame: -1, cacheAll: -1, counting: true, pending: null, busy: false,
              seq: 0, row: '', text: '', prepared: null, gestureAt: {}, discs: {} };
      var at = cur;
      // its discs' own stores, a row each (tilemenu.cpp): their files
      (discRecord()[g.id] || []).forEach(function (tag) {
        at.discs[tag] = -1;
        storeFiles(g.save + '-disc-' + tag).then(function (n) { at.discs[tag] = n; });
      });
      savesApi().then(function (page) {
        return mount(at.save).then(function () { if (at === cur) return readSaves(page, at); });
      }).catch(function (e) {
        console.warn('tile menu: saves', e);
        if (at === cur) at.files = -2;
      });
      countCache();
    },
    // the lines the engine reads (tilemenu.cpp TileMenu::tick)
    state: function () {
      var c = cur;
      if (!c) return '';
      var discs = Object.keys(c.discs || {}).map(function (t) { return t + ':' + c.discs[t]; }).join(',');
      // the thirteenth: how often the page wrote the settings (a loaded zip's play time), the engine reads them again
      return [c.files, c.bytes, c.newest, c.cacheGame, c.cacheAll, c.pending ? 1 : 0, c.seq, c.row, c.text, c.busy ? 1 : 0, c.counting ? 1 : 0, discs,
        c.settingsSeq || 0].join('\n') + '\n';
    },
    act: function (op, shift) {
      if (!cur) return;
      if (performance.now() - (cur.gestureAt[op] || -1e9) < GESTURE_MS && !(op === 'import' && cur.pending)) return;
      if (op === 'export') exportSave();
      else if (op === 'import') { if (cur.pending) replace(); else if (!cur.busy) pick(); }
      else if (op === 'clearGame' || op === 'clearAll') clear(op);
      // the engine's press of "play tas recording..." (the keys': no press of the page's came first), still inside
      // the browser's activation of the key
      else if (op === 'tasPlay' && Module.tasPick) Module.tasPick(null, cur.id, !!shift);
    },
    gesture: gesture,
    close: function () {
      cur = null;
      unmount();
    },
    mounted: function () { return !!mounted; },
    // the checks
    current: function () { return cur; }
  };

  // the settings' last two rows (src/platform/datamenu.cpp): every game's saves, the settings and the play records as
  // one zip (saves.js packData), out through the save box's hand over and back in through a file picker, checked
  // whole when picked and written only at a second press. no cache, no downloaded data
  // the settings up: {games: [{id, save}], saves: [{id, files}], prepared, pending, busy, seq, row, text, settingsSeq,
  // gestureAt}
  var data = null, dataInput = null;
  function dataStatus(at, row, text) {
    if (!at) return;
    at.seq++;
    at.row = row;
    at.text = text;
  }
  function pageSettings() {
    try { return JSON.parse(localStorage.getItem('bloomooSettings') || '{}') || {}; } catch (e) { return {}; }
  }
  // each game's store in turn (one mount at a time), read into memory
  function readAllSaves(page, at) {
    var out = [], discs = [];
    reading++;
    var end = function () { reading--; unmount(); };
    // and each disc's own store: "<game>-disc-<tag>"
    var all = at.games.concat(at.discs);
    return all.reduce(function (p, g) {
      return p.then(function () {
        if (at !== data) return;
        // its state slots with them (bloomoo-states-<id>; a store that does not read: none of it in the zip)
        return mount(g.save).then(function () { return page.states.read(g.id).catch(function () { return null; }); }).then(function (states) {
          var e = { id: g.id, files: page.files(g.save) };
          if (states) e.states = states;
          (g.disc ? discs : out).push(e);
        });
      });
    }, Promise.resolve()).then(function () {
      end();
      at.discSaves = discs;
      return out;
    }, function (e) {
      end();
      throw e;
    });
  }
  // the zip made now, so the press can hand it over inside its gesture (ios's share sheet); again on a change of
  // the settings while they are up (settings.cpp's bloomoo-settings)
  function packAll(at) {
    if (!at.saves) return Promise.resolve();
    var inis = BloomooSaves.settingsInis(pageSettings()), when = new Date();
    return BloomooSaves.packData(at.saves, inis.settings, inis.stats, when, at.discSaves || []).then(function (z) {
      at.prepared = { name: BloomooSaves.dataName(when), bytes: z };
    });
  }
  function readAll(at) {
    at.prepared = null;
    return savesApi().then(function (page) { return readAllSaves(page, at); }).then(function (saves) {
      at.saves = saves;
      return packAll(at);
    });
  }
  window.addEventListener('bloomoo-settings', function () { if (data && data.saves) packAll(data); });
  function exportAll() {
    var at = data;
    if (!at.prepared) return dataStatus(at, 'saveAll', 'still packing');
    BloomooSaves.page.handOver(at.prepared, function (t) {
      if (/^Saved/.test(t)) dataStatus(at, 'saveAll', 'downloaded');
      else if (/^Shared/.test(t)) dataStatus(at, 'saveAll', 'shared');
    });
  }
  function pickAll() {
    if (!dataInput) {
      dataInput = document.createElement('input');
      dataInput.type = 'file';
      dataInput.accept = '.zip,application/zip';
      dataInput.style.display = 'none';
      document.documentElement.appendChild(dataInput);
    }
    var at = data;
    dataInput.value = '';
    dataInput.onchange = function () {
      var f = dataInput.files && dataInput.files[0];
      if (!f || at !== data) return;
      // the drop's own pane asks (src/platform/gamepicker.cpp, "load all data")
      if (f.size > (128 << 20)) return dataStatus(at, 'loadAll', 'too big for a save');
      at.busy = true;
      f.arrayBuffer().then(function (b) {
        at.busy = false;
        if (Module.zipDropped) Module.zipDropped(new Uint8Array(b), { forData: true });
      }, function () {
        at.busy = false;
        dataStatus(at, 'loadAll', 'could not read it');
      });
    };
    dataInput.click();
  }
  // every game of the zip in turn; one that cannot be written puts back those done before it. then the settings,
  // the fullscreen key as this page has it (settings.cpp leaves it to the page). games: [{id, save}] of this build;
  // a game's own zip (d.only) has that game alone and no settings. a promise of {count, settings}
  function writeData(games, d) {
    writing++;
    var done = [], count = 0;
    var dirOf = {}, filesOf = {};
    games.forEach(function (g) { dirOf[g.id] = g.save; });
    var ids = Object.keys(d.games).filter(function (id) { return dirOf[id]; });
    ids.forEach(function (id) { filesOf[id] = d.games[id]; });
    // the discs' stores beside their games', made where they are not yet
    Object.keys(d.discs || {}).forEach(function (name) {
      var i = name.indexOf('-disc-'), id = name.slice(0, i), tag = name.slice(i + 6);
      if (!dirOf[id]) return;
      dirOf[name] = dirOf[id] + '-disc-' + tag;
      filesOf[name] = d.discs[name];
      ids.push(name);
      addDiscStore(id, tag);
    });
    var settings = false, statesPage = null;
    return savesApi().then(function (page) {
      statesPage = page;
      return ids.reduce(function (p, id) {
        return p.then(function () {
          var dir = dirOf[id];
          return mount(dir).then(function () {
            var old = page.files(dir);
            return page.replace(dir, filesOf[id]).then(function () {
              done.push({ dir: dir, old: old });
              count += filesOf[id].length;
            });
          });
        });
      }, Promise.resolve()).catch(function (e) {
        return done.reverse().reduce(function (p, w) {
          return p.then(function () { return mount(w.dir).then(function () { return page.replace(w.dir, w.old); }); }).catch(function () {});
        }, Promise.resolve()).then(function () { throw e; });
      });
    }).then(function () {
      // the state slots of each game and disc the zip covers, its store made where it is not yet
      return Object.keys(d.states || {}).filter(function (k) { return dirOf[k] || dirOf[k.split('-disc-')[0]]; }).reduce(function (p, k) {
        return p.then(function () { return statesPage.states.write(k, d.states[k]); });
      }, Promise.resolve());
    }).then(function () {
      if (d.settings !== null && d.settings !== undefined) {
        var j = BloomooSaves.settingsJson(d.settings, d.stats), was = pageSettings();
        delete j.fullscreen;
        if ('fullscreen' in was) j.fullscreen = was.fullscreen;
        try { localStorage.setItem('bloomooSettings', JSON.stringify(j)); } catch (e) { throw new Error('could not write the settings'); }
        settings = true;
      } else if (d.only && d.play) {
        // a game's own zip: that game's play time from it, the rest of the settings as they are
        try { localStorage.setItem('bloomooSettings', JSON.stringify(BloomooSaves.withPlay(pageSettings(), d.only, d.play))); } catch (e) { throw new Error('could not write the settings'); }
        settings = true;
      }
    }).then(function () {
      writing--;
      // the last store's mount goes once its push is done (the settings' rows read them again with their own)
      unmount();
      return { count: count, settings: settings };
    }, function (e) {
      writing--;
      unmount();
      throw e;
    });
  }
  api.writeData = writeData;
  function replaceAll() {
    var at = data, d = at.pending;
    if (!d || at.busy) return;
    at.busy = true;
    at.pending = null;
    writeData(at.games, d).then(function (r) {
      if (r.settings) at.settingsSeq++;
      at.busy = false;
      dataStatus(at, 'loadAll', 'loaded ' + r.count + (r.count === 1 ? ' file' : ' files'));
      if (at === data) readAll(at).catch(function (e) { console.warn('data menu: saves', e); });
    }, function (e) {
      at.busy = false;
      dataStatus(at, 'loadAll', short(e && e.message));
    });
  }

  // a zip dropped on the launcher (web/disc.js, src/platform/dropzip.h): the engine reads its bytes and asks in its
  // pane; "load" comes back here (load), the page writes the stores as "load all data" does (a game's own zip: that
  // game's saves only), the result in .result for the engine's pane. {bytes, taken, result, load}
  // by: {forGame: key} a game's "load save", {forData: true} "load all data" (the engine's pane goes by it), none a drop
  Module.zipDropped = function (bytes, by) {
    var z = Module.dropZip = { bytes: bytes, taken: false, result: '', forGame: by && by.forGame || '', forData: !!(by && by.forData) };
    // onlyGame: a game's own load (its "load save"): that game's saves only, its part of all data
    z.load = function (gamesText, onlyGame) {
      var games = [];
      String(gamesText || '').split('\n').forEach(function (l) {
        var i = l.indexOf(' ');
        if (i > 0) games.push({ id: l.slice(0, i), save: l.slice(i + 1) });
      });
      var known = games.map(function (g) { return g.id; });
      z.result = '';
      var states = -1;
      savesApi().then(function () { return BloomooSaves.readZip(z.bytes); }).then(function (entries) {
        var d = BloomooSaves.dataOf(entries, known);
        if (onlyGame && !d.only) {
          // a game's part of all data, nothing else of it
          var part = { games: {}, discs: {}, settings: null, stats: null, states: {}, only: onlyGame, play: null };
          part.games[onlyGame] = d.games[onlyGame] || [];
          if (d.states && onlyGame in d.states) part.states[onlyGame] = d.states[onlyGame];
          d = part;
        }
        Object.keys(d.states || {}).forEach(function (k) { states = (states < 0 ? 0 : states) + d.states[k].length; });
        return writeData(games, d);
      }).then(function (r) {
        // dropzip.cpp loadedText: "loaded 4 files, 3 states", no states said for a zip with none
        z.result = 'loaded ' + r.count + (r.count === 1 ? ' file' : ' files') + (states < 0 ? '' : ', ' + states + (states === 1 ? ' state' : ' states'));
      }, function (e) {
        z.result = short(e && e.message);
      });
    };
  };

  Module.dataMenu = {
    // games: "<key> <save folder>" lines
    open: function (games) {
      data = { games: [], discs: [], saves: null, prepared: null, pending: null, busy: false, seq: 0, row: '', text: '', settingsSeq: 0, gestureAt: {} };
      String(games || '').split('\n').forEach(function (l) {
        var i = l.indexOf(' ');
        if (i > 0) data.games.push({ id: l.slice(0, i), save: l.slice(i + 1) });
      });
      var rec = discRecord();
      data.games.forEach(function (g) {
        (rec[g.id] || []).forEach(function (tag) { data.discs.push({ id: g.id + '-disc-' + tag, save: g.save + '-disc-' + tag, disc: true }); });
      });
      var at = data;
      readAll(at).catch(function (e) { console.warn('data menu: saves', e); });
    },
    // the lines the engine reads (datamenu.cpp DataMenu::tick)
    state: function () {
      var c = data;
      if (!c) return '';
      // the eighth: a game's own zip waiting, its game (datamenu.cpp: "replace <game>'s saves only")
      return [c.prepared ? 1 : 0, c.pending ? 1 : 0, c.seq, c.row, c.text, c.busy ? 1 : 0, c.settingsSeq, c.pending && (c.pending.onlyName || c.pending.only) || ''].join('\n') + '\n';
    },
    act: function (op) {
      var at = data;
      if (!at) return;
      if (performance.now() - (at.gestureAt[op] || -1e9) < GESTURE_MS && !(op === 'loadAll' && at.pending)) return;
      if (op === 'saveAll') exportAll();
      else if (op === 'loadAll') { if (at.pending) replaceAll(); else if (!at.busy) pickAll(); }
    },
    // a press the page saw inside its own gesture (index.html): the hand over or the file picker
    gesture: function (op) {
      var at = data;
      if (!at || at.busy || performance.now() - (at.gestureAt[op] || -1e9) < 800) return;
      at.gestureAt[op] = performance.now();
      if (op === 'saveAll') exportAll();
      else if (op === 'loadAll' && !at.pending) pickAll();
    },
    close: function () {
      data = null;
      unmount();
    },
    // the checks
    current: function () { return data; }
  };
})(typeof self !== 'undefined' ? self : this);
