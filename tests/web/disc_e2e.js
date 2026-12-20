// a game's own disc image on the page, end to end in a headless muted chrome (not part of ctest: it needs chrome, a dist
// with the games and the discs next to the repository; read only):
//   chrome --headless=new --mute-audio --remote-debugging-port=9446 --user-data-dir=/tmp/de about:blank &
//   node tests/web/disc_e2e.js DIST [CDP_PORT] [PORT] [DISC_FOLDER]
// the cases, each in a fresh browser context over tools/serve.py:
//   - the single thread build: the ufo disc dropped on the page in the launcher opens the engine picker (gamepicker.cpp
//     discChosen) with PIKLib 7.1 (RiU) yellow and under the pointer; a tap on it runs riu from the disc: nothing of
//     the packed riu fetched, its saves the packed game's (/save-riu), the game's picture up and going
//   - the threaded build: kretes picked by the settings' "load custom iso" (the page's file picker inside the press),
//     BlooMoo 2007-03-12 (RiKwA) best; its run reads on the worker threads through the page's disc reader, its saves
//     and states in a store of their own (/save-rikwa-disc-..., bloomoo-states-rikwa-disc-...); the two discs' game
//     files kept side by side in opfs (discs/<key>/files.bin, no whole image), a settings row each, the most recent
//     first, and after a reload each row runs its pack
//   - copies cut short (a files.bin.part, a record of another size, a pack without a record) never offered, removed,
//     the settings saying so
//   - what the build before kept (piraci's whole image discs/disc.iso, then the one pack discs/files.bin): converted
//     at the launcher into the disc's folder, the row saying so, the old copy gone only once the pack is whole; then
//     run from the pack
//   - zwierzeta (a pulsar disc, its cabinet listed byte by byte through the 64 kb blocks): "not supported"
'use strict';
if (process.argv.includes('--help') || process.argv.includes('-h')) {
  console.log(`usage: node tests/web/disc_e2e.js [DIST] [CDP_PORT] [PORT] [DISC_FOLDER]
a disc image dropped and picked on the page, identified and run from the player's file. not in ctest. defaults:
build/web/dist, 9446, 8796, the folder next to the repository (or BLOOMOO_DISCS).

  -h, --help  this text

example:
  chrome --headless=new --mute-audio --remote-debugging-port=9446 --user-data-dir=/tmp/de about:blank &
  node tests/web/disc_e2e.js build/web/dist`);
  process.exit(0);
}
const assert = require('assert');
const fs = require('fs');
const path = require('path');
const { spawn } = require('child_process');

const DIST = path.resolve(process.argv[2] || path.join(__dirname, '../../build/web/dist'));
const CDP = process.argv[3] || '9446', PORT = +(process.argv[4] || 8796);
const DISCS = process.argv[5] || process.env.BLOOMOO_DISCS || path.resolve(__dirname, '../../..');
const SERVE = path.join(__dirname, '../../tools/serve.py');
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const log = (...a) => console.log('[disc]', ...a);
const UFO = path.join(DISCS, 'Reksio i UFO [piklib71].iso');
const KRETES = path.join(DISCS, 'Reksio i Kretes w Akcji.iso');
const ZWIERZETA = path.join(DISCS, 'Reksio i Zwierzeta.iso');
const PIRACI = path.join(DISCS, 'Reksio i Skarb Pirat\u00f3w [piklib61].iso');
// what opfs's discs/ folder holds: {name: size}, and kept.json's record
const OPFS = `(async () => { const out = {}, d = await (await navigator.storage.getDirectory()).getDirectoryHandle('discs', { create: true });
  for await (const [n, h] of d.entries()) {
    if (h.kind === 'file') { out[n] = (await h.getFile()).size; continue; }
    const sub = out[n] = {};
    for await (const [m, k] of h.entries()) if (k.kind === 'file') sub[m] = (await k.getFile()).size;
    try { sub.record = JSON.parse(await (await (await h.getFileHandle('kept.json')).getFile()).text()); } catch (e) {}
  }
  try { out.record = JSON.parse(await (await (await d.getFileHandle('kept.json')).getFile()).text()); } catch (e) {}
  return out; })()`;
