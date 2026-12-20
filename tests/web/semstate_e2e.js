// the semantic save state on the web and across the targets, end to end (not part of ctest: it needs chrome, a
// dist and the desktop binary):
//   node tests/web/semstate_e2e.js --dist build/web/dist --bin build/mac/bloomoo --data build/mac/data \
//     --game rikn --scene MAPA --at 1200 --passes 1500
// it starts its own server (tools/serve.py) and its own chrome with a profile of its own, so it can end the browser
// and start it again. the game runs the stepped run (Module.passStep, ?passstep: a pass a frame on a fixed grid, no
// real time), the desktop binary the same run (--pass-step); both write a line per pass (BLOOMOO_TRACEHASH: pass,
// clock, picture hash, mixed sound hash), which is what is compared, line for line:
//   web      run A to pass P, the state saved into a slot (indexeddb), the zip and the save folder taken out, N passes
//            on: the reference. the slot's row has the scene, the time, the format and a thumb
//   reload   the page loaded anew: the slot is there; loaded from it, N passes: the reference's lines
//   restart  chrome ended and started again: the slot is there; the zip taken out before is loaded as a file's
//            bytes, N passes: the same
//   native   the desktop binary loads the web's zip (--state-load), N passes: the same
//   reverse  the desktop binary saves at P and runs on (its reference); the page loads that zip: the same
//   never    a page that never saves runs P + N passes: its last N lines are the reference's (the sound after a
//            load is the never-saved run's)
//   update   --dist2 DIR: the server hands out that build in place of the first; the slot saved by the first
//            build loads in it: the reference's lines
//   ui       the save box: save state makes a row (picture, line), download hands the slot's zip, a memory
//            snapshot's zip is refused with the format's words, a state's zip is not taken as a save, a picked
//            state's zip loads, delete (one tap) empties the list; a row's load shows the picture darkened with
//            "loading save state..." in its middle over the restart, gone with the next game's first picture
//   audio    a load in the running game with the sound out on: the sound out is cleared, then gets the state's voices
'use strict';
const assert = require('assert');
const fs = require('fs');
const os = require('os');
const path = require('path');
const { spawn, spawnSync } = require('child_process');

const argv = process.argv.slice(2);
if (argv.includes('--help') || argv.includes('-h')) {
  console.log(`usage: node tests/web/semstate_e2e.js [options]
the semantic save state on the web and across web and desktop, end to end. not in ctest.

  --dist DIR      the web build (default build/web/dist)
  --dist2 DIR     another build of it, for the update case
  --bin FILE      the desktop binary (default build/mac/bloomoo)
  --data DIR      its data (default build/mac/data)
  --game ID       default rikn
  --scene NAME    the game starts there (default: its own start)
  --at P          the pass the state is saved at (the first save point from there; default 1200)
  --passes N      the passes compared after it (default 1500)
  --events TEXT   recorded input, bloomoo's --events, counted in passes
  --cases LIST    of web,reload,restart,native,reverse,never,update,ui,audio (default: all but ui and audio;
                  update only with --dist2)
  --mt            ask for the threaded build (?mt=1; without it the page picks: threads where it is isolated)
  --st            the single thread build (?st=1)
  --port N        the server's port (default 11241), chrome's is N + 1
  --out DIR       where the zips, logs and the browser's profile go (default: a new temp folder)
  -h, --help      this text

exit: 0 the same everywhere, 1 a difference or a failed check, 3 the save refused for something not yet serialized

example:
  node tests/web/semstate_e2e.js --game rikn --scene MENUSLOTY --cases web,reload,native,reverse`);
  process.exit(0);
}
function opt(name, def) {
  const i = argv.indexOf('--' + name);
  return i >= 0 && i + 1 < argv.length ? argv[i + 1] : def;
}
const ROOT = path.join(__dirname, '../..');
const DIST = path.resolve(opt('dist', path.join(ROOT, 'build/web/dist')));
const DIST2 = opt('dist2', '') && path.resolve(opt('dist2', ''));
const BIN = path.resolve(opt('bin', path.join(ROOT, 'build/mac/bloomoo')));
const DATA = path.resolve(opt('data', path.join(ROOT, 'build/mac/data')));
const GAME = opt('game', 'rikn');
const SCENE = opt('scene', '');
const AT = +opt('at', 1200);
const N = +opt('passes', 1500);
const EVENTS = opt('events', '');
const PORT = +opt('port', 11241);
const CDP_PORT = PORT + 1;
const OUT = path.resolve(opt('out', null) || require('./tmpdirs').mkTemp('semstate-e2e-'));
const CASES = opt('cases', 'web,reload,restart,native,reverse,never' + (DIST2 ? ',update' : '')).split(',');
const MT = argv.includes('--mt');
const ST = argv.includes('--st');
const CHROME = process.env.CHROME || '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome';
const BASE = 'http://127.0.0.1:' + PORT;
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const log = (...a) => console.log('[semstate ' + GAME + (SCENE ? ' ' + SCENE : '') + ']', ...a);
fs.mkdirSync(OUT, { recursive: true });

