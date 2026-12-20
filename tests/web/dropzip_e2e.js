// a zip dropped on the page, end to end (src/platform/dropzip.h, web/disc.js, web/saves.js dropOf; not part of ctest:
// it needs chrome and a dist). a drop is a DataTransfer with the zip as a File, dispatched on the canvas as the
// browser's own drag and drop does (dragenter, dragover, drop). one case per zip kind, each cancelled and confirmed:
//   game      over a running rikwa (the save box's confirmation):
//               state      "Load this state?" with game, release, scene and time; Cancel leaves the game, Load
//                          starts it again from the state
//               release    a held "Load state" released over the button opens the file picker; the picked state
//                          loads at once (the box asks nothing)
//               saves      rikwa's own zip: "Replace rikwa's saves only"; Cancel writes nothing, Import replaces the
//                          folder and the game starts again
//               all data   "Load all data?"; Load writes the other games' stores, the settings, and this game's
//               refusals   rikn's saves, an old image state, a zip of nothing of ours: the save box's words
//   launcher  the engine's pane (Module.launcherMenu):
//               saves      what it is and "replace rikwa's saves only"; escape writes nothing, enter replaces rikwa's
//                          store alone
//               old rikn   a zip of rikn's save folder with no mark (the first save box's): "RiKN saves", rikn's store
//                          alone; over a running rikwa the "another game" refusal
//               all data   enter loads every game's
//               old image  the refusal, only a close
//               state      escape stays in the launcher, enter starts rikwa from the state
//   node tests/web/dropzip_e2e.js --dist build/web/dist [--port 11361] [--cases game,launcher]
'use strict';
const assert = require('assert');
const fs = require('fs');
const os = require('os');
const path = require('path');
const { spawn } = require('child_process');

const argv = process.argv.slice(2);
if (argv.includes('--help') || argv.includes('-h')) {
  console.log(`usage: node tests/web/dropzip_e2e.js [options]
a zip dropped on the page, over a running game and on the launcher, each kind cancelled and confirmed. not in ctest.

  --dist DIR    the web build (default build/web/dist)
  --port N      the server's port (default 11361), chrome's is N + 1
  --cases LIST  of game,launcher (default both)
  --out DIR     the browser's profile and the zips (default: a new temp folder)
  -h, --help    this text

example:
  node tests/web/dropzip_e2e.js --dist build/web/dist`);
  process.exit(0);
}
function opt(name, def) {
  const i = argv.indexOf('--' + name);
  return i >= 0 && i + 1 < argv.length ? argv[i + 1] : def;
}
const ROOT = path.join(__dirname, '../..');
const Z = require(path.join(ROOT, 'web/saves.js'));
const DIST = path.resolve(opt('dist', path.join(ROOT, 'build/web/dist')));
const PORT = +opt('port', 11361);
const CDP_PORT = PORT + 1;
const OUT = path.resolve(opt('out', null) || require('./tmpdirs').mkTemp('dropzip-e2e-'));
const CASES = opt('cases', 'game,launcher').split(',');
const CHROME = process.env.CHROME || '/Applications/Google Chrome.app/Contents/MacOS/Google Chrome';
const BASE = 'http://127.0.0.1:' + PORT;
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const log = (...a) => console.log('[dropzip]', ...a);
const enc = (s) => new TextEncoder().encode(s);
fs.mkdirSync(OUT, { recursive: true });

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
  const waiting = new Map(), t = { lines: [], choosers: [] };
  ws.onmessage = (m) => {
    const d = JSON.parse(m.data);
    if (d.id && waiting.has(d.id)) {
      const w = waiting.get(d.id);
      waiting.delete(d.id);
      d.error ? w.rej(new Error(w.method + ': ' + d.error.message)) : w.res(d.result);
    } else if (d.method === 'Runtime.consoleAPICalled') t.lines.push(d.params.args.map((a) => a.value).join(' '));
    else if (d.method === 'Runtime.exceptionThrown') t.lines.push('EXC ' + ((d.params.exceptionDetails.exception || {}).description || d.params.exceptionDetails.text).slice(0, 600));
    else if (d.method === 'Page.fileChooserOpened') t.choosers.push(d.params.backendNodeId);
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
  t.close = async () => {
    try { ws.close(); } catch (e) {}
    await fetch('http://127.0.0.1:' + CDP_PORT + '/json/close/' + info.id).catch(() => {});
  };
  await t.send('Page.enable');
  await t.send('Runtime.enable');
  await t.send('Page.bringToFront');
  return t;
}