// the disc folders of a listing: key -> its files and record
const folders = (o) => Object.fromEntries(Object.entries(o).filter(([k, v]) => k !== 'record' && v && typeof v === 'object'));
// the settings opened, their rows' names
async function openSettings(t) {
  const g = (await t.ev('Module.launcherSettings.rects')).slice(0, 4);
  const [x, y] = await toPage(t, g[0] + g[2] / 2, g[1] + g[3] / 2);
  await t.click(x, y);
  await t.until('Module.launcherSettings.open', 5000, 'the settings open');
  return t.ev('Module.launcherSettings.names');
}
// a kept disc's row (its label, the font's cp1250 read as utf-8: a polish letter is any letter here) pressed
async function pressRow(t, re) {
  const names = await t.ev('Module.launcherSettings.names'), i = names.findIndex((n) => re.test(n));
  assert.ok(i >= 0, 'a row ' + re + ': ' + names.join(' | '));
  const [x, y] = await settingsRow(t, names[i]);
  t.since = t.requests.length;
  await t.click(x, y);
}
// a disc kept: its folder's record, waited for
const keptNamed = (t, name, ms) => t.until(`(() => { const d = Module.disc.kept().discs; return Object.keys(d).find((k) => d[k].name === ${JSON.stringify(name)}) || ''; })()`, ms, name + ' kept');

let seq = 0, ws;
const waiting = new Map(), listeners = new Set();
function send(method, params, sessionId) {
  return new Promise((resolve, reject) => {
    const id = ++seq;
    const late = setTimeout(() => { waiting.delete(id); reject(new Error('no reply to ' + method + ' in 300 s')); }, 300000);
    waiting.set(id, { resolve: (v) => { clearTimeout(late); resolve(v); }, reject: (e) => { clearTimeout(late); reject(e); } });
    ws.send(JSON.stringify({ id, method, params: params || {}, sessionId }));
  });
}
async function connect() {
  const v = await (await fetch(`http://127.0.0.1:${CDP}/json/version`)).json();
  ws = new WebSocket(v.webSocketDebuggerUrl);
  await new Promise((r) => { ws.onopen = r; });
  ws.onmessage = (e) => {
    const m = JSON.parse(e.data);
    if (m.id && waiting.has(m.id)) {
      const w = waiting.get(m.id);
      waiting.delete(m.id);
      m.error ? w.reject(new Error(m.error.message)) : w.resolve(m.result);
    } else listeners.forEach((l) => l(m));
  };
}
async function tab() {
  const { browserContextId } = await send('Target.createBrowserContext');
  const { targetId } = await send('Target.createTarget', { url: 'about:blank', browserContextId, width: 1000, height: 700 });
  const { sessionId } = await send('Target.attachToTarget', { targetId, flatten: true });
  await send('Page.addScriptToEvaluateOnNewDocument', { source: `try { if (!localStorage.getItem('bloomooSettings'))
    localStorage.setItem('bloomooSettings', JSON.stringify({ aliasing: 0, scaling: 0 })); } catch (e) {}` }, sessionId);
  const t = { sessionId, requests: [], errors: [], console: [], browserContextId };
  listeners.add((m) => {
    if (m.sessionId !== sessionId) return;
    if (m.method === 'Network.requestWillBeSent') t.requests.push(m.params.request.url);
    if (m.method === 'Runtime.exceptionThrown') t.errors.push(m.params.exceptionDetails.exception?.description || m.params.exceptionDetails.text);
    if (m.method === 'Runtime.consoleAPICalled') t.console.push(m.params.args.map((a) => a.value).join(' '));
  });
  await send('Page.bringToFront', {}, sessionId);
  await send('Page.enable', {}, sessionId);
  await send('Runtime.enable', {}, sessionId);
  await send('Network.enable', {}, sessionId);
  t.ev = async (expr) => {
    const r = await send('Runtime.evaluate', { expression: expr, returnByValue: true, awaitPromise: true }, sessionId);
    if (r.exceptionDetails) throw new Error(expr + ': ' + (r.exceptionDetails.exception?.description || r.exceptionDetails.text));
    return r.result.value;
  };
  t.go = async (q) => {
    await send('Page.bringToFront', {}, sessionId);
    await send('Page.navigate', { url: `http://127.0.0.1:${PORT}/${q}` }, sessionId);
    await sleep(300);
  };
  t.until = async (expr, ms, what) => {
    const t0 = Date.now();
    for (;;) {
      try {
        const v = await t.ev(expr);
        if (v) return v;
      } catch (e) {}
      if (Date.now() - t0 > ms) {
        console.error('console:', t.console.slice(-25).join('\n'), '\nerrors:', t.errors.join('\n'));
        throw new Error('timed out: ' + (what || expr));
      }
      await sleep(100);
    }
  };
  t.tap = async (x, y) => {
    await send('Input.dispatchTouchEvent', { type: 'touchStart', touchPoints: [{ x, y }] }, sessionId);
    await send('Input.dispatchTouchEvent', { type: 'touchEnd', touchPoints: [] }, sessionId);
  };
  t.click = async (x, y) => {
    await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y }, sessionId);
    await send('Input.dispatchMouseEvent', { type: 'mousePressed', x, y, button: 'left', clickCount: 1 }, sessionId);
    await send('Input.dispatchMouseEvent', { type: 'mouseReleased', x, y, button: 'left', clickCount: 1 }, sessionId);
  };
  t.drop = async (x, y, file) => {
    const data = { items: [], files: [file], dragOperationsMask: 1 };
    for (const type of ['dragEnter', 'dragOver', 'drop']) await send('Input.dispatchDragEvent', { type, x, y, data }, sessionId);
  };
  t.close = () => send('Target.disposeBrowserContext', { browserContextId });
  return t;
}

