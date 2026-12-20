// a zip of a game's folder on the page as a custom disc, end to end (src/platform/isofs.h, web/disc.js zipNames and
// isGameData; not part of ctest: it needs chrome, a dist and RiKwA-Patched next to the repository, read only). the
// zips are made from a copy of RiKwA-Patched (tools/gamezip.py: small files deflated, big ones stored):
//   drop      the single thread build: the zip with a folder around the game dropped on the launcher opens the disc's
//             pane (the same as an .iso's: "disc engine", BlooMoo 2007-03-12 (RiKwA) best and hovered); enter runs
//             rikwa from it, nothing of the packed rikwa fetched; its game's files kept in opfs (a pack of the zip's
//             files as they are packed), and after a reload the kept row runs it again
//   pick      the threaded build: "load custom iso" (its file picker takes .zip) with the zip of the game at its top,
//             the same pane, rikwa runs, read on the worker threads through the page's disc reader
//   game      the zip dropped over a running rikwa: the save box refuses it ("a game's data opens in the launcher")
//   node tests/web/gamezip_e2e.js --dist build/web/dist [--port 11900] [--cases drop,pick,game] [--games DIR]
'use strict';
const assert = require('assert');
const fs = require('fs');
const os = require('os');
const path = require('path');
const { spawn, execFileSync } = require('child_process');

const argv = process.argv.slice(2);
if (argv.includes('--help') || argv.includes('-h')) {
  console.log(`usage: node tests/web/gamezip_e2e.js [options]
a zip of a game's folder dropped and picked on the page, identified and run as a disc. not in ctest.

  --dist DIR    the web build (default build/web/dist)
  --port N      the server's port (default 11900), chrome's is N + 1
  --cases LIST  of drop,pick,game (default all)
  --games DIR   the folder RiKwA-Patched is in (default: next to the repository)
  --out DIR     the browser's profile and the zips (default: a new temp folder)
  -h, --help    this text

example:
  node tests/web/gamezip_e2e.js --dist build/web/dist --port 11900`);
  process.exit(0);
}
function opt(name, def) {
  const i = argv.indexOf('--' + name);
  return i >= 0 && i + 1 < argv.length ? argv[i + 1] : def;
}
const ROOT = path.join(__dirname, '../..');
const S = require(path.join(ROOT, 'web/saves.js'));
const DIST = path.resolve(opt('dist', path.join(ROOT, 'build/web/dist')));
const PORT = +opt('port', 11900);
const CDP_PORT = PORT + 1;
const OUT = path.resolve(opt('out', null) || require('./tmpdirs').mkTemp('gamezip-e2e-'));
const CASES = opt('cases', 'drop,pick,game').split(',');
function gamesParent() {
  try {
    const common = execFileSync('git', ['-C', ROOT, 'rev-parse', '--path-format=absolute', '--git-common-dir']).toString().trim();
    if (common.endsWith('/.git')) return path.dirname(path.dirname(common));
  } catch (e) {}
  return path.dirname(ROOT);
}
const GAME = path.join(opt('games', gamesParent()), 'RiKwA-Patched');
const CHROME = process.env.CHROME || '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome';
const BASE = 'http://127.0.0.1:' + PORT;
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const log = (...a) => console.log('[gamezip]', ...a);
fs.mkdirSync(OUT, { recursive: true });

// the two zips, from a copy of the game's data (a clone where the file system has them)
function makeZips() {
  const copy = path.join(OUT, 'RiKwA');
  const top = path.join(OUT, 'rikwa-top.zip'), flat = path.join(OUT, 'rikwa-flat.zip');
  if (fs.existsSync(top) && fs.existsSync(flat)) return { top, flat };
  try { execFileSync('cp', ['-cR', GAME, copy]); } catch (e) { execFileSync('cp', ['-R', GAME, copy]); }
  execFileSync('python3', ['-I', path.join(ROOT, 'tools/gamezip.py'), copy, top, '--top', 'RiKwA']);
  execFileSync('python3', ['-I', path.join(ROOT, 'tools/gamezip.py'), copy, flat]);
  execFileSync('chmod', ['-R', 'u+w', copy]);
  fs.rmSync(copy, { recursive: true, force: true });
  return { top, flat };
}

let server = null, chrome = null;
async function start() {
  server = spawn('python3', [path.join(ROOT, 'tools/serve.py'), String(PORT), DIST], { stdio: 'ignore' });
  chrome = spawn(CHROME, ['--headless=new', '--mute-audio', '--autoplay-policy=no-user-gesture-required', '--remote-debugging-port=' + CDP_PORT,
    '--user-data-dir=' + path.join(OUT, 'profile'), 'about:blank'], { stdio: 'ignore' });
  for (let i = 0; i < 100; i++) {
    try {
      await (await fetch('http://127.0.0.1:' + CDP_PORT + '/json/version')).json();
      await fetch(BASE + '/');
      return;
    } catch (e) { await sleep(200); }
  }
  throw new Error('chrome or the server did not start');
}

