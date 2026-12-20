// a static server for the dist over a line that fails the way a phone's does: of the GETs it drops
// the connection, answers 429 and 503 (with a Retry-After) and 500, cuts the body under its
// Content-Length, sends a short body that says it is whole (only where the page knows the size: a
// file of an index, the page's scripts and wasm, the indexes), gives a false 404 for a file that is
// there, or stops in the middle (--stalls of them). the page itself (the navigation) always comes,
// and no url fails more than --streak times in a row, except one --hold names
//   node tests/web/flaky_serve.js DIST [PORT] [--rate 0.25] [--seed 1] [--streak 3] [--stalls 0]
//        [--hold path:n] [--log]
// GET /__stats: what was sent and failed, as json (never fails itself)
'use strict';
if (process.argv.includes('--help') || process.argv.includes('-h')) {
  console.log(`usage: node tests/web/flaky_serve.js DIST [PORT] [options]
serves DIST over a line that fails: dropped connections, 429 / 503 with Retry-After, 500, bodies cut
under their length, short bodies that say they are whole, false 404s, stalls. default port 8794.

  --rate R       the share of GETs that fail (default 0.25)
  --seed N       the random sequence (default 1)
  --streak N     no url fails more than N times in a row (default 3)
  --stalls N     at most N answers stop moving in the middle (default 0)
  --hold P:N     the url path P fails N times in a row first (the page's note shows)
  --log          each request and fault on stderr
  -h, --help     this text

GET /__stats answers what was sent and how it failed, as json.

example:
  node tests/web/flaky_serve.js build/web/dist 8794 --rate 0.3 --hold /game.wasm:7`);
  process.exit(0);
}
const fs = require('fs');
const http = require('http');
const path = require('path');

const argv = process.argv.slice(2);
const opt = (k, d) => { const i = argv.indexOf(k); return i >= 0 ? argv[i + 1] : d; };
const plain = argv.filter((a, i) => !a.startsWith('--') && !(i && argv[i - 1].startsWith('--') && !['--log'].includes(argv[i - 1])));
const DIST = path.resolve(plain[0] || 'build/web/dist');
const PORT = +(plain[1] || 8794);
const RATE = +opt('--rate', 0.25), STREAK = +opt('--streak', 3), LOG = argv.includes('--log');
let stallsLeft = +opt('--stalls', 0);
const holds = {};
for (let i = 0; i < argv.length; i++) if (argv[i] === '--hold') { const [p, n] = argv[i + 1].split(':'); holds[p] = +n; }

// a small fixed random sequence (mulberry32)
let seed = +opt('--seed', 1) >>> 0;
function rnd() {
  seed = (seed + 0x6d2b79f5) >>> 0;
  let t = seed;
  t = Math.imul(t ^ (t >>> 15), t | 1);
  t ^= t + Math.imul(t ^ (t >>> 7), t | 61);
  return ((t ^ (t >>> 14)) >>> 0) / 4294967296;
}

// what the page knows the size of: every file an index names, the indexes, the page's scripts and wasm
const sized = new Set(['/noswipe.js', '/launcher.js', '/savemigrate.js', '/savequeue.js', '/inflate.js', '/cachesize.js', '/bundle.js', '/saves.js',
  '/joystick.js', '/tilemenu.js', '/disc.js', '/audioout.js', '/game.js', '/game.wasm', '/game-mt.js', '/game-mt.wasm']);
const dataDir = path.join(DIST, 'data');
for (const d of fs.existsSync(dataDir) ? fs.readdirSync(dataDir) : []) {
  for (const f of ['index.txt', 'manifest.txt']) if (fs.existsSync(path.join(dataDir, d, f))) sized.add('/data/' + d + '/' + f);
  const idx = path.join(dataDir, d, 'index.txt');
  if (!fs.existsSync(idx)) continue;
  for (const l of fs.readFileSync(idx, 'utf8').split('\n')) { const c = l.split('\t'); if (c.length >= 3) sized.add('/data/' + c[1]); }
}