let server = null;
async function host() {
  server = spawn('python3', [SERVE, String(PORT), DIST], { stdio: ['ignore', 'ignore', 'ignore'] });
  for (let i = 0; i < 100; i++) {
    try {
      await fetch(`http://127.0.0.1:${PORT}/`);
      return;
    } catch (e) { await sleep(50); }
  }
  throw new Error('no server');
}

const PLACE = `(() => { const c = self.Module && Module.canvas, p = self.Module && Module.picture;
  if (!c || !p) { const W = innerWidth, H = innerHeight, k = Math.min(W / 800, H / 600); return [(W - 800 * k) / 2, (H - 600 * k) / 2, k, k]; }
  const b = c.getBoundingClientRect(), sx = b.width / p[4], sy = b.height / p[5];
  return [b.left + p[0] * sx, b.top + p[1] * sy, p[2] / 800 * sx, p[3] / 600 * sy]; })()`;
const toPage = async (t, x, y) => { const [l, tp, kx, ky] = await t.ev(PLACE); return [l + x * kx, tp + y * ky]; };
const inLauncher = (t) => t.until('typeof Module !== "undefined" && Module.canvas && Module.canvas.width > 400 && !!Module.gameChosen && Module.discOpen && Module.pictureShown', 60000, 'the launcher up');
// a row of the disc's pane (gamepicker.cpp tellPane "launcherMenu": the close button, then the rows)
const menuRow = async (t, i) => {
  const m = await t.ev('Module.launcherMenu'), r = m.rects.slice(4 + i * 4, 8 + i * 4);
  return toPage(t, r[0] + r[2] / 2, r[1] + r[3] / 2);
};
const settingsRow = async (t, name) => {
  const s = await t.ev('Module.launcherSettings'), i = s.names.indexOf(name), r = s.rects.slice(8 + i * 4, 12 + i * 4);
  return toPage(t, r[0] + r[2] / 2, r[1] + r[3] / 2);
};
// the engine picker up for a disc: its rows' names and values, the one under the pointer
async function pickerUp(t, what) {
  await t.until('Module.launcherMenu && Module.launcherMenu.open && Module.launcherMenu.names[1] === "disc engine"', 120000, 'the disc pane for ' + what);
  return t.ev('Module.launcherMenu');
}
async function runBest(t, m, label) {
  const best = m.hover;
  assert.ok(best >= 2, 'a row preselected: ' + JSON.stringify(m));
  assert.equal(m.names[best], label, 'the best engine: ' + m.names.join(' | '));
  assert.equal(m.values[best], 'best engine');
  const [x, y] = await menuRow(t, best);
  await t.click(x, y);
  await t.until('Module.gameMs > 0', 180000, 'the disc game running');
}
// what the page fetched of a packed game since the disc came (the launcher's own files, rikn's hand and gear in
// shared/, come before)
const gameData = (t, id) => t.requests.slice(t.since || 0).filter((u) => new RegExp('/data/(' + id + '|shared)/').test(u));

