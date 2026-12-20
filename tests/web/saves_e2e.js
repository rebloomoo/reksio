// the save box end to end, in a chrome started with --remote-debugging-port (not part of ctest):
//   python3 tools/serve.py 8211 build/web/dist &
//   node tests/web/saves_e2e.js http://127.0.0.1:8211 SEED_DIR [http://127.0.0.1:9333] [OUT_DIR]
// (E2E_QUERY=x replaces the page's default ?nosw, e.g. E2E_QUERY=sw to go through the worker;
// E2E_SINGLE=1 runs the single thread build)
// SEED_DIR holds .dta files for common/save (e.g. a desktop run's saves). it opens its own tab:
// seeds the saves and checks the slot menu shows them, opens the box with a five finger tap
// (the game must hold, and fast forward must not start), downloads through a mocked share
// sheet and through <a download>, clears the site's storage, loads the zip back and checks
// the files and the slot menu are as before
'use strict';
if (process.argv.includes('--help') || process.argv.includes('-h')) {
  console.log(`usage: node tests/web/saves_e2e.js BASE_URL SEED_DIR [CDP_URL] [OUT_DIR]
the save box end to end in a chrome with --remote-debugging-port. not in ctest. SEED_DIR holds .dta
files for common/save. cdp default http://127.0.0.1:9333, out default a new temp folder.

  -h, --help  this text

environment:
  E2E_QUERY   replaces the page's default ?nosw (E2E_QUERY=sw goes through the worker)
  E2E_SINGLE  the single thread build

example:
  python3 tools/serve.py 8211 build/web/dist &
  node tests/web/saves_e2e.js http://127.0.0.1:8211 /tmp/seed`);
  process.exit(0);
}
const assert = require('assert');
const fs = require('fs');
const path = require('path');
const { execFileSync } = require('child_process');

const BASE = process.argv[2];
const SEED = process.argv[3];
const CDP = process.argv[4] || 'http://127.0.0.1:9333';
const OUT = process.argv[5] || require('./tmpdirs').mkTemp('saves-e2e-');
if (!BASE || !SEED) {
  console.error('usage: node saves_e2e.js BASE_URL SEED_DIR [CDP_URL] [OUT_DIR]');
  process.exit(2);
}
const URL_ = BASE + '/?' + (process.env.E2E_QUERY || 'nosw') + '&game=rikn&scene=MENUSLOTY';
const origin = new URL(BASE).origin;
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const log = (...a) => console.log('[e2e]', ...a);

