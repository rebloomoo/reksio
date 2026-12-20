// every download of the page comes through here, and again after a pause until it comes whole: a
// dropped line, one that stops moving, a busy server (429, 5xx), a body cut short. what a failed
// try brought is dropped, never handed on. a 404 is only tried again for a file the build names
// (its indexes and manifests, a file of an index, the page's own scripts): anything else is
// missing, at once. never a reload, never an error: after a few failures in a row a small note,
// gone again once that download came.
// buildweb.sh puts it into index.html's head (a script of its own could fail to load); also runs
// under node (tests/web/net_test.js)
(function (root) {
  'use strict';
  var api = {
    // the first pause, doubled after each failure up to the longest; a Retry-After is waited out
    first: 250, most: 8000,
    // ms without a byte before a try is given up
    stall: 15000,
    // failures in a row of one download before the note shows
    sayAfter: 6,
    // what the build names besides (the games' indexes and manifests, data/<game>/index.txt)
    listed: [],
    // what a stack names for each script that came through here: name -> blob url
    scriptUrl: {},
    // the bytes of a whole answer, by the path from the page (the build writes them down); a file
    // here is there, its 404 is tried again
    sizes: {},
    // moved(url, bytes): the bytes of a download so far, as they come (the page's text counts them)
    moved: null
  };
  var hasDoc = typeof document !== 'undefined';
  function now() { return Date.now(); }

  // the note, on <html> (sdl hides what is in the body but the canvas)
  var down = {}, note = null, ids = 0;
  function say() {
    var any = false;
    for (var k in down) { any = true; break; }
    if (!hasDoc) return;
    if (any && !note) {
      note = document.createElement('div');
      note.id = 'netdown';
      note.textContent = 'connection lost, retrying';
      note.style.cssText = 'position:fixed;left:50%;bottom:calc(env(safe-area-inset-bottom) + 6px);transform:translateX(-50%);' +
        'z-index:25;padding:2px 8px;border-radius:8px;background:rgba(0,0,0,.6);color:#bbb;font:11px/1.4 system-ui,sans-serif;' +
        'pointer-events:none;white-space:nowrap';
      document.documentElement.appendChild(note);
    }
    if (note) note.style.display = any ? 'block' : 'none';
  }
  api.failed = function (id, n) {
    if (n >= api.sayAfter && !down[id]) {
      down[id] = 1;
      say();
    }
  };
  api.came = function (id) {
    if (!down[id]) return;
    delete down[id];
    say();
  };
  api.down = function () { return Object.keys(down).length; };
  api.id = function (what) { return (what || 'x') + ':' + (++ids); };

  // the pause before try n + 1: some of it random, so many waiting downloads do not come back at once
  api.pause = function (n, after) {
    var d = Math.min(api.most, api.first * Math.pow(2, Math.min(n, 20)));
    d = d / 2 + Math.random() * d / 2;
    return Math.max(d, Math.min(after || 0, 60000));
  };
  api.wait = function (n, after) {
    return new Promise(function (r) { setTimeout(r, api.pause(n, after)); });
  };
  // in seconds or as a date
  api.retryAfter = function (r) {
    var h = r && r.headers && r.headers.get('retry-after');
    if (!h) return 0;
    if (/^\s*\d+\s*$/.test(h)) return +h * 1000;
    var t = Date.parse(h);
    return isNaN(t) ? 0 : Math.max(0, t - now());
  };
  // an answer another try may change
  api.again = function (status, known) {
    return status === 0 || status === 408 || status === 429 || status >= 500 || (status === 404 && !!known);
  };
  function listed(url) {
    var p = String(url).split('?')[0].split('#')[0];
    for (var i = 0; i < api.listed.length; i++) {
      var l = api.listed[i];
      if (p === l || p.slice(-l.length - 1) === '/' + l) return true;
    }
    return false;
  }
  api.isListed = listed;
  function sizeOf(url) {
    var p = String(url).split('?')[0].split('#')[0];
    for (var k in api.sizes) if (p === k || p.slice(-k.length - 1) === '/' + k) return api.sizes[k];
    return undefined;
  }
  api.sizeOf = sizeOf;
  // past every cache: the service worker lets ?fresh= through to the network
  function past(url) { return url + (url.indexOf('?') < 0 ? '?' : '&') + 'fresh=' + now().toString(36); }

  // the body as it was sent: its Content-Length counts the same bytes only when nothing unpacked it
  function sent(r) {
    var enc = r.headers.get('content-encoding');
    if (enc && enc !== 'identity') return 0;
    return +r.headers.get('content-length') || 0;
  }
  function read(r, moved) {
    if (!r.body || !r.body.getReader) return r.arrayBuffer().then(function (b) { return new Uint8Array(b); });
    var rd = r.body.getReader(), parts = [], n = 0;
    return (function more() {
      return rd.read().then(function (x) {
        if (x.done) {
          if (parts.length === 1) return parts[0];
          var out = new Uint8Array(n), o = 0;
          parts.forEach(function (c) { out.set(c, o); o += c.length; });
          return out;
        }
        parts.push(x.value);
        n += x.value.length;
        moved(n);
        return more();
      });
    })();
  }

  // one try: the whole body, null for a missing file or an answer no try changes; a failure throws
  // {after: ms the server asked for} or {short: true} (a body that ended early)
  function once(url, o, known, fresh) {
    var ac = typeof AbortController !== 'undefined' ? new AbortController() : null;
    var init = {};
    for (var k in o.init || {}) init[k] = o.init[k];
    if (fresh) init.cache = 'no-store';
    if (ac) init.signal = ac.signal;
    var last = now(), timer = 0;
    var stalled = new Promise(function (res, rej) {
      timer = setInterval(function () {
        if (now() - last < api.stall) return;
        if (ac) ac.abort();
        rej({ why: 'stalled' });
      }, Math.min(1000, api.stall / 4));
    });
    var work = (api.fetch || root.fetch || fetch)(url, init).then(function (r) {
      last = now();
      if (!r.ok) {
        if (r.body && r.body.cancel) r.body.cancel().catch(function () {});
        if (api.again(r.status, known)) throw { why: r.status, after: r.status === 429 || r.status === 503 ? api.retryAfter(r) : 0 };
        return null;
      }
      var total = sent(r);
      return read(r, function (n) {
        last = now();
        if (api.moved) api.moved(url, n);
        if (o.progress) o.progress(n, total);
      }).then(function (b) {
        if ((total && b.length !== total) || (o.size >= 0 && b.length !== o.size)) throw { why: 'short ' + b.length, short: true };
        return b;
      });
    });
    function done() { clearInterval(timer); }
    return Promise.race([work, stalled]).then(function (b) { done(); return b; }, function (e) { done(); throw e; });
  }

  // the whole body as a Uint8Array; null for a 404 nobody named or an answer like 403. o: size (the bytes
  // it has, when known), known (a 404 is tried again), init (fetch's), progress(got, total),
  // live() (false once the page moved on: then it stops, never settling)
  // a get started ahead of its reader (the page asks for the game's index and manifest as the game is picked, beside
  // the wasm; the engine reads them once it runs): the reader's get takes that one, once
  var early = {};
  api.early = function (url) {
    var key = String(url).split('?')[0];
    if (!early[key]) early[key] = api.get(url).catch(function () { return null; });
    return early[key];
  };
  api.get = function (url, o) {
    var key = String(url).split('?')[0];
    if (early[key]) {
      var p = early[key];
      delete early[key];
      return p.then(function (b) { return b || api.get(url, o); });
    }
    o = o || {};
    var id = api.id(String(url).split('?')[0]), known = !!o.known || listed(url), fresh = !!o.fresh;
    if (!(o.size >= 0)) {
      // a size the build wrote down: the file is there, its 404 is tried again too
      var size = sizeOf(url);
      if (size >= 0) {
        known = true;
        var copy = {};
        for (var k in o) copy[k] = o[k];
        copy.size = size;
        o = copy;
      }
    }
    return (function attempt(n) {
      if (o.live && !o.live()) return new Promise(function () {});
      return once(fresh ? past(url) : url, o, known, fresh).then(function (b) {
        api.came(id);
        return b;
      }, function (e) {
        // a whole answer of another size: a cache's old copy, so past the caches from now on
        if (e && e.short) fresh = true;
        api.failed(id, n + 1);
        if (api.log) api.log(url, n + 1, e && (e.why || e.name || e.message || e));
        return api.wait(n, e && e.after).then(function () { return attempt(n + 1); });
      });
    })(0);
  };

  // a script as a blob url of its whole text, the name after # for the stacks; fetched once per url
  var made = {};
  api.blob = function (name, url, o) {
    if (!made[url]) {
      var opts = { known: true };
      for (var k in o || {}) opts[k] = o[k];
      made[url] = api.get(url, opts).then(function (b) {
        // refused outright (a 403): the browser's own try, as it was
        if (!b) return url;
        var src = URL.createObjectURL(new Blob([b], { type: 'text/javascript;charset=utf-8' }));
        api.scriptUrl[name] = src;
        return src + '#' + name;
      });
    }
    return made[url];
  };
  // a script that runs once it came whole; the element is there at once (s.dropped = true: it never runs)
  api.run = function (name, url, o, onload) {
    var s = document.createElement('script');
    api.blob(name, url, o).then(function (src) {
      if (s.dropped) return;
      if (onload) s.onload = onload;
      s.src = src;
      (document.body || document.documentElement).appendChild(s);
    });
    return s;
  };

  // the page's own scripts in the page's order: each one runs once it came whole, and the page's blocks
  // that need them (<script type="text/x-after">) run in their places between them, in the global scope
  // as before. order(name, url) stands where the script's tag was
  var chain = [];
  function blocks() {
    var all = document.querySelectorAll('script[type="text/x-after"]');
    for (var i = 0; i < all.length; i++) {
      if (all[i].queued) continue;
      all[i].queued = true;
      chain.push({ block: all[i] });
    }
  }
  function ready(c) {
    if (c.asked) return;
    c.asked = true;
    c.p.then(function (src) { c.src = src; pump(); });
  }
  function pump() {
    while (chain.length) {
      var c = chain[0];
      if (c.block) {
        chain.shift();
        var s = document.createElement('script');
        s.text = c.block.text;
        c.block.parentNode.insertBefore(s, c.block.nextSibling);
        continue;
      }
      if (!c.src) return ready(c);
      if (c.started) return;
      c.started = true;
      var e = document.createElement('script');
      e.onload = e.onerror = function () { chain.shift(); pump(); };
      e.src = c.src;
      document.head.appendChild(e);
      return;
    }
  }
  api.order = function (name, url) {
    blocks();
    chain.push({ name: name, p: api.blob(name, url) });
    pump();
  };
  if (hasDoc) document.addEventListener('DOMContentLoaded', function () { blocks(); pump(); });

  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  else root.BloomooNet = api;
})(typeof self !== 'undefined' ? self : this);