async function ufoDropped(t) {
  {
    await t.go('?nosw&st');
    await inLauncher(t);
    assert.equal(await t.ev('self.loadingMain || ""'), 'game', 'the single thread build');
    const [x, y] = await toPage(t, 400, 300);
    t.since = t.requests.length;
    await t.drop(x, y, UFO);
    const m = await pickerUp(t, 'ufo');
    log('ufo pane:', m.names.map((n, i) => n + '=' + m.values[i]).join(', '));
    assert.equal(m.values[1], 'PIKLIB71 2003-04-08');
    await runBest(t, m, 'PIKLib 7.1 (RiU)');
    assert.equal(await t.ev('Module.gameId'), 'riu');
    assert.deepEqual(await t.ev('[Module.discRun.port, Module.saveDir, Module.saveStore || ""]'), ['riu', '/save-riu', 'riu'],
      'the ufo disc is the packed game: its saves shared');
    assert.equal(await t.ev('Module.stateRelease'), 'packed', "its states the packed game's release");
    await t.until('Module.realPicture', 120000, "the game's picture");
    const ms = await t.ev('Module.gameMs');
    await sleep(3000);
    assert.ok((await t.ev('Module.gameMs')) > ms, 'the game goes on');
    assert.deepEqual(gameData(t, 'riu'), [], 'nothing of the packed riu fetched: ' + gameData(t, 'riu').slice(0, 8).join(' '));
    assert.deepEqual(t.errors, [], 'no page errors');
    // its game's files kept in a folder of its own
    const key = await keptNamed(t, 'Reksio i UFO [piklib71].iso', 240000);
    log('ufo ok: riu from the dropped disc, saves /save-riu, kept as discs/' + key);
  }
}