let ws, seq = 0;
const waiting = new Map(), listeners = [];
function send(method, params = {}) {
  const id = ++seq;
  ws.send(JSON.stringify({ id, method, params }));
  return new Promise((res, rej) => waiting.set(id, { res, rej, method }));
}
function on(method, fn) { listeners.push({ method, fn }); }
async function ev(expr) {
  const r = await send('Runtime.evaluate', { expression: expr, awaitPromise: true, returnByValue: true });
  if (r.exceptionDetails) throw new Error(expr.slice(0, 80) + ': ' + JSON.stringify(r.exceptionDetails).slice(0, 400));
  return r.result.value;
}
async function until(expr, ms, what) {
  const t0 = Date.now();
  for (;;) {
    let v = null;
    try { v = await ev(expr); } catch (e) {}
    if (v) return v;
    if (Date.now() - t0 > ms) throw new Error('timed out: ' + (what || expr));
    await sleep(100);
  }
}
async function load(url) {
  await send('Page.navigate', { url });
  await sleep(300);
  await until("typeof FS !== 'undefined' && typeof Module !== 'undefined' && Module.gameMs > 4000 && !!Module.showSaveBox", 90000, 'game running');
}
async function shot(name) {
  const d = (await send('Page.captureScreenshot', { format: 'png' })).data;
  fs.writeFileSync(path.join(OUT, name + '.png'), Buffer.from(d, 'base64'));
  return d;
}
// fraction of pixels that differ inside the first two slot bars (the background picture
// changes from run to run), worked out by the page; 1024x768, the picture fills the height
async function differ(a, b) {
  return ev(`(async () => {
    async function px(b64) {
      const bm = await createImageBitmap(await (await fetch('data:image/png;base64,' + b64)).blob());
      const c = new OffscreenCanvas(bm.width, bm.height), g = c.getContext('2d');
      g.drawImage(bm, 0, 0);
      return g.getImageData(0, 0, bm.width, bm.height).data;
    }
    const x = await px(${JSON.stringify(a)}), y = await px(${JSON.stringify(b)});
    let n = 0, all = 0;
    for (const [x0, y0, x1, y1] of [[680, 272, 860, 318], [680, 375, 860, 420]])
      for (let py = y0; py < y1; py++)
        for (let px = x0; px < x1; px++) {
          const i = (py * 1024 + px) * 4;
          all++;
          if (Math.abs(x[i] - y[i]) + Math.abs(x[i + 1] - y[i + 1]) + Math.abs(x[i + 2] - y[i + 2]) > 30) n++;
        }
    return n / all;
  })()`);
}
const listSaves = `(() => {
  const out = {};
  (function walk(d, p) {
    for (const n of FS.readdir(d)) {
      if (n === '.' || n === '..') continue;
      const f = d + '/' + n, st = FS.stat(f);
      if (FS.isDir(st.mode)) walk(f, p + n + '/');
      else { const b = FS.readFile(f); let h = 0; for (const c of b) h = (h * 31 + c) >>> 0; out[p + n] = b.length + ':' + h; }
    }
  })(Module.saveDir, '');
  return out;
})()`;
// fingers land 20 ms apart and lift together, like a quick five finger tap
async function tap(n, y = 300) {
  const pts = [];
  for (let i = 0; i < n; i++) {
    pts.push({ x: 150 + i * 90, y, id: i + 1, radiusX: 5, radiusY: 5, force: 1 });
    await send('Input.dispatchTouchEvent', { type: 'touchStart', touchPoints: pts.slice() });
    await sleep(20);
  }
  await sleep(60);
  await send('Input.dispatchTouchEvent', { type: 'touchEnd', touchPoints: [] });
}
async function click(sel) {
  const r = await ev(`(() => { const b = document.querySelector(${JSON.stringify(sel)}).getBoundingClientRect(); return [b.left + b.width / 2, b.top + b.height / 2]; })()`);
  for (const type of ['mousePressed', 'mouseReleased'])
    await send('Input.dispatchMouseEvent', { type, x: r[0], y: r[1], button: 'left', clickCount: 1 });
}
// one finger tap on an element (an expression), or the page's top left corner
async function touchAt(elExpr) {
  const r = elExpr ? await ev(`(() => { const b = (${elExpr}).getBoundingClientRect(); return [b.left + 5, b.top + 5]; })()`) : [20, 20];
  await send('Input.dispatchTouchEvent', { type: 'touchStart', touchPoints: [{ x: r[0], y: r[1], id: 9 }] });
  await send('Input.dispatchTouchEvent', { type: 'touchEnd', touchPoints: [] });
  await sleep(150);
}
async function openBox() {
  const before = await ev('Module.gameMs');
  await tap(5);
  await until("!!document.getElementById('savebox') && !!document.getElementById('savebox').parentNode", 5000, 'save box open');
  const after = await ev('Module.gameMs');
  // the tap took ~250 ms; fast forward would have pushed the clock on by seconds
  assert.ok(after - before < 1500, 'no fast forward during the tap: ' + (after - before) + ' ms');
  assert.strictEqual(await ev('Module.saveBoxOpen'), 1);
  // the game holds
  await sleep(300);
  const g0 = await ev('Module.gameMs');
  await sleep(700);
  assert.strictEqual(await ev('Module.gameMs'), g0, 'game clock held while the box is open');
}