// the page's url: a line per stepped pass, the fixed random, stepped from the first pass
function url(passes, extra) {
  return BASE + '/?' + (MT ? 'mt=1' : ST ? 'nosw&st=1' : 'nosw') + '&game=' + GAME + '&tracehash&fixedrandom&passstep=' + passes +
    (SCENE ? '&scene=' + SCENE : '') + (EVENTS ? '&events=' + encodeURIComponent(EVENTS) : '') + (extra || '');
}

let server = null, chrome = null;
function serve(dist) {
  if (server) server.kill();
  server = spawn('python3', [path.join(ROOT, 'tools/serve.py'), String(PORT), dist], { stdio: 'ignore' });
}
async function startChrome() {
  chrome = spawn(CHROME, ['--headless=new', '--mute-audio', '--autoplay-policy=no-user-gesture-required', '--remote-debugging-port=' + CDP_PORT,
    '--user-data-dir=' + path.join(OUT, 'profile'), 'about:blank'], { stdio: 'ignore' });
  for (let i = 0; i < 100; i++) {
    try { await (await fetch('http://127.0.0.1:' + CDP_PORT + '/json/version')).json(); return; } catch (e) { await sleep(200); }
  }
  throw new Error('chrome did not start');
}
async function stopChrome() {
  if (!chrome) return;
  const gone = new Promise((r) => chrome.once('exit', r));
  chrome.kill();
  await Promise.race([gone, sleep(5000)]);
  chrome = null;
  await sleep(500);
}