async function tab() {
  const info = await (await fetch('http://127.0.0.1:' + CDP_PORT + '/json/new?about:blank', { method: 'PUT' })).json();
  const ws = new WebSocket(info.webSocketDebuggerUrl);
  await new Promise((r, j) => { ws.onopen = r; ws.onerror = j; });
  let seq = 0;
  const waiting = new Map(), t = { lines: [], choosers: [], requests: [] };
  ws.onmessage = (m) => {
    const d = JSON.parse(m.data);
    if (d.id && waiting.has(d.id)) {
      const w = waiting.get(d.id);
      waiting.delete(d.id);
      d.error ? w.rej(new Error(w.method + ': ' + d.error.message)) : w.res(d.result);
    } else if (d.method === 'Runtime.consoleAPICalled') t.lines.push(d.params.args.map((a) => a.value).join(' '));
    else if (d.method === 'Runtime.exceptionThrown') t.lines.push('EXC ' + ((d.params.exceptionDetails.exception || {}).description || d.params.exceptionDetails.text).slice(0, 600));
    else if (d.method === 'Page.fileChooserOpened') t.choosers.push(d.params.backendNodeId);
    else if (d.method === 'Network.requestWillBeSent') t.requests.push(d.params.request.url);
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
      await sleep(100);
    }
  };
  t.go = async (q) => {
    await t.send('Page.navigate', { url: BASE + '/' + q });
    await sleep(300);
  };
  t.close = async () => {
    try { ws.close(); } catch (e) {}
    await fetch('http://127.0.0.1:' + CDP_PORT + '/json/close/' + info.id).catch(() => {});
  };
  await t.send('Page.enable');
  await t.send('Runtime.enable');
  await t.send('Network.enable');
  await t.send('Page.bringToFront');
  await t.send('Page.addScriptToEvaluateOnNewDocument', { source: `try { if (!localStorage.getItem('bloomooSettings'))
    localStorage.setItem('bloomooSettings', JSON.stringify({ aliasing: 0, scaling: 0 })); } catch (e) {}` });
  return t;
}

