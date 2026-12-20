'use strict';
// a tas movie played on the page as a drop plays it, its passes' check lines compared with the desktop's
// (the .verify the desktop wrote): the same game, pass for pass, in the browser. not in ctest (a browser and a dist)
const assert = require('assert');
const fs = require('fs');
const http = require('http');
const os = require('os');
const path = require('path');
const { spawn } = require('child_process');

const argv = process.argv.slice(2);
if (argv.includes('--help') || argv.includes('-h')) {
  console.log(`usage: node tests/web/tas_e2e.js --movie FILE [options]
plays FILE on the page (dropped as a file is, web/index.html tasOpen) and compares the passes' check lines with
FILE.verify (or --verify), the desktop's. the page is served by a server of the test's own on 127.0.0.1.

  --movie FILE    the movie
  --verify FILE   the desktop's check lines (default FILE.verify)
  --dist DIR      the web build (default build/web/dist)
  --port N        the server's port (default 11371), chrome's is N + 1
  --threads       the cross-origin isolated page (the threaded build, game-mt.js)
  --fast          F7 held while it plays (fast forward)
  --game KEY      the game the page starts with before the drop (default: the movie's; launcher: the launcher; menu:
                  the launcher, the movie picked by the game's menu's "play tas recording..." and the page's picker;
                  settings: the launcher, escape's settings, their "play tas recording..." (any game's movie, the
                  picker's id "tas-any"), the header picking the game)
  --seekbar       after 300 passes the seek bar is clicked at 90% (forward), 300 passes later at 10% (back): the passes
                  after each landing compared with the desktop's
  --playkeys      after 300 passes ArrowRight (a seek 300 passes on), then Space (pause) and ArrowLeft (a pass back):
                  the passes after each landing compared with the desktop's, the page never scrolled
  --live          escape at pass 200: the game the player's from there, live, nothing recorded (no tas any more)
  --race          tab at pass 200: a race (the ghost a worker), random input, tab again, tab held 3 s; the ghosts'
                  check lines the desktop's
  --resume        at the movie's end a click on the game: the page records on from there (into NAME-fork1.tas, the
                  playback being read-only), 60 passes past the end
  --shift         shift held on the row's click (settings, menu) or on the drop: the movie plays with enhanced mode
                  forced: the page says so, its checks are not compared, nothing is
                  written; give it a strict movie
  --shot FILE     menu: the menu's picture as the page shows it (png), before its row is pressed
  --out DIR       the browser's profile (default: a new temp folder)
  -h, --help      this text

example:
  node tests/web/tas_e2e.js --movie run.tas --fast`);
  process.exit(0);
}
function opt(name, def) {
  const i = argv.indexOf('--' + name);
  return i >= 0 && i + 1 < argv.length ? argv[i + 1] : def;
}
const ROOT = path.join(__dirname, '../..');
const MOVIE = opt('movie', '');
if (!MOVIE) { console.error('--movie FILE'); process.exit(2); }
const VERIFY = opt('verify', MOVIE + '.verify');
const DIST = path.resolve(opt('dist', path.join(ROOT, 'build/web/dist')));
const PORT = +opt('port', 11371);
const CDP_PORT = PORT + 1;
const THREADS = argv.includes('--threads');
const FAST = argv.includes('--fast');
// (cdp's modifiers: 8 is shift)
const SHIFT = argv.includes('--shift');
const MODS = SHIFT ? 8 : 0;
const OUT = path.resolve(opt('out', null) || require('./tmpdirs').mkTemp('tas-e2e-'));
const CHROME = process.env.CHROME || '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome';
const BASE = 'http://127.0.0.1:' + PORT;
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const log = (...a) => console.log('[tas]', ...a);
fs.mkdirSync(OUT, { recursive: true });

const movieText = fs.readFileSync(MOVIE, 'utf8');
const game = opt('game', (movieText.match(/^game (\S+)$/m) || [])[1]);
const want = fs.readFileSync(VERIFY, 'utf8').split('\n').filter((l) => l);
const length = +(movieText.match(/^end (\d+)$/m) || [0, want.length])[1];