// the zip dropped on the canvas as a file of that name
const drop = (t, bytes, name) => t.ev(`(() => {
  const b = Uint8Array.from(atob(${JSON.stringify(Buffer.from(bytes).toString('base64'))}), (c) => c.charCodeAt(0));
  const dt = new DataTransfer();
  dt.items.add(new File([b], ${JSON.stringify(name)}, { type: 'application/zip' }));
  for (const type of ['dragenter', 'dragover', 'drop']) Module.canvas.dispatchEvent(new DragEvent(type, { dataTransfer: dt, bubbles: true, cancelable: true }));
  return 1;
})()`);
const key = async (t, k) => {
  const code = { Enter: 13, Escape: 27 }[k];
  for (const type of ['keyDown', 'keyUp']) await t.send('Input.dispatchKeyEvent', { type, key: k, code: k, windowsVirtualKeyCode: code });
};
// a store's files as {path: [bytes]} (an idbfs mount of its own, gone again after); files: written in their place first
const store = (t, dir, files) => t.ev(`new Promise((res, rej) => {
  try { FS.mkdir('${dir}'); } catch (e) {}
  FS.mount(IDBFS, {}, '${dir}');
  FS.syncfs(true, (err) => {
    if (err) return rej(err);
    const files = ${JSON.stringify(files || null)}, out = {};
    const walk = (d, p) => FS.readdir(d).forEach((n) => {
      if (n === '.' || n === '..') return;
      const q = d + '/' + n, st = FS.stat(q);
      if (FS.isDir(st.mode)) { walk(q, p + n + '/'); if (files) FS.rmdir(q); }
      else { out[p + n] = Array.from(FS.readFile(q)); if (files) FS.unlink(q); }
    });
    walk('${dir}', '');
    if (!files) { FS.unmount('${dir}'); return res(out); }
    for (const [k, v] of Object.entries(files)) {
      const p = '${dir}/' + k;
      FS.mkdirTree(p.slice(0, p.lastIndexOf('/')));
      FS.writeFile(p, Uint8Array.from(v));
    }
    FS.syncfs(false, (e) => { FS.unmount('${dir}'); e ? rej(e) : res(out); });
  });
})`);

async function zips(state) {
  const d = new Date();
  const z = (list) => Z.writeZip(list.map(([n, v]) => ({ name: n, data: typeof v === 'string' ? enc(v) : Uint8Array.from(v), date: d })));
  return {
    state,
    rikwa: await z([['.bloomoo-game', 'rikwa'], ['common/save/slot9.dta', [9, 9]]]),
    rikn: await z([['.bloomoo-game', 'rikn'], ['common/save/slot9.dta', [8]]]),
    // an old rikn zip as the first save box made it: rikn's save folder whole, no mark (made-up bytes)
    oldRikn: await z([['nemo.ini', '[MAIN]\r\n'], ['common/save/global_info.dta', [3]], ['common/save/slot1FREE.dta', [4]]]),
    // an older build's memory image (state.json + memory.bin), as its save box wrote it
    image: await z([['state.json', JSON.stringify({ game: 'rikwa', instance: 'x', sp: 1, threads: 0, data: 1, gameMs: 1, size: 64 })], ['memory.bin', new Array(64).fill(0)],
      ['.bloomoo-game', 'rikwa']]),
    junk: await z([['readme.txt', 'hello']]),
    all: await Z.packData([{ id: 'rikn', files: [{ name: 'common/save/slot7.dta', data: Uint8Array.of(7), date: d }] },
      { id: 'rikwa', files: [{ name: 'common/save/slot7.dta', data: Uint8Array.of(77), date: d }] }], 'aliasing=2\n', 'played.rikn=4242\n', d),
  };
}

