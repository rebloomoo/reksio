// installed / offline start: the app shell comes from a cache named after the build, and every
// response the page or its workers get is given the cross-origin isolation headers (the
// coi-serviceworker trick) so the threaded build runs on hosts that cannot send them.
// the game data still streams in per scene as the page asks for it; each file is kept in one
// data cache under data/<path>?h=<content hash> (written here for single GETs, by the page's
// bundle loader, bundle.js, for the files a bundle brings), so scenes already visited also
// start offline and a new build only fetches the files it changed
const VERSION = 'aef4d1aa7d89';
// the page's rule (index.html): these run the single thread build
function webkitBefore27(ua, jspi) {
  if (!/AppleWebKit\//.test(ua) || /Chrome\/|Chromium\/|Android/.test(ua)) return false;
  var v = /\bVersion\/(\d+)/.exec(ua);
  if (v) return +v[1] < 27;
  // chrome and firefox on ios: their webkit can't be told, the safe way
  if (/\b(CriOS|FxiOS|EdgiOS|OPiOS|OPT)\//.test(ua)) return true;
  // a home screen app has no Version token. JSPI came with 27: true on a 27.0 phone, false on 26.1
  return !jspi;
}
const SHELL = 'shell-' + VERSION;
// the games' indexes and manifests, data/index.txt for the first, data/rikwa/index.txt and so on
const INDEXES = ["data/rikn/index.txt","data/rikn/manifest.txt","data/rikwa/index.txt","data/rikwa/manifest.txt","data/riwc/index.txt","data/riwc/manifest.txt","data/ric/index.txt","data/ric/manifest.txt","data/riu/index.txt","data/riu/manifest.txt","data/risp/index.txt","data/risp/manifest.txt","data/launcher/index.txt"];
const INDEX_PATH = /^data\/(?:[^/]+\/)?(?:index|manifest)\.txt$/;
const PACK_PATH = /^data\/(?:[^/]+\/)?packs\//;
// the data caches and their size record (cachesize.js, the page's too): DATA has the indexes and the manifests,
// each data folder's files are in a cache of its own beside it
importScripts('cachesize.js');
const Size = self.BloomooCacheSize;
const DATA = Size.DATA;
// a --debug build: the app shell comes from the network (still isolated), but for what names its
// content hash, see hashed()
const DEBUG = new URL(location.href).searchParams.get('debug') === '1';
const DEBUG_FILES = 'debug-files';
// only the build this browser will run: the other wasm would be a download nothing uses (it is
// still kept the first time it is asked for, see the fetch handler). the page waits for this
// worker on a first visit, so the wasm comes from here once and not from the network twice
function threads() {
  if (webkitBefore27(self.navigator ? navigator.userAgent : '', typeof WebAssembly !== 'undefined' && 'Suspending' in WebAssembly)) return false;
  try { return !!new WebAssembly.Memory({ initial: 1, maximum: 1, shared: true }); } catch (e) { return false; }
}
const FILES = ['./', 'index.html', 'inflate.js', 'bundle.js', 'saves.js', 'joystick.js', 'tilemenu.js', 'disc.js', 'audioout.js', 'cachesize.js', 'launcher.js', 'savemigrate.js', 'savequeue.js', 'noswipe.js', ...(threads() ? ['game-mt.js', 'game-mt.wasm'] : ['game.js', 'game.wasm']),
  'manifest.webmanifest', 'icon-192.png', 'icon-512.png', 'icon-maskable-512.png', 'apple-touch-icon.png'];

// the data index and manifest of every game: the first visit's page asked for its own before this
// worker controlled it, and an offline start needs them. one by one, a file that fails (a phone's
// line dropping) takes only itself along; the next online load fills it in
// the page shows how far a first visit is (web/loading.js); it isn't ours yet, so all the windows
// total: the answer's own length, when it says one that counts these bytes
function tellLoading(name, loaded, total) {
  self.clients.matchAll({ type: 'window', includeUncontrolled: true }).then((cs) => cs.forEach((c) => c.postMessage({ loading: name, loaded, total })));
}
// what may go into a cache: a whole answer, a wasm that starts as one, and for a hashed url (a debug
// build's ?v=) the very bytes of that hash. a page that met a file mid rebuild (an empty or cut one, a
// new game.js with the old wasm) would otherwise get it from here for good
function sound(path, buf, v) {
  if (!buf.byteLength) return Promise.resolve(false);
  if (/\.wasm$/.test(path)) {
    const b = new Uint8Array(buf, 0, Math.min(8, buf.byteLength));
    if (b.length < 8 || b[0] !== 0 || b[1] !== 0x61 || b[2] !== 0x73 || b[3] !== 0x6d) return Promise.resolve(false);
  }
  if (!v || typeof crypto === 'undefined' || !crypto.subtle) return Promise.resolve(true);
  return crypto.subtle.digest('SHA-1', buf).then((h) => Array.from(new Uint8Array(h), (x) => x.toString(16).padStart(2, '0')).join('').startsWith(v), () => true);
}
// a dropped line or a busy server (429, 5xx) is asked again after a pause: RETRY_MS doubled each time
// up to 8 s, part of it random, at least what a Retry-After says. what the page asks for gets an answer
// after a few tries (the page's own downloads, web/net.js, keep trying past them); the worker's own
// downloads keep trying until they come whole
const RETRY_MS = 250;
function pause(n, r) {
  let d = Math.min(8000, RETRY_MS * 2 ** Math.min(n, 20));
  d = d / 2 + Math.random() * d / 2;
  const h = r && (r.status === 429 || r.status === 503) && r.headers.get('retry-after');
  const after = !h ? 0 : /^\s*\d+\s*$/.test(h) ? h * 1000 : Math.max(0, Date.parse(h) - Date.now()) || 0;
  return new Promise((res) => setTimeout(res, Math.max(d, Math.min(after, 60000))));
}
const busy = (r) => r.status === 429 || r.status >= 500;
function untilWhole(go) {
  return (function attempt(n) { return go().catch(() => pause(n).then(() => attempt(n + 1))); })(0);
}
// the bytes the answer said it has, 0 when something unpacked it on the way or it said none
function sent(r) {
  const enc = r.headers.get('content-encoding');
  return !enc || enc === 'identity' ? +r.headers.get('content-length') || 0 : 0;
}
// as many bytes as the answer said it has and as the index says
function whole(r, buf, size) {
  const len = sent(r);
  if (len && buf.byteLength !== len) return false;
  return !(size >= 0) || buf.byteLength === size;
}
// the size of each data file (by its stored path) from the cached indexes
let sizes = null;
function sizeOf(stored) {
  if (!sizes) {
    sizes = caches.open(DATA).then((c) => Promise.all(INDEXES.filter((f) => /index\.txt$/.test(f))
      .map((f) => c.match(f, { ignoreSearch: true }).then((r) => (r ? r.text() : '')))))
      .then((texts) => {
        const m = new Map();
        texts.forEach((x) => x.split('\n').forEach((l) => { const c = l.split('\t'); if (c.length >= 3) m.set(c[1], +c[2]); }));
        return m;
      }).catch(() => new Map());
  }
  return sizes.then((m) => m.get(stored));
}

// the answer's bytes into the cache once they passed sound()
function keepSound(c, key, r, path, v) {
  return r.arrayBuffer().then((buf) => sound(path, buf, v).then((ok) => {
    if (!ok || !whole(r, buf)) throw new Error(path + ': not a whole file, not cached');
    return c.put(key, new Response(buf, { status: r.status, statusText: r.statusText, headers: r.headers }));
  }));
}

// a download of the install into the cache, its bytes counted on the way: the page's text moves with every
// one of them (the small ones and the indexes came uncounted, the text stood meanwhile)
function keepCounted(c, f) {
  const req = new Request(f, { cache: 'reload' });
  return fetch(req).then((r) => {
    if (!r.ok || r.status !== 200) throw new Error(f + ': ' + r.status);
    if (!r.body || typeof TransformStream === 'undefined') return keepSound(c, req, r, f);
    const total = sent(r);
    let loaded = 0, last = 0;
    const body = r.body.pipeThrough(new TransformStream({
      transform(chunk, ctl) {
        loaded += chunk.byteLength;
        ctl.enqueue(chunk);
        if (Date.now() - last >= 100) {
          last = Date.now();
          tellLoading(f, loaded, total);
        }
      },
      flush() { tellLoading(f, loaded, total); },
    }));
    return keepSound(c, req, new Response(body, { status: r.status, statusText: r.statusText, headers: r.headers }), f);
  });
}

// every one, tried until it comes whole like the worker's other downloads: the install (and so the taking
// of a page) waits for them, an offline start reads them from here. it used to give up after four tries
// and take the page without the index, which a busy line or a loaded machine could make happen
function keepIndexes() {
  return caches.open(DATA).then((c) => Promise.all(INDEXES.map((f) => untilWhole(() => keepCounted(c, f)))))
    .then(() => { sizes = null; });
}

// the first worker takes the page at once. a newer one waits until no page runs the old one: taking over a page
// mid game swapped its files under it, and the page used to reload for it
const firstOnly = () => (self.registration.active ? null : self.skipWaiting());

self.addEventListener('install', (e) => {
  // a debug worker keeps no app shell, the indexes it does: they go through the data cache all the same
  if (DEBUG) {
    e.waitUntil(keepIndexes().then(firstOnly));
    return;
  }
  // the shell and the indexes side by side
  e.waitUntil(Promise.all([caches.open(SHELL).then((c) => Promise.all(FILES.map((f) => untilWhole(() => keepCounted(c, f))))), keepIndexes()])
    .then(firstOnly));
});

self.addEventListener('activate', (e) => {
  e.waitUntil(caches.keys()
    .then((ks) => Promise.all(ks.filter((k) => (k.startsWith('shell-') && k !== SHELL) || (k.startsWith('data-') && k !== DATA && !k.startsWith(DATA + '-')))
      .map((k) => caches.delete(k))))
    .then(() => self.clients.claim()));
});

// download progress for the page's corner readout: bytes are counted as they pass, and the
// windows hear about it at most every 100 ms per file (and once at the end)
function tell(msg) {
  self.clients.matchAll({ type: 'window' }).then((cs) => cs.forEach((c) => c.postMessage(msg)));
}

function counted(r, name) {
  if (!r.ok || !r.body || typeof TransformStream === 'undefined') return r;
  const total = +r.headers.get('content-length') || 0;
  let loaded = 0, last = 0;
  const id = name + ':' + Math.random();
  const ts = new TransformStream({
    transform(chunk, ctl) {
      loaded += chunk.byteLength;
      ctl.enqueue(chunk);
      const now = Date.now();
      if (now - last >= 100) {
        last = now;
        tell({ dl: id, name, loaded, total });
      }
    },
    flush() { tell({ dl: id, name, loaded, total, done: true }); },
  });
  return new Response(r.body.pipeThrough(ts), { status: r.status, statusText: r.statusText, headers: r.headers });
}

function isolated(r) {
  if (!r || r.status === 0 || r.type === 'opaque') return r;
  const h = new Headers(r.headers);
  // the body handed on is already unpacked: a brotli / gzip answer must not say it still is
  h.delete('Content-Encoding');
  if (r.headers.get('Content-Encoding')) h.delete('Content-Length');
  h.set('Cross-Origin-Opener-Policy', 'same-origin');
  h.set('Cross-Origin-Embedder-Policy', 'require-corp');
  h.set('Cross-Origin-Resource-Policy', 'same-origin');
  return new Response(r.body, { status: r.status, statusText: r.statusText, headers: h });
}

// the retry page asks the server itself, past this worker (it never answers api/), whether it
// is up: when it is (and was already a try ago), this worker is the one that cannot reach it,
// so it is taken away before the next try (the page registers a fresh one once it loads);
// when it is not, the worker stays (it holds the offline start) and the page tries again
function retryPage(err) {
  const probe = new URL('api/ping', self.registration.scope).href;
  return '<!doctype html><html style="background:#000;color-scheme:dark"><meta charset="utf-8">' +
    '<meta name="color-scheme" content="dark"><meta name="viewport" content="width=device-width,initial-scale=1,' +
    'maximum-scale=1,user-scalable=no,viewport-fit=cover">' +
    // like the game page: nothing here pans or zooms
    '<style>html,body{margin:0;width:100%;height:100%;overflow:hidden;position:fixed;touch-action:none;' +
    'overscroll-behavior:none;-webkit-text-size-adjust:100%;text-size-adjust:100%}' +
    // and nothing is selected, dragged or long pressed into a callout
    'html,body,*{-webkit-user-select:none;user-select:none;-webkit-touch-callout:none;-webkit-tap-highlight-color:transparent}</style>' +
    '<script>document.addEventListener("touchmove",function(e){e.preventDefault()},{passive:false});' +
    '["gesturestart","gesturechange","gestureend","dblclick","selectstart","contextmenu","dragstart"].forEach(function(t){document.addEventListener(t,' +
    'function(e){e.preventDefault()},{passive:false})});' +
    'addEventListener("wheel",function(e){if(e.ctrlKey||e.metaKey)e.preventDefault()},{passive:false});' +
    'document.addEventListener("selectionchange",function(){var s=document.getSelection();if(s&&s.rangeCount)s.removeAllRanges()})</script>' +
    '<body style="margin:0;background:#000;color:#8cc3c9;font:16px system-ui;display:flex;flex-direction:column;' +
    'align-items:center;justify-content:center;height:100%;box-sizing:border-box;padding:16px">the game server cannot be reached, trying again…' +
    (DEBUG ? '<div id="why" style="font:11px ui-monospace,monospace;color:#777;margin-top:12px;max-width:90vw">' +
      String(err && (err.message || err) || '').replace(/[<&]/g, ' ') + '</div>' : '') +
    // a certificate the browser hasn't accepted fails just like a server that is down, and only a
    // page opened past this worker can ask about it
    '<a href="?direct=1" style="color:#fff;margin-top:16px;padding:12px;-webkit-touch-callout:none">show error page</a>' +
    '<script>setTimeout(function () {' +
    'var ss; try { ss = sessionStorage; } catch (e) {}' +
    'fetch(' + JSON.stringify(probe) + ' + "?" + Date.now(), { cache: "no-store" }).then(function () {' +
    // a server that just came back gets one more try through the worker first
    'var now = Date.now(), last = ss ? +ss.getItem("swUp") || 0 : 0;' +
    'if (ss) ss.setItem("swUp", now);' +
    'if (ss && now - last > 30000) return;' +
    'var sw = navigator.serviceWorker;' +
    'return (sw ? sw.getRegistrations().then(function (rs) { return Promise.all(rs.map(function (r) { return r.unregister(); })); }) : null);' +
    '}, function () { if (ss) ss.removeItem("swUp"); }).catch(function () {}).then(function () { location.reload(); });' +
    '}, 2000)</script>';
}

// what every answer ends in when neither the network nor the cache has it: never nothing (an
// empty answer makes safari refuse the page outright, "returned response is null")
function unreachable(req, err) {
  if (req.mode === 'navigate')
    return new Response(retryPage(err), { status: 503, headers: { 'Content-Type': 'text/html; charset=utf-8' } });
  return new Response('', { status: 504, statusText: 'unreachable' });
}

// the network, again plainly after a pause if a try failed or the server was busy (four tries), then
// the cache, then unreachable(); a failure names the url, the first error and the last (the debug retry
// page shows them)
function why(e) { return e && (e.name ? e.name + ': ' : '') + (e.message || e); }
function fresh(req, opts) {
  let first = null;
  return (function attempt(n) {
    const last = n >= 3 || (req.signal && req.signal.aborted);
    return fetch(n ? req.url : req, n ? { credentials: 'same-origin', cache: 'no-store' } : opts).then((r) => {
      if (!busy(r) || last) return r;
      return pause(n, r).then(() => attempt(n + 1));
    }, (e) => {
      first = first || e;
      if (last) throw new Error(req.url + ': ' + why(first) + ' / again: ' + why(e));
      return pause(n).then(() => attempt(n + 1));
    });
  })(0);
}
// a data answer into the cache only whole. c: DATA for an index or a manifest (no stored path, no part of the size)
function keepData(c, req, r, stored) {
  return Promise.all([r.arrayBuffer(), sizeOf(stored)]).then(([buf, size]) => {
    if (!whole(r, buf, size)) return;
    const kept = (h) => new Response(buf, { status: r.status, statusText: r.statusText, headers: h });
    if (!stored) return c.put(req, kept(r.headers));
    // counted, its bytes on it for the page's count (the answer's own length is the packed one's when it came packed)
    const h = new Headers(r.headers);
    h.set('X-Bytes', String(buf.byteLength));
    return Size.put(req, kept(h), buf.byteLength);
  }).catch(() => {});
}
function answer(req, p) {
  return p.then((r) => r || unreachable(req), (e) => unreachable(req, e)).then(isolated);
}

// a debug build's scripts and wasm come as ?v=<content hash>: that url is those bytes for good, so
// once here it is not asked for again, and a new hash replaces the file's old entry
function hashed(req, url, path) {
  return caches.open(DEBUG_FILES).then((c) => c.match(req.url).then((hit) => hit || fresh(req, { cache: 'no-store' }).then((r) => {
    if (r.ok && r.status === 200) {
      const copy = r.clone();
      keepSound(c, req.url, copy, path, url.searchParams.get('v'))
        .then(() => c.keys())
        .then((ks) => Promise.all(ks.filter((k) => new URL(k.url).pathname === url.pathname && k.url !== req.url).map((k) => c.delete(k))))
        .catch(() => {});
    }
    return r;
  })));
}

self.addEventListener('fetch', (e) => {
  const req = e.request;
  // only GETs are this worker's
  if (req.method !== 'GET') return;
  const url = new URL(req.url);
  if (url.origin !== location.origin) return;
  // the page's second try of an engine file that would not compile: past every cache
  if (url.searchParams.has('fresh')) return;
  // the retry page's link: straight to the network, the one way safari shows its certificate warning
  if (req.mode === 'navigate' && url.searchParams.has('direct')) return;
  const path = url.pathname.slice(new URL(self.registration.scope).pathname.length);
  // the retry page's probe (api/ping: any answer, a 404 too, says the host is up), and the prebuilt packs: the
  // page reads them itself and caches the files inside
  if (path.startsWith('api/') || PACK_PATH.test(path)) return;
  // the index and the manifest name the hashes: fresh when online, the cached ones when not
  if (INDEX_PATH.test(path)) {
    // a network that does not answer within 4 s gives way to the cached copy (when there is one)
    e.respondWith(answer(req, caches.open(DATA).then((c) => {
      // the copy for the cache is written before the worker may stop (waitUntil)
      const net = fresh(req, { cache: 'no-store' }).then((r) => {
        if (r.ok) {
          const kept = keepData(c, req, r.clone()).then(() => { sizes = null; });
          try { e.waitUntil(kept); } catch (err) {}
        }
        return r;
      });
      const cached = () => c.match(req, { ignoreSearch: true });
      const slow = new Promise((res) => setTimeout(res, 4000)).then(cached).then((hit) => hit || net);
      return Promise.race([net, slow]).catch(() => cached());
    })));
    return;
  }
  if (path.startsWith('data/')) {
    e.respondWith(answer(req, Size.match(req).then((hit) => hit || fresh(req).then((r) => {
      const stored = decodeURIComponent(path.slice(5));
      r = counted(r, stored);
      if (r.ok && r.status === 200) keepData(null, req, r.clone(), stored);
      return r;
    }))));
    return;
  }
  if (req.mode === 'navigate') {
    // the page itself: fresh when online, the cached one when not
    e.respondWith(answer(req, fresh(req).catch((err) => caches.match('index.html', { cacheName: SHELL })
      .then((hit) => hit || Promise.reject(err)))));
    return;
  }
  if (DEBUG) {
    const v = url.searchParams.get('v');
    e.respondWith(answer(req, v ? hashed(req, url, path) : fresh(req, { cache: 'no-store' })));
    return;
  }
  e.respondWith(answer(req, caches.match(req, { cacheName: SHELL, ignoreSearch: true })
    .then((hit) => hit || fresh(req).then((r) => {
      if (r.ok && r.status === 200) {
        const copy = r.clone();
        caches.open(SHELL).then((c) => keepSound(c, path, copy, path)).catch(() => {});
      }
      return r;
    }))));
});