// the dist on 127.0.0.1 only: files as they are, ranges (the bundles' streamed reads), the isolation headers on ask
const TYPES = { '.html': 'text/html', '.js': 'text/javascript', '.mjs': 'text/javascript', '.wasm': 'application/wasm', '.json': 'application/json',
  '.css': 'text/css', '.png': 'image/png', '.webp': 'image/webp', '.svg': 'image/svg+xml', '.webmanifest': 'application/manifest+json' };
function serve() {
  const srv = http.createServer((req, res) => {
    let p = decodeURIComponent(new URL(req.url, BASE).pathname);
    if (p.endsWith('/')) p += 'index.html';
    const file = path.join(DIST, path.normalize(p).replace(/^(\.\.[/\\])+/, ''));
    if (!file.startsWith(DIST) || !fs.existsSync(file) || !fs.statSync(file).isFile()) {
      res.writeHead(404);
      return res.end();
    }
    const size = fs.statSync(file).size;
    const h = { 'Content-Type': TYPES[path.extname(file)] || 'application/octet-stream', 'Cache-Control': 'no-store', 'Accept-Ranges': 'bytes' };
    if (THREADS) Object.assign(h, { 'Cross-Origin-Opener-Policy': 'same-origin', 'Cross-Origin-Embedder-Policy': 'require-corp', 'Cross-Origin-Resource-Policy': 'same-origin' });
    const m = /^bytes=(\d+)-(\d*)$/.exec(req.headers.range || '');
    if (m) {
      const a = +m[1], b = m[2] ? Math.min(+m[2], size - 1) : size - 1;
      res.writeHead(206, Object.assign(h, { 'Content-Range': `bytes ${a}-${b}/${size}`, 'Content-Length': b - a + 1 }));
      if (req.method === 'HEAD') return res.end();
      return fs.createReadStream(file, { start: a, end: b }).pipe(res);
    }
    res.writeHead(200, Object.assign(h, { 'Content-Length': size }));
    if (req.method === 'HEAD') return res.end();
    fs.createReadStream(file).pipe(res);
  });
  return new Promise((r) => srv.listen(PORT, '127.0.0.1', () => r(srv)));
}

let server = null, chrome = null;
async function start() {
  server = await serve();
  chrome = spawn(CHROME, ['--headless=new', '--mute-audio', '--autoplay-policy=no-user-gesture-required', '--remote-debugging-address=127.0.0.1',
    '--remote-debugging-port=' + CDP_PORT, '--user-data-dir=' + path.join(OUT, 'profile'), 'about:blank'], { stdio: 'ignore' });
  for (let i = 0; i < 100; i++) {
    try {
      await (await fetch('http://127.0.0.1:' + CDP_PORT + '/json/version')).json();
      return;
    } catch (e) { await sleep(200); }
  }
  throw new Error('chrome did not start');
}

async function tab() {
  const info = await (await fetch('http://127.0.0.1:' + CDP_PORT + '/json/new?about:blank', { method: 'PUT' })).json();
  const ws = new WebSocket(info.webSocketDebuggerUrl);
  await new Promise((r, j) => { ws.onopen = r; ws.onerror = j; });
  let seq = 0;
  const waiting = new Map(), t = { lines: [], choosers: [] };
  ws.onmessage = (m) => {
    const d = JSON.parse(m.data);
    if (d.id && waiting.has(d.id)) {
      const w = waiting.get(d.id);
      waiting.delete(d.id);
      d.error ? w.rej(new Error(w.method + ': ' + d.error.message)) : w.res(d.result);
    } else if (d.method === 'Runtime.consoleAPICalled') t.lines.push(d.params.args.map((a) => a.value).join(' '));
    else if (d.method === 'Page.fileChooserOpened') t.choosers.push(d.params.backendNodeId);
    else if (d.method === 'Runtime.exceptionThrown') t.lines.push('EXC ' + ((d.params.exceptionDetails.exception || {}).description || d.params.exceptionDetails.text).slice(0, 600));
  };
  t.send = (method, params = {}) => {
    const id = ++seq;
    ws.send(JSON.stringify({ id, method, params }));
    return new Promise((res, rej) => waiting.set(id, { res, rej, method }));
  };
  t.ev = async (expr) => {
    const r = await t.send('Runtime.evaluate', { expression: expr, awaitPromise: true, returnByValue: true });
    if (r.exceptionDetails) throw new Error(expr.slice(0, 80) + ': ' + JSON.stringify(r.exceptionDetails).slice(0, 400));
    return r.result.value;
  };
  t.until = async (expr, ms, what) => {
    const t0 = Date.now();
    for (;;) {
      let v;
      try { v = await t.ev(expr); } catch (e) {}
      if (v) return v;
      if (Date.now() - t0 > ms) throw new Error('timed out: ' + (what || expr) + '\n' + t.lines.slice(-40).join('\n'));
      await sleep(250);
    }
  };
  await t.send('Page.enable');
  await t.send('Runtime.enable');
  // the page 800 x 600 at one device pixel: the picture 1:1
  await t.send('Emulation.setDeviceMetricsOverride', { width: 800, height: 600, deviceScaleFactor: 1, mobile: false });
  await t.send('Page.bringToFront');
  return t;
}