// kretes beside the ufo disc kept before it, in the same browser: two folders, two rows (the most recent first), each
// running its own pack after a reload
async function kretesPicked(t) {
  {
    await t.go('?nosw');
    await inLauncher(t);
    assert.equal(await t.ev('self.loadingMain || ""'), 'game-mt', 'the threaded build');
    await send('Page.setInterceptFileChooserDialog', { enabled: true }, t.sessionId);
    const choosers = [];
    listeners.add((e) => { if (e.sessionId === t.sessionId && e.method === 'Page.fileChooserOpened') choosers.push(e.params.backendNodeId); });
    const g = (await t.ev('Module.launcherSettings.rects')).slice(0, 4);
    let [x, y] = await toPage(t, g[0] + g[2] / 2, g[1] + g[3] / 2);
    await t.click(x, y);
    await t.until('Module.launcherSettings.open', 5000, 'the settings open');
    const names = await t.ev('Module.launcherSettings.names');
    assert.ok(names.indexOf('load custom iso') >= names.indexOf('load all data'), 'the disc row after the data rows: ' + names);
    [x, y] = await settingsRow(t, 'load custom iso');
    await t.click(x, y);
    for (let i = 0; i < 50 && !choosers.length; i++) await sleep(100);
    assert.equal(choosers.length, 1, 'the file picker opened inside the press');
    t.since = t.requests.length;
    await send('DOM.setFileInputFiles', { files: [KRETES], backendNodeId: choosers.shift() }, t.sessionId);
    const m = await pickerUp(t, 'kretes');
    log('kretes pane:', m.names.map((n, i) => n + '=' + m.values[i]).join(', '));
    await runBest(t, m, 'BlooMoo 2007-03-12 (RiKwA)');
    const [port, dir, store] = await t.ev('[Module.discRun.port, Module.saveDir, Module.saveStore]');
    assert.equal(port, 'rikwa');
    assert.ok(/^\/save-rikwa-disc-[0-9a-f]{8}-[0-9a-f]{16}$/.test(dir), 'a store of its own: ' + dir);
    assert.equal('/save-' + store, dir, 'the states by the same name');
    assert.equal(await t.ev('Module.stateRelease'), 'disc-' + dir.slice('/save-rikwa-disc-'.length), "its states the disc's own release");
    assert.match(await t.ev(`BloomooSaves.releaseRefusal({ release: 'packed' }, Module.stateRelease)`), /another disc or data release/,
      "a packed game's state refused here");
    await t.until('Module.realPicture', 180000, "the game's picture");
    await sleep(4000);
    assert.deepEqual(gameData(t, 'rikwa'), [], 'nothing of the packed rikwa fetched');
    assert.ok(t.console.some((l) => /disc .* on rikwa: saves in their own store/.test(l)), 'the engine says where the saves go');
    assert.deepEqual(t.errors, [], 'no page errors');
    assert.equal(await t.ev('Module.disc.hasReader()'), true, "the threaded build's disc reader made");
    // kept in a folder of its own beside the ufo disc's: only its game's files, one pack, no image
    const key = await keptNamed(t, 'Reksio i Kretes w Akcji.iso', 240000);
    const kept = folders(await t.ev(OPFS));
    log('kept in opfs:', JSON.stringify(kept));
    assert.equal(Object.keys(kept).length, 2, 'two discs side by side');
    const k = kept[key];
    assert.equal(key, dir.slice('/save-rikwa-disc-'.length), 'the folder named by the disc (its build and data print)');
    assert.equal(k['files.bin.part'], undefined, 'no part left');
    assert.equal(k.record.size, k['files.bin']);
    assert.equal(k.record.label, 'Reksio i Kretes w Akcji 2007-03-12');
    assert.equal(k.record.version, 3);
    assert.ok(k['files.bin'] > 300e6 && k['files.bin'] < 0.6 * fs.statSync(KRETES).size, 'the game files, not the image: ' + k['files.bin']);
    const ufoKey = Object.keys(kept).find((x) => x !== key);
    assert.equal(kept[ufoKey].record.label, 'Reksio i UFO 2003-04-08');
    await t.go('?nosw');
    await inLauncher(t);
    // the disc's own store in rikwa's menu (a row of its own) and in the settings' save all data
    const tag = dir.slice('/save-rikwa-disc-'.length);
    assert.equal(await t.ev('Module.discStores("rikwa")'), tag, 'the page has the store in its record');
    {
      const [ax, ay] = await toPage(t, 640, 411);
      await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x: ax, y: ay }, t.sessionId);
      await send('Input.dispatchMouseEvent', { type: 'mousePressed', x: ax, y: ay, button: 'right', clickCount: 1 }, t.sessionId);
      await send('Input.dispatchMouseEvent', { type: 'mouseReleased', x: ax, y: ay, button: 'right', clickCount: 1 }, t.sessionId);
      await t.until('Module.launcherMenu && Module.launcherMenu.open && Module.launcherMenu.game === "rikwa"', 10000, "rikwa's menu");
      const row = await t.until(`(() => { const m = Module.launcherMenu, i = m.names.findIndex((n) => /^disc 2007-03-12 /.test(n));
        return i >= 0 && !/reading/.test(m.values[i]) ? m.names[i] + '=' + m.values[i] : ''; })()`, 10000, "the disc's row in rikwa's menu");
      assert.ok(/=(\d+ files?|no saves)$/.test(row), 'its files: ' + row);
      log("rikwa's menu:", row);
      await send('Input.dispatchKeyEvent', { type: 'keyDown', key: 'Escape', code: 'Escape', windowsVirtualKeyCode: 27 }, t.sessionId);
      await send('Input.dispatchKeyEvent', { type: 'keyUp', key: 'Escape', code: 'Escape', windowsVirtualKeyCode: 27 }, t.sessionId);
      await t.until('!Module.launcherMenu.open', 5000, 'the menu closed');
    }
    const names2 = await openSettings(t);
    const packed = await t.until(`(() => { const d = Module.dataMenu.current(); return d && d.prepared && d.discs.length ? d.discs.map((x) => x.id).join(' ') : ''; })()`,
      20000, "save all data's zip with the disc");
    assert.equal(packed, 'rikwa-disc-' + tag, 'the disc in save all data');
    const zipDiscs = await t.ev(`BloomooSaves.readData(Module.dataMenu.current().prepared.bytes, 'x.zip', ['rikwa']).then((d) => Object.keys(d.discs).join(' '))`);
    assert.equal(zipDiscs, 'rikwa-disc-' + tag, "the zip's manifest lists it");
    // a row a disc, the most recent first, under "load custom iso"
    const at = names2.indexOf('load custom iso');
    assert.deepEqual(names2.slice(at + 1), ['Reksio i Kretes w Akcji 2007-03-12', 'Reksio i UFO 2003-04-08'], 'the kept discs: ' + names2);
    assert.deepEqual(await t.ev(`Module.launcherSettings.values.slice(${at + 1})`), ['open', 'open']);
    await pressRow(t, /^Reksio i Kretes w Akcji 2007-03-12$/);
    const m2 = await pickerUp(t, 'kretes kept');
    await runBest(t, m2, 'BlooMoo 2007-03-12 (RiKwA)');
    assert.equal(await t.ev('Module.saveDir'), dir, 'the same store');
    await t.until('Module.realPicture', 180000, "the game's picture");
    assert.deepEqual(gameData(t, 'rikwa'), [], 'nothing of the packed rikwa fetched');
    log('kretes ok: rikwa on the threaded build, saves ' + dir + ', again from its kept files after a reload');
    // and the ufo disc from its own row
    await t.go('?nosw&st');
    await inLauncher(t);
    await openSettings(t);
    await pressRow(t, /^Reksio i UFO 2003-04-08$/);
    const m3 = await pickerUp(t, 'ufo kept');
    await runBest(t, m3, 'PIKLib 7.1 (RiU)');
    assert.equal(await t.ev('Module.saveDir'), '/save-riu');
    await t.until('Module.realPicture', 180000, "the game's picture");
    assert.deepEqual(gameData(t, 'riu'), [], 'nothing of the packed riu fetched');
    log('ufo ok: again from its kept files, beside kretes');
  }
}

