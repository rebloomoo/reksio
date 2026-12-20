// the text on the black page before the first picture: how much of what that picture needs has
// come, in bytes against the sizes buildweb.sh wrote down. a brotli answer says no usable length,
// but what a page reads of it is unpacked, the same bytes as these sizes; from a cache it jumps.
// buildweb.sh puts it into index.html's head (the text moves with the page's first downloads, this
// script's own would be one of them); also runs under node (tests/web/loading_test.js)
(function (root) {
  'use strict';

  // sizes: { main: {file: bytes}, launcher: {file: bytes} }
  // show(text) is called when the text changes. more: a game's start, whose list grows as the engine asks
  function create(sizes, show, more) {
    // all: wanted bytes, left: those not come yet. at: the share shown, 0 to 1. each byte that comes takes its
    // share of what is still to show, so a list that grows on the way slows the text down and never holds or
    // turns it. a game's list is never known whole: a quarter of it is kept for what may still be asked (the scene its
    // first one goes on to, 10 mb after ric's 10: a tenth left the text creeping through 98), and nine tenths of
    // the text until its first files are listed (after a pick only its index and manifest are known till then,
    // and they came whole in half a second: the text stood at 80 with all of the game still to come)
    var want = {}, got = {}, all = 0, left = 0, at = 0, last = -1, main = [], over = false, listed = false;
    function text(p) { return 'downloading... ' + (p / 10).toFixed(1) + '%'; }
    function refresh() {
      // in tenths, rounded down. 100.0 is the picture itself (done): it takes this text away, and what it needs
      // may take longer than these bytes
      var p = over ? 1000 : Math.min(999, Math.floor(at * 1000 + 1e-6));
      if (p > last) {
        last = p;
        show(text(p));
      }
    }
    function have(name) { return Math.min(want[name], got[name] || 0); }
    function need(name, bytes) {
      // more of it than was said: a download that began again, what it had brought is to come once more
      if (name in want && bytes > want[name]) {
        all += bytes - want[name];
        left += bytes - want[name];
        want[name] = bytes;
      }
      if (name in want || !(bytes > 0)) return;
      want[name] = bytes;
      all += bytes;
      left += bytes - have(name);
    }
    function drop(name) {
      if (!(name in want)) return;
      left -= want[name] - have(name);
      all -= want[name];
      delete want[name];
    }
    var api = {
      // main: 'game' or 'game-mt' (the other one, planned by a guess, counts no more); launcher: its files too
      plan: function (m, launcher) {
        var now = [m + '.js', m + '.wasm'];
        main.forEach(function (f) { if (now.indexOf(f) < 0) drop(f); });
        main = now;
        main.forEach(function (f) { need(f, (sizes.main || {})[f] || 0); });
        more = !launcher;
        for (var k in sizes.launcher || {}) {
          if (launcher) need(k, sizes.launcher[k]);
          else drop(k);
        }
        refresh();
      },
      // one more file to come, of that many bytes
      need: function (name, bytes) { need(name, bytes); refresh(); },
      // bytes of a file so far, or all of it with no number
      got: function (name, bytes) {
        var b = bytes === undefined ? (want[name] || 0) : bytes;
        if (b <= (got[name] || 0)) return;
        var was = name in want ? have(name) : 0;
        got[name] = b;
        if (name in want) {
          var d = have(name) - was;
          if (d > 0) {
            var rest = !more ? 0 : listed ? all / 4 : all * 9;
            at = 1 - (1 - at) * (left - d + rest) / (left + rest);
            left -= d;
          }
        }
        refresh();
      },
      // what it counts and what came of it, for the tests
      state: function () { return { want: want, got: got }; },
      // shows the text as it is (it held back so far)
      nudge: function () { if (last >= 0) show(text(last)); else refresh(); },
      // files the first real picture needs, as the engine lists them: "stored\tbytes" per line
      boot: function (list) {
        listed = true;
        list.split('\n').forEach(function (l) {
          var f = l.split('\t');
          if (f.length === 2) need(f[0], +f[1]);
        });
        refresh();
      },
      // the picture is there
      done: function () { over = true; refresh(); }
    };
    return api;
  }

  // the corner readout: one running count over everything that has to come, "a/b name xx.x%", a the
  // file now, b all of them, the percent over all their bytes. a batch that is over starts anew
  function tally() {
    var size = {}, have = {}, b = 0, finished = 0, all = 0, sum = 0, best = 0;
    // sizes and bytes of this batch, have -1 once a file is done
    function finish(n) {
      if (have[n] === undefined || have[n] < 0) return;
      sum += size[n] - have[n];
      have[n] = -1;
      finished++;
    }
    return {
      need: function (name, bytes) {
        if (name in size) return;
        // files join a batch under way: the count starts over with what is left and these, so it rises from low
        // again. a percent held high over a growing total would sit at 99
        Object.keys(size).forEach(function (n) { if (have[n] < 0) { delete size[n]; delete have[n]; } });
        b = finished = all = sum = best = 0;
        Object.keys(size).forEach(function (n) { all += size[n]; sum += have[n]; b++; });
        size[name] = bytes || 0;
        have[name] = 0;
        all += size[name];
        b++;
      },
      got: function (name, bytes) {
        if (have[name] === undefined || have[name] < 0) return;
        var n = Math.min(bytes, size[name]);
        if (n > have[name]) { sum += n - have[name]; have[name] = n; }
        if (size[name] && have[name] >= size[name]) finish(name);
      },
      done: finish,
      text: function (name) {
        if (!b) return '';
        // tenths of a percent, rounded down, of all the batch's bytes; 100.0 only with every file of it done
        var p = all ? Math.floor(sum * 1000 / all) : 0;
        best = Math.max(best, finished < b ? Math.min(p, 999) : 1000);
        return Math.min(finished + 1, b) + '/' + b + ' ' + String(name).split('/').pop() + ' ' + (best / 10).toFixed(1) + '%';
      }
    };
  }

  var api = { create: create, tally: tally };
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  else root.BloomooLoading = api;
})(typeof self !== 'undefined' ? self : this);