// a semantic state of rikwa, saved by the running game
async function saveState(t) {
  for (let i = 0; i < 40; i++) {
    const b64 = await t.ev(`BloomooSaves.page.sem.ask({ op: 'save' }).then((z) => btoa(Array.from(z, (c) => String.fromCharCode(c)).join('')), (e) => '')`);
    if (b64) return Buffer.from(b64, 'base64');
    await sleep(500);
  }
  throw new Error('no state saved');
}

async function gameCases() {
  const t = await tab();
  const click = async (sel) => {
    const r = await t.ev(`(() => { const b = document.querySelector(${JSON.stringify(sel)}).getBoundingClientRect(); return [b.left + b.width / 2, b.top + b.height / 2]; })()`);
    for (const type of ['mousePressed', 'mouseReleased']) await t.send('Input.dispatchMouseEvent', { type, x: r[0], y: r[1], button: 'left', clickCount: 1 });
  };
  const msg = (want) => t.until(`(() => { const m = document.querySelector('#savebox .msg').textContent; return m.indexOf(${JSON.stringify(want)}) >= 0 && m; })()`, 30000, 'the box says ' + want)
    .catch(async (e) => { throw new Error(e.message + '\nthe box: ' + await t.ev(`document.querySelector('#savebox .msg').textContent + ' | open ' + Module.saveBoxOpen`)); });
  const running = () => t.until(`typeof FS !== 'undefined' && Module.gameMs > 4000 && !!Module.saveBoxDrop && !Module.saveBoxOpen`, 180000, 'rikwa runs');
  // a press that starts the game again: the game of before still runs on a moment after the box closed (its clock
  // held, past 4 s), so running() alone could take it for the new one and the next drops go to its box, which the
  // restart then takes away with the box left open. the new game's clock starts below that of before
  const restartedBy = async (sel, what) => {
    const before = await t.ev('Module.gameMs');
    await click(sel);
    await t.until(`!(Module.gameMs >= ${before})`, 120000, what + ': the game started again');
  };
  const slot9 = () => t.ev(`(() => { try { return Array.from(FS.readFile(Module.saveDir + '/common/save/slot9.dta')).join(','); } catch (e) { return ''; } })()`);
  await t.send('Page.navigate', { url: BASE + '/?nosw&game=rikwa' });
  await running();
  const Zs = await zips(await saveState(t));
  log('state of', Zs.state.length, 'bytes');

  // the state: cancel, then load
  await t.ev('delete Module.semStateLoaded; 1');
  await drop(t, Zs.state, 'some.zip');
  const said = await msg('Load this state?');
  assert.match(said, /^Load this state\? Save state of rikwa, packed game, \S+ · \d{4}-\d\d-\d\d \d\d:\d\d\. It replaces the running game\.$/, said);
  assert.strictEqual(await t.ev(`document.querySelector('#savebox .warn').textContent`), 'Load');
  await click('#savebox .no');
  await t.until(`document.querySelector('#savebox .warn').style.display === 'none'`, 3000, 'back to the buttons');
  await sleep(500);
  assert.strictEqual(await t.ev('!!Module.semStateLoaded'), false, 'cancel: nothing loaded');
  await drop(t, Zs.state, 'some.zip');
  await msg('Load this state?');
  await click('#savebox .warn');
  const at = await t.until('Module.semStateLoaded', 120000, 'the dropped state loaded');
  log('state: cancelled, then loaded at pass', at.pass, at.scene);
  await running();

  // a held "load state" released over it: the file picker, and the picked state loads without a confirmation
  const stFile = path.join(OUT, 'rikwa-state.zip');
  fs.writeFileSync(stFile, Zs.state);
  await t.send('Page.setInterceptFileChooserDialog', { enabled: true });
  await t.ev('Module.showSaveBox(); 1');
  await t.until('Module.saveBoxOpen === 1', 5000, 'the box open');
  // (greyed while the engine loads: the press would not reach it)
  await t.until(`(() => { const b = document.querySelector('#savebox .ls'); return !b.disabled && !b.classList.contains('wait'); })()`, 30000, 'load state takes a press');
  const r = await t.ev(`(() => { const b = document.querySelector('#savebox .ls').getBoundingClientRect(); return [b.left + b.width / 2, b.top + b.height / 2]; })()`);
  await t.send('Input.dispatchMouseEvent', { type: 'mousePressed', x: r[0], y: r[1], button: 'left', clickCount: 1 });
  await t.until(`document.querySelector('#savebox .ls').textContent === 'Release to load a state file'`, 3000, 'armed');
  await t.send('Input.dispatchMouseEvent', { type: 'mouseReleased', x: r[0], y: r[1], button: 'left', clickCount: 1 });
  for (let i = 0; i < 50 && !t.choosers.length; i++) await sleep(100);
  assert.strictEqual(t.choosers.length, 1, 'the release opens the file picker');
  await t.ev('delete Module.semStateLoaded; 1');
  await t.send('DOM.setFileInputFiles', { files: [stFile], backendNodeId: t.choosers.shift() });
  // picked in the box: loaded at once, no confirmation; a drop still asks (above)
  await t.until('Module.semStateLoaded', 120000, 'the picked state loaded at once');
  await t.send('Page.setInterceptFileChooserDialog', { enabled: false });
  await running();
  log('release to load: the picker, the state loaded at once');

  // rikwa's own saves: cancel writes nothing, import replaces and starts again
  await drop(t, Zs.rikwa, 'x.zip');
  assert.match(await msg("Replace rikwa's saves only"), /^Replace rikwa's saves only with x\.zip \(1 file\)\? The current saves will be lost; the game starts again\.$/);
  assert.strictEqual(await t.ev(`document.querySelector('#savebox .warn').textContent`), 'Import');
  await click('#savebox .no');
  await sleep(300);
  assert.strictEqual(await slot9(), '', 'cancel: nothing written');
  await drop(t, Zs.rikwa, 'x.zip');
  await msg("Replace rikwa's saves only");
  await restartedBy('#savebox .warn', 'the saves');
  await t.until(`!Module.saveBoxOpen`, 30000, 'the box closed for the restart');
  await running();
  await t.until(`(() => { try { return Array.from(FS.readFile(Module.saveDir + '/common/save/slot9.dta')).join(',') === '9,9'; } catch (e) { return false; } })()`, 30000, 'the saves in');
  log('saves: cancelled, then imported');

  // the play time rides in a game's zip: its download has the game's record as the page's settings
  // have it (the running clock written down first), and a zip with one replaces it once the game that ran has written
  // its own on its way out: the zip's plus only what the game after the restart adds
  {
    await t.until(`(JSON.parse(localStorage.getItem('bloomooSettings') || '{}')['played.rikwa'] || 0) > 0`, 60000, 'rikwa has played a while');
    const packed = await t.ev(`BloomooSaves.page.pack(Module.saveDir, 'rikwa', new Date()).then((p) => {
      const s = JSON.parse(localStorage.getItem('bloomooSettings') || '{}');
      let b = ''; for (let i = 0; i < p.bytes.length; i += 32768) b += String.fromCharCode.apply(null, p.bytes.subarray(i, i + 32768));
      return { zip: btoa(b), played: s['played.rikwa'], last: s['lastPlayed.rikwa'] };
    })`);
    const ent = await Z.readZip(Buffer.from(packed.zip, 'base64'));
    assert.deepStrictEqual(Z.playOf(ent), { seconds: packed.played, last: packed.last }, 'the download has the play record');
    assert.ok(!Z.saveFiles(ent).some((f) => f.path === Z.PLAY), 'not as a save');
    const playZip = await Z.writeZip([{ name: Z.MARK, data: enc('rikwa'), date: new Date() }, { name: 'common/save/slot9.dta', data: Uint8Array.of(9, 9), date: new Date() },
      Z.playEntry({ seconds: 777, last: 1762950000 }, new Date())]);
    await t.ev('self.__instance = Module.instanceMark, 1');
    await drop(t, playZip, 'p.zip');
    await msg("Replace rikwa's saves only");
    await click('#savebox .warn');
    await t.until(`!Module.saveBoxOpen`, 30000, 'the box closed for the restart');
    // (the game that ran goes first: its gameMs is still up until the restart)
    await t.until(`(JSON.parse(localStorage.getItem('bloomooSettings') || '{}')['played.rikwa'] || 0) >= 777`, 60000, "the zip's play time after the restart");
    await t.until(`Module.instanceMark !== self.__instance`, 60000, 'the game started again');
    await running();
    const after = await t.ev(`JSON.parse(localStorage.getItem('bloomooSettings') || '{}')`);
    assert.ok(after['played.rikwa'] >= 777 && after['played.rikwa'] < 777 + 60, 'the zip\'s play time, plus only the new run\'s: ' + after['played.rikwa']);
    assert.ok(!(await t.ev(`(() => { try { FS.stat(Module.saveDir + '/.bloomoo-play'); return true; } catch (e) { return false; } })()`)), 'no record in the store');
    log('play time: downloaded', packed.played, 's, loaded 777 s, now', after['played.rikwa'], 's');
  }

  // the state slots ride in a game's zip: three saved into this browser's slots, the download has
  // them under their saved times; a zip with two others replaces them once the game that ran is gone
  {
    const SEM = 'BloomooSaves.page.sem';
    for (let i = 0; i < 3; i++)
      for (let k = 0; k < 40; k++) {
        if (await t.ev(`${SEM}.save().then(() => true, () => false)`)) break;
        await sleep(500);
      }
    const rows = await t.ev(`${SEM}.list().then((l) => l.length)`);
    assert.ok(rows >= 3, 'three slots: ' + rows);
    const packed = await t.ev(`BloomooSaves.page.pack(Module.saveDir, 'rikwa', new Date(), 'rikwa').then((p) => {
      let b = ''; for (let i = 0; i < p.bytes.length; i += 32768) b += String.fromCharCode.apply(null, p.bytes.subarray(i, i + 32768));
      return { zip: btoa(b), states: p.states };
    })`);
    const zipBytes = Buffer.from(packed.zip, 'base64');
    const ent = await Z.readZip(zipBytes);
    const st = Z.statesOf(ent, '');
    assert.ok(st.has && st.files.length === rows, 'the download has every slot: ' + st.files.length);
    for (const f of st.files) assert.match(f.path, /^\d{4}-\d\d-\d\d_\d\d-\d\d-\d\d(_\d+)?\.zip$/, 'named by its saved time: ' + f.path);
    log('a game\'s zip with', rows, 'states:', zipBytes.length, 'bytes');
    const two = st.files.slice(0, 2);
    const back = await Z.writeZip([{ name: Z.MARK, data: enc('rikwa'), date: new Date() }, { name: 'common/save/slot9.dta', data: Uint8Array.of(9, 9), date: new Date() }]
      .concat(Z.stateEntries('', two, new Date())));
    await t.ev('self.__instance = Module.instanceMark, 1');
    await drop(t, back, 's.zip');
    assert.match(await msg("Replace rikwa's saves only"), /\(1 file\)/);
    await click('#savebox .warn');
    await t.until(`Module.instanceMark !== self.__instance`, 60000, 'the game started again');
    await running();
    await t.until(`${SEM}.list().then((l) => l.length === 2)`, 20000, 'the zip\'s two slots');
    log('states: downloaded', rows, ', loaded the zip\'s 2');
  }

  // refusals in the box's words, nothing written
  for (const [bytes, want] of [[Zs.rikn, 'that is a save of another game.'], [Zs.oldRikn, 'that is a save of another game.'], [Zs.image, Z.OLD_IMAGE], [Zs.junk, Z.NOT_OURS], [enc('not a zip at all, PK'), Z.NOT_OURS]]) {
    await drop(t, bytes, 'r.zip');
    if (bytes.length > 4 && bytes[0] === 0x50) await msg('r.zip: ' + want);
    else await sleep(500);
    assert.strictEqual(await t.ev(`document.querySelector('#savebox .warn').style.display`), 'none', want + ': no load button');
    assert.strictEqual(await slot9(), '9,9', want + ': nothing written');
  }
  await t.ev('Module.hideSaveBox(); 1');
  await t.until('!Module.saveBoxOpen', 5000, 'the box closed');
  log('refusals: another game, an old rikn zip, an old image, not ours');

  // all data: the other games' stores and the settings, this game's folder, the game starts again
  await drop(t, Zs.all, 'all.zip');
  assert.match(await msg('Load all data?'), /^Load all data\? \d+ games' saves, the settings and play records\. It replaces all saves and the settings; the game starts again\.$/);
  await restartedBy('#savebox .warn', 'all data');
  await t.until(`(() => { try { return Array.from(FS.readFile(Module.saveDir + '/common/save/slot7.dta')).join(',') === '77'; } catch (e) { return false; } })()`, 60000, "rikwa's part in");
  await running();
  assert.strictEqual(await slot9(), '', 'the folder replaced whole');
  await t.until('!BloomooTileMenu || !Module.tileMenu.mounted()', 10000, "the page's mount gone");
  assert.deepStrictEqual(await store(t, '/save-rikn'), { 'common/save/slot7.dta': [7] }, "rikn's store");
  assert.strictEqual(await t.ev(`JSON.parse(localStorage.getItem('bloomooSettings'))['played.rikn']`), 4242, 'the play records');
  log('all data: loaded over the game');
  assert.deepStrictEqual(t.lines.filter((l) => /^EXC/.test(l)), [], 'no page exceptions');
  await t.close();
  return Zs.state;
}

async function launcherCases(state) {
  const t = await tab();
  await t.send('Page.navigate', { url: BASE + '/?nosw' });
  await t.until('typeof Module !== "undefined" && Module.zipDropOpen && Module.pictureShown && typeof FS !== "undefined"', 60000, 'the launcher up');
  const Zs = await zips(state);
  await store(t, '/save-rikn', { 'common/save/slot1.dta': [1] });
  await store(t, '/save-rikwa', { 'common/save/slot1.dta': [2] });
  const pane = () => t.ev('Module.launcherMenu && Module.launcherMenu.open ? Module.launcherMenu : null');
  const shown = (want) => t.until(`(() => { const m = Module.launcherMenu; return m && m.open && m.values.join('|').indexOf(${JSON.stringify(want)}) >= 0 && m; })()`, 20000, 'the pane shows ' + want);
  const closed = () => t.until('!(Module.launcherMenu && Module.launcherMenu.open)', 5000, 'the pane closed');

  // rikwa's saves: escape, then enter
  await drop(t, Zs.rikwa, 'x.zip');
  let p = await shown("replace rikwa's saves only");
  assert.deepStrictEqual(p.names, ['kind', 'game', 'files', 'replaces', 'import', 'cancel'], 'the rows: ' + p.names);
  assert.deepStrictEqual(p.values.slice(0, 3), ['game saves', 'rikwa', '1 save']);
  await key(t, 'Escape');
  await closed();
  assert.deepStrictEqual(await store(t, '/save-rikwa'), { 'common/save/slot1.dta': [2] }, 'escape: nothing written');
  await drop(t, Zs.rikwa, 'x.zip');
  await shown("replace rikwa's saves only");
  await key(t, 'Enter');
  await shown('loaded 1 file');
  await t.until('!Module.tileMenu.mounted()', 10000, "the page's mount gone");
  assert.deepStrictEqual(await store(t, '/save-rikwa'), { 'common/save/slot9.dta': [9, 9] }, "rikwa's replaced");
  assert.deepStrictEqual(await store(t, '/save-rikn'), { 'common/save/slot1.dta': [1] }, "rikn's left");
  await key(t, 'Escape');
  await closed();
  log('launcher saves: cancelled, then imported');

  // an old rikn zip with no mark: "RiKN saves", rikn's store alone
  await drop(t, Zs.oldRikn, 'old.zip');
  p = await shown("replace RiKN's saves only");
  assert.deepStrictEqual(p.values.slice(0, 3), ['RiKN saves', 'rikn', '3 saves']);
  await key(t, 'Enter');
  await shown('loaded 3 files');
  await t.until('!Module.tileMenu.mounted()', 10000, "the page's mount gone");
  assert.deepStrictEqual(await store(t, '/save-rikn'), { 'nemo.ini': [91, 77, 65, 73, 78, 93, 13, 10], 'common/save/global_info.dta': [3], 'common/save/slot1FREE.dta': [4] },
    "rikn's from the old zip");
  assert.deepStrictEqual(await store(t, '/save-rikwa'), { 'common/save/slot9.dta': [9, 9] }, "rikwa's left");
  await key(t, 'Escape');
  await closed();
  log('launcher old rikn zip: imported as RiKN saves');

  // all data
  await drop(t, Zs.all, 'all.zip');
  p = await shown('all saves, settings, play records');
  assert.strictEqual(await t.ev('Module.launcherMenu.names.indexOf("load") >= 0'), true);
  await key(t, 'Enter');
  await shown('loaded 2 files');
  await t.until('!Module.tileMenu.mounted()', 10000, "the page's mount gone");
  assert.deepStrictEqual(await store(t, '/save-rikn'), { 'common/save/slot7.dta': [7] }, "rikn's from all data");
  assert.strictEqual(await t.ev(`JSON.parse(localStorage.getItem('bloomooSettings'))['played.rikn']`), 4242);
  await key(t, 'Escape');
  await closed();
  log('launcher all data: loaded');

  // an old image state: the refusal, a close only
  await drop(t, Zs.image, 'old.zip');
  p = await shown('older build');
  assert.ok(!p.names.includes('load'), 'no load: ' + p.names);
  assert.strictEqual(p.names[p.names.length - 1], 'close');
  await key(t, 'Enter');
  await closed();
  await drop(t, Zs.junk, 'junk.zip');
  await shown('not a bloomoo save or state zip');
  await key(t, 'Escape');
  await closed();
  log('launcher refusals: an old image, not ours');

  // the state: escape stays, enter starts rikwa from it
  await drop(t, Zs.state, 's.zip');
  p = await shown('starts rikwa from it');
  assert.deepStrictEqual(p.names, ['kind', 'game', 'release', 'saved', 'scene', 'replaces', 'load', 'cancel'], 'the rows: ' + p.names);
  await key(t, 'Escape');
  await closed();
  await sleep(500);
  assert.strictEqual(await t.ev('!!Module.zipDropOpen'), true, 'still the launcher');
  await drop(t, Zs.state, 's.zip');
  await shown('starts rikwa from it');
  await key(t, 'Enter');
  const at = await t.until('Module.semStateLoaded', 120000, 'rikwa started from the state');
  assert.strictEqual(await t.ev('Module.gameId'), 'rikwa');
  log('launcher state: cancelled, then started from it at pass', at.pass, at.scene);
  assert.deepStrictEqual(t.lines.filter((l) => /^EXC/.test(l)), [], 'no page exceptions');
  await t.close();
}

(async () => {
  await start();
  let state = null;
  if (CASES.includes('game')) state = await gameCases();
  if (CASES.includes('launcher')) {
    if (!state) {
      const t = await tab();
      await t.send('Page.navigate', { url: BASE + '/?nosw&game=rikwa' });
      await t.until(`typeof FS !== 'undefined' && Module.gameMs > 4000`, 180000, 'rikwa runs');
      state = await saveState(t);
      await t.close();
    }
    await launcherCases(state);
  }
  log('ok');
})().catch((e) => {
  console.error(e);
  process.exitCode = 1;
}).finally(() => {
  if (chrome) chrome.kill();
  if (server) server.kill();
});