const TYPES = { '.html': 'text/html; charset=utf-8', '.js': 'text/javascript', '.wasm': 'application/wasm', '.json': 'application/json',
  '.webmanifest': 'application/manifest+json', '.png': 'image/png', '.webp': 'image/webp', '.ogg': 'audio/ogg', '.txt': 'text/plain; charset=utf-8' };
const stats = { requests: 0, faults: 0, kinds: {} };
const inRow = {};
function fault(kind) { stats.faults++; stats.kinds[kind] = (stats.kinds[kind] || 0) + 1; }

const srv = http.createServer((req, res) => {
  const u = new URL(req.url, 'http://x');
  let p = decodeURIComponent(u.pathname);
  const head = { 'Cache-Control': 'no-store, must-revalidate', 'Cross-Origin-Opener-Policy': 'same-origin',
    'Cross-Origin-Embedder-Policy': 'require-corp', 'Cross-Origin-Resource-Policy': 'same-origin' };
  if (p === '/__stats') { res.writeHead(200, { ...head, 'Content-Type': 'application/json' }); return res.end(JSON.stringify(stats)); }
  // a static host: no api
  if (req.method !== 'GET' && req.method !== 'HEAD') { req.resume(); res.writeHead(404, head); return res.end(); }
  stats.requests++;
  if (p.endsWith('/')) p += 'index.html';
  const file = path.join(DIST, p);
  const there = file.startsWith(DIST) && fs.existsSync(file) && fs.statSync(file).isFile();
  // the page itself, the debug build's stall reports and the retry page's probe never fail
  const spared = p === '/index.html' || p === '/stalled' || p.startsWith('/api/');
  let kind = 'ok';
  if (!spared && there) {
    if (holds[p] > 0) { holds[p]--; kind = '503'; }
    else if ((inRow[p] || 0) < STREAK && rnd() < RATE) {
      const kinds = ['drop', '429', '503', '500', 'cut', '404'];
      if (sized.has(p) || /\/packs\//.test(p)) kinds.push('short');
      if (stallsLeft > 0) kinds.push('stall');
      kind = kinds[Math.floor(rnd() * kinds.length)];
      if (kind === 'stall') stallsLeft--;
    }
  }
  inRow[p] = kind === 'ok' ? 0 : (inRow[p] || 0) + 1;
  if (LOG) console.error(req.method, req.url, there ? kind : 'missing');
  if (!there) { res.writeHead(404, head); return res.end(); }
  if (kind !== 'ok') fault(kind);
  if (kind === 'drop') return req.socket.destroy();
  if (kind === '429' || kind === '503') { res.writeHead(+kind, { ...head, 'Retry-After': '1' }); return res.end(); }
  if (kind === '500') { res.writeHead(500, head); return res.end('busy'); }
  if (kind === '404') { res.writeHead(404, head); return res.end(); }
  const body = fs.readFileSync(file);
  const type = TYPES[path.extname(p)] || 'application/octet-stream';
  if (req.method === 'HEAD') { res.writeHead(200, { ...head, 'Content-Type': type, 'Content-Length': body.length }); return res.end(); }
  const part = body.subarray(0, Math.floor(body.length * (0.2 + 0.6 * rnd())));
  if (kind === 'cut' || kind === 'stall') {
    res.writeHead(200, { ...head, 'Content-Type': type, 'Content-Length': body.length });
    res.write(part);
    if (kind === 'cut') setTimeout(() => res.destroy(), 30);
    else setTimeout(() => res.destroy(), 60000);
    return;
  }
  if (kind === 'short') { res.writeHead(200, { ...head, 'Content-Type': type, 'Content-Length': part.length }); return res.end(part); }
  res.writeHead(200, { ...head, 'Content-Type': type, 'Content-Length': body.length });
  res.end(body);
});
srv.listen(PORT, '127.0.0.1', () => { if (LOG) console.error('flaky on', PORT, DIST); });
