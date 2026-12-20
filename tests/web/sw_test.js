// every answer the service worker gives must be a response, never nothing: safari refuses a
// page whose worker answered with null ("returned response is null")
// usage: node tests/web/sw_test.js [path to sw.js]
'use strict';
if (process.argv.includes('--help') || process.argv.includes('-h')) {
  console.log(`usage: node tests/web/sw_test.js [SW_JS]
every answer the service worker gives must be a response (default web/sw.js). ctest runs it as
web_service_worker.

  -h, --help  this text

example:
  node tests/web/sw_test.js build/web/dist/sw.js`);
  process.exit(0);
}
const fs = require('fs');
const path = require('path');
const assert = require('assert');

const src = fs.readFileSync(process.argv[2] || path.join(__dirname, '../../web/sw.js'), 'utf8');

// what the fake network answers: a wasm starts as one (the worker caches no other), named by its path only
// so a debug url's ?v= can be the real hash of it
function netBody(url) {
  const u = new URL(url, 'http://h/');
  if (/\.wasm$/.test(u.pathname)) return Buffer.concat([Buffer.from([0, 0x61, 0x73, 0x6d, 1, 0, 0, 0]), Buffer.from('net:' + u.origin + u.pathname)]);
  return 'net:' + url;
}
const sha = (b) => require('crypto').createHash('sha1').update(b).digest('hex').slice(0, 12);

// brokenAdd: a path whose first fetches fail (brokenTimes of them, default 5)
function makeWorker(debug, net, cached, brokenAdd, badBody, brokenTimes = 5) {
  const handlers = {};
  const added = [];
  const fetched = [];
  const told = [];  // what the windows were told
  const store = new Map();  // cache name -> Map(url -> body)
  for (const [name, entries] of Object.entries(cached)) store.set(name, new Map(entries));
  const cacheObj = (name) => {
    if (!store.has(name)) store.set(name, new Map());
    const m = store.get(name);
    const key = (r) => (typeof r === 'string' ? new URL(r, 'http://h/').href : r.url).split(debug ? '\0' : '\0')[0];
    return {
      match: async (r, o) => { let k = key(r); if (o && o.ignoreSearch) k = k.split('?')[0]; return m.has(k) ? new Response(m.get(k)) : undefined; },
      put: async (r, res) => { m.set(key(r), Buffer.from(await res.arrayBuffer())); },
      keys: async () => [...m.keys()].map((url) => ({ url })),
      delete: async (r) => m.delete(key(r)),
      addAll: async (rs) => { for (const r of rs) added.push(new URL(r.url, 'http://h/').pathname); },
      add: async (r) => {
        const u = new URL(r.url, 'http://h/');
        if (u.pathname === brokenAdd) throw new TypeError('Load failed');
        added.push(u.pathname);
        m.set(u.href, 'index');
      },
    };
  };
  const caches = {
    open: async (n) => cacheObj(n),
    match: async (r, o) => {
      const names = o && o.cacheName ? [o.cacheName] : [...store.keys()];
      for (const n of names) { const hit = await cacheObj(n).match(r, o); if (hit) return hit; }
      return undefined;
    },
    keys: async () => [...store.keys()],
    delete: async (n) => store.delete(n),
  };
  const fetch = async (r) => {
    if (r.url && /\/?game(-mt)?\.(js|wasm)$/.test(r.url)) added.push(new URL(r.url, 'http://h/').pathname);
    fetched.push(typeof r === 'string' ? r : r.url);
    if (!net) throw new TypeError('Load failed');
    if (brokenAdd && new URL(typeof r === 'string' ? r : r.url, 'http://h/').pathname === brokenAdd && brokenTimes-- > 0) throw new TypeError('Load failed');
    const url = typeof r === 'string' ? r : r.url;
    const body = badBody ? badBody(url) : netBody(url);
    return new Response(body, { status: 200, headers: { 'Content-Length': String(Buffer.byteLength(body)) } });
  };
  const self = {
    addEventListener: (t, f) => { handlers[t] = f; },
    registration: { scope: 'http://h/' },
    clients: { matchAll: async () => [{ postMessage: (m) => told.push(m) }], claim: async () => {} },
    skipWaiting: async () => {},
  };
  const location = new URL(debug ? 'http://h/sw.js?debug=1' : 'http://h/sw.js');
  // the pauses between tries, short for the test
  const code = src.replace(/const RETRY_MS = \d+;/, 'const RETRY_MS = 1;').replace(/@VERSION@/g, 'v1').replace(/@DATAVERSION@/g, 'd1').replace(/@INDEXES@/g, '["data/index.txt","data/manifest.txt"]');
  class Request { constructor(url) { this.url = new URL(url, 'http://h/').href; } }
  // the worker's own script of the data caches (web/cachesize.js), over the same fake caches
  self.caches = caches;
  const importScripts = (f) => new Function('self', fs.readFileSync(path.join(__dirname, '../../web', f), 'utf8'))(self);
  new Function('self', 'caches', 'fetch', 'location', 'Request', 'importScripts', code)(self, caches, fetch, location, Request, importScripts);
  return { handlers, store, added, fetched, told };
}