(async () => {
  const tab = await (await fetch(CDP + '/json/new?about:blank', { method: 'PUT' })).json();
  ws = new WebSocket(tab.webSocketDebuggerUrl);
  await new Promise((r, j) => { ws.onopen = r; ws.onerror = j; });
  ws.onmessage = (m) => {
    const d = JSON.parse(m.data);
    if (d.id && waiting.has(d.id)) {
      const w = waiting.get(d.id);
      waiting.delete(d.id);
      d.error ? w.rej(new Error(w.method + ': ' + d.error.message)) : w.res(d.result);
    } else if (d.method) listeners.filter((l) => l.method === d.method).forEach((l) => l.fn(d.params));
  };
  const consoleLines = [];
  on('Runtime.consoleAPICalled', (p) => consoleLines.push(p.args.map((a) => a.value).join(' ')));
  on('Runtime.exceptionThrown', (p) => consoleLines.push('EXC ' + JSON.stringify(p.exceptionDetails).slice(0, 300)));
  try {
    await send('Page.enable');
    await send('Runtime.enable');
    await send('Emulation.setDeviceMetricsOverride', { width: 1024, height: 768, deviceScaleFactor: 1, mobile: false });
    await send('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 10 });
    // screenshots are compared: nearest aliasing, and fit, the picture filling the height as the spots below have it
    await send('Page.addScriptToEvaluateOnNewDocument', { source: `try { if (!localStorage.getItem('bloomooSettings'))
      localStorage.setItem('bloomooSettings', JSON.stringify({ aliasing: 0, scaling: 1 })); } catch (e) {}` });
    // E2E_SINGLE=1: the page picks the single thread build
    if (process.env.E2E_SINGLE)
      await send('Page.addScriptToEvaluateOnNewDocument', { source: "Object.defineProperty(self, 'crossOriginIsolated', { value: false })" });
    await send('Storage.clearDataForOrigin', { origin, storageTypes: 'all' });

    // 1. no saves: the slot menu as it is empty
    await load(URL_);
    log('build:', await ev("[...document.scripts].map((s) => s.src).filter((s) => /game(-mt)?\\.js/.test(s)).join(' ')"));
    log('fresh saves:', JSON.stringify(await ev(listSaves)));
    await sleep(1500);
    const empty = await shot('1-empty');

    // 2. seeded saves, stored, the page loaded again: the engine reads them
    const seed = {};
    for (const f of fs.readdirSync(SEED).filter((f) => f.endsWith('.dta'))) seed[f] = fs.readFileSync(path.join(SEED, f)).toString('base64');
    await ev(`(async () => {
      const s = ${JSON.stringify(seed)};
      try { FS.mkdirTree(Module.saveDir + '/common/save'); } catch (e) {}
      for (const k in s) FS.writeFile(Module.saveDir + '/common/save/' + k, Uint8Array.from(atob(s[k]), (c) => c.charCodeAt(0)));
      storeSaves();
      while (Module.savePushing || Module.savePending) await new Promise((r) => setTimeout(r, 20));
      return 1;
    })()`);
    await load(URL_);
    const saved = await ev(listSaves);
    log('seeded saves:', JSON.stringify(saved));
    await sleep(1500);
    const full = await shot('2-seeded');
    const dSeed = await differ(empty, full);
    log('slot bars, empty vs seeded: ' + (dSeed * 100).toFixed(1) + '% of pixels differ');
    assert.ok(dSeed > 0.5, 'the seeded saves show in the slot menu');

    // 3. the box from a five finger tap; three fingers held fast forward; a touch on the
    // box never reaches the canvas
    await openBox();
    await ev("window.__canvasTouches = 0; Module.canvas.addEventListener('touchstart', () => window.__canvasTouches++); 1");
    await shot('box');
    // a box a touch opened has the states alone: no download or load of the game's saves
    assert.strictEqual(await ev("getComputedStyle(document.querySelector('#savebox .dl')).display"), 'none', 'touch: no download save');
    assert.strictEqual(await ev("getComputedStyle(document.querySelector('#savebox .load')).display"), 'none', 'touch: no load save');
    // a tap on the panel does nothing, one beside it closes the box (step 5); neither reaches
    // the canvas
    await touchAt("document.querySelector('#savebox h1')");
    assert.strictEqual(await ev('Module.saveBoxOpen'), 1);
    assert.strictEqual(await ev('window.__canvasTouches'), 0, 'touches on the box stay off the canvas');
    // the game's saves from the box escape opens (the pc's): closed by escape, opened again the same way
    await ev("window.dispatchEvent(new KeyboardEvent('keydown', { key: 'Escape' })), 1");
    await until('!Module.saveBoxOpen', 5000, 'closed by escape');
    await ev('Module.showSaveBox(), 1');
    await until("!document.querySelector('#savebox .dl').disabled", 5000, 'zip packed');

    // 4a. download through the share sheet (mocked, as the installed ios app has it)
    await ev(`navigator.canShare = (d) => !!(d && d.files); navigator.share = async (d) => {
      const f = d.files[0]; window.__shared = { name: f.name, type: f.type,
        b64: btoa(String.fromCharCode.apply(null, new Uint8Array(await f.arrayBuffer()))) }; }; 1`);
    await click('#savebox .dl');
    const sh = await until('window.__shared', 5000, 'shared');
    log('shared:', sh.name, sh.type, sh.b64.length * 3 / 4 | 0, 'bytes');
    assert.match(sh.name, /^rikn-save-\d{4}-\d{2}-\d{2}_\d{2}-\d{2}-\d{2}\.zip$/);
    assert.strictEqual(sh.type, 'application/zip');
    const zipPath = path.join(OUT, sh.name);
    fs.writeFileSync(zipPath, Buffer.from(sh.b64, 'base64'));
    const listing = execFileSync('/usr/bin/unzip', ['-l', zipPath]).toString();
    log(listing.trim().split('\n').slice(3, -2).join('\n'));
    execFileSync('/usr/bin/unzip', ['-tq', zipPath]);
    const unz = path.join(OUT, 'unzipped');
    execFileSync('/usr/bin/ditto', ['-x', '-k', zipPath, unz]);
    // the zip holds the save folder as it is now (the game rewrites global_info.dta itself)
    const now = await ev(listSaves);
    const hash = (b) => { let h = 0; for (const c of b) h = (h * 31 + c) >>> 0; return b.length + ':' + h; };
    for (const k of Object.keys(now)) assert.strictEqual(hash(fs.readFileSync(path.join(unz, k))), now[k], k);
    for (const f of Object.keys(seed))
      if (f !== 'global_info.dta') assert.ok(fs.readFileSync(path.join(unz, 'common/save', f)).equals(fs.readFileSync(path.join(SEED, f))), f);

    // 4b. a plain download where there is no share sheet
    const dlDir = fs.mkdtempSync(path.join(OUT, 'downloads-'));
    await send('Page.setDownloadBehavior', { behavior: 'allow', downloadPath: dlDir });
    await ev('navigator.canShare = () => false; 1');
    await click('#savebox .dl');
    const t0 = Date.now();
    let got = null;
    while (!got && Date.now() - t0 < 10000) {
      got = fs.readdirSync(dlDir).find((f) => f.endsWith('.zip'));
      await sleep(100);
    }
    assert.ok(got, 'downloaded through <a download>');
    await sleep(300);
    assert.ok(fs.readFileSync(path.join(dlDir, got)).equals(fs.readFileSync(zipPath)), 'the same zip both ways');
    log('downloaded:', got);

    // 5. close with a tap beside the panel: the game goes on
    await touchAt(null);
    assert.strictEqual(await ev('window.__canvasTouches'), 0, 'touches beside the panel stay off the canvas');
    const g0 = await ev('Module.gameMs');
    await sleep(500);
    assert.ok((await ev('Module.gameMs')) > g0, 'the game runs again after closing');
    assert.strictEqual(await ev('Module.saveBoxOpen'), 0);

    // 6. storage cleared (the page left first, its last push on pagehide would bring them back)
    await send('Page.navigate', { url: 'about:blank' });
    await sleep(500);
    await send('Storage.clearDataForOrigin', { origin, storageTypes: 'all' });
    await load(URL_);
    const cleared = await ev(listSaves);
    log('after clearing:', JSON.stringify(cleared));
    assert.ok(!Object.keys(seed).some((f) => cleared['common/save/' + f] === saved['common/save/' + f] && f !== 'global_info.dta'), 'saves gone');
    await sleep(1500);
    const blank = await shot('3-cleared');
    const dClear = await differ(empty, blank);
    log('slot bars, empty vs cleared: ' + (dClear * 100).toFixed(1) + '%');
    assert.ok(dClear < 0.05, 'cleared: the slots are empty again');

    // 7. a bad zip: an error in the box, nothing changed
    await openBox();
    const evil = path.join(OUT, 'evil.zip');
    const Z = require(path.join(__dirname, '../../web/saves.js'));
    fs.writeFileSync(evil, await Z.writeZip([{ name: '../../evil.dta', data: new TextEncoder().encode('x') }]));
    const doc = await send('DOM.getDocument', { depth: 0 });
    let input = await send('DOM.querySelector', { nodeId: doc.root.nodeId, selector: '#savebox input' });
    await send('DOM.setFileInputFiles', { files: [evil], nodeId: input.nodeId });
    const err = await until("document.querySelector('#savebox .msg.err') && document.querySelector('#savebox .msg').textContent", 5000, 'error shown');
    log('bad zip:', err);
    assert.match(err, /unsafe path/);
    assert.deepStrictEqual(await ev(listSaves), cleared, 'a bad zip changes nothing');

    // 8. the downloaded zip loads back (with the question first when there are saves), the
    // game starts over in the page and the engine has them again
    let reloaded = false;
    on('Page.frameNavigated', (p) => { if (!p.frame.parentId) reloaded = true; });
    input = await send('DOM.querySelector', { nodeId: doc.root.nodeId, selector: '#savebox input' });
    await send('DOM.setFileInputFiles', { files: [zipPath], nodeId: input.nodeId });
    if (Object.keys(cleared).length) {
      await until("document.querySelector('#savebox .warn').style.display !== 'none'", 5000, 'asked');
      log('asked:', await ev("document.querySelector('#savebox .msg').textContent"));
      await click('#savebox .warn');
    }
    // the game starts over in the page, which never reloads (a phone's tab came back empty)
    await ev('self.pageMark = 7, 1');
    await until('!Module.gameMs', 15000, 'the game ended');
    assert.ok(!reloaded, 'no reload');
    await until('Module.gameMs > 0', 60000, 'the game again');
    assert.ok(!reloaded && (await ev('self.pageMark')) === 7, 'the same page');
    await until("typeof FS !== 'undefined' && Module.gameMs > 4000", 90000, 'game after load');
    const back = await ev(listSaves);
    log('loaded back:', JSON.stringify(back));
    for (const f of Object.keys(seed)) if (f !== 'global_info.dta') assert.strictEqual(back['common/save/' + f], saved['common/save/' + f], f);
    await sleep(1500);
    const again = await shot('4-loaded');
    const dBack = await differ(full, again), dEmpty = await differ(empty, again);
    log('slot bars after loading: ' + (dBack * 100).toFixed(1) + '% off the seeded one, ' + (dEmpty * 100).toFixed(1) + '% off the empty one');
    assert.ok(dBack < 0.05 && dEmpty > 0.5, 'the slot menu shows the loaded saves');
    log('ok, files in', OUT);
  } catch (e) {
    console.error(e);
    console.error(consoleLines.slice(-30).join('\n'));
    process.exitCode = 1;
  } finally {
    try { await send('Storage.clearDataForOrigin', { origin, storageTypes: 'all' }); } catch (e) {}
    ws.close();
    await fetch(CDP + '/json/close/' + tab.id).catch(() => {});
  }
})();