// a file of the disk dropped on the page as the browser's drag and drop does
async function dropFile(t, file) {
  const [x, y] = await t.ev(`(() => { const b = Module.canvas.getBoundingClientRect(); return [b.left + b.width / 2, b.top + b.height / 2]; })()`);
  const data = { items: [], files: [file], dragOperationsMask: 1 };
  for (const type of ['dragEnter', 'dragOver', 'drop']) await t.send('Input.dispatchDragEvent', { type, x, y, data });
}
const key = async (t, k) => {
  const code = { Enter: 13, Escape: 27 }[k];
  for (const type of ['keyDown', 'keyUp']) await t.send('Input.dispatchKeyEvent', { type, key: k, code: k, windowsVirtualKeyCode: code });
};
const inLauncher = (t) => t.until('typeof Module !== "undefined" && Module.canvas && Module.canvas.width > 400 && !!Module.gameChosen && Module.discOpen && Module.pictureShown', 60000, 'the launcher up');
// the disc's pane, as an .iso's (gamepicker.cpp discChosen): its game, the engine, the ports with rikwa's best
async function paneUp(t, what) {
  await t.until('Module.launcherMenu && Module.launcherMenu.open && Module.launcherMenu.names[1] === "disc engine"', 120000, 'the disc pane for ' + what);
  const m = await t.ev('Module.launcherMenu');
  log(what + ' pane:', m.names.map((n, i) => n + '=' + m.values[i]).join(', '));
  assert.strictEqual(m.names[0], 'game');
  assert.strictEqual(m.values[1], 'BLOOMOODLL 2007-03-12');
  assert.strictEqual(m.names[m.hover], 'BlooMoo 2007-03-12 (RiKwA)', 'the best engine hovered');
  assert.strictEqual(m.values[m.hover], 'best engine');
  return m;
}
async function runsRikwa(t, what) {
  t.since = t.requests.length;
  await key(t, 'Enter');
  await t.until('Module.gameMs > 0', 180000, what + ': the game running');
  assert.strictEqual(await t.ev('Module.gameId'), 'rikwa');
  assert.strictEqual(await t.ev('Module.discRun && Module.discRun.port'), 'rikwa');
  await t.until('Module.realPicture', 180000, what + ": the game's picture");
  const ms = await t.ev('Module.gameMs');
  await sleep(3000);
  assert.ok((await t.ev('Module.gameMs')) > ms, what + ': the game goes on');
  const fetched = t.requests.slice(t.since).filter((u) => /\/data\/rikwa\//.test(u));
  assert.deepStrictEqual(fetched, [], what + ': nothing of the packed rikwa fetched');
  assert.deepStrictEqual(t.lines.filter((l) => /^EXC/.test(l)), [], what + ': no page exceptions');
}

async function dropCase(z) {
  const t = await tab();
  await t.go('?nosw&st');
  await inLauncher(t);
  assert.strictEqual(await t.ev('self.loadingMain || ""'), 'game', 'the single thread build');
  await dropFile(t, z.top);
  await paneUp(t, 'dropped zip');
  await runsRikwa(t, 'dropped zip');
  assert.ok(t.lines.some((l) => /^disc .*rikwa-top\.zip: game rikwa/.test(l)), 'the engine identified the zip');
  // its game's files kept, the deflated ones as they are packed
  const k = await t.until(`(() => { const d = Module.disc.kept().discs; const k = Object.keys(d).find((x) => d[x].name === 'rikwa-top.zip'); return k ? [k, d[k].size, d[k].label] : ''; })()`, 300000, 'the zip kept');
  log('kept as discs/' + k[0] + ', ' + (k[1] / 1048576).toFixed(1) + ' MB, row ' + k[2]);
  assert.strictEqual(k[2], 'Reksio i Kretes w Akcji 2007-03-12');
  // after a reload its row runs the pack
  await t.go('?nosw&st');
  await inLauncher(t);
  await t.ev(`Module.disc.openKept(${JSON.stringify(k[0])}); 1`);
  await paneUp(t, 'kept zip');
  await runsRikwa(t, 'kept zip');
  log('drop ok: rikwa from the dropped zip, again from its kept pack');
  await t.close();
}

async function pickCase(z) {
  const t = await tab();
  await t.go('?nosw');
  await inLauncher(t);
  assert.strictEqual(await t.ev('self.loadingMain || ""'), 'game-mt', 'the threaded build');
  await t.send('Page.setInterceptFileChooserDialog', { enabled: true });
  // the settings, their "load custom iso" (its title as it was)
  const g = (await t.ev('Module.launcherSettings.rects')).slice(0, 4);
  const at = async (x, y) => t.ev(`(() => { const c = Module.canvas, p = Module.picture, b = c.getBoundingClientRect(), sx = b.width / p[4], sy = b.height / p[5];
    return [b.left + p[0] * sx + ${x} * p[2] / 800 * sx, b.top + p[1] * sy + ${y} * p[3] / 600 * sy]; })()`);
  const click = async ([x, y]) => {
    await t.send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y });
    for (const type of ['mousePressed', 'mouseReleased']) await t.send('Input.dispatchMouseEvent', { type, x, y, button: 'left', clickCount: 1 });
  };
  await click(await at(g[0] + g[2] / 2, g[1] + g[3] / 2));
  await t.until('Module.launcherSettings.open', 5000, 'the settings open');
  const s = await t.ev('Module.launcherSettings'), i = s.names.indexOf('load custom iso');
  assert.ok(i >= 0, 'the row: ' + s.names);
  const r = s.rects.slice(8 + i * 4, 12 + i * 4);
  await click(await at(r[0] + r[2] / 2, r[1] + r[3] / 2));
  for (let n = 0; n < 50 && !t.choosers.length; n++) await sleep(100);
  assert.strictEqual(t.choosers.length, 1, 'the file picker opened inside the press');
  assert.match(await t.ev(`document.getElementById('discInput').accept`), /(^|,)\.zip(,|$)/, 'the picker takes a zip');
  await t.send('DOM.setFileInputFiles', { files: [z.flat], backendNodeId: t.choosers.shift() });
  await paneUp(t, 'picked zip');
  await runsRikwa(t, 'picked zip');
  assert.strictEqual(await t.ev('Module.disc.hasReader()'), true, "the threaded build's disc reader made");
  log('pick ok: rikwa from the picked zip on the threaded build');
  await t.close();
}

async function gameCase(z) {
  const t = await tab();
  await t.go('?nosw&game=rikwa');
  await t.until(`typeof FS !== 'undefined' && Module.gameMs > 4000 && !!Module.saveBoxDrop && !Module.saveBoxOpen`, 180000, 'rikwa runs');
  const ms = await t.ev('Module.gameMs');
  await dropFile(t, z.flat);
  const said = await t.until(`(() => { const m = document.querySelector('#savebox .msg').textContent; return m.indexOf(${JSON.stringify(S.GAME_DATA_HERE)}) >= 0 && m; })()`, 30000, 'the refusal');
  assert.strictEqual(said, 'rikwa-flat.zip: ' + S.GAME_DATA_HERE);
  assert.strictEqual(await t.ev(`document.querySelector('#savebox .warn').style.display`), 'none', 'no load button');
  assert.strictEqual(await t.ev('Module.gameId'), 'rikwa', 'the game stays');
  assert.ok((await t.ev('Module.gameMs')) >= ms, 'the same run');
  log('game ok: the zip refused over a running rikwa');
  await t.close();
}

(async () => {
  if (!fs.existsSync(path.join(GAME, 'dane'))) {
    log('no ' + GAME + ', skipped');
    return;
  }
  const z = makeZips();
  log('zips:', fs.statSync(z.top).size, fs.statSync(z.flat).size);
  await start();
  if (CASES.includes('drop')) await dropCase(z);
  if (CASES.includes('pick')) await pickCase(z);
  if (CASES.includes('game')) await gameCase(z);
  log('ok');
})().catch((e) => {
  console.error(e);
  process.exitCode = 1;
}).finally(() => {
  if (chrome) chrome.kill();
  if (server) server.kill();
});
