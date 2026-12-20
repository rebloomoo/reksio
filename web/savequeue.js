// the saves' push to indexeddb (FS.syncfs(false) of the idbfs mount), one queue for the page
// and the engine (vfs.cpp Vfs::flush). nothing here ever waits: a push is asked for and runs in
// the background; no frame waits on indexeddb.
// - one push at a time, in order: a push asked for while one runs comes after it, so an earlier
//   push never lands after a later one. a push stores every file whose time differs from the
//   stored one, with what the file holds when the push reaches it (the newest content)
// - a failed push is tried again after 0.25, 0.5, 1, 2 and 4 s; the files stay in memory
//   meanwhile and the push asked for stays pending until one gets through. after the last try
//   the console warns and it stays pending: the next write, a hidden page or pagehide tries again
// - a hidden page or pagehide pushes at once, also while a retry waits (mobile safari seldom
//   fires beforeunload)
// - touch(path): the engine gives a file it wrote a time above the one before, so a write in
//   the same millisecond as a push's read of that file still differs from what the push stored
// Module.savePushing is 1 while a push runs or a retry waits, Module.savePending while one more
// is wanted (saves.js waits on both, index.html's restart on the first)
(function () {
  'use strict';
  var DELAYS = [250, 500, 1000, 2000, 4000];

  function create(env) {
    var M = env.Module, timer = null, tries = 0, times = {};
    function fs() { return env.FS(); }
    function push() {
      timer = null;
      M.savePending = 0;
      fs().syncfs(false, function (err) {
        if (err) {
          M.savePending = 1;
          if (tries < DELAYS.length) {
            timer = env.setTimeout(push, DELAYS[tries++]);
            return;
          }
          env.console.warn('save store failed', err);
          tries = 0;
          M.savePushing = 0;
          return;
        }
        tries = 0;
        if (M.savePending) push();
        else M.savePushing = 0;
      });
    }
    // now: a hidden page or pagehide, which does not wait out a retry's delay
    function store(now) {
      var f = fs();
      if (!f || !f.syncfs) return;
      if (M.savePushing) {
        M.savePending = 1;
        if (now && timer !== null) {
          env.clearTimeout(timer);
          push();
        }
        return;
      }
      M.savePushing = 1;
      push();
    }
    function touch(path) {
      var f = fs();
      if (!f || !f.utime) return;
      var t = Math.max(env.now(), (times[path] || 0) + 1);
      try { f.utime(path, t, t); } catch (e) { return; }
      times[path] = t;
    }
    return { store: store, touch: touch };
  }

  var api = { create: create, DELAYS: DELAYS };
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  if (typeof Module === 'undefined') return;
  var q = create({
    Module: Module,
    FS: function () { return typeof FS === 'undefined' ? null : FS; },
    setTimeout: function (f, ms) { return setTimeout(f, ms); },
    clearTimeout: function (t) { clearTimeout(t); },
    now: function () { return Date.now(); },
    console: console
  });
  Module.storeSaves = q.store;
  Module.touchSave = q.touch;
})();