// a tab: send, ev (an expression's value, promises awaited), until
async function tab(address) {
  const info = await (await fetch('http://127.0.0.1:' + CDP_PORT + '/json/new?about:blank', { method: 'PUT' })).json();
  const ws = new WebSocket(info.webSocketDebuggerUrl);
  await new Promise((r, j) => { ws.onopen = r; ws.onerror = j; });
  let seq = 0;
  const waiting = new Map(), t = { lines: [], id: info.id };
  ws.onmessage = (m) => {
    const d = JSON.parse(m.data);
    if (d.id && waiting.has(d.id)) {
      const w = waiting.get(d.id);
      waiting.delete(d.id);
      d.error ? w.rej(new Error(w.method + ': ' + d.error.message)) : w.res(d.result);
    } else if (d.method === 'Runtime.consoleAPICalled') t.lines.push(d.params.args.map((a) => a.value).join(' '));
    else if (d.method === 'Runtime.exceptionThrown') t.lines.push('EXC ' + JSON.stringify(d.params.exceptionDetails).slice(0, 300));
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
      let v = null;
      try { v = await t.ev(expr); } catch (e) {}
      if (v) return v;
      if (Date.now() - t0 > ms) throw new Error('timed out: ' + (what || expr) + '\n' + t.lines.slice(-15).join('\n'));
      await sleep(100);
    }
  };
  t.close = async () => {
    ws.close();
    await fetch('http://127.0.0.1:' + CDP_PORT + '/json/close/' + info.id).catch(() => {});
  };
  await t.send('Page.enable');
  await t.send('Runtime.enable');
  await t.send('Emulation.setDeviceMetricsOverride', { width: 1024, height: 768, deviceScaleFactor: 1, mobile: false });
  // a tab behind others still counts as shown and focused (the game holds on a hidden page)
  await t.send('Emulation.setFocusEmulationEnabled', { enabled: true });
  await t.send('Page.addScriptToEvaluateOnNewDocument', { source: `
    self.__b64 = (u) => { let s = ''; for (let i = 0; i < u.length; i += 0x8000) s += String.fromCharCode.apply(null, u.subarray(i, i + 0x8000)); return btoa(s); };
    self.__u8 = (b) => Uint8Array.from(atob(b), (c) => c.charCodeAt(0));` });
  if (address) await t.send('Page.navigate', { url: address });
  return t;
}
const SEM = 'BloomooSaves.page.sem';
// the game runs and the stepped run asked for is through
async function ran(t, what) {
  await t.until(`typeof FS !== 'undefined' && self.BloomooSaves && BloomooSaves.page && Module.gameMs > 0 && Module.passStep === 0`, 600000, what || 'the stepped run');
}
async function step(t, n) {
  await t.ev(`Module.hashLog = []; Module.passStep = ${n}; 1`);
  await t.until('Module.passStep === 0', n * 200 + 120000, n + ' passes');
  return t.ev('Module.hashLog.slice()');
}
// the save folder as files {path: base64}, and put back
const savesOut = (t) => t.ev(`(() => { const o = {}; BloomooSaves.page.files().forEach((f) => { o[f.name] = __b64(f.data); }); return o; })()`);
const savesIn = (t, files) => t.ev(`BloomooSaves.page.replace(Module.saveDir, Object.entries(${JSON.stringify(files)}).map(([n, b]) => ({ path: n, data: __u8(b) }))).then(() => 1)`);
function savesToDisk(files, dir) {
  fs.rmSync(dir, { recursive: true, force: true });
  fs.mkdirSync(dir, { recursive: true });
  for (const [n, b] of Object.entries(files)) {
    fs.mkdirSync(path.dirname(path.join(dir, n)), { recursive: true });
    fs.writeFileSync(path.join(dir, n), Buffer.from(b, 'base64'));
  }
}
function savesFromDisk(dir) {
  const o = {};
  (function walk(d, p) {
    if (!fs.existsSync(d)) return;
    for (const n of fs.readdirSync(d)) {
      const f = path.join(d, n);
      if (fs.statSync(f).isDirectory()) walk(f, p + n + '/');
      else o[p + n] = fs.readFileSync(f).toString('base64');
    }
  })(dir, '');
  return o;
}
// a state's zip into the game: the game ends and starts again from it; the lines of the N passes after
async function loadZip(t, zipExpr, saves, what) {
  if (saves) await savesIn(t, saves);
  await t.ev(`delete Module.semStateLoaded; self.bloomooStateNote = null; 1`);
  const refused = await t.ev(`Promise.resolve(${zipExpr}).then((z) => ${SEM}.load(z)).then(() => '', (e) => String(e.message))`);
  assert.strictEqual(refused, '', what + ': the game takes the state');
  const got = await t.until('Module.semStateLoaded || self.bloomooStateNote', 300000, what + ': started from the state');
  assert.ok(typeof got === 'object', what + ': the load failed: ' + got);
  return { at: got, lines: await step(t, N) };
}
function same(a, b, what) {
  for (let i = 0; i < Math.max(a.length, b.length); i++)
    if (a[i] !== b[i]) {
      log(`${what}: DIFFERENT at line ${i + 1} of ${a.length} / ${b.length}`);
      log('  reference: ' + a[i]);
      log('  this run:  ' + b[i]);
      if (i > 0) log('  last the same: ' + a[i - 1]);
      return false;
    }
  log(`${what}: the same, ${a.length} lines (last: ${a[a.length - 1]})`);
  return true;
}
// the desktop binary's run: its lines after the mark, the exit code
function native(args, mark, name) {
  const env = Object.assign({}, process.env, { BLOOMOO_TRACEHASH: '1', BLOOMOO_FIXEDRANDOM: '1', SDL_AUDIO_DRIVER: 'dummy', SDL_VIDEO_DRIVER: 'dummy' });
  const r = spawnSync(BIN, ['--data', DATA, '--game', GAME, '--headless'].concat(EVENTS ? ['--events', EVENTS] : [], args), { env, encoding: 'latin1', maxBuffer: 1 << 30 });
  fs.writeFileSync(path.join(OUT, name + '.log'), r.stderr || '');
  const rows = (r.stderr || '').split('\n');
  const at = rows.findIndex((l) => l.startsWith(mark));
  return { code: r.status, all: rows.filter((l) => l.startsWith('hash pass ')), lines: at < 0 ? null : rows.slice(at + 1).filter((l) => l.startsWith('hash pass ')),
    state: rows.filter((l) => l.startsWith('state:')) };
}