// a copy cut short is never offered: a folder with only files.bin.part, one whose record says
// another size, one with a pack and no record; all gone at the next visit, and the settings say so
async function unfinishedIgnored() {
  const t = await tab();
  try {
    await t.go('?nosw&st');
    await inLauncher(t);
    await t.ev(`(async () => {
      const copy = (dir, file, to) => new Promise((ok, no) => {
        const w = new Worker(URL.createObjectURL(new Blob([BloomooDisc.copierSource()])));
        w.onmessage = (e) => { if (e.data.total) return; w.terminate(); e.data.ok ? ok() : no(new Error(e.data.why)); };
        w.postMessage({ dir, file, to });
      });
      const bytes = new Blob([new Uint8Array(4096).fill(7)]);
      await copy('0000aaaa-0000000000000001', bytes, 'files.bin.part');
      await copy('0000aaaa-0000000000000002', bytes, 'files.bin');
      await copy('0000aaaa-0000000000000002', new Blob([JSON.stringify({ name: 'x.iso', label: 'x', size: 99, at: 1, headerSize: 8, headerHash: 1, version: 3 })]), 'kept.json');
      await copy('0000aaaa-0000000000000003', bytes, 'files.bin');
      return 1; })()`);
    assert.equal(Object.keys(folders(await t.ev(OPFS))).length, 3, 'three unfinished copies');
    await t.go('?nosw&st');
    await inLauncher(t);
    await t.until('Module.disc.cleaned() === 3', 10000, 'the three removed');
    assert.deepEqual(Object.keys(await t.ev('Module.disc.kept().discs')), [], 'none offered');
    assert.deepEqual(Object.keys(folders(await t.ev(OPFS))), [], 'none left');
    const names = await openSettings(t);
    const i = names.indexOf('unfinished iso copy');
    assert.ok(i >= 0 && i === names.length - 1, 'the note last: ' + names);
    assert.equal((await t.ev('Module.launcherSettings.values'))[i], 'removed 3');
    assert.equal(names[i - 1], 'load custom iso', 'no disc row');
    log('unfinished ok: three copies cut short not offered, removed, said so');
  } finally { await t.close(); }
}

