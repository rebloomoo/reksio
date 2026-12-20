// the tas race's ghost on the page (src/platform/tasrace.h): this game again, in a worker of its
// own, headless: the movie from the race's state (--race-ghost), a pass at a time as the page's game allows it, each
// pass's screen posted back. nothing of the page's game is shared with it: its own memory, file system (the files the
// page hands it, a save folder of its own in memory, no indexeddb), clocks (the passes'), rand and checks
// what the engine's page code reads of a page, inert: a worker has no document (never hidden, no title, no events)
if (typeof document === 'undefined') {
  self.document = {
    hidden: false, visibilityState: 'visible', title: '',
    addEventListener: function () {}, removeEventListener: function () {}, dispatchEvent: function () { return true; },
    getElementById: function () { return null; }, querySelector: function () { return null; }
  };
}
if (typeof window === 'undefined') self.window = self;
if (typeof requestAnimationFrame === 'undefined') self.requestAnimationFrame = function (f) { return setTimeout(function () { f(performance.now()); }, 16); };
if (typeof CustomEvent === 'undefined') self.CustomEvent = function (t, o) { this.type = t; this.detail = o && o.detail; };
self.onmessage = function (e) {
  var d = e.data;
  if (d.start) {
    self.Module = {
      arguments: d.args,
      gameId: d.game,
      raceGhost: 1,
      raceAllowed: -1,
      // (no save folder of the player's: the tas's own, in memory)
      saveSynced: 1,
      print: function () {},
      printErr: function (t) { postMessage({ race: 'log', text: String(t) }); },
      preRun: [function () {
        for (var p in d.files) {
          var dir = p.replace(/\/[^\/]*$/, '');
          try { self.Module.FS.mkdirTree(dir); } catch (x) {}
          self.Module.FS.writeFile(p, d.files[p]);
        }
      }],
      onExit: function () { postMessage({ race: 'end' }); },
      quit: function () { postMessage({ race: 'end' }); }
    };
    importScripts('game.js');
  } else if (d.go !== undefined) {
    if (self.Module) self.Module.raceAllowed = d.go;
  } else if (d.quit) {
    if (self.Module) self.Module.raceQuit = 1;
  }
};