let failed = false;
const check = (ok) => { if (!ok) failed = true; };

async function roundTrips() {
  let t = await tab();
  await t.send('Storage.clearDataForOrigin', { origin: BASE, storageTypes: 'all' });
  await t.send('Page.navigate', { url: url(AT) });
  await ran(t, 'run A to pass ' + AT);
  const build = await t.ev("self.loadingMain || ''");
  log('build: ' + build + ', threads ' + await t.ev("typeof PThread !== 'undefined' ? Object.keys(PThread.pthreads).length : 0"));
  if (ST) assert.strictEqual(build, 'game', 'the single thread build runs');
  // the first save point from P on
  let row = null;
  for (let i = 0; i < 400 && !row; i++) {
    const r = await t.ev(`${SEM}.ask({ op: 'save' }, 1500).then(${SEM}.read).then(${SEM}.put).then((r) => ({ ok: 1, id: r.id, scene: r.scene, size: r.size,
      thumb: r.thumb ? __b64(r.thumb.subarray(0, 16)) : '', pass: r.passCount, format: r.format, savedAt: r.savedAt, gameMs: r.gameMs }), (e) => ({ ok: 0, why: String(e.message) }))`);
    if (r.ok) row = r;
    else if (/^(the game is loading|a script is running|the game does not answer)/.test(r.why)) await t.ev('Module.passStep = 1, 1').then(() => t.until('Module.passStep === 0', 60000));
    else {
      log('save refused: ' + r.why.split('\n').join('\n  '));
      await t.close();
      process.exitCode = /not yet serialized/.test(r.why) ? 3 : 1;
      return;
    }
  }
  assert.ok(row, 'a save point within 400 passes of ' + AT);
  const P = row.pass;
  log(`saved at pass ${P} in ${row.scene}: ${row.size} bytes, format ${row.format}, game ms ${row.gameMs}`);
  if (SCENE) assert.strictEqual(row.scene.toUpperCase(), SCENE.toUpperCase(), 'saved in the scene asked for (a later --at?)');
  // the slot's row: what a list shows, and the picture (a webp)
  const head = Buffer.from(row.thumb, 'base64').toString('latin1');
  assert.ok(head.startsWith('RIFF') && head.slice(8, 12) === 'WEBP', 'thumb.webp in the slot');
  assert.ok(row.savedAt > 1.7e9 && row.format >= 1, 'the row has the time and the format');
  const zip = await t.ev(`${SEM}.zip(${row.id}).then(__b64)`);
  fs.writeFileSync(path.join(OUT, 'web.zip'), Buffer.from(zip, 'base64'));
  const savesAtP = await savesOut(t);
  savesToDisk(savesAtP, path.join(OUT, 'save-web-at-p'));
  const ref = await step(t, N);
  assert.strictEqual(ref.length, N, 'the reference has a line per pass');
  log('reference: ' + ref.length + ' lines from ' + ref[0] + ' to ' + ref[N - 1]);
  fs.writeFileSync(path.join(OUT, 'ref-web.txt'), ref.join('\n') + '\n');
  const zipExpr = `__u8(${JSON.stringify(zip)})`;

  if (CASES.includes('reload')) {
    await t.send('Page.navigate', { url: url(20) });
    await ran(t, 'the page loaded anew');
    const rows = await t.ev(`${SEM}.list().then((l) => l.map((r) => r.id + ' ' + r.scene + ' ' + r.passCount))`);
    assert.deepStrictEqual(rows, [row.id + ' ' + row.scene + ' ' + P], 'the slot is there after a reload');
    const r = await loadZip(t, `${SEM}.zip(${row.id})`, savesAtP, 'reload');
    assert.strictEqual(r.at.pass, P, 'loaded at the saved pass');
    fs.writeFileSync(path.join(OUT, 'reload.txt'), r.lines.join('\n') + '\n');
    check(same(ref, r.lines, 'reload: the slot loaded in a page loaded anew'));
  }
  if (CASES.includes('restart')) {
    await t.close();
    await stopChrome();
    await startChrome();
    t = await tab(url(20));
    await ran(t, 'the browser started again');
    const rows = await t.ev(`${SEM}.list().then((l) => l.map((r) => r.id + ' ' + r.scene + ' ' + r.passCount + ' ' + (r.thumb ? r.thumb.length : 0)))`);
    assert.strictEqual(rows.length, 1, 'the slot is there after the browser started again');
    assert.ok(rows[0].startsWith(row.id + ' ' + row.scene + ' ' + P + ' ') && +rows[0].split(' ').pop() > 100, 'with its row and picture: ' + rows[0]);
    const r = await loadZip(t, zipExpr, savesAtP, 'restart');
    fs.writeFileSync(path.join(OUT, 'restart.txt'), r.lines.join('\n') + '\n');
    check(same(ref, r.lines, 'restart: the downloaded zip loaded after the browser started again'));
  }
  if (CASES.includes('native')) {
    const dir = path.join(OUT, 'save-native-b');
    savesToDisk(savesAtP, dir);
    const r = native(['--pass-step', String(P + N), '--state-load', path.join(OUT, 'web.zip'), '--save', dir], 'state: loaded', 'native-load');
    if (!r.lines) {
      log('native: the desktop binary did not load the web\'s state (exit ' + r.code + '):\n  ' + r.state.join('\n  '));
      failed = true;
    } else check(same(ref, r.lines, 'native: the web\'s state loaded by the desktop binary'));
  }
  let nativeAll = null;
  if (CASES.includes('reverse')) {
    const nz = path.join(OUT, 'native.zip'), keep = path.join(OUT, 'save-native-at-p');
    const a = native(['--pass-step', String(P + N + 400), '--state-save', nz, '--at-frame', String(P), '--state-keep-saves', keep, '--save', path.join(OUT, 'save-native-a')]
      .concat(SCENE ? ['--scene', SCENE] : []), 'state: saved', 'native-save');
    nativeAll = a.all;
    if (!a.lines || !fs.existsSync(nz)) {
      log('reverse: the desktop binary did not save (exit ' + a.code + '):\n  ' + a.state.join('\n  '));
      failed = true;
    } else {
      const refN = a.lines.slice(0, N);
      log('reverse: ' + a.state.filter((l) => /saved at/.test(l)).join(' '));
      await t.send('Page.navigate', { url: url(20) });
      await ran(t, 'a page for the desktop\'s state');
      const r = await loadZip(t, `__u8(${JSON.stringify(fs.readFileSync(nz).toString('base64'))})`, savesFromDisk(keep), 'reverse');
      fs.writeFileSync(path.join(OUT, 'reverse.txt'), r.lines.join('\n') + '\n');
      check(same(refN, r.lines, 'reverse: the desktop\'s state loaded by the page'));
    }
  }
  if (CASES.includes('never')) {
    await t.send('Storage.clearDataForOrigin', { origin: BASE, storageTypes: 'all' });
    await t.ev('Module.hashLog = []; 1').catch(() => {});
    await t.send('Page.navigate', { url: url(P + N) });
    await sleep(500);
    await ran(t, 'the run that never saves');
    const all = await t.ev('Module.hashLog.slice()');
    fs.writeFileSync(path.join(OUT, 'never.txt'), all.join('\n') + '\n');
    check(same(ref, all.slice(P), 'never: the run that never saved, after pass ' + P));
    // told only: the desktop's run from its start against the page's (the start is no part of a state)
    if (nativeAll) {
      let i = 0;
      while (i < all.length && i < nativeAll.length && all[i] === nativeAll[i]) i++;
      log(i >= Math.min(all.length, nativeAll.length) ? `from the start: the page and the desktop binary the same for ${i} passes`
        : `from the start: the page and the desktop binary part at pass ${i + 1}: ${all[i]} | ${nativeAll[i]}`);
    }
  }
  if (CASES.includes('update') && DIST2) {
    // (the never case cleared the store: the slot again, as the first build saved it)
    await t.send('Page.navigate', { url: url(20) });
    await ran(t, 'the first build again');
    await t.ev(`${SEM}.list().then((l) => Promise.all(l.map((r) => ${SEM}.remove(r.id)))).then(() => ${SEM}.read(${zipExpr})).then(${SEM}.put).then(() => 1)`);
    const b1 = await t.ev("fetch('game.wasm', { cache: 'no-store' }).then((r) => r.arrayBuffer()).then((b) => b.byteLength)");
    serve(DIST2);
    await sleep(1500);
    await t.send('Page.navigate', { url: url(20) });
    await ran(t, 'the second build');
    const b2 = await t.ev("fetch('game.wasm', { cache: 'no-store' }).then((r) => r.arrayBuffer()).then((b) => b.byteLength)");
    assert.notStrictEqual(b1, b2, 'another build is served');
    const rows = await t.ev(`${SEM}.list().then((l) => l.map((r) => r.scene + ' ' + r.passCount))`);
    assert.deepStrictEqual(rows, [row.scene + ' ' + P], 'the first build\'s slot is there under the second');
    const r = await loadZip(t, `${SEM}.list().then((l) => ${SEM}.zip(l[0].id))`, savesAtP, 'update');
    fs.writeFileSync(path.join(OUT, 'update.txt'), r.lines.join('\n') + '\n');
    check(same(ref, r.lines, `update: the first build's slot loaded by the second (wasm ${b1} and ${b2} bytes)`));
    serve(DIST);
    await sleep(1500);
  }
  const exc = t.lines.filter((l) => /^EXC|abort/i.test(l));
  assert.deepStrictEqual(exc, [], 'no page exceptions');
  await t.close();
}