// a conversion at the launcher followed by its row's notes: its folder's key once the copy of before is gone
async function converted(t, what) {
  const notes = new Set();
  const t0 = Date.now();
  for (;;) {
    const st = await t.ev('(() => { const k = Module.disc.kept(); return { legacy: k.legacy && k.legacy.note, keys: Object.keys(k.discs) }; })()');
    if (st.legacy) notes.add(st.legacy.replace(/\d+%/, 'n%'));
    if (!st.legacy && notes.size && st.keys.length) {
      log('conversion of ' + what + ':', [...notes].join(' | '));
      assert.ok([...notes].some((n) => /^converting/.test(n)), 'the row said it converts');
      return st.keys[0];
    }
    if ((st.legacy && /not converted/.test(st.legacy)) || Date.now() - t0 > 300000) throw new Error('the conversion: ' + st.legacy + ' ' + [...notes].join(' | '));
    await sleep(100);
  }
}

// a whole image kept by the build before (discs/disc.iso with its record of then): at the launcher its game's files go
// into a pack, the row says so meanwhile, and the image goes only once the pack is whole; the row then runs the pack
async function imageConverted() {
  const t = await tab();
  try {
    await t.go('?nosw&st');
    await inLauncher(t);
    // the page of before kept the piraci disc whole
    await t.ev(`(() => { const i = document.createElement('input'); i.type = 'file'; i.id = 'seed'; document.body.appendChild(i); return 1; })()`);
    const doc = await send('DOM.getDocument', {}, t.sessionId);
    const { nodeId } = await send('DOM.querySelector', { nodeId: doc.root.nodeId, selector: '#seed' }, t.sessionId);
    await send('DOM.setFileInputFiles', { files: [PIRACI], nodeId }, t.sessionId);
    const size = fs.statSync(PIRACI).size;
    await t.ev(`(async () => {
      const f = document.getElementById('seed').files[0];
      const copy = (file, to) => new Promise((ok, no) => {
        const w = new Worker(URL.createObjectURL(new Blob([BloomooDisc.copierSource()])));
        w.onmessage = (e) => { if (e.data.total) return; w.terminate(); e.data.ok ? ok() : no(new Error(e.data.why)); };
        w.postMessage({ file, to });
      });
      await copy(f, 'disc.iso');
      await copy(new Blob([JSON.stringify({ name: f.name, size: f.size })]), 'kept.json');
      return 1; })()`);
    assert.equal((await t.ev(OPFS))['disc.iso'], size, 'the image of before');
    await t.go('?nosw&st');
    await inLauncher(t);
    const key = await converted(t, 'the image');
    let kept = await t.ev(OPFS);
    log('after the conversion:', JSON.stringify(kept));
    assert.equal(kept['disc.iso'], undefined, 'the image gone once the pack was whole');
    assert.equal(kept.record, undefined, "the build before's record gone");
    const k = kept[key];
    assert.equal(k.record.name, 'Reksio i Skarb Pirat\u00f3w [piklib61].iso');
    assert.equal(k.record.size, k['files.bin']);
    assert.ok(k['files.bin'] < size, 'the game files only');
    // the one pack of the build before (discs/files.bin, kept.json version 2): moved into its folder the same way
    await t.ev(`(async () => {
      const top = await (await navigator.storage.getDirectory()).getDirectoryHandle('discs');
      const f = await (await (await top.getDirectoryHandle(${JSON.stringify(key)})).getFileHandle('files.bin')).getFile();
      const copy = (file, to) => new Promise((ok, no) => {
        const w = new Worker(URL.createObjectURL(new Blob([BloomooDisc.copierSource()])));
        w.onmessage = (e) => { if (e.data.total) return; w.terminate(); e.data.ok ? ok() : no(new Error(e.data.why)); };
        w.postMessage({ file, to });
      });
      await copy(f, 'files.bin');
      await copy(new Blob([JSON.stringify({ name: ${JSON.stringify(k.record.name)}, size: f.size, version: 2 })]), 'kept.json');
      await top.removeEntry(${JSON.stringify(key)}, { recursive: true });
      return 1; })()`);
    await t.go('?nosw&st');
    await inLauncher(t);
    assert.equal(await converted(t, 'the one pack'), key, 'the same folder');
    kept = await t.ev(OPFS);
    assert.equal(kept['files.bin'], undefined, "the one pack of before gone");
    assert.equal(kept[key]['files.bin'], k['files.bin']);
    // run from the pack: the picker identifies it as the disc
    await openSettings(t);
    // (the launcher made its rows as the page came, the row the copy of before had then runs the folder now)
    await pressRow(t, /^Reksio i Skarb Pirat.w( \[piklib61\]\.iso| 2002-10-03)$/);
    const m = await pickerUp(t, 'piraci from its pack');
    assert.equal(m.values[1], 'PIKLIB61 2002-10-03');
    await runBest(t, m, 'PIKLib 6.1 (RiSP)');
    await t.until('Module.realPicture', 180000, "the game's picture");
    assert.deepEqual(gameData(t, 'risp'), [], 'nothing of the packed risp fetched');
    assert.deepEqual(t.errors, [], 'no page errors');
    log('piraci ok: the image of before converted to its game files, run from them');
  } finally { await t.close(); }
}

