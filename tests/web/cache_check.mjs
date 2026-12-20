// the web build against a browser cache in odd states, in a headless chrome over cdp. not run by
// ctest (it needs chrome and a built dist); run it by hand after web changes:
//   chrome --headless=new --remote-debugging-port=9444 --user-data-dir=/tmp/cc about:blank &
//   node tests/web/cache_check.mjs --cdp 9444 --port 8790 --dist build/web/dist [--old DIR ...]
// one fresh browser profile per case, the same origin throughout:
//   upgrade    each --old build (a dist of an earlier commit) visited twice, then the new one
//              three times (the old service worker and caches are taken over)
//   partial    a third of the cached files deleted between two visits
//   cut        the server killed while a bundle streams (slow network), started again, reload
//   offline    a visit, the server stopped, a visit
//   static     no api (plain static server): the packs, then single GETs
// a case fails on a page exception, a crash, an abort message, or a visit that never gets
// past the first scene
import { spawn } from 'child_process';
import path from 'path';
import { fileURLToPath } from 'url';

if (process.argv.includes('--help') || process.argv.includes('-h')) {
  console.log(`usage: node tests/web/cache_check.mjs [--cdp PORT] [--port PORT] [--dist DIR] [--old DIR]...
the web build against a browser cache in odd states, in a headless chrome. not in ctest.

  --cdp PORT   chrome's debugging port (default 9444)
  --port PORT  the port served on (default 8790)
  --dist DIR   the build (default build/web/dist)
  --old DIR    a dist of an earlier commit, for the upgrade case; repeatable
  -h, --help  this text

example:
  chrome --headless=new --remote-debugging-port=9444 --user-data-dir=/tmp/cc about:blank &
  node tests/web/cache_check.mjs --cdp 9444 --port 8790 --dist build/web/dist`);
  process.exit(0);
}
const args = process.argv.slice(2);
const opt = (k, d) => (args.includes(k) ? args[args.indexOf(k) + 1] : d);
const cdp = opt('--cdp', '9444'), port = +opt('--port', '8790');
const here = path.dirname(fileURLToPath(import.meta.url));
const dist = path.resolve(opt('--dist', path.join(here, '../../build/web/dist')));
const olds = args.flatMap((a, i) => (a === '--old' ? [path.resolve(args[i + 1])] : []));
const serve = path.join(here, '../../tools/serve.py');
const query = 'game=rikn&trace&speed=20&events=200:move:687,230;205:down;208:up';
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));

let server = null;
async function host(dir, staticOnly) {
  if (server) {
    server.kill();
    await new Promise((r) => server.once('exit', r));
    server = null;
  }
  if (!dir) return;
  server = staticOnly
    ? spawn('python3', ['-m', 'http.server', String(port), '--bind', '127.0.0.1', '--directory', dir], { stdio: 'ignore' })
    : spawn('python3', [serve, String(port), dir], { stdio: 'ignore' });
  for (let i = 0; i < 100; i++) {
    try {
      await fetch(`http://127.0.0.1:${port}/data/index.txt`);
      return;
    } catch (e) {
      await sleep(100);
    }
  }
  throw new Error('server did not start');
}

const ver = await (await fetch(`http://127.0.0.1:${cdp}/json/version`)).json();
const ws = new WebSocket(ver.webSocketDebuggerUrl);
await new Promise((r) => (ws.onopen = r));
let id = 0;
const pending = new Map(), handlers = [];
ws.onmessage = (ev) => {
  const m = JSON.parse(ev.data);
  if (m.id && pending.has(m.id)) {
    pending.get(m.id)(m);
    pending.delete(m.id);
  } else handlers.forEach((h) => h(m));
};
const send = (method, params = {}, sessionId) =>
  new Promise((r) => {
    const i = ++id;
    pending.set(i, r);
    ws.send(JSON.stringify({ id: i, method, params, sessionId }));
  });