// the save box, by its buttons
async function box() {
  const t = await tab();
  await t.send('Storage.clearDataForOrigin', { origin: BASE, storageTypes: 'all' });
  const dl = path.join(OUT, 'downloads');
  fs.rmSync(dl, { recursive: true, force: true });
  fs.mkdirSync(dl, { recursive: true });
  await t.send('Browser.setDownloadBehavior', { behavior: 'allow', downloadPath: dl });
  const click = async (sel) => {
    const r = await t.ev(`(() => { const b = document.querySelector(${JSON.stringify(sel)}).getBoundingClientRect(); return [b.left + b.width / 2, b.top + b.height / 2]; })()`);
    for (const type of ['mousePressed', 'mouseReleased']) await t.send('Input.dispatchMouseEvent', { type, x: r[0], y: r[1], button: 'left', clickCount: 1 });
  };
  const msg = (want) => t.until(`(() => { const m = document.querySelector('#savebox .msg').textContent; return ${JSON.stringify(want)}.some((w) => m.indexOf(w) >= 0) && m; })()`, 30000, 'the box says ' + want);
  const open = async () => {
    await t.ev('Module.showSaveBox(); 1');
    await t.until('Module.saveBoxOpen === 1', 5000, 'the box open');
  };
  const pick = async (which, file) => {
    const doc = await t.send('DOM.getDocument', {});
    const ids = (await t.send('DOM.querySelectorAll', { nodeId: doc.root.nodeId, selector: '#savebox input[type=file]' })).nodeIds;
    await t.send('DOM.setFileInputFiles', { files: [file], nodeId: ids[which] });
  };
  const live = BASE + '/?nosw&game=' + GAME + (SCENE ? '&scene=' + SCENE : '');

  // an older build's memory image of this game (state.json + memory.bin, as its save box wrote it), for the refusal
  // below
  const oldZip = path.join(OUT, 'old-image.zip');
  const E = new TextEncoder(), d = new Date();
  const Z = require(path.join(ROOT, 'web/saves.js'));
  fs.writeFileSync(oldZip, await Z.writeZip([{ name: 'state.json', data: E.encode(JSON.stringify({ game: GAME, instance: 'x', sp: 1, threads: 0, data: 1, gameMs: 1, size: 64 })), date: d },
    { name: 'memory.bin', data: new Uint8Array(64), date: d }, { name: Z.MARK, data: E.encode(GAME), date: d }]));

  await t.send('Page.navigate', { url: live });
  await t.until(`typeof FS !== 'undefined' && Module.gameMs > 6000 && !!Module.showSaveBox`, 180000, 'the game runs');
  await open();
  await click('#savebox .ls');
  assert.strictEqual(await msg(['No state']), 'No state saved yet.');
  await t.until(`!document.querySelector('#savebox .ss').disabled`, 15000);
  await click('#savebox .ss');
  const said = await msg(['State saved', 'No state saved:']);
  log('save state: ' + said);
  if (/^No state saved/.test(said)) {
    // the engine's reason, in the box
    assert.match(said, /^No state saved: .+\.$/);
    process.exitCode = /cannot be saved yet/.test(said) ? 3 : 1;
    await t.close();
    return;
  }
  assert.match(said, /^State saved \(\d+(\.\d)? (kB|MB)\)\.$/);
  await t.until(`document.querySelectorAll('#savebox .state').length === 1`, 5000, 'a row');
  const rowText = await t.ev(`document.querySelector('#savebox .state .what').textContent`);
  assert.match(rowText, /^\S+ · \d{4}-\d\d-\d\d \d\d:\d\d$/, 'the row: scene, time: ' + rowText);
  await t.until(`(() => { const i = document.querySelector('#savebox .state img'); return i.complete && i.naturalWidth === 200 && i.naturalHeight === 150; })()`, 5000, 'the row\'s picture');
  log('row: ' + rowText);
  // download: the slot's zip
  await click('#savebox .state .sd');
  let got = null;
  for (let i = 0; i < 100 && !got; i++) {
    got = fs.readdirSync(dl).find((n) => /-state-.*\.zip$/.test(n));
    if (!got) await sleep(100);
  }
  assert.ok(got, 'a download');
  await sleep(300);
  const slot = Buffer.from(await t.ev(`${SEM}.list().then((l) => ${SEM}.zip(l[0].id)).then(__b64)`), 'base64');
  assert.ok(fs.readFileSync(path.join(dl, got)).equals(slot), 'the download is the slot\'s zip');
  log('download: ' + got + ', ' + slot.length + ' bytes');
  // a state's zip is no save; a memory snapshot's zip is refused in the format's words
  await pick(0, path.join(dl, got));
  assert.match(await msg(['that is a state']), /that is a state: hold "Load state" to load it\./);
  await pick(1, oldZip);
  assert.match(await msg(['older build']), /this state is from an older build and cannot be loaded/);
  // a second state, the list newest first; one tap deletes
  await click('#savebox .ss');
  await t.until(`document.querySelectorAll('#savebox .state').length === 2`, 30000, 'two rows');
  await click('#savebox .state .sx');
  await t.until(`document.querySelectorAll('#savebox .state').length === 1`, 5000, 'deleted');
  // the picked zip loads: the game starts again from it, the box gone
  const before = await t.ev('Module.gameMs');
  await t.ev('delete Module.semStateLoaded; 1');
  await pick(1, path.join(dl, got));
  // picked in the box: loaded at once, no confirmation
  const at = await t.until('Module.semStateLoaded', 120000, 'the picked state loaded');
  await t.until('!Module.saveBoxOpen && Module.gameMs > 0', 30000, 'the box closed, the game on');
  log(`picked zip loaded: pass ${at.pass}, scene ${at.scene}, game ms ${await t.ev('Module.gameMs')} (was ${before})`);
  // and the row's own load
  await sleep(1500);
  await open();
  await t.until(`document.querySelectorAll('#savebox .state').length === 1`, 5000, 'the row is there in the new game');
  await t.ev('delete Module.semStateLoaded; 1');
  // the load shows on the canvas: the engine draws its picture 20% darker with "loading save
  // state..." in the middle in the overlay's note (a dark box, white letters), and the page holds that picture over
  // the restart until the next game's first one. what the held copy has at its middle is taken as it goes up
  await t.ev(`(() => {
    self.__held = null;
    const o = new MutationObserver(() => {
      const c = document.getElementById('pictureHeld');
      if (!c || self.__held) return;
      const x = c.getContext('2d'), w = c.width, h = c.height, d = x.getImageData(0, 0, w, h).data;
      // the note's box, 138 x 18 picture pixels at the middle of 800 x 600, as large as the canvas is to the picture
      const bw = Math.round(138 * w / 800), bh = Math.round(18 * h / 600);
      let dark = 0, white = 0, n = 0, sum = 0, m = 0;
      for (let y = (h - bh) >> 1; y < (h + bh) >> 1; y++)
        for (let x2 = (w - bw) >> 1; x2 < (w + bw) >> 1; x2++, n++) {
          const i = (y * w + x2) * 4, l = (d[i] + d[i + 1] + d[i + 2]) / 3;
          if (l < 48) dark++;
          if (l > 200) white++;
        }
      for (let i = 0; i < d.length; i += 4 * 97, m++) sum += d[i] + d[i + 1] + d[i + 2];
      self.__held = { w, h, dark: dark / n, white: white / n, mean: sum / m / 3, loading: !!Module.stateLoading };
      o.disconnect();
    });
    o.observe(document.documentElement, { childList: true });
    return 1;
  })()`);
  await click('#savebox .state .sl');
  await t.until('Module.semStateLoaded', 120000, 'the row loaded');
  const held = await t.until('self.__held', 5000, 'the picture held over the restart');
  log('held over the load: ' + JSON.stringify(held));
  assert.ok(held.dark > 0.5, 'the note\'s dark box at the middle');
  assert.ok(held.white > 0.03, 'the note\'s letters at the middle');
  // gone with the next game's first picture, and the flag with the old instance
  await t.until(`!document.getElementById('pictureHeld')`, 30000, 'the held picture gone');
  assert.strictEqual(await t.ev('!!Module.stateLoading'), false, 'no load showing in the new game');
  await sleep(1000);
  const exc = t.lines.filter((l) => /^EXC|abort/i.test(l));
  assert.deepStrictEqual(exc, [], 'no page exceptions');
  log('ui: ok');
  await t.close();
}

