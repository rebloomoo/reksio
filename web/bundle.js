// the files a scene needs. the engine (vfs.cpp) hands over the list from the build's manifest; what
// the per-file cache already has is read from it. the host only serves files: the files a scene reads
// before its first picture are in its start pack, data/<game>/packs/<scene>.bmz (packs below), every
// other file is a file of its own: a request per run of pack files, a GET for each other. each file goes
// into the cache under its own data/ url (the service worker serves it from there later, also
// offline) and into the engine as soon as its last byte is in.
// the stream format (see src/formats/bundle.h):
//   "BMB1", per file: u32 name length, name, u32 size, 16 hash chars, data;
//   end: u32 0, u32 trailer length, trailer json {"skipped": [...]}; little endian.
// the packs come deflated: "BMZ1" and that stream as raw deflate,
// inflated here by the browser (no Content-Encoding from the host needed). a pack is glued from a
// piece per file, so a byte range of it from one frame's start to another's end inflates by itself
// every download of game data goes by one queue (`queue` below), the same for every game:
//   P0 urgent: a file the engine waits for this moment (a click's sound): asked for at once with
//      priority high, and while it comes everything in the background is cut (and asked again after)
//   P1 the engine's requests: a scene's own files (the background waits while one is on its way),
//      then the rest of the scene (req.bg: what a click can load later), cut by a P0
//   P2 ahead (req.ahead): the scenes the current one can go to (vfs.cpp, from the build's manifest),
//      one after the other, priority low, into the cache only (the engine's memory never sees them),
//      only while nothing else is on its way, never with save-data on; a scene change plans them anew
// the bytes go into the cache the service worker serves from, so offline goes on working, and what
// it has is never asked for again
(function (root) {
  'use strict';
  var HASH = 16;
  // the service worker's data caches (sw.js), keyed by data/<path>?h=<hash>, and their size record: cachesize.js
  var Size = root.BloomooCacheSize || (typeof require !== 'undefined' ? require('./cachesize.js') : null);
  var CACHE = Size.DATA;
  var MAXNAME = 4096;
  // stored path -> the bytes of it that streams cut short had brought (the page's text, see stream())
  var spent = {};

  var MAGIC = 0, NAMELEN = 1, NAME = 2, SIZE = 3, HASHF = 4, DATA = 5, TRAILLEN = 6, TRAIL = 7, DONE = 8;

  // incremental: push() takes chunks as they come (any size, frames cross chunk boundaries),
  // sink.file(name, hash, bytes) runs for every complete file, sink.progress(name, got, size)
  // while one is coming in
  // `frames`: no magic comes first (a byte range of a pack)
  function Parser(sink, frames) {
    this.sink = sink || {};
    this.st = frames ? NAMELEN : MAGIC;
    this.want = 4;
    this.have = 0;
    this.buf = new Uint8Array(64);
    this.name = '';
    this.size = 0;
    this.hash = '';
    this.data = null;
    this.got = 0;
    this.skipped = [];
    this.error = null;
    this.bytes = 0;
  }
  var dec = typeof TextDecoder !== 'undefined' ? new TextDecoder() : null;
  function text(u8) {
    if (dec) return dec.decode(u8);
    var s = '';
    for (var i = 0; i < u8.length; i++) s += String.fromCharCode(u8[i]);
    return decodeURIComponent(escape(s));
  }
  function u32(b) { return (b[0] | b[1] << 8 | b[2] << 16 | b[3] << 24) >>> 0; }

  Parser.prototype.expect = function (st, n) {
    this.st = st;
    this.want = n;
    this.have = 0;
    if (this.buf.length < n) this.buf = new Uint8Array(n);
  };
  Parser.prototype.fail = function (why) {
    this.error = why;
    this.st = DONE;
  };
  Parser.prototype.push = function (u8) {
    var i = 0, len = u8.length;
    this.bytes += len;
    while (i < len && this.st !== DONE) {
      if (this.st === DATA) {
        var n = Math.min(this.size - this.got, len - i);
        this.data.set(u8.subarray(i, i + n), this.got);
        this.got += n;
        i += n;
        if (this.sink.progress) this.sink.progress(this.name, this.got, this.size);
        if (this.got === this.size) this.fileDone();
        continue;
      }
      var k = Math.min(this.want - this.have, len - i);
      this.buf.set(u8.subarray(i, i + k), this.have);
      this.have += k;
      i += k;
      if (this.have === this.want) this.field(this.buf.subarray(0, this.want));
    }
  };
  Parser.prototype.fileDone = function () {
    var d = this.data;
    this.data = null;
    this.expect(NAMELEN, 4);
    if (this.sink.file) this.sink.file(this.name, this.hash, d);
  };
  Parser.prototype.field = function (b) {
    switch (this.st) {
      case MAGIC:
        if (b[0] !== 0x42 || b[1] !== 0x4d || b[2] !== 0x42 || b[3] !== 0x31) return this.fail('not a bundle');
        return this.expect(NAMELEN, 4);
      case NAMELEN:
        var n = u32(b);
        if (n === 0) return this.expect(TRAILLEN, 4);
        if (n > MAXNAME) return this.fail('bad name length');
        return this.expect(NAME, n);
      case NAME:
        this.name = text(b);
        return this.expect(SIZE, 4);
      case SIZE:
        this.size = u32(b);
        return this.expect(HASHF, HASH);
      case HASHF:
        this.hash = text(b);
        this.data = new Uint8Array(this.size);
        this.got = 0;
        if (this.size === 0) return this.fileDone();
        this.st = DATA;
        return;
      case TRAILLEN:
        var t = u32(b);
        if (t === 0) { this.st = DONE; return; }
        if (t > (16 << 20)) return this.fail('bad trailer length');
        return this.expect(TRAIL, t);
      case TRAIL:
        try {
          var j = JSON.parse(text(b));
          if (j && Array.isArray(j.skipped)) this.skipped = j.skipped;
        } catch (e) {}
        this.st = DONE;
        return;
    }
  };
  // true once the end frame came; a stream cut short leaves it false (what came is kept)
  Parser.prototype.complete = function () { return this.st === DONE && !this.error; };

  // the page's patient downloads (web/net.js): a pause between tries, the note when the line is down
  var Net = root.BloomooNet || (typeof require !== 'undefined' ? require('./net.js') : null);
  // a pack the host may not have gets this many tries before its files are asked for one by one; a pack it has
  // and the single GETs keep trying
  var TRIES = 3;

  var trace = typeof location !== 'undefined' && /[?&]trace(=|&|$)/.test(location.search);
  function log() { if (trace) console.log.apply(console, ['bundle:'].concat([].slice.call(arguments))); }

  // ?stalllog (or Module.stallLog = true): every get the engine waits on (an urgent get, a request of its own)
  // goes into BloomooBundle.stalls with what the queue knew of the file then: planned (in a job still to go,
  // `key` its job), flight (in a load on its way), came (the background brought it already) or unknown
  // (nothing of the queue's ever named it). the bookkeeping runs only while it is on
  var stallUrl = typeof location !== 'undefined' && /[?&]stalllog(=|&|$)/.test(location.search);
  function stallOn() { return stallUrl || !!(root.Module && root.Module.stallLog); }
  var known = new Map();  // stored path -> {st, key}
  var stalls = [];
  function mark(files, st, key) {
    if (!stallOn() || !files) return;
    files.forEach(function (f) {
      var k = known.get(f.s);
      // a file the background brought stays so (a later job naming it again finds it in the cache)
      if (k && k.st === 'came' && st !== 'came') return;
      known.set(f.s, { st: st, key: key || (k && k.key) || '' });
    });
  }
  function where() {
    var M = root.Module, sc = '', bd = '';
    try { sc = M && M._bloomoo_scene && M.UTF8ToString ? M.UTF8ToString(M._bloomoo_scene()) : ''; } catch (e) {}
    // the board (plansza) the scene shows, "-" without one (platform/board.h)
    try { bd = M && M._bloomoo_board && M.UTF8ToString ? M.UTF8ToString(M._bloomoo_board()) : ''; } catch (e) {}
    return { game: M && M.gameId || '', scene: sc, board: bd, ms: M && M.gameMs || 0 };
  }
  function stalled(e) {
    var w = where();
    e.game = w.game;
    e.scene = w.scene;
    e.board = w.board;
    e.gameMs = w.ms;
    e.at = Math.round(now());
    stalls.push(e);
    if (stalls.length > 2000) stalls.shift();
    log('stall', JSON.stringify(e));
  }

  var dlId = 0;
  function readout(id, name, loaded, total, done, all) {
    if (root.bloomooDl) root.bloomooDl(id, name, loaded, total, done, all);
  }

  function openCache() {
    if (typeof caches === 'undefined') return Promise.resolve(null);
    // seen to hang for seconds while a page that was writing to it goes away: not waited long
    var late = new Promise(function (res) { setTimeout(res, 4000, null); });
    // each file's own cache is behind Size.match
    return Promise.race([late, caches.open(CACHE).then(function () { return Size; }, function () { return null; })]);
  }
  // the same string the engine's own reads ask for (vfs.cpp), so the keys match
  function url(base, f) { return base + '/' + f.s + (f.h ? '?h=' + f.h : ''); }
  // the page's early start (early, below): stored path -> {p: resolves once the file is in the cache or will not
  // come that way, r: resolves it}
  var earlyWait = new Map();
  function earlyFor(s) { var e = earlyWait.get(s); return e ? e.p : null; }
  function now() { return typeof performance !== 'undefined' ? performance.now() : Date.now(); }
  // a task for the browser (and the game's frame); each one costs a frame while the game runs,
  // so only after a long run of work
  function pause() { return new Promise(function (r) { setTimeout(r, 0); }); }

  // DecompressionStream('deflate-raw'): chrome 103, safari 16.4, firefox 113, node 21. older ones
  // inflate in web/inflate.js (it needs TransformStream: safari 14.1)
  function inflater() {
    return typeof self !== 'undefined' && self.bloomooInflater ? self.bloomooInflater() : new DecompressionStream('deflate-raw');
  }
  var canZ = (function () {
    try { return !!inflater(); } catch (e) { return false; }
  })();

  // the bytes the parser reads, from a response body: as they are ("BMB1") or inflated
  // ("BMZ1" and a raw deflate stream, see src/formats/bundle.h). `wire` hears each chunk's size
  // as it arrives, before inflating. inflating is the browser's own, chunk by chunk
  function unpack(body, wire) {
    var raw = body.getReader(), head = new Uint8Array(0), first = null;
    function read() {
      return raw.read().then(function (r) {
        if (!r.done) wire(r.value.length);
        return r;
      });
    }
    function gather() {
      if (head.length >= 4) return Promise.resolve();
      return read().then(function (r) {
        if (r.done) return;
        var h = new Uint8Array(head.length + r.value.length);
        h.set(head);
        h.set(r.value, head.length);
        head = h;
        return gather();
      });
    }
    // made once the magic is in: a stream pulls as soon as it exists
    return gather().then(function () {
      var z = head.length >= 4 && head[0] === 0x42 && head[1] === 0x4d && head[2] === 0x5a && head[3] === 0x31;
      first = z ? head.subarray(4) : head;
      if (!first.length) first = null;
      if (!z) {
        return new ReadableStream({
          pull: function (ctl) {
            if (first) {
              ctl.enqueue(first);
              first = null;
              return;
            }
            return read().then(function (r) {
              if (r.done) ctl.close();
              else ctl.enqueue(r.value);
            });
          },
          cancel: function (why) { return raw.cancel(why); },
        });
      }
      return inflated(raw, read, first);
    });
  }

  // a cut deflate stream errors the inflater, and an errored stream drops what it had queued:
  // so the inflater's input is only closed once all its output was read, and an error then
  // just ends the stream (the parser sees it was cut, the files that came stay)
  // `end`: asked once the input is over, the bytes to put behind it (a pack's range lacks the final block)
  function inflated(raw, read, first, end) {
    var ds = inflater();
    var w = ds.writable.getWriter(), r = ds.readable.getReader();
    var ended = false, closed = false, broken = false, pendingRead = null;
    function close() {
      if (closed) return;
      closed = true;
      w.close().catch(function () {});
    }
    // nothing more came out for a while once the input ended: all of it was read (only a cut
    // stream gets here, a whole one ends with the parser's end frame and is left there)
    function closeIfIdle(p) {
      Promise.race([p, new Promise(function (res) { setTimeout(res, 100, null); })]).then(function (x) {
        if (x === null) close();
      }, function () {});
    }
    (function feed(chunk) {
      var wrote = chunk ? w.write(chunk) : Promise.resolve();
      wrote.then(read).then(function (x) {
        if (x.done) throw 0;
        feed(x.value);
      }).catch(function (why) {
        // input over (whole or cut): what it gave was taken in when the last write settled
        ended = true;
        var last = why === 0 && end ? end() : null;
        if (last) return w.write(last).then(close, function () {});
        if (pendingRead) closeIfIdle(pendingRead);
      });
    })(first);
    return new ReadableStream({
      pull: function (ctl) {
        if (broken) return ctl.close();
        var p = pendingRead = r.read();
        if (ended) closeIfIdle(p);
        return p.then(function (x) {
          pendingRead = null;
          if (x.done) ctl.close();
          else ctl.enqueue(x.value);
        }, function () {
          pendingRead = null;
          broken = true;
          ctl.close();
        });
      },
      cancel: function (why) {
        r.cancel(why).catch(function () {});
        return raw.cancel(why);
      },
    });
  }

  // a byte range of a pack, `len` bytes of raw deflate from a frame's start to a frame's end: once all of it came
  // the stream's final block goes behind it and the inflater ends by itself (a range cut short ends as a cut stream)
  var FINAL = new Uint8Array([1, 0, 0, 255, 255]);
  function fragment(body, wire, len) {
    var raw = body.getReader(), got = 0;
    function read() {
      return raw.read().then(function (r) {
        if (!r.done) got += r.value.length, wire(r.value.length);
        return r;
      });
    }
    return Promise.resolve(inflated(raw, read, null, function () { return got === len ? FINAL : null; }));
  }

  // a request that stops moving (a service worker that died under it, a stalled network) is
  // given up after this long without a byte: what came stays, the rest goes the next way
  var STALL = 15000;  // ms
  function watched(u, init, acs) {
    var ac = typeof AbortController !== 'undefined' ? new AbortController() : null;
    if (ac && acs) acs.push(ac);
    var last = Date.now(), timer = 0, w = {};
    w.touch = function () { last = Date.now(); };
    w.done = function () { clearInterval(timer); };
    w.promise = new Promise(function (resolve, reject) {
      timer = setInterval(function () {
        if (Date.now() - last < STALL) return;
        w.done();
        if (ac) ac.abort();
        reject(new Error('stalled'));
      }, Math.min(1000, STALL / 4));
      var opts = {};
      for (var k in init || {}) opts[k] = init[k];
      if (ac) opts.signal = ac.signal;
      fetch(u, opts).then(function (r) { w.touch(); resolve(r); }, function (e) { w.done(); reject(e); });
    });
    return w;
  }

  // a response's frames through a parser: sink.file and sink.progress as the parser's, sink.wire(n) per chunk off
  // the line, sink.chunk() after each one parsed, sink.more() false once nothing more is wanted of it (the read is
  // cut there), sink.slice: ms of work in a row before the browser has its turn. `frag`: the length of a pack's
  // byte range (fragment), 0 for a whole stream. resolves with the parser (complete() once the end frame came)
  function frames(res, watch, frag, sink) {
    var p = new Parser(sink, !!frag), reader = null;
    // chunks already buffered come back without a task in between: past the slice of work in a
    // row the browser gets one
    var busy = now();
    function wire(n) {
      watch.touch();
      if (sink.wire) sink.wire(n);
    }
    function step() {
      var asked = now();
      return reader.read().then(function (r) {
        if (now() - asked > 1) busy = now();  // waited on the network: the page had its turn
        if (r.done) return;
        p.push(r.value);
        if (sink.chunk) sink.chunk();
        // done at the end frame (an inflater waits for more), and a stream is cut short once
        // everything this page wanted came out of it
        if (p.complete() || p.error || (sink.more && !sink.more())) {
          reader.cancel().catch(function () {});
          return;
        }
        if (now() - busy < (sink.slice || 8)) return step();
        return pause().then(function () { busy = now(); return step(); });
      });
    }
    return (frag ? fragment(res.body, wire, frag) : unpack(res.body, wire)).then(function (body) {
      reader = body.getReader();
      return step();
    }).catch(function (e) { log('stream cut', String(e)); }).then(function () {
      watch.done();
      return p;
    });
  }

  // ---- a static host's start packs (the "pack" lines of the build's manifest.txt; assetpack, formats/bundle.h
  // packBytes). a file a pack holds is not on such a host as a file of its own: stored path -> {p: its pack, i: its
  // place in it}. a pack: {name, url, files: [stored path], at: [each file's offset, the end frame's]}
  var packOf = new Map();
  // a host that answered a range request with the whole file: its packs are read from their start from then on
  var noRange = false;
  // base: the game's folder ('data/ric'), text: its manifest.txt. the page says them before the game's first request
  function packs(base, text) {
    String(text).split('\n').forEach(function (l) {
      var c = l.replace(/\r$/, '').split('\t');
      if (c[0] !== 'pack' || c.length < 6) return;
      var p = { name: c[1], url: base + '/packs/' + encodeURIComponent(c[1]) + '.bmz?h=' + c[2], files: [], at: [] };
      for (var i = 4; i + 1 < c.length; i += 2) {
        packOf.set(c[i], { p: p, i: p.files.length });
        p.files.push(c[i]);
        p.at.push(+c[i + 1]);
      }
      p.at.push(+c[3]);
    });
  }
  // the requests that bring `list` (stored paths, in the order they are wanted) out of their packs:
  // [{p, from, to, files, k}], each a run of a pack's files from..to (k: its first file's place in the list). what
  // lies between two wanted files and is not wanted comes along while it is under GAP bytes (less than a request
  // of its own costs); without ranges a pack's files are one run from its start
  var GAP = 32 << 10;
  function packRuns(list) {
    var by = new Map(), runs = [];
    list.forEach(function (s, k) {
      var e = packOf.get(s);
      if (!e || e.p.gone) return;
      if (!by.has(e.p)) by.set(e.p, []);
      by.get(e.p).push({ i: e.i, s: s, k: k });
    });
    by.forEach(function (w, p) {
      w.sort(function (a, b) { return a.i - b.i; });
      var run = null;
      w.forEach(function (x) {
        if (run && (noRange || p.at[x.i] - p.at[run.to] <= GAP)) {
          run.to = x.i + 1;
          run.files.push(x.s);
          run.k = Math.min(run.k, x.k);
          return;
        }
        run = { p: p, from: noRange ? 0 : x.i, to: x.i + 1, files: [x.s], k: x.k };
        runs.push(run);
      });
    });
    return runs.sort(function (a, b) { return a.k - b.k; });
  }
  // a run's request: {ok, res, w: its watch, frag: the range's length when a range came (frames)}. a whole pack is
  // asked for plainly, a part of one by its bytes. a pack TRIES times not there (404) and never seen: the host has
  // none (a dist made without them), its files come as files (p.gone)
  function askRun(run, init, acs, at) {
    var p = run.p, whole = noRange || (run.from === 0 && run.to === p.files.length), opts = {};
    for (var k in init || {}) opts[k] = init[k];
    if (!whole) opts.headers = { Range: 'bytes=' + p.at[run.from] + '-' + (p.at[run.to] - 1) };
    var w = watched((at || '') + p.url, opts, acs);
    return w.promise.then(function (res) {
      if ((res.status !== 200 && res.status !== 206) || !res.body) {
        w.done();
        if (res.body && res.body.cancel) res.body.cancel().catch(function () {});
        if (res.status === 404 && !p.seen && (p.missed = (p.missed || 0) + 1) >= TRIES) p.gone = true;
        return { ok: false, res: res, w: w };
      }
      p.seen = true;
      if (res.status === 200 && !whole) noRange = true;
      return { ok: true, res: res, w: w, frag: res.status === 206 ? p.at[run.to] - p.at[run.from] : 0 };
    });
  }
  // one file out of its pack, whole (Q.urgent: the host has no copy of it as a file): its byte
  // range, tried until it came as net.js's get does. null when the host has no such pack. o as net.js's get takes
  // it, at: where the page is
  function packGet(s, o, at) {
    var id = Net ? Net.id(s) : s;
    return (function attempt(n) {
      if (o.live && !o.live()) return new Promise(function () {});
      var run = packRuns([s])[0], out = null, after = 0;
      if (!run) return Promise.resolve(null);
      return askRun(run, o.init, null, at).then(function (a) {
        if (!a.ok) {
          if (Net && (a.res.status === 429 || a.res.status === 503)) after = Net.retryAfter(a.res);
          return;
        }
        return frames(a.res, a.w, a.frag, {
          file: function (name, hash, bytes) { if (name === s) out = bytes; },
          progress: function (name, g, size) { if (name === s && root.bloomooFilePart) root.bloomooFilePart(s, g, size); },
          more: function () { return !out; }
        });
      }).catch(function (e) { log('pack', run.p.name, String(e)); }).then(function () {
        if (out && (!(o.size >= 0) || out.length === o.size)) {
          if (Net) Net.came(id);
          return out;
        }
        if (Net) Net.failed(id, n + 1);
        return (Net ? Net.wait(n, after) : pause()).then(function () { return attempt(n + 1); });
      });
    })(0);
  }

  // ---- the queue (see the top)
  // the background runs in SLOTS loads at once. the current scene's later files always have one of
  // them while it has any left, and every slot the next scenes do not use; the next scenes' work
  // (their start files first, then their later files) has the others, and all of them once the
  // current scene has nothing left. an urgent get (P0) needs no slot (a host takes six connections,
  // the background uses three at most): it cuts the next scenes' loads and leaves the current scene's
  // going. a scene's own request (P1) holds all of the background until it came
  var SLOTS = 3;
  // a board's exits (Q.ahead append 2) beside them: three, two and the urgent get take the host's six
  var EXIT_SLOTS = 2;
  // a scene's own request (P1): this many requests at once (the host speaks http/1, six connections a page: four
  // for these, two for urgent gets; the background is cut while they run)
  var OWN_LANES = 4;
  var Q = {
    slots: SLOTS,
    holds: 0,       // P1 scene requests on their way: the whole background waits
    urgents: 0,     // P0 gets on their way: the next scenes' loads wait
    cuts: [],       // what cuts each background load on its way: {cut, current}
    cur: [],        // the current scene's later files still to go: [start(slot done)]
    plan: [],       // the next scenes' still to go: [{key, req}]
    running: [],    // on its way: {key, current, drop}
    stats: { p0: [], ahead: [], aheadFiles: 0, aheadBytes: 0, cut: 0, current: 0, most: 0, both: 0 }
  };
  var waiters = [];
  // the page going (another game's page, a reload): every background load stops, nothing new starts (rikn's 24 mb
  // ahead went on through the service worker over rikwa's start)
  if (typeof addEventListener !== 'undefined')
    addEventListener('pagehide', function (e) {
      if (e && e.persisted) return;
      Q.dead = true;
      Q.plan = [];
      Q.cur = [];
      Q.cuts.slice().forEach(function (c) { c.cut(); });
    });
  function saveData() {
    try { return !!(typeof navigator !== 'undefined' && navigator.connection && navigator.connection.saveData); } catch (e) { return false; }
  }
  // `files`: what the scene's request asks for. every background load is cut, so the request has the host's
  // connections to itself; a sure next scene's start goes on only where it brings some of those files (the scene
  // request it is for waits for them in the cache: fromCache, earlyWait), another one is cut as well
  Q.hold = function (files) {
    Q.holds++;
    var want = {};
    (files || []).forEach(function (f) { want[f.s] = 1; });
    Q.cuts.slice().forEach(function (c) {
      if (c.first && (!files || (c.files || []).some(function (s) { return want[s]; }))) return;
      c.cut();
    });
  };
  Q.release = function () {
    if (Q.holds > 0) Q.holds--;
    wake();
  };
  function wake() {
    var w = waiters;
    waiters = [];
    w.forEach(function (f) { f(); });
    schedule();
  }
  // resolves once a background load may go on: no scene request and no urgent get on its way (`next` kept for the
  // callers: the current scene's work waits for an urgent get as the next scenes' does)
  Q.clear = function (next) {
    if (Q.dead) return new Promise(function () {});
    if (!Q.holds && !Q.urgents) return Promise.resolve();
    return new Promise(function (r) { waiters.push(r); }).then(function () { return Q.clear(next); });
  };
  function counts() {
    var c = 0, n = 0;
    Q.running.forEach(function (j) { if (j.current) c++; else n++; });
    return [c, n];
  }
  // a next scene's later files and the boards a scene names wait until no next scene's start files are on their
  // way (those go first, with all the slots the next scenes have)
  function mayStart(j) {
    if (!j.later && !j.board) return true;
    return !Q.running.some(function (r) { return !r.current && !r.later && !r.board; });
  }
  // what goes into a free slot (see above)
  function schedule() {
    if (Q.holds || Q.dead) return;
    // a board just read names its exits (ric's arcade rooms): they go at once, in slots of their own beside the full
    // ones, and nothing new starts while one runs (a room left 40 s after it came still waited for the next one's
    // pictures behind the next scenes' start files)
    if (typeof fetch !== 'undefined') {
      var exits = Q.running.filter(function (r) { return r.exit; }).length;
      while (Q.plan.length && Q.plan[0].exit && exits < EXIT_SLOTS) {
        startNext();
        exits++;
      }
      if (exits) return;
    }
    for (;;) {
      var cn = counts(), c = cn[0], n = cn[1];
      if (c + n >= SLOTS) return;
      // the current scene's named work (what it reads) holds the next scenes back; its folder (into the cache only)
      // does not: a next scene's start goes beside it (rikn's CUTSCENKI, 83 mb, held MENUSLOTY's start for its 13 s)
      var curWork = Q.running.some(function (r) { return r.current && !r.folder; }) || Q.cur.some(function (e) { return !e.folder; });
      // the next scenes off with save-data on
      if (Q.plan.length && saveData()) Q.plan = [];
      // a scene's sure next one (where its __INIT__ goes on by itself) alone on the line, before its own later files
      if (Q.running.some(function (r) { return r.first; })) return;
      if (Q.plan.length && Q.plan[0].first && typeof fetch !== 'undefined') {
        if (c + n === 0) startNext();
        else return;
      } else if (Q.cur.length && c === 0 && (!Q.cur[0].folder || !Q.plan.length)) startCurrent();
      // the next scenes once the current scene's own work is through (its start, then its folder, then the linked
      // scenes' start files, then their folders); a sure next one and a board's exits go before it (above)
      else if (Q.plan.length && !curWork && (c === 0 || n < SLOTS - 1) && typeof fetch !== 'undefined' && mayStart(Q.plan[0])) startNext();
      else if (Q.cur.length) startCurrent();
      else return;
      var cn2 = counts();
      if (cn2[0] && cn2[1]) Q.stats.both++;
      Q.stats.most = Math.max(Q.stats.most, cn2[0] + cn2[1]);
    }
  }
  function startCurrent() {
    var e = Q.cur.shift(), start = e.start, job = { current: true, folder: !!e.folder };
    Q.running.push(job);
    Q.stats.current++;
    start(function () {
      var i = Q.running.indexOf(job);
      if (i >= 0) Q.running.splice(i, 1);
      schedule();
    });
  }
  function startNext() {
    var job = Q.plan.shift(), dropped = false, t0 = now();
    job.current = false;
    Q.running.push(job);
    job.drop = function () { dropped = true; if (job.cut) job.cut(); };
    var req = {};
    for (var k in job.req) req[k] = job.req[k];
    req.ahead = true;
    // a sure next scene's start is not cut by an urgent get (it would lose what was on its way, and it is what
    // comes next)
    if (job.first) req.first = true;
    job.cut = load(req, {
      live: function () { return !dropped && (!job.live || job.live()); },
      file: function () {},
      end: function (st) {
        var i = Q.running.indexOf(job);
        if (i >= 0) Q.running.splice(i, 1);
        if (!dropped) {
          // the current scene's later files still to come then (the start of a next scene before them)
          var curLeft = Q.cur.length;
          Q.running.forEach(function (r) { if (r.current) curLeft++; });
          Q.stats.ahead.push([job.key, Math.round(now() - t0), st ? st.given : 0, curLeft]);
          if (st) Q.stats.aheadFiles += st.given, Q.stats.aheadBytes += st.wire;
        }
        schedule();
      }
    }, true).cut;
  }
  // P0: the whole file (net.js's patient get, priority high); o as net.js's get takes it
  Q.urgent = function (u, o) {
    o = o || {};
    var opts = {}, t0 = now(), released = false;
    var sm = stallOn() && /(?:^|\/)data\/([^?]+)/.exec(String(u)), sk = sm ? known.get(decodeURIComponent(sm[1])) : null;
    var sst = sk ? sk.st : 'unknown', skey = sk ? sk.key : '', scached = false;
    for (var k in o) opts[k] = o[k];
    opts.init = { priority: 'high' };
    Q.urgents++;
    // every background load but a sure next scene's start: the current scene's later files too (a 1 mb piece of its
    // folder on each of three slots held rikn's 00a_intro picture 16 s on 8 mbit); they go on once it came
    Q.cuts.slice().forEach(function (c) { if (!c.first) c.cut(); });
    function release() {
      if (released) return;
      released = true;
      clearInterval(watch);
      if (Q.urgents > 0) Q.urgents--;
      wake();
    }
    // a game that ended meanwhile never settles its get: the hold goes anyway
    var watch = setInterval(function () { if (o.live && !o.live()) release(); }, 1000);
    function net() {
      // the page's text counts it from its first byte (net.js says them)
      var dm0 = /(?:^|\/)data\/([^?]+)/.exec(String(u)), dm = o.size > 0 && dm0;
      if (dm && root.bloomooFilesAsked) root.bloomooFilesAsked([{ s: decodeURIComponent(dm[1]), n: o.size }]);
      function file() {
        return Net ? Net.get(u, opts) : fetch(u, opts.init).then(function (r) {
          return r.ok ? r.arrayBuffer().then(function (b) { return new Uint8Array(b); }) : null;
        });
      }
      // a start pack's file comes out of its pack (the host has no copy of it as a file)
      var inPack = canZ && dm0 && packOf.has(decodeURIComponent(dm0[1]));
      var at = dm0 ? String(u).slice(0, dm0.index + (dm0[0].charAt(0) === '/' ? 1 : 0)) : '';
      return (inPack ? packGet(decodeURIComponent(dm0[1]), opts, at).then(function (b) { return b || file(); }) : file()).then(function (b) {
        // a game file (data/..., hashed) into the cache too: a background load that names it later takes it from
        // there (ric's narration, read on its own, came again with the scene's later files)
        if (b && /(^|\/)data\/[^?]+\?h=/.test(String(u)))
          openCache().then(function (c) {
            if (c) c.put(u, new Response(b, { headers: { 'Content-Type': 'application/octet-stream', 'Content-Length': String(b.length) } }), b.length).catch(function () {});
          });
        return b;
      });
    }
    // what the background put into the cache (the rest of a scene, a next scene) comes from there, also
    // on a page without the service worker
    var ew = sm || /(?:^|\/)data\/([^?]+)/.exec(String(u));
    var waitEarly = ew ? earlyFor(decodeURIComponent(ew[1])) : null;
    var got = (waitEarly || Promise.resolve()).then(function () {
      return /(^|\/)data\//.test(String(u)) ? openCache() : null;
    }).then(function (c) {
      return c ? c.match(u).catch(function () { return null; }) : null;
    }).then(function (r) {
      if (!r) return net();
      return r.arrayBuffer().then(function (b) {
        b = new Uint8Array(b);
        if (o.size >= 0 && b.length !== o.size) return net();
        Q.stats.fromCache = (Q.stats.fromCache || 0) + 1;
        scached = true;
        return b;
      }, net);
    });
    return got.then(function (b) {
      var m = /(?:^|\/)data\/([^?]+)/.exec(String(u));
      if (b && m && root.bloomooFileCame) root.bloomooFileCame(decodeURIComponent(m[1]), b.length);
      Q.stats.p0.push([String(u).split('?')[0], Math.round(now() - t0)]);
      if (sm) stalled({ kind: 'p0', file: decodeURIComponent(sm[1]), size: b ? b.length : -1, state: sst, key: skey, cache: scached, ms: Math.round(now() - t0) });
      if (Q.stats.p0.length > 200) Q.stats.p0.shift();
      log('urgent', u, Math.round(now() - t0) + ' ms');
      release();
      return b;
    }, function (e) {
      release();
      throw e;
    });
  };
  // another scene came: the last one's later files not yet started go (the ones on their way end)
  Q.newScene = function () {
    var cur = Q.cur;
    Q.cur = [];
    cur.forEach(function (c) { c.drop(); });
  };
  // the next scenes: [{key, req, current, later}] replaces what was still to go (a job with `current` is the
  // current scene's, into the cache only: it goes with the current scene's work); one on its way goes on
  // when it is still wanted
  // `append`: more for the same scene (what was read at run time): start files before the later files
  // still to go, later files at the end
  // `append` 2: what a board just read names (its exits): before everything still to go ahead
  // `append` 3: next scenes a value read at run time names (a save's chapter in a menu): their start files at the
  // front (behind a board's exits and a sure next scene's start), the same scene's job still to go further back taken
  // out (a far scene's start, planned last), their later files at the end
  Q.ahead = function (jobs, append) {
    if (append === 3) {
      var keys3 = {};
      jobs.forEach(function (j) { keys3[j.key] = 1; mark(j.req && j.req.files, 'planned', j.key); });
      Q.plan = Q.plan.filter(function (p) { return !keys3[p.key]; });
      var at3 = 0;
      while (at3 < Q.plan.length && (Q.plan[at3].exit || Q.plan[at3].first)) at3++;
      var front = jobs.filter(function (j) { return !j.later; });
      Q.plan.splice.apply(Q.plan, [at3, 0].concat(front));
      jobs.forEach(function (j) { if (j.later) Q.plan.push(j); });
      return schedule();
    }
    if (append === 2) {
      jobs.forEach(function (j) { j.exit = true; mark(j.req && j.req.files, 'planned', j.key); });
      Q.plan = jobs.concat(Q.plan);
      return schedule();
    }
    if (append) {
      jobs.forEach(function (j) {
        mark(j.req && j.req.files, 'planned', j.key);
        if (j.later) return Q.plan.push(j);
        var at = 0;
        while (at < Q.plan.length && !Q.plan[at].later) at++;
        Q.plan.splice(at, 0, j);
      });
      return schedule();
    }
    var keys = {};
    jobs.forEach(function (j) { keys[j.key] = 1; });
    Q.running.slice().forEach(function (j) { if (!j.current && !keys[j.key]) j.drop(); });
    var going = {};
    Q.running.forEach(function (j) { if (j.key) going[j.key] = 1; });
    Q.plan = [];
    jobs.forEach(function (j) {
      if (going[j.key]) return;
      mark(j.req && j.req.files, 'planned', j.key);
      // the current scene's own jobs from here are what goes into the cache only: past its named files, its folder
      if (j.current) Q.cur.push({ folder: true, start: function (done) { runCurrentJob(j, done); }, drop: function () {} });
      else Q.plan.push(j);
    });
    schedule();
  };
  function runCurrentJob(j, done) {
    var req = {};
    for (var k in j.req) req[k] = j.req[k];
    req.ahead = true;
    load(req, { live: function () { return !j.live || j.live(); }, file: function () {}, end: function () { done(); } }, false, true);
  }

  // req: {base: 'data', files: [{s: stored path, h: hash, n: size}], tail: [stored paths its start does not wait for]}
  // sink.file(index, bytes) per file that arrived, sink.end() once (files never sent are left
  // to the engine's own reads)
  // req.bg / req.ahead: a background load (see the top), cut by a scene's request (and a next scene's
  // by an urgent get) and asked again after. req.bg is the engine's (the current scene's later files):
  // it waits for a slot of the queue. `next`: the queue started it in a slot for a next scene;
  // `slotted`: in a slot for the current scene. returns {cut}
  function load(req, sink, next, slotted) {
    if (req.bg && !slotted) {
      mark(req.files, 'planned', 'bg');
      var handle = { cut: function () {} };
      // req.soon (the rest of a table just read: what the game reads next) goes before the scene's other
      // later files still to go, behind the other soon ones
      var pos = Q.cur.length;
      if (req.soon) for (pos = 0; pos < Q.cur.length && Q.cur[pos].soon; pos++);
      Q.cur.splice(pos, 0, {
        soon: !!req.soon,
        start: function (done) {
          var inner = load(req, { live: sink.live, file: sink.file, end: function (st) { done(); sink.end(st); } }, false, true);
          handle.cut = inner.cut;
        },
        // never started: the engine lets go of what it waited for (its reads fetch on their own)
        drop: function () { sink.end(null); }
      });
      schedule();
      return handle;
    }
    var files = req.files, base = req.base || 'data', at = req.at || '';  // at: where the page is (tests)
    var bgLoad = !!(req.bg || req.ahead), quiet = bgLoad, cutNow = false, acs = [];
    function cut() {
      if (cutNow) return;
      cutNow = true;
      Q.stats.cut++;
      var a = acs;
      acs = [];
      a.forEach(function (c) { try { c.abort(); } catch (e) {} });
    }
    var entry = { cut: cut, current: !next, first: !!req.first, files: req.first ? files.map(function (f) { return f.s; }) : null };
    var firstOwn = new Map();  // a sure next scene's start: the earlyWait entries it set (below)
    if (bgLoad) Q.cuts.push(entry);
    else Q.hold(files);
    // a scene's request whose start came while its tail (what its scripts pick later, the next scene's start)
    // still streams: the background goes on beside it (vfs.cpp, Vfs::finishRequest)
    var released = false;
    function unhold() {
      if (bgLoad || released) return;
      released = true;
      Q.release();
    }
    // what the page's text counts: a request can name more than the list it started with
    // (not the tail of a scene's request: its start does not wait for that, nor does the picture)
    if (!quiet && root.bloomooFilesAsked) {
      var tailOf = {};
      (req.tail || []).forEach(function (s) { tailOf[s] = 1; });
      root.bloomooFilesAsked(files.filter(function (f) { return !tailOf[f.s]; }));
    }
    var left = new Map();  // stored path -> index, what is still to come
    files.forEach(function (f, i) { left.set(f.s, i); });
    var cache = null;
    var stats = { cached: 0, bundled: 0, single: 0, requests: 0, wire: 0, given: 0 };

    // the page moved on (a game that ended): no more tries for it; a background load that was cut
    // stops its tries until the urgent ones are through
    function sinkLive() { return !sink.live || sink.live(); }
    function live() { return sinkLive() && !cutNow; }
    // a file of a size other than the index's never reaches the engine (or the cache)
    function whole(i, bytes) { return !(files[i].n > 0) || bytes.length === files[i].n; }
    function give(i, bytes, store) {
      var f = files[i];
      left.delete(f.s);
      stats.given++;
      if (bgLoad) mark([f], 'came');
      // what reaches the engine counts for the page's text, the background's too (the cache's own does not)
      if (!req.ahead && root.bloomooFileCame) root.bloomooFileCame(f.s, bytes.length);
      try { sink.file(i, bytes); } catch (e) { console.error(e); }
      var ew = req.early || req.first ? earlyWait.get(f.s) : null;
      if (store && cache) {
        var h = { 'Content-Type': 'application/octet-stream', 'Content-Length': String(bytes.length) };
        var put = cache.put(url(base, f), new Response(bytes, { headers: h }), bytes.length).catch(function () {});
        // the engine's read of it looks in the cache once it is there
        if (ew) put.then(ew.r);
      } else if (ew) ew.r();
    }

    // all at once: every await costs a task on a busy page, so they had better overlap; each
    // file's hand over is one copy
    function fromCache() {
      if (!cache) return Promise.resolve();
      // what the page's early start is bringing: waited for, then read from the cache (never asked twice)
      var ews = req.early || req.first ? [] : files.map(function (f) { return left.has(f.s) ? earlyFor(f.s) : null; }).filter(Boolean);
      return Promise.all(ews).then(cacheRead);
    }
    function cacheRead() {
      // a cache that does not answer is not waited for long (what is late comes over the net)
      var late = new Promise(function (res) { setTimeout(res, 4000); });
      return Promise.race([late, Promise.all(files.map(function (f) {
        if (!left.has(f.s)) return;
        return cache.match(url(base, f)).then(function (r) {
          if (!r) return;
          // ahead: there is all it needs to know (the bytes stay in the cache)
          if (req.ahead) {
            if (left.has(f.s)) stats.cached++, left.delete(f.s), mark([f], 'came');
            return;
          }
          return r.arrayBuffer().then(function (b) {
            if (left.has(f.s) && !whole(left.get(f.s), new Uint8Array(b))) {
              cache.drop(url(base, f), b.byteLength).catch(function () {});
              return;
            }
            if (left.has(f.s)) {
              stats.cached++;
              if (p1) p1.fromCache[f.s] = 1;
              give(left.get(f.s), new Uint8Array(b), false);
            }
          });
        }).catch(function () {});
      }))]);
    }

    // one framed response, files handed on as they complete; resolves true when it came whole
    // `frag`: a pack's byte range of that length (frames); `more`: false once the caller wants no more of it
    // (without one: once every file of the request came)
    function stream(res, watch, frag, more) {
      // what earlier streams brought of the file now coming before they were cut
      var before = 0;
      var id = 'b' + (++dlId);
      var total = +res.headers.get('content-length') || 0;
      var cur = '', got = 0, size = 0;
      // the whole bundle's share counts the bytes as they come over the wire (deflated or not)
      var wire = 0;
      function show(done) {
        if (!quiet) readout(id, cur, got, size, done, total ? Math.min(100, Math.ceil(wire * 100 / total)) : 0);
      }
      return frames(res, watch, frag, {
        progress: function (name, g, s) {
          if (name !== cur) before = spent[name] || 0;
          cur = name; got = g; size = s;
          // the page's text counts a file as it comes, not once it is whole; one fetched ahead too, the
          // picture can be waiting for it by now. a file a cut stream had begun comes from its start again:
          // those bytes are more to come, on top of what was counted (riwc's intro_weh.ogg, 580 of its 600 kb
          // there when the boot's tail was cut: the text stood 0.8 s while it came again)
          if (root.bloomooFilePart && left.has(name)) root.bloomooFilePart(name, before + g, before + s);
          if (g === s) delete spent[name];
        },
        file: function (name, hash, bytes) {
          if (!left.has(name)) return;  // a pack's file this page already has
          var i = left.get(name);
          if (hash && files[i].h !== hash) files[i] = { s: name, h: hash, n: bytes.length };
          else if (!whole(i, bytes)) return log('bad size', name, bytes.length, files[i].n);
          stats.bundled++;
          give(i, bytes, true);
        },
        wire: function (n) { wire += n; stats.wire += n; },
        chunk: function () { show(false); },
        more: function () { return more ? more() : left.size > 0; },
        // the background's share of a frame is smaller
        slice: bgLoad ? 4 : 8
      }).then(function (p) {
        if (cur && got < size && left.has(cur)) spent[cur] = before + got;
        show(true);
        if (p.error) log('bad stream', p.error);
        if (p.skipped.length) log('skipped', p.skipped.join(' '));
        return p.complete();
      });
    }

    // lanes of work at once, each taking the next unit as it ends one (the background two: it can be cut). a
    // scene's own takes OWN_LANES: the host's other two connections stay free for an urgent get (all six taken,
    // rikn's cutscenes' music held the title film's file back 0.7 s before its first byte)
    function lanes(units, go) {
      units = units.slice();
      function next() {
        var u = units.shift();
        if (!u || (bgLoad && !live())) return Promise.resolve();
        return go(u).then(next);
      }
      var work = [];
      for (var k = 0; k < (bgLoad ? 2 : OWN_LANES); k++) work.push(next());
      return Promise.all(work);
    }
    var own = !(typeof navigator !== 'undefined' && navigator.serviceWorker && navigator.serviceWorker.controller);
    // a file by a GET of its own, through the service worker
    function one(s) {
      var i = left.get(s);
      if (i === undefined) return Promise.resolve();
      var f = files[i];
      log('single GET', f.s);
      stats.single++;
      // every file here is one of the index's: tried until it comes whole, a 404 too
      // the background's own gets can be cut (net.js's keep trying)
      var got = Net && !bgLoad ? Net.get(at + url(base, f), { known: true, size: f.n > 0 ? f.n : undefined, live: live })
        : single(f).catch(function () { return live() ? single(f) : null; });
      return got.then(function (b) {
        if (b && whole(i, b)) give(i, b, own);
      }, function () {});
    }
    // a GET watched like the bundles (each chunk counts as progress), once more on failure
    function single(f) {
      var w = watched(at + url(base, f), bgLoad ? { priority: 'low' } : null, acs);
      return w.promise.then(function (r) {
        if (!r.ok || !r.body) {
          w.done();
          return null;
        }
        var rd = r.body.getReader(), parts = [], n = 0;
        return (function more() {
          return rd.read().then(function (x) {
            if (x.done) {
              w.done();
              var out = new Uint8Array(n), o = 0;
              parts.forEach(function (c) { out.set(c, o); o += c.length; });
              return out;
            }
            w.touch();
            parts.push(x.value);
            n += x.value.length;
            return more();
          });
        })();
      }).catch(function (e) {
        w.done();
        throw e;
      });
    }
    // pack files (stored paths) by a request per run of them (packRuns), each file handed on as its last byte
    // comes. a run that did not bring all of its files is asked again for the rest, after a pause: a scene's own
    // until they came (a pack the host has is the only place of its files), the background TRIES times (a read of
    // one asks for it then)
    function packed(names, n, id) {
      names = names.filter(function (s) { return left.has(s); });
      return (live() ? packRuns(names) : []).reduce(function (prev, run) {
        return prev.then(function () {
          if (!live() || run.p.gone) return;
          stats.requests++;
          var rid = id || 'pack:' + run.p.name + ':' + (++dlId), after = 0;
          return askRun(run, bgLoad ? { priority: 'low' } : null, acs, at).then(function (a) {
            // read to the run's last wanted file; a run that ends its pack to the end frame behind it
            if (a.ok) return stream(a.res, a.w, a.frag, function () {
              return run.to === run.p.files.length || run.files.some(function (s) { return left.has(s); });
            });
            if (Net && (a.res.status === 429 || a.res.status === 503)) after = Net.retryAfter(a.res);
          }).catch(function (e) { log('pack', run.p.name, String(e)); }).then(function () {
            var rest = run.files.filter(function (s) { return left.has(s); });
            if (!rest.length) {
              if (Net) Net.came(rid);
              return;
            }
            if (!live() || run.p.gone || (n + 1 >= TRIES && (bgLoad || !run.p.seen))) return;
            if (Net) Net.failed(rid, n + 1);
            return (Net ? Net.wait(n, after) : Promise.resolve()).then(function () { return packed(rest, n + 1, rid); });
          });
        });
      }, Promise.resolve());
    }
    // what the cache did not have: what lies in its start packs by runs (a scene's start is its pack whole: one
    // request, in the order the scene reads), every other file by a GET of its own, in the request's order. a
    // scene's tail (what its start does not wait for) only once the start came: the line is the start's until then.
    // a browser that cannot inflate and a host without the packs (p.gone) take every file as a file
    function viaHost() {
      var tailOf = {}, order = [], inRun = {}, units = [];
      (req.tail || []).forEach(function (s) { tailOf[s] = 1; });
      left.forEach(function (i, s) { order.push(s); });
      (canZ ? packRuns(order) : []).forEach(function (r) {
        r.files.forEach(function (s) { inRun[s] = 1; });
        units.push(r);
      });
      order.forEach(function (s, k) { if (!inRun[s]) units.push({ s: s, k: k }); });
      units.sort(function (a, b) { return a.k - b.k; });
      function tail(u) { return u.s ? !!tailOf[u.s] : u.files.every(function (s) { return tailOf[s]; }); }
      function go(u) { return u.s ? one(u.s) : packed(u.files, 0); }
      // a tail's next file waits while the game waits for a file of its own (an urgent get): that one has the line
      function calm(u) {
        if (!Q.urgents) return go(u);
        return new Promise(function (r) { waiters.push(r); }).then(function () { return calm(u); });
      }
      return lanes(units.filter(function (u) { return !tail(u); }), go).then(function () {
        return lanes(units.filter(tail), calm);
      }).then(function () {
        var rest = [];
        left.forEach(function (i, s) { if (inRun[s] && packOf.get(s).p.gone) rest.push({ s: s }); });
        return lanes(rest, go);
      });
    }

    function round() {
      return left.size && live() ? viaHost() : Promise.resolve();
    }
    // a background load that was cut goes on once the urgent ones are through, with what is still
    // missing (the cache may have it by then)
    function rounds() {
      return round().then(function () {
        if (!left.size || !sinkLive() || !cutNow) return;
        return Q.clear(next).then(function () {
          cutNow = false;
          if (!sinkLive()) return;
          return fromCache().then(rounds);
        });
      });
    }
    var t0 = Date.now(), p1 = !bgLoad && stallOn() ? { kind: 'p1', files: files.length, state: {}, fromCache: {} } : null;
    if (p1) files.forEach(function (f) { var k = known.get(f.s), st = k ? k.st : 'unknown'; p1.state[st] = (p1.state[st] || 0) + 1; });
    (bgLoad ? Q.clear(next) : Promise.resolve())
      .then(function () {
        cutNow = false;
        if (bgLoad) mark(files, 'flight');
        // a sure next scene's start on its way: the scene's own request (which no longer cuts it) waits for these
        // files in the cache instead of asking for them again (ric's intrologoiokladka, rikn's CUTSCENKI after START)
        if (bgLoad && req.first)
          files.forEach(function (f) {
            if (earlyWait.has(f.s)) return;
            var e = {};
            e.p = new Promise(function (r) { e.r = r; });
            earlyWait.set(f.s, e);
            firstOwn.set(f.s, e);
          });
        return openCache();
      })
      .then(function (c) { cache = c; })
      .then(fromCache)
      .then(function () {
        // what the cache did not have: the corner readout's list
        if (!quiet && root.bloomooNeeds && left.size) root.bloomooNeeds(Array.from(left.values()).map(function (i) { return files[i]; }));
      })
      .then(rounds)
      .catch(function (e) { console.error('bundle', e); })
      .then(function () {
        log((req.ahead ? 'ahead ' : req.bg ? 'bg ' : '') + files.length + ' files: ' + stats.cached + ' cached, ' + stats.bundled + ' bundled, ' + stats.single +
            ' single, ' + left.size + ' missing, ' + stats.requests + ' requests, ' + Math.round(stats.wire / 1024) + ' kb, ' + (Date.now() - t0) + ' ms');
        if (p1) {
          p1.ms = Date.now() - t0;
          p1.cached = stats.cached;
          p1.net = stats.bundled + stats.single;
          p1.missing = left.size;
          p1.bytes = stats.wire;
          // what the network had to bring (nothing fetched it ahead), the first few
          p1.first = files.filter(function (f) { return !p1.fromCache[f.s]; }).map(function (f) { return f.s; }).slice(0, 12);
          delete p1.fromCache;
          stalled(p1);
        }
        // its files it did not bring: nobody's to wait for any more (the reader asks for them itself)
        firstOwn.forEach(function (e, s) {
          e.r();
          if (left.has(s) && earlyWait.get(s) === e) earlyWait.delete(s);
        });
        if (bgLoad) {
          left.forEach(function (i) { var k = known.get(files[i].s); if (k && k.st === 'flight') known.delete(files[i].s); });
          var at2 = Q.cuts.indexOf(entry);
          if (at2 >= 0) Q.cuts.splice(at2, 1);
        } else unhold();
        sink.end(stats);
      });
    return { cut: cut, unhold: unhold };
  }

  // entries for files the build changed since: dropped once, in the background
  function prune(indexText, base) {
    base = base || 'data';
    var want = {};
    indexText.split('\n').forEach(function (l) {
      var c = l.split('\t');
      if (c.length >= 4) want[c[1]] = c[3];
    });
    return openCache().then(function (c) {
      if (!c) return;
      return c.keys().then(function (keys) {
        var gone = 0;
        keys.forEach(function (r) {
          var u = new URL(r.url);
          var at = u.pathname.indexOf('/' + base + '/');
          if (at < 0) return;
          var s = decodeURIComponent(u.pathname.slice(at + base.length + 2));
          var h = u.searchParams.get('h');
          if (!h || !(s in want) || want[s] === h) return;
          gone++;
          c.match(r).then(function (hit) { return hit ? c.bytes(hit) : 0; }).then(function (n) { return c.drop(r, n); }).catch(function () {});
        });
        if (gone) log('dropped ' + gone + ' old cache entries');
      });
    }).catch(function () {});
  }

  // the page's own start of the game's first request (index.html: the application's, the episode's and the first
  // scene's start files, from the game's index and manifest, beside the wasm): into the cache, each file once. a
  // load of the engine's that names one of them waits for it there (fromCache, Q.urgent) instead of asking again.
  // req as load's; resolves when it is through.
  // one game's early start at a time (`key`, the game picked): another game's cancels what the last one still had to
  // bring (what it brought stays in the cache); the same game's goes on, the new one adds what it did not have. never
  // cut by the engine's own requests, which wait for its files. nothing before the click (no preload on hover)
  var earlyCur = null;
  function early(req, key) {
    if (earlyCur && earlyCur.key !== key) earlyCur.cancel();
    var mine = req.files.filter(function (f) { return !earlyWait.has(f.s); }), own = new Map();
    mine.forEach(function (f) {
      var e = {};
      e.p = new Promise(function (r) { e.r = r; });
      earlyWait.set(f.s, e);
      own.set(f.s, e);
    });
    if (!mine.length) return Promise.resolve();
    // only an entry still this load's is let go (a later early start may have taken the file over)
    function release(f, drop) {
      var e = own.get(f.s);
      e.r();
      if (drop && earlyWait.get(f.s) === e) earlyWait.delete(f.s);
    }
    var r2 = {};
    for (var k in req) r2[k] = req[k];
    r2.files = mine;
    r2.early = true;
    var given = new Set(), cancelled = false, handle = null;
    var cur = {
      cancel: function () {
        if (cancelled) return;
        cancelled = true;
        // what it had not brought is nobody's early file any more: the next early start or the engine asks for it
        mine.forEach(function (f) { if (!given.has(f.s)) release(f, true); });
        if (handle && handle.cut) handle.cut();
      }
    };
    cur.key = key;
    earlyCur = cur;
    return new Promise(function (done) {
      handle = load(r2, { live: function () { return !cancelled; }, file: function (i) { given.add(r2.files[i].s); }, end: function () {
        // what it did not bring the engine's own reads get
        // what it brought is let go by its put into the cache (give): let go here, the last file's put was still
        // on its way, the engine's read missed it there and asked for it again (riwc's intro_weh.ogg, 600 kb twice,
        // 0.65 s of its first picture on 8 mbit)
        mine.forEach(function (f) { if (!given.has(f.s)) release(f, true); });
        if (earlyCur === cur) earlyCur = null;
        done();
      } }, false, false);
    });
  }

  var api = { Parser: Parser, unpack: unpack, canZ: canZ, load: load, packs: packs, packRuns: packRuns, prune: prune, CACHE: CACHE, queue: Q, setStall: function (ms) { STALL = ms; }, stalls: stalls, known: known,
    early: early, earlyWait: earlyWait };
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  else root.BloomooBundle = api;
})(typeof self !== 'undefined' ? self : this);
