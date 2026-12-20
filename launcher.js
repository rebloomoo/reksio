// which game the page starts with: the one the url names or the only one the build has. with none
// of these the engine's launcher asks, in the canvas (src/platform/gamepicker.cpp), and calls back:
// the game then goes on in the same page, canvas and wasm, the url stays as it is.
// also runs under node (tests/web/launcher_test.js)
(function (root) {
  'use strict';

  function chosen(games, search) {
    var m = /[?&]game=([^&]*)/.exec(search || '');
    if (m) {
      var want = decodeURIComponent(m[1]).toLowerCase();
      for (var i = 0; i < games.length; i++) if (games[i].id === want) return games[i];
    }
    return games.length === 1 ? games[0] : null;
  }

  // done(game) right away when it is known; else at the engine's Module.gameChosen(id)
  function run(games, search, module, done) {
    var g = chosen(games, search);
    if (g) return done(g);
    if (module) module.gameChosen = function (id) {
      for (var i = 0; i < games.length; i++) if (games[i].id === id) done(games[i]);
    };
  }

  // what the page goes by: its url, or once a game the page itself asked to come back to when it
  // reloaded (a save loaded back, a stuck start). used up here: a refresh after that, like any other
  // way in, is the launcher. store: {get, set} or null where storage is refused
  function entry(search, navType, store) {
    if (/[?&]game=/.test(search || '')) return search;
    var kept = store && navType === 'reload' ? store.get() : '';
    if (store) store.set('');
    return kept ? '?game=' + kept : search;
  }

  var api = { chosen: chosen, run: run, entry: entry };
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  else root.BloomooLauncher = api;
})(typeof self !== 'undefined' ? self : this);