// a load with the sound out running: cleared, then the state's voices from their places
async function audio() {
  const t = await tab();
  await t.send('Storage.clearDataForOrigin', { origin: BASE, storageTypes: 'all' });
  await t.send('Page.navigate', { url: BASE + '/?nosw&game=' + GAME + (SCENE ? '&scene=' + SCENE : '') });
  await t.until(`typeof FS !== 'undefined' && Module.gameMs > 4000 && self.BloomooSaves && BloomooSaves.page`, 180000, 'the game runs');
  // a tap where the picture's edge is wakes the sound (index.html unlockAudio)
  for (let i = 0; i < 20; i++) {
    for (const type of ['mousePressed', 'mouseReleased']) await t.send('Input.dispatchMouseEvent', { type, x: 5, y: 5, button: 'left', clickCount: 1 });
    await sleep(200);
    if (await t.ev(`!!(Module.SDL3 && Module.SDL3.audioContext && Module.SDL3.audioContext.state === 'running')`)) break;
  }
  await t.until('Module.audioOutNode', 30000, 'the sound out');
  await sleep(3000);
  const voices = async () => (await t.ev(`Module.ccall('bloomoo_state_text', 'string', [], [])`)).split('\n')
    .map((l) => /^voice (\d+) pos (\S+) .* frames (\d+)$/.exec(l)).filter(Boolean).map((m) => ({ vid: +m[1], pos: +m[2], frames: +m[3] }));
  const zip = await t.ev(`${SEM}.ask({ op: 'save' }).then((z) => { self.__zip = z; return z.length; })`);
  const saved = await voices();
  log('audio: saved ' + zip + ' bytes with voices ' + JSON.stringify(saved));
  assert.ok(saved.length > 0, 'something sounds at the save (pick a scene with music)');
  await sleep(2000);
  await t.ev('Module.audioOutWatch(); delete Module.semStateLoaded; 1');
  assert.strictEqual(await t.ev(`${SEM}.load(self.__zip).then(() => '', (e) => String(e.message))`), '');
  await t.until('Module.semStateLoaded', 120000, 'loaded');
  const now = await voices();
  await t.until(`Module.audioOutEvents.some((e) => e.ev === 'start')`, 10000, 'the loaded voices started in the sound out');
  await sleep(1000);
  const evs = await t.ev('Module.audioOutEvents.slice()');
  const firstStart = evs.findIndex((e) => e.ev === 'start');
  const starts = evs.filter((e) => e.ev === 'start');
  log('audio: after the load voices ' + JSON.stringify(now) + ', the sound out: ' + JSON.stringify(evs.slice(0, 12)));
  assert.ok(!evs.slice(firstStart).some((e) => e.ev === 'clear'), 'nothing cleared after the loaded voices started');
  const ids = new Set(now.map((v) => v.vid));
  for (const s of starts) assert.ok(ids.has(s.vid), 'voice ' + s.vid + ' is one of the state\'s');
  assert.deepStrictEqual(now.map((v) => v.vid).sort(), saved.map((v) => v.vid).sort(), 'the state\'s voices are back in the mixer');
  log('audio: ok');
  await t.close();
}

(async () => {
  serve(DIST);
  try {
    await startChrome();
    if (CASES.includes('web')) await roundTrips();
    if (CASES.includes('ui') && !process.exitCode) await box();
    if (CASES.includes('audio') && !process.exitCode) await audio();
    if (failed) process.exitCode = 1;
    log(process.exitCode ? 'FAILED (' + process.exitCode + '), files in ' + OUT : 'ok, files in ' + OUT);
  } catch (e) {
    console.error(e);
    process.exitCode = 1;
  } finally {
    await stopChrome();
    if (server) server.kill();
  }
})();