async function browser() {
  const { result: { browserContextId } } = await send('Target.createBrowserContext', { disposeOnDetach: true });
  const { result: { targetId } } = await send('Target.createTarget', { url: 'about:blank', browserContextId });
  const { result: { sessionId } } = await send('Target.attachToTarget', { targetId, flatten: true });
  const b = { log: [], sessionId, targetId, browserContextId };
  handlers.push((m) => {
    if (m.sessionId !== sessionId) return;
    if (m.method === 'Runtime.consoleAPICalled') b.log.push(m.params.args.map((a) => a.value ?? a.description).join(' '));
    if (m.method === 'Runtime.exceptionThrown') b.log.push('EXC ' + (m.params.exceptionDetails.exception?.description || m.params.exceptionDetails.text));
    if (m.method === 'Inspector.targetCrashed') b.log.push('CRASHED');
  });
  await send('Runtime.enable', {}, sessionId);
  await send('Inspector.enable', {}, sessionId);
  await send('Network.enable', {}, sessionId);
  b.eval = async (e) => (await send('Runtime.evaluate', { expression: e, returnByValue: true, awaitPromise: true }, sessionId)).result?.result?.value;
  b.net = (o) => send('Network.emulateNetworkConditions', { offline: false, latency: 0, downloadThroughput: -1, uploadThroughput: -1, ...o }, sessionId);
  b.close = async () => {
    await send('Target.closeTarget', { targetId });
    await send('Target.disposeBrowserContext', { browserContextId }).catch(() => {});
  };
  return b;
}

let failures = 0;
// a visit: navigate, wait, judge what the page logged
async function visit(b, label, secs = 12, wantScene = true) {
  b.log = [];
  await send('Page.navigate', { url: `http://127.0.0.1:${port}/?${query}` }, b.sessionId);
  await sleep(secs * 1000);
  const scenes = b.log.filter((l) => l.startsWith('scene ')).map((l) => l.slice(6));
  const bad = b.log.filter((l) => /^EXC|CRASHED|abort|RuntimeError|cannot boot|game data folder not found/i.test(l));
  const ok = !bad.length && (!wantScene || scenes.length >= 2);
  if (!ok) failures++;
  console.log(`${ok ? 'ok  ' : 'FAIL'} ${label}: scenes ${scenes.join(' ') || '-'}`);
  for (const l of bad.slice(0, 6)) console.log('       ', l.slice(0, 240));
  for (const l of b.log.filter((l) => l.startsWith('bundle: ') && / files: /.test(l)).slice(0, 3)) console.log('       ', l.slice(0, 160));
  return b.log;
}

try {
  // upgrade
  {
    const b = await browser();
    for (const o of olds) {
      await host(o);
      await visit(b, 'upgrade: old ' + path.basename(path.dirname(o)) + '/' + path.basename(o) + ' 1');
      await visit(b, 'upgrade: old 2');
    }
    await host(dist);
    for (let i = 1; i <= 3; i++) await visit(b, 'upgrade: new ' + i);
    await b.close();
  }
  // partial
  {
    const b = await browser();
    await host(dist);
    await visit(b, 'partial: first');
    const n = await b.eval(`(async () => { const c = await caches.open('data-files'); const k = await c.keys();
      for (let i = 0; i < k.length; i += 3) await c.delete(k[i]); return k.length; })()`);
    await visit(b, `partial: a third of ${n} entries gone`);
    await b.close();
  }
  // cut
  {
    const b = await browser();
    await host(dist);
    await b.net({ latency: 20, downloadThroughput: 256 * 1024 });
    b.log = [];
    await send('Page.navigate', { url: `http://127.0.0.1:${port}/?${query}` }, b.sessionId);
    await sleep(4000);
    await host(null);
    await sleep(2000);
    await host(dist);
    await b.net({});
    await visit(b, 'cut: reload after the server died mid-bundle', 25);
    await b.close();
  }
  // offline
  {
    const b = await browser();
    await host(dist);
    await visit(b, 'offline: online first');
    await visit(b, 'offline: second online');
    await host(null);
    await visit(b, 'offline: server gone');
    await b.close();
  }
  // static
  {
    const b = await browser();
    await host(dist, true);
    const log = await visit(b, 'static: no api');
    if (!log.some((l) => /no bundle api/.test(l))) {
      failures++;
      console.log('FAIL static: the page did not notice the missing api');
    }
    await b.close();
  }
} finally {
  await host(null);
  ws.close();
}
console.log(failures ? `${failures} failed` : 'cache check: all clean');
process.exit(failures ? 1 : 0);