async function ask(w, url, opts = {}) {
  const req = { url: new URL(url, 'http://h/').href, method: opts.method || 'GET', mode: opts.mode || 'cors', headers: new Headers(opts.headers || {}) };
  let p = null;
  w.handlers.fetch({ request: req, respondWith: (x) => { p = x; } });
  if (!p) return null;  // not answered: the browser goes to the network itself
  return await p;
}

(async () => {
  let n = 0;
  for (const debug of [false, true])
    for (const net of [true, false])
      for (const cachedIndex of [false, true]) {
        const cached = cachedIndex ? { 'shell-v1': [['http://h/index.html', 'cached page'], ['http://h/game.js', 'cached js']], 'data-files-2': [['http://h/data/index.txt', 'cached idx'], ['http://h/data/a.ann', 'ann']] } : {};
        const w = makeWorker(debug, net, cached);
        const cases = [
          ['http://h/', { mode: 'navigate' }],
          ['http://h/index.html?scene=x', { mode: 'navigate' }],
          ['http://h/game.js?v=123', {}],
          ['http://h/game-mt.wasm', {}],
          ['http://h/data/index.txt', {}],
          ['http://h/data/manifest.txt', {}],
          ['http://h/data/a.ann', {}],
          ['http://h/data/missing.ogg', {}],
          ['http://h/data/a.ann', { headers: { Range: 'bytes=0-10' } }],
          ['http://h/sw.js', {}],
        ];
        for (const [u, o] of cases) {
          const r = await ask(w, u, o);
          assert.ok(r instanceof Response, `debug=${debug} net=${net} cached=${cachedIndex} ${u}: got ${r}`);
          if (o.mode === 'navigate' && !net && !(cachedIndex && !debug && cached['shell-v1']))
            assert.ok(r.status === 503 || r.status === 200, 'navigation offline gives the retry page or the cached one');
          n++;
        }
        // not answered at all: POST, the retry page's probe (api/), packs, another origin
        assert.strictEqual(await ask(w, 'http://h/api/bundle', { method: 'POST' }), null);
        assert.strictEqual(await ask(w, 'http://h/api/scene?name=X'), null);
        assert.strictEqual(await ask(w, 'http://h/data/packs/ARCADE.bmb'), null);
        assert.strictEqual(await ask(w, 'https://other.example/x.js'), null);
      }
  // the retry page: a worker that cannot fetch while the server is up must never keep the game
  // away (it is unregistered), and a server that is down must not lose the worker or stop the
  // retries (seen on ios: the old page unregistered on every try, and safari's own error page
  // never tried again)
  for (const debug of [false, true]) {
    const wd = makeWorker(debug, false, {});
    const rp = await ask(wd, 'http://h/', { mode: 'navigate' });
    const html = await rp.text();
    assert.strictEqual(rp.status, 503);
    if (debug) assert.ok(/http:\/\/h\/: TypeError: Load failed \/ again: TypeError: Load failed/.test(html),
      'a debug retry page names the url and both fetch errors');
    // the last script is the retry logic; the first one only keeps the page from panning or zooming
    const scripts = [...html.matchAll(/<script>([\s\S]*?)<\/script>/g)].map((m) => m[1]);
    const script = scripts[scripts.length - 1];
    assert.ok(/user-scalable=no/.test(html) && /touchmove/.test(scripts[0]) && /gesturestart/.test(scripts[0]),
      'the retry page neither pans nor zooms');
    // one tab's session storage across the reloads; the server's state on each try
    const store = new Map();
    const session = { getItem: (k) => (store.has(k) ? store.get(k) : null), setItem: (k, v) => store.set(k, String(v)), removeItem: (k) => store.delete(k) };
    let clock = 100000;
    const runPage = async (serverUp) => {
      const log = [];
      let timer = null;
      const env = {
        setTimeout: (f) => { timer = f; },
        Date: { now: () => clock },
        sessionStorage: session,
        fetch: async (u) => {
          log.push('probe ' + u.split('?')[0]);
          // the probe must go past the worker, or a worker that cannot fetch answers it too
          assert.strictEqual(await ask(wd, u), null, 'the probe is not answered by the worker');
          if (!serverUp) throw new TypeError('Load failed');
          return { status: 404 };
        },
        navigator: { serviceWorker: { getRegistrations: async () => [{ unregister: async () => { log.push('unregister'); } }] } },
        location: { reload: () => log.push('reload'), replace: (u) => log.push('go ' + u) },
      };
      new Function(...Object.keys(env), script)(...Object.values(env));
      assert.ok(timer, 'the retry page waits before trying again');
      timer();
      for (let i = 0; i < 20 && log[log.length - 1] !== 'reload'; i++) await new Promise((r) => setImmediate(r));
      clock += 2500;
      return log.join(', ');
    };
    const probe = 'probe http://h/api/ping';
    // server down: the worker stays and the page keeps trying
    assert.strictEqual(await runPage(false), probe + ', reload', `debug=${debug} down`);
    assert.strictEqual(await runPage(false), probe + ', reload', `debug=${debug} still down`);
    // and it never leaves by itself: the link is for that
    assert.strictEqual(await runPage(false), probe + ', reload', `debug=${debug} down again`);
    // the server is back: one more try through the worker
    assert.strictEqual(await runPage(true), probe + ', reload', `debug=${debug} back`);
    // the server answers the page but the worker still cannot reach it: the worker goes
    assert.strictEqual(await runPage(true), probe + ', unregister, reload', `debug=${debug} worker stuck`);
    // much later the same tab sees the retry page again: the worker gets its one try again
    clock += 60000;
    assert.strictEqual(await runPage(true), probe + ', reload', `debug=${debug} later`);
  }
  // a page answered from the network carries the isolation headers
  const w = makeWorker(false, true, {});
  const r = await ask(w, 'http://h/', { mode: 'navigate' });
  assert.strictEqual(r.headers.get('Cross-Origin-Embedder-Policy'), 'require-corp');
  // the install downloads one wasm, the one this browser runs
  const wi = makeWorker(false, true, {});
  let installed = null;
  wi.handlers.install({ waitUntil: (p) => { installed = p; } });
  await installed;
  assert.deepStrictEqual(wi.added.filter((f) => f.endsWith('.wasm')), ['/game-mt.wasm'], 'one wasm is precached');
  assert.ok(wi.added.includes('/game-mt.js') && !wi.added.includes('/game.js'), 'and its script');
  // every download of the install is told to the page with its bytes and length, the small ones and the indexes too
  for (const f of ['game-mt.wasm', 'bundle.js', 'index.html', 'data/index.txt', 'data/manifest.txt']) {
    const m = wi.told.filter((x) => x.loading === f).pop();
    assert.ok(m && m.loaded > 0 && m.loaded === m.total, 'the page is told of ' + f + ': ' + JSON.stringify(m));
  }
  // both kinds of worker keep the indexes (a first visit's page asked before the worker controlled
  // it), and an index that fails its first five tries is tried on: the install ends only with all of them
  for (const debug of [false, true]) {
    const wx = makeWorker(debug, true, {}, '/data/index.txt');
    let inst = null;
    wx.handlers.install({ waitUntil: (p) => { inst = p; } });
    await inst;
    assert.deepStrictEqual([...wx.store.get('data-files-2').keys()].sort(), ['http://h/data/index.txt', 'http://h/data/manifest.txt'], `debug=${debug} every index kept`);
    assert.strictEqual(wx.fetched.filter((u) => /data\/index\.txt$/.test(u)).length, 6, `debug=${debug} five failures, then the index`);
    if (debug) assert.ok(!wx.added.some((f) => f.endsWith('.wasm')), 'a debug worker keeps no wasm');
  }
  // a debug worker: a file named by its hash comes once, a new hash once more and takes its place,
  // and what names no hash stays fresh
  const wh = makeWorker(true, true, {});
  const settle = async () => { for (let i = 0; i < 40; i++) await new Promise((res) => setImmediate(res)); };
  const ha = sha(netBody('http://h/game.wasm'));
  assert.strictEqual((await ask(wh, 'http://h/game.wasm?v=' + ha)).status, 200);
  await settle();
  await ask(wh, 'http://h/game.wasm?v=' + ha);
  assert.strictEqual(wh.fetched.length, 1, 'the same hash comes from the cache');
  // a hash the bytes are not (a new file under the old page's name, mid rebuild): answered, never kept
  await ask(wh, 'http://h/game.wasm?v=0123456789ab');
  await settle();
  assert.strictEqual(wh.fetched.length, 2, 'a new hash from the network');
  assert.deepStrictEqual([...wh.store.get('debug-files').keys()], ['http://h/game.wasm?v=' + ha], 'a wrong hash is not cached');
  await ask(wh, 'http://h/game.wasm?v=0123456789ab');
  assert.strictEqual(wh.fetched.length, 3, 'and asked for again');
  const hj = sha(netBody('http://h/game.js?v=x'));
  await ask(wh, 'http://h/game.js?v=' + hj);
  await settle();
  assert.ok(![...wh.store.get('debug-files').keys()].includes('http://h/game.js?v=' + hj), 'body names its own url, so not that hash');
  await ask(wh, 'http://h/game.wasm');
  await ask(wh, 'http://h/game.wasm');
  assert.strictEqual(wh.fetched.length, 6, 'no hash: always fresh');
  // a wasm the install did not fetch is downloaded once, then answered from the cache
  const wm = makeWorker(false, true, {});
  assert.strictEqual((await ask(wm, 'http://h/game.wasm')).status, 200);
  for (let i = 0; i < 20 && !wm.store.get('shell-v1').size; i++) await new Promise((res) => setImmediate(res));
  assert.ok(Buffer.from(await (await ask(wm, 'http://h/game.wasm')).arrayBuffer()).equals(netBody('http://h/game.wasm')));
  assert.strictEqual(wm.fetched.length, 1, 'the second answer comes from the cache');
  // an empty or cut wasm (a host rebuilt mid download) is handed on but never cached
  for (const bad of [() => '', () => 'net:<html>not found</html>']) {
    const wb = makeWorker(false, true, {}, undefined, bad);
    await ask(wb, 'http://h/game.wasm');
    await settle();
    assert.ok(!(wb.store.get('shell-v1') || new Map()).size, 'a wasm that is not one is not cached');
  }
  // the page's second try of a wasm that would not compile goes past the worker
  assert.strictEqual(await ask(makeWorker(false, true, {}), 'http://h/game.wasm?v=1&fresh=2'), null);
  // the retry page's link goes past the worker, and the page has one
  const wn = makeWorker(false, false, {});
  assert.strictEqual(await ask(wn, 'http://h/?direct=1', { mode: 'navigate' }), null, 'direct is not answered');
  const down = await ask(wn, 'http://h/', { mode: 'navigate' });
  const downText = await down.text();
  assert.ok(/href="\?direct=1"[^>]*>show error page</.test(downText), 'the retry page has the link');
  assert.ok(downText.indexOf('show error page') > downText.indexOf('trying again'), 'under the message');
  console.log(`sw_test: ${n} answers, all responses`);
})().catch((e) => { console.error(e); process.exit(1); });