(async () => {
  await start();
  const t = await tab();
  await t.send('Page.navigate', { url: BASE + '/?nosw' + (game === 'launcher' || game === 'menu' || game === 'settings' ? '' : '&game=' + game) });
  if (game === 'launcher' || game === 'menu' || game === 'settings') await t.until(`typeof FS !== 'undefined' && !!Module.tasOpen && !!Module.zipDropOpen`, 180000, 'the launcher is up');
  else await t.until(`typeof FS !== 'undefined' && Module.gameMs > 2000 && !!Module.tasOpen`, 180000, game + ' runs');
  log('the page runs', game, THREADS ? '(threads)' : '');
  if (game === 'settings') {
    // escape opens the settings; their row pressed by a click (the page's own picker inside the press, its id 'tas-any')
    const PLACE = `(() => { const c = Module.canvas, p = Module.picture, b = c.getBoundingClientRect(), sx = b.width / p[4], sy = b.height / p[5];
      return [b.left + p[0] * sx, b.top + p[1] * sy, p[2] / 800 * sx, p[3] / 600 * sy]; })()`;
    await sleep(1000);
    for (const type of ['keyDown', 'keyUp']) await t.send('Input.dispatchKeyEvent', { type, key: 'Escape', code: 'Escape', windowsVirtualKeyCode: 27 });
    await t.until(`Module.launcherSettings && Module.launcherSettings.open && Module.launcherSettings.names.indexOf('play tas recording...') >= 0`, 5000, 'the settings with the row');
    const [ox, oy, kx, ky] = await t.ev(PLACE);
    const m = await t.ev('Object.assign({}, Module.launcherSettings)'), i = m.names.indexOf('play tas recording...'), r = m.rects.slice(4 + 4 + i * 4, 4 + 8 + i * 4);
    log('the settings:', m.names.join(' | '));
    const [px, py] = [ox + (r[0] + r[2] / 2) * kx, oy + (r[1] + r[3] / 2) * ky];
    // the picker's id seen as the page asks for it (chrome's own picker is intercepted as the input's)
    await t.ev(`(() => { const o = window.showOpenFilePicker; self.pickIds = []; if (o) window.showOpenFilePicker = (a) => { self.pickIds.push(a && a.id); return Promise.reject(Object.assign(new Error('x'), { name: 'AbortError' })); }; return 1; })()`);
    await t.send('Input.dispatchMouseEvent', { type: 'mouseMoved', x: px, y: py });
    for (const type of ['mousePressed', 'mouseReleased']) await t.send('Input.dispatchMouseEvent', { type, x: px, y: py, button: 'left', clickCount: 1, modifiers: MODS });
    await t.until('self.pickIds.length >= 1', 5000, 'the picker asked for');
    await sleep(1500);
    const ids = await t.ev('self.pickIds');
    assert.deepStrictEqual(ids, ['tas-any'], 'one picker, its id tas-any: ' + JSON.stringify(ids));
    // then the input's way (no showOpenFilePicker), the movie given to it
    await t.ev('(() => { delete window.showOpenFilePicker; window.showOpenFilePicker = undefined; return 1; })()');
    await t.send('Page.setInterceptFileChooserDialog', { enabled: true });
    t.choosers = [];
    for (const type of ['mousePressed', 'mouseReleased']) await t.send('Input.dispatchMouseEvent', { type, x: px, y: py, button: 'left', clickCount: 1, modifiers: MODS });
    for (let k = 0; k < 50 && !t.choosers.length; k++) await sleep(100);
    assert.strictEqual(t.choosers.length, 1, 'one file picker');
    await t.send('DOM.setFileInputFiles', { files: [path.resolve(MOVIE)], backendNodeId: t.choosers[0] });
  } else if (game === 'menu') {
    // the launcher's menu of the movie's game (a right click on its art), its row pressed, the file picker answered
    const g = (movieText.match(/^game (\S+)$/m) || [])[1];
    const PLACE = `(() => { const c = Module.canvas, p = Module.picture, b = c.getBoundingClientRect(), sx = b.width / p[4], sy = b.height / p[5];
      return [b.left + p[0] * sx, b.top + p[1] * sy, p[2] / 800 * sx, p[3] / 600 * sy]; })()`;
    const ART = { risp: [160, 155], riu: [400, 155], ric: [640, 155], rikn: [400, 411], rikwa: [640, 411], riwc: [160, 411] };
    const [ox, oy, kx, ky] = await t.ev(PLACE);
    const [x, y] = [ox + ART[g][0] * kx, oy + ART[g][1] * ky];
    await t.send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y });
    for (const type of ['mousePressed', 'mouseReleased']) await t.send('Input.dispatchMouseEvent', { type, x, y, button: 'right', clickCount: 1 });
    await t.until(`Module.launcherMenu && Module.launcherMenu.open && Module.launcherMenu.game === '${g}'`, 5000, g + "'s menu");
    if (opt('shot', '')) {
      // the menu as the page shows it, the picture's 800 x 600 at one page pixel each (compared with the desktop's
      // --launcher-shot --launcher-menu N)
      await sleep(500);
      const { data } = await t.send('Page.captureScreenshot', { format: 'png', clip: { x: ox, y: oy, width: 800 * kx, height: 600 * ky, scale: 1 / kx } });
      fs.writeFileSync(opt('shot', ''), Buffer.from(data, 'base64'));
      log('the menu\'s picture:', opt('shot', ''));
    }
    const names = await t.ev('Module.launcherMenu.names');
    log('the menu:', names.join(' | '));
    assert(names.includes('new tas from start') && names.includes('play tas recording...'), 'the tas rows');
    const m = await t.ev('Object.assign({}, Module.launcherMenu)'), i = m.names.indexOf('play tas recording...'), r = m.rects.slice(4 + i * 4, 8 + i * 4);
    const [px, py] = [ox + (r[0] + r[2] / 2) * kx, oy + (r[1] + r[3] / 2) * ky];
    // chromium's showOpenFilePicker: its id the game's ('tas-' + game); its chooser has no node to answer, so the
    // movie goes in by the file input's way (the picker taken away), as safari's and firefox's
    await t.ev(`(() => { self.pickIds = []; if (window.showOpenFilePicker) window.showOpenFilePicker = (a) => { self.pickIds.push(a && a.id); window.showOpenFilePicker = undefined; return Promise.reject(Object.assign(new Error('x'), { name: 'AbortError' })); }; return 1; })()`);
    const hasPicker = await t.ev('!!window.showOpenFilePicker');
    await t.send('Page.setInterceptFileChooserDialog', { enabled: true });
    t.choosers = [];
    if (hasPicker) {
      await t.send('Input.dispatchMouseEvent', { type: 'mouseMoved', x: px, y: py });
      for (const type of ['mousePressed', 'mouseReleased']) await t.send('Input.dispatchMouseEvent', { type, x: px, y: py, button: 'left', clickCount: 1, modifiers: MODS });
      await t.until('self.pickIds.length >= 1', 5000, 'the picker asked for');
      assert.deepStrictEqual(await t.ev('self.pickIds'), ['tas-' + g], 'the picker\'s id');
      await t.until(`Module.launcherMenu && Module.launcherMenu.open`, 5000, 'the menu still open');
      // past the page's own guard of a second press (web/tilemenu.js GESTURE_MS)
      await sleep(1700);
    }
    await t.send('Input.dispatchMouseEvent', { type: 'mouseMoved', x: px, y: py });
    for (const type of ['mousePressed', 'mouseReleased']) await t.send('Input.dispatchMouseEvent', { type, x: px, y: py, button: 'left', clickCount: 1, modifiers: MODS });
    for (let k = 0; k < 50 && !t.choosers.length; k++) await sleep(100);
    assert.strictEqual(t.choosers.length, 1, 'one file picker');
    await t.send('DOM.setFileInputFiles', { files: [path.resolve(MOVIE)], backendNodeId: t.choosers[0] });
  } else
  // dropped as a file is
  await t.ev(`(() => {
    const dt = new DataTransfer();
    dt.items.add(new File([${JSON.stringify(movieText)}], ${JSON.stringify(path.basename(MOVIE))}, { type: 'text/plain' }));
    for (const type of ['dragenter', 'dragover', 'drop']) Module.canvas.dispatchEvent(new DragEvent(type, { dataTransfer: dt, bubbles: true, cancelable: true, shiftKey: ${SHIFT} }));
    return 1;
  })()`);
  // a movie of another build or data: the "play anyway" box (enter takes it), in the launcher's pane or over the game
  for (let k = 0; k < 600 && !(await t.ev('Module.tasRunning === 1')); k++) {
    if (k % 4 === 3) for (const type of ['keyDown', 'keyUp']) await t.send('Input.dispatchKeyEvent', { type, key: 'Enter', code: 'Enter', windowsVirtualKeyCode: 13 });
    await sleep(250);
  }
  await t.until(`Module.tasRunning === 1`, 120000, 'the movie plays');
  log('playing', path.basename(MOVIE), length, 'passes');
  if (SHIFT) {
    // enhanced forced: said, the band's note, its checks not an error, nothing written (no download handed over)
    const said = (s) => t.lines.some((l) => l.includes(s));
    for (let k = 0; k < 100 && !said("tas: mode enhanced (forced by shift, the movie's is strict)"); k++) await sleep(100);
    assert(said("tas: mode enhanced (forced by shift, the movie's is strict)"), 'enhanced forced:\n' + t.lines.slice(-20).join('\n'));
    assert(said('tas: enhanced mode (shift): may not match the recording'), 'the note');
    await t.until(`Module.ccall('bloomoo_tas_checks', 'string', [], []).split('\\n').length > 200`, 120000, 'pass 200');
    assert(!t.lines.some((l) => /^tas: desync at/.test(l)), 'no desync said as an error');
    assert(!t.lines.some((l) => l.includes('tas: wrote') || l.includes('recording on from pass')), 'nothing written');
    log('shift: enhanced forced, the note said, nothing written');
    return;
  }
  const checks = async () => (await t.ev(`Module.ccall('bloomoo_tas_checks', 'string', [], [])`)).split('\n').slice(1);
  const same = (got, from, to) => {
    let n = 0;
    for (let i = from; i < to; i++) {
      if (!got[i]) continue;
      n++;
      if (got[i] !== want[i]) throw new Error('pass ' + i + ' after the seek:\n  desktop ' + want[i] + '\n  page    ' + got[i]);
    }
    return n;
  };
  if (argv.includes('--race')) {
    // the race: tab at pass 200, the player's game live beside the movie's ghost (a worker of its own,
    // web/raceghost.js), the two side by side in one 1600x600 picture; random moves and clicks for the
    // player's game, on its left half; tab again (the race over from its start); tab held 3 s (the playback again, the
    // picture 800x600 again). every check line the ghosts sent is the desktop's at that pass
    // (the picture's place on the page, a pixel of it in css pixels: Module.pictureSize is its size, the game's or the
    // race's two side by side)
    const PLACE = `(() => { const c = Module.canvas, p = Module.picture, q = Module.pictureSize, b = c.getBoundingClientRect(), sx = b.width / p[4], sy = b.height / p[5];
      return [b.left + p[0] * sx, b.top + p[1] * sy, p[2] / q[0] * sx, p[3] / q[1] * sy]; })()`;
    const key = async (type) => t.send('Input.dispatchKeyEvent', { type, key: 'Tab', code: 'Tab', windowsVirtualKeyCode: 9 });
    const shown = () => t.lines.filter((l) => /race: the ghost's pass \d+ shown/.test(l)).length;
    await t.until(`Module.ccall('bloomoo_tas_checks', 'string', [], []).split('\\n').length > 200`, 120000, 'pass 200');
    await key('keyDown'); await key('keyUp');
    for (let k = 0; k < 300 && shown() < 1; k++) await sleep(100);
    assert(shown() >= 1, 'the ghost shown beside the player\'s game:\n' + t.lines.slice(-30).join('\n'));
    await t.until(`Module.pictureSize && Module.pictureSize[0] === 1600 && Module.pictureSize[1] === 600`, 5000, 'the race\'s picture 1600x600');
    const [ox, oy, kx, ky] = await t.ev(PLACE);
    // a move and a click on the tas's half (left out: the player's game's mouse at its right edge)
    for (const type of ['mouseMoved', 'mousePressed', 'mouseReleased'])
      await t.send('Input.dispatchMouseEvent', { type, x: ox + 1200 * kx, y: oy + 300 * ky, button: type === 'mouseMoved' ? 'none' : 'left', clickCount: 1 });
    let seed = 7;
    const rnd = (n) => (seed = (seed * 1103515245 + 12345) % 2147483648) % n;
    for (let i = 0; i < 40; i++) {
      const x = ox + rnd(800) * kx, y = oy + rnd(600) * ky;
      await t.send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y });
      if (rnd(3) === 0) for (const type of ['mousePressed', 'mouseReleased']) await t.send('Input.dispatchMouseEvent', { type, x, y, button: 'left', clickCount: 1 });
      await sleep(40);
    }
    await key('keyDown'); await key('keyUp');
    for (let k = 0; k < 300 && shown() < 2; k++) await sleep(100);
    assert(shown() >= 2, 'the ghost again after tab');
    await sleep(2000);
    await key('keyDown'); await sleep(3300); await key('keyUp');
    await t.until(`Module.tasRunning === 1`, 10000, 'the playback');
    for (let k = 0; k < 100 && !t.lines.some((l) => l.includes('race: over, the playback again')); k++) await sleep(100);
    assert(t.lines.some((l) => l.includes('race: over, the playback again')), 'tab held 3 s ended the race');
    await t.until(`Module.pictureSize && Module.pictureSize[0] === 800 && Module.pictureSize[1] === 600`, 5000, 'the picture 800x600 after the race');
    const rc = await t.ev('Module.raceChecks || {}');
    let n = 0, same = 0, first = '';
    for (const k of Object.keys(rc)) {
      const p = +k.split(':')[1];
      if (!want[p]) continue;
      n++;
      if (rc[k] === want[p]) same++;
      else if (!first) first = 'pass ' + p + ':\n  desktop ' + want[p] + '\n  ghost   ' + rc[k];
    }
    assert(n > 100 && same === n, 'the ghosts\' check lines: ' + same + ' of ' + n + ' the desktop\'s ' + first);
    assert(!t.lines.some((l) => /desync/i.test(l)), 'no desync said');
    log('race: two ghosts,', n, 'passes, every one the desktop\'s, side by side in a 1600x600 picture; tab again, tab held 3 s: the playback at 800x600');
    return;
  }
  if (argv.includes('--live')) {
    // escape mid playback: the game the player's from that pass, live, nothing recorded
    await t.until(`Module.ccall('bloomoo_tas_checks', 'string', [], []).split('\\n').length > 200`, 120000, 'pass 200');
    for (const type of ['keyDown', 'keyUp']) await t.send('Input.dispatchKeyEvent', { type, key: 'Escape', code: 'Escape', windowsVirtualKeyCode: 27 });
    await t.until(`!Module.tasRunning`, 60000, 'the tas over');
    for (let k = 0; k < 100 && !t.lines.some((l) => l.includes('live: the game the player')); k++) await sleep(100);
    const live = t.lines.find((l) => /tas: live from pass \d+/.test(l)), mine = t.lines.find((l) => l.includes("live: the game the player's"));
    assert(live && mine, 'live from a pass, the game the player\'s:\n' + t.lines.slice(-20).join('\n'));
    assert(!t.lines.some((l) => l.includes('recording on from pass') || l.includes('tas: wrote')), 'nothing recorded');
    const at = await t.ev('Module.gameMs');
    await sleep(1500);
    assert((await t.ev('Module.gameMs')) > at, 'the game runs on');
    log(live.replace(/^.*tas: /, 'tas: ').slice(0, 60), '| the game runs on, nothing recorded');
    return;
  }
  if (argv.includes('--seekbar')) {
    const PLACE = `(() => { const c = Module.canvas, p = Module.picture, b = c.getBoundingClientRect(), sx = b.width / p[4], sy = b.height / p[5];
      return [b.left + p[0] * sx, b.top + p[1] * sy, p[2] / 800 * sx, p[3] / 600 * sy]; })()`;
    const click = async (f) => {
      const [ox, oy, kx, ky] = await t.ev(PLACE);
      const x = ox + (4 + f * 792) * kx, y = oy + 593 * ky;
      await t.send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y });
      for (const type of ['mousePressed', 'mouseReleased']) await t.send('Input.dispatchMouseEvent', { type, x, y, button: 'left', clickCount: 1 });
    };
    const reach = async (p) => { for (let k = 0; k < 1200; k++) { const c = await checks(); if (c.length > p && c[p]) return c; await sleep(250); } throw new Error('never at pass ' + p + ' (checks ' + (await checks()).length + ')\n' + t.lines.slice(-30).join('\n')); };
    // the seek's own line says where it landed ("tas: seek A -> B took"); the passes after it are compared, up to 300
    // and never past the movie's end (a short movie's 90% is near it)
    const landed = () => t.lines.map((l) => l.match(/tas: seek (\d+) -> (\d+) took/)).filter(Boolean).map((m) => +m[2]);
    const seekTo = async (f, what) => {
      const n = landed().length, t0 = Date.now();
      await click(f);
      for (let k = 0; k < 1200 && landed().length <= n; k++) await sleep(100);
      const at = landed()[n];
      if (at === undefined) throw new Error(what + ': the seek never landed\n' + t.lines.slice(-30).join('\n'));
      log(what + ' to ' + at + ' in', Date.now() - t0, 'ms');
      // the page's own words on it: where it started from, a keyframe's load and check
      for (const l of t.lines.slice(-200)) if (/tas: (seeking|keyframe \d+ (loaded|checked)|\d+ keyframes|warning: the keyframe)/.test(l)) log('  page:', l.replace(/^.*?tas: /, 'tas: ').slice(0, 160));
      const end = Math.min(at + 300, length);
      const c = await reach(end - 1);
      log(what + ': the same as the desktop,', same(c, at, end), 'passes from', at);
      return at;
    };
    await reach(300);
    const fwd = await seekTo(0.9, 'forward');
    // (and the mouse the movie's all the way: the click on the bar is the player's, never the game's)
    const back = await seekTo(0.1, 'back');
    assert(fwd > back, 'forward and back');
    return;
  }
  if (argv.includes('--playkeys')) {
    const press = async (key, code, vk) => { for (const type of ['keyDown', 'keyUp']) await t.send('Input.dispatchKeyEvent', { type, key, code, windowsVirtualKeyCode: vk }); };
    const reach = async (p) => { for (let k = 0; k < 1200; k++) { const c = await checks(); if (c.length > p && c[p]) return c; await sleep(250); } throw new Error('never at pass ' + p); };
    const seekSaid = () => t.lines.map((l) => l.match(/tas: seek (\d+) -> (\d+)/)).filter(Boolean).map((m) => [+m[1], +m[2]]);
    await reach(300);
    await press('ArrowRight', 'ArrowRight', 39);
    for (let k = 0; k < 200 && seekSaid().length < 1; k++) await sleep(100);
    const [a, b] = seekSaid()[0] || [0, 0];
    assert.strictEqual(b - a, 300, 'right: 300 passes on (' + a + ' -> ' + b + ')');
    let c = await reach(b + 200);
    log('right: the same as the desktop,', same(c, b, b + 200), 'passes from', b);
    await press(' ', 'Space', 32);
    await sleep(500);
    await press('ArrowLeft', 'ArrowLeft', 37);
    for (let k = 0; k < 200 && seekSaid().length < 2; k++) await sleep(100);
    const [x, y] = seekSaid()[1] || [0, 0];
    assert.strictEqual(y, x - 1, 'paused left: one pass back (' + x + ' -> ' + y + ')');
    assert.strictEqual(await t.ev('window.scrollY + document.scrollingElement.scrollTop'), 0, 'the page did not scroll');
    log('paused left: one pass back,', x, '->', y);
    return;
  }
  if (FAST) await t.send('Input.dispatchKeyEvent', { type: 'keyDown', key: 'F7', code: 'F7', windowsVirtualKeyCode: 118 });
  const t0 = Date.now();
  let got = [];
  for (;;) {
    const text = await t.ev(`Module.ccall('bloomoo_tas_checks', 'string', [], [])`);
    got = text.split('\n').filter((l) => l).slice(1);
    if (got.length >= Math.min(length, want.length)) break;
    if (Date.now() - t0 > 1800000) throw new Error('timed out at pass ' + got.length);
    await sleep(1000);
  }
  const n = Math.min(length, want.length);
  let first = -1;
  for (let i = 0; i < n; i++)
    if (got[i] !== want[i]) { first = i; break; }
  if (first >= 0) {
    log('first difference at pass', first);
    log(' desktop', want[first]);
    log(' page   ', got[first]);
  } else log('the same as the desktop, all', n, 'passes');
  fs.writeFileSync(path.join(OUT, 'page.verify'), got.join('\n') + '\n');
  fs.writeFileSync(path.join(OUT, 'console.txt'), t.lines.join('\n') + '\n');
  log('the page\'s check lines:', path.join(OUT, 'page.verify'), 'in', ((Date.now() - t0) / 1000).toFixed(0), 's');
  assert.strictEqual(first, -1);
  if (argv.includes('--resume')) {
    if (FAST) await t.send('Input.dispatchKeyEvent', { type: 'keyUp', key: 'F7', code: 'F7', windowsVirtualKeyCode: 118 });
    for (let k = 0; k < 120 && !t.lines.some((l) => l.includes("the movie's end")); k++) await sleep(250);
    assert(t.lines.some((l) => l.includes("the movie's end: space or esc plays on live, another key or a click records on")), 'the word at the end');
    const b = await t.ev(`(() => { const r = Module.canvas.getBoundingClientRect(); return [r.left + r.width / 2, r.top + r.height / 3]; })()`);
    await t.send('Input.dispatchMouseEvent', { type: 'mouseMoved', x: b[0], y: b[1] });
    for (const type of ['mousePressed', 'mouseReleased']) await t.send('Input.dispatchMouseEvent', { type, x: b[0], y: b[1], button: 'left', clickCount: 1 });
    const fork = path.basename(MOVIE).replace(/\.tas$/i, '') + '-fork1.tas';
    for (let k = 0; k < 120 && !t.lines.some((l) => l.includes('recording on from pass')); k++) await sleep(250);
    const said = t.lines.find((l) => l.includes('recording on from pass')) || '';
    log(said.trim());
    assert(said.includes('into ' + fork) && said.includes('rerecords'), 'recording on into ' + fork);
    let c = [];
    for (let k = 0; k < 240; k++) { c = await checks(); if (c.length > length + 60) break; await sleep(250); }
    assert(c.length > length + 60, 'passes past the end: ' + c.length);
    log('recorded on past the end:', c.length - length, 'passes');
  }
})().catch((e) => { console.error(e.stack || e); process.exitCode = 1; }).finally(() => {
  if (chrome) chrome.kill();
  if (server) server.close();
});