async function zwierzetaRefused() {
  const t = await tab();
  try {
    await t.go('?nosw&st');
    await inLauncher(t);
    const [x, y] = await toPage(t, 400, 300);
    await t.drop(x, y, ZWIERZETA);
    const m = await pickerUp(t, 'zwierzeta');
    log('zwierzeta pane:', m.names.map((n, i) => n + '=' + m.values[i]).join(', '));
    assert.equal(m.names[2], 'not supported');
    assert.equal(m.names.length, 3, 'no engine to run it on');
    log('zwierzeta ok: not supported');
  } finally { await t.close(); }
}

(async () => {
  for (const f of [UFO, KRETES, ZWIERZETA, PIRACI]) if (!fs.existsSync(f)) { log('no ' + f + ': skipped'); process.exit(0); }
  await host();
  await connect();
  const only = process.env.ONLY || '';
  try {
    if (!only || only === 'kept') {
      const t = await tab();
      try {
        await ufoDropped(t);
        await kretesPicked(t);
      } finally { await t.close(); }
    }
    if (!only || only === 'zwierzeta') await zwierzetaRefused();
    if (!only || only === 'unfinished') await unfinishedIgnored();
    if (!only || only === 'convert') await imageConverted();
    log('all ok');
  } finally {
    ws.close();
    server.kill();
  }
})().catch((e) => { console.error(e); if (server) server.kill(); process.exit(1); });
