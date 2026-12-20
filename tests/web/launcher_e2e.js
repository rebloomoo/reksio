// the launcher and the games side by side, end to end in a headless muted chrome (not part of
// ctest, it needs chrome and a dist with both games):
//   chrome --headless=new --mute-audio --remote-debugging-port=9445 --user-data-dir=/tmp/le about:blank &
//   node tests/web/launcher_e2e.js DIST [CDP_PORT] [PORT]
// each case in a fresh browser context, over tools/serve.py and python's http.server (no byte ranges):
//   the launcher in the canvas: nothing of a game fetched before a choice, a tap where no art is does nothing, six
//   in colour (risp, riu, ric, riwc, rikn, rikwa), riwc's starts riwc, ric's ric, riu's riu and risp's risp, riu's and
//   risp's cursor drawn in the picture at the mouse and the finger,
//   touch and mouse start the game named in the same page, no navigation, the url as it was, one
//   wasm; a refresh is the launcher; a new worker taking over throws nobody out; ?game= skips it;
//   rikn's saves from the old store move over once;
//   a file both games use is fetched by the first and comes from the cache for the second; each
//   game has its own save store; the launcher's sounds start once and play to their end through ios's focus and
//   pageshow; a game's menu opens on a right click, a held mouse or finger and picks no game, its download and load of
//   the saves and its clearing of the downloaded data work and leave the saves
'use strict';
if (process.argv.includes('--help') || process.argv.includes('-h')) {
  console.log(`usage: node tests/web/launcher_e2e.js [DIST] [CDP_PORT] [PORT]
the launcher and the games side by side in a headless muted chrome. not in ctest. defaults:
build/web/dist, 9445, 8793.

  -h, --help  this text
  --list      the names of the run's steps, one a line

environment:
  CASES=a,b   only these steps (in the run's order); each step's time is then logged as [case]
  CASE_TIMES=1  the whole run, each step's time logged
  ONLY=name [REPEAT=n]  that check alone, n times

example:
  chrome --headless=new --mute-audio --remote-debugging-port=9445 --user-data-dir=/tmp/le about:blank &
  node tests/web/launcher_e2e.js build/web/dist`);
  process.exit(0);
}
const assert = require('assert');
const fs = require('fs');
const os = require('os');
const path = require('path');
const { mkTemp } = require('./tmpdirs');
const { spawn, execSync } = require('child_process');

const DIST = path.resolve(process.argv[2] || path.join(__dirname, '../../build/web/dist'));
const CDP = process.argv[3] || '9445', PORT = +(process.argv[4] || 8793);
const SERVE = path.join(__dirname, '../../tools/serve.py');
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const log = (...a) => console.log('[launcher]', ...a);

let seq = 0, ws;
const waiting = new Map(), listeners = new Set();
function send(method, params, sessionId) {
  return new Promise((resolve, reject) => {
    const id = ++seq;
    // a reply that never comes fails the run by name, it does not hang it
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

// a fresh profile's tab, with what it asks for and what goes wrong written down. the checks look at what the
// page shows, so unless told otherwise a fresh profile starts with nearest aliasing and integer scaling (at
// density 1, chrome's own here): the picture's pixels are then the game's own, unblended
async function tab({ pin = true } = {}) {
  const { browserContextId } = await send('Target.createBrowserContext');
  const { targetId } = await send('Target.createTarget', { url: 'about:blank', browserContextId, width: 1000, height: 700 });
  const { sessionId } = await send('Target.attachToTarget', { targetId, flatten: true });
  if (pin) {
    await send('Page.addScriptToEvaluateOnNewDocument', { source: `try { if (!localStorage.getItem('bloomooSettings'))
      localStorage.setItem('bloomooSettings', JSON.stringify({ aliasing: 0, scaling: 0 })); } catch (e) {}` }, sessionId);
  }
  const t = { sessionId, requests: [], posts: [], errors: [], console: [], browserContextId, targetId };
  listeners.add((m) => {
    if (m.sessionId !== sessionId) return;
    if (m.method === 'Network.requestWillBeSent') {
      t.requests.push(m.params.request.url);
      if (m.params.request.postData) t.posts.push(m.params.request.postData);
    }
    if (m.method === 'Runtime.exceptionThrown') t.errors.push(m.params.exceptionDetails.exception?.description || m.params.exceptionDetails.text);
    if (m.method === 'Runtime.consoleAPICalled') t.console.push(m.params.args.map((a) => a.value).join(' '));
  });
  await send('Page.bringToFront', {}, sessionId);
  t.navigations = 0;
  listeners.add((m) => { if (m.sessionId === sessionId && m.method === 'Page.frameNavigated' && !m.params.frame.parentId) t.navigations++; });
  await send('Page.enable', {}, sessionId);
  await send('Runtime.enable', {}, sessionId);
  await send('Network.enable', {}, sessionId);
  t.ev = async (expr) => {
    const r = await send('Runtime.evaluate', { expression: expr, returnByValue: true, awaitPromise: true }, sessionId);
    if (r.exceptionDetails) throw new Error(expr + ': ' + (r.exceptionDetails.exception?.description || r.exceptionDetails.text));
    return r.result.value;
  };
  t.go = async (q) => {
    // closing another test's tab can leave this one hidden, and a hidden page holds the game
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
      if (Date.now() - t0 > ms) throw new Error('timed out: ' + (what || expr));
      await sleep(100);
    }
  };
  t.tap = async (x, y) => {
    const p = [{ x, y }];
    await send('Input.dispatchTouchEvent', { type: 'touchStart', touchPoints: p }, sessionId);
    await send('Input.dispatchTouchEvent', { type: 'touchEnd', touchPoints: [] }, sessionId);
  };
  t.click = async (x, y) => {
    await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y }, sessionId);
    await send('Input.dispatchMouseEvent', { type: 'mousePressed', x, y, button: 'left', clickCount: 1 }, sessionId);
    await send('Input.dispatchMouseEvent', { type: 'mouseReleased', x, y, button: 'left', clickCount: 1 }, sessionId);
  };
  t.center = (sel) => t.ev(`(() => { const b = document.querySelector(${JSON.stringify(sel)}).getBoundingClientRect(); return [b.left + b.width / 2, b.top + b.height / 2]; })()`);
  t.close = () => send('Target.disposeBrowserContext', { browserContextId });
  return t;
}

let server = null;
const served = [];
async function host(staticOnly) {
  if (server) {
    server.kill();
    await new Promise((r) => server.once('exit', r));
  }
  server = staticOnly
    ? spawn('python3', ['-m', 'http.server', String(PORT), '--bind', '127.0.0.1', '--directory', DIST], { stdio: ['ignore', 'ignore', 'pipe'] })
    : spawn('python3', [SERVE, String(PORT), DIST], { stdio: ['ignore', 'ignore', 'pipe'] });
  // what really reached the server, whichever way the page or its service worker asked
  server.stderr.on('data', (d) => served.push(...String(d).split('\n')));
  for (let i = 0; i < 100; i++) {
    try {
      await fetch(`http://127.0.0.1:${PORT}/`);
      return;
    } catch (e) { await sleep(50); }
  }
  throw new Error('no server');
}

const gameRuns = (t) => t.until('typeof Module !== "undefined" && Module.gameMs > 0', 60000, 'the game running').catch(async (e) => {
  console.error('console:', t.console.slice(-15).join('\n'), '\nerrors:', t.errors.join('\n'), '\nrequests:', t.requests.slice(-12).join(' '), '\nvisibility', await t.ev('document.visibilityState + " " + (typeof Module) + " " + Module.gameMs'));
  throw e;
});

// where the picture is on the page, in css pixels: [left, top, x scale, y scale] from the engine's place for it
// (video.cpp's Module.picture, device pixels of the canvas: integer, fit or stretch). before it, a fit in the viewport
const PLACE = `(() => { const c = self.Module && Module.canvas, p = self.Module && Module.picture;
  if (!c || !p) { const W = innerWidth, H = innerHeight, k = Math.min(W / 800, H / 600); return [(W - 800 * k) / 2, (H - 600 * k) / 2, k, k]; }
  const b = c.getBoundingClientRect(), sx = b.width / p[4], sy = b.height / p[5];
  return [b.left + p[0] * sx, b.top + p[1] * sy, p[2] / 800 * sx, p[3] / 600 * sy]; })()`;
// a point of the picture on the page
const toPage = async (t, x, y) => { const [l, tp, kx, ky] = await t.ev(PLACE); return [l + x * kx, tp + y * ky]; };
// the arts' middles in the picture (gamepicker.cpp's layout)
const ART = { risp: [160, 155], riu: [400, 155], ric: [640, 155], rikn: [400, 411], rikwa: [640, 411], riwc: [160, 411] };
// a piece of the picture as the page shows it: px(x, y) is the [r, g, b] the page has in the middle of that
// pixel of the game's 800 x 600
async function gamePixels(t, x, y, w, h) {
  const [ox, oy, kx, ky] = await t.ev(PLACE);
  const clip = { x: Math.floor(ox + x * kx), y: Math.floor(oy + y * ky), width: Math.ceil(w * kx) + 2, height: Math.ceil(h * ky) + 2, scale: 1 };
  const { data } = await send('Page.captureScreenshot', { format: 'png', clip }, t.sessionId);
  const [iw, d] = await t.ev(`(async () => {
    const i = new Image(); i.src = 'data:image/png;base64,${data}'; await i.decode();
    const c = document.createElement('canvas'); c.width = i.width; c.height = i.height;
    const g = c.getContext('2d'); g.drawImage(i, 0, 0);
    return [c.width, Array.from(g.getImageData(0, 0, c.width, c.height).data)];
  })()`);
  // the image in device pixels: a page of another density (a phone's 2) has more of them than css pixels
  const s = iw / clip.width;
  return (gx, gy) => {
    const ix = Math.floor((ox + (gx + 0.5) * kx - clip.x) * s), iy = Math.floor((oy + (gy + 0.5) * ky - clip.y) * s), o = (iy * iw + ix) * 4;
    return [d[o], d[o + 1], d[o + 2]];
  };
}
const inLauncher = (t) => t.until('typeof Module !== "undefined" && Module.canvas && Module.canvas.width > 400 && !!Module.gameChosen', 30000, 'the launcher up');

// from here on the page must not go anywhere: same document, url and canvas, one wasm and one
// engine. returns the check to run once the game is up
async function samePage(t) {
  const before = await t.ev('(self.pageMark = Math.random(), [location.href, self.pageMark, performance.timeOrigin])');
  const navs = t.navigations;
  const wasms = () => t.requests.filter((u) => /game(-mt)?\.wasm/.test(u)).length;
  const loaded = wasms();
  return async () => {
    const after = await t.ev('[location.href, self.pageMark, performance.timeOrigin]');
    assert.deepEqual(after, before, 'the same page, the same url');
    assert.equal(t.navigations, navs, 'no navigation');
    assert.equal(await t.ev('Module.canvas === document.getElementById("canvas") && document.querySelectorAll("canvas#canvas").length'), 1);
    assert.equal(wasms(), loaded, 'no wasm loaded again: ' + t.requests.filter((u) => /wasm/.test(u)).join(' '));
    assert.equal(await t.ev('document.querySelectorAll("script[src*=game]").length'), 1, 'one engine script');
  };
}

// a new worker taking over must not throw anyone out once there is a picture. the event is the
// one the page listens to; that a real update fires it is the browser's part
async function workerChange() {
  const t = await tab();
  await t.go('');
  await t.until('!!navigator.serviceWorker.controller', 60000, 'the worker in control');
  await t.go('');
  await inLauncher(t);
  await t.until('Module.pictureShown', 30000, 'the launcher drawn');
  const page = await samePage(t);
  await t.ev('navigator.serviceWorker.dispatchEvent(new Event("controllerchange")), 1');
  await sleep(500);
  const [x, y] = await toPage(t, ...ART.rikn);
  await t.click(x, y);
  await t.ev('navigator.serviceWorker.dispatchEvent(new Event("controllerchange")), 1');
  await gameRuns(t);
  await t.ev('navigator.serviceWorker.dispatchEvent(new Event("controllerchange")), 1');
  await sleep(1500);
  await page();
  await t.close();
}

// a save loaded in a game picked in the launcher: the url names no game, so the reload after the
// load has only the pick to go by. the wrong game here would put the saves in the wrong store
async function loadSaveAfterPick() {
  const t = await tab();
  await t.go('?nosw');
  await inLauncher(t);
  const href = await t.ev('location.href');
  const [x, y] = await toPage(t, ...ART.rikwa);
  await t.click(x, y);
  await gameRuns(t);
  await t.until('!!Module.showSaveBox', 10000);
  const slot = (v) => `FS.mkdirTree(Module.saveDir + '/common/save'); FS.writeFile(Module.saveDir + '/common/save/slot7.dta', Uint8Array.of(${v}));`;
  await t.ev(slot('1, 2, 3') + '1');
  await t.ev(`navigator.canShare = (d) => !!(d && d.files); navigator.share = async (d) => {
    self.zip = btoa(String.fromCharCode.apply(null, new Uint8Array(await d.files[0].arrayBuffer()))); }; Module.showSaveBox(), 1`);
  await t.until(`!document.querySelector('#savebox .dl').disabled`, 5000, 'the zip packed');
  await t.ev(`document.querySelector('#savebox .dl').click(), 1`);
  const zip = path.join(mkTemp('launcher-e2e-'), 'saves.zip');
  fs.writeFileSync(zip, Buffer.from(await t.until('self.zip', 5000, 'the zip'), 'base64'));
  await t.ev(slot('9') + '1');
  const navs = t.navigations;
  const { root } = await send('DOM.getDocument', {}, t.sessionId);
  const { nodeId } = await send('DOM.querySelector', { nodeId: root.nodeId, selector: '#savebox input' }, t.sessionId);
  await send('DOM.setFileInputFiles', { files: [zip], nodeId }, t.sessionId);
  await t.until(`document.querySelector('#savebox .warn').style.display !== 'none'`, 5000, 'the question');
  await t.ev(`document.querySelector('#savebox .warn').click(), 1`);
  // the game starts over in the page, which never reloads
  await t.until('!Module.gameMs', 20000, 'the game ended');
  await gameRuns(t);
  assert.equal(t.navigations, navs, 'no reload');
  assert.equal(await t.ev(`Module.gameId`), 'rikwa', 'the same game');
  assert.equal(await t.ev(`sessionStorage.getItem('bloomooPick')`), null, 'nothing kept for a reload');
  assert.equal(await t.ev('location.href'), href, 'the url as it was');
  assert.equal(await t.ev('Module.gameId'), 'rikwa', 'the same game');
  assert.equal(await t.ev('!!Module.gameChosen'), false, 'no launcher');
  assert.deepEqual(await t.ev(`Array.from(FS.readFile(Module.saveDir + '/common/save/slot7.dta'))`), [1, 2, 3], 'the loaded save');
  assert.deepEqual(t.errors, []);
  await t.close();
}

// a tap within 24 px of the screen's edge is a tap like any other: the game has its mouse, on a screen
// the picture fills to the edges
async function edgeTap() {
  const t = await tab();
  await send('Emulation.setDeviceMetricsOverride', { width: 800, height: 600, deviceScaleFactor: 1, mobile: false }, t.sessionId);
  await send('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 5 }, t.sessionId);
  await t.go('?nosw&game=rikn');
  await gameRuns(t);
  const stick = (x, y) => t.until(`Module.ccall('bloomoo_state_text', 'string', [], []).split('\\n').some((l) => l.startsWith('${x} ${y} '))`, 5000, 'the game\'s mouse at ' + x + ',' + y);
  for (const [x, y] of [[10, 300], [790, 300]]) {
    await t.tap(x, y);
    await stick(x, y);
  }
  // a quick second touch held down: nothing selected, no zoom, the game has both touches
  await t.ev(`self.seen = []; ['touchstart', 'touchend', 'selectstart'].forEach((n) => document.addEventListener(n, () => seen.push(n), true)); 1`);
  await t.tap(400, 300);
  await send('Input.dispatchTouchEvent', { type: 'touchStart', touchPoints: [{ x: 400, y: 300 }] }, t.sessionId);
  await sleep(800);
  assert.equal(await t.ev('String(getSelection())'), '');
  assert.equal(await t.ev('visualViewport.scale'), 1);
  await send('Input.dispatchTouchEvent', { type: 'touchEnd', touchPoints: [] }, t.sessionId);
  assert.deepEqual(await t.ev('seen'), ['touchstart', 'touchend', 'touchstart', 'touchend']);
  await t.close();
}

// the launcher takes the game's touch code: the fingers below go through gestures.cpp as they do there
async function launcherTouch() {
  const t = await tab();
  await t.go('?nosw');
  await inLauncher(t);
  await send('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 5 }, t.sessionId);
  await sleep(300);
  const touch = (type, pts) => send('Input.dispatchTouchEvent', { type, touchPoints: pts.map((p, i) => ({ x: p[0], y: p[1], id: i + 1 })) }, t.sessionId);
  const noGame = async (what) => assert.equal(await t.ev('!!self.bloomooGame'), false, what + ' starts nothing');
  const [rx, ry] = await toPage(t, ...ART.rikn);
  const [wx, wy] = await toPage(t, ...ART.rikwa);
  const [bx, by] = await toPage(t, 400, 40);  // nothing there
  // a finger held still hovers, as it moves the mouse in the game; lifted on another art it picks nothing
  await touch('touchStart', [[rx, ry]]);
  await t.until('Module.launcherHover === 4', 3000, 'a held finger hovers');
  await touch('touchMove', [[wx, wy]]);
  await t.until('Module.launcherHover === 5', 3000, 'and follows');
  await touch('touchMove', [[bx, by]]);
  await t.until('Module.launcherHover === -1', 3000, 'and leaves');
  await touch('touchEnd', []);
  await sleep(200);
  await noGame('a press lifted elsewhere');
  // two fingers dragged: the joystick and its overlay, a tap of a third finger is space; no click
  const joy = `(() => { const j = document.getElementById('joystick'); return j && j.style.display !== 'none' ? +j.dataset.keys : -1; })()`;
  await touch('touchStart', [[bx - 30, by + 200]]);
  await touch('touchStart', [[bx - 30, by + 200], [bx + 30, by + 200]]);
  for (let i = 1; i <= 8; i++) {
    await touch('touchMove', [[bx - 30 + i * 12, by + 200], [bx + 30 + i * 12, by + 200]]);
    await sleep(20);
  }
  await t.until(`${joy} > 0`, 3000, 'the joystick overlay');
  await touch('touchEnd', []);
  await t.until(`${joy} === -1`, 3000, 'the overlay gone');
  await noGame('the joystick');
  // a finger held on an art, pressed as the mouse, and a second: the joystick at once, no pick
  await touch('touchStart', [[rx, ry]]);
  await t.until('Module.launcherHover === 4', 3000, 'pressed');
  await touch('touchStart', [[rx, ry], [rx + 30, ry]]);
  await t.until(`${joy} >= 0`, 1000, 'the joystick over a held press');
  await touch('touchEnd', [[rx, ry]]);
  await sleep(100);
  await touch('touchEnd', []);
  await sleep(200);
  await noGame('a held press and a second finger');
  // a two finger tap (space), nothing to do in here
  await touch('touchStart', [[wx, wy]]);
  await touch('touchStart', [[wx, wy], [wx + 20, wy]]);
  await touch('touchEnd', []);
  await sleep(200);
  await noGame('a two finger tap');
  // a three finger tap: the debug overlay and the page's half of it
  await t.ev('self.diagCalls = []; const sd = Module.showDiag; Module.showDiag = (o, d) => { diagCalls.push(o); return sd(o, d); }; 1');
  await touch('touchStart', [[wx, wy]]);
  await touch('touchStart', [[wx, wy], [wx + 20, wy]]);
  await touch('touchStart', [[wx, wy], [wx + 20, wy], [wx + 40, wy]]);
  await touch('touchEnd', []);
  await t.until('diagCalls[0] === 1', 3000, 'the overlay on: its outlines');
  // the mode kept for the next visit (settings.cpp, the engine's key overlay of bloomooSettings)
  const keptMode = `JSON.parse(localStorage.getItem('bloomooSettings') || '{}').overlay`;
  await t.until(`${keptMode} === 1`, 3000, 'the outlines kept');
  // off, outlines, all, all + hidden, off
  for (const [i, want] of [[1, 2], [2, 3], [3, 0]]) {
    await touch('touchStart', [[bx, by]]);
    await touch('touchStart', [[bx, by], [bx + 20, by]]);
    await touch('touchStart', [[bx, by], [bx + 20, by], [bx + 40, by]]);
    await touch('touchEnd', []);
    await t.until(`diagCalls[${i}] === ${want}`, 3000, want === 2 ? 'then all of it' : want ? 'then the hidden ones too' : 'and off');
    await t.until(`${keptMode} === ${want}`, 3000, 'mode ' + want + ' kept');
  }
  await noGame('a three finger tap');
  // five fingers: the save box needs a game, nothing happens
  const five = [0, 1, 2, 3, 4].map((i) => [bx - 100 + i * 50, by + 200]);
  for (let i = 1; i <= 5; i++) await touch('touchStart', five.slice(0, i));
  await touch('touchEnd', []);
  await sleep(200);
  await noGame('a five finger tap');
  assert.equal(await t.ev('!!document.getElementById("savebox")'), false, 'no save box before a game');
  // every finger down wakes the sound
  await t.ev('audio.suspend().then(() => 1)');
  await touch('touchStart', [[bx, by]]);
  await t.until(`audio.state === 'running'`, 3000, 'a finger down wakes the sound');
  await touch('touchEnd', []);
  // three fingers held are fast forward with nothing to speed up, a fourth is the mouse: it picks
  const three = [[bx - 40, by + 200], [bx, by + 200], [bx + 40, by + 200]];
  for (let i = 1; i <= 3; i++) await touch('touchStart', three.slice(0, i));
  await sleep(500);
  await noGame('three fingers held');
  await touch('touchStart', [...three, [rx, ry]]);
  await touch('touchEnd', three);
  await gameRuns(t);
  assert.equal(await t.ev('Module.gameId'), 'rikn', 'the fourth finger picked');
  await touch('touchEnd', []);
  // the same fingers in the game
  await sleep(500);
  assert.deepEqual(t.errors, []);
  await t.close();
}

// a pen is the mouse, in the launcher and in the game, and never a finger
async function penIsMouse() {
  const t = await tab();
  await t.go('?nosw');
  await inLauncher(t);
  await send('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 5 }, t.sessionId);
  await sleep(300);
  const pen = (type, x, y, pressed) => send('Input.dispatchMouseEvent', { type, x, y, pointerType: 'pen', button: pressed === undefined ? 'none' : 'left', buttons: pressed ? 1 : 0, clickCount: pressed === undefined ? 0 : 1 }, t.sessionId);
  const [rx, ry] = await toPage(t, ...ART.rikn);
  const [wx, wy] = await toPage(t, ...ART.rikwa);
  // hover before it touches
  await pen('mouseMoved', wx, wy);
  await t.until('Module.launcherHover === 5', 3000, 'a pen hovers');
  await pen('mouseMoved', rx, ry);
  await t.until('Module.launcherHover === 4', 3000, 'and moves');
  // a finger beside a pen held down is not a second finger: no joystick, and its click is left out
  await pen('mousePressed', rx, ry, true);
  await sleep(100);
  const fx = rx - 200, fy = ry - 150;
  await send('Input.dispatchTouchEvent', { type: 'touchStart', touchPoints: [{ x: fx, y: fy, id: 7 }] }, t.sessionId);
  for (let i = 1; i <= 8; i++) {
    await send('Input.dispatchTouchEvent', { type: 'touchMove', touchPoints: [{ x: fx + i * 15, y: fy, id: 7 }] }, t.sessionId);
    await sleep(20);
  }
  assert.equal(await t.ev(`(() => { const j = document.getElementById('joystick'); return !!j && j.style.display !== 'none'; })()`), false, 'no joystick from a pen and a finger');
  await send('Input.dispatchTouchEvent', { type: 'touchEnd', touchPoints: [] }, t.sessionId);
  assert.equal(await t.ev('!!self.bloomooGame'), false);
  // the lift picks
  await pen('mouseReleased', rx, ry, false);
  await gameRuns(t);
  assert.equal(await t.ev('Module.gameId'), 'rikn', 'the pen picked');
  assert.equal(await t.ev('audio.state'), 'running', 'a pen tap wakes the sound');
  // in the game too: moves and presses are the mouse's
  const at = (x, y) => t.until(`Module.ccall('bloomoo_state_text', 'string', [], []).split('\\n').some((l) => l.startsWith('${x} ${y} '))`, 5000, 'the mouse at ' + x + ',' + y);
  const [gx, gy] = await toPage(t, 300, 200);
  await pen('mouseMoved', gx, gy);
  await at(300, 200);
  await pen('mousePressed', gx, gy, true);
  const [hx, hy] = await toPage(t, 320, 220);
  await pen('mouseMoved', hx, hy, true);
  await at(320, 220);
  await pen('mouseReleased', hx, hy, false);
  assert.deepEqual(t.errors, []);
  await t.close();
}

// the text before the first picture: its words, its numbers on a slow line, the ink of its letters in
// the middle of the page, gone with the first picture and not back after a pick
async function loadingText() {
  const t = await tab();
  await send('Network.emulateNetworkConditions', { offline: false, latency: 0, downloadThroughput: 900 * 1024, uploadThroughput: -1 }, t.sessionId);
  await send('Network.setCacheDisabled', { cacheDisabled: true }, t.sessionId);
  await t.ev(`1`);
  await send('Page.addScriptToEvaluateOnNewDocument', { source: `self.loadingSeen = []; new MutationObserver(() => { const e = document.getElementById('loading'); if (e && e.textContent && loadingSeen.at(-1) !== e.textContent) loadingSeen.push(e.textContent); }).observe(document, { subtree: true, childList: true, characterData: true });` }, t.sessionId);
  await t.go('?nosw');
  const text = `(document.getElementById('loading') || {}).textContent`;
  await t.until(`/[1-9]/.test(${text} || '') && !Module.pictureShown`, 20000, 'the text with a number');
  // where the ink is, in a piece of the page round its middle
  const [W, H] = await t.ev('[innerWidth, innerHeight]');
  if (process.env.E2E_SHOTS) fs.writeFileSync(path.join(process.env.E2E_SHOTS, 'before-launcher.png'), Buffer.from((await send('Page.captureScreenshot', { format: 'png' }, t.sessionId)).data, 'base64'));
  const clip = { x: W / 2 - 150, y: H / 2 - 20, width: 300, height: 40, scale: 1 };
  const { data } = await send('Page.captureScreenshot', { format: 'png', clip }, t.sessionId);
  const ink = await t.ev(`(async () => {
    const i = new Image(); i.src = 'data:image/png;base64,${data}'; await i.decode();
    const c = document.createElement('canvas'); c.width = i.width; c.height = i.height;
    const g = c.getContext('2d'); g.drawImage(i, 0, 0);
    const d = g.getImageData(0, 0, c.width, c.height).data;
    let x0 = 1e9, x1 = -1, y0 = 1e9, y1 = -1;
    for (let y = 0; y < c.height; y++) for (let x = 0; x < c.width; x++)
      if (d[(y * c.width + x) * 4] > 60) { x0 = Math.min(x0, x); x1 = Math.max(x1, x); y0 = Math.min(y0, y); y1 = Math.max(y1, y); }
    return [x0, x1, y0, y1, c.width, c.height];
  })()`);
  const k = ink[4] / clip.width;
  const cx = clip.x + (ink[0] + ink[1] + 1) / 2 / k, cy = clip.y + (ink[2] + ink[3] + 1) / 2 / k;
  log('text ink centre', cx, cy, 'of', W / 2, H / 2, 'text', await t.ev(text));
  assert.ok(Math.abs(cx - W / 2) <= 1 && Math.abs(cy - H / 2) <= 1, 'the ink in the middle: ' + [cx, cy, W / 2, H / 2]);
  await inLauncher(t);
  await t.until('Module.pictureShown', 60000, 'the first picture');
  await sleep(100);
  const seen = await t.ev('loadingSeen');
  log('text seen', seen.length, seen.slice(0, 3).join(' | '), '..', seen.at(-1));
  assert.ok(seen.length >= 5, 'it moved along: ' + seen.join(' | '));
  for (const s of seen) assert.match(s, /^downloading\.\.\. \d{1,3}\.\d%$/);
  const nums = seen.map((s) => parseFloat(s.slice(15)));
  assert.ok(nums.every((n, i) => !i || n >= nums[i - 1]), 'never backwards: ' + nums);
  assert.ok(nums.at(-1) > 90, 'it got to the end before the picture: ' + nums.at(-1));
  assert.equal(await t.ev(`getComputedStyle(document.getElementById('loading')).display`), 'none', 'gone with the launcher');
  // after a pick: black, the same text, counting only what the game's first picture needs
  await t.ev('loadingSeen.length = 0, 1');
  const [x, y] = await toPage(t, ...ART.rikn);
  await t.click(x, y);
  await t.until(`/^downloading\\.\\.\\. \\d+\\.\\d%$/.test(${text} || '') && !Module.realPicture`, 20000, 'the text after a pick');
  await sleep(1500);
  const shot = async (name) => {
    const r = await send('Page.captureScreenshot', { format: 'png' }, t.sessionId);
    if (process.env.E2E_SHOTS) fs.writeFileSync(path.join(process.env.E2E_SHOTS, name), Buffer.from(r.data, 'base64'));
  };
  await shot('after-pick.png');
  const corner = await t.ev(`(() => { const c = document.getElementById('loading'), d = c.getContext('2d').getImageData(0, 0, 1, 1).data; return [d[0], d[1], d[2], d[3]]; })()`);
  assert.equal(corner[3], 0, 'the black is the canvas\'s, only the text is over it');
  await t.until('Module.realPicture', 90000, 'the game\'s first real picture');
  await gameRuns(t);
  const after = await t.ev('loadingSeen');
  log('text after a pick', after.length, after.slice(0, 2).join(' | '), '..', after.at(-1));
  assert.ok(after.length >= 3, 'it moved along: ' + after.join(' | '));
  const moved = after.map((s) => parseFloat(s.slice(15)));
  if (moved.at(-1) <= 80) log('what the text counted, not come:', JSON.stringify(await t.ev(`(() => { const s = afterPick && afterPick.state ? afterPick.state() : null; if (!s) return null;
    return Object.keys(s.want).filter((k) => (s.got[k] || 0) < s.want[k]).map((k) => [k, s.want[k], s.got[k] || 0]).slice(0, 40); })()`)));
  assert.ok(moved.every((n, i) => !i || n >= moved[i - 1]), 'never backwards: ' + moved);
  assert.ok(moved.at(-1) > 80, 'near the end when the picture comes: ' + moved.at(-1));
  // the corner readout goes on with the rest, one running count
  const seenDl = await t.ev(`new Promise((res) => { const e = document.getElementById('dl'), out = []; const o = new MutationObserver(() => { if (e.style.display !== 'none' && e.textContent) out.push(e.textContent); }); o.observe(e, { childList: true, characterData: true, subtree: true, attributes: true }); setTimeout(() => { o.disconnect(); res(out); }, 6000); })`);
  log('corner', seenDl.length, seenDl.slice(0, 1).join(''), '..', seenDl.at(-1));
  let bestPct = 0, bestA = 0, bestB = 0;
  for (const l of seenDl) {
    // "a/b name xx.x%" (web/loading.js's tally)
    const m = /^(\d+)\/(\d+) ([^ /]+) (\d+(?:\.\d)?)%$/.exec(l);
    assert.ok(m, 'the corner: ' + l);
    const [a, b, pct] = [+m[1], +m[2], +m[4]];
    assert.ok(a >= 1 && a <= b, l);
    if (b !== bestB) { bestPct = bestA = 0; }  // the next batch, or files joining it: the count starts over
    assert.ok(pct >= bestPct && a >= bestA, 'never backwards: ' + l);
    [bestPct, bestA, bestB] = [pct, a, b];
  }
  assert.equal(await t.ev(`getComputedStyle(document.getElementById('loading')).display`), 'none', 'gone with the picture');
  // warm: nothing to fetch, the text all the same from the pick on (no black before it), gone with the picture
  await send('Network.emulateNetworkConditions', { offline: false, latency: 0, downloadThroughput: -1, uploadThroughput: -1 }, t.sessionId);
  await send('Network.setCacheDisabled', { cacheDisabled: false }, t.sessionId);
  await t.go('?nosw');
  await inLauncher(t);
  await t.until('Module.pictureShown', 60000, 'the launcher again');
  await t.ev('loadingSeen.length = 0, 1');
  await t.click(x, y);
  await t.until('Module.realPicture', 60000, 'the picture, warm');
  const warm = await t.ev('loadingSeen');
  log('text after a warm pick', warm.length, warm[0], '..', warm.at(-1));
  assert.equal(warm[0], 'downloading... 0.0%', 'the text at once on a warm start: ' + warm.join(' | '));
  for (const s of warm) assert.match(s, /^downloading\.\.\. \d{1,3}\.\d%$/);
  // (100.0 is up with the picture's frame, gone by the next)
  const textGone = `getComputedStyle(document.getElementById('loading')).display === 'none'`;
  await t.until(textGone, 500, 'gone with the warm picture');
  // a page that starts in a game has no launcher: gone with the game's first picture
  await t.go('?nosw&game=rikn');
  await t.until('Module.realPicture', 60000, 'the game\'s first picture');
  await t.until(textGone, 500, 'gone with the game');
  await t.close();
}

// and a first visit, the worker downloading what the page then starts from
async function loadingFirstVisit() {
  const t = await tab();
  await send('Network.emulateNetworkConditions', { offline: false, latency: 0, downloadThroughput: 2000 * 1024, uploadThroughput: -1 }, t.sessionId);
  await send('Page.addScriptToEvaluateOnNewDocument', { source: `self.loadingSeen = []; new MutationObserver(() => { const e = document.getElementById('loading'); if (e && e.textContent && loadingSeen.at(-1) !== e.textContent) loadingSeen.push(e.textContent); }).observe(document, { subtree: true, childList: true, characterData: true });` }, t.sessionId);
  await t.go('');
  await inLauncher(t);
  await t.until('Module.pictureShown', 60000, 'the first picture');
  const seen = await t.ev('loadingSeen');
  log('first visit text', seen.length, seen.slice(0, 3).join(' | '), '..', seen.at(-1));
  assert.ok(seen.length >= 2, 'more than one step: ' + seen.join(' | '));
  assert.ok(parseFloat(seen.at(-1).slice(15)) > 90);
  await t.close();
}

// the game's exit, five times over, no reload: the launcher in this very page, saves kept, either game
// again, all on one memory, zeroed for each new instance
async function exitToLauncher() {
  const t = await tab();
  await t.go('?nosw');
  await inLauncher(t);
  await t.ev('self.pageMark = 42; self.oldMemories = []; 1');
  const navs = t.navigations;
  const rss = () => { try { return +execSync(`ps -o rss= -p $(pgrep -f 'type=renderer.*remote-debugging-port' | head -1) 2>/dev/null || echo 0`).toString().trim(); } catch (e) { return 0; } };
  const heap = async () => {
    await send('HeapProfiler.collectGarbage', {}, t.sessionId);
    return (await send('Performance.getMetrics', {}, t.sessionId)).metrics.filter((m) => /JSHeapUsedSize|Nodes|JSEventListeners/.test(m.name)).map((m) => m.name.slice(0, 6) + '=' + Math.round(m.value)).join(' ');
  };
  let heapAt = 0;
  await send('HeapProfiler.enable', {}, t.sessionId);
  await send('Performance.enable', {}, t.sessionId);
  for (const [cycle, g] of [[1, 'rikn'], [2, 'rikwa'], [3, 'rikn'], [4, 'rikwa'], [5, 'rikn']]) {
    await t.until('Module.pictureShown && !!Module.gameChosen', 60000, 'the launcher, round ' + cycle);
    assert.equal(await t.ev('!!self.bloomooGame'), false);
    await sleep(300);
    const [x, y] = await toPage(t, ...ART[g]);
    await t.click(x, y);
    await t.until(`Module.gameMs > 0 && Module.gameId === '${g}'`, 60000, 'the game, round ' + cycle);
    await t.until(`Module.saveSynced === 1`, 10000, 'saves there');
    await t.ev(`FS.mkdirTree(Module.saveDir + '/common/save'); FS.writeFile(Module.saveDir + '/common/save/slot7.dta', Uint8Array.of(${cycle})); oldMemories.push(Module.memoryNow()); 1`);
    const threads = await t.ev(`self.PThread ? Object.keys(PThread.pthreads).length + PThread.unusedWorkers.length : 0`);
    await t.ev('Module.exitRequest = 1, 1');
    await t.until('!Module.gameMs && !self.bloomooGame && Module.pictureShown', 30000, 'back at the launcher, round ' + cycle);
    assert.equal(t.navigations, navs, 'no navigation');
    assert.equal(await t.ev('self.pageMark'), 42, 'the same page');
    await sleep(500);
    const one = await t.ev('oldMemories.every((m) => m === oldMemories[0])');
    log('round', cycle, g, 'threads', threads, 'one memory', one, 'mb', await t.ev('Module.memoryNow().buffer.byteLength >> 20'), await heap());
    assert.ok(one, 'every instance has the one memory');
    assert.ok(await t.ev('Module._bloomoo_heap_top() < 300 << 20'), 'a fresh heap');
    if (cycle === 2) heapAt = await t.ev('performance.memory.usedJSHeapSize');
  }
  assert.ok(await t.ev('performance.memory.usedJSHeapSize') - heapAt < 2e6, 'the js heap stays');
  await t.until('Module.pictureShown', 60000, 'the launcher at the end');
  // the saves went into store: the last round's is there for that game
  const [x, y] = await toPage(t, ...ART.rikn);
  await t.click(x, y);
  await t.until(`Module.gameMs > 0 && Module.saveSynced === 1`, 60000, 'rikn');
  assert.deepEqual(await t.ev(`Array.from(FS.readFile(Module.saveDir + '/common/save/slot7.dta'))`), [5], 'the save of the last round');
  // and a refresh is the launcher
  await t.ev('location.reload()');
  await sleep(500);
  await inLauncher(t);
  assert.equal(await t.ev('!!self.bloomooGame'), false, 'a refresh is the launcher');
  assert.deepEqual(t.errors, []);
  await t.close();
}

// the keys: the arrows over the launcher's arts (as the grid lies) and enter starting the one lit;
// the settings' rows the same; in the game the page's box: the arrows over its buttons, a slot's three one row, and
// its last button "exit to launcher" back in this page. a real move of the mouse takes the highlight back every time
async function keyboardPaths() {
  const KEYS = { ArrowUp: 38, ArrowDown: 40, ArrowLeft: 37, ArrowRight: 39, Enter: 13, Escape: 27 };
  const key = async (t, k) => {
    for (const type of ['keyDown', 'keyUp']) await send('Input.dispatchKeyEvent', { type, key: k, code: k, windowsVirtualKeyCode: KEYS[k] }, t.sessionId);
    await sleep(120);
  };
  const t = await tab();
  await t.go('?nosw');
  await inLauncher(t);
  await t.until('Module.pictureShown', 60000, 'the launcher');
  await sleep(300);
  // the mouse over no art: nothing lit; the first arrow lights the first art that can be picked
  let [x, y] = await toPage(t, 20, 20);
  await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y }, t.sessionId);
  await t.until('Module.launcherHover === -1', 3000, 'nothing lit');
  await key(t, 'ArrowRight');
  await t.until('Module.launcherHover >= 0', 3000, 'an arrow lights an art');
  const firstLit = await t.ev('Module.launcherHover');
  // a mouse move takes it back (over nothing: none), the next arrow lights the first again
  [x, y] = await toPage(t, 30, 25);
  await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y }, t.sessionId);
  await t.until('Module.launcherHover === -1', 3000, 'the mouse took the highlight');
  await key(t, 'ArrowDown');
  await t.until(`Module.launcherHover === ${firstLit}`, 3000, 'the first art again');
  // over to rikn (art 4: the middle of the second row) by the arrows
  for (let i = 0; i < 6 && (await t.ev('Module.launcherHover')) !== 4; i++) {
    const h = await t.ev('Module.launcherHover');
    await key(t, h % 3 < 1 ? 'ArrowRight' : h % 3 > 1 ? 'ArrowLeft' : h < 3 ? 'ArrowDown' : 'ArrowUp');
  }
  assert.equal(await t.ev('Module.launcherHover'), 4, 'rikn lit by the arrows');
  // the settings' rows: escape opens them, down lights the first row, a mouse move over nothing none
  await key(t, 'Escape');
  await t.until('Module.launcherSettings && Module.launcherSettings.open', 3000, 'the settings');
  await key(t, 'ArrowDown');
  await t.until('Module.launcherSettings.hover >= 0', 3000, 'a row lit by the keys');
  [x, y] = await toPage(t, 10, 590);
  await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y }, t.sessionId);
  await t.until('Module.launcherSettings.hover === -1', 3000, 'the mouse over nothing: no row lit');
  await key(t, 'Escape');
  await t.until('!Module.launcherSettings.open', 3000, 'the settings closed');
  // the mouse moved: nothing lit until a key; then enter starts the art lit
  await key(t, 'ArrowRight');
  for (let i = 0; i < 6 && (await t.ev('Module.launcherHover')) !== 4; i++) {
    const h = await t.ev('Module.launcherHover');
    await key(t, h % 3 < 1 ? 'ArrowRight' : h % 3 > 1 ? 'ArrowLeft' : h < 3 ? 'ArrowDown' : 'ArrowUp');
  }
  await key(t, 'Enter');
  await t.until(`Module.gameMs > 0 && Module.gameId === 'rikn'`, 60000, 'enter started rikn');
  // the game's box: down lights its first button, up from there goes round to "exit to launcher"
  await sleep(1000);
  await key(t, 'Escape');
  await t.until('Module.saveBoxOpen === 1', 5000, 'the box');
  const lit = `(document.querySelector('#savebox .kb') || {}).className || ''`;
  assert.equal(await t.ev(`document.querySelectorAll('#savebox .tl').length`), 1, 'one exit to launcher');
  assert.ok(await t.ev(`document.querySelector('#savebox .panel').lastElementChild.classList.contains('tl')`), 'at the very bottom');
  await key(t, 'ArrowDown');
  assert.ok((await t.ev(lit)).length > 0, 'a button lit by the keys');
  assert.ok(await t.ev(`document.querySelector('#savebox').classList.contains('keys')`), 'the pointer\'s hover off meanwhile');
  await key(t, 'ArrowUp');
  assert.match(await t.ev(lit), /\btl\b/, 'up from the first: exit to launcher');
  // a real mouse move takes it away
  [x, y] = await toPage(t, 5, 5);
  await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y }, t.sessionId);
  await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x: x + 3, y: y + 3 }, t.sessionId);
  await sleep(100);
  assert.equal(await t.ev(lit), '', 'the mouse took the highlight');
  assert.equal(await t.ev(`document.querySelector('#savebox').classList.contains('keys')`), false);
  // a state saved: its row's three buttons, left and right over them, up and down keep the column
  await t.ev(`document.querySelector('#savebox .ss').click(), 1`);
  await t.until(`document.querySelectorAll('#savebox .state').length >= 1`, 20000, 'a slot');
  await t.until(`!document.querySelector('#savebox .sl').classList.contains('wait')`, 10000, 'the slot can load');
  await key(t, 'ArrowDown');
  for (let i = 0; i < 8 && !/\bsl\b/.test(await t.ev(lit)); i++) await key(t, 'ArrowDown');
  assert.match(await t.ev(lit), /\bsl\b/, 'down reaches the slot\'s load');
  await key(t, 'ArrowRight');
  assert.match(await t.ev(lit), /\bsd\b/, 'right: its download');
  await key(t, 'ArrowRight');
  assert.match(await t.ev(lit), /\bsx\b/, 'right: its delete');
  await key(t, 'ArrowRight');
  assert.match(await t.ev(lit), /\bsx\b/, 'no further');
  await key(t, 'ArrowDown');
  assert.match(await t.ev(lit), /\btl\b/, 'down: exit to launcher');
  await key(t, 'ArrowUp');
  assert.match(await t.ev(lit), /\bsx\b/, 'up: back on the column of delete');
  // enter on exit to launcher: back at the launcher in this page
  await key(t, 'ArrowDown');
  const navs = t.navigations;
  await key(t, 'Enter');
  await t.until('!Module.gameMs && !self.bloomooGame && Module.pictureShown', 30000, 'back at the launcher');
  assert.equal(t.navigations, navs, 'no navigation');
  assert.deepEqual(t.errors, []);
  await t.close();
}

// the engine stopping is never a silent black page
// the scaling: fit on a desktop and on a touch screen when nothing was chosen; each mode puts the picture
// where it says, and the mouse over the black bars is where it is, past the picture's edges (gamepicker.cpp),
// not 0,0 or nowhere. a bar's click picks nothing
async function scalingAndBars() {
  const move = (t, x, y) => send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y }, t.sessionId);
  const mouseAt = async (t, x, y, want, what) => {
    await move(t, x, y);
    await t.until(`Module.launcherMouse && Module.launcherMouse.join() === '${want}'`, 3000, what + ': ' + want).catch(async (e) => {
      console.error('launcherMouse', await t.ev('Module.launcherMouse'));
      throw e;
    });
  };
  // a 1000x700 page at density 1
  const desk = (t) => send('Emulation.setDeviceMetricsOverride', { width: 1000, height: 700, deviceScaleFactor: 1, mobile: false }, t.sessionId);
  // the defaults, from a profile with no settings: a desktop at density 1, aliasing catmull-rom
  let t = await tab({ pin: false });
  await desk(t);
  await t.go('?nosw');
  await inLauncher(t);
  await t.until('Module.picture && Module.pictureShown', 30000, 'the launcher drawn');
  assert.deepEqual(await t.ev('Module.picture'), [33, 0, 933, 700, 1000, 700], 'desktop: fit, full height: ' + await t.ev('Module.picture'));
  const shown = async () => { await t.until('!!Module.launcherSettings', 30000, "the launcher's settings"); const s = await t.ev('Module.launcherSettings'); return Object.fromEntries(s.names.map((n, i) => [n, s.values[i]])); };
  let v = await shown();
  assert.equal(v.aliasing, 'catmull-rom', 'aliasing catmull-rom by default');
  assert.equal(v.scaling, 'fit');
  await t.close();
  // a phone: fit, full height
  t = await tab({ pin: false });
  await send('Emulation.setDeviceMetricsOverride', { width: 900, height: 420, deviceScaleFactor: 2, mobile: true }, t.sessionId);
  await send('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 5 }, t.sessionId);
  await t.go('?nosw');
  await inLauncher(t);
  await t.until('Module.picture && Module.picture[4] === 1800', 30000, 'the launcher at the phone\'s size');
  assert.equal(await t.ev('Module.touchScreen()'), true, 'a touch screen');
  assert.deepEqual(await t.ev('Module.picture'), [340, 0, 1120, 840, 1800, 840], 'touch: fit, full height');
  v = await shown();
  assert.equal(v.aliasing, 'catmull-rom');
  assert.equal(v.scaling, 'fit');
  await t.close();

  // the mouse on each bar, then each mode by the settings' row
  t = await tab();
  await desk(t);
  await t.go('?nosw');
  await inLauncher(t);
  await t.until('Module.launcherSettings && Module.picture && Module.pictureShown', 30000, 'the launcher drawn');
  assert.deepEqual(await t.ev('Module.picture'), [100, 50, 800, 600, 1000, 700], 'integer');
  await mouseAt(t, 500, 350, '400,300', 'the middle');
  await mouseAt(t, 5, 350, '-95,300', 'the left bar');
  await mouseAt(t, 995, 350, '895,300', 'the right bar');
  await mouseAt(t, 500, 5, '400,-45', 'the top bar');
  await mouseAt(t, 500, 695, '400,645', 'the bottom bar');
  // from an art onto a bar: hovered, then nothing
  let [ax, ay] = await toPage(t, ...ART.rikn);
  await move(t, ax, ay);
  await t.until('Module.launcherHover >= 0', 3000, 'an art hovered');
  await mouseAt(t, 5, 600, '-95,550', 'the left bar, low');
  assert.equal(await t.ev('Module.launcherHover'), -1, 'nothing hovered from a bar');
  await t.click(995, 350);
  await t.click(5, 350);
  await sleep(500);
  assert.equal(await t.ev('!!self.bloomooGame'), false, 'a click on a bar picks nothing');
  assert.equal(await t.ev('Module.launcherSettings.open'), false, 'nor opens the settings');
  // the settings' scaling row, three times round
  const rects = await t.ev('Module.launcherSettings.rects');
  let [x, y] = await toPage(t, rects[0] + rects[2] / 2, rects[1] + rects[3] / 2);
  await t.click(x, y);
  await t.until('Module.launcherSettings.open', 3000, 'the settings open');
  const names = await t.ev('Module.launcherSettings.names'), row = names.indexOf('scaling');
  const modes = [
    ['fit', [33, 0, 933, 700, 1000, 700], '-20,300'],
    ['stretch', [0, 0, 1000, 700, 1000, 700], '8,300'],
    ['integer', [100, 50, 800, 600, 1000, 700], '-90,300'],
  ];
  for (const [name, rect, at10] of modes) {
    const r = (await t.ev('Module.launcherSettings.rects')).slice(8 + row * 4, 12 + row * 4);
    [x, y] = await toPage(t, r[0] + r[2] / 2, r[1] + r[3] / 2);
    await t.click(x, y);
    await t.until(`Module.picture.join() === '${rect}'`, 3000, name + ' placed');
    assert.equal((await t.ev(`JSON.parse(localStorage.getItem('bloomooSettings'))`)).scaling, { integer: 0, fit: 1, stretch: 2 }[name], name + ' kept');
    await mouseAt(t, 10, 350, at10, name + ': 10,350');
  }
  assert.deepEqual(t.errors, []);
  await t.close();

  // density 2: integer in the canvas's own pixels, 2x; the mouse's css pixels go through them
  t = await tab();
  await send('Emulation.setDeviceMetricsOverride', { width: 1000, height: 700, deviceScaleFactor: 2, mobile: false }, t.sessionId);
  await t.go('?nosw');
  await inLauncher(t);
  await t.until('Module.picture && Module.picture[4] === 2000 && Module.pictureShown', 30000, 'the launcher at density 2');
  assert.deepEqual(await t.ev('Module.picture'), [200, 100, 1600, 1200, 2000, 1400], 'density 2: integer 2x');
  await mouseAt(t, 500, 350, '400,300', 'density 2, the middle');
  await mouseAt(t, 10, 350, '-90,300', 'density 2, the left bar');
  await mouseAt(t, 995, 698, '895,648', 'density 2, the bottom right corner');
  await t.close();

  // fullscreen is kept for the next visit (the window's size never is), and comes back with the first click
  t = await tab();
  await desk(t);
  await t.go('?nosw');
  await inLauncher(t);
  await t.until('Module.pictureShown', 30000, 'the launcher drawn');
  for (const type of ['keyDown', 'keyUp']) await send('Input.dispatchKeyEvent', { type, key: 'F11', code: 'F11', windowsVirtualKeyCode: 122 }, t.sessionId);
  await t.until('!!document.fullscreenElement', 3000, 'fullscreen by F11');
  await t.until(`JSON.parse(localStorage.getItem('bloomooSettings')).fullscreen === 1`, 3000, 'fullscreen kept');
  await t.go('?nosw');
  await inLauncher(t);
  assert.equal(await t.ev('!!document.fullscreenElement'), false, 'not before a gesture');
  assert.equal(await t.ev('Module.wantFullscreen'), 1, 'asked for');
  await t.click(500, 5);
  await t.until('!!document.fullscreenElement', 3000, 'fullscreen again with the first click');
  await t.ev('document.exitFullscreen(), 1');
  await t.until(`JSON.parse(localStorage.getItem('bloomooSettings')).fullscreen === 0`, 3000, 'windowed kept');
  assert.equal(Object.keys(await t.ev(`JSON.parse(localStorage.getItem('bloomooSettings'))`)).some((k) => /width|height|size/i.test(k)), false, 'no window size kept');
  await t.close();
  log('scaling and the bars ok');
}

// the default aliasing, catmull-rom, and what a kept setting from before becomes: never chosen (none, the old
// default mitchell written along with another change, the old pixels default) is the new default; a choice
// stays (an old smooth=1 bilinear, smooth=0 with smoothSet nearest, mitchell marked as chosen). the row marks it
async function aliasingDefault() {
  const cases = [
    [null, 'catmull-rom'],
    [{ scaling: 0 }, 'catmull-rom'],
    [{ aliasing: 2, scaling: 0 }, 'catmull-rom'],
    [{ smooth: 0, scaling: 0 }, 'catmull-rom'],
    [{ aliasing: 2, aliasingSet: 0 }, 'catmull-rom'],
    [{ aliasing: 2, aliasingSet: 1 }, 'mitchell'],
    [{ aliasing: 3 }, 'b-spline'],
    [{ aliasing: 0 }, 'nearest'],
    [{ smooth: 1 }, 'bilinear'],
    [{ smooth: 0, smoothSet: 1 }, 'nearest'],
  ];
  const t = await tab({ pin: false });
  for (const [kept, want] of cases) {
    await t.go('?nosw');
    await t.ev(`${kept ? `localStorage.setItem('bloomooSettings', ${JSON.stringify(JSON.stringify(kept))})` : `localStorage.removeItem('bloomooSettings')`}, 1`);
    await t.go('?nosw');
    await inLauncher(t);
    await t.until('Module.launcherSettings', 10000, 'the settings readout');
    const s = await t.ev('Module.launcherSettings');
    assert.equal(s.values[s.names.indexOf('aliasing')], want, JSON.stringify(kept) + ' shows ' + want);
  }
  // the row goes on from the default and marks it chosen: from catmull-rom round to nearest, bilinear and
  // mitchell, which stays mitchell over a visit
  await t.ev(`localStorage.removeItem('bloomooSettings'), 1`);
  await t.go('?nosw');
  await inLauncher(t);
  await t.until('Module.launcherSettings && Module.pictureShown', 10000, 'the settings readout');
  let rects = await t.ev('Module.launcherSettings.rects');
  let [x, y] = await toPage(t, rects[0] + rects[2] / 2, rects[1] + rects[3] / 2);
  await t.click(x, y);
  await t.until('Module.launcherSettings.open', 3000, 'the settings open');
  const names = await t.ev('Module.launcherSettings.names'), row = names.indexOf('aliasing');
  for (const want of ['nearest', 'bilinear', 'mitchell']) {
    rects = await t.ev('Module.launcherSettings.rects');
    [x, y] = await toPage(t, rects[8 + row * 4] + rects[10 + row * 4] / 2, rects[9 + row * 4] + rects[11 + row * 4] / 2);
    await t.click(x, y);
    await t.until(`Module.launcherSettings.values[${row}] === '${want}'`, 3000, 'the row to ' + want);
  }
  const kept = await t.ev(`JSON.parse(localStorage.getItem('bloomooSettings'))`);
  assert.equal(kept.aliasing, 2);
  assert.equal(kept.aliasingSet, 1, 'marked as chosen');
  await t.go('?nosw');
  await inLauncher(t);
  await t.until('Module.launcherSettings', 10000, 'the settings readout');
  const s = await t.ev('Module.launcherSettings');
  assert.equal(s.values[s.names.indexOf('aliasing')], 'mitchell', 'a chosen mitchell stays');
  assert.deepEqual(t.errors, []);
  await t.close();
  log('aliasing default ok');
}

// the aliasing filters of web/present.js against scale.py's 4x of a 200x150 crop of the game's screen
// (BLOOMOO_SCALECMP names their folder; skipped without it), as test_present.cpp does for the mac:
// nearest within two levels of k_*.png (its src.png widens the 565 levels as c * 255 / 31, the page as a frame
// dump) and one of the page's widening; the blends on the 565 levels, as k_*.png and scale.py's own sums put on them
// the same way, within a level of 5 bits. 800x600 exactly
// the whole launcher is its 800x600 picture scaled: at density 2, nearest and integer (2x), with the settings
// open and the hand on them, every 2x2 block of what the page shows over the picture is one colour, and no
// element of the page lies over it. the one page element allowed over it is the two finger joystick
// (web/joystick.js's #joystick, as in a game): while it is up nothing else covers the picture
async function wholePicture() {
  const t = await tab();
  await send('Emulation.setDeviceMetricsOverride', { width: 1000, height: 700, deviceScaleFactor: 2, mobile: false }, t.sessionId);
  await t.go('?nosw');
  await inLauncher(t);
  await t.until('Module.picture && Module.picture[4] === 2000 && Module.pictureShown && Module.launcherSettings', 30000, 'the launcher at density 2');
  assert.deepEqual(await t.ev('Module.picture'), [200, 100, 1600, 1200, 2000, 1400], 'integer 2x');
  const rects = await t.ev('Module.launcherSettings.rects');
  let [x, y] = await toPage(t, rects[0] + rects[2] / 2, rects[1] + rects[3] / 2);
  await t.click(x, y);
  await t.until('Module.launcherSettings.open', 3000, 'the settings open');
  [x, y] = await toPage(t, rects[4] + rects[6] / 2, rects[5] + rects[7] / 2);
  await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y }, t.sessionId);
  await t.until('Module.launcherSettings.close', 3000, 'the hand on the close button');
  await send('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 5 }, t.sessionId);
  const touch = (type, pts) => send('Input.dispatchTouchEvent', { type, touchPoints: pts.map((p, i) => ({ x: p[0], y: p[1], id: i + 1 })) }, t.sessionId);
  await touch('touchStart', [[300, 500]]);
  await touch('touchStart', [[300, 500], [360, 500]]);
  for (let i = 1; i <= 6; i++) { await touch('touchMove', [[300 + i * 10, 500], [360 + i * 10, 500]]); await sleep(30); }
  const joy = `(() => { const j = document.getElementById('joystick'); return j && j.style.display !== 'none' ? +j.dataset.keys : -1; })()`;
  await t.until(`${joy} > 0`, 3000, 'the joystick up');
  await sleep(300);
  // what of the page lies over the picture, but the canvas (and the joystick when allowed)
  const over = (allow) => t.ev(`(() => { const out = []; for (let y = 60; y < 660; y += 40) for (let x = 110; x < 900; x += 40) {
    const e = document.elementFromPoint(x, y); if (e !== Module.canvas && !(${allow} && e && e.id === 'joystick')) out.push((e && (e.id || e.tagName)) + '@' + x + ',' + y); } return out.slice(0, 5); })()`);
  assert.deepEqual(await over(true), [], 'only the joystick over the picture while it is up');
  await touch('touchEnd', []);
  await t.until(`${joy} === -1`, 3000, 'the joystick gone');
  await sleep(300);
  assert.deepEqual(await over(false), [], 'nothing of the page over the picture');
  const { data } = await send('Page.captureScreenshot', { format: 'png', clip: { x: 100, y: 50, width: 800, height: 600, scale: 1 } }, t.sessionId);
  const r = await t.ev(`(async () => {
    const i = new Image(); i.src = 'data:image/png;base64,${data}'; await i.decode();
    const c = document.createElement('canvas'); c.width = i.width; c.height = i.height;
    const g = c.getContext('2d'); g.drawImage(i, 0, 0);
    const d = new Uint32Array(g.getImageData(0, 0, c.width, c.height).data.buffer);
    let bad = 0;
    for (let y = 0; y < c.height; y += 2) for (let x = 0; x < c.width; x += 2) {
      const v = d[y * c.width + x];
      if (d[y * c.width + x + 1] !== v || d[(y + 1) * c.width + x] !== v || d[(y + 1) * c.width + x + 1] !== v) bad++;
    }
    return [c.width, c.height, bad];
  })()`);
  log('the whole picture at density 2:', r);
  assert.deepEqual(r, [1600, 1200, 0], 'every 2x2 block one colour');
  assert.deepEqual(t.errors, []);
  await t.close();
}

// the settings at 1000x700, density 1, open; the value each row shows by its name
async function openSettings(t) {
  await t.until('Module.launcherSettings && Module.picture && Module.pictureShown', 30000, 'the launcher drawn');
  const g = (await t.ev('Module.launcherSettings.rects')).slice(0, 4);
  const [x, y] = await toPage(t, g[0] + g[2] / 2, g[1] + g[3] / 2);
  await t.click(x, y);
  await t.until('Module.launcherSettings.open', 3000, 'the settings open');
}
const shownRows = async (t) => { const s = await t.ev('Module.launcherSettings'); return Object.fromEntries(s.names.map((n, i) => [n, s.values[i]])); };
const rowSpot = async (t, name) => {
  const s = await t.ev('Module.launcherSettings'), i = s.names.indexOf(name), r = s.rects.slice(8 + i * 4, 12 + i * 4);
  return toPage(t, r[0] + r[2] / 2, r[1] + r[3] / 2);
};
const rowShows = (name, v) => `Module.launcherSettings.values[Module.launcherSettings.names.indexOf('${name}')] === '${v}'`;

// fullscreen in the settings, on a desktop: the row asks the page for it (the click is the gesture), shows
// what the page has (Esc leaving it, F11 entering it), a refusal leaves it off, it is kept in the saved
// fullscreen, and a saved on comes back with the first click of the next visit. on a touch screen there is no
// such row, the rows close up and a saved value stays as it was
async function fullscreenRow() {
  const desk = (t) => send('Emulation.setDeviceMetricsOverride', { width: 1000, height: 700, deviceScaleFactor: 1, mobile: false }, t.sessionId);
  let t = await tab();
  await desk(t);
  await t.go('?nosw');
  await inLauncher(t);
  await openSettings(t);
  assert.equal((await shownRows(t)).fullscreen, 'off', 'off at first');
  let [x, y] = await rowSpot(t, 'fullscreen');
  await t.click(x, y);
  await t.until('!!document.fullscreenElement', 3000, 'the row asks for fullscreen');
  await t.until(rowShows('fullscreen', 'on'), 3000, 'the row on');
  await t.until(`JSON.parse(localStorage.getItem('bloomooSettings')).fullscreen === 1`, 3000, 'kept on');
  // as Esc does: the page leaves it, the row follows
  await t.ev('document.exitFullscreen(), 1');
  await t.until(rowShows('fullscreen', 'off'), 3000, 'the row off after Esc');
  await t.until(`JSON.parse(localStorage.getItem('bloomooSettings')).fullscreen === 0`, 3000, 'kept off');
  // F11 the other way: the row follows it on, and the row takes it off again
  for (const type of ['keyDown', 'keyUp']) await send('Input.dispatchKeyEvent', { type, key: 'F11', code: 'F11', windowsVirtualKeyCode: 122 }, t.sessionId);
  await t.until(rowShows('fullscreen', 'on'), 3000, 'the row on after F11');
  [x, y] = await rowSpot(t, 'fullscreen');
  await t.click(x, y);
  await t.until('!document.fullscreenElement && ' + rowShows('fullscreen', 'off'), 3000, 'the row takes it off');
  // a browser that refuses: the row stays off, nothing kept
  await t.ev(`self.realRequest = Element.prototype.requestFullscreen; self.refused = 0;
    Element.prototype.requestFullscreen = function () { refused++; return Promise.reject(new TypeError('refused')); }; 1`);
  [x, y] = await rowSpot(t, 'fullscreen');
  await t.click(x, y);
  await sleep(500);
  assert.ok(await t.ev('refused') >= 1, 'asked');
  assert.equal((await shownRows(t)).fullscreen, 'off', 'refused: off');
  assert.equal(await t.ev(`JSON.parse(localStorage.getItem('bloomooSettings')).fullscreen`), 0, 'refused: kept off');
  await t.ev('Element.prototype.requestFullscreen = realRequest, 1');
  // on again by the row, then a new visit: off until the first click, then on
  await t.click(x, y);
  await t.until(`JSON.parse(localStorage.getItem('bloomooSettings')).fullscreen === 1`, 3000, 'on again');
  await t.go('?nosw');
  await inLauncher(t);
  await t.until('Module.launcherSettings', 10000, 'the settings readout');
  assert.equal(await t.ev('!!document.fullscreenElement'), false, 'no fullscreen before a gesture');
  [x, y] = await toPage(t, 400, 40);
  await t.click(x, y);
  await t.until('!!document.fullscreenElement', 3000, 'the saved on with the first click');
  await t.ev('document.exitFullscreen(), 1');
  assert.equal(Object.keys(await t.ev(`JSON.parse(localStorage.getItem('bloomooSettings'))`)).some((k) => /width|height|size/i.test(k)), false, 'no window size kept');
  assert.deepEqual(t.errors, []);
  await t.close();
  // a touch screen: no fullscreen row, the rows close up, the saved value as it was
  t = await tab();
  await send('Emulation.setDeviceMetricsOverride', { width: 900, height: 700, deviceScaleFactor: 2, mobile: true }, t.sessionId);
  await send('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 5 }, t.sessionId);
  await send('Page.addScriptToEvaluateOnNewDocument', { source: `if (!sessionStorage.getItem('fsSeeded')) { sessionStorage.setItem('fsSeeded', 1);
    localStorage.setItem('bloomooSettings', JSON.stringify({ aliasing: 0, scaling: 0, fullscreen: 1 })); }` }, t.sessionId);
  await t.go('?nosw');
  await inLauncher(t);
  await t.until('Module.launcherSettings && Module.pictureShown', 30000, 'the launcher drawn');
  assert.equal(await t.ev('Module.touchScreen()'), true, 'a touch screen');
  const g = (await t.ev('Module.launcherSettings.rects')).slice(0, 4);
  [x, y] = await toPage(t, g[0] + g[2] / 2, g[1] + g[3] / 2);
  await t.tap(x, y);
  await t.until('Module.launcherSettings.open', 3000, 'the settings open by a tap');
  const s = await t.ev('Module.launcherSettings');
  assert.deepEqual(s.names, ['show downloading files', 'background pause', 'enhanced mode', 'mix music', 'aliasing', 'scaling', 'haptics', 'threads', 'save all data', 'load all data', 'play tas recording...', 'load custom iso'], 'no fullscreen row on a touch screen, the data rows, then the disc row last');
  for (let i = 0; i < s.names.length; i++) assert.equal(s.rects[9 + i * 4], s.rects[9] + i * 30, 'the rows one under the other, no gap');
  // the pane as tall as its seven rows, in the middle: from its top (the first row 48 below it) to its bottom
  // (16 below the last row's 30, as on a desktop) as far from the picture's middle on both sides
  const top = s.rects[9] - 48, bottom = s.rects[9] + s.names.length * 30 + 16;
  assert.equal(top + bottom, 600, 'the pane closes up round its rows: ' + top + ' .. ' + bottom);
  [x, y] = await rowSpot(t, 'background pause');
  await t.tap(x, y);
  await sleep(300);
  const kept = await t.ev(`JSON.parse(localStorage.getItem('bloomooSettings'))`);
  assert.equal(kept.pauseUnfocused, 0, 'a row switched');
  assert.equal(kept.fullscreen, 1, 'the saved fullscreen left as it was');
  assert.deepEqual(t.errors, []);
  await t.close();
  log('fullscreen row ok');
}

// the hand stays under the pointer when the picture moves and the mouse does not: integer, fit, stretch and
// back by the settings' scaling row, then a resize of the page and another density. each time the hand is
// where a move to that spot would put it (the page's own mapping of the pointer through Module.picture)
async function handAcrossScaling() {
  const t = await tab();
  await send('Emulation.setDeviceMetricsOverride', { width: 1000, height: 700, deviceScaleFactor: 1, mobile: false }, t.sessionId);
  await t.go('?nosw');
  await inLauncher(t);
  await openSettings(t);
  // on the row's left part, away from the picture's middle, where the three places differ most
  const [rx, y] = await rowSpot(t, 'scaling'), x = rx - 220;
  await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y }, t.sessionId);
  const under = `(() => { const q = Module.picture, b = Module.canvas.getBoundingClientRect();
    return [Math.floor(((${x} - b.left) * q[4] / b.width - q[0]) * 800 / q[2]), Math.floor(((${y} - b.top) * q[5] / b.height - q[1]) * 600 / q[3])].join(); })()`;
  const follows = (what) => t.until(`Module.launcherMouse && Module.launcherMouse.join() === ${under}`, 3000, what + ': the hand under the pointer').catch(async (e) => {
    console.error('hand', await t.ev('Module.launcherMouse'), 'want', await t.ev(under), 'picture', await t.ev('Module.picture'));
    throw e;
  });
  await follows('at first');
  const seen = [];
  let last = await t.ev('Module.picture.join()');
  for (const mode of ['fit', 'stretch', 'integer']) {
    // the row pressed and let go where the mouse is; it does not move after
    for (const type of ['mousePressed', 'mouseReleased']) await send('Input.dispatchMouseEvent', { type, x, y, button: 'left', clickCount: 1 }, t.sessionId);
    await t.until(rowShows('scaling', mode), 3000, mode);
    await t.until(`Module.picture.join() !== '${last}'`, 3000, mode + ' placed');
    last = await t.ev('Module.picture.join()');
    await follows(mode);
    seen.push(mode + ' ' + (await t.ev('Module.launcherMouse.join()')));
  }
  // the page resized under a still mouse, then its density
  for (const [w, h, d] of [[1200, 700, 1], [1200, 700, 2]]) {
    await send('Emulation.setDeviceMetricsOverride', { width: w, height: h, deviceScaleFactor: d, mobile: false }, t.sessionId);
    await t.until(`Module.picture.join() !== '${last}'`, 5000, `${w}x${h} at ${d} placed`);
    last = await t.ev('Module.picture.join()');
    await follows(`${w}x${h} at ${d}`);
    seen.push(`${w}x${h}@${d} ` + (await t.ev('Module.launcherMouse.join()')));
  }
  log('the hand under the pointer:', seen.join(', '));
  assert.equal(new Set(seen.map((s) => s.split(' ')[1])).size >= 4, true, 'the picture point moved with the places: ' + seen);
  assert.deepEqual(t.errors, []);
  await t.close();
  await handAfterTaps();
}

// a touch screen: the finger lifts after its tap, there is no pointer left to stay under. the hand keeps its place
// in the picture through each scaling the row's taps give (fit, stretch, integer), a resize and another density.
// every place the hand had is written down frame by frame, and so are the mouse events the page gets (a browser's
// compatibility mousemove after a tap)
async function handAfterTaps() {
  const t = await tab();
  await send('Emulation.setDeviceMetricsOverride', { width: 900, height: 700, deviceScaleFactor: 2, mobile: true }, t.sessionId);
  await send('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 5 }, t.sessionId);
  await t.go('?nosw');
  await inLauncher(t);
  await t.until('Module.launcherSettings && Module.pictureShown', 30000, 'the launcher drawn');
  assert.equal(await t.ev('Module.touchScreen()'), true, 'a touch screen');
  await t.ev(`self.hands = []; self.mice = []; (function watch() {
      const m = Module.launcherMouse && Module.launcherMouse.join();
      if (m && m !== hands[hands.length - 1]) hands.push(m);
      requestAnimationFrame(watch);
    })();
    ['mousemove', 'mousedown', 'mouseup'].forEach((k) => addEventListener(k, (e) => mice.push(k + ' ' + e.clientX + ',' + e.clientY), true)); 1`);
  const g = (await t.ev('Module.launcherSettings.rects')).slice(0, 4);
  let [x, y] = await toPage(t, g[0] + g[2] / 2, g[1] + g[3] / 2);
  await t.tap(x, y);
  await t.until('Module.launcherSettings.open', 3000, 'the settings open by a tap');
  await sleep(300);
  await t.ev('hands.length = 0, 1');
  const seen = [];
  let last = await t.ev('Module.picture.join()');
  for (let i = 0; i < 3; i++) {
    [x, y] = await rowSpot(t, 'scaling');
    // on the row's left part, where the places differ most
    x -= 150;
    const before = await t.ev('Module.launcherSettings.values[Module.launcherSettings.names.indexOf("scaling")]');
    await t.tap(x, y);
    await t.until(`Module.picture.join() !== '${last}'`, 3000, 'placed again after ' + before);
    last = await t.ev('Module.picture.join()');
    await sleep(400);
    const h = await t.ev('hands.slice()');
    seen.push(await t.ev('Module.launcherSettings.values[Module.launcherSettings.names.indexOf("scaling")]') + ': ' + h.join(' > '));
    // where the hand was before (the watch's first entry), then at most the tap's own place, kept through the new scaling
    await t.ev('hands.length = 0, 1');
    assert.ok(h.length <= 2, 'one place of the hand for the tap, kept through the new scaling: ' + h.join(' > ') + '; mouse events: ' + (await t.ev('mice.join(" | ")')));
  }
  // a resize and another density with nothing touching: the hand stays where the last tap left it
  const kept = await t.ev('Module.launcherMouse.join()');
  for (const [w, hh, d] of [[1000, 700, 2], [1000, 700, 3]]) {
    await send('Emulation.setDeviceMetricsOverride', { width: w, height: hh, deviceScaleFactor: d, mobile: true }, t.sessionId);
    await t.until(`Module.picture.join() !== '${last}'`, 5000, `${w}x${hh} at ${d} placed`);
    last = await t.ev('Module.picture.join()');
    await sleep(400);
    assert.equal(await t.ev('Module.launcherMouse.join()'), kept, `${w}x${hh} at ${d}: the hand kept its place in the picture`);
  }
  log('touch: the hand through the scalings:', seen.join(', '), '; mouse events on the page:', (await t.ev('mice.length')) ? await t.ev('mice.join(" | ")') : 'none');
  assert.deepEqual(t.errors, []);
  await t.close();
}

// a tap on a settings option sounds as a mouse entering it does (the hover sound; a click has none of its
// own): the very first tap of the page too, whose own touch wakes the sound, and again on the same option
async function tapSound() {
  const t = await tab();
  await send('Emulation.setDeviceMetricsOverride', { width: 900, height: 700, deviceScaleFactor: 2, mobile: true }, t.sessionId);
  await send('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 5 }, t.sessionId);
  await t.go('?nosw');
  await inLauncher(t);
  await t.until('Module.launcherSettings && Module.pictureShown', 30000, 'the launcher drawn');
  assert.notEqual(await t.ev('audio.state'), 'running', 'the sound asleep before the first tap');
  const sounds = () => t.ev('Module.launcherSounds || 0');
  const g = (await t.ev('Module.launcherSettings.rects')).slice(0, 4);
  let [x, y] = await toPage(t, g[0] + g[2] / 2, g[1] + g[3] / 2);
  // the very first tap of the page, on the gear: the sound wakes with it and the gear's sound plays
  await t.tap(x, y);
  await t.until('Module.launcherSettings.open', 3000, 'the settings open');
  await t.until('(Module.launcherSounds || 0) >= 1', 3000, 'the first tap sounds');
  assert.equal(await t.ev('audio.state'), 'running', 'woken by that tap');
  for (let i = 0; i < 3; i++) {
    const n = await sounds();
    [x, y] = await rowSpot(t, 'background pause');
    await t.tap(x, y);
    await t.until(`(Module.launcherSounds || 0) > ${n}`, 3000, 'a tap on an option sounds, tap ' + (i + 1));
  }
  log('tap sounds', await sounds());
  assert.deepEqual(t.errors, []);
  await t.close();
}

// background pause: a game's page hidden behind another tab. off: the game time and the sound's voices go on
// (passes every 100 ms on the page's worker clock, the audio context left running, the engine's mute on as the
// original's unfocused window has it); on: both stop where they are and the context is suspended. back in front
// either way the game goes on with no catch up of the time away
async function backgroundPause() {
  for (const pause of [0, 1]) {
    const t = await tab({ pin: false });
    await send('Page.addScriptToEvaluateOnNewDocument', { source: `try { localStorage.setItem('bloomooSettings', JSON.stringify({ aliasing: 0, scaling: 0, pauseUnfocused: ${pause} })); } catch (e) {}` }, t.sessionId);
    await t.go('?nosw&game=rikn');
    await gameRuns(t);
    // the sound awake, as after any tap
    await t.tap(5, 5);
    await t.until(`audio.state === 'running'`, 5000, 'the sound awake');
    await sleep(1500);
    const now = () => t.ev('[Module.gameMs, Module._bloomoo_audio_mixed(), document.visibilityState, audio.state]');
    // another tab in front: this one hidden
    const { targetId } = await send('Target.createTarget', { url: 'about:blank', browserContextId: t.browserContextId });
    const other = (await send('Target.attachToTarget', { targetId, flatten: true })).sessionId;
    await send('Page.bringToFront', {}, other);
    await t.until(`document.visibilityState === 'hidden'`, 5000, 'the page hidden');
    await sleep(500);
    const a = await now();
    await sleep(3000);
    const b = await now();
    log(`background pause ${pause ? 'on' : 'off'}: hidden 3 s, game ms ${a[0]} -> ${b[0]}, mixed ${a[1]} -> ${b[1]}, audio ${b[3]}`);
    if (pause) {
      assert.equal(b[0], a[0], 'pause on: the game time stands');
      assert.equal(b[1], a[1], 'pause on: the voices stand');
      assert.equal(b[3], 'suspended', 'pause on: the context suspended');
    } else {
      assert.ok(b[0] - a[0] >= 2000, 'pause off: the game time goes on (' + (b[0] - a[0]) + ' ms in 3 s)');
      assert.ok(b[1] - a[1] >= 2 * 44100, 'pause off: the voices go on (' + (b[1] - a[1]) + ' frames in 3 s)');
      assert.equal(b[3], 'running', 'pause off: the context runs');
      assert.equal(await t.ev('Module.audioHeld'), false, 'pause off: the mixer not held');
    }
    // back: the game goes on, and from where it was, not 3 s on at once
    await send('Page.bringToFront', {}, t.sessionId);
    await t.until(`document.visibilityState === 'visible'`, 5000, 'the page shown');
    const c = await now();
    await sleep(1000);
    const d = await now();
    log(`  back: game ms ${c[0]} -> ${d[0]} in 1 s`);
    assert.ok(d[0] - c[0] >= 500 && d[0] - c[0] <= 1500, 'back in front: the game goes on at its pace, no catch up (' + (d[0] - c[0]) + ' ms in 1 s)');
    if (pause) assert.ok(c[0] - b[0] <= 400, 'pause on: the time away skipped (' + (c[0] - b[0]) + ')');
    assert.deepEqual(t.errors, []);
    await send('Target.closeTarget', { targetId });
    await t.close();
  }
  log('background pause ok');
}

// background pause on a phone (an iphone's size, touch and safari's user agent), each setting:
// - covered but shown (control center, a call's banner: the window's blur, and the system taking the audio context,
//   here its suspend from outside): the game goes on at its pace and the context comes back by itself
// - hidden behind another tab, then frozen there as a phone freezes a page in the background (CDP's lifecycle
//   state): off, the game and its voices go on while the page runs and stand while it is frozen; on, both stand
// - back in front: the game at its pace with no catch up of the time away, the voices as far on as the game (the
//   audio clock that ran on while the page was frozen is not mixed off ahead of it), the picture drawn at once
async function mobileBackground() {
  const UA = 'Mozilla/5.0 (iPhone; CPU iPhone OS 18_3 like Mac OS X) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/18.3 Mobile/15E148 Safari/604.1';
  for (const pause of [0, 1]) {
    const t = await tab({ pin: false });
    await send('Emulation.setDeviceMetricsOverride', { width: 844, height: 390, deviceScaleFactor: 1, mobile: true }, t.sessionId);
    await send('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 5 }, t.sessionId);
    await send('Emulation.setUserAgentOverride', { userAgent: UA, platform: 'iPhone' }, t.sessionId);
    await send('Page.addScriptToEvaluateOnNewDocument', { source: `try { localStorage.setItem('bloomooSettings', JSON.stringify({ aliasing: 0, scaling: 0, pauseUnfocused: ${pause} })); } catch (e) {}` }, t.sessionId);
    await t.go('?nosw&game=rikn');
    await gameRuns(t);
    await t.tap(5, 5);
    await t.until(`audio.state === 'running'`, 5000, 'the sound awake');
    await sleep(1500);
    const name = `mobile, background pause ${pause ? 'on' : 'off'}`;
    const now = () => t.ev('[Module.gameMs, Module._bloomoo_audio_mixed(), document.visibilityState, audio.state]');
    // covered but shown: the blur changes nothing, the context the system took comes back at once
    let a = await now();
    await t.ev(`window.dispatchEvent(new Event('blur')), audio.suspend().then(() => 1)`);
    await t.until(`audio.state === 'running'`, 2000, name + ': the context given back after an interruption in front');
    await sleep(1000);
    let b = await now();
    log(`${name}: covered 1 s, game ms +${b[0] - a[0]}, audio ${b[3]}`);
    assert.ok(b[0] - a[0] >= 700, name + ': covered, the game goes on (' + (b[0] - a[0]) + ' ms)');
    await t.ev(`window.dispatchEvent(new Event('focus')), 1`);
    // a lit picture to come back to
    const lit = async () => {
      const px = await gamePixels(t, 0, 0, 800, 600);
      let n = 0;
      for (let y = 25; y < 600; y += 50) for (let x = 25; x < 800; x += 50) { const p = px(x, y); if (p[0] + p[1] + p[2] > 30) n++; }
      return n;
    };
    await t.until('Module.gameMs > 6000', 20000, 'six seconds of the game');
    const litBefore = await lit();
    // hidden: another tab in front
    const { targetId } = await send('Target.createTarget', { url: 'about:blank', browserContextId: t.browserContextId });
    const other = (await send('Target.attachToTarget', { targetId, flatten: true })).sessionId;
    await send('Page.bringToFront', {}, other);
    await t.until(`document.visibilityState === 'hidden'`, 5000, 'the page hidden');
    await sleep(500);
    a = await now();
    await sleep(2000);
    b = await now();
    log(`${name}: hidden 2 s, game ms +${b[0] - a[0]}, mixed +${b[1] - a[1]}, audio ${b[3]}`);
    if (pause) {
      assert.equal(b[0], a[0], name + ': hidden, the game time stands');
      assert.equal(b[1], a[1], name + ': hidden, the voices stand');
    } else {
      assert.ok(b[0] - a[0] >= 1300, name + ': hidden, the game goes on (' + (b[0] - a[0]) + ' ms in 2 s)');
      assert.ok(b[1] - a[1] >= 1.3 * 44100, name + ': hidden, the voices go on (' + (b[1] - a[1]) + ' frames in 2 s)');
      assert.equal(b[3], 'running', name + ': hidden, the context runs');
    }
    // frozen 3 s, as a phone does to a page in the background, then running and in front again
    await send('Page.setWebLifecycleState', { state: 'frozen' }, t.sessionId);
    await sleep(3000);
    await send('Page.setWebLifecycleState', { state: 'active' }, t.sessionId);
    await send('Page.bringToFront', {}, t.sessionId);
    await t.until(`document.visibilityState === 'visible'`, 5000, 'the page shown');
    const litAfter = await lit();
    const c = await now();
    await sleep(1000);
    const d = await now();
    const game = c[0] - b[0], voices = (c[1] - b[1]) / 44.1;
    log(`${name}: frozen 3 s and back: game ms +${game}, voices ms +${Math.round(voices)}; then 1 s: game ms +${d[0] - c[0]}; lit ${litBefore} -> ${litAfter}`);
    assert.ok(game <= 1200, name + ': the time frozen is not caught up (' + game + ' ms)');
    assert.ok(Math.abs(voices - game) <= 400, name + ': the voices as far on as the game (' + Math.round(voices) + ' / ' + game + ' ms)');
    assert.ok(d[0] - c[0] >= 500 && d[0] - c[0] <= 1500, name + ': back, the game at its pace (' + (d[0] - c[0]) + ' ms in 1 s)');
    assert.equal(d[3], 'running', name + ': back, the sound runs');
    assert.equal(await t.ev('Module.audioHeld'), false, name + ': back, the mixer not held');
    if (litBefore > 20) assert.ok(litAfter >= litBefore / 2, name + ': back, the picture is there at once (' + litAfter + ' of ' + litBefore + ' lit)');
    assert.deepEqual(t.errors, []);
    await send('Target.closeTarget', { targetId });
    await t.close();
  }
  log('mobile background ok');
}

async function filtersMatch() {
  const dir = process.env.BLOOMOO_SCALECMP || path.join(__dirname, '../../../scalecmp');
  if (!fs.existsSync(path.join(dir, 'src.png'))) { log('no reference pictures in', dir, ': filters skipped'); return; }
  const png = (f) => fs.readFileSync(path.join(dir, f)).toString('base64');
  const t = await tab();
  await send('Emulation.setDeviceMetricsOverride', { width: 1000, height: 700, deviceScaleFactor: 1, mobile: false }, t.sessionId);
  await t.go('?nosw');
  await inLauncher(t);
  const got = await t.ev(`(async () => {
    const rgbOf = async (b64) => {
      const i = new Image(); i.src = 'data:image/png;base64,' + b64; await i.decode();
      const c = document.createElement('canvas'); c.width = i.width; c.height = i.height;
      const g = c.getContext('2d'); g.drawImage(i, 0, 0);
      return g.getImageData(0, 0, i.width, i.height).data;
    };
    const X0 = 20, Y0 = 225, CW = 200, CH = 150, S = 4, src = await rgbOf('${png('src.png')}');
    const px = new Uint16Array(CW * CH), wide = new Float64Array(CW * CH * 3);
    for (let y = 0; y < CH; y++) for (let x = 0; x < CW; x++) {
      const o = ((Y0 + y) * 800 + X0 + x) * 4;
      const r = Math.floor((src[o] * 31 + 127) / 255), g = Math.floor((src[o + 1] * 63 + 127) / 255), b = Math.floor((src[o + 2] * 31 + 127) / 255);
      px[y * CW + x] = r << 11 | g << 5 | b;
      wide.set([r << 3 | r >> 2, g << 2 | g >> 4, b << 3 | b >> 2], (y * CW + x) * 3);
    }
    // scale.py: per axis the kernel's weights at (x + 0.5) / s - 0.5 over their sum, clamped to the edge
    const scalePy = (B, C) => {
      const k = (x) => { x = Math.abs(x); if (B < 0) return Math.max(0, 1 - x);
        if (x < 1) return ((12 - 9 * B - 6 * C) * x ** 3 + (-18 + 12 * B + 6 * C) * x * x + (6 - 2 * B)) / 6;
        if (x < 2) return ((-B - 6 * C) * x ** 3 + (6 * B + 30 * C) * x * x + (-12 * B - 48 * C) * x + (8 * B + 24 * C)) / 6; return 0; };
      const R = B < 0 ? 1 : 2, axis = (n) => Array.from({ length: n * S }, (_, o) => {
        const at = (o + 0.5) / S - 0.5, base = Math.floor(at), ws = [];
        for (let t = -R + 1; t <= R; t++) ws.push([Math.min(n - 1, Math.max(0, base + t)), k(at - base - t)]);
        const sum = ws.reduce((a, w) => a + w[1], 0); return ws.map((w) => [w[0], w[1] / sum]); });
      const my = axis(CH), mx = axis(CW), rows = new Float64Array(CH * S * CW * 3), out = new Uint8Array(CH * S * CW * S * 3);
      for (let y = 0; y < CH * S; y++) for (const [i, w] of my[y]) for (let x = 0; x < CW * 3; x++) rows[y * CW * 3 + x] += w * wide[i * CW * 3 + x];
      for (let y = 0; y < CH * S; y++) for (let x = 0; x < CW * S; x++) for (let c = 0; c < 3; c++) {
        let v = 0; for (const [j, w] of mx[x]) v += w * rows[(y * CW + j) * 3 + c];
        out[(y * CW * S + x) * 3 + c] = Math.min(255, Math.max(0, Math.round(v)));
      }
      return out;
    };
    const c = document.createElement('canvas'); c.width = CW * S; c.height = CH * S;
    const p = Module.makePresenter(c, CW, CH, 'webgl2');
    p.upload(px, 0, 0, CW, CH);
    const names = ['nearest', 'bilinear', 'mitchell-netravali', 'b-spline', 'catmull-rom'], bc = [null, [-1, 0], [1 / 3, 1 / 3], [1, 0], [0, 0.5]];
    const res = [];
    for (let f = 0; f < 5; f++) {
      p.filter(f);
      const o = p.read(0, 0, CW * S, CH * S, CW * S, CH * S), k = await rgbOf([${['nearest', 'bilinear', 'mitchell-netravali', 'b-spline', 'catmull-rom'].map((n) => `'${png('k_' + n + '.png')}'`).join(',')}][f]);
      const own = bc[f] ? scalePy(bc[f][0], bc[f][1]) : null;
      // the blend is put on the 565 levels (the colorspace setting went): the references too, the same way
      const level = (v, ch) => { const bits = ch === 1 ? 6 : 5, n = Math.floor(v * ((1 << bits) - 1) / 255 + 0.5);
        return bits === 5 ? n * 8 + (n >> 2) : n * 4 + (n >> 4); };
      let worst = 0, worstOwn = 0;
      for (let y = 0; y < CH * S; y++) for (let x = 0; x < CW * S; x++) for (let ch = 0; ch < 3; ch++) {
        const i = (y * CW * S + x) * 4, g = o[i + ch];
        worst = Math.max(worst, Math.abs(g - (own ? level(k[i + ch], ch) : k[i + ch])));
        const m = own ? level(own[(y * CW * S + x) * 3 + ch], ch) : wide[(Math.floor(y / S) * CW + Math.floor(x / S)) * 3 + ch];
        worstOwn = Math.max(worstOwn, Math.abs(g - m));
      }
      res.push([names[f], worst, worstOwn]);
    }
    const g2 = document.createElement('canvas').getContext('webgl2'), dbg = g2 && g2.getExtension('WEBGL_debug_renderer_info');
    return { kind: p.kind(), cubic: p.cubic(), res, gpu: dbg ? g2.getParameter(dbg.UNMASKED_RENDERER_WEBGL) : '?' };
  })()`);
  log('filters on', got.kind, got.gpu, 'shader', got.cubic, JSON.stringify(got.res));
  assert.equal(got.kind, 'webgl2');
  assert.ok(got.cubic, 'the filter shader built');
  // nearest: the crop's own levels; a blend on the 565 levels: a sum on a rounding edge is a level of 5 bits off
  for (const [n, worst, own] of got.res) {
    assert.ok(worst <= (n === 'nearest' ? 2 : 9), n + ': ' + worst + ' off k_*.png on the 565 levels');
    assert.ok(own <= (n === 'nearest' ? 1 : 9), n + ': ' + own + ' off scale.py\'s sums on the 565 levels');
  }
  await t.close();
}

async function engineStops() {
  const t = await tab();
  await t.go('?nosw&game=rikn');
  await gameRuns(t);
  await t.ev(`Module.onAbort('Cannot enlarge memory arrays'), 1`);
  assert.match(await t.ev(`document.getElementById('engineStopped').textContent`), /out of memory/);
  await t.close();
}

async function theLauncher() {
  const t = await tab();
  await t.go('?nosw');
  await inLauncher(t);
  await sleep(1500);
  assert.ok(!t.requests.some((u) => /data\/(rikn|rikwa)\/(index|manifest)\.txt/.test(u)), 'no game before the choice: ' + t.requests.join(' '));
  assert.ok(t.requests.some((u) => /data\/launcher\/bg\.webp\?h=/.test(u)), 'the launcher\'s own files');
  assert.ok(t.requests.some((u) => /data\/launcher\/index\.txt/.test(u)));
  assert.equal(await t.ev(`[...document.querySelectorAll('link[rel="apple-touch-startup-image"]')].filter((l) => l.href.startsWith('data:')).length`), 0, 'no launch image made off ios');
  // a tap where no art is does not react (every art is in colour since risp runs)
  await send('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 5 }, t.sessionId);
  let [x, y] = await toPage(t, 400, 40);
  await t.tap(x, y);
  await sleep(800);
  assert.equal(await t.ev('!!self.bloomooGame'), false, 'a tap on no art starts nothing');
  // a tap on a ported one does, in this very page
  const page = await samePage(t);
  [x, y] = await toPage(t, ...ART.rikwa);
  await t.tap(x, y);
  await gameRuns(t);
  await page();
  assert.equal(await t.ev('audio.state'), 'running', 'the tap that picks wakes the sound');
  assert.equal(await t.ev('document.title'), 'Reksio i Kretes w Akcji');
  assert.ok(t.requests.some((u) => /data\/rikwa\/index\.txt/.test(u)), 'its own index');
  assert.equal(await t.ev('Module.saveDir'), '/save-rikwa');
  // the engine's read of the index is the only one
  assert.equal(t.requests.filter((u) => /data\/rikwa\/index\.txt/.test(u)).length, 1, 'one index request');
  await sleep(3000);
  assert.deepEqual(t.errors, []);
  await t.close();
}

// six arts in colour (skarb piratów, ufo, czarodzieje, wehikuł, nemo, kretes: the games of the build);
// wehikuł's starts riwc in this very page, its own index and save store, and riwc goes on to its first scene's
// picture (CS_INTRO0, the application's STARTWITH episode's first scene)
async function riwcTile() {
  const t = await tab();
  await t.go('?nosw');
  await inLauncher(t);
  await sleep(1500);
  // how many sampled pixels of an art's middle are not grey (the launcher's greyed() leaves r, g, b one level)
  const coloured = async ([cx, cy]) => {
    const px = await gamePixels(t, cx - 40, cy - 60, 80, 120);
    let n = 0;
    for (let y = cy - 60; y < cy + 60; y += 6)
      for (let x = cx - 40; x < cx + 40; x += 6) {
        const p = px(x, y);
        if (Math.max(...p) - Math.min(...p) > 24) n++;
      }
    return n;
  };
  for (const g of ['rikn', 'rikwa', 'riwc', 'ric', 'riu', 'risp']) assert.ok(await coloured(ART[g]) > 20, g + "'s art in colour");
  assert.ok(!t.requests.some((u) => /data\/riwc\/(index|manifest)\.txt/.test(u)), 'no riwc before the choice');
  const page = await samePage(t);
  const [x, y] = await toPage(t, ...ART.riwc);
  await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y }, t.sessionId);
  await send('Input.dispatchMouseEvent', { type: 'mousePressed', x, y, button: 'left', clickCount: 1 }, t.sessionId);
  await send('Input.dispatchMouseEvent', { type: 'mouseReleased', x, y, button: 'left', clickCount: 1 }, t.sessionId);
  await gameRuns(t);
  await page();
  assert.equal(await t.ev('Module.gameId'), 'riwc');
  assert.equal(await t.ev('document.title'), 'Reksio i Wehikuł Czasu');
  assert.equal(await t.ev('Module.saveDir'), '/save-riwc');
  assert.ok(t.requests.some((u) => /data\/riwc\/index\.txt/.test(u)), 'its own index');
  // the files come through the engine's fetches (a worker's in the threaded build), so the first scene shows by its
  // picture: CS_INTRO0's hotel fades in out of black
  let lit = 0;
  for (let i = 0; i < 30 && lit < 40; i++) {
    await sleep(2000);
    const px = await gamePixels(t, 0, 0, 800, 600);
    lit = 0;
    for (let y = 20; y < 600; y += 20) for (let x = 20; x < 800; x += 20) { const q = px(x, y); if (q[0] + q[1] + q[2] > 90) lit++; }
  }
  assert.ok(lit >= 40, 'CS_INTRO0 on the picture (' + lit + ' lit samples), game ms ' + await t.ev('Module.gameMs'));
  assert.deepEqual(t.errors, []);
  log('riwc from its tile ok');
  await t.close();
}

// czarodzieje's art starts ric in this very page, with its own index and save store, and ric reaches its first
// scene, START (the menu of Start.cnv over the hills), lit on the picture
async function ricTile() {
  const t = await tab();
  await t.go('?nosw');
  await inLauncher(t);
  await sleep(1500);
  assert.ok(!t.requests.some((u) => /data\/ric\/(index|manifest)\.txt/.test(u)), 'no ric before the choice');
  const page = await samePage(t);
  const [x, y] = await toPage(t, ...ART.ric);
  await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y }, t.sessionId);
  await send('Input.dispatchMouseEvent', { type: 'mousePressed', x, y, button: 'left', clickCount: 1 }, t.sessionId);
  await send('Input.dispatchMouseEvent', { type: 'mouseReleased', x, y, button: 'left', clickCount: 1 }, t.sessionId);
  await gameRuns(t);
  await page();
  assert.equal(await t.ev('Module.gameId'), 'ric');
  assert.equal(await t.ev('document.title'), 'Reksio i Czarodzieje');
  assert.equal(await t.ev('Module.saveDir'), '/save-ric');
  assert.ok(t.requests.some((u) => /data\/ric\/index\.txt/.test(u)), 'its own index');
  let lit = 0;
  for (let i = 0; i < 30 && lit < 40; i++) {
    await sleep(2000);
    const px = await gamePixels(t, 0, 0, 800, 600);
    lit = 0;
    for (let y = 20; y < 600; y += 20) for (let x = 20; x < 800; x += 20) { const q = px(x, y); if (q[0] + q[1] + q[2] > 90) lit++; }
  }
  assert.ok(lit >= 40, 'START on the picture (' + lit + ' lit samples), game ms ' + await t.ev('Module.gameMs'));
  assert.deepEqual(t.errors, []);
  log('ric from its tile ok');
  await t.close();
}

// ufo's art starts riu in this very page, with its own index and save store, and riu goes through its first scene,
// S1_0_INTRO1 (the stars and the logo, then the town under the ufo), lit on the picture
async function riuTile() {
  const t = await tab();
  await t.go('?nosw');
  await inLauncher(t);
  await sleep(1500);
  assert.ok(!t.requests.some((u) => /data\/riu\/(index|manifest)\.txt/.test(u)), 'no riu before the choice');
  const page = await samePage(t);
  const [x, y] = await toPage(t, ...ART.riu);
  await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y }, t.sessionId);
  await send('Input.dispatchMouseEvent', { type: 'mousePressed', x, y, button: 'left', clickCount: 1 }, t.sessionId);
  await send('Input.dispatchMouseEvent', { type: 'mouseReleased', x, y, button: 'left', clickCount: 1 }, t.sessionId);
  await gameRuns(t);
  await page();
  assert.equal(await t.ev('Module.gameId'), 'riu');
  assert.equal(await t.ev('document.title'), 'Reksio i UFO');
  assert.equal(await t.ev('Module.saveDir'), '/save-riu');
  assert.ok(t.requests.some((u) => /data\/riu\/index\.txt/.test(u)), 'its own index');
  // the intro opens on the stars (few lit samples): the town comes some seconds in
  let lit = 0;
  for (let i = 0; i < 45 && lit < 40; i++) {
    await sleep(2000);
    const px = await gamePixels(t, 0, 0, 800, 600);
    lit = 0;
    for (let y = 20; y < 600; y += 20) for (let x = 20; x < 800; x += 20) { const q = px(x, y); if (q[0] + q[1] + q[2] > 90) lit++; }
  }
  assert.ok(lit >= 40, 'S1_0_INTRO1 on the picture (' + lit + ' lit samples), game ms ' + await t.ev('Module.gameMs'));
  assert.deepEqual(t.errors, []);
  log('riu from its tile ok');
  await t.close();
}

// skarb piratów's art starts risp in this very page, its own index and save store, and risp goes on to INTRO1
async function rispTile() {
  const t = await tab();
  await t.go('?nosw');
  await inLauncher(t);
  await sleep(1500);
  assert.ok(!t.requests.some((u) => /data\/risp\/(index|manifest)\.txt/.test(u)), 'no risp before the choice');
  const page = await samePage(t);
  const [x, y] = await toPage(t, ...ART.risp);
  await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y }, t.sessionId);
  await send('Input.dispatchMouseEvent', { type: 'mousePressed', x, y, button: 'left', clickCount: 1 }, t.sessionId);
  await send('Input.dispatchMouseEvent', { type: 'mouseReleased', x, y, button: 'left', clickCount: 1 }, t.sessionId);
  await gameRuns(t);
  await page();
  assert.equal(await t.ev('Module.gameId'), 'risp');
  assert.equal(await t.ev('document.title'), 'Reksio i Skarb Piratów');
  assert.equal(await t.ev('Module.saveDir'), '/save-risp');
  assert.ok(t.requests.some((u) => /data\/risp\/index\.txt/.test(u)), 'its own index');
  await t.until('Module.UTF8ToString(Module._bloomoo_scene()).toUpperCase() === "INTRO1"', 60000, 'risp at INTRO1');
  assert.deepEqual(t.errors, []);
  log('risp from its tile ok');
  await t.close();
}

// a game's cursors as the dist has them (cursors.dat, from its exe by assetpack): group id -> w, h, hotspot, rgba
function gameCursors(game) {
  const row = fs.readFileSync(path.join(DIST, `data/${game}/index.txt`), 'utf8').split('\n').map((l) => l.split('\t')).find((f) => f[0] === 'cursors.dat');
  assert.ok(row, game + ' has cursors.dat');
  const d = fs.readFileSync(path.join(DIST, 'data', row[1]));
  assert.equal(d.toString('latin1', 0, 4), 'BMCU');
  const out = {};
  for (let i = 0, n = d.readUInt32LE(4), o = 8; i < n; i++) {
    const c = { w: d.readUInt16LE(o + 4), h: d.readUInt16LE(o + 6), hx: d.readUInt16LE(o + 8), hy: d.readUInt16LE(o + 10) };
    c.rgba = d.subarray(o + 12, o + 12 + c.w * c.h * 4);
    out[d.readUInt32LE(o)] = c;
    o += 12 + c.w * c.h * 4;
  }
  return out;
}

// ReksioUfo.exe's LoadCursorA ids: 0x68 main (InitApplication's class cursor), 0x67 active, 0x69 wait
const RIU_CURSORS = [0x68, 0x67, 0x69];
// ReksioPiraci.exe's: the same three ids (WinMain 0x401000 0x40109d / 0x401031 / 0x401036, InitApplication 0x10060a80)
const RISP_CURSORS = [0x68, 0x67, 0x69];
// a game that draws no cursor of its own (riu: no MOUSE^HIDE, no cursor ANIMO in its scripts; risp: only around its
// own pointer ANIMOs): the window's, its exe's
// main / active / wait (GameProfile::cursorIds), is drawn into the picture at the mouse (GameProfile::drawnCursor), the
// page's pointer hidden. from its tile and started directly with a mouse, and on a phone at the finger: every opaque
// pixel of the shape drawn (Module.drawnCursor: shape, x, y) is on the page in its colour, its hotspot on the pointer.
// ids: the row's cursorIds, main first
// a tap on a hotspot, then a tap away: the touch layer moves the pointer there and lets a pass run before the press,
// and a finger that has not moved makes no motion, so the hover ends as a mouse's does (for example riu's
// S14_3_PODWORKO, kretes' BUTTONKRET, the hand stayed). on a phone and with a mouse: the hand over it, the arrow after
async function tapAway(game, scene, hot, away, touch) {
  const t = await tab();
  if (touch) {
    await send('Emulation.setDeviceMetricsOverride', { width: 900, height: 700, deviceScaleFactor: 1, mobile: true }, t.sessionId);
    await send('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 5 }, t.sessionId);
  }
  await t.go(`?nosw&game=${game}&scene=${scene}`);
  await gameRuns(t);
  const shape = () => t.ev('Module.drawnCursor ? Module.drawnCursor[0] : 0');
  const [hx, hy] = await toPage(t, hot[0] + 0.5, hot[1] + 0.5);
  // the scene's hotspot is there once its objects are: hovered (a mouse) until the hand shows
  if (!touch) {
    for (let i = 0; i < 120 && (await shape()) !== 2; i++) {
      await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x: hx + (i % 2), y: hy }, t.sessionId);
      await sleep(250);
    }
    assert.equal(await shape(), 2, `${game}: the hand over the hotspot`);
  } else await sleep(20000);
  const press = async (x, y) => {
    if (touch) {
      await send('Input.dispatchTouchEvent', { type: 'touchStart', touchPoints: [{ x, y }] }, t.sessionId);
      await sleep(80);
      await send('Input.dispatchTouchEvent', { type: 'touchEnd', touchPoints: [] }, t.sessionId);
    } else {
      await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y }, t.sessionId);
      await sleep(100);
      await send('Input.dispatchMouseEvent', { type: 'mousePressed', x, y, button: 'left', clickCount: 1 }, t.sessionId);
      await send('Input.dispatchMouseEvent', { type: 'mouseReleased', x, y, button: 'left', clickCount: 1 }, t.sessionId);
    }
    await sleep(800);
  };
  await press(hx, hy);
  const [ax, ay] = await toPage(t, away[0] + 0.5, away[1] + 0.5);
  await press(ax, ay);
  await t.until('Module.drawnCursor && Module.drawnCursor[0] === 1', 5000, `${game}: the arrow after a ${touch ? 'tap' : 'click'} away (${JSON.stringify(await t.ev('Module.drawnCursor'))})`);
  assert.deepEqual(t.errors, []);
  log(`${game}: ${touch ? 'tap' : 'click'} on a hotspot, then away: the arrow ok`);
  await t.close();
}

// no hourglass in the games that draw their own hand: rikn, rikwa, riwc and ric
// hide the window's pointer and draw the script's ANIMO. from the page's first script on, every frame's cursor of the
// canvas is read with the scene: never an image (the exe's wait cursor through SDL_SetCursor), wait or progress; the
// arrow until the scripts' MOUSE^HIDE, then only none, through the scene loads that follow; no drawn cursor
// (Module.drawnCursor is riu's and risp's). the dlls' BeginWaitCursor (N 0x10002077, W 0x10002086, riwc 0x100e9c20,
// ric 0x100e0ea0) only call ::SetCursor, which shows nothing while the ShowCursor count is below zero
async function noHourglass(game, scene) {
  const t = await tab();
  await send('Page.addScriptToEvaluateOnNewDocument', { source: `self.__cur = []; self.__scenes = []; (function f() {
    const c = document.querySelector('canvas'), s = self.Module && Module._bloomoo_scene ? Module.UTF8ToString(Module._bloomoo_scene()) : '';
    if (s && s !== '-' && __scenes[__scenes.length - 1] !== s) __scenes.push(s);
    if (c) { const k = getComputedStyle(c).cursor; const l = __cur[__cur.length - 1]; if (!l || l[0] !== k || l[1] !== s) __cur.push([k, s]); }
    requestAnimationFrame(f); })();` }, t.sessionId);
  await t.go(`?nosw&game=${game}${scene ? '&scene=' + scene : ''}`);
  await gameRuns(t);
  // the pointer over the picture all along, as a player's
  const [x, y] = await toPage(t, 400.5, 300.5);
  for (let i = 0; i < 60 && (await t.ev('__scenes.length')) < 2; i++) {
    await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x: x + (i % 2), y }, t.sessionId);
    await sleep(500);
  }
  const cur = await t.ev('__cur'), scenes = await t.ev('__scenes');
  assert.ok(scenes.length >= 2, `${game}: a scene load seen (${scenes})`);
  // the arrow (default) until the scripts' MOUSE^HIDE, none from then on
  let hidden = false;
  for (const [k, s] of cur) {
    assert.ok(!/url\(|wait|progress/.test(k), `${game}: no hourglass, the canvas cursor ${k.slice(0, 40)} in ${s || 'the boot'}`);
    if (hidden) assert.equal(k, 'none', `${game}: the page's pointer stays hidden in ${s}`);
    hidden = hidden || k === 'none';
  }
  assert.ok(hidden, `${game}: the page's pointer hidden`);
  assert.equal(await t.ev('Module.drawnCursor === undefined'), true, `${game}: no drawn cursor`);
  assert.deepEqual(t.errors, []);
  log(`${game}: no hourglass through ${scenes.join(' > ')} (${cur.map((c) => c[0]).join(', ')})`);
  await t.close();
}
// each from a scene that goes on to another by itself
const NO_HOURGLASS = { rikn: '', rikwa: '', riwc: '', ric: '' };

// the same for the other games: a tap on a hotspot, then a tap on empty ground, leaves the hover as a mouse's click
// there and a click away do. the games that draw their hand from script (rikn, rikwa: CURSOR|ANNCURSOR, riwc, ric:
// G_CURSOR|ANNCURSOR) and the hotspot's own focus graphic are read by name (Module._bloomoo_animo_state: event,
// frame, image, visible), every hotspot's focus (Module._bloomoo_hotspots), and risp's drawn cursor (Module.drawnCursor)
// as tapAway does. after the hotspot and after the ground, the finger's state is the mouse's
const TAP_AWAY = {
  // the difficulty switch of the first slot: ANNGLOWS plays NORMAL on focus on, NULL on focus off
  rikn: { scene: 'MENUSLOTY', button: 'BTNTRUDNOSC0N', hot: [447, 215], away: [200, 300], read: ['CURSOR|ANNCURSOR', 'ANNGLOWS'] },
  // the music off button: B_MUSIC0 a frame on at focus on, back at focus off; its click disables it
  rikwa: { scene: 'MG', button: 'BTNMUSIC0', hot: [23, 577], away: [400, 520], read: ['CURSOR|ANNCURSOR', 'B_MUSIC0'] },
  // the menu button (G_MENU's BTNMENU): M_ENTER ONFOCUSON / ONNOEVENT; its click opens the menu
  riwc: { scene: 'START', button: 'BTNMENU', hot: [769, 31], away: [300, 300], read: ['G_CURSOR|ANNCURSOR', 'G_MENU|M_ENTER'] },
  ric: { scene: 'HILLS', button: 'BTNMENU', hot: [769, 31], away: [300, 450], read: ['G_CURSOR|ANNCURSOR', 'G_MENU|M_ENTER'] },
  // the first singer: its click plays it; the window's hand over it (drawn), the arrow away
  risp: { scene: 'WIOSKA10', button: 'BUTTONSPIEWAK1', hot: [527, 359], away: [100, 200], read: ['animoSpiewak1'] },
  // the mole, after the rooster's first-entry talk (the mouse disabled until SEQKOGUT's
  // ODRAZU ends and hides ANIMOKOGUT); its hotspots and the drawn cursor, no ANIMO (the mole's frames run on)
  riu: { scene: 'S14_3_PODWORKO', button: 'BUTTONKRET', hidden: 'ANIMOKOGUT', hot: [630, 480], away: [185, 379], read: [] },
};
// the games whose window gets WM_MOUSEMOVE (the touch layer moves the pointer in place a pass after a finger's release)
// and draws the exe's cursor
const MSG_GAMES = ['riu', 'risp'];
async function tapAwayState(game, touch) {
  const s = TAP_AWAY[game];
  const t = await tab();
  if (touch) {
    await send('Emulation.setDeviceMetricsOverride', { width: 900, height: 700, deviceScaleFactor: 1, mobile: true }, t.sessionId);
    await send('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 5 }, t.sessionId);
  }
  await t.go(`?nosw&game=${game}&scene=${s.scene}`);
  await gameRuns(t);
  const hotspots = 'Module.UTF8ToString(Module._bloomoo_hotspots())';
  await t.until(`${hotspots}.split("\\n").some((l) => l.startsWith(${JSON.stringify(s.button + ' 1 ')}))`, 60000, `${game}: ${s.button} enabled`);
  if (s.hidden) await t.until(`Module.UTF8ToString(Module.ccall('bloomoo_animo_state', 'number', ['string'], [${JSON.stringify(s.hidden)}])).endsWith(' 0')`, 180000, `${game}: ${s.hidden} hidden`);
  // the same time in the scene for both inputs before the first touch
  await sleep(3000);
  const read = async () => {
    const st = { scene: await t.ev('Module.UTF8ToString(Module._bloomoo_scene())'), mouse: await t.ev('[Module._bloomoo_mouse_at() >> 16, Module._bloomoo_mouse_at() & 65535]') };
    // name, enabled, focused of each hotspot (its box can move with its graphic)
    st.hotspots = (await t.ev(hotspots)).split('\n').filter(Boolean).map((l) => l.split(' ').slice(0, 3).join(' '));
    for (const p of s.read) st[p] = await t.ev(`Module.UTF8ToString(Module.ccall('bloomoo_animo_state', 'number', ['string'], [${JSON.stringify(p)}]))`);
    if (MSG_GAMES.includes(game)) st.drawn = await t.ev('Module.drawnCursor ? Module.drawnCursor[0] : 0');
    return st;
  };
  const press = async (x, y) => {
    if (touch) {
      await send('Input.dispatchTouchEvent', { type: 'touchStart', touchPoints: [{ x, y }] }, t.sessionId);
      await sleep(80);
      await send('Input.dispatchTouchEvent', { type: 'touchEnd', touchPoints: [] }, t.sessionId);
    } else {
      await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y }, t.sessionId);
      await sleep(100);
      await send('Input.dispatchMouseEvent', { type: 'mousePressed', x, y, button: 'left', clickCount: 1 }, t.sessionId);
      // a hand's click is held about 100 ms; ric's exe polls the button (Czarodzieje 0x4072c0), so a press
      // and release in the same poll is no click there, on windows as here
      await sleep(100);
      await send('Input.dispatchMouseEvent', { type: 'mouseReleased', x, y, button: 'left', clickCount: 1 }, t.sessionId);
      // riu's and risp's window gets WM_MOUSEMOVE (the touch layer's move in place after a finger's release): a hand's
      // mouse moves on after its click, a pixel and back
      if (MSG_GAMES.includes(game)) {
        await sleep(150);
        await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x: x + 1, y }, t.sessionId);
        await sleep(150);
        await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y }, t.sessionId);
      }
    }
    await sleep(1500);
  };
  await press(...await toPage(t, s.hot[0] + 0.5, s.hot[1] + 0.5));
  const onHot = await read();
  await press(...await toPage(t, s.away[0] + 0.5, s.away[1] + 0.5));
  const away = await read();
  assert.deepEqual(t.errors, []);
  await t.close();
  return { onHot, away };
}
async function tapAwayGame(game) {
  const s = TAP_AWAY[game];
  const mouse = await tapAwayState(game, false);
  const finger = await tapAwayState(game, true);
  const line = (st) => st.hotspots.find((l) => l.startsWith(s.button + ' '));
  // the page's point reaches the game rounded (a touch's at a whole css pixel): a game pixel either way
  for (const [st, at, how] of [[mouse.onHot, s.hot, 'mouse'], [mouse.away, s.away, 'mouse'], [finger.onHot, s.hot, 'finger'], [finger.away, s.away, 'finger']]) {
    assert.ok(Math.abs(st.mouse[0] - at[0]) <= 1 && Math.abs(st.mouse[1] - at[1]) <= 1, `${game}: the ${how} pointer at ${at} (${st.mouse})`);
    delete st.mouse;
  }
  if (MSG_GAMES.includes(game)) {
    // a click ends the active cursor first (CHotSpot::OnLButtonDown risp 0x10022ca0, riu 0x10027980), the next move
    // inside sets the hand again (OnMouseMove 0x10022b00 / 0x100277e0, the focus OnLButtonUp 0x10022d30 / 0x10027a10
    // took given back); away the arrow
    assert.equal(mouse.onHot.drawn, 2, `${game}: the hand over ${s.button} after the click and a move`);
    assert.equal(mouse.away.drawn, 1, `${game}: the arrow away`);
  }
  // what differs, named in the failure
  const diff = (a, b) => JSON.stringify(Object.keys(b).filter((k) => JSON.stringify(a[k]) !== JSON.stringify(b[k])).map((k) => [k, a[k], b[k]]));
  assert.deepEqual(finger.onHot, mouse.onHot, `${game} ${s.scene} ${s.button}: a tap on it as a click (key, finger, mouse: ${diff(finger.onHot, mouse.onHot)})`);
  assert.deepEqual(finger.away, mouse.away, `${game} ${s.scene} ${s.button}: then a tap away as a click away (key, finger, mouse: ${diff(finger.away, mouse.away)})`);
  log(`${game}: ${s.scene} ${s.button}, a tap and a tap away as a click and a click away ok (${line(mouse.away)}; ${s.read.map((p) => p + ' ' + mouse.away[p]).join(', ')})`);
}

// two exits one after the other (risp's WIOSKA10 on a phone: "risp taps are bugged", both hover
// arrows up and the arrow cursor over the exit). CHotSpot::OnLButtonUp (risp 0x10022d30, riu 0x10027a10) takes the
// hotspot's focus and the button leaves its onMove graphic up; OnMouseMove (risp 0x10022b00, riu 0x100277e0) gives
// the focus back, with the hand (BeginActiveCursor), on the next move inside, and lets only a focused hotspot go. a
// hand's mouse moves on after a click, inside first, and travels to the next one: the first hover goes, the second
// shows with the hand. a finger lifts and lands at the next one, so the touch layer moves the pointer in place a pass
// after the release. the mouse here moves as a hand's does: a pixel after each click, in steps between the two
const EXIT_TAPS = {
  // krolewna's door (img10goto11) and the palisade (img10goto13); before the pirates both clicks only talk
  risp: { scene: 'WIOSKA10', wait: 'BUTTONPALISADA', a: ['BUTTONKROLEWNA', 'img10goto11', [640, 400]], b: ['BUTTONPALISADA', 'img10goto13', [690, 550]] },
  // (riu's S14_3_PODWORKO exits leave the scene once reksio gets there: its mole is in tapAway and tapToHot)
};
async function exitTapsState(game, touch) {
  const s = EXIT_TAPS[game];
  const t = await tab();
  if (touch) {
    await send('Emulation.setDeviceMetricsOverride', { width: 900, height: 700, deviceScaleFactor: 1, mobile: true }, t.sessionId);
    await send('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 5 }, t.sessionId);
  }
  await t.go(`?nosw&game=${game}&scene=${s.scene}`);
  await gameRuns(t);
  const hotspots = 'Module.UTF8ToString(Module._bloomoo_hotspots())';
  await t.until(`${hotspots}.split("\\n").some((l) => l.startsWith(${JSON.stringify(s.wait + ' 1 ')}))`, 90000, `${game}: ${s.wait} enabled`);
  if (s.hidden) await t.until(`Module.UTF8ToString(Module.ccall('bloomoo_animo_state', 'number', ['string'], [${JSON.stringify(s.hidden)}])).endsWith(' 0')`, 180000, `${game}: ${s.hidden} hidden`);
  await sleep(2000);
  const shot = async (name) => {
    if (process.env.E2E_SHOTS) fs.writeFileSync(path.join(process.env.E2E_SHOTS, `${game}-${touch ? 'tap' : 'mouse'}-${name}.png`), Buffer.from((await send('Page.captureScreenshot', { format: 'png' }, t.sessionId)).data, 'base64'));
  };
  const read = async () => {
    const hs = (await t.ev(hotspots)).split('\n');
    const st = { drawn: await t.ev('Module.drawnCursor ? Module.drawnCursor[0] : 0') };
    for (const [button, img] of [s.a, s.b]) {
      st[button] = (hs.find((l) => l.startsWith(button + ' ')) || '').split(' ').slice(1, 3).join(' ');
      st[img] = (await t.ev(`Module.UTF8ToString(Module.ccall('bloomoo_animo_state', 'number', ['string'], [${JSON.stringify(img)}]))`)).split(' ')[3];
    }
    return st;
  };
  let at = null;
  const move = (x, y) => send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y }, t.sessionId);
  const press = async ([gx, gy]) => {
    const [x, y] = await toPage(t, gx + 0.5, gy + 0.5);
    if (touch) {
      await send('Input.dispatchTouchEvent', { type: 'touchStart', touchPoints: [{ x, y }] }, t.sessionId);
      await sleep(80);
      await send('Input.dispatchTouchEvent', { type: 'touchEnd', touchPoints: [] }, t.sessionId);
    } else {
      // in steps of about 8 page pixels, each a pass or more apart
      if (at) for (let i = 1, n = Math.ceil(Math.hypot(x - at[0], y - at[1]) / 8); i < n; i++) {
        await move(at[0] + (x - at[0]) * i / n, at[1] + (y - at[1]) * i / n);
        await sleep(60);
      }
      await move(x, y);
      await sleep(300);
      await send('Input.dispatchMouseEvent', { type: 'mousePressed', x, y, button: 'left', clickCount: 1 }, t.sessionId);
      await sleep(100);
      await send('Input.dispatchMouseEvent', { type: 'mouseReleased', x, y, button: 'left', clickCount: 1 }, t.sessionId);
      await sleep(150);
      await move(x + 1, y);
      await sleep(150);
      await move(x, y);
      at = [x, y];
    }
    await sleep(600);
  };
  await press(s.a[2]);
  const first = await read();
  await shot('first');
  await press(s.b[2]);
  const second = await read();
  await shot('second');
  assert.deepEqual(t.errors, []);
  await t.close();
  return { first, second };
}
async function exitTaps(game) {
  const s = EXIT_TAPS[game];
  const mouse = await exitTapsState(game, false);
  const finger = await exitTapsState(game, true);
  const how = (st) => JSON.stringify(st);
  for (const [st, by] of [[mouse, 'mouse'], [finger, 'finger']]) {
    // after the first: it has the focus again, its hover up, the hand
    assert.equal(st.first[s.a[0]], '1 1', `${game} ${by}: ${s.a[0]} focused after its click (${how(st.first)})`);
    assert.equal(st.first[s.a[1]], '1', `${game} ${by}: ${s.a[1]} up over ${s.a[0]} (${how(st.first)})`);
    assert.equal(st.first.drawn, 2, `${game} ${by}: the hand over ${s.a[0]} after its click (${how(st.first)})`);
    // after the second: the first's hover gone, the second's up, the hand
    assert.equal(st.second[s.a[0]], '1 0', `${game} ${by}: ${s.a[0]} let go (${how(st.second)})`);
    assert.equal(st.second[s.a[1]], '0', `${game} ${by}: ${s.a[1]} gone after the move to ${s.b[0]} (${how(st.second)})`);
    assert.equal(st.second[s.b[0]], '1 1', `${game} ${by}: ${s.b[0]} focused after its click (${how(st.second)})`);
    assert.equal(st.second[s.b[1]], '1', `${game} ${by}: ${s.b[1]} up (${how(st.second)})`);
    assert.equal(st.second.drawn, 2, `${game} ${by}: the hand over ${s.b[0]} (${how(st.second)})`);
  }
  assert.deepEqual(finger, mouse, `${game} ${s.scene}: two taps as a hand's two clicks`);
  log(`${game}: ${s.scene} ${s.a[0]} then ${s.b[0]}, taps as a hand's clicks: one hover up, the hand ok`);
}

// a tap away, then a tap on a hotspot.
// with ?tracecursor the page logs the gestures, the drawn cursor's shape changes and the
// window procedure's messages (riu, risp: 512 WM_MOUSEMOVE, 513 / 514 the left button) with their points and frames.
// after the tap on the hotspot: the move at the tap's point, the hand (CHotSpot::OnMouseMove's BeginActiveCursor, risp
// 0x10022b00, riu 0x100277e0) in a frame before the press, the press and the release at that same point, and the
// hotspot's own click seen (its ANIMO playing)
const TAP_TO_HOT = {
  risp: { scene: 'WIOSKA10', wait: 'BUTTONSPIEWAK1', away: [100, 200], hot: [527, 359], read: 'animoSpiewak1', clicked: (st) => st.startsWith('play ') },
  riu: { scene: 'S14_3_PODWORKO', wait: 'BUTTONKRET', hidden: 'ANIMOKOGUT', away: [400, 560], hot: [630, 480] },
};
async function tapToHot(game) {
  const s = TAP_TO_HOT[game];
  const t = await tab();
  await send('Emulation.setDeviceMetricsOverride', { width: 900, height: 700, deviceScaleFactor: 1, mobile: true }, t.sessionId);
  await send('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 5 }, t.sessionId);
  await t.go(`?nosw&tracecursor&game=${game}&scene=${s.scene}`);
  await gameRuns(t);
  const hotspots = 'Module.UTF8ToString(Module._bloomoo_hotspots())';
  const state = (n) => t.ev(`Module.UTF8ToString(Module.ccall('bloomoo_animo_state', 'number', ['string'], [${JSON.stringify(n)}]))`);
  await t.until(`${hotspots}.split("\\n").some((l) => l.startsWith(${JSON.stringify(s.wait + ' 1 ')}))`, 90000, `${game}: ${s.wait} enabled`);
  if (s.hidden) await t.until(`Module.UTF8ToString(Module.ccall('bloomoo_animo_state', 'number', ['string'], [${JSON.stringify(s.hidden)}])).endsWith(' 0')`, 180000, `${game}: ${s.hidden} hidden`);
  await sleep(2000);
  const tap = async ([gx, gy]) => {
    const [x, y] = await toPage(t, gx + 0.5, gy + 0.5);
    await send('Input.dispatchTouchEvent', { type: 'touchStart', touchPoints: [{ x, y }] }, t.sessionId);
    await sleep(80);
    await send('Input.dispatchTouchEvent', { type: 'touchEnd', touchPoints: [] }, t.sessionId);
    await sleep(800);
  };
  await tap(s.away);
  const before = s.read ? await state(s.read) : '';
  const from = await t.ev('(Module.traceLog || []).length');
  await tap(s.hot);
  const log2 = (await t.ev('Module.traceLog || []')).slice(from);
  const after = s.read ? await state(s.read) : '';
  const at = (e) => e.split(' ')[2].split(',').map(Number);
  const fr = (e) => +e.split(' ')[3].slice(1);
  const near = (p) => Math.abs(p[0] - s.hot[0]) <= 1 && Math.abs(p[1] - s.hot[1]) <= 1;
  const what = JSON.stringify(log2);
  const mv = log2.findIndex((e) => e.startsWith('m 512 '));
  const dn = log2.findIndex((e) => e.startsWith('m 513 '));
  const up = log2.findIndex((e) => e.startsWith('m 514 '));
  const hand = log2.findIndex((e) => e.startsWith('c 2 '));
  assert.ok(mv >= 0 && dn > mv && up > dn, `${game}: move, press, release in order (${what})`);
  for (const i of [mv, dn, up]) assert.ok(near(at(log2[i])), `${game}: ${log2[i]} at the tap's point ${s.hot}`);
  assert.ok(hand > mv && hand < dn && fr(log2[hand]) < fr(log2[dn]), `${game}: the hand over it in a frame before the press (${what})`);
  assert.ok(near(at(log2[hand])), `${game}: the hand at the tap's point (${log2[hand]})`);
  if (s.clicked) assert.ok(s.clicked(after) && after !== before, `${game}: ${s.read} clicked (${before} -> ${after})`);
  assert.deepEqual(t.errors, []);
  await t.close();
  log(`${game}: ${s.scene} a tap away, then on ${s.wait}: move, hand, press, release at its point ok (${log2.filter((e) => !e.startsWith('g ')).join(' ')})`);
  if (ANIMO_TAPS[game]) await animoTaps(game);
}

// an ANIMO that is a button (a phone, riu's S21_0_WARSZTAT: "hand tap still bugged", the arrow over
// ANIMOKOTWICA after a tap; "it doesnt hover unless i start away from obj and move on it"). the workshop's things are
// ANIMOs with SETASBUTTON(TRUE,TRUE), ONFOCUSON={;} and ONCLICK=BEHADDITEMTOMENU: a click puts the thing in the pocket
// (hidden, SETASBUTTON(FALSE,FALSE)) while the pocket has room (CONDMENUSIZE, under 6), else only SNDKIESZEN plays and
// the thing stays. the dll's hand for such a button comes from CMC_Animo::onFoncusOn alone (riu 0x1002e5b0), called by
// onMouseMove (0x1002df70) on the move that enters while its focus (+0x50) is clear; onClick() (0x1002e650) ends the
// active cursor and keeps the focus, and WM_SETCURSOR answers 1 (0x100a24d1), so after a click the arrow stays over
// the thing until the pointer leaves it and comes back, for a mouse too. a CHotSpot button differs: its OnMouseMove
// (0x100277e0) begins the active cursor on every move inside (tapAway's mole). checked for a finger and a mouse:
// the tap that starts on the thing gets its move, the hand (the focus on) in a frame before the press, the press and
// the release at its point and its click; then the arrow, the thing in the pocket; back from the pocket, a tap away
// and a tap on it the same; with the pocket full the thing stays, the arrow over it, a second tap there has no hand
// before it, and after a tap away the hand comes before the press again. the finger's states are the mouse's
const ANIMO_TAPS = {
  riu: { scene: 'S21_0_WARSZTAT', thing: 'ANIMOKOTWICA', hot: [493, 439], pocket: [40, 40], away: [300, 250],
    // the six that fill the pocket
    others: { ANIMOLINA: [545, 190], ANIMOTRANZYSTOR: [705, 240], ANIMOOPONA: [560, 420], ANIMORYNNA: [40, 525], ANIMOPIECYK: [690, 470], ANIMOPRALKA: [600, 325] } },
};
async function animoTapsState(game, touch) {
  const s = ANIMO_TAPS[game];
  const t = await tab();
  if (touch) {
    await send('Emulation.setDeviceMetricsOverride', { width: 900, height: 700, deviceScaleFactor: 1, mobile: true }, t.sessionId);
    await send('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 5 }, t.sessionId);
  }
  await t.go(`?nosw&tracecursor&game=${game}&scene=${s.scene}`);
  await gameRuns(t);
  const state = (n) => t.ev(`Module.UTF8ToString(Module.ccall('bloomoo_animo_state', 'number', ['string'], [${JSON.stringify(n)}]))`);
  const shown = async (n) => (await state(n)).endsWith(' 1');
  await t.until(`Module.UTF8ToString(Module._bloomoo_scene()) === ${JSON.stringify(s.scene)} && Module.UTF8ToString(Module.ccall('bloomoo_animo_state', 'number', ['string'], [${JSON.stringify(s.thing)}])).endsWith(' 1')`, 90000, `${game}: ${s.thing} shown`);
  await sleep(8000);
  const who = touch ? 'finger' : 'mouse';
  // a tap or a hand's click at a point of the picture; what the window procedure and the drawn cursor logged for it
  const press = async ([gx, gy]) => {
    const from = await t.ev('(Module.traceLog || []).length');
    const [x, y] = await toPage(t, gx + 0.5, gy + 0.5);
    if (touch) {
      await send('Input.dispatchTouchEvent', { type: 'touchStart', touchPoints: [{ x, y }] }, t.sessionId);
      await sleep(80);
      await send('Input.dispatchTouchEvent', { type: 'touchEnd', touchPoints: [] }, t.sessionId);
    } else {
      await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y }, t.sessionId);
      await sleep(300);
      await send('Input.dispatchMouseEvent', { type: 'mousePressed', x, y, button: 'left', clickCount: 1 }, t.sessionId);
      await sleep(100);
      await send('Input.dispatchMouseEvent', { type: 'mouseReleased', x, y, button: 'left', clickCount: 1 }, t.sessionId);
      // a hand's mouse moves on after its click, a pixel and back
      await sleep(150);
      await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x: x + 1, y }, t.sessionId);
      await sleep(150);
      await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y }, t.sessionId);
    }
    await sleep(1200);
    return (await t.ev('Module.traceLog || []')).slice(from);
  };
  const at = (e) => e.split(' ')[2].split(',').map(Number);
  const fr = (e) => +e.split(' ')[3].slice(1);
  const near = (p, q) => Math.abs(p[0] - q[0]) <= 1 && Math.abs(p[1] - q[1]) <= 1;
  // the press and the release reached the window procedure at the point; with hand, the move there and the hand
  // drawn in a frame before the press's (the focus on), without, no hand at all; then the arrow drawn at the point
  const check = async (lg, pt, hand, what) => {
    const all = JSON.stringify(lg);
    const dn = lg.findIndex((e) => e.startsWith('m 513 ')), up = lg.findIndex((e) => e.startsWith('m 514 '));
    assert.ok(dn >= 0 && up > dn, `${game} ${who}, ${what}: press and release (${all})`);
    for (const i of [dn, up]) assert.ok(near(at(lg[i]), pt), `${game} ${who}, ${what}: ${lg[i]} at ${pt}`);
    const hd = lg.findIndex((e) => e.startsWith('c 2 '));
    if (hand) {
      const mv = lg.findIndex((e) => e.startsWith('m 512 '));
      assert.ok(mv >= 0 && mv < dn && near(at(lg[mv]), pt), `${game} ${who}, ${what}: the move at ${pt} before the press (${all})`);
      assert.ok(hd > mv && hd < dn && fr(lg[hd]) < fr(lg[dn]) && near(at(lg[hd]), pt), `${game} ${who}, ${what}: the hand in a frame before the press (${all})`);
    } else assert.equal(hd, -1, `${game} ${who}, ${what}: no hand (${all})`);
    // the click's EndActiveCursor: the arrow from the press's frame on
    const arrow = lg.findIndex((e, i) => i > dn && e.startsWith('c 1 '));
    if (hand) assert.ok(arrow > dn && fr(lg[arrow]) === fr(lg[dn]), `${game} ${who}, ${what}: the arrow with the press (${all})`);
    const d = await t.ev('Module.drawnCursor');
    return { drawn: d[0], at: near([d[1], d[2]], pt), thing: await shown(s.thing) };
  };
  const out = [];
  // the first touch of the scene, on the thing itself
  out.push(await check(await press(s.hot), s.hot, true, 'a tap on it'));
  assert.deepEqual(out[0], { drawn: 1, at: true, thing: false }, `${game} ${who}: ${s.thing} clicked into the pocket, the arrow drawn there`);
  // out of the pocket again (ANIMOMENU_ + its name, the first place)
  await press(s.pocket);
  assert.ok(await shown(s.thing), `${game} ${who}: ${s.thing} back from the pocket`);
  await press(s.away);
  out.push(await check(await press(s.hot), s.hot, true, 'a tap away, then on it'));
  assert.deepEqual(out[1], { drawn: 1, at: true, thing: false }, `${game} ${who}: ${s.thing} clicked into the pocket again`);
  await press(s.pocket);
  assert.ok(await shown(s.thing), `${game} ${who}: ${s.thing} back from the pocket`);
  // the pocket filled: its click only plays the pocket's sound, the thing stays
  for (const [n, p] of Object.entries(s.others)) {
    await press(p);
    assert.ok(!(await shown(n)), `${game} ${who}: ${n} into the pocket`);
  }
  out.push(await check(await press(s.hot), s.hot, true, 'the pocket full, a tap on it'));
  assert.deepEqual(out[2], { drawn: 1, at: true, thing: true }, `${game} ${who}: ${s.thing} stays, the arrow over it after its click (CMC_Animo::onClick 0x1002e650)`);
  // again where the pointer rests: the focus is still the thing's, no focus on, no hand
  out.push(await check(await press(s.hot), s.hot, false, 'a second tap there'));
  assert.deepEqual(out[3], { drawn: 1, at: true, thing: true });
  // away (the focus off) and back: the hand before the press again
  await press(s.away);
  out.push(await check(await press(s.hot), s.hot, true, 'away and back'));
  assert.deepEqual(out[4], { drawn: 1, at: true, thing: true });
  assert.deepEqual(t.errors, []);
  await t.close();
  return out;
}
async function animoTaps(game) {
  const mouse = await animoTapsState(game, false);
  const finger = await animoTapsState(game, true);
  assert.deepEqual(finger, mouse, `${game} ${ANIMO_TAPS[game].scene}: taps on an ANIMO button as a hand's clicks`);
  log(`${game}: ${ANIMO_TAPS[game].scene} ${ANIMO_TAPS[game].thing}, taps as a hand's clicks: the hand before the press, the click, the arrow after as the dll's ok`);
}

async function gameCursor(game, ids, how) {
  const touch = how === 'touch';
  const t = await tab();
  if (touch) {
    // a phone on its side big enough for the picture at a whole scale (each game pixel one on the page)
    await send('Emulation.setDeviceMetricsOverride', { width: 900, height: 700, deviceScaleFactor: 1, mobile: true }, t.sessionId);
    await send('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 5 }, t.sessionId);
  }
  if (how === 'tile') {
    await t.go('?nosw');
    await inLauncher(t);
    await sleep(1000);
    const [x, y] = await toPage(t, ...ART[game]);
    await t.click(x, y);
  } else await t.go('?nosw&game=' + game);
  await gameRuns(t);
  await sleep(2000);
  const cursors = gameCursors(game);
  const group = { 1: ids[0], 2: ids[1], 3: ids[2] };
  // before any pointer (a phone not touched yet) there is none to draw
  if (touch && how !== 'tile') assert.equal(await t.ev('Module.drawnCursor ? Module.drawnCursor[0] : 0'), 0, 'no cursor before a touch');
  for (const [gx, gy] of [[300, 250], [520, 140]]) {
    const [x, y] = await toPage(t, gx + 0.5, gy + 0.5);
    if (touch) await t.tap(x, y);
    else await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y }, t.sessionId);
    // the page's point goes to the game rounded (a touch's at a whole css pixel): a game pixel either way
    await t.until(`Module.drawnCursor && Module.drawnCursor[0] > 0 && Math.abs(Module.drawnCursor[1] - ${gx}) <= 1 && Math.abs(Module.drawnCursor[2] - ${gy}) <= 1`, 15000, `${game}'s cursor drawn at ${gx},${gy} (${how})`);
    const [, cx0, cy0] = await t.ev('Module.drawnCursor');
    if (!touch) assert.equal(await t.ev('getComputedStyle(Module.canvas).cursor'), 'none', 'the page\'s pointer hidden');
    // the shape can change (the wait cursor of a scene's load): read it on both sides of the picture taken
    let ok = false, last = '';
    for (let i = 0; i < 10 && !ok; i++) {
      await sleep(150);
      const shape = await t.ev('Module.drawnCursor[0]');
      const c = cursors[group[shape]];
      assert.ok(c, 'cursor ' + group[shape] + ' in cursors.dat');
      const px = await gamePixels(t, cx0 - c.hx, cy0 - c.hy, Math.min(c.w, 800 - cx0 + c.hx), Math.min(c.h, 600 - cy0 + c.hy));
      if ((await t.ev('Module.drawnCursor[0]')) !== shape) continue;
      let opaque = 0, wrong = 0;
      for (let cy = 0; cy < c.h && cy0 - c.hy + cy < 600; cy++)
        for (let cx = 0; cx < c.w && cx0 - c.hx + cx < 800; cx++) {
          const o = (cy * c.w + cx) * 4;
          if (!c.rgba[o + 3]) continue;
          opaque++;
          const q = px(cx0 - c.hx + cx, cy0 - c.hy + cy);
          if (Math.abs(q[0] - c.rgba[o]) > 8 || Math.abs(q[1] - c.rgba[o + 1]) > 8 || Math.abs(q[2] - c.rgba[o + 2]) > 8) wrong++;
        }
      last = `shape ${shape}: ${wrong} of ${opaque} opaque pixels not on the page`;
      ok = opaque > 50 && wrong === 0;
    }
    assert.ok(ok, `${game}'s cursor visible at ${gx},${gy} (${how}): ${last}`);
  }
  assert.deepEqual(t.errors, []);
  log(`${game}'s cursor drawn in the picture (${how}) ok`);
  await t.close();
}

// the settings: the gear opens them over the arts, a click on a row switches it, the switch is kept by this
// browser (localStorage, bloomooSettings) and read again by the next visit; the page's own share takes it at once
// a game's menu in the launcher (tilemenu.cpp, web/tilemenu.js): a right click, a mouse held and a finger held on an
// art open it and start no game; its rows, only these and in this order: playtime, last played, download save,
// load save, clear downloaded data (its size in MB). its download and load of the saves go through the save box's
// code; its clearing of the data takes a second press and never the saves
async function tileMenu() {
  const t = await tab();
  // PHONE=1: on a phone's screen (375 x 812, touch); PHONE=390x844 another phone's
  if (process.env.PHONE) {
    const [width, height] = /^\d+x\d+$/.test(process.env.PHONE) ? process.env.PHONE.split('x').map(Number) : [375, 812];
    await send('Emulation.setDeviceMetricsOverride', { width, height, deviceScaleFactor: 2, mobile: true }, t.sessionId);
    await send('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 5 }, t.sessionId);
  }
  await t.go('?nosw');
  await inLauncher(t);
  await t.ev(`localStorage.setItem('bloomooSettings', JSON.stringify(Object.assign(JSON.parse(localStorage.getItem('bloomooSettings') || '{}'),
    { 'played.rikwa': 7260, 'lastPlayed.rikwa': 1762950000 }))), 1`);
  await t.go('?nosw');
  await inLauncher(t);
  await t.until('Module.launcherSettings && Module.picture && Module.pictureShown && Module.tileMenu', 30000, 'the launcher drawn');
  const menu = () => t.ev('Module.launcherMenu ? Object.assign({}, Module.launcherMenu) : null');
  const shown = async () => { const m = await menu(); return Object.fromEntries(m.names.map((n, i) => [n, m.values[i]])); };
  const isOpen = (game) => t.until(`Module.launcherMenu && Module.launcherMenu.open && Module.launcherMenu.game === '${game}'`, 5000, game + "'s menu open");
  const closed = () => t.until('!Module.launcherMenu.open', 5000, 'the menu closed');
  const noGame = async (what) => { await sleep(400); assert.equal(await t.ev('!!self.bloomooGame || !!Module.gameMs'), false, what + ' starts no game'); };
  const rowAt = async (name) => {
    const m = await menu(), i = m.names.indexOf(name);
    assert.ok(i >= 0, 'a row ' + name);
    const r = m.rects.slice(4 + i * 4, 8 + i * 4);
    return toPage(t, r[0] + r[2] / 2, r[1] + r[3] / 2);
  };
  const press = async (name) => { const [x, y] = await rowAt(name); await t.click(x, y); };
  // SHOTS=dir: the menu's pictures there, for a look
  const shot = async (name) => {
    if (!process.env.SHOTS) return;
    await sleep(300);
    const { data } = await send('Page.captureScreenshot', { format: 'png' }, t.sessionId);
    fs.writeFileSync(path.join(process.env.SHOTS, name + '.png'), Buffer.from(data, 'base64'));
  };
  const savesRead = () => t.until('Module.tileMenu.current() && Module.tileMenu.current().files !== -1', 5000, 'the saves read');
  const value = (name, want, ms) => t.until(`(() => { const m = Module.launcherMenu, v = m.values[m.names.indexOf(${JSON.stringify(name)})]; return ${want}; })()`,
    ms || 5000, name + ': ' + want);
  // the cache's count held back until the row has been read: no size is known yet, it says "calculating...", never a blank
  // (the page keeps a cache it opened for a second: past that)
  await sleep(1100);
  await t.ev(`(() => { const o = caches.open.bind(caches); self.cacheGo = null; const hold = new Promise((r) => { self.cacheGo = () => { caches.open = o; r(); }; });
    caches.open = (n) => hold.then(() => o(n)); return 1; })()`);
  // the right button
  let [x, y] = await toPage(t, ...ART.rikwa);
  await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y }, t.sessionId);
  await send('Input.dispatchMouseEvent', { type: 'mousePressed', x, y, button: 'right', clickCount: 1 }, t.sessionId);
  await send('Input.dispatchMouseEvent', { type: 'mouseReleased', x, y, button: 'right', clickCount: 1 }, t.sessionId);
  await isOpen('rikwa');
  await noGame('a right click');
  const names = (await menu()).names;
  // and the tas tools' two rows (the launcher's entry points)
  assert.deepEqual(names, ['playtime', 'last played', 'download save', 'load save', 'clear downloaded data', 'new tas from start',
    'play tas recording...'], 'the rows: ' + JSON.stringify(names));
  await savesRead();
  await sleep(300);
  assert.equal((await shown())['clear downloaded data'], 'calculating...', 'the row before the first bytes are counted');
  assert.equal(await t.ev('Module.tileMenu.current().cacheGame'), -1, 'the count held back');
  await t.ev('self.cacheGo(), 1');
  await value('clear downloaded data', `/^clear \\d+\\.\\d MB$/.test(v)`, 20000);
  let v = await shown();
  log('menu', JSON.stringify(v));
  assert.equal(v.playtime, '2h 01m 00s');
  assert.match(v['last played'], /^2025-11-1[23] \d\d:\d\d$/);
  assert.equal(v['download save'], 'save');
  assert.equal(v['load save'], 'load');
  await shot('menu-web-first');
  // escape closes it, as the settings
  for (const type of ['keyDown', 'keyUp']) await send('Input.dispatchKeyEvent', { type, key: 'Escape', code: 'Escape', windowsVirtualKeyCode: 27 }, t.sessionId);
  await closed();
  await noGame('escape');
  // a mouse held on an art: its menu while it is still down, its lift picks nothing
  [x, y] = await toPage(t, ...ART.rikn);
  await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y }, t.sessionId);
  await send('Input.dispatchMouseEvent', { type: 'mousePressed', x, y, button: 'left', clickCount: 1 }, t.sessionId);
  await isOpen('rikn');
  await send('Input.dispatchMouseEvent', { type: 'mouseReleased', x, y, button: 'left', clickCount: 1 }, t.sessionId);
  await noGame('a held mouse');
  assert.equal(await t.ev('Module.launcherMenu.open'), true, 'the lift leaves it up');
  // the x closes it
  const m = await menu();
  [x, y] = await toPage(t, m.rects[0] + m.rects[2] / 2, m.rects[1] + m.rects[3] / 2);
  await t.click(x, y);
  await closed();
  // a finger held on an art
  await send('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 5 }, t.sessionId);
  [x, y] = await toPage(t, ...ART.riwc);
  await send('Input.dispatchTouchEvent', { type: 'touchStart', touchPoints: [{ x, y, id: 1 }] }, t.sessionId);
  await isOpen('riwc');
  await send('Input.dispatchTouchEvent', { type: 'touchEnd', touchPoints: [] }, t.sessionId);
  await noGame('a held finger');
  assert.equal(await t.ev('Module.launcherMenu.open'), true, 'the lift leaves it up');
  // a tap outside the pane closes it
  [x, y] = await toPage(t, 400, 20);
  await t.tap(x, y);
  await closed();
  await send('Emulation.setTouchEmulationEnabled', { enabled: false }, t.sessionId);
  await noGame('the taps');

  // rikwa's saves: two files written into its store as the game would, then the menu downloads them
  [x, y] = await toPage(t, ...ART.rikwa);
  const openRikwa = async () => {
    await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y }, t.sessionId);
    await send('Input.dispatchMouseEvent', { type: 'mousePressed', x, y, button: 'right', clickCount: 1 }, t.sessionId);
    await send('Input.dispatchMouseEvent', { type: 'mouseReleased', x, y, button: 'right', clickCount: 1 }, t.sessionId);
    await isOpen('rikwa');
    await savesRead();
  };
  await openRikwa();
  const slot = (v) => `FS.mkdirTree('/save-rikwa/common/save'); FS.writeFile('/save-rikwa/common/save/slot7.dta', Uint8Array.of(${v}));
    FS.writeFile('/save-rikwa/common/profile.ini', 'NAME=reksio');`;
  await t.ev(slot('1, 2, 3') + 'storeSaves(true); 1');
  await t.until('!Module.savePushing && !Module.savePending', 5000, 'the saves stored');
  for (const type of ['keyDown', 'keyUp']) await send('Input.dispatchKeyEvent', { type, key: 'Escape', code: 'Escape', windowsVirtualKeyCode: 27 }, t.sessionId);
  await closed();
  await t.until('!Module.tileMenu.mounted()', 5000, 'its store let go');
  await openRikwa();
  await value('clear downloaded data', `/^clear \\d+\\.\\d MB$/.test(v)`, 20000);
  await shot('menu-web-rikwa');
  v = await shown();
  assert.deepEqual(await t.ev('[Module.tileMenu.current().files, Module.tileMenu.current().bytes]'), [2, 14], 'the saves found');
  assert.equal(v['download save'], 'save');
  const dir = mkTemp('launcher-e2e-menu-');
  await send('Browser.setDownloadBehavior', { behavior: 'allowAndName', downloadPath: dir, browserContextId: t.browserContextId, eventsEnabled: true });
  const downloads = new Map();
  listeners.add((e) => {
    if (e.method === 'Browser.downloadWillBegin') downloads.set(e.params.guid, { name: e.params.suggestedFilename });
    if (e.method === 'Browser.downloadProgress' && e.params.state === 'completed' && downloads.has(e.params.guid)) downloads.get(e.params.guid).done = true;
  });
  await t.ev('navigator.canShare = () => false, 1');
  await t.until('Module.tileMenu.current() && !!Module.tileMenu.current().prepared', 5000, 'the zip packed');
  await press('download save');
  await value('download save', `v === 'downloaded'`);
  const t0 = Date.now();
  while (![...downloads.values()].some((d) => d.done) && Date.now() - t0 < 10000) await sleep(100);
  const [guid, got] = [...downloads.entries()].find(([, d]) => d.done) || [];
  assert.ok(got, 'a download');
  assert.match(got.name, /rikwa/, 'named after the game: ' + got.name);
  assert.equal(downloads.size, 1, 'one download for one press');
  const downloaded = path.join(dir, guid);
  // the game's play record rides in it: as the settings have it
  const Zs = require(path.join(__dirname, '../../web/saves.js'));
  const dEntries = await Zs.readZip(fs.readFileSync(downloaded));
  assert.deepEqual(Zs.playOf(dEntries), { seconds: 7260, last: 1762950000 }, 'the download has the play record');
  // the zip that comes back has another play time: the load replaces rikwa's with it
  const zip = path.join(dir, 'with-play.zip');
  fs.writeFileSync(zip, await Zs.writeZip(dEntries.filter((e) => e.name !== Zs.PLAY).map((e) => ({ name: e.name, data: e.data, date: new Date() }))
    .concat([Zs.playEntry({ seconds: 3600, last: 1762960000 }, new Date())])));
  // the saves change, then the zip comes back through the menu: a second press, as there are saves to lose
  await t.ev(slot('9') + 'storeSaves(true); 1');
  await t.until('!Module.savePushing && !Module.savePending', 5000, 'the saves stored');
  await send('Page.setInterceptFileChooserDialog', { enabled: true }, t.sessionId);
  const choosers = [];
  listeners.add((e) => { if (e.sessionId === t.sessionId && e.method === 'Page.fileChooserOpened') choosers.push(e.params.backendNodeId); });
  await press('load save');
  for (let i = 0; i < 50 && !choosers.length; i++) await sleep(100);
  assert.equal(choosers.length, 1, 'one file picker for one press');
  await send('DOM.setFileInputFiles', { files: [zip], backendNodeId: choosers.shift() }, t.sessionId);
  // the drop's own pane in the menu's place: what it is, its saves and states; nothing yet
  const pane = (want) => t.until(`(() => { const m = Module.launcherMenu; return m && m.open && ((m.title || '') + '#' + m.names.join('|') + '#' + m.values.join(' ')).indexOf(${JSON.stringify(want)}) >= 0 && m; })()`,
    20000, 'the pane shows ' + want);
  // rikwa's slot7 as its store has it, mounted for the read when the menu's mount is gone (the pane closed the menu)
  const slot7 = () => t.ev(`new Promise((res) => {
    try { return res(Array.from(FS.readFile('/save-rikwa/common/save/slot7.dta'))); } catch (e) {}
    try { FS.mkdir('/save-rikwa'); } catch (e) {}
    FS.mount(IDBFS, {}, '/save-rikwa');
    FS.syncfs(true, () => {
      let v = null;
      try { v = Array.from(FS.readFile('/save-rikwa/common/save/slot7.dta')); } catch (e) {}
      FS.unmount('/save-rikwa');
      res(v);
    });
  })`);
  let pm = await pane("replace rikwa's saves?");
  assert.deepEqual(pm.names, ['kind', 'game', 'files', 'replaces', 'import', 'cancel'], 'the drop\'s rows: ' + pm.names);
  assert.equal(pm.values[2], '2 saves, 0 states');
  assert.deepEqual(await slot7(), [9], 'nothing replaced before the yes');
  for (const type of ['keyDown', 'keyUp']) await send('Input.dispatchKeyEvent', { type, key: 'Enter', code: 'Enter', windowsVirtualKeyCode: 13 }, t.sessionId);
  pm = await pane('saves replaced#saves#loaded 2 files, 0 states');
  assert.deepEqual([pm.names, pm.values], [['saves'], ['loaded 2 files, 0 states']], 'the replaced pane');
  assert.equal(choosers.length, 0, 'the yes asks for no file');
  assert.deepEqual(await slot7(), [1, 2, 3], 'the saves loaded back');
  await t.until('!(Module.launcherMenu && Module.launcherMenu.open)', 6000, 'the replaced pane gone by itself');
  // and rikwa's play time from it, the engine's row too; rikn's as it was
  await openRikwa();
  await value('playtime', `v === '1h 00m 00s'`, 5000);
  const ps = await t.ev(`JSON.parse(localStorage.getItem('bloomooSettings'))`);
  assert.deepEqual([ps['played.rikwa'], ps['lastPlayed.rikwa']], [3600, 1762960000], 'the zip\'s play time');
  assert.ok(!(await t.ev(`(() => { try { FS.stat('/save-rikwa/.bloomoo-play'); return true; } catch (e) { return false; } })()`)), 'no record in the store');
  // a zip of another game is refused in the pane, in the menu's words
  const other = path.join(dir, 'other.zip');
  fs.writeFileSync(other, Buffer.from(await t.ev(`BloomooSaves.writeZip([{ name: BloomooSaves.MARK, data: new TextEncoder().encode('rikn'), date: new Date() },
    { name: 'a.dta', data: Uint8Array.of(5), date: new Date() }]).then((z) => btoa(String.fromCharCode.apply(null, z)))`), 'base64'));
  await sleep(1600);
  await press('load save');
  for (let i = 0; i < 50 && !choosers.length; i++) await sleep(100);
  await send('DOM.setFileInputFiles', { files: [other], backendNodeId: choosers.shift() }, t.sessionId);
  pm = await pane('that is a save of another game.');
  assert.ok(!pm.names.includes('import'), 'no import in a refusal');
  for (const type of ['keyDown', 'keyUp']) await send('Input.dispatchKeyEvent', { type, key: 'Escape', code: 'Escape', windowsVirtualKeyCode: 27 }, t.sessionId);
  await t.until('!(Module.launcherMenu && Module.launcherMenu.open)', 6000, 'the refusal closed');
  assert.deepEqual(await slot7(), [1, 2, 3], 'the saves as they were');
  await openRikwa();

  // the downloaded data: one file of this game, one of another, one they share. in the first cache, where all of it
  // was before each folder had a cache of its own: still counted, still cleared
  await t.ev(`caches.open('data-files-2').then((c) => Promise.all([c.put('data/rikwa/menutest.bin?h=1', new Response(new Uint8Array(5000))),
    c.put('data/rikn/menutest.bin?h=2', new Response(new Uint8Array(3000))), c.put('data/shared/menutest.bin?h=3', new Response(new Uint8Array(100)))]))`);
  for (const type of ['keyDown', 'keyUp']) await send('Input.dispatchKeyEvent', { type, key: 'Escape', code: 'Escape', windowsVirtualKeyCode: 27 }, t.sessionId);
  await closed();
  await openRikwa();
  await value('clear downloaded data', `/^clear \\d+\\.\\d MB$/.test(v)`, 20000);
  // put behind the size record's back: the count behind the row sets it right
  await t.until('Module.tileMenu.current().cacheGame >= 5000', 10000, 'the files the record never saw counted');
  const cached = (p) => t.ev(`caches.open('data-files-2').then((c) => c.match(${JSON.stringify(p)})).then((r) => !!r)`);
  v = await shown();
  log('data', v['clear downloaded data']);
  // this game's 5000 bytes are counted: the page's own count of them, the row the same in MB with one decimal
  const counted = await t.ev('Module.tileMenu.current().cacheGame');
  assert.ok(counted >= 5000, 'counted: ' + counted);
  assert.equal(v['clear downloaded data'], 'clear ' + (counted / 1048576).toFixed(1) + ' MB');
  await press('clear downloaded data');
  await value('clear downloaded data', `v === 'press again to clear'`);
  await shot('menu-web-confirm');
  assert.equal(await cached('data/rikwa/menutest.bin?h=1'), true, 'nothing cleared at the first press');
  await press('clear downloaded data');
  await value('clear downloaded data', `v === 'cleared'`);
  assert.equal(await cached('data/rikwa/menutest.bin?h=1'), false, "this game's data gone");
  assert.equal(await cached('data/rikn/menutest.bin?h=2'), true, "another game's stays");
  assert.equal(await cached('data/shared/menutest.bin?h=3'), true, 'what they share stays');
  // its size again once the answer has shown
  await value('clear downloaded data', `/^clear \\d+\\.\\d MB$/.test(v)`, 10000);
  assert.equal(await cached('data/rikwa/index.txt'), await t.ev(`caches.open('data-files-2').then((c) => c.keys()).then((k) => k.some((r) => /data\\/rikwa\\/index\\.txt/.test(r.url)))`), 'indexes stay');
  // the saves untouched, in the store too
  assert.deepEqual(await t.ev(`Array.from(FS.readFile('/save-rikwa/common/save/slot7.dta'))`), [1, 2, 3], 'the saves stay');
  for (const type of ['keyDown', 'keyUp']) await send('Input.dispatchKeyEvent', { type, key: 'Escape', code: 'Escape', windowsVirtualKeyCode: 27 }, t.sessionId);
  await closed();
  await openRikwa();
  assert.deepEqual(await t.ev('[Module.tileMenu.current().files, Module.tileMenu.current().bytes]'), [2, 14], 'the saves still in their store');
  for (const type of ['keyDown', 'keyUp']) await send('Input.dispatchKeyEvent', { type, key: 'Escape', code: 'Escape', windowsVirtualKeyCode: 27 }, t.sessionId);
  await closed();
  // a clear whose count comes back after the menu closed (an iphone: the game was
  // started right after the clear and the count wrote into the closed menu)
  await openRikwa();
  await t.ev(`window.openWas = caches.open; caches.open = (n) => new Promise((r) => setTimeout(r, 700)).then(() => window.openWas.call(caches, n));
    Module.tileMenu.act('clearGame'); 1`);
  for (const type of ['keyDown', 'keyUp']) await send('Input.dispatchKeyEvent', { type, key: 'Escape', code: 'Escape', windowsVirtualKeyCode: 27 }, t.sessionId);
  await closed();
  await new Promise((r) => setTimeout(r, 2000));
  await t.ev(`caches.open = window.openWas; 1`);
  assert.deepEqual(t.errors, [], 'nothing thrown by a count after the close');
  // and the game starts with them, its store mounted as before
  [x, y] = await toPage(t, ...ART.rikwa);
  await t.click(x, y);
  await gameRuns(t);
  assert.deepEqual(await t.ev(`Array.from(FS.readFile(Module.saveDir + '/common/save/slot7.dta'))`), [1, 2, 3], 'the game has them');
  assert.deepEqual(t.errors, []);
  await t.close();
}

// the settings' last rows, save all data and load all data (datamenu.cpp, web/tilemenu.js Module.dataMenu): every
// game's saves, the settings and the play records in one zip, handed over at the press; a load of it is checked whole
// first, asks for a second press and then puts back the saves, the settings and the play records. a zip that is
// wrong anywhere writes nothing; a game's own zip is no all data zip and is refused, nothing written
// escape in the launcher: it opens the settings and closes them again, § and ` as escape the same,
// and never closes or reloads anything; the web's settings have no "exit game" row (the desktop's last one)
// the settings' "show downloading files": a row of the web's on every device, on by default, kept with
// the others; off, the page's top left corner (#dl) names no file on its way while one streams, at once and over a
// visit; on again, it does
async function showDownloads() {
  for (const touch of [false, true]) {
    const what = touch ? 'touch' : 'desktop';
    const t = await tab();
    await send('Emulation.setDeviceMetricsOverride', touch ? { width: 900, height: 700, deviceScaleFactor: 2, mobile: true } : { width: 1000, height: 700, deviceScaleFactor: 1, mobile: false }, t.sessionId);
    if (touch) await send('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 5 }, t.sessionId);
    await t.go('?nosw');
    await t.ev(`localStorage.removeItem('bloomooSettings'), 1`);
    await t.go('?nosw');
    await inLauncher(t);
    await t.until('Module.launcherSettings && Module.picture && Module.pictureShown', 30000, 'the launcher drawn');
    assert.equal(await t.ev('Module.touchScreen()'), touch, what + ': the device');
    const g = (await t.ev('Module.launcherSettings.rects')).slice(0, 4);
    let [x, y] = await toPage(t, g[0] + g[2] / 2, g[1] + g[3] / 2);
    touch ? await t.tap(x, y) : await t.click(x, y);
    await t.until('Module.launcherSettings.open', 3000, what + ': the settings open');
    let v = await shownRows(t);
    assert.equal(v['show downloading files'], 'on', what + ': the row, on by default: ' + Object.keys(v));
    // a file on its way as the page hears of one (the service worker's or the bundle's report, index.html bloomooDl)
    // with the game's first picture up: the corner names it, or not
    const corner = async (on) => {
      await t.ev(`(self.bloomooDl('e2e', 'rikn/e2e/streamed.ann', 10, 100), 1)`);
      await sleep(150);
      const c = await t.ev(`(() => { const e = document.getElementById('dl'); return { shown: getComputedStyle(e).display !== 'none', text: e.textContent }; })()`);
      await t.ev(`(self.bloomooDl('e2e', 'rikn/e2e/streamed.ann', 0, 0, true), 1)`);
      if (on) assert.ok(c.shown && /streamed\.ann/.test(c.text), what + ': the corner names the file: ' + JSON.stringify(c));
      else assert.ok(!c.shown, what + ': no file in the corner: ' + JSON.stringify(c));
      return c;
    };
    await corner(true);
    [x, y] = await rowSpot(t, 'show downloading files');
    touch ? await t.tap(x, y) : await t.click(x, y);
    await t.until(`Module.launcherSettings.values[Module.launcherSettings.names.indexOf('show downloading files')] === 'off'`, 3000, what + ': the row off');
    assert.equal(await t.ev(`JSON.parse(localStorage.getItem('bloomooSettings')).showDownloads`), 0, what + ': kept with the settings');
    await corner(false);
    // over a visit, into a game: the game's own streaming names nothing either
    await t.go('?nosw&game=rikn');
    await t.until('Module.realPicture && Module.gameMs > 500', 120000, what + ': rikn running');
    const seen = await t.ev(`new Promise((res) => {
      let any = false; const t0 = performance.now();
      const f = () => { if (getComputedStyle(document.getElementById('dl')).display !== 'none') any = true; performance.now() - t0 < 3000 ? requestAnimationFrame(f) : res(any); };
      requestAnimationFrame(f);
    })`);
    assert.equal(seen, false, what + ': the corner stayed empty in the game');
    await corner(false);
    await t.close();
    log(what + ': show downloading files on by default, off hides the corner');
  }
}

async function launcherEsc() {
  const t = await tab();
  await send('Emulation.setDeviceMetricsOverride', { width: 1000, height: 700, deviceScaleFactor: 1, mobile: false }, t.sessionId);
  await t.go('?nosw');
  await inLauncher(t);
  await t.until('Module.launcherSettings && Module.picture && Module.pictureShown', 30000, 'the launcher drawn');
  assert.equal(await t.ev('Module.launcherSettings.open'), false, 'the settings closed at first');
  await t.ev('self.__sameLauncher = 1');
  const keys = [['Escape', 'Escape', 27], ['`', 'Backquote', 192], ['§', 'IntlBackslash', 226], ['Escape', 'Escape', 27]];
  let open = false;
  for (const [key, code, vk] of keys) {
    for (const type of ['keyDown', 'keyUp']) await send('Input.dispatchKeyEvent', { type, key, code, windowsVirtualKeyCode: vk }, t.sessionId);
    open = !open;
    await t.until(`Module.launcherSettings.open === ${open}`, 3000, `${code}: the settings ${open ? 'open' : 'closed'}`);
    if (open) {
      const names = await t.ev('Module.launcherSettings.names');
      assert.ok(!names.includes('exit game'), 'no exit row on the web: ' + names);
    }
  }
  await sleep(300);
  assert.equal(await t.ev('self.__sameLauncher === 1 && !Module.gameMs && !!Module.launcherSettings'), true, 'the same page, the launcher still up');
  await t.close();
  log('launcher escape ok');
}

async function dataRows() {
  const Z = require(path.join(__dirname, '../../web/saves.js'));
  const t = await tab();
  // PHONE=390x844: on a phone's screen, with touch (the rows' look there)
  if (process.env.PHONE) {
    const [width, height] = /^\d+x\d+$/.test(process.env.PHONE) ? process.env.PHONE.split('x').map(Number) : [375, 812];
    await send('Emulation.setDeviceMetricsOverride', { width, height, deviceScaleFactor: 2, mobile: true }, t.sessionId);
    await send('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 5 }, t.sessionId);
  }
  await t.go('?nosw');
  await inLauncher(t);
  await t.until('Module.launcherSettings && Module.picture && Module.pictureShown && Module.dataMenu', 30000, 'the launcher drawn');
  // a game's store, written and read as the game would have it (an idbfs mount of its own, gone again after)
  const store = (dir, files) => t.ev(`new Promise((res, rej) => {
    try { FS.mkdir('${dir}'); } catch (e) {}
    FS.mount(IDBFS, {}, '${dir}');
    FS.syncfs(true, (err) => {
      if (err) return rej(err);
      const files = ${JSON.stringify(files)}, out = {};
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
  const settingsNow = () => t.ev(`JSON.parse(localStorage.getItem('bloomooSettings') || '{}')`);
  await store('/save-rikn', { 'common/save/slot1.dta': [1, 2], 'common/profile.ini': [65] });
  await store('/save-rikwa', { 'profile.ini': [66, 67] });
  await store('/save-risp', { 'common/save/gra.dta': [5, 6, 7] });
  await t.ev(`localStorage.setItem('bloomooSettings', JSON.stringify(Object.assign(JSON.parse(localStorage.getItem('bloomooSettings') || '{}'),
    { aliasing: 1, aliasingSet: 1, haptics: 0, 'played.rikn': 100, 'lastPlayed.rikn': 1762950000 }))), 1`);
  await t.go('?nosw');
  await inLauncher(t);
  await openSettings(t);
  const names = await t.ev('Module.launcherSettings.names');
  // the tas row (play tas recording...) between the data rows and the disc row (the launcher's esc menu)
  assert.deepEqual(names.slice(-4), ['save all data', 'load all data', 'play tas recording...', 'load custom iso'], 'the data rows at the bottom, the tas row, the disc row under them: ' + names);
  let v = await shownRows(t);
  assert.equal(v['save all data'], 'save');
  assert.equal(v['load all data'], 'load');
  const aliasingWas = v.aliasing;
  if (process.env.SHOTS) {
    await sleep(300);
    const { data } = await send('Page.captureScreenshot', { format: 'png' }, t.sessionId);
    fs.writeFileSync(path.join(process.env.SHOTS, 'settings-data-web' + (process.env.PHONE ? '-' + process.env.PHONE : '') + '.png'), Buffer.from(data, 'base64'));
  }
  // the values in the buttons' colour (0xffd060 in 16 bits), as the other rows'. by its hue: a phone's picture, smaller
  // than 800 x 600, blends the thin letters into the pane, so no pixel keeps the full colour there
  {
    const s = await t.ev('Module.launcherSettings'), i = names.indexOf('save all data'), r = s.rects.slice(8 + i * 4, 12 + i * 4);
    const px = await gamePixels(t, r[0], r[1], r[2], r[3]);
    let yellow = 0;
    for (let y = r[1]; y < r[1] + r[3]; y++) for (let x = r[0] + r[2] / 2; x < r[0] + r[2]; x++) { const p = px(x, y); if (p[0] > p[2] + 60 && p[1] > p[2] + 30 && p[0] + 12 >= p[1]) yellow++; }
    assert.ok(yellow > 10, 'the value in the buttons\' colour: ' + yellow);
  }
  // the press hands over the zip made when the settings opened
  const press = async (name) => {
    const [x, y] = await rowSpot(t, name);
    if (process.env.PHONE) await t.tap(x, y);
    else await t.click(x, y);
  };
  const value = (name, want, ms) => t.until(`(() => { const m = Module.launcherSettings, v = m.values[m.names.indexOf(${JSON.stringify(name)})]; return ${want}; })()`,
    ms || 5000, name + ': ' + want);
  const dir = mkTemp('launcher-e2e-data-');
  await send('Browser.setDownloadBehavior', { behavior: 'allowAndName', downloadPath: dir, browserContextId: t.browserContextId, eventsEnabled: true });
  const downloads = new Map();
  listeners.add((e) => {
    if (e.method === 'Browser.downloadWillBegin') downloads.set(e.params.guid, { name: e.params.suggestedFilename });
    if (e.method === 'Browser.downloadProgress' && e.params.state === 'completed' && downloads.has(e.params.guid)) downloads.get(e.params.guid).done = true;
  });
  await t.ev('navigator.canShare = () => false, 1');
  await t.until('Module.dataMenu.current() && !!Module.dataMenu.current().prepared', 10000, 'the zip packed');
  await press('save all data');
  await value('save all data', `v === 'downloaded'`);
  const t0 = Date.now();
  while (![...downloads.values()].some((d) => d.done) && Date.now() - t0 < 10000) await sleep(100);
  const [guid, got] = [...downloads.entries()].find(([, d]) => d.done) || [];
  assert.ok(got, 'a download');
  assert.match(got.name, /^reksio-save-\d{4}-\d{2}-\d{2}_\d{2}-\d{2}-\d{2}\.zip$/, 'named: ' + got.name);
  assert.equal(downloads.size, 1, 'one download for one press');
  const zip = path.join(dir, guid);
  // the layout
  const entries = await Z.readZip(fs.readFileSync(zip));
  const byName = Object.fromEntries(entries.map((e) => [e.name, e.data]));
  log('data zip', Object.keys(byName).join(' '));
  assert.equal(new TextDecoder().decode(byName['.bloomoo-game']), 'all');
  const manifest = JSON.parse(new TextDecoder().decode(byName['bloomoo-data.json']));
  assert.equal(manifest.format, 'bloomoo-data');
  assert.equal(manifest.version, 1);
  assert.ok(['rikn', 'rikwa', 'riwc', 'ric', 'riu', 'risp'].every((g) => manifest.games.includes(g)), 'every game listed: ' + manifest.games);
  assert.deepEqual(Array.from(byName['saves/rikn/common/save/slot1.dta']), [1, 2]);
  assert.deepEqual(Array.from(byName['saves/rikwa/profile.ini']), [66, 67]);
  assert.deepEqual(Array.from(byName['saves/risp/common/save/gra.dta']), [5, 6, 7], "risp's saves too");
  assert.match(new TextDecoder().decode(byName['settings.ini']), /^aliasing=1$/m);
  assert.doesNotMatch(new TextDecoder().decode(byName['settings.ini']), /played/);
  assert.match(new TextDecoder().decode(byName['stats.ini']), /^played\.rikn=100$/m);
  assert.ok(!Object.keys(byName).some((n) => /^data\/|cache/i.test(n)), 'no cache, no downloaded data');

  // all of it changes, then the zip comes back
  await press('background pause');
  await t.until(`(() => { const s = Module.launcherSettings; return s.values[s.names.indexOf('background pause')] === 'off'; })()`, 3000, 'a setting changed');
  for (const type of ['keyDown', 'keyUp']) await send('Input.dispatchKeyEvent', { type, key: 'Escape', code: 'Escape', windowsVirtualKeyCode: 27 }, t.sessionId);
  await t.until('!Module.launcherSettings.open', 3000, 'closed');
  await store('/save-rikn', { 'common/save/slot1.dta': [9], 'extra.dta': [7] });
  await store('/save-rikwa', {});
  await store('/save-risp', {});
  await t.ev(`localStorage.setItem('bloomooSettings', JSON.stringify(Object.assign(JSON.parse(localStorage.getItem('bloomooSettings')), { aliasing: 3, 'played.rikn': 5, 'played.riwc': 9 }))), 1`);
  await t.go('?nosw');
  await inLauncher(t);
  await openSettings(t);
  await t.until('Module.dataMenu.current() && !!Module.dataMenu.current().prepared', 10000, 'the zip packed');
  await send('Page.setInterceptFileChooserDialog', { enabled: true }, t.sessionId);
  const choosers = [];
  listeners.add((e) => { if (e.sessionId === t.sessionId && e.method === 'Page.fileChooserOpened') choosers.push(e.params.backendNodeId); });
  // the picked file goes to the drop's own pane: the settings close, the pane (Module.launcherMenu)
  // says what it is; enter loads, escape cancels; after a load "saves replaced", gone by itself
  const pick = async (file) => {
    if (!(await t.ev('Module.launcherSettings.open'))) {
      await openSettings(t);
      await t.until('Module.dataMenu.current() && !Module.dataMenu.current().busy', 10000, 'the settings up');
    }
    await sleep(1600);
    await press('load all data');
    for (let i = 0; i < 50 && !choosers.length; i++) await sleep(100);
    assert.equal(choosers.length, 1, 'one file picker for one press');
    await send('DOM.setFileInputFiles', { files: [file], backendNodeId: choosers.shift() }, t.sessionId);
  };
  const keyDown = async (k) => {
    const code = { Enter: 13, Escape: 27 }[k];
    for (const type of ['keyDown', 'keyUp']) await send('Input.dispatchKeyEvent', { type, key: k, code: k, windowsVirtualKeyCode: code }, t.sessionId);
  };
  const pane = (want) => t.until(`(() => { const m = Module.launcherMenu; return m && m.open && ((m.title || '') + '#' + m.names.join('|') + '#' + m.values.join(' ')).indexOf(${JSON.stringify(want)}) >= 0 && m; })()`,
    20000, 'the pane shows ' + want);
  const paneGone = () => t.until('!(Module.launcherMenu && Module.launcherMenu.open)', 6000, 'the pane gone');
  const unchanged = async (what) => {
    assert.deepEqual(await store('/save-rikn'), { 'common/save/slot1.dta': [9], 'extra.dta': [7] }, what + ': rikn as it was');
    assert.deepEqual(await store('/save-rikwa'), {}, what + ': rikwa as it was');
    const s = await settingsNow();
    assert.deepEqual([s.aliasing, s['played.rikn'], s['played.riwc']], [3, 5, 9], what + ': the settings as they were');
  };
  // a zip wrong in one entry, a manifest of a newer version, a zip that is no zip: refused in the pane, nothing written
  const write = async (name, list) => {
    const p = path.join(dir, name);
    fs.writeFileSync(p, await Z.writeZip(list.map(([n, d]) => ({ name: n, data: typeof d === 'string' ? new TextEncoder().encode(d) : Uint8Array.from(d), date: new Date() }))));
    return p;
  };
  const good = [['.bloomoo-game', 'all'], ['bloomoo-data.json', '{"format":"bloomoo-data","version":1,"games":["rikn"]}'], ['settings.ini', 'aliasing=0\n'], ['stats.ini', ''],
    ['saves/rikn/a.dta', [1]]];
  for (const [name, list, want] of [
    ['stray.zip', good.concat([['elsewhere/x.dta', [1]]]), 'is not part of it'],
    ['unlisted.zip', good.concat([['saves/riwc/x.dta', [1]]]), 'does not list'],
    ['newer.zip', good.map(([n, d]) => [n, n === 'bloomoo-data.json' ? '{"format":"bloomoo-data","version":2,"games":["rikn"]}' : d]), 'newer version'],
    ['nosettings.zip', good.filter(([n]) => n !== 'settings.ini'), 'no settings.ini'],
  ]) {
    await pick(await write(name, list));
    const m = await pane(want);
    assert.ok(!m.names.includes('load'), name + ': no load in a refusal: ' + m.names);
    await keyDown('Escape');
    await paneGone();
    await unchanged(name);
  }
  const broken = path.join(dir, 'broken.zip');
  const b = fs.readFileSync(zip);
  fs.writeFileSync(broken, b.subarray(0, b.length - 10));
  await pick(broken);
  await pane('not an all-data save');
  await keyDown('Escape');
  await paneGone();
  await unchanged('a damaged zip');
  // the good one: the pane first, each game's saves and states on a line, no discs line; escape writes nothing
  await pick(zip);
  let m = await pane('load all data?');
  assert.ok(!m.names.includes('discs'), 'no discs line: ' + m.names);
  assert.equal(m.values[m.names.indexOf('rikn')], '2 saves, 0 states', 'rikn: ' + m.values);
  assert.equal(m.values[m.names.indexOf('rikwa')], '1 save, 0 states', 'rikwa: ' + m.values);
  await keyDown('Escape');
  await paneGone();
  await unchanged('escaped');
  await pick(zip);
  await pane('load all data?');
  await keyDown('Enter');
  // (on the page its row says "loading..." until the page has written it all)
  m = await pane('saves replaced#saves#loaded 4 files, 0 states');
  assert.deepEqual(m.names, ['saves'], 'the replaced pane: its one row, no close row: ' + m.names);
  const shownAt = Date.now();
  await paneGone();
  const gone = Date.now() - shownAt;
  assert.ok(gone > 1500 && gone < 5000, 'gone by itself at about 2.5 s: ' + gone);
  assert.equal(choosers.length, 0, 'no second file picker');
  assert.deepEqual(await store('/save-rikn'), { 'common/profile.ini': [65], 'common/save/slot1.dta': [1, 2] }, "rikn's saves back, the newer file gone");
  assert.deepEqual(await store('/save-rikwa'), { 'profile.ini': [66, 67] }, "rikwa's back");
  assert.deepEqual(await store('/save-risp'), { 'common/save/gra.dta': [5, 6, 7] }, "risp's back");
  const s = await settingsNow();
  assert.deepEqual([s.aliasing, s.haptics, s.pauseUnfocused, s['played.rikn'], s['lastPlayed.rikn'], s['played.riwc']], [1, 0, 1, 100, 1762950000, undefined], 'the settings and play records back');
  // at once: the engine took them (the aliasing row, the page's haptics)
  await openSettings(t);
  await t.until(rowShows('aliasing', aliasingWas), 3000, 'the engine has them');
  // a game's own zip (rikwa's, then rikn's): the game's pane, "replace <game>'s saves only"; enter replaces that
  // game's saves alone, the replaced pane closed by a key: the other games', the discs', the settings stay
  await store('/save-rikwa-disc-45f53c61-3d4ab6e9b1528f6a', { 'common/save/slot0.dta': [44] });
  const settingsBefore = JSON.stringify(await settingsNow());
  const rikwaZip = await write('rikwa-save-20261112-1200.zip', [['.bloomoo-game', 'rikwa'], ['profile.ini', [70]]]);
  const riknZip = await write('rikn-save-20261112-1201.zip', [['.bloomoo-game', 'rikn'], ['common/save/slot1.dta', [42]]]);
  const plainZip = await write('rikwa-save-20261112-1202.zip', [['profile.ini', [71]]]);
  await pick(plainZip);
  await pane('not an all-data save');
  await keyDown('Escape');
  await paneGone();
  let rikwaNow = { 'profile.ini': [66, 67] }, riknNow = { 'common/profile.ini': [65], 'common/save/slot1.dta': [1, 2] };
  for (const [z, game, files] of [[rikwaZip, 'rikwa', { 'profile.ini': [70] }], [riknZip, 'rikn', { 'common/save/slot1.dta': [42] }]]) {
    await pick(z);
    m = await pane("replace " + game + "'s saves only");
    assert.equal(m.values[m.names.indexOf('files')], '1 save', game + ': a zip of before says no states');
    assert.deepEqual(await store('/save-' + game), game === 'rikwa' ? rikwaNow : riknNow, game + ': nothing written before the yes');
    await keyDown('Enter');
    m = await pane('loaded 1 file');
    await keyDown('Escape');
    await paneGone();
    if (game === 'rikwa') rikwaNow = files;
    else riknNow = files;
    assert.deepEqual(await store('/save-rikwa'), rikwaNow, game + ': rikwa');
    assert.deepEqual(await store('/save-rikn'), riknNow, game + ': rikn');
    assert.deepEqual(await store('/save-risp'), { 'common/save/gra.dta': [5, 6, 7] }, game + ': risp left');
    assert.deepEqual(await store('/save-rikwa-disc-45f53c61-3d4ab6e9b1528f6a'), { 'common/save/slot0.dta': [44] }, game + ': the disc store left');
    assert.equal(JSON.stringify(await settingsNow()), settingsBefore, game + ': the settings and play records left');
  }
  await openSettings(t);
  for (const type of ['keyDown', 'keyUp']) await send('Input.dispatchKeyEvent', { type, key: 'Escape', code: 'Escape', windowsVirtualKeyCode: 27 }, t.sessionId);
  await t.until('!Module.launcherSettings.open', 3000, 'closed');
  assert.deepEqual(t.errors, []);
  await t.close();
  log('data rows ok');
}

// the time played survives a tab that goes without a word: rikn runs about 15 s, then its renderer process is
// killed (kill -9 from here: no pagehide, no visibilitychange, nothing of the page runs again). the next visit's settings hold
// the last checkpoint (every 10 s of play, playtime.h) and the start as last played
// the clear row's value while a game's menu is up (null: none up), that menu opened by the right button, the row pressed
const clearValue = (t) => t.ev(`(() => { const m = Module.launcherMenu; return m && m.open ? m.values[m.names.indexOf('clear downloaded data')] : null; })()`);
async function openMenu(t, game) {
  const [x, y] = await toPage(t, ...ART[game]);
  await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y }, t.sessionId);
  await send('Input.dispatchMouseEvent', { type: 'mousePressed', x, y, button: 'right', clickCount: 1 }, t.sessionId);
  await send('Input.dispatchMouseEvent', { type: 'mouseReleased', x, y, button: 'right', clickCount: 1 }, t.sessionId);
  await t.until(`Module.launcherMenu && Module.launcherMenu.open && Module.launcherMenu.game === '${game}'`, 5000, game + "'s menu");
}
async function closeMenu(t) {
  for (const type of ['keyDown', 'keyUp']) await send('Input.dispatchKeyEvent', { type, key: 'Escape', code: 'Escape', windowsVirtualKeyCode: 27 }, t.sessionId);
  await t.until('!Module.launcherMenu.open', 3000, 'closed');
}
async function pressClear(t) {
  const m = await t.ev('Object.assign({}, Module.launcherMenu)'), i = m.names.indexOf('clear downloaded data'), r = m.rects.slice(4 + i * 4, 8 + i * 4);
  const [px, py] = await toPage(t, r[0] + r[2] / 2, r[1] + r[3] / 2);
  await t.click(px, py);
}
const mbOf = (n) => 'clear ' + (n / 1048576).toFixed(1) + ' MB';

// a game's clear row while its data is counted for the first time (no size record yet): "calculating..." before
// the first bytes show, then the running total going up. with the record the size is there at once; a clear pressed
// (twice) while the count behind it runs says "clearing...", then "cleared" for its time, and the count that was
// running never puts its old size back
async function clearRow() {
  const t = await tab();
  await t.go('?nosw');
  await inLauncher(t);
  await t.until('Module.launcherSettings && Module.picture && Module.pictureShown && Module.tileMenu', 30000, 'the launcher drawn');
  // in the first cache, as files cached before each folder had its own were (cacheSize has the folders' caches)
  const N = 48, SIZE = 100 * 1024;
  await t.ev(`caches.open('data-files-2').then((c) => Promise.all(Array.from({ length: ${N} }, (_, i) => c.put('data/rikwa/cleartest' + i + '.bin?h=' + i, new Response(new Uint8Array(${SIZE})))))).then(() => 1)`);
  // the count's reads of these files slowed down, so it is seen on its way
  await t.ev(`(() => { const m = Cache.prototype.match; self.matchDelay = 250;
    Cache.prototype.match = function (u, o) { const w = /cleartest/.test(String(u && u.url || u)) ? self.matchDelay : 0; return new Promise((r) => setTimeout(r, w)).then(() => m.call(this, u, o)); };
    return 1; })()`);
  const row = () => clearValue(t);
  const mb = (v) => { const m = /^clear (\d+\.\d) MB$/.exec(v || ''); return m ? +m[1] : null; };
  await openMenu(t, 'rikwa');
  // the row as it goes, until the whole is counted
  const seen = [];
  const t0 = Date.now();
  for (;;) {
    const v = await row();
    if (seen[seen.length - 1] !== v) seen.push(v);
    if ((await t.ev('Module.tileMenu.current().cacheGame')) >= N * SIZE && mb(v) >= (N * SIZE) / 1048576 - 0.05) break;
    assert.ok(Date.now() - t0 < 20000, 'the count ends: ' + seen.join(' / '));
    await sleep(40);
  }
  log('clear row while counting:', seen.join(' / '));
  assert.equal(seen[0], 'calculating...', 'before the first bytes');
  const sizes = seen.slice(1).map(mb);
  assert.ok(sizes.every((s) => s !== null && s > 0), 'then always "clear N.N MB", never 0.0: ' + seen.join(' / '));
  for (let i = 1; i < sizes.length; i++) assert.ok(sizes[i] >= sizes[i - 1], 'it only grows: ' + seen.join(' / '));
  assert.ok(sizes.filter((s) => s < sizes[sizes.length - 1]).length >= 1, 'seen on its way up: ' + seen.join(' / '));
  await t.until(`BloomooCacheSize.read().then((r) => r && r.dirs.rikwa === ${N * SIZE})`, 5000, 'the count made the size record');
  // the menu again: the size at once from the record, the count behind it slower still
  await closeMenu(t);
  await t.ev('self.matchDelay = 700, 1');
  await openMenu(t, 'rikwa');
  await sleep(300);
  assert.equal(await row(), mbOf(N * SIZE), 'the whole size while the count has read nothing yet');
  // a clear in the middle of that count
  await pressClear(t);
  await t.until(`Module.launcherMenu.values[Module.launcherMenu.names.indexOf('clear downloaded data')] === 'press again to clear'`, 3000, 'press again to clear');
  await pressClear(t);
  await t.until(`Module.launcherMenu.values[Module.launcherMenu.names.indexOf('clear downloaded data')] === 'cleared'`, 5000, 'cleared');
  const left = await t.ev(`caches.open('data-files-2').then((c) => c.keys()).then((k) => k.filter((r) => /cleartest/.test(r.url)).length)`);
  assert.equal(left, 0, 'the data gone');
  // "cleared" for its time while the old count runs out and the new one goes, then the size of what is left
  const t1 = Date.now();
  while (Date.now() - t1 < 3000) {
    assert.equal(await row(), 'cleared', 'cleared stays for its time');
    await sleep(100);
  }
  await t.until(`/^clear \\d+\\.\\d MB$/.test(Module.launcherMenu.values[Module.launcherMenu.names.indexOf('clear downloaded data')])`, 5000, 'the size again');
  await sleep(500);
  const after = await t.ev('Module.tileMenu.current().cacheGame');
  assert.ok(after >= 0 && after < SIZE, 'the old count put back nothing: ' + after);
  assert.equal(await row(), mbOf(after));
  assert.deepEqual(t.errors, []);
  await t.close();
  log('clear row ok');
}

// the clear row's size from the cache's size record (web/cachesize.js): files brought through the worker and by the
// page are in it as they are cached, so the row has its final size as the menu opens, the true bytes; a record that
// is wrong or gone is set right by the count behind the row; a clear says "clearing..." at the press and "cleared"
// only once the files are gone, and leaves the record at nothing for that game
async function cacheSize() {
  const t = await tab();
  await t.go('');
  await inLauncher(t);
  await t.until('Module.launcherSettings && Module.picture && Module.pictureShown && Module.tileMenu && navigator.serviceWorker.controller', 30000, 'the launcher drawn, under the worker');
  const index = fs.readFileSync(path.join(DIST, 'data/rikwa/index.txt'), 'utf8').split('\n').map((l) => l.split('\t'))
    .filter((c) => c.length >= 4 && /^[\w\/.-]+$/.test(c[1]) && +c[2] > 0)
    // a stored file once, however many names the game has for it
    .filter((c, i, l) => l.findIndex((o) => o[1] === c[1]) === i);
  const own = index.filter((c) => c[1].startsWith('rikwa/')), first = own.slice(0, 40), later = own[40], shared = index.filter((c) => c[1].startsWith('shared/')).slice(0, 5);
  const sum = (l) => l.reduce((n, c) => n + +c[2], 0);
  const urls = (l) => JSON.stringify(l.map((c) => 'data/' + c[1] + '?h=' + c[3]));
  // S: web/cachesize.js, the caches' own way in; c: the first cache, where the record is
  const cache = (body) => t.ev(`caches.open('data-files-2').then(async (c) => { const S = BloomooCacheSize; ${body} })`);
  // a plain GET each, the way the engine's single reads go: the worker caches them
  const get = async (l) => {
    await t.ev(`Promise.all(${urls(l)}.map((u) => fetch(u).then((r) => r.arrayBuffer()))).then(() => 1)`);
    await t.until(`Promise.all(${urls(l)}.map((u) => BloomooCacheSize.match(u))).then((r) => r.every(Boolean))`, 10000, 'cached by the worker');
  };
  // the bytes really there, each entry's body measured
  const trueBytes = (dir) => cache(`let n = 0; for (const k of await S.keys()) if (S.folderOf(k) === '${dir}') n += (await (await S.match(k)).blob()).size; return n;`);
  const record = () => cache('return S.read();');
  const cachesNow = () => t.ev('caches.keys()');
  const recordIs = (dirs, what) => t.until(`BloomooCacheSize.read().then((r) => r && ${Object.entries(dirs).map(([k, v]) => `(r.dirs.${k} || 0) === ${v}`).join(' && ')})`, 8000, what)
    .catch(async (e) => { throw new Error(e.message + ': ' + JSON.stringify(await record()) + ' for ' + JSON.stringify(dirs)); });
  // the row frame by frame from the menu's opening: [ms since it opened, value, deletes still running]
  const watch = () => t.ev(`(() => { self.rowLog = []; let t0 = 0; self.rowWatch = true; (function tick() {
    const m = Module.launcherMenu;
    if (m && m.open) { t0 = t0 || performance.now(); self.rowLog.push([Math.round(performance.now() - t0), m.values[m.names.indexOf('clear downloaded data')], self.deleting || 0]); }
    if (self.rowWatch) requestAnimationFrame(tick); })(); return 1; })()`);
  const watched = () => t.ev('(self.rowWatch = false, self.rowLog)');
  const changes = (l) => l.filter((e, i) => !i || l[i - 1][1] !== e[1]).map((e) => e[1]);

  await get(first.concat(shared));
  assert.equal(await record(), null, 'no record before the first count');
  // each folder's files in a cache of its own, none of them in the first
  const names = await cachesNow();
  assert.ok(['data-files-2', 'data-files-2-rikwa', 'data-files-2-shared'].every((n) => names.includes(n)), 'a cache a folder: ' + names);
  assert.equal(await cache(`return (await c.keys()).filter((k) => S.folderOf(k)).length;`), 0, 'only indexes in the first cache');
  // the launcher has cached some shared files of its own
  let want = sum(first);
  const sharedBytes = await trueBytes('shared');
  assert.ok(sharedBytes >= sum(shared));
  // the first menu: counted, and the record made
  await openMenu(t, 'rikwa');
  await t.until(`Module.tileMenu.current().cacheGame === ${want} && !Module.tileMenu.current().counting`, 20000, 'counted');
  assert.equal(await trueBytes('rikwa'), want, "the index's sizes are the cache's");
  await recordIs({ rikwa: want }, 'the record made by the count');
  assert.equal(await clearValue(t), mbOf(want));
  await closeMenu(t);

  // one more file through the worker and one by the page in the same moment: the record grows by both
  await Promise.all([get([later]), cache(`await S.put('data/rikwa/sizetest.bin?h=1', new Response(new Uint8Array(7000), { headers: { 'Content-Length': '7000' } }), 7000); return 1;`)]);
  want += +later[2] + 7000;
  await recordIs({ rikwa: want }, 'the record after one more file of the worker and one of the page');
  assert.equal(await trueBytes('rikwa'), want);
  // the menu: the final size from its first frame, nothing else on the way
  await watch();
  await openMenu(t, 'rikwa');
  await sleep(1200);
  let rows = await watched();
  log('clear row from the record:', JSON.stringify(rows.slice(0, 3)), changes(rows).join(' / '));
  assert.deepEqual(changes(rows), [mbOf(want)], 'the final size and only it');
  assert.ok(rows[0][0] < 300, 'within 300 ms of the menu: ' + rows[0][0]);
  assert.equal(await t.ev('Module.tileMenu.current().cacheGame'), want);
  await closeMenu(t);

  // a record that is wrong: set right by the count
  await cache(`const r = await S.read(); r.dirs.rikwa = 123456789; r.seq++; await c.put(S.KEY, new Response(JSON.stringify(r))); return 1;`);
  await watch();
  await openMenu(t, 'rikwa');
  await t.until(`Module.tileMenu.current().cacheGame === ${want}`, 10000, 'the wrong size set right');
  await recordIs({ rikwa: want }, 'the record set right');
  await sleep(200);
  rows = await watched();
  // the wrong size for as long as the count takes (here less than a frame, mostly), never anything else
  assert.equal(changes(rows).pop(), mbOf(want), 'the right size in the end');
  assert.ok(changes(rows).every((v) => v === mbOf(want) || v === mbOf(123456789)), changes(rows).join(' / '));
  await closeMenu(t);
  // no record (a first run after an update): counted once, from "calculating..." where it takes that long
  await cache('await c.delete(S.KEY); return 1;');
  await watch();
  await openMenu(t, 'rikwa');
  await recordIs({ rikwa: want }, 'the record made again');
  await sleep(200);
  rows = await watched();
  const seen = changes(rows);
  assert.equal(seen[seen.length - 1], mbOf(want));
  assert.ok(seen.slice(0, -1).every((v) => v === 'calculating...' || /^clear \d+\.\d MB$/.test(v) && v !== 'clear 0.0 MB'), 'calculating, then the count: ' + seen.join(' / '));

  // the clear, the cache's drop held up: "clearing..." from the press on, "cleared" only with every file gone
  await t.ev(`(() => { const d = caches.delete.bind(caches); self.deleting = 0;
    caches.delete = (n) => { self.deleting++; return new Promise((r) => setTimeout(r, 600)).then(() => d(n)).finally(() => { self.deleting--; }); };
    return 1; })()`);
  await watch();
  await pressClear(t);
  await t.until(`Module.launcherMenu.values[Module.launcherMenu.names.indexOf('clear downloaded data')] === 'press again to clear'`, 3000, 'press again to clear');
  await pressClear(t);
  await sleep(250);
  assert.equal(await clearValue(t), 'clearing...', 'while the files go');
  assert.ok(await cache(`return !!(await S.match('data/rikwa/sizetest.bin?h=1'));`), 'and they are still there');
  await t.until(`Module.launcherMenu.values[Module.launcherMenu.names.indexOf('clear downloaded data')] === 'cleared'`, 8000, 'cleared');
  assert.equal(await trueBytes('rikwa'), 0, "the game's data gone");
  assert.equal(await cache(`return (await S.keys('rikwa')).length;`), 0, 'its cache empty');
  assert.equal(await trueBytes('shared'), sharedBytes, 'what the games share stays');
  await recordIs({ rikwa: 0 }, 'the record at nothing for the game');
  // through the recount and its time "cleared", then the empty cache's size
  await t.until(`Module.launcherMenu.values[Module.launcherMenu.names.indexOf('clear downloaded data')] === 'clear 0.0 MB'`, 8000, 'clear 0.0 MB');
  rows = await watched();
  log('clear row through a clear:', changes(rows).join(' / '));
  assert.deepEqual(changes(rows), [mbOf(want), 'press again to clear', 'clearing...', 'cleared', 'clear 0.0 MB'], 'the labels in their order');
  assert.ok(rows.every((e) => e[1] !== 'cleared' || !e[2]), 'never "cleared" while a file is still going');
  const at = (v) => rows.find((e) => e[1] === v)[0];
  assert.ok(at('clear 0.0 MB') - at('cleared') >= 3500, '"cleared" for its time: ' + (at('clear 0.0 MB') - at('cleared')));
  // the page's half says it in the press itself, before anything of the clearing has run
  await cache(`await S.put('data/rikwa/sizetest.bin?h=2', new Response(new Uint8Array(10)), 10); return 1;`);
  assert.deepEqual(await t.ev(`(Module.tileMenu.act('clearGame'), [Module.tileMenu.current().text, Module.tileMenu.current().busy, self.deleting])`), ['clearing...', true, 0]);
  await t.until(`Module.tileMenu.current().text === 'cleared'`, 8000, 'cleared again');
  // a first cache of before the folders' own, with more files than chrome lists (its keys() fails from some ten
  // thousand entries on): the files the indexes name are found there, counted and cleared
  const olds = own.slice(50, 53);
  await closeMenu(t);
  await cache(`for (const u of ${urls(olds)}) await c.put(u, new Response(new Uint8Array(4321))); return 1;`);
  await t.ev(`(() => { const o = caches.open.bind(caches);
    caches.open = (n) => o(n).then((c) => { if (n === 'data-files-2') c.keys = () => Promise.reject(new DOMException('Operation too large.', 'AbortError')); return c; });
    return 1; })()`);
  await openMenu(t, 'rikwa');
  await t.until(`Module.tileMenu.current().cacheGame === ${3 * 4321}`, 10000, 'the old files counted by the indexes')
    .catch(async (e) => { throw new Error(e.message + ': ' + JSON.stringify(await t.ev('[Module.tileMenu.current().cacheGame, Module.tileMenu.current().counting]')) + JSON.stringify(await record()) + t.errors.join(' ')); });
  await pressClear(t);
  await t.until(`Module.launcherMenu.values[Module.launcherMenu.names.indexOf('clear downloaded data')] === 'press again to clear'`, 3000, 'press again to clear');
  await pressClear(t);
  await t.until(`Module.launcherMenu.values[Module.launcherMenu.names.indexOf('clear downloaded data')] === 'cleared'`, 8000, 'cleared');
  assert.equal(await cache(`return (await Promise.all(${urls(olds)}.map((u) => c.match(u)))).filter(Boolean).length;`), 0, 'the old files gone');
  assert.ok(await cache(`return !!(await c.match('data/rikwa/index.txt', { ignoreSearch: true }));`), 'the index stays');
  assert.deepEqual(t.errors, []);
  await t.close();
  log('cache size ok');
}

// save all data is every game's saves, not one game's: all six games with several slots each, the settings and the
// play records go into reksio-save-*.zip (its whole listing in the log); everything is cleared, the zip loads back
// and every game's slots, the settings and the play records are there again. a game's own "download save" stays
// that one game (rikn-save-*.zip, rikn's files only)
async function allGamesData() {
  const Z = require(path.join(__dirname, '../../web/saves.js'));
  const GAMES = ['rikn', 'rikwa', 'riwc', 'ric', 'riu', 'risp'];
  const t = await tab();
  await t.go('?nosw');
  await inLauncher(t);
  await t.until('Module.launcherSettings && Module.picture && Module.pictureShown && Module.dataMenu', 30000, 'the launcher drawn');
  const store = (dir, files) => t.ev(`new Promise((res, rej) => {
    try { FS.mkdir('${dir}'); } catch (e) {}
    FS.mount(IDBFS, {}, '${dir}');
    FS.syncfs(true, (err) => {
      if (err) return rej(err);
      const files = ${JSON.stringify(files)}, out = {};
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
  // each game: three slots and a profile, its bytes saying whose they are
  const savesOf = (g, i) => ({ 'common/save/slot0.dta': [i, 0, 0], 'common/save/slot1.dta': [i, 1, 1], 'common/save/slot2.dta': [i, 2, 2, 2],
    'common/profile.ini': Array.from(Buffer.from('NAME=' + g)) });
  for (const [i, g] of GAMES.entries()) await store('/save-' + g, savesOf(g, i + 1));
  const stats = {};
  GAMES.forEach((g, i) => { stats['played.' + g] = 100 * (i + 1); stats['lastPlayed.' + g] = 1762950000 + i; });
  const set = Object.assign({ aliasing: 1, aliasingSet: 1, haptics: 0, pauseUnfocused: 0, scaling: 1 }, stats);
  await t.ev(`localStorage.setItem('bloomooSettings', ${JSON.stringify(JSON.stringify(set))}), 1`);
  // the downloaded data stays out: something in the cache
  await t.ev(`caches.open('data-files-2').then((c) => c.put('data/rikn/alltest.bin?h=1', new Response(new Uint8Array(100)))).then(() => 1)`);
  await t.go('?nosw');
  await inLauncher(t);
  await openSettings(t);
  const dir = mkTemp('launcher-e2e-all-');
  await send('Browser.setDownloadBehavior', { behavior: 'allowAndName', downloadPath: dir, browserContextId: t.browserContextId, eventsEnabled: true });
  const downloads = new Map();
  listeners.add((e) => {
    if (e.method === 'Browser.downloadWillBegin') downloads.set(e.params.guid, { name: e.params.suggestedFilename });
    if (e.method === 'Browser.downloadProgress' && e.params.state === 'completed' && downloads.has(e.params.guid)) downloads.get(e.params.guid).done = true;
  });
  const download = async (press, what) => {
    downloads.clear();
    await press();
    const t0 = Date.now();
    while (![...downloads.values()].some((d) => d.done) && Date.now() - t0 < 10000) await sleep(100);
    const [guid, got] = [...downloads.entries()].find(([, d]) => d.done) || [];
    assert.ok(got, what + ': a download');
    assert.equal(downloads.size, 1, what + ': one download');
    return { name: got.name, file: path.join(dir, guid) };
  };
  await t.ev('navigator.canShare = () => false, 1');
  await t.until('Module.dataMenu.current() && !!Module.dataMenu.current().prepared', 15000, 'the zip packed');
  const all = await download(async () => { const [x, y] = await rowSpot(t, 'save all data'); await t.click(x, y); }, 'save all data');
  assert.match(all.name, /^reksio-save-\d{4}-\d{2}-\d{2}_\d{2}-\d{2}-\d{2}\.zip$/, 'named: ' + all.name);
  const entries = await Z.readZip(fs.readFileSync(all.file));
  const listing = entries.map((e) => e.name + ' ' + e.data.length);
  log('all data zip', all.name, '\n  ' + listing.join('\n  '));
  if (process.env.SHOTS) fs.writeFileSync(path.join(process.env.SHOTS, 'zip-listing.txt'), all.name + '\n' + listing.join('\n') + '\n');
  const byName = Object.fromEntries(entries.map((e) => [e.name, e.data]));
  const manifest = JSON.parse(new TextDecoder().decode(byName['bloomoo-data.json']));
  assert.deepEqual([...manifest.games].sort(), [...GAMES].sort(), 'all six games in the manifest');
  for (const [i, g] of GAMES.entries())
    for (const [p, v] of Object.entries(savesOf(g, i + 1))) assert.deepEqual(Array.from(byName['saves/' + g + '/' + p] || []), v, g + ' ' + p + ' in the zip');
  const settingsIni = new TextDecoder().decode(byName['settings.ini']), statsIni = new TextDecoder().decode(byName['stats.ini']);
  for (const k of ['aliasing=1', 'haptics=0', 'pauseUnfocused=0', 'scaling=1']) assert.match(settingsIni, new RegExp('^' + k + '$', 'm'), k);
  for (const [k, v] of Object.entries(stats)) assert.match(statsIni, new RegExp('^' + k.replace('.', '\\.') + '=' + v + '$', 'm'), k);
  // only these: the mark, the manifest, the two settings files, the saves and each game's state slots' folder (no
  // slots in this browser)
  const extra = entries.map((e) => e.name).filter((n) => !/^(\.bloomoo-game|bloomoo-data\.json|settings\.ini|stats\.ini|saves\/[a-z0-9]+\/.+)$/.test(n));
  assert.deepEqual(extra, [], 'nothing else in it (no cache, no downloaded data)');
  for (const g of GAMES) assert.ok(byName['saves/' + g + '/.bloomoo-states/'] !== undefined, g + "'s states' folder");
  assert.equal(entries.length, 4 + GAMES.length * 5, 'every slot of every game, every game\'s states');

  // everything gone: the saves, the settings, the play records
  for (const type of ['keyDown', 'keyUp']) await send('Input.dispatchKeyEvent', { type, key: 'Escape', code: 'Escape', windowsVirtualKeyCode: 27 }, t.sessionId);
  await t.until('!Module.launcherSettings.open', 3000, 'closed');
  for (const g of GAMES) await store('/save-' + g, {});
  await t.ev(`localStorage.setItem('bloomooSettings', JSON.stringify({ aliasing: 0, scaling: 0 })), 1`);
  await t.go('?nosw');
  await inLauncher(t);
  for (const g of GAMES) assert.deepEqual(await store('/save-' + g), {}, g + ' cleared');
  await openSettings(t);
  await t.until('Module.dataMenu.current() && !!Module.dataMenu.current().prepared', 15000, 'the zip packed');
  await send('Page.setInterceptFileChooserDialog', { enabled: true }, t.sessionId);
  const choosers = [];
  listeners.add((e) => { if (e.sessionId === t.sessionId && e.method === 'Page.fileChooserOpened') choosers.push(e.params.backendNodeId); });
  const loadRow = async () => { const [x, y] = await rowSpot(t, 'load all data'); await t.click(x, y); };
  // the picked file in the drop's own pane, then "saves replaced"
  const pane = (want) => t.until(`(() => { const m = Module.launcherMenu; return m && m.open && ((m.title || '') + '#' + m.names.join('|') + '#' + m.values.join(' ')).indexOf(${JSON.stringify(want)}) >= 0 && m; })()`,
    20000, 'the pane shows ' + want);
  const enter = async () => { for (const type of ['keyDown', 'keyUp']) await send('Input.dispatchKeyEvent', { type, key: 'Enter', code: 'Enter', windowsVirtualKeyCode: 13 }, t.sessionId); };
  await loadRow();
  for (let i = 0; i < 50 && !choosers.length; i++) await sleep(100);
  assert.equal(choosers.length, 1, 'a file picker');
  await send('DOM.setFileInputFiles', { files: [all.file], backendNodeId: choosers.shift() }, t.sessionId);
  let pm = await pane('load all data?');
  for (const g of GAMES) assert.equal(pm.values[pm.names.indexOf(g)], '4 saves, 0 states', g + ': its line');
  await enter();
  await pane('loaded ' + GAMES.length * 4 + ' files, 0 states');
  await t.until('!(Module.launcherMenu && Module.launcherMenu.open)', 6000, 'the replaced pane gone by itself');
  await openSettings(t);
  for (const [i, g] of GAMES.entries()) assert.deepEqual(await store('/save-' + g), savesOf(g, i + 1), g + "'s slots back");
  const s = await t.ev(`JSON.parse(localStorage.getItem('bloomooSettings'))`);
  for (const [k, v] of Object.entries(set)) assert.equal(s[k], v, k + ' back');
  await t.until(rowShows('aliasing', 'bilinear'), 3000, 'the engine took the settings');
  for (const type of ['keyDown', 'keyUp']) await send('Input.dispatchKeyEvent', { type, key: 'Escape', code: 'Escape', windowsVirtualKeyCode: 27 }, t.sessionId);
  await t.until('!Module.launcherSettings.open', 3000, 'closed');

  // a game's own download: that game only
  const [x, y] = await toPage(t, ...ART.rikn);
  await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y }, t.sessionId);
  await send('Input.dispatchMouseEvent', { type: 'mousePressed', x, y, button: 'right', clickCount: 1 }, t.sessionId);
  await send('Input.dispatchMouseEvent', { type: 'mouseReleased', x, y, button: 'right', clickCount: 1 }, t.sessionId);
  await t.until(`Module.launcherMenu && Module.launcherMenu.open && Module.launcherMenu.game === 'rikn'`, 5000, "rikn's menu");
  await t.until('Module.tileMenu.current() && !!Module.tileMenu.current().prepared', 10000, "rikn's zip packed");
  const one = await download(async () => {
    const m = await t.ev('Object.assign({}, Module.launcherMenu)'), i = m.names.indexOf('download save'), r = m.rects.slice(4 + i * 4, 8 + i * 4);
    const [px, py] = await toPage(t, r[0] + r[2] / 2, r[1] + r[3] / 2);
    await t.click(px, py);
  }, 'download save');
  assert.match(one.name, /^rikn-save-\d{4}-\d{2}-\d{2}_\d{2}-\d{2}-\d{2}\.zip$/, 'named after the game: ' + one.name);
  const oneEntries = await Z.readZip(fs.readFileSync(one.file));
  log('rikn zip', one.name, oneEntries.map((e) => e.name).join(' '));
  // rikn's saves, its mark and (rikn has been played by now) its play record (.bloomoo-play, the saveplay branch)
  assert.deepEqual(oneEntries.map((e) => e.name).sort(), [...Object.keys(savesOf('rikn', 1)), '.bloomoo-game', '.bloomoo-play', '.bloomoo-states/'].sort(), "rikn's files only");
  assert.match(new TextDecoder().decode(oneEntries.find((e) => e.name === '.bloomoo-play').data), /^played=\d+\nlastPlayed=\d+\n$/, "rikn's play record");
  assert.equal(new TextDecoder().decode(oneEntries.find((e) => e.name === '.bloomoo-game').data), 'rikn');
  // a game's own load: its own zip and the all data zip (that game's part of it) load, another game's zip does not
  const menuRow = async (name) => {
    const m = await t.ev('Object.assign({}, Module.launcherMenu)'), i = m.names.indexOf(name), r = m.rects.slice(4 + i * 4, 8 + i * 4);
    const [px, py] = await toPage(t, r[0] + r[2] / 2, r[1] + r[3] / 2);
    await t.click(px, py);
  };
  const riknNow = () => store('/save-rikn');
  const openRikn = async () => {
    await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y }, t.sessionId);
    await send('Input.dispatchMouseEvent', { type: 'mousePressed', x, y, button: 'right', clickCount: 1 }, t.sessionId);
    await send('Input.dispatchMouseEvent', { type: 'mouseReleased', x, y, button: 'right', clickCount: 1 }, t.sessionId);
    await t.until(`Module.launcherMenu && Module.launcherMenu.open && Module.launcherMenu.game === 'rikn'`, 5000, "rikn's menu");
    await t.until('Module.tileMenu.current() && Module.tileMenu.current().files >= 0', 10000, "rikn's saves read");
  };
  const loadIntoRikn = async (file) => {
    if (!(await t.ev(`!!(Module.launcherMenu && Module.launcherMenu.open && Module.launcherMenu.game === 'rikn')`))) await openRikn();
    await sleep(1600);
    await menuRow('load save');
    for (let i = 0; i < 50 && !choosers.length; i++) await sleep(100);
    assert.equal(choosers.length, 1, 'a file picker');
    await send('DOM.setFileInputFiles', { files: [file], backendNodeId: choosers.shift() }, t.sessionId);
  };
  // its own "load save": the all data zip's rikn part, then its own zip, each in the drop's pane for rikn
  await t.ev(`FS.writeFile('/save-rikn/common/save/slot0.dta', Uint8Array.of(99)), 1`);
  await t.ev(`storeSaves(true), 1`);
  await t.until('!Module.savePushing && !Module.savePending', 5000, 'stored');
  await loadIntoRikn(all.file);
  pm = await pane("replace rikn's saves?");
  assert.equal(pm.values[pm.names.indexOf('files')], '4 saves, 0 states', "rikn's part");
  await enter();
  await pane('loaded 4 files, 0 states');
  await t.until('!(Module.launcherMenu && Module.launcherMenu.open)', 6000, 'gone by itself');
  assert.deepEqual(await riknNow(), savesOf('rikn', 1), "rikn's part of the all data zip");
  await loadIntoRikn(one.file);
  await pane("replace rikn's saves?");
  await enter();
  await pane('loaded 4 files, 0 states');
  await t.until('!(Module.launcherMenu && Module.launcherMenu.open)', 6000, 'gone by itself');
  assert.deepEqual(await riknNow(), savesOf('rikn', 1), "rikn's own zip");
  const other = path.join(dir, 'rikwa-save-20261113-0100.zip');
  fs.writeFileSync(other, await Z.writeZip([{ name: '.bloomoo-game', data: Buffer.from('rikwa'), date: new Date() }, { name: 'common/save/slot0.dta', data: Uint8Array.of(7), date: new Date() }]));
  await loadIntoRikn(other);
  await pane('that is a save of another game.');
  for (const type of ['keyDown', 'keyUp']) await send('Input.dispatchKeyEvent', { type, key: 'Escape', code: 'Escape', windowsVirtualKeyCode: 27 }, t.sessionId);
  await t.until('!(Module.launcherMenu && Module.launcherMenu.open)', 6000, 'the refusal closed');
  assert.deepEqual(await riknNow(), savesOf('rikn', 1), "another game's zip writes nothing");
  assert.deepEqual(t.errors, []);
  await t.close();
  log('all games data ok');
}

async function playtimeKill() {
  // the renderers before this tab: the ones after it that are new are its own
  const renderers = async () => ((await send('SystemInfo.getProcessInfo')).processInfo || []).filter((p) => p.type === 'renderer').map((p) => p.id);
  const was = new Set(await renderers());
  const t = await tab();
  await t.go('?nosw');
  await inLauncher(t);
  await t.until('Module.launcherSettings && Module.picture && Module.pictureShown', 30000, 'the launcher drawn');
  const before = Math.floor(Date.now() / 1000) - 2;
  const [x, y] = await toPage(t, ...ART.rikn);
  await t.click(x, y);
  await gameRuns(t);
  const t0 = Date.now();
  await t.until('Module.gameMs > 15000', 60000, '15 s of play');
  log('played', (Date.now() - t0) / 1000, 's of wall time to 15 s of game time');
  const mine = (await renderers()).filter((p) => !was.has(p));
  assert.ok(mine.length >= 1, 'the tab\'s renderer found');
  for (const p of mine) process.kill(p, 'SIGKILL');
  log('killed renderer', mine.join(' '));
  await sleep(1500);
  // the same browser's storage, a new tab
  const { targetId } = await send('Target.createTarget', { url: 'about:blank', browserContextId: t.browserContextId });
  const { sessionId } = await send('Target.attachToTarget', { targetId, flatten: true });
  await send('Page.enable', {}, sessionId);
  await send('Page.navigate', { url: `http://127.0.0.1:${PORT}/manifest.webmanifest` }, sessionId);
  await sleep(800);
  const r = await send('Runtime.evaluate', { expression: `localStorage.getItem('bloomooSettings')`, returnByValue: true }, sessionId);
  const s = JSON.parse(r.result.value || '{}');
  log('after the crash', JSON.stringify(s));
  assert.ok(s['played.rikn'] >= 10, 'the checkpoint kept: ' + s['played.rikn']);
  assert.ok(s['lastPlayed.rikn'] >= before, 'last played from the start: ' + s['lastPlayed.rikn']);
  await t.close();
  log('playtime kill ok');
}

// the play time counts only while the game runs its passes (playtime.h): not on a hidden page that stops, a frozen
// one, or under the game options box (escape, the five finger tap); with background pause off the hidden page's game
// goes on and counts. a page killed while hidden has what was played in its settings, no more and no less
async function playtimePauses() {
  const ESC = async (t) => { for (const type of ['keyDown', 'keyUp']) await send('Input.dispatchKeyEvent', { type, key: 'Escape', code: 'Escape', windowsVirtualKeyCode: 27 }, t.sessionId); };
  for (const pause of [1, 0]) {
    const name = 'play time, background pause ' + (pause ? 'on' : 'off');
    const t = await tab({ pin: false });
    await send('Page.addScriptToEvaluateOnNewDocument', { source: `try { if (!localStorage.getItem('bloomooSettings')) localStorage.setItem('bloomooSettings', JSON.stringify({ aliasing: 0, scaling: 0, pauseUnfocused: ${pause} })); } catch (e) {}` }, t.sessionId);
    await t.go('?nosw&game=rikn');
    await gameRuns(t);
    await t.until('Module._bloomoo_play_ms() > 0 && !Module._bloomoo_held()', 30000, 'the clock counting');
    const now = () => t.ev('[Module._bloomoo_play_ms(), Module.gameMs]');
    // n ms of wall time: [play ms, game ms] gained
    const over = async (ms) => {
      const a = await now();
      await sleep(ms);
      const b = await now();
      return [b[0] - a[0], b[1] - a[1]];
    };
    const kept = () => JSON.parse(localStorage_ || '{}')['played.rikn'] || 0;
    let localStorage_ = null, played = 0;
    const plays = async (ms, what) => {
      const d = await over(ms);
      log(`${name}: ${what}, ${ms} ms: play +${d[0]}, game +${d[1]}`);
      assert.ok(Math.abs(d[0] - ms) <= 1000, `${name}: ${what} counts (${d[0]} of ${ms} ms)`);
      played += d[0];
    };
    const stands = async (ms, what) => {
      const d = await over(ms);
      log(`${name}: ${what}, ${ms} ms: play +${d[0]}, game +${d[1]}`);
      assert.equal(d[1], 0, `${name}: ${what}, the game stands`);
      assert.equal(d[0], 0, `${name}: ${what} counts nothing`);
    };
    const first = (await now())[0];
    await plays(3000, 'playing');
    // the box by escape, then by the five finger tap's call
    for (const how of ['escape', 'showSaveBox']) {
      const a = (await now())[0];
      if (how === 'escape') await ESC(t);
      else await t.ev('Module.showSaveBox(), 1');
      await t.until('Module.saveBoxOpen === 1', 5000, 'the box open by ' + how);
      await sleep(300);
      if (pause) await stands(3000, 'the box (' + how + ')');
      else {
        // the game goes on behind the box at the background's pace, as on a hidden page: play
        const d = await over(3000);
        log(`${name}: the box (${how}), 3000 ms: play +${d[0]}, game +${d[1]}`);
        assert.ok(d[1] >= 2000 && Math.abs(d[0] - 3000) <= 1000, `${name}: the box, the game goes on and counts (${d})`);
      }
      await ESC(t);
      await t.until('!Module.saveBoxOpen', 5000, 'the box closed');
      await sleep(300);
      const b = (await now())[0];
      if (pause) assert.ok(b - a <= 1000, `${name}: the box open and closed adds no second (${b - a} ms)`);
      await plays(2000, 'playing after the box');
    }
    // another tab in front: hidden
    const before = (await now())[0];
    const { targetId } = await send('Target.createTarget', { url: 'about:blank', browserContextId: t.browserContextId });
    const other = (await send('Target.attachToTarget', { targetId, flatten: true })).sessionId;
    await send('Page.bringToFront', {}, other);
    await t.until(`document.visibilityState === 'hidden'`, 5000, 'the page hidden');
    await sleep(300);
    const atHide = (await now())[0];
    assert.ok(atHide - before <= 1000, `${name}: going hidden adds no second (${atHide - before} ms)`);
    if (pause) await stands(3000, 'hidden');
    else {
      const d = await over(3000);
      log(`${name}: hidden, 3000 ms: play +${d[0]}, game +${d[1]}`);
      assert.ok(d[1] >= 2000 && Math.abs(d[0] - 3000) <= 1000, `${name}: hidden, the game goes on and counts (${d})`);
    }
    // what a kill now would leave: the whole seconds counted when it went hidden, written by then
    await send('Page.enable', {}, other);
    await send('Page.navigate', { url: `http://127.0.0.1:${PORT}/manifest.webmanifest` }, other);
    await sleep(800);
    localStorage_ = (await send('Runtime.evaluate', { expression: `localStorage.getItem('bloomooSettings')`, returnByValue: true }, other)).result.value;
    log(`${name}: in the settings while hidden ${kept()} s, counted at the hide ${atHide} ms`);
    if (pause) assert.equal(kept(), Math.floor(atHide / 1000), name + ': hidden, the settings hold the seconds played');
    else assert.ok(kept() >= Math.floor(before / 1000) && kept() <= Math.floor((await now())[0] / 1000), name + ': hidden, the settings hold the seconds played');
    // frozen there, as a phone does to a page in the background
    const f0 = await now();
    await send('Page.setWebLifecycleState', { state: 'frozen' }, t.sessionId);
    await sleep(3000);
    await send('Page.setWebLifecycleState', { state: 'active' }, t.sessionId);
    await sleep(200);
    const f1 = await now();
    log(`${name}: frozen 3000 ms: play +${f1[0] - f0[0]}, game +${f1[1] - f0[1]}`);
    assert.ok(f1[0] - f0[0] <= (pause ? 0 : 600), `${name}: frozen counts nothing (${f1[0] - f0[0]} ms)`);
    const away = (await now())[0];
    await send('Page.bringToFront', {}, t.sessionId);
    await t.until(`document.visibilityState === 'visible'`, 5000, 'the page shown');
    await sleep(300);
    const back = (await now())[0];
    assert.ok(back - away <= 1000, `${name}: coming back adds no second (${back - away} ms)`);
    await plays(3000, 'playing after the return');
    // the sum: with the pause on, the parts played and what the short waits in between ran, nothing of the 12 s
    // stopped (two boxes, hidden, frozen)
    const all = (await now())[0] - first;
    log(`${name}: counted ${all} ms, played in the measured parts ${played} ms`);
    if (pause) assert.ok(all >= played && all <= played + 4000, `${name}: only the play counted (${all} ms, ${played} measured)`);
    // written to the second on a flush, as the page going does
    await t.ev('Module._bloomoo_play_flush(), 1');
    const s = JSON.parse(await t.ev(`localStorage.getItem('bloomooSettings')`));
    const end = (await now())[0];
    assert.ok(s['played.rikn'] === Math.floor(end / 1000) || s['played.rikn'] === Math.floor(end / 1000) - 1, `${name}: the settings have it (${s['played.rikn']} s of ${end} ms)`);
    assert.deepEqual(t.errors, []);
    await send('Target.closeTarget', { targetId });
    await t.close();
  }
  log('playtime pauses ok');
}

async function settingsPane() {
  const t = await tab();
  await t.go('?nosw');
  await inLauncher(t);
  await t.until('Module.launcherSettings', 10000, 'the settings readout');
  const rects = await t.ev('Module.launcherSettings.rects');
  const at = (i) => toPage(t, rects[i * 4] + rects[i * 4 + 2] / 2, rects[i * 4 + 1] + rects[i * 4 + 3] / 2);
  let [x, y] = await at(0);
  // the gear 18 px from the right, 16 from the bottom; turned under the pointer, round the same middle: along the
  // middle row and column its light ends (the still disc, the turned one's ring) are as far on either side
  const g = rects.slice(0, 4);
  assert.deepEqual([g[0] + g[2], g[1] + g[3]], [782, 584], 'the gear in from the corner');
  const gearMiddle = async () => {
    const m = 12, px = await gamePixels(t, g[0] - m, g[1] - m, g[2] + 2 * m, g[3] + 2 * m);
    const cx = g[0] + g[2] / 2, cy = g[1] + g[3] / 2, lit = (p) => p[0] + p[1] + p[2] > 500;
    const ends = (f, n) => { let a = 1e9, b = -1; for (let i = -m; i < n + m; i++) if (lit(f(i))) { a = Math.min(a, i); b = Math.max(b, i); } return (a + b + 1) / 2; };
    return [g[0] + ends((i) => px(g[0] + i, Math.floor(cy)), g[2]) - cx, g[1] + ends((j) => px(Math.floor(cx), g[1] + j), g[3]) - cy];
  };
  const still = await gearMiddle();
  await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y }, t.sessionId);
  await t.until('Module.launcherSettings.gear', 3000, 'the gear hovered');
  await sleep(200);
  const turned = await gearMiddle();
  log('gear middle still', still, 'turned', turned);
  assert.ok(Math.abs(still[0] - turned[0]) <= 1 && Math.abs(still[1] - turned[1]) <= 1, 'both frames round one middle: ' + still + ' / ' + turned);
  await t.click(x, y);
  await t.until('Module.launcherSettings.open', 3000, 'the gear opens them');
  const names = await t.ev('Module.launcherSettings.names');
  assert.deepEqual(names, ['show downloading files', 'background pause', 'enhanced mode', 'fullscreen', 'mix music', 'aliasing', 'scaling', 'haptics', 'threads', 'save all data', 'load all data', 'play tas recording...', 'load custom iso'], 'the rows, longest first (fullscreen on a desktop), the data rows, then the disc row last');
  // rects: the gear, the close button, then the rows
  const row = (i) => at(i + 2);
  {
    // the pane: 0x192130 inside, 0xf2f2f2 round it (in 16 bits), the x's ink ending 8 px past each value's
    const all = await t.ev('Module.launcherSettings.rects'), r0 = all.slice(8, 12), c = all.slice(4, 8);
    const pane = [r0[0] - 12, r0[1] - 48, r0[2] + 24];
    // the close button: 18 px, its right edge 12 px in from the pane's (2 px right of the 14 it was)
    assert.deepEqual([c[2], c[3], pane[0] + pane[2] - (c[0] + c[2])], [18, 18, 12], 'the close button\'s size and place');
    const px = await gamePixels(t, pane[0], pane[1], pane[2], 48 + names.length * 30);
    // by the pixels: the x's first row of ink as far below the pane's top as the white letters of "settings"
    const inkTop = (x0, y0, w, h, lit) => { for (let y = y0; y < y0 + h; y++) for (let x = x0; x < x0 + w; x++) if (lit(px(x, y))) return y; return -1; };
    // any of the letters' ink on the pane's fill, the faintest edge too (the shadow lies below and right of it)
    const titleTop = inkTop(pane[0] + 8, pane[1] + 2, 120, 40, (p) => p[0] > 24 + 8 && p[1] > 32 + 8);
    const xTop = inkTop(c[0], c[1], c[2], c[3], (p) => p[0] > 150);
    log('pane top', pane[1], 'title ink top', titleTop, 'x ink top', xTop);
    assert.ok(titleTop > pane[1] && xTop - pane[1] === titleTop - pane[1], 'the x\'s top margin is the title\'s: ' + (xTop - pane[1]) + ' / ' + (titleTop - pane[1]));
    const near = (p, q) => p.every((v, i) => Math.abs(v - q[i]) <= 3);
    assert.ok(near(px(pane[0] + 4, pane[1] + 4), [24, 32, 49]), 'the fill: ' + px(pane[0] + 4, pane[1] + 4));
    assert.ok(near(px(pane[0], pane[1] + 20), [245, 243, 245]), 'the border: ' + px(pane[0], pane[1] + 20));
    const inkEnd = (x0, y0, w, h, lit) => { let e = -1; for (let y = y0; y < y0 + h; y++) for (let x = x0; x < x0 + w; x++) if (lit(px(x, y))) e = Math.max(e, x); return e; };
    const xEnd = inkEnd(c[0], c[1], c[2], c[3], (p) => p[0] > 150);
    const ends = [];
    for (let i = 0; i < names.length; i++) {
      const r = all.slice(8 + i * 4, 12 + i * 4);
      ends.push(inkEnd(r[0] + r[2] / 2, r[1], r[2] / 2, r[3], (p) => p[0] > 150 && p[2] < 140));
    }
    log('close x ends at', xEnd, 'the values at', ends.join(' '));
    for (const e of ends) assert.ok(Math.abs(e + 5 - xEnd) <= 1, 'the x 5 px past the values\' margin: ' + xEnd + ' / ' + ends);
  }
  // from the tab's nearest and integer: bilinear, and fit
  const want = { aliasing: ['aliasing', 1], scaling: ['scaling', 1], haptics: ['haptics', 0], 'show downloading files': ['showDownloads', 0], 'mix music': ['mix', 1], 'background pause': ['pauseUnfocused', 0], 'enhanced mode': ['enhanced', 0] };
  await t.ev(`self.heardSettings = []; addEventListener('bloomoo-settings', (e) => heardSettings.push(e.detail)); 1`);
  for (let i = 0; i < names.length; i++) {
    // threads reload the page, fullscreen has its own check (fullscreenRow), the data rows theirs (dataRows), the disc
    // row its own (disc_e2e.js)
    // and the tas row opens a picker (tas_e2e.js --game settings)
    if (names[i] === 'threads' || names[i] === 'fullscreen' || / all data$/.test(names[i]) || / custom iso$/.test(names[i]) ||
      /^play tas/.test(names[i])) continue;
    [x, y] = await row(i);
    await t.click(x, y);
    await sleep(300);
    assert.equal(await t.ev('Module.launcherSettings.open'), true, 'a row leaves them open');
    const [k, v] = want[names[i]];
    assert.equal((await t.ev(`JSON.parse(localStorage.getItem('bloomooSettings'))`))[k], v, k + ' switched and kept');
  }
  assert.equal(await t.ev('heardSettings.length'), names.length - 6, 'the page hears each switch');
  assert.equal(await t.ev('Module.unmuteMode'), 'ambient', 'mixing takes the page at once');
  // the tips (gamepicker.cpp Modal::tipRow): the mouse resting on a row shows its tip after half a second, all of them
  // lowercase; enhanced mode's too
  {
    const ei = names.indexOf('enhanced mode');
    assert.ok(ei >= 0, 'an enhanced mode row');
    [x, y] = await row(ei);
    await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y }, t.sessionId);
    await t.until(`Module.launcherSettings.tip === ${ei}`, 3000, 'the tip after a rest on the row');
    const tip = await t.ev('Module.launcherSettings.tipText');
    assert.ok(/^fixes bugs of the original engine\noff: 1:1 with the original game/.test(tip), 'enhanced mode\'s tip: ' + tip);
    assert.equal(tip, tip.toLowerCase(), 'lowercase');
  }
  const before = await t.ev(`localStorage.getItem('bloomooSettings')`);
  // the close button: under the mouse it shows (white, the active hand, the hover sound), a click closes them
  [x, y] = await at(1);
  await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y }, t.sessionId);
  await t.until('Module.launcherSettings.close', 3000, 'the close button hovered');
  await t.click(x, y);
  await t.until('!Module.launcherSettings.open', 3000, 'the close button closes them');
  [x, y] = await at(0);
  await t.click(x, y);
  await t.until('Module.launcherSettings.open', 3000, 'open again');
  // outside them: closed, no game picked behind them, no reload (threads did not change)
  const navs = t.navigations;
  [x, y] = await toPage(t, 400, 40);
  await t.click(x, y);
  await t.until('!Module.launcherSettings.open', 3000, 'a click outside closes them');
  await sleep(500);
  assert.equal(await t.ev('!!self.bloomooGame'), false, 'and picks nothing');
  assert.equal(t.navigations, navs, 'no reload');
  // the next visit: the same settings, the page's mode from them
  await t.go('?nosw');
  await inLauncher(t);
  await t.until('Module.launcherSettings', 10000, 'the settings readout again');
  assert.equal(await t.ev(`localStorage.getItem('bloomooSettings')`), before, 'kept over a visit');
  assert.equal(await t.ev('Module.unmuteMode'), 'ambient', 'the visit starts mixed');
  // touch opens them; threads switched: the page goes once they close, the reason kept
  await send('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 5 }, t.sessionId);
  [x, y] = await at(0);
  await t.tap(x, y);
  await t.until('Module.launcherSettings.open', 3000, 'a tap on the gear');
  // a long press on a row shows its tip and switches nothing; the next tap switches it
  {
    const enh = async () => (await t.ev(`JSON.parse(localStorage.getItem('bloomooSettings'))`)).enhanced;
    const was = await enh();
    [x, y] = await row(names.indexOf('enhanced mode'));
    await send('Input.dispatchTouchEvent', { type: 'touchStart', touchPoints: [{ x, y }] }, t.sessionId);
    await t.until(`Module.launcherSettings.longPress && Module.launcherSettings.tip === ${names.indexOf('enhanced mode')}`, 3000, 'a long press shows the tip');
    await send('Input.dispatchTouchEvent', { type: 'touchEnd', touchPoints: [] }, t.sessionId);
    await sleep(300);
    assert.equal(await enh(), was, 'the long press switched nothing');
    assert.equal(await t.ev('Module.launcherSettings.tip'), names.indexOf('enhanced mode'), 'the tip stays up after the lift');
    await t.tap(x, y);
    await sleep(300);
    assert.equal(await enh(), was ? 0 : 1, 'the next tap switches it');
    await t.tap(x, y);
    await sleep(300);
  }
  // threads go auto, force, off and round again
  const threadsNow = async () => (await t.ev(`JSON.parse(localStorage.getItem('bloomooSettings'))`)).threads;
  assert.equal(await threadsNow(), -1, 'auto at first');
  [x, y] = await row(names.indexOf('threads'));
  for (const want of [1, 0, -1, 1]) {
    await t.tap(x, y);
    await sleep(300);
    assert.equal(await threadsNow(), want, 'a tap goes on to the next');
  }
  const navs2 = t.navigations;
  // the close button closes them (and so the page goes, threads changed)
  [x, y] = await at(1);
  await t.tap(x, y);
  for (let i = 0; i < 100 && t.navigations === navs2; i++) await sleep(100);
  await sleep(500);
  await t.until(`document.readyState === 'complete' && self.Module && Module.launcherSettings`, 30000, 'the page again');
  assert.equal(t.navigations, navs2 + 1, 'one reload for threads');
  assert.match(await t.ev(`localStorage.getItem('bloomooReload')`), /settings: threads changed/);
  assert.equal(await t.ev('Module.threadNote'), 'mt', 'force: threads');
  // off: the single thread build after the one reload
  await t.until('Module.launcherSettings', 10000, 'the settings readout after the reload');
  [x, y] = await at(0);
  await t.tap(x, y);
  await t.until('Module.launcherSettings.open', 3000, 'open after the reload');
  // the page may come back as a touch screen (the touch emulation stays on): without the fullscreen row, so
  // the rows and the close button where this visit has them
  [x, y] = await rowSpot(t, 'threads');
  await t.tap(x, y);
  await sleep(300);
  assert.equal(await threadsNow(), 0, 'force goes to off');
  const navs3 = t.navigations;
  const c3 = (await t.ev('Module.launcherSettings.rects')).slice(4, 8);
  [x, y] = await toPage(t, c3[0] + c3[2] / 2, c3[1] + c3[3] / 2);
  await t.tap(x, y);
  for (let i = 0; i < 100 && t.navigations === navs3; i++) await sleep(100);
  await sleep(500);
  await t.until(`document.readyState === 'complete' && self.Module && Module.launcherSettings`, 30000, 'the page once more');
  assert.equal(t.navigations, navs3 + 1, 'one reload again');
  assert.equal(await t.ev('Module.threadNote'), 'st, settings', 'off: no threads, the settings say so');
  await t.ev(`localStorage.removeItem('bloomooSettings'); 1`);
  assert.deepEqual(t.errors, []);
  await t.close();
  log('settings ok');
}

// the save box's states as files: a tap on save state / load state is the one slot as before; held, save state
// downloads the state as a .zip and load state picks one, which loads into the game that saved it
// the launcher's sounds in the worklet (audioout.js): an art's hover, and the gear's lift with its hover and then its
// click (758355af, owner: hover then click), with the focus and pageshow ios sends round taps, the waking one too. each
// is asked for once, in that order, and is one voice that starts once and plays to its end; nothing playing is
// cleared or started again (soundsOnce, which a sound twice fails). a real trip to the background still holds the sound, and it comes back
// '' when the sounds asked for are want in that order, each one voice that started once and played to its end, the
// voices started in the order they were asked for; else what is wrong
function soundsOnce(events, sounds, want) {
  if (JSON.stringify(sounds) !== JSON.stringify(want)) return 'the sounds asked for: ' + JSON.stringify(sounds) + ', not ' + JSON.stringify(want);
  const by = new Map();
  for (const e of events) {
    if (!by.has(e.vid)) by.set(e.vid, []);
    by.get(e.vid).push(e.ev);
  }
  if (by.size !== want.length) return by.size + ' voices for ' + want.length + ' sounds';
  for (const [v, l] of by) if (JSON.stringify(l) !== '["start","end"]') return 'voice ' + v + ': ' + l.join(' ') + ', not one start and its end';
  const order = events.filter((e) => e.ev === 'start').map((e) => e.vid);
  if (order.some((v, i) => i && v < order[i - 1])) return 'the voices started out of order: ' + order.join(' ');
  return '';
}
async function soundOnce() {
  const t = await tab();
  await t.go('?nosw');
  await inLauncher(t);
  await t.until('Module.launcherSettings', 10000, 'the settings readout');
  await send('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 5 }, t.sessionId);
  const touch = (type, pts) => send('Input.dispatchTouchEvent', { type, touchPoints: pts.map((p) => ({ x: p[0], y: p[1], id: 1 })) }, t.sessionId);
  const ios = () => t.ev(`dispatchEvent(new Event('focus')), dispatchEvent(new PageTransitionEvent('pageshow', { persisted: true })), 1`);
  // the tap that wakes the sound, on no art
  const empty = await toPage(t, 400, 40);
  await ios();
  await t.tap(...empty);
  await ios();
  await t.until(`audio.state === 'running' && !!Module.audioOutNode`, 5000, 'the sound awake');
  await sleep(300);
  await t.ev('Module.audioOutWatch(), 1');
  // the sounds the launcher plays, in the order it asks for them (gamepicker.cpp hoverPlay / clickPlay count them)
  await t.ev(`(() => { self.__sounds = []; for (const [k, n] of [['launcherSounds', 'hover'], ['launcherClicks', 'click']]) { let v = Module[k];
    Object.defineProperty(Module, k, { configurable: true, get: () => v, set: (x) => { if (x !== v) __sounds.push(n); v = x; } }); } return 1; })()`);
  const evs = () => t.ev('Module.audioOutEvents');
  // ios's events while a sound plays: the next start in the worklet after the n there were
  const starts = async () => (await evs()).filter((e) => e.ev === 'start').length;
  const during = async (n, what) => {
    await t.until(`Module.audioOutEvents.filter((e) => e.ev === 'start').length > ${n}`, 3000, what + ' starts');
    for (const ms of [20, 80, 120]) {
      await sleep(ms);
      await ios();
    }
  };
  // a held finger on an art hovers; lifted off the arts it picks nothing
  const art = await toPage(t, ...ART.rikn);
  let n = await starts();
  const held = Date.now();
  await touch('touchStart', [art]);
  await t.until('Module.launcherHover >= 0', 3000, 'the art hovered');
  // off the art before kLongPressMs (500) from the touch: a longer hold opens the game's menu instead (the
  // hover and its sound are waited for after the lift, a busy machine takes long over them)
  await sleep(Math.max(0, 250 - (Date.now() - held)));
  await touch('touchMove', [empty]);
  await during(n, 'the hover sound');
  await touch('touchEnd', []);
  // the gear, tapped
  const rects = await t.ev('Module.launcherSettings.rects');
  const gear = await toPage(t, rects[0] + rects[2] / 2, rects[1] + rects[3] / 2);
  await ios();
  n = await starts();
  await t.tap(...gear);
  await t.until('Module.launcherSettings.open', 3000, 'the gear opens them');
  await during(n, 'the gear sound');
  await sleep(800);
  const check = async (what, want) => {
    const all = await evs(), sounds = await t.ev('__sounds.slice()');
    log(what, soundsOnce(all, sounds, want) || 'ok', JSON.stringify(sounds), all.map((e) => e.vid + ' ' + e.ev).join(', '));
    assert.equal(soundsOnce(all, sounds, want), '', what);
  };
  // the check catches a sound twice: asked twice, a voice started again, one voice more than sounds, a click before
  // its hover
  const ev2 = (l) => l.map(([vid, ev]) => ({ vid, ev }));
  assert.equal(soundsOnce(ev2([[1, 'start'], [1, 'end'], [2, 'start'], [2, 'end']]), ['hover', 'click'], ['hover', 'click']), '');
  for (const [e, s] of [[[[1, 'start'], [1, 'end'], [2, 'start'], [2, 'end']], ['hover', 'click', 'click']],
    [[[1, 'start'], [1, 'end'], [2, 'start'], [2, 'end'], [2, 'start'], [2, 'end']], ['hover', 'click']],
    [[[1, 'start'], [1, 'end'], [2, 'start'], [2, 'end'], [3, 'start'], [3, 'end']], ['hover', 'click']],
    [[[1, 'start'], [1, 'end'], [2, 'start'], [2, 'end']], ['click', 'hover']]])
    assert.notEqual(soundsOnce(ev2(e), s, ['hover', 'click']), '', 'the check sees ' + JSON.stringify([e, s]));
  // the art's hover, then the gear's lift: its hover and its click (owner: hover then click), once each
  await check('hover and gear', ['hover', 'hover', 'click']);
  assert.equal(await t.ev('!!self.bloomooGame'), false, 'no game picked');
  // the background: the sound held and the context stopped; back, the hover sounds once more
  await t.ev(`self.vis = 'visible'; Object.defineProperty(document, 'visibilityState', { configurable: true, get: () => vis });
    Object.defineProperty(document, 'hidden', { configurable: true, get: () => vis === 'hidden' }); 1`);
  const show = (v) => t.ev(`vis = '${v}', document.dispatchEvent(new Event('visibilitychange')), 1`);
  await t.tap(...gear);
  await t.until('!Module.launcherSettings.open', 3000, 'the gear closes them');
  await sleep(800);
  await show('hidden');
  await t.until(`audio.state === 'suspended'`, 3000, 'the context stops in the background');
  await t.ev('Module.audioOutWatch(), __sounds.length = 0, 1');
  await show('visible');
  await ios();
  await t.until(`audio.state === 'running'`, 3000, 'the sound back');
  await sleep(300);
  await touch('touchStart', [art]);
  await t.until('Module.launcherHover >= 0', 3000, 'the art hovered again');
  await during(0, 'the hover sound after the background');
  await sleep(600);
  await touch('touchMove', [empty]);
  await touch('touchEnd', []);
  await check('after the background', ['hover']);
  assert.deepEqual(t.errors, []);
  await t.close();
}

// the save box's state buttons on rikn, the semantic state (web/saves.js, every game): a tap on save state
// makes a slot and no file; held, a slot and its zip downloaded (<game>-state-YYYY-MM-DD_HH-MM-SS.zip, the slot's bytes);
// held load state opens the picker, the press loads nothing, the picked file is shown for a yes and the game starts
// again from it; a tap loads the newest slot; a fresh page of the same browser has the slots and loads the file too,
// picked by a finger held
async function stateFiles() {
  const Z = require('../../web/saves.js');
  const t = await tab();
  const dir = mkTemp('launcher-e2e-state-');
  await send('Browser.setDownloadBehavior', { behavior: 'allowAndName', downloadPath: dir, browserContextId: t.browserContextId, eventsEnabled: true });
  const downloads = new Map();
  listeners.add((m) => {
    if (m.method === 'Browser.downloadWillBegin') downloads.set(m.params.guid, { name: m.params.suggestedFilename });
    if (m.method === 'Browser.downloadProgress' && m.params.state === 'completed' && downloads.has(m.params.guid)) downloads.get(m.params.guid).done = true;
  });
  await send('Page.setInterceptFileChooserDialog', { enabled: true }, t.sessionId);
  const choosers = [];
  listeners.add((m) => { if (m.sessionId === t.sessionId && m.method === 'Page.fileChooserOpened') choosers.push(m.params.backendNodeId); });
  const msg = `document.querySelector('#savebox .msg').textContent`;
  const box = async () => {
    // a real download, no share sheet
    await t.ev(`navigator.canShare = () => false; Module.showSaveBox(), 1`);
    await t.until(`!!document.getElementById('savebox') && !!document.getElementById('savebox').parentNode`, 5000, 'the box');
  };
  // a press of the button, held ms. by the page's clock, not this side's: a game frame that holds the page's
  // thread (a scene's load, a collection) would make a short press long there, or let go of a long one before its
  // arming (1 in 10 runs). a tap goes as one press and its release at once, its text read before; a hold lets go once
  // the button says it is armed (LONG_MS on the page), its text then
  const hold = async (sel, ms) => {
    const [x, y] = await t.center(sel);
    const q = `document.querySelector(${JSON.stringify(sel)}).textContent`;
    const before = await t.ev(q);
    await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y }, t.sessionId);
    await send('Input.dispatchMouseEvent', { type: 'mousePressed', x, y, button: 'left', clickCount: 1 }, t.sessionId);
    let text = before;
    if (ms >= 600) text = await t.until(`/^Release/.test(${q}) && ${q}`, 10000, sel + ' armed');
    await send('Input.dispatchMouseEvent', { type: 'mouseReleased', x, y, button: 'left', clickCount: 1 }, t.sessionId);
    return text;
  };
  // a finger held on a button until it says it is armed
  const fingerHeld = async (tt, sel, x, y) => {
    await send('Input.dispatchTouchEvent', { type: 'touchStart', touchPoints: [{ x, y }] }, tt.sessionId);
    const q = `document.querySelector(${JSON.stringify(sel)}).textContent`;
    return tt.until(`/^Release/.test(${q}) && ${q}`, 10000, sel + ' armed by a finger');
  };
  const start = async () => {
    await t.go('?nosw&game=rikn');
    await gameRuns(t);
    await t.until('Module.realPicture && Module.gameMs > 3000 && !!Module.showSaveBox', 90000, 'the scene');
    await box();
  };
  // the semantic state: its slots in this browser, newest first
  const SEM = 'BloomooSaves.page.sem';
  const rows = () => t.ev(`${SEM}.list().then((l) => l.map((r) => ({ id: r.id, gameMs: r.gameMs, scene: r.scene, size: r.size })))`);
  // (and not greyed while the engine loads: a press then reaches nothing)
  const idle = () => t.until(`['.ss', '.ls'].every((c) => { const b = document.querySelector('#savebox ' + c); return !b.disabled && !b.classList.contains('wait'); })`, 30000, 'the box takes a press');
  // a state the game started again from (app_main.cpp Module.semStateLoaded: the pass, the clock, the scene), its
  // game running again
  const loaded = async (what) => {
    const at = await t.until(`Module.semStateLoaded || (document.querySelector('#savebox .msg.err') || {}).textContent`, 120000, what);
    assert.ok(typeof at === 'object', what + ': ' + at);
    await t.until('Module.gameMs > 0 && !!Module.showSaveBox', 60000, what + ': the game on');
    return at;
  };
  await start();
  assert.equal(await t.ev(`typeof ${SEM}.ask`), 'function', 'rikn on the semantic state');
  assert.deepEqual(await rows(), [], 'no slot yet');
  await idle();
  // a tap: a slot, no file
  assert.equal(await hold('#savebox .ss', 50), 'Save state');
  await t.until(`/^State saved \\(\\d+(\\.\\d)? (kB|MB)\\)\\.$/.test(${msg})`, 30000, 'a tap saves');
  await t.until(`document.querySelectorAll('#savebox .state').length === 1`, 5000, 'its row');
  assert.equal((await rows()).length, 1, 'one slot');
  await sleep(1000);
  assert.equal(downloads.size, 0, 'no file for a tap');
  // held: saved again into a slot and its zip downloaded
  await idle();
  const t0 = Date.now();
  // held until the state is saved and its row is in the list: the centred panel moves up under the still mouse (the
  // flake of 1 in 6 runs: a save done before the release let it fall beside the button, nothing handed over).
  // released where it was pressed, it hands the file over
  {
    const [x, y] = await t.center('#savebox .ss');
    await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y }, t.sessionId);
    await send('Input.dispatchMouseEvent', { type: 'mousePressed', x, y, button: 'left', clickCount: 1 }, t.sessionId);
    assert.equal(await t.until(`/^Release/.test(document.querySelector('#savebox .ss').textContent) && document.querySelector('#savebox .ss').textContent`, 10000, 'armed'),
      'Release to download state', 'the held button says what comes');
    await t.until(`document.querySelectorAll('#savebox .state').length === 2`, 30000, 'saved while held');
    const moved = await t.ev(`(() => { const b = document.querySelector('#savebox .ss').getBoundingClientRect(); return b.top + b.height / 2; })()`);
    log('held save: the button moved', (moved - y).toFixed(1), 'px under the mouse');
    await send('Input.dispatchMouseEvent', { type: 'mouseReleased', x, y, button: 'left', clickCount: 1 }, t.sessionId);
  }
  await t.until(`/^Saved as /.test(${msg})`, 60000, 'the state downloaded').catch(async (e) => {
    throw new Error(e.message + ': the box says ' + JSON.stringify(await t.ev(msg)) + ', ss ' + JSON.stringify(await t.ev(`document.querySelector('#savebox .ss').textContent + ' ' + document.querySelector('#savebox .ss').className`)) + ', downloads ' + JSON.stringify([...downloads.values()]));
  });
  for (let i = 0; i < 100 && !downloads.size; i++) await sleep(100);
  const [guid, d] = [...downloads][0];
  for (let i = 0; i < 300 && !d.done; i++) await sleep(100);
  assert.ok(d.done, 'the download completed');
  assert.equal(downloads.size, 1, 'one file');
  assert.match(d.name, /^rikn-state-\d{4}-\d\d-\d\d_\d\d-\d\d-\d\d\.zip$/);
  assert.equal(await t.ev(msg), 'Saved as ' + d.name);
  const file = path.join(dir, d.name);
  fs.renameSync(path.join(dir, guid), file);
  const bytes = new Uint8Array(fs.readFileSync(file));
  const s = await Z.semStateFromZip(bytes);
  await sleep(1000);
  const two = await rows();
  log('state file', d.name, (bytes.length / 1024).toFixed(0), 'kB,', s.meta.scene, 'at', s.meta.gameMs, 'ms,', Date.now() - t0, 'ms from the press');
  assert.equal(two.length, 2, 'the held save is a slot too, and the release after a long press is no tap');
  assert.equal(s.meta.game, 'rikn');
  assert.equal(s.meta.gameMs, two[0].gameMs, 'the state just saved');
  assert.equal(s.meta.scene, two[0].scene, 'its scene');
  // (the open box holds the game: the two may have the same time)
  assert.ok(s.meta.gameMs >= two[1].gameMs, 'not before the tap\'s');
  const slotZip = await t.ev(`${SEM}.zip(${two[0].id}).then((z) => { let b = ''; for (let i = 0; i < z.length; i += 32768) b += String.fromCharCode.apply(null, z.subarray(i, i + 32768)); return btoa(b); })`);
  assert.ok(Buffer.from(bytes).equals(Buffer.from(slotZip, 'base64')), 'the file is the slot\'s zip');
  // the game goes on and a tap keeps a later state in a slot of its own; then held load state opens the picker
  // (nothing loaded by the press itself), the picked file is shown for a yes, and the game starts again from it
  await t.ev('Module.hideSaveBox(), 1');
  await sleep(1500);
  await box();
  assert.ok(await t.ev('Module.gameMs') > s.meta.gameMs + 500, 'the game went on');
  await idle();
  await hold('#savebox .ss', 50);
  await t.until(`document.querySelectorAll('#savebox .state').length === 3`, 30000, 'a later state in a slot');
  const three = await rows();
  assert.ok(three[0].gameMs > s.meta.gameMs, 'the newest slot is the later state');
  await idle();
  await t.ev(`document.querySelector('#savebox .msg').textContent = '', delete Module.semStateLoaded, 1`);
  assert.equal(await hold('#savebox .ls', 700), 'Release to load a state file');
  for (let i = 0; i < 50 && !choosers.length; i++) await sleep(100);
  assert.equal(choosers.length, 1, 'the picker opened');
  await sleep(500);
  assert.equal(await t.ev(msg), '', 'nothing loaded by the press itself');
  assert.equal(await t.ev('!!Module.semStateLoaded'), false, 'nothing loaded by the press itself');
  // the picked file loads at once: the box asks nothing
  await send('DOM.setFileInputFiles', { files: [file], backendNodeId: choosers.shift() }, t.sessionId);
  let at = await loaded('the state from the file');
  log('file loaded:', JSON.stringify(at));
  assert.equal(at.scene.toUpperCase(), s.meta.scene.toUpperCase(), 'the file\'s scene');
  assert.equal(at.clock, s.meta.gameMs, 'the file\'s time');
  // the slots outlive the restart; a tap on load state loads the newest of them, not the file
  await box();
  await t.until(`document.querySelectorAll('#savebox .state').length === 3`, 10000, 'the slots after the restart');
  await idle();
  await t.ev('delete Module.semStateLoaded, 1');
  await hold('#savebox .ls', 50);
  at = await loaded('a tap loads the newest slot');
  assert.equal(at.clock, three[0].gameMs, 'the newest slot\'s state');
  assert.deepEqual(t.errors, []);
  // a page of its own: the slots are this browser's, so they are there; the file saved in the other page loads
  // here too (the same game and release), picked by a finger held this time
  await start();
  await t.until(`document.querySelectorAll('#savebox .state').length === 3`, 10000, 'the slots in the new page');
  await idle();
  await t.ev('delete Module.semStateLoaded, 1');
  await send('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 5 }, t.sessionId);
  const [lx, ly] = await t.center('#savebox .ls');
  assert.equal(await fingerHeld(t, '#savebox .ls', lx, ly), 'Release to load a state file', 'a finger held');
  await send('Input.dispatchTouchEvent', { type: 'touchEnd', touchPoints: [] }, t.sessionId);
  for (let i = 0; i < 50 && !choosers.length; i++) await sleep(100);
  assert.equal(choosers.length, 1, 'the picker in the new page');
  await sleep(500);
  assert.equal(await t.ev('!!Module.semStateLoaded'), false, 'nothing loaded by the finger itself');
  await send('DOM.setFileInputFiles', { files: [file], backendNodeId: choosers.shift() }, t.sessionId);
  at = await loaded('the other page\'s state');
  assert.equal(at.scene.toUpperCase(), s.meta.scene.toUpperCase(), 'its scene');
  assert.equal(at.clock, s.meta.gameMs, 'its time');
  const ms = await t.ev('Module.gameMs');
  await sleep(1000);
  assert.ok(await t.ev('Module.gameMs') > ms, 'the game goes on');
  assert.deepEqual(t.errors, []);
  await t.close();
  // an iphone's safari (its user agent, a finger): a press held past its tap time is no gesture there, so the
  // release leaves the picker to the browser's own click on it (web/saves.js holdPick): here no click comes after
  // the long press, the button says "Tap to choose a state file", the tap's own click opens the picker (no
  // script click). the picked file loads at once
  {
    const ti = await tab();
    await send('Emulation.setUserAgentOverride', { userAgent: 'Mozilla/5.0 (iPhone; CPU iPhone OS 18_0 like Mac OS X) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/18.0 Mobile/15E148 Safari/604.1' }, ti.sessionId);
    await send('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 5 }, ti.sessionId);
    await send('Page.setInterceptFileChooserDialog', { enabled: true }, ti.sessionId);
    const iosChoosers = [];
    listeners.add((m) => { if (m.sessionId === ti.sessionId && m.method === 'Page.fileChooserOpened') iosChoosers.push(m.params.backendNodeId); });
    await ti.go('?nosw&game=rikn');
    await gameRuns(ti);
    await ti.until('Module.realPicture && Module.gameMs > 3000 && !!Module.showSaveBox', 90000, 'the scene');
    await ti.ev(`Module.showSaveBox(), 1`);
    await ti.until(`!!document.getElementById('savebox') && !document.querySelector('#savebox .ls').disabled && !document.querySelector('#savebox .ls').classList.contains('wait')`, 30000, 'the box takes a press');
    await ti.ev('delete Module.semStateLoaded, 1');
    const [ix, iy] = await ti.center('#savebox .ls');
    assert.equal(await fingerHeld(ti, '#savebox .ls', ix, iy), 'Release to load a state file', 'ios: a finger held');
    await send('Input.dispatchTouchEvent', { type: 'touchEnd', touchPoints: [] }, ti.sessionId);
    await sleep(600);
    if (!iosChoosers.length) {
      assert.equal(await ti.ev(`document.querySelector('#savebox .ls').textContent`), 'Tap to choose a state file', 'ios: the release asks for a tap');
      assert.equal(await ti.ev('!!Module.semStateLoaded'), false, 'nothing loaded by the release');
      await ti.tap(ix, iy);
      for (let i = 0; i < 50 && !iosChoosers.length; i++) await sleep(100);
    }
    assert.equal(iosChoosers.length, 1, 'ios: the picker by the browser\'s own click');
    await send('DOM.setFileInputFiles', { files: [file], backendNodeId: iosChoosers.shift() }, ti.sessionId);
    at = await ti.until('Module.semStateLoaded', 120000, 'ios: the picked state');
    assert.equal(at.clock, s.meta.gameMs, 'ios: its time');
    log('ios: the picker by its own click, the file loaded at once');
    // and a tap is still the button's (the newest slot: this fresh browser has none), no picker
    await ti.until('Module.gameMs > 0 && !!Module.showSaveBox', 60000, 'ios: the game on');
    await ti.ev(`Module.showSaveBox(), 1`);
    await ti.until(`!!document.getElementById('savebox') && !document.querySelector('#savebox .ls').disabled && !document.querySelector('#savebox .ls').classList.contains('wait')`, 30000, 'the box takes a press');
    await ti.tap(...(await ti.center('#savebox .ls')));
    await ti.until(`document.querySelector('#savebox .msg').textContent === 'No state saved yet.'`, 10000, 'ios: a tap is the button\'s');
    await sleep(500);
    assert.equal(iosChoosers.length, 0, 'ios: no picker for a tap');
    // held save state: the release after the hold is no gesture there either, so the saved file waits for a tap
    // ("Tap to save the state file"), whose click hands it over (a download here, no share sheet)
    {
      await ti.until('Module.gameMs > 0 && !!Module.showSaveBox', 60000, 'ios: the game on');
      const dl = mkTemp('launcher-e2e-ios-');
      await send('Browser.setDownloadBehavior', { behavior: 'allowAndName', downloadPath: dl, browserContextId: ti.browserContextId, eventsEnabled: true });
      const iosDownloads = new Map();
      listeners.add((m) => {
        if (m.method === 'Browser.downloadWillBegin' && m.params.frameId) iosDownloads.set(m.params.guid, { name: m.params.suggestedFilename });
        if (m.method === 'Browser.downloadProgress' && m.params.state === 'completed' && iosDownloads.has(m.params.guid)) iosDownloads.get(m.params.guid).done = true;
      });
      await ti.ev(`navigator.canShare = () => false; Module.showSaveBox(), 1`);
      await ti.until(`!!document.getElementById('savebox') && !document.querySelector('#savebox .ss').disabled && !document.querySelector('#savebox .ss').classList.contains('wait')`, 30000, 'ios: save state takes a press');
      const [sx, sy] = await ti.center('#savebox .ss');
      assert.equal(await fingerHeld(ti, '#savebox .ss', sx, sy), 'Release to download state', 'ios: save held');
      await send('Input.dispatchTouchEvent', { type: 'touchEnd', touchPoints: [] }, ti.sessionId);
      await ti.until(`document.querySelector('#savebox .ss').textContent === 'Tap to save the state file'`, 60000, 'ios: the saved file waits for a tap').catch(async (e) => {
        throw new Error(e.message + ': the box says ' + JSON.stringify(await ti.ev(`document.querySelector('#savebox .msg').textContent + ' | ss ' + document.querySelector('#savebox .ss').textContent + ' ' + document.querySelector('#savebox .ss').className + ' | engineLoading ' + Module.engineLoading`)) + ' console ' + ti.console.slice(-6).join(' / '));
      });
      await sleep(500);
      assert.equal(iosDownloads.size, 0, 'ios: nothing handed over by the release');
      // (where the button is now: the new slot's row moved the centred panel)
      await ti.tap(...(await ti.center('#savebox .ss')));
      for (let i = 0; i < 100 && ![...iosDownloads.values()].some((d) => d.done); i++) await sleep(100);
      const got = [...iosDownloads.values()].find((d) => d.done);
      assert.ok(got, 'ios: the tap downloads the state');
      assert.match(got.name, /^rikn-state-\d{4}-\d\d-\d\d_\d\d-\d\d-\d\d\.zip$/);
      assert.equal(await ti.ev(`document.querySelector('#savebox .ss').textContent`), 'Save state', 'ios: the button as it was');
      log('ios: held save state, the tap after it downloads ' + got.name);
      fs.rmSync(dl, { recursive: true, force: true });
    }
    assert.deepEqual(ti.errors, []);
    await ti.close();
  }
  fs.rmSync(dir, { recursive: true, force: true });
  log('state files ok');
}

// the sound after a loaded state ("music goes bad after save state load", seen in risp, "should also work in
// all 6 games"). the semantic state (web/saves.js semAsk, Module.semRequest; a load starts the game again from it)
// brings the engine's side back (the unit's music name, risp's +0xe4, the stream's reader and ring, its 50 ms timer,
// every voice's place, loop, volume and pan, the sequences and their pending events); the sound out (audioout.js)
// lies outside it: cleared as the running game ends, it starts the state's voices from their places. each game: its first scene with music (a) and the scene it goes on to by
// itself (b, other music or the same going on; rikwa's cutscene goes on at a click):
//   mid-music: saved in a, loaded 2 s later in a
//   across a scene change: saved in a, loaded in b
// each load: the saved scene and music, the sound out cleared once and then starting only the loaded voices from
// their places, heard where the state has music. ONLY=stateMusic GAMES=risp,riu,...
// nothing of a game comes before its tile is clicked: the
// pointer on each tile in turn, a finger down on one (no lift: no pick), then 3 s of the launcher by itself; not
// one request for a game's data (data/<game>/..., the shared files) in all that time
async function noPreloadBeforeClick() {
  const t = await tab();
  await t.go('?nosw');
  await inLauncher(t);
  await t.until('Module.pictureShown', 30000, 'the launcher drawn');
  await sleep(1500);
  t.requests.length = 0;
  for (const g of Object.keys(ART)) {
    const [x, y] = await toPage(t, ...ART[g]);
    await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y }, t.sessionId);
    await sleep(700);
  }
  const [tx, ty] = await toPage(t, ...ART.riu);
  await send('Input.dispatchTouchEvent', { type: 'touchStart', touchPoints: [{ x: tx, y: ty }] }, t.sessionId);
  await sleep(3000);
  const games = t.requests.filter((u) => /\/data\/(?!launcher\/)/.test(u));
  assert.deepEqual(games, [], 'no game data before a click: ' + games.slice(0, 5).join(' '));
  assert.equal(await t.ev('!!self.bloomooGame'), false, 'no game picked');
  log('no game data before a click: ' + t.requests.length + ' requests, none of a game');
  await t.close();
}

const STATE_MUSIC = {
  risp: ['INTRO1', 'INTRO2'], riu: ['S1_0_INTRO1', 'S2_0_INTRO2'], ric: ['INTRO_1', 'INTRO_2'],
  rikn: ['CUTSCENKI', 'MENUSLOTY'], rikwa: ['CUTSCENKI', 'MG', [400, 300]], riwc: ['CS_INTRO0', 'CS_INTRO1'],
};
// (the state is saved and loaded as the save box's buttons do it, by its calls: BloomooSaves.page.sem)
async function stateMusic(game) {
  const [a, b, skip] = STATE_MUSIC[game];
  const t = await tab();
  // closed whatever happens: a tab left open by a failed run keeps the next run's tab in the background, where the
  // game holds (REPEAT)
  try {
    // the launcher first: a click where no art is wakes the sound (index.html unlockAudio), then the game's art starts
    // it in the same page, so no click reaches the game
    await t.go('?nosw');
    await inLauncher(t);
    for (let i = 0; i < 30; i++) {
      await t.click(...(await toPage(t, 400, 40)));
      await sleep(200);
      if (await t.ev(`!!(Module.SDL3 && Module.SDL3.audioContext && Module.SDL3.audioContext.state === 'running')`)) break;
    }
    await sleep(500);
    await t.click(...(await toPage(t, ...ART[game])));
    await gameRuns(t);
    await t.until('Module.audioOutNode', 30000, 'the sound out');
    await t.ev('Module.audioOutWatch(), 1');
    const scene = () => t.ev(`Module.ccall('bloomoo_scene', 'string', [], []).toUpperCase()`);
    // the unit's name, the stream's file, playing, its reader's frame, its ring's frames, the ring's voice
    const music = async () => (await t.ev(`Module.ccall('bloomoo_music', 'string', [], [])`)).split('|');
    // the state saved (asked again while the game is at no save point yet), its zip kept in the page
    const SEM = 'BloomooSaves.page.sem';
    const save = async (what) => {
      for (let i = 0; i < 100; i++) {
        const why = await t.ev(`${SEM}.ask({ op: 'save' }, 3000).then((z) => { self.__stateZip = z; return ''; }, (e) => String(e.message))`);
        if (!why) return;
        if (!/^(the game is loading|a script is running|the game does not answer)/.test(why)) throw new Error(game + ' ' + what + ': the save refused: ' + why);
        await sleep(50);
      }
      throw new Error(game + ' ' + what + ': no save point');
    };
    // the mixer's voices: id, place, frames
    const voices = async () => (await t.ev(`Module.ccall('bloomoo_state_text', 'string', [], [])`)).split('\n')
      .map((l) => /^voice (\d+) pos (\S+) .* frames (\d+)$/.exec(l)).filter(Boolean).map((m) => ({ vid: +m[1], pos: +m[2], frames: +m[3] }));
    const inScene = (s) => t.until(`Module.ccall('bloomoo_scene', 'string', [], []).toUpperCase() === '${s}'`, 180000, game + ' in ' + s);
    // a load and what the sound out does after it
    const load = async (what, saved) => {
      // (a start that failed after the check: its reason kept, the save box of the game after takes the page's note)
      await t.ev(`Module.audioOutEvents.length = 0; delete Module.semStateLoaded; self.bloomooStateNote = self.__stateFailed = null;
        if (!Module.semStateFailed.kept) { const f = Module.semStateFailed; (Module.semStateFailed = (x) => { self.__stateFailed = x; f(x); }).kept = 1; } 1`);
      assert.equal(await t.ev(`${SEM}.load(self.__stateZip).then(() => '', (e) => String(e.message))`), '', what + ': the game takes the state');
      const got = await t.until('self.__stateFailed || Module.semStateLoaded || self.bloomooStateNote', 120000, what + ': started from the state');
      assert.ok(typeof got === 'object', what + ': the load failed: ' + got);
      // the voices and the music as the state put them back, before the game's first pass from it (app_main.cpp
      // Module.semStateLoaded): read now, the game has run on (a short voice of the state may be over)
      const vs = got.text.split('\n').map((l) => /^voice (\d+) pos (\S+) .* frames (\d+)$/.exec(l)).filter(Boolean).map((m) => ({ vid: +m[1], pos: +m[2], frames: +m[3] }));
      const now = got.music.split('|'), sc = await scene();
      assert.equal(sc, a, what + ': the saved scene (' + sc + ', the state\'s ' + got.scene + ' at pass ' + got.pass + ')');
      assert.deepEqual(now.slice(0, 3), saved.slice(0, 3), what + ': the saved music (the unit\'s name, the stream\'s file, playing)');
      if (vs.length) await t.until(`Module.audioOutEvents.some((e) => e.ev === 'start')`, 5000, what + ': the loaded voices started');
      await sleep(1500);
      const evs = await t.ev('Module.audioOutEvents.slice()');
      // the load's clear: the clears of one moment of the sound out (one for each voice it had), as the running game
      // ends. before it the game still ran its old timeline until it ended: a sound it started then (riwc's CS_INTRO0
      // mid-music, vid 5 at pos 384 some 14 ms before the clear) is the old timeline's, and that clear takes it. with no clear at all (no voice was playing) the loaded ones' first start is where the load begins
      const c0 = evs.findIndex((e) => e.ev === 'clear');
      let cut = -1;
      if (c0 >= 0) for (cut = c0; cut + 1 < evs.length && evs[cut + 1].ev === 'clear' && evs[cut + 1].at === evs[c0].at; cut++);
      const first = c0 >= 0 ? cut + 1 : evs.findIndex((e) => e.ev === 'start');
      const before = first < 0 ? evs : evs.slice(0, first), after = first < 0 ? [] : evs.slice(first);
      // every voice the sound out had is cleared (none dropped or kept on by a state; one that came to its end on the
      // way there is fine, one the old timeline started just before is cleared with them), the loaded ones start after
      const cleared = new Set(before.filter((e) => e.ev === 'clear').map((e) => e.vid));
      assert.ok(before.every((e) => e.ev === 'clear' || e.ev === 'end' || (e.ev === 'start' && cleared.has(e.vid))),
        what + ': the sound out cleared first ' + JSON.stringify(evs.slice(0, 8)));
      assert.ok(!after.some((e) => e.ev === 'clear'), what + ': cleared once ' + JSON.stringify(evs) + ' voices ' + JSON.stringify(vs));
      const starts = after.filter((e) => e.ev === 'start');
      // the state's own voices, each from its place: a sound within one audio buffer, the music ring's file frame
      // no further back than its ring behind the reader
      const ids = new Set(vs.map((v) => v.vid));
      // the state's voices start before any sound the game starts after the load. a voice of the state that never
      // starts ended in the game's first pass from it, before the sound out was told: saved within an audio buffer of
      // its end (riwc CS_INTRO0 mid-music, vid 3 saved at frame 55808 of 55904, 1 run in 6), so the first starts
      // after the load are not always the state's
      const firstOther = starts.findIndex((e) => !ids.has(e.vid));
      // (the message only when it fails: with no sound of after the load starts[firstOther] is nothing)
      starts.forEach((e, i) => {
        if (ids.has(e.vid) && firstOther >= 0 && i > firstOther)
          assert.fail(what + ': voice ' + e.vid + ' of the state starts after ' + starts[firstOther].vid + ', a sound of after the load ' + JSON.stringify({ vs, starts }));
      });
      for (const v of vs) {
        const s = starts.find((e) => e.vid === v.vid);
        if (!s) {
          assert.ok(v.frames - v.pos <= 4096, what + ': voice ' + v.vid + ' of the state never started, ' + (v.frames - v.pos) + ' frames before its end ' +
            JSON.stringify({ vs, starts }));
          continue;
        }
        if (+now[5] === v.vid) {
          const reader = +now[3], ring = +now[4];
          assert.ok(s.pos <= reader && s.pos >= reader - ring - 4096, what + ': the music from its place ' + JSON.stringify({ s, reader, ring }));
        } else {
          assert.ok(Math.abs(s.pos - v.pos) <= 4096, what + ': voice ' + v.vid + ' from its place ' + JSON.stringify({ s, v }));
        }
      }
      const stat = await t.ev('Module.audioOutStat');
      log('state music', game, what, now.join('|'), 'voices', JSON.stringify(vs), 'starts', JSON.stringify(starts), 'stat', JSON.stringify(stat));
      if (now[2] === '1') assert.ok(stat && stat.had > 0, what + ': heard, not silence');
    };
    await inScene(a);
    await sleep(2500);
    // mid-music: saved, on 2 s in the same scene, loaded
    await save('mid-music');
    const saved = await music();
    await sleep(2000);
    await load('mid-music', saved);
    // across a scene change: saved again, on to b and its music, loaded
    await save('across');
    const saved2 = await music();
    // rikwa's cutscene waits for a click
    if (skip) await t.click(...(await toPage(t, ...skip)));
    await inScene(b);
    await sleep(2500);
    log('state music', game, 'in ' + b, (await music()).join('|'));
    await load('across ' + a + ' to ' + b, saved2);
    assert.deepEqual(t.errors, []);
  } finally {
    await t.close().catch(() => {});
  }
}

// a game's exit to the launcher on a slow phone (the cpu 4 times slower). the launcher's picture (the one the page
// keeps) is up 50 ms after the game's last frame (the game's picture held that long on purpose), in
// the first frame from then, and answers a tap in the next frame; all that goes after it (the
// old instance, its threads, the saves' push, the memory zeroed, the next instance's start) holds no frame long, and
// the launcher's own picture comes after. two exits: one left alone, one with a tap in the picture's first frame, on
// rikn's art (that game again, no launcher between) or with '&st=1' on the gear (the launcher comes with its
// settings open). q: '&st=1' for the single thread build
async function exitTiming(q) {
  const t = await tab();
  await send('Page.addScriptToEvaluateOnNewDocument', { source: `self.exitLog = []; self.exitMark = (n) => exitLog.push([n, performance.now()]);
    self.longTasks = []; try { new PerformanceObserver((l) => l.getEntries().forEach((e) => longTasks.push([e.startTime, e.duration]))).observe({ type: 'longtask' }); } catch (e) {}
    self.frames = []; self.tapOn = null;
    (function f() {
      const now = performance.now(), box = document.getElementById('launcherHeld'), M = self.Module || {};
      const held = box && box.style.visibility !== 'hidden' ? box : null;
      frames.push([now, !!held, !!(M.pictureShown && !self.bloomooGame), !!(M.heldPick || self.bloomooGame), !!(held && held.dataset.settings)]);
      if (held && tapOn && !self.tapped) {
        // a tap where the picture has it, as the browser sends a finger's
        const p = M.launcherPicture, a = tapOn === 'gear' ? p.gear : p.arts.find((x) => x.key === tapOn), c = held.firstChild, r = c.getBoundingClientRect();
        const o = { bubbles: true, cancelable: true, clientX: r.left + (a.x + a.w / 2) * r.width / p.w, clientY: r.top + (a.y + a.h / 2) * r.height / p.h, pointerId: 1, pointerType: 'touch', isPrimary: true };
        c.dispatchEvent(new PointerEvent('pointerdown', o));
        c.dispatchEvent(new PointerEvent('pointerup', o));
        self.tapped = frames.length;
        exitMark('tap');
      }
      requestAnimationFrame(f);
    })();` }, t.sessionId);
  await t.go('?nosw' + (q || ''));
  await inLauncher(t);
  await t.until('Module.pictureShown && !!Module.launcherPicture', 30000, 'the launcher and its picture kept');
  const pick = async () => {
    await t.until('Module.pictureShown && !self.bloomooGame && !!Module.gameChosen', 60000, 'the launcher');
    await sleep(300);
    const [x, y] = await toPage(t, ...ART.rikn);
    await t.click(x, y);
  };
  const exit = async (tapOn) => {
    await gameRuns(t);
    await t.until('Module.realPicture && Module.gameMs > 2000 && Module.saveSynced === 1', 90000, 'the scene');
    await send('Emulation.setCPUThrottlingRate', { rate: 4 }, t.sessionId);
    await sleep(1000);
    await t.ev(`(() => {
      const wrap = (o, k, n) => { const f = o[k]; if (f.wrapped) return; (o[k] = function () { const r = f.apply(this, arguments); exitMark(n + (r === undefined ? '' : ' ' + r)); return r; }).wrapped = 1; };
      wrap(Module, 'launcherBack', 'launcher held'); wrap(Module, 'gameEnded', 'gameEnded'); wrap(Module, 'startEngine', 'startEngine');
      wrap(self, 'storeSaves', 'storeSaves'); wrap(self, 'newInstance', 'newInstance'); wrap(Module, 'firstPicture', 'first picture');
      exitLog.length = 0; frames.length = 0; longTasks.length = 0; self.tapped = 0; tapOn = ${JSON.stringify(tapOn)};
      exitMark('exit asked'); Module.exitRequest = 1; return 1;
    })()`);
    if (tapOn === 'gear') await t.until('Module.launcherSettings && Module.launcherSettings.open && Module.pictureShown', 120000, 'the launcher, its settings open');
    else if (tapOn) await t.until(`Module.gameMs > 0 && Module.gameId === '${tapOn}'`, 120000, 'the game picked on the picture');
    else await t.until('!Module.gameMs && !self.bloomooGame && Module.pictureShown', 120000, 'back at the launcher');
    await sleep(500);
    await send('Emulation.setCPUThrottlingRate', { rate: 1 }, t.sessionId);
    const [ex, fr, lt] = await t.ev('[exitLog, frames, longTasks]');
    const t0 = ex[0][1], at = (n) => (ex.find((e) => e[0] === n) || [0, NaN])[1];
    log('exit' + (q || '') + (tapOn ? ', a tap on ' + tapOn : '') + ', ms from the ask:\n' + ex.map(([n, a]) => '  ' + (a - t0).toFixed(0).padStart(6) + '  ' + n).join('\n'));
    assert.ok(!isNaN(at('launcher held 1')), 'the launcher\'s picture held');
    const shown = fr.findIndex((f) => f[1]), times = await t.ev('Module.launcherBackTimes');
    // the game's picture 50 ms, then the launcher's in the first frame from then (the timer's own lateness aside)
    const wait = times.shown - times.held;
    log('the game\'s last picture held', wait.toFixed(0), 'ms');
    assert.ok(wait >= 50 && wait < 50 + 300, 'the game\'s picture held 50 ms: ' + wait.toFixed(0));
    assert.ok(shown > 0 && fr[shown - 1][0] < times.shown + 1 && fr[shown][0] >= times.shown - 1, 'the launcher\'s picture in the frame after the wait');
    assert.ok(!fr.some((f, i) => i < shown && f[0] > at('launcher held 1') && f[1]), 'nothing of the launcher before the wait');
    const real = fr.findIndex((f) => f[2]), end = real >= 0 ? fr[real][0] + 300 : fr.at(-1)[0];
    let worst = [0, 0];
    for (let i = shown + 1; i < fr.length && fr[i][0] <= end; i++) if (fr[i][0] - fr[i - 1][0] > worst[1]) worst = [fr[i - 1][0] - t0, fr[i][0] - fr[i - 1][0]];
    log('long tasks', lt.filter((l) => l[0] >= t0).map(([s, d]) => (s - t0).toFixed(0) + '+' + d.toFixed(0)).join(' '));
    log('launcher picture', (fr[shown][0] - t0).toFixed(0), 'ms after the ask, its own', real >= 0 ? (fr[real][0] - t0).toFixed(0) : '-', 'longest frame after it', worst[1].toFixed(0), 'ms at', worst[0].toFixed(0));
    assert.ok(fr[shown][0] - t0 < 200, 'the launcher\'s picture at once after the wait: ' + (fr[shown][0] - t0).toFixed(0) + ' ms');
    if (tapOn) {
      const after = fr[await t.ev('self.tapped')];
      log('the tap answered', (after[0] - at('tap')).toFixed(0), 'ms after it');
      assert.ok(after && (tapOn === 'gear' ? after[1] && after[4] : !after[1] && after[3]), 'the tap answered in the next frame');
      if (tapOn !== 'gear') assert.ok(!fr.some((f) => f[2]), 'no launcher between');
    }
    // (a pick starts its game, whose own start is no part of this)
    if (tapOn !== 'rikn') assert.ok(worst[1] < 50, 'no long frame after the launcher\'s picture: ' + worst[1].toFixed(0) + ' ms');
  };
  await pick();
  await exit(null);
  await pick();
  await exit(q ? 'gear' : 'rikn');
  assert.deepEqual(t.errors, []);
  await t.close();
}

// launcher, game, launcher, game, launcher in one page: one canvas element and one gl context (and its presenter's
// programs) the whole way, none made again for a game or for the way back (web/index.html newInstance, video.cpp
// createRenderer). with the times of each switch and the frames the page showed black in it
async function oneCanvas(renderer) {
  const t = await tab();
  await send('Page.addScriptToEvaluateOnNewDocument', { source: `(() => {
    const get = HTMLCanvasElement.prototype.getContext;
    self.mainContexts = new Set(); self.mainCanvases = new Set();
    HTMLCanvasElement.prototype.getContext = function (k, o) {
      const g = get.call(this, k, /webgl/.test(k) ? { ...o, preserveDrawingBuffer: true } : o);
      if (this.id === 'canvas' && g) mainContexts.add(g);
      return g;
    };
    const T = document.createElement('canvas'); T.width = T.height = 32;
    const c = T.getContext('2d', { willReadFrequently: true });
    // the lit pixels of what is on top in the middle of the page, at 32 x 32
    const lit = () => {
      let el = document.elementFromPoint(innerWidth / 2, innerHeight / 2);
      if (el && el.id === 'launcherHeld') el = el.querySelector('canvas');
      if (!el || el.tagName !== 'CANVAS' || !el.width || !el.height) return 0;
      c.globalCompositeOperation = 'copy';
      c.drawImage(el, 0, 0, el.width, el.height, 0, 0, 32, 32);
      const d = c.getImageData(0, 0, 32, 32).data;
      let n = 0;
      for (let i = 0; i < d.length; i += 4) if (d[i] + d[i + 1] + d[i + 2] > 60) n++;
      return n;
    };
    self.switchFrames = null;
    (function f() {
      if (self.Module && Module.canvas) mainCanvases.add(Module.canvas);
      if (switchFrames) switchFrames.push([performance.now(), lit()]);
      requestAnimationFrame(f);
    })();
  })();` }, t.sessionId);
  await t.go('?nosw' + (renderer ? '&renderer=' + renderer : ''));
  await inLauncher(t);
  await t.until('Module.pictureShown', 30000, 'the launcher drawn');
  // (MEASURE=1: an older page, whose presenter has no context(), is measured and its canvases counted, nothing asserted)
  const ctxOf = 'Module.present.context ? Module.present.context() : null';
  await t.ev(`self.c0 = Module.canvas, self.g0 = ${ctxOf}, self.p0 = Module.present, 1`);
  const kind = await t.ev('Module.present.kind()');
  const same = async (what, presenterToo) => {
    const [canvas, context, ctxs, els, ids, over, presenter] = await t.ev(`[Module.canvas === c0, ${ctxOf} === g0, mainContexts.size, mainCanvases.size,
      document.querySelectorAll('canvas#canvas').length, document.querySelectorAll('#canvas2d').length, Module.present === p0]`);
    log(`one canvas: ${what}: same canvas ${canvas}, canvases ${els}, gl contexts ${ctxs}, 2d canvases ${over}, same presenter ${presenter}`);
    if (process.env.MEASURE) return;
    assert.ok(canvas && els === 1 && ids === 1, what + ': the one canvas');
    assert.ok(context, what + ': the one context');
    assert.ok(ctxs === (kind === '2d' ? 0 : 1), what + ': one gl context asked for: ' + ctxs);
    assert.ok(over <= 1, what + ': one 2d canvas at most: ' + over);
    if (presenterToo) assert.ok(presenter, what + ': the launcher\'s presenter goes on as the game\'s');
  };
  const timed = async (start, until, what) => {
    await t.ev('self.switchFrames = [], self.switchAt = performance.now(), 1');
    await start();
    await t.until(until, 90000, what);
    const [fr, at] = await t.ev('[switchFrames, switchAt]');
    await t.ev('self.switchFrames = null, 1');
    let black = 0, longest = 0;
    for (let i = 0; i < fr.length; i++) {
      if (!fr[i][1]) black++;
      if (i) longest = Math.max(longest, fr[i][0] - fr[i - 1][0]);
    }
    const ms = (fr.length ? fr.at(-1)[0] : performance.now()) - at;
    log(`one canvas${renderer ? ' ' + renderer : ''} (${kind}): ${what} ${ms.toFixed(0)} ms, ${fr.length} frames, ${black} black, longest ${longest.toFixed(0)} ms`);
    return { ms, black, frames: fr.length };
  };
  for (const g of ['rikn', 'rikwa']) {
    await t.until('Module.pictureShown && !self.bloomooGame && !!Module.gameChosen && !document.getElementById("launcherHeld")', 60000, 'the launcher');
    await sleep(300);
    const [x, y] = await toPage(t, ...ART[g]);
    await timed(() => t.click(x, y), `Module.realPicture && Module.gameId === '${g}'`, 'launcher to ' + g);
    await same('in ' + g, g === 'rikn');
    await t.until('Module.gameMs > 2000 && Module.saveSynced === 1', 60000, g + ' going');
    await timed(() => t.ev('Module.exitRequest = 1, 1'), '!Module.gameMs && !self.bloomooGame && Module.pictureShown && !document.getElementById("launcherHeld")', g + ' back to the launcher');
    await same('back from ' + g);
    if (kind !== '2d' && !process.env.MEASURE) assert.ok(await t.ev('Module.present.reused()'), 'the next instance\'s presenter took the programs over');
  }
  assert.deepEqual(t.errors, []);
  await t.close();
}

// every frame the page shows around a pick, from the launcher to the game's first lasting picture: a 32 x 24 copy of
// what is on top in the middle of the page each animation frame (FRAMES_OUT=dir also writes each as a png there)
const FRAME_RECORDER = `(() => {
  const get = HTMLCanvasElement.prototype.getContext;
  HTMLCanvasElement.prototype.getContext = function (k, o) { return get.call(this, k, /webgl/.test(k) ? { ...o, preserveDrawingBuffer: true } : o); };
  const T = document.createElement('canvas'); T.width = 32; T.height = 24;
  const c = T.getContext('2d', { willReadFrequently: true });
  const B = document.createElement('canvas'); B.width = 200; B.height = 150;
  const b = B.getContext('2d');
  self.pickFrames = null;
  (function f() {
    if (self.pickFrames) {
      let el = document.elementFromPoint(innerWidth / 2, innerHeight / 2);
      if (el && el.id === 'launcherHeld') el = el.querySelector('canvas');
      let px = null, big = null;
      if (el && el.tagName === 'CANVAS' && el.width && el.height) {
        c.globalCompositeOperation = 'copy';
        c.drawImage(el, 0, 0, el.width, el.height, 0, 0, 32, 24);
        px = Array.from(c.getImageData(0, 0, 32, 24).data).filter((v, i) => i % 4 !== 3);
        if (self.pickFramesBig) { b.drawImage(el, 0, 0, el.width, el.height, 0, 0, 200, 150); big = B.toDataURL('image/png'); }
      }
      // ov: the page's text over the game ('downloading... 99.9%'), held: the engine's frames held back so far
      const ld = document.getElementById('loading');
      pickFrames.push({ t: performance.now(), px, big, real: !!(self.Module && Module.realPicture),
        ov: ld && ld.style.display !== 'none' ? ld.textContent : '', held: (self.Module && Module.startHeld) || 0 });
    }
    requestAnimationFrame(f);
  })();
})();`;
const litShare = (px) => { if (!px) return 0; let n = 0; for (let i = 0; i < px.length; i += 3) if (px[i] + px[i + 1] + px[i + 2] > 90) n++; return n / (px.length / 3); };
const frameDiff = (a, b) => { if (!a || !b) return 255; let d = 0; for (let i = 0; i < a.length; i++) d += Math.abs(a[i] - b[i]); return d / a.length; };

// a game picked in the launcher, the frames the page shows from the click on until its first lasting picture. a picture
// the game left before it settled (ric's START over the hills: its __INIT__ goes on into INTRO_1 at once) must not
// come up between the launcher and the game, and neither may the launcher come back once it was gone.
// returns the time from the click to the game's first real picture
async function pickFrames(game, throttled) {
  const t = await tab();
  await send('Page.addScriptToEvaluateOnNewDocument', { source: FRAME_RECORDER }, t.sessionId);
  if (throttled) await send('Network.emulateNetworkConditions', { offline: false, latency: 40, downloadThroughput: 8000 * 1000 / 8, uploadThroughput: 4e6 / 8 }, t.sessionId);
  await t.go('?nosw');
  await inLauncher(t);
  await t.until('Module.pictureShown', throttled ? 120000 : 30000, 'the launcher drawn');
  await sleep(500);
  const out = process.env.FRAMES_OUT;
  const [x, y] = await toPage(t, ...ART[game]);
  await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y }, t.sessionId);
  await sleep(300);
  await t.ev(`self.pickFramesBig = ${!!out}, self.pickFrames = [], 1`);
  await sleep(200);
  const clickAt = await t.ev('performance.now()');
  await send('Input.dispatchMouseEvent', { type: 'mousePressed', x, y, button: 'left', clickCount: 1 }, t.sessionId);
  await send('Input.dispatchMouseEvent', { type: 'mouseReleased', x, y, button: 'left', clickCount: 1 }, t.sessionId);
  await t.until('Module.realPicture && Module.gameId === ' + JSON.stringify(game), throttled ? 300000 : 120000, game + "'s first picture");
  await sleep(3000);
  const fr = await t.ev('(() => { const f = pickFrames; self.pickFrames = null; return f; })()');
  const launcher = fr.find((f) => f.t < clickAt && f.px)?.px;
  if (out) {
    const dir = path.join(out, game + (throttled ? '-slow' : ''));
    fs.mkdirSync(dir, { recursive: true });
    fr.forEach((f, i) => { if (f.big) fs.writeFileSync(path.join(dir, String(i).padStart(4, '0') + '_' + Math.round(f.t - clickAt) + 'ms' + (f.real ? '_real' : '') + '.png'), Buffer.from(f.big.split(',')[1], 'base64')); });
  }
  // the frames after the click: the launcher (with the hand), black (the page's, the hand on it) or the game's
  const kinds = fr.filter((f) => f.t >= clickAt && f.px).map((f) => ({ t: f.t - clickAt, lit: litShare(f.px), toLauncher: frameDiff(f.px, launcher), real: f.real, px: f.px, ov: f.ov, held: f.held }));
  const firstReal = kinds.findIndex((k) => k.real);
  const loadMs = firstReal >= 0 ? kinds[firstReal].t : NaN;
  // the game running under the page's black and text: from its first picture held back (a scene it is leaving, ric's
  // START under its music) to its first real one. ric's INTRO_1 waited there for its album pages, 6 of its 10 mb
  const heldFrom = kinds.findIndex((k) => k.held > 0);
  const heldMs = heldFrom >= 0 && firstReal >= heldFrom ? kinds[firstReal].t - kinds[heldFrom].t : 0;
  // no text of the page's over the game once its first picture is up
  const overAfter = kinds.slice(Math.max(firstReal, 0) + 1).filter((k) => k.ov);
  // the main thread's waits on a file before the first picture (Module.fileWaits: [file, ms, kind, at]): a file the
  // start reads that its scene's request did not bring, fetched on its own while the game stood. 100 ms or more, as
  // stalls_e2e: rikn's and rikwa's CUTSCENKI read their title cutscene's files from its table (tytul.ann, intro.ann,
  // ramka.img), which come by the ahead job a few tens of ms late, with 561cce4 as well
  const waits = (await t.ev('Module.fileWaits || []')).filter((w) => w[3] >= clickAt && w[3] <= clickAt + loadMs + 50);
  const p0 = waits.filter((w) => w[2] !== 'table' && w[1] >= 100);
  // the pictures between cuts (a frame unlike the one before it: fades and animations change a little each frame, a
  // cut much). a stray is a lit picture between two cuts that stays up under 300 ms (ric's title for a frame); and
  // once the launcher was gone it must not come back
  const strays = [];
  let leftLauncher = false;
  const cuts = [0];
  for (let i = 0; i < kinds.length; i++) {
    const k = kinds[i];
    if (k.toLauncher > 8) leftLauncher = true;
    else if (leftLauncher && k.lit > 0.1) strays.push(`${Math.round(k.t)} ms: the launcher again`);
    if (i && frameDiff(kinds[i - 1].px, k.px) > 30) cuts.push(i);
  }
  for (let c = 1; c + 1 < cuts.length; c++) {
    const a = cuts[c], b = cuts[c + 1], lit = Math.max(...kinds.slice(a, b).map((k) => k.lit));
    if (kinds[a].toLauncher > 8 && lit >= 0.05 && kinds[b].t - kinds[a].t < 300)
      strays.push(`${Math.round(kinds[a].t)} ms: a picture (${(lit * 100).toFixed(0)}% lit) up for ${Math.round(kinds[b].t - kinds[a].t)} ms, frames ${a} to ${b - 1}`);
  }
  // L the launcher, . black, o a dim picture, O a lit one, | a cut; each with how many frames in a row
  const shape = kinds.map((k, i) => (cuts.includes(i) && i ? '|' : '') + (k.toLauncher <= 8 ? 'L' : k.lit < 0.02 ? '.' : k.lit < 0.5 ? 'o' : 'O')).join('').replace(/([^|])\1*/g, (m, c) => c + m.length + ' ');
  const held = await t.ev('Module.startHeld || 0');
  log(`pick frames ${game}${throttled ? ' (8 mbit, 40 ms)' : ''}: ${kinds.length} frames, the first real picture ${Math.round(loadMs)} ms after the click (frame ${firstReal}), ${held} engine frames held back (${Math.round(heldMs)} ms), waits before it: ${waits.map((w) => w[0].split('/').pop() + ' ' + w[1] + ' ms ' + w[2]).join(', ') || 'none'}: ${shape.slice(0, 200)}`);
  assert.deepEqual(strays, [], game + ': stray frames after the pick');
  assert.deepEqual(overAfter.map((k) => `${Math.round(k.t)} ms: ${k.ov}`).slice(0, 5), [], game + ": the page's text over the game after its first picture");
  // (on the slow line only said: ric's START reads its tables' sounds as their tails come, prefetchstalls' run time
  // preloading, 50-100 ms each there)
  if (!throttled) assert.deepEqual(p0.map((w) => `${w[0]} ${w[1]} ms (${w[2]})`), [], game + ': files fetched on their own before the first picture');
  assert.deepEqual(t.errors, []);
  await t.close();
  return { ms: loadMs, held: heldMs };
}

// LOADLOG=1: the way from the click to a game's first real picture, request by request (the devtools' times) with the
// each game's pick with no stray frame, and riwc's time to its first picture: CS_INTRO0 opens with five seconds of
// night under its music, which the page took for loading (99.9% over a running game). its files are in by about half a
// second here, its first picture follows them; on the prefetch check's line (8 mbit, 40 ms) its 3 MB of start files
// and the music the intro asks for take about 4.5 s
// ric's START goes into INTRO_1 at once, under START's music: INTRO_1 asked for all its 10 mb (its album's 18 pages
// and their narration, which only names built at run time reach) before its first picture, and the page stood at 99%
// for that (about 10 s on the slow line, 2 s on a fast one). its start files (4 mb, the cover animation the most) come
// first now, the pages behind them. every game: its first picture in time, no text over it, no file of its start
// fetched on its own, and on the slow line the time held under a running game
async function pickChecks() {
  const r = {};
  for (const g of ['ric', 'riwc', 'rikn', 'rikwa', 'riu']) r[g] = await pickFrames(g, false);
  const slow = { riwc: await pickFrames('riwc', true), ric: await pickFrames('ric', true) };
  const say = (o) => Object.entries(o).map(([g, v]) => `${g} ${Math.round(v.ms)} ms (held ${Math.round(v.held)} ms)`).join(', ');
  log('pick to the first picture:', say(r), '; on 8 mbit, 40 ms:', say(slow));
  for (const g of Object.keys(r)) assert.ok(r[g].ms < 2500, `${g}'s first picture ${Math.round(r[g].ms)} ms after the pick`);
  for (const g of Object.keys(r)) assert.ok(r[g].held < 1000, `${g}'s picture held ${Math.round(r[g].held)} ms under the running game`);
  assert.ok(slow.riwc.ms < 8000, `riwc's first picture on the slow line ${Math.round(slow.riwc.ms)} ms after the pick`);
  assert.ok(slow.ric.held < 6000, `ric's picture held ${Math.round(slow.ric.held)} ms on the slow line under START's music`);
}

async function directStarts() {
  for (const g of (process.env.GAMES || 'ric,riwc,rikn,rikwa,riu').split(',')) await directStart(g);
}

// a game started from the url (?game=), no launcher: its first picture in time, nothing of its start fetched on its own
async function directStart(game) {
  const t = await tab();
  await t.go('?nosw&game=' + game);
  await t.until('Module.realPicture && Module.gameId === ' + JSON.stringify(game), 120000, game + "'s first picture");
  const [ms, waits] = await t.ev('[performance.now(), Module.fileWaits || []]');
  const p0 = waits.filter((w) => w[2] !== 'table' && w[1] >= 100);
  log(`direct ${game}: the first real picture by ${Math.round(ms)} ms of the page, waits before it: ${waits.map((w) => w[0].split('/').pop() + ' ' + w[1] + ' ms ' + w[2]).join(', ') || 'none'}`);
  assert.deepEqual(p0.map((w) => `${w[0]} ${w[1]} ms (${w[2]})`), [], game + ': files fetched on their own before the first picture');
  assert.deepEqual(t.errors, []);
  await t.close();
}

// page's console lines between, written to LOADLOG's file per game. measures only
async function loadPhases(game, throttled) {
  const t = await tab();
  if (throttled) await send('Network.emulateNetworkConditions', { offline: false, latency: 40, downloadThroughput: 8000 * 1000 / 8, uploadThroughput: 4e6 / 8 }, t.sessionId);
  const ev = [];
  const reqs = new Map();
  const on = (m) => {
    if (m.sessionId !== t.sessionId) return;
    const p = m.params;
    if (m.method === 'Network.requestWillBeSent') reqs.set(p.requestId, { url: p.request.url.replace(/^https?:\/\/[^/]+\//, ''), start: p.timestamp });
    if (m.method === 'Network.responseReceived' && reqs.has(p.requestId)) reqs.get(p.requestId).first = p.timestamp;
    if (m.method === 'Network.loadingFinished' && reqs.has(p.requestId)) Object.assign(reqs.get(p.requestId), { end: p.timestamp, bytes: p.encodedDataLength });
    if (m.method === 'Runtime.consoleAPICalled') ev.push({ at: p.timestamp / 1000, text: p.args.map((a) => a.value).join(' ').slice(0, 160) });
  };
  listeners.add(on);
  await t.go('?nosw&trace=1');
  await inLauncher(t);
  await t.until('Module.pictureShown', throttled ? 120000 : 30000, 'the launcher drawn');
  await sleep(1500);
  const [x, y] = await toPage(t, ...ART[game]);
  const clickWall = Date.now() / 1000;
  const reqsBefore = new Set(reqs.keys());
  await t.ev('self.clickNow = performance.now(), 1');
  await t.click(x, y);
  try {
    await t.until('Module.realPicture && Module.gameId === ' + JSON.stringify(game), throttled ? 300000 : +(process.env.PICTURE_MS || 120000), game + "'s first picture");
  } catch (e) {
    // no first picture: what the page, the engine and the queue were at, the requests still open, the console
    const st = await t.ev(`JSON.stringify({ ms: performance.now() - clickNow, real: !!Module.realPicture, shown: !!Module.pictureShown,
      game: Module.gameId, held: Module.startHeld, gameMs: Module.gameMs, engineHeld: Module._bloomoo_held ? Module._bloomoo_held() : null,
      waits: (Module.fileWaits || []).slice(-30), stalls: self.BloomooBundle && BloomooBundle.stalls ? BloomooBundle.stalls.slice(-20) : null,
      q: self.BloomooBundle && BloomooBundle.queue ? { holds: BloomooBundle.queue.holds, urgents: BloomooBundle.queue.urgents,
        running: BloomooBundle.queue.running.map((j) => j.key), cur: BloomooBundle.queue.cur.length, plan: BloomooBundle.queue.plan.length } : null,
      loads: Module.bundleLoads ? Object.keys(Module.bundleLoads) : null })`).catch((x) => 'eval failed ' + x.message);
    const lines = [`${game}: NO first picture (${e.message})`, 'state: ' + st];
    for (const r of reqs.values()) if (!r.end && !reqsBefore.has(r)) lines.push('  open ' + r.url.slice(0, 150));
    lines.push('console after the click:');
    for (const v of ev) if (v.at >= clickWall - 0.05) lines.push(`  ${((v.at - clickWall) * 1000).toFixed(0).padStart(6)} ms ${v.text}`);
    fs.appendFileSync(process.env.LOADLOG, lines.join('\n') + '\n\n');
    listeners.delete(on);
    await t.close();
    throw e;
  }
  const done = await t.ev('performance.now() - clickNow');
  await sleep(500);
  listeners.delete(on);
  const base = [...reqs.values()].find((r) => r.start)?.start;
  // the devtools' timestamps are monotonic seconds of their own: the first request after the click is the zero
  const after = [...reqs.entries()].filter(([id]) => !reqsBefore.has(id)).map(([, r]) => r).sort((a, b) => a.start - b.start);
  const t0 = after.length ? after[0].start : base;
  const lines = [`${game}${throttled ? ' 8 mbit 40 ms' : ''}: click to the first real picture ${Math.round(done)} ms (page clock)`];
  for (const r of after) lines.push(`  ${((r.start - t0) * 1000).toFixed(0).padStart(6)} .. ${r.end ? ((r.end - t0) * 1000).toFixed(0).padStart(6) : '     ?'} ms ${String(r.bytes ?? '?').padStart(9)} B  ${r.url.slice(0, 150)}`);
  lines.push('console after the click (wall clock from the click):');
  for (const e of ev) if (e.at >= clickWall - 0.05) lines.push(`  ${((e.at - clickWall) * 1000).toFixed(0).padStart(6)} ms ${e.text}`);
  fs.appendFileSync(process.env.LOADLOG, lines.join('\n') + '\n\n');
  log(lines[0]);
  await t.close();
  return done;
}

async function mouseAndReload() {
  const t = await tab();
  await t.go('?nosw');
  await inLauncher(t);
  const page = await samePage(t);
  const [x, y] = await toPage(t, ...ART.rikn);
  await t.click(x, y);
  await gameRuns(t);
  await page();
  assert.equal(await t.ev('audio.state'), 'running', 'the click that picks wakes the sound');
  // a refresh in a picked game is the launcher, every time
  await t.ev('location.reload()');
  await sleep(500);
  await inLauncher(t);
  await t.until('Module.pictureShown', 30000, 'the launcher after a refresh');
  assert.equal(await t.ev('!!self.bloomooGame'), false, 'a refresh lands on the launcher');
  assert.equal(await t.ev(`sessionStorage.getItem('bloomooPick')`), null, 'nothing kept');
  assert.deepEqual(t.errors, []);
  // a link that names the game means it, a refresh of it too
  await t.go('?nosw&game=rikn');
  await gameRuns(t);
  await t.ev('location.reload()');
  await sleep(500);
  await gameRuns(t);
  assert.equal(await t.ev('Module.gameId'), 'rikn', 'the url said so');
  // coming to the page any other way is the launcher again, and a reload of that stays there
  await t.go('?nosw');
  await inLauncher(t);
  await t.ev('location.reload()');
  await sleep(500);
  await inLauncher(t);
  assert.equal(await t.ev('!!self.bloomooGame'), false);
  await t.close();
}

// saves of before save-<id>: in the store /save, as an old build left them
async function migration() {
  const t = await tab();
  await t.go('HOSTING.txt');
  await t.ev(`new Promise((res, rej) => {
    const r = indexedDB.open('/save', 21);
    r.onupgradeneeded = () => { r.result.createObjectStore('FILE_DATA').createIndex('timestamp', 'timestamp', { unique: false }); };
    r.onerror = rej;
    r.onsuccess = () => {
      const tx = r.result.transaction(['FILE_DATA'], 'readwrite'), st = tx.objectStore('FILE_DATA'), now = new Date();
      st.put({ timestamp: now, mode: 16877 }, '/save/common');
      st.put({ timestamp: now, mode: 16877 }, '/save/common/save');
      st.put({ timestamp: now, mode: 33206, contents: Uint8Array.of(7, 8, 9) }, '/save/common/save/slot9.dta');
      tx.oncomplete = () => { r.result.close(); res(1); };
    };
  })`);
  await t.go('?nosw&game=rikn');
  await gameRuns(t);
  assert.deepEqual(await t.ev(`Array.from(FS.readFile('/save-rikn/common/save/slot9.dta'))`), [7, 8, 9]);
  const dbs = await t.until(`indexedDB.databases().then((d) => { const n = d.map((x) => x.name); return !n.includes('/save') && n.includes('/save-rikn') && n; })`, 5000, 'the old store gone');
  log('migrated, stores:', dbs.join(' '), t.console.filter((c) => /^saves:/.test(c)).join(' '));
  await t.go('?nosw&game=rikn');
  await gameRuns(t);
  assert.deepEqual(await t.ev(`Array.from(FS.readFile('/save-rikn/common/save/slot9.dta'))`), [7, 8, 9], 'still there on the next visit');
  assert.deepEqual(t.errors, []);
  await t.close();
}

// reads a game's index, as the page would
function indexOf(sub) {
  return fs.readFileSync(path.join(DIST, 'data', sub, 'index.txt'), 'utf8').trim().split('\n').map((l) => l.split('\t'));
}

// a browser that went through rikn asks for none of rikn's files again in rikwa
async function sharedCache(staticHost) {
  const shared = new Map();
  for (const c of indexOf('rikwa'))
    if (c[1].startsWith("shared/")) shared.set(c[1], c[3]);
  log(shared.size, 'files of rikwa are rikn\'s');
  assert.ok(shared.size > 50);
  const t = await tab();
  // through the service worker, the way a visitor comes
  await t.go('?game=rikn');
  await t.until('self.crossOriginIsolated && typeof Module !== "undefined" && Module.gameMs > 0', 90000, 'rikn under the worker');
  // bring every shared file the way a rikn visit brings them
  const list = [...shared].map(([s, h]) => ({ s, h }));
  const load = (files) => t.ev(`new Promise((res) => { let got = 0, bytes = 0; BloomooBundle.load({ base: 'data', files: ${JSON.stringify(files)} }, { file: (i, b) => { got++; bytes += b.length; }, end: () => res({ got, bytes }) }); })`);
  const first = await load(list);
  assert.equal(first.got, list.length);
  // the cache takes them after they are handed over: all of them in it before the page goes (a visitor who
  // leaves sooner gets the rest again, which is no fault)
  const names = JSON.stringify(list.map((f) => f.s));
  await t.until(`BloomooCacheSize.keys().then((k) => { const have = new Set(k.map((r) => decodeURIComponent(new URL(r.url).pathname).replace(/^\\/data\\//, ''))); return ${names}.every((n) => have.has(n)); })`, 20000, 'the shared files in the cache');
  t.requests.length = 0;
  t.posts.length = 0;
  served.length = 0;
  await t.go('?game=rikwa');
  await gameRuns(t);
  await sleep(6000);
  const again = await load(list);
  assert.equal(again.got, list.length);
  assert.equal(again.bytes, first.bytes);
  const singles = served.filter((l) => /"GET \/data\//.test(l) && [...shared.keys()].some((f) => l.includes('/data/' + f + '?') || l.includes('/data/' + f + ' ')));
  assert.deepEqual(singles, [], 'the server sent a file the browser has');
  for (const p of t.posts) {
    const names = JSON.parse(p).files.map((f) => f.path);
    const dup = names.filter((n) => shared.has(n));
    if (dup.length) log('asked again:', dup.length, dup.slice(0, 5).join(' '));
    assert.deepEqual(dup, [], 'no bundle asks for a file the browser has');
  }
  if (staticHost) assert.ok(served.some((l) => /data\/rikwa\/packs\/_boot\.bmz/.test(l)), 'rikwa\'s boot pack: ' + served.slice(0, 20).join(' '));
  log('rikwa after rikn:', served.length, 'requests at the server,', t.posts.length, 'bundles, none for the', list.length, 'shared');
  const dbs = await t.ev('indexedDB.databases().then((d) => d.map((x) => x.name))');
  log('save stores', dbs.join(' '));
  assert.ok(dbs.includes('/save-rikn') && dbs.includes('/save-rikwa'), 'one store per game');
  assert.deepEqual(t.errors, []);
  await t.close();
}

// a --debug dist: a repeat visit asks the server for no script or wasm, a new hash gets through
async function debugRepeat() {
  const t = await tab();
  await t.go('');
  await inLauncher(t);
  if (!await t.ev('DEBUG')) { await t.close(); return log('not a --debug dist: repeat visit not checked'); }
  assert.ok(await t.ev('!!navigator.serviceWorker.controller'), 'the first visit starts under the worker');
  await t.until('Module.pictureShown', 60000, 'the launcher');
  await sleep(300);
  served.length = 0;
  await t.go('');
  await inLauncher(t);
  await t.until('Module.pictureShown', 60000, 'the launcher again');
  await sleep(300);
  // the wasm and the engine's script came under the worker on the first visit; the small scripts of the
  // page's own tags load before it controls the page, they are kept on this second one
  // (the --debug symbol list is asked for on each visit, it has to go with the wasm)
  assert.deepEqual(served.filter((l) => /"GET \/game[^ ]*\.(wasm|js) /.test(l)), [], 'no wasm or engine script twice');
  served.length = 0;
  await t.go('');
  await inLauncher(t);
  await t.until('Module.pictureShown', 60000, 'the launcher a third time');
  await sleep(300);
  assert.deepEqual(served.filter((l) => /"GET \/(?!sw\.js)[^ ]*\.(wasm|js)\?/.test(l)), [], 'and from then on nothing');
  // a hash the bytes are not (a file swapped while the page was rebuilt): asked for, answered, not kept;
  // the entry of the real hash stays
  served.length = 0;
  const had = await t.ev(`caches.open('debug-files').then((c) => c.keys()).then((k) => k.filter((r) => /joystick/.test(r.url)).map((r) => r.url))`);
  await t.ev(`fetch('joystick.js?v=newhash').then((r) => r.text())`);
  assert.ok(served.some((l) => /joystick\.js\?v=newhash/.test(l)), 'a new hash reaches the server');
  await sleep(500);
  const left = await t.ev(`caches.open('debug-files').then((c) => c.keys()).then((k) => k.filter((r) => /joystick/.test(r.url)).map((r) => r.url))`);
  assert.deepEqual(left, had, 'a wrong hash is not cached');
  assert.equal(had.length, 1);
  await t.close();
}

// with the service worker too, in one profile: both games, the worker in charge
// the worker takes a page only with every index in its cache (an offline start reads them from there): over
// a line that answers rikwa's index and the launcher's with a 503 the first HOLD times (tests/web/flaky_serve.js,
// nothing else failing), the moment it controls a rikn page all of them are cached. the old install gave up
// after four tries and took the page without them
async function indexesHeld(hold = 6) {
  const port = PORT + 30;
  const srv = spawn(process.execPath, [path.join(__dirname, 'flaky_serve.js'), DIST, String(port), '--rate', '0',
    '--hold', `/data/rikwa/index.txt:${hold}`, '--hold', `/data/launcher/index.txt:${hold}`], { stdio: 'ignore' });
  try {
    for (let i = 0; i < 100; i++) {
      try { await fetch(`http://127.0.0.1:${port}/__stats`); break; } catch (e) { await sleep(50); }
    }
    const t = await tab();
    await send('Page.navigate', { url: `http://127.0.0.1:${port}/?game=rikn` }, t.sessionId);
    await t.until('typeof navigator !== "undefined" && !!navigator.serviceWorker && !!navigator.serviceWorker.controller', 120000, 'the worker in control');
    const want = ['rikn', 'rikwa'].flatMap((g) => [`/data/${g}/index.txt`, `/data/${g}/manifest.txt`]).concat('/data/launcher/index.txt');
    const have = await t.ev(`caches.open('data-files-2').then((c) => c.keys()).then((k) => k.map((r) => new URL(r.url).pathname))`);
    const missing = want.filter((f) => !have.includes(f));
    const stats = await (await fetch(`http://127.0.0.1:${port}/__stats`)).json().catch(() => ({}));
    log('indexes when the worker took the page, held', hold, 'times: missing', JSON.stringify(missing), 'faults', JSON.stringify(stats.faults || stats));
    assert.deepEqual(missing, [], 'every index cached before the worker controls the page');
    await t.close();
  } finally {
    srv.kill();
  }
}

async function throughWorker() {
  const t = await tab();
  await t.go('?game=rikwa');
  await t.until('self.crossOriginIsolated && typeof Module !== "undefined" && Module.gameMs > 0', 90000, 'rikwa under the worker');
  await t.go('?game=rikn');
  await t.until('typeof Module !== "undefined" && Module.gameMs > 0', 60000, 'rikn under the worker');
  const n = await t.ev(`caches.open('data-files-2').then((c) => c.keys()).then((k) => k.map((r) => new URL(r.url).pathname))`);
  assert.ok(n.includes('/data/rikwa/index.txt'), 'rikwa index cached');
  assert.ok(n.includes('/data/rikn/index.txt'), 'rikn index cached');
  // packed on the wire, as itself in the cache: what an offline start reads
  const cached = await t.ev(`caches.open('data-files-2').then((c) => c.match('/data/rikn/index.txt')).then((r) => r.text())`);
  assert.equal(cached, fs.readFileSync(path.join(DIST, 'data/rikn/index.txt'), 'utf8'), 'the cached index unpacked');
  log('worker: data cache', n.length, 'entries');
  assert.deepEqual(t.errors, []);
  await t.close();
}

// from the click to the game's first real picture, every frame: the hand at the click on a black canvas that
// nothing covers. a tap puts it there as a mouse would
async function handThroughBlack(touch) {
  const t = await tab();
  await send('Page.addScriptToEvaluateOnNewDocument', { source: `(() => {
    const get = HTMLCanvasElement.prototype.getContext;
    HTMLCanvasElement.prototype.getContext = function (k, o) { return get.call(this, k, /webgl/.test(k) ? { ...o, preserveDrawingBuffer: true } : o); };
    self.handFrames = [];
    const T = document.createElement('canvas'); T.width = T.height = 64;
    const c = T.getContext('2d', { willReadFrequently: true });
    const lit = (C, k, x, y) => {
      c.globalCompositeOperation = 'copy';
      c.drawImage(C, x, y, 64 * k, 64 * k, 0, 0, 64, 64);
      const d = c.getImageData(0, 0, 64, 64).data;
      let n = 0;
      for (let i = 0; i < d.length; i += 4) if (d[i] + d[i + 1] + d[i + 2] > 120) n++;
      return n;
    };
    const frame = () => {
      if (self.handAt && !Module.realPicture) {
        const C = document.getElementById('canvas'), L = document.getElementById('loading');
        const p = Module.picture || [0, 0, C.width, C.height], k = p[2] / 800, ox = p[0], oy = p[1];
        const on = getComputedStyle(L).display !== 'none';
        if (on) handFrames.push([lit(C, k, ox + handAt[0] * k, oy + handAt[1] * k), lit(C, k, ox, oy), L.getContext('2d').getImageData(0, 0, 1, 1).data[3]]);
      }
      requestAnimationFrame(frame);
    };
    requestAnimationFrame(frame);
  })();` }, t.sessionId);
  if (touch) await send('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 5 }, t.sessionId);
  await t.go('?nosw');
  await inLauncher(t);
  await t.until('Module.pictureShown', 30000, 'the launcher drawn');
  const [x, y] = await toPage(t, ...ART.rikwa);
  if (!touch) {
    await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y }, t.sessionId);
    await sleep(400);
  }
  await t.ev(`self.handAt = [${ART.rikwa}], 1`);
  if (touch) await t.tap(x, y); else await t.click(x, y);
  await t.until('Module.realPicture', 90000, 'the first real picture');
  const f = await t.ev('handFrames');
  assert.ok(f.length > 0, 'frames seen on the black');
  for (const [hand, corner, cover] of f) {
    assert.equal(cover, 0, 'nothing black over the canvas');
    assert.equal(corner, 0, 'nothing at 0,0');
    assert.ok(hand > 100, `the hand there: ${hand} in ${f.length} frames`);
  }
  log(touch ? 'the hand through the black after a tap' : 'the hand through the black', f.length, 'frames');
  await send('Target.disposeBrowserContext', { browserContextId: t.browserContextId });
}

// what a picture shows around a page spot, each frame: the shown canvas, or the held one over it
const TILES = `(() => {
  const get = HTMLCanvasElement.prototype.getContext;
  HTMLCanvasElement.prototype.getContext = function (k, o) { return get.call(this, k, /webgl/.test(k) ? { ...o, preserveDrawingBuffer: true } : o); };
  const T = document.createElement('canvas'); T.width = T.height = 40;
  const c = T.getContext('2d', { willReadFrequently: true });
  self.tileAt = (el, gx, gy) => {
    // the launcher's held canvas is the picture alone; the others are the whole canvas, the picture where the engine put it
    const p = el.closest('#launcherHeld') || !Module.picture ? [0, 0, el.width, el.height] : Module.picture, k = p[2] / 800, ox = p[0], oy = p[1];
    c.globalCompositeOperation = 'copy';
    c.drawImage(el, ox + gx * k, oy + gy * k, 40 * k, 40 * k, 0, 0, 40, 40);
    return Array.from(c.getImageData(0, 0, 40, 40).data);
  };
  self.tiles = []; self.tileSpot = null;
  self.touchedFrame = -1;
  let n = 0;
  addEventListener('touchstart', () => { if (touchedFrame < 0) touchedFrame = n; }, { capture: true, passive: true });
  const frame = () => {
    n++;
    self.frameCount = n;
    if (tileSpot) {
      const held = document.getElementById('pictureHeld') || document.querySelector('#launcherHeld canvas'), el = held || document.getElementById('canvas');
      tiles.push({ n, touched: touchedFrame, held: !!held, shown: !!Module.pictureShown, ms: Module.gameMs || 0, game: !!self.bloomooGame, t: tileAt(el, tileSpot[0], tileSpot[1]) });
    }
    requestAnimationFrame(frame);
  };
  requestAnimationFrame(frame);
})();`;
const tileDiff = (a, b) => { let d = 0; for (let i = 0; i < a.length; i += 4) if (Math.abs(a[i] - b[i]) + Math.abs(a[i + 1] - b[i + 1]) + Math.abs(a[i + 2] - b[i + 2]) > 30) d++; return d; };

// a finger takes the hand to it in the frame after it lands, launcher and game, before any lift. what a rAF
// reads is the frame shown before it, so the second rAF after the touch holds the first frame drawn after it
async function instantTouch() {
  const t = await tab();
  await send('Page.addScriptToEvaluateOnNewDocument', { source: TILES }, t.sessionId);
  await send('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 5 }, t.sessionId);
  await t.go('?nosw');
  await inLauncher(t);
  await t.until('Module.pictureShown', 30000, 'the launcher drawn');
  await sleep(500);
  const check = async (what, gx, gy) => {
    await t.ev(`touchedFrame = -1, tiles.length = 0, tileSpot = [${gx}, ${gy}], 1`);
    await sleep(200);
    const [x, y] = await toPage(t, gx + 4, gy + 4);
    await send('Input.dispatchTouchEvent', { type: 'touchStart', touchPoints: [{ x, y }] }, t.sessionId);
    await sleep(300);
    const r = await t.ev('tiles.map((f) => [f.n, f.touched, f.t])');
    await t.ev('tileSpot = null, 1');
    const touched = r.find((f) => f[1] >= 0)[1];
    const before = r.filter((f) => f[1] < 0).at(-1);
    const at = r.find((f) => f[0] === touched + 2);
    assert.ok(before && at, what + ': frames seen');
    const d = tileDiff(before[2], at[2]);
    log(what, 'pixels changed in the first frame after the touch', d);
    assert.ok(d > 20, `${what}: the hand there in the first frame after the touch, ${d}`);
    // and moved, under any slop: the next frame has it
    await t.ev(`touchedFrame = -1, tiles.length = 0, tileSpot = [${gx}, ${gy}], 1`);
    await sleep(150);
    await t.ev('addEventListener("touchmove", () => { if (touchedFrame < 0) touchedFrame = self.frameCount; }, { capture: true, passive: true, once: true }), 1');
    await send('Input.dispatchTouchEvent', { type: 'touchMove', touchPoints: [{ x: x + 5, y }] }, t.sessionId);
    await sleep(300);
    const m = await t.ev('tiles.map((f) => [f.n, f.touched, f.t])');
    await t.ev('tileSpot = null, 1');
    const moved = m.find((f) => f[1] >= 0)[1], was = m.filter((f) => f[1] < 0).at(-1), now = m.find((f) => f[0] === moved + 2);
    const dm = tileDiff(was[2], now[2]);
    log(what, 'pixels changed in the first frame after a small move', dm);
    assert.ok(dm > 5, `${what}: the hand follows the first move at once, ${dm}`);
    await send('Input.dispatchTouchEvent', { type: 'touchEnd', touchPoints: [] }, t.sessionId);
    await sleep(200);
  };
  await check('launcher', 30, 30);
  await t.go('?nosw&game=rikwa&scene=LABIRYNTY');
  await t.until('Module.realPicture && Module.gameMs > 1500', 90000, 'the scene');
  await sleep(1000);
  await check('game', 400, 290);
  await send('Target.disposeBrowserContext', { browserContextId: t.browserContextId });
}

// out of a game: from the next frame the launcher's picture the page keeps, the hand where the game's was, until the
// launcher's own, which starts with the hand there too
async function handBack() {
  const t = await tab();
  await send('Page.addScriptToEvaluateOnNewDocument', { source: TILES }, t.sessionId);
  await send('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 5 }, t.sessionId);
  await t.go('?nosw');
  await inLauncher(t);
  await t.until('Module.pictureShown', 30000, 'the launcher drawn');
  await sleep(500);
  const spot = [380, 40];
  await t.ev(`self.bare = tileAt(document.getElementById('canvas'), ${spot}), 1`);
  const [ax, ay] = await toPage(t, ...ART.rikn);
  await t.tap(ax, ay);
  await t.until('Module.realPicture && Module.gameMs > 2000', 90000, 'the game');
  const [x, y] = await toPage(t, spot[0] + 4, spot[1] + 4);
  await t.tap(x, y);
  await sleep(800);
  await t.ev(`tiles.length = 0, tileSpot = [${spot}], 1`);
  await sleep(100);
  await t.ev('Module.exitRequest = 1, 1');
  await t.until('!Module.gameMs && !self.bloomooGame && Module.pictureShown && !document.getElementById("launcherHeld")', 30000, 'back at the launcher');
  await sleep(300);
  const r = await t.ev('(tileSpot = null, tiles.map((f) => [f.held, f.shown, f.ms, f.game, f.t]))');
  const bare = await t.ev('bare');
  const first = r.findIndex((f) => f[0]);
  assert.ok(first > 0, 'the launcher\'s picture held');
  const home = r.at(-1), game = r[first - 1];
  let holds = 0;
  for (const f of r.slice(first)) {
    if (f[0]) {
      holds++;
      // the launcher's, not the game's (its own hand may land a pixel off, where the browser's mouse is)
      const off = tileDiff(f[4], home[4]), gameOff = tileDiff(f[4], game[4]), hand = tileDiff(f[4], bare);
      assert.ok(off < gameOff / 2 && hand > 20, `the held picture is the launcher's, the hand where the game's was: ${off} ${gameOff} ${hand}`);
    } else assert.ok(f[1] && !f[3], 'a frame with neither the held picture nor the launcher\'s');
  }
  const d = tileDiff(home[4], bare);
  log('the way back: held frames', holds, 'launcher hand pixels at the last touch', d);
  assert.ok(holds > 0 && d > 20, `the launcher\'s hand where the game\'s was: ${d}`);
  await send('Target.disposeBrowserContext', { browserContextId: t.browserContextId });
}

// an intended exception: a game picked in the launcher keeps the pointer through its start-up and intro (the
// start-up MOUSE^SETPOSITION moves neither it nor the game's cursor) and on the way back. every game: the game's mouse
// at the pick, its own hand there and not at 0,0 with the mouse never moved, and the launcher's hand there after the exit
async function pointerKept() {
  for (const g of ['ric', 'riwc', 'rikn', 'rikwa']) {
    const t = await tab();
    await t.go('?nosw');
    await inLauncher(t);
    await t.until('Module.pictureShown', 30000, 'the launcher drawn');
    await sleep(300);
    const [ax, ay] = ART[g];
    const [x, y] = await toPage(t, ax, ay);
    await t.click(x, y);
    await t.until(`Module.realPicture && Module.gameId === '${g}' && Module.gameMs > 3000`, 120000, g + ' going');
    const near = (v, w, d) => Math.abs(v - w) <= d;
    const mouse = async () => { const m = await t.ev('Module._bloomoo_mouse_at()'); return [m >> 16, m & 0xffff]; };
    // the start-up call has come by now in every game (cutscenki's __INIT__, Game.cnv's __GAME_INIT__)
    const [mx, my] = await mouse();
    assert.ok(near(mx, ax, 1) && near(my, ay, 1), `${g}: the game's mouse at the pick ${ax},${ay}: ${mx},${my}`);
    // the game's own hand comes to the pointer by itself (riwc / ric draw G_CURSOR from MOUSE ONMOVE)
    await t.until(`(() => { const h = Module._bloomoo_hand_at(); return h >= 0 && Math.abs((h >> 16) - ${ax}) <= 64 && Math.abs((h & 0xffff) - ${ay}) <= 64; })()`,
      30000, g + ': the game\'s hand at the pointer').catch(async (e) => {
      const h = await t.ev('Module._bloomoo_hand_at()');
      console.error(g, 'hand', h >> 16, h & 0xffff, 'mouse', await mouse());
      throw e;
    });
    const [kx, ky] = await mouse();
    assert.ok(near(kx, ax, 1) && near(ky, ay, 1), `${g}: the mouse stays at the pointer through the intro: ${kx},${ky}`);
    await t.ev('Module.exitRequest = 1, 1');
    await t.until('!Module.gameMs && !self.bloomooGame && Module.pictureShown && !document.getElementById("launcherHeld")', 60000, g + ': back to the launcher');
    await sleep(300);
    const lm = await t.ev('Module.launcherMouse || null');
    assert.ok(lm && near(lm[0], ax, 1) && near(lm[1], ay, 1), `${g}: the launcher's hand at the pointer after the exit: ${lm}`);
    log(`pointer kept: ${g} mouse ${mx},${my}, launcher ${lm}`);
    assert.deepEqual(t.errors, [], g + ': no errors');
    await t.close();
  }
}

// an intended exception for the way out (2026-11-12): rikwa's menu exit (MG BTNEXIT, the popup's yes: BEHEXIT) plays
// the
// outro cutscenes OUTROA0x, OUTROB0x, OFERTA, OUTROC in CUTSCENKI, whose __INIT__ sets the mouse to 50,550 each time.
// after a launcher pick none of them moves the game's mouse or its hand off the pointer, through to the launcher
async function outroPointerKept() {
  const t = await tab();
  await t.go('?nosw');
  await inLauncher(t);
  await t.until('Module.pictureShown', 30000, 'the launcher drawn');
  await sleep(300);
  const scene = () => t.ev(`Module.ccall('bloomoo_scene', 'string', [], [])`);
  const at = async (name) => { const v = await t.ev(`Module.ccall('bloomoo_object_at', 'number', ['string'], [${JSON.stringify(name)}])`); return v < 0 ? null : [v >> 16, v & 0xffff]; };
  const mouse = async () => { const m = await t.ev('Module._bloomoo_mouse_at()'); return [m >> 16, m & 0xffff]; };
  const near = (a, b, d) => Math.abs(a[0] - b[0]) <= d && Math.abs(a[1] - b[1]) <= d;
  const clickAt = async (p) => { const [x, y] = await toPage(t, p[0], p[1]); await t.click(x, y); };
  let [x, y] = await toPage(t, ...ART.rikwa);
  await t.click(x, y);
  await t.until(`Module.realPicture && Module.gameId === 'rikwa' && Module.gameMs > 2000`, 120000, 'rikwa going');
  // the title (CUTSCENKI 00_INTRO_TYTUL): a click goes to the menu
  const deadline = Date.now() + 120000;
  while ((await scene()) !== 'MG') {
    assert.ok(Date.now() < deadline, 'the menu: ' + (await scene()));
    if ((await scene()) === 'CUTSCENKI') await clickAt([400, 300]);
    await sleep(1000);
  }
  await t.until(`Module.ccall('bloomoo_object_at', 'number', ['string'], ['B_EXIT']) >= 0`, 30000, 'the exit button');
  const exit = await at('B_EXIT');
  await clickAt(exit);
  await t.until(`Module.ccall('bloomoo_object_at', 'number', ['string'], ['PPMENU|PP_YES']) >= 0`, 30000, 'the popup');
  const yes = await at('PPMENU|PP_YES');
  await clickAt(yes);
  const [px, py] = await mouse();
  assert.ok(near([px, py], yes, 1), `the game's mouse at the click on yes ${yes}: ${px},${py}`);
  // each outro cutscene: its start leaves the mouse at the pointer, the game's hand comes there; a click (at the same
  // place) goes to the next one, OUTROC's to the launcher
  const seen = [];
  for (let i = 0; i < 8 && (await t.ev('!!Module.gameMs')); i++) {
    await t.until(`!Module.gameMs || Module.ccall('bloomoo_scene', 'string', [], []) === 'CUTSCENKI'`, 60000, 'the outro scene');
    if (!(await t.ev('!!Module.gameMs'))) break;
    await sleep(1500);
    const m = await mouse();
    seen.push(m.join(','));
    assert.ok(near(m, [px, py], 1), `outro ${i + 1}: the mouse kept at ${px},${py}, not 50,550: ${m}`);
    const h = await t.ev('Module._bloomoo_hand_at()');
    assert.ok(h >= 0 && near([h >> 16, h & 0xffff], [px, py], 64), `outro ${i + 1}: the game's hand at the pointer: ${h >> 16},${h & 0xffff}`);
    await clickAt([px, py]);
    await sleep(500);
  }
  await t.until('!Module.gameMs && !self.bloomooGame && Module.pictureShown && !document.getElementById("launcherHeld")', 60000, 'back to the launcher');
  await sleep(300);
  const lm = await t.ev('Module.launcherMouse || null');
  assert.ok(lm && near(lm, [px, py], 1), `the launcher's hand at the pointer after the outro: ${lm}`);
  log('outro pointer kept: at', px + ',' + py, 'through', seen.length, 'cutscene starts:', seen.join(' '), 'launcher', lm);
  assert.deepEqual(t.errors, [], 'no errors');
  await t.close();
}

// out of the game while its files are still coming: what arrives for the old engine must not touch the memory the next
// one runs in
async function exitWhileLoading() {
  const t = await tab();
  await t.go('?nosw');
  await inLauncher(t);
  await send('Network.emulateNetworkConditions', { offline: false, latency: 10, downloadThroughput: 400000, uploadThroughput: 1e6 }, t.sessionId);
  await sleep(300);
  let [x, y] = await toPage(t, ...ART.rikwa);
  await t.click(x, y);
  await t.until(`Module.realPicture && Module.gameMs > 1200 && Module.gameId === 'rikwa'`, 120000, 'the game');
  await t.ev('Module.exitRequest = 1, 1');
  await t.until('!Module.gameMs && !self.bloomooGame && Module.pictureShown', 30000, 'back at the launcher');
  await send('Network.emulateNetworkConditions', { offline: false, latency: 0, downloadThroughput: -1, uploadThroughput: -1 }, t.sessionId);
  await sleep(300);
  [x, y] = await toPage(t, ...ART.rikn);
  await t.click(x, y);
  await t.until(`Module.realPicture && Module.gameMs > 2000 && Module.gameId === 'rikn'`, 120000, 'the next game after a load cut short');
  assert.deepEqual(t.errors, [], 'no errors');
  log('exit while loading ok');
  await send('Target.disposeBrowserContext', { browserContextId: t.browserContextId });
}

// the corner on a slow line over a real scene change: the percent takes several values, low to high, 100 only at the end
async function cornerRises() {
  const t = await tab();
  await t.go('?nosw');
  await inLauncher(t);
  await send('Network.emulateNetworkConditions', { offline: false, latency: 10, downloadThroughput: 300000, uploadThroughput: 1e6 }, t.sessionId);
  await t.ev(`self.dlSeen = []; new MutationObserver(() => { const e = document.getElementById('dl'); if (e.style.display !== 'none' && e.textContent) dlSeen.push(e.textContent); }).observe(document.getElementById('dl'), { childList: true, characterData: true, subtree: true, attributes: true }), 1`);
  const [x, y] = await toPage(t, ...ART.rikn);
  await t.click(x, y);
  await t.until('Module.realPicture', 120000, 'the game');
  const distinct = () => t.ev('new Set(dlSeen.map((l) => /([\\d.]+)%$/.exec(l)[1])).size');
  const low = () => t.ev('dlSeen.some((l) => +/([\\d.]+)%$/.exec(l)[1] < 50)');
  for (let i = 0; i < 900 && !(await distinct() >= 5 && await low()); i++) await sleep(100);
  const seen = await t.ev('dlSeen');
  const pct = seen.map((l) => +/([\d.]+)%$/.exec(l)[1]);
  log('corner percents', [...new Set(pct)].join(' '));
  assert.ok(new Set(pct).size >= 5, 'it rises through the batch: ' + seen.slice(-5).join(' | '));
  assert.ok(pct.some((p) => p < 50), 'from low: ' + pct.join(' '));
  for (const l of seen) { const m = /^(\d+)\/(\d+) .* 100\.0%$/.exec(l); assert.ok(!m || m[1] === m[2], '100 only at the end: ' + l); }
  await send('Target.disposeBrowserContext', { browserContextId: t.browserContextId });
}

// three and five finger taps with fingers off the picture, at any spread: the page counts them, the game gets no click
// the on screen stick after a game with its own touches ended, the fingers still down or never seen lifting
async function stickAcrossGames(first, second) {
  const t = await tab();
  await send('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 10 }, t.sessionId);
  await send('Emulation.setDeviceMetricsOverride', { width: 1000, height: 400, deviceScaleFactor: 1, mobile: false }, t.sessionId);
  const touch = (type, pts) => send('Input.dispatchTouchEvent', { type, touchPoints: pts.map((p, i) => ({ x: p[0], y: p[1], id: i + 1 })) }, t.sessionId);
  await t.go('?nosw&touchkeys&game=' + first + '&scene=' + (first === 'rikn' ? 'WEGORZE' : 'LABIRYNTY'));
  await t.until("Module.realPicture && Module.gameMs > 1500 && document.querySelector('#keystick') && document.querySelector('#keystick').style.display === 'block'", 90000, 'the first game\'s stick');
  const [sx, sy, sw] = await t.ev("(() => { const b = document.querySelector('#keystick').getBoundingClientRect(); return [b.left + b.width / 2, b.top + b.height / 2, b.width]; })()");
  // right held, then two fingers, and the game ends under them
  await touch('touchStart', [[sx + sw * 0.4, sy]]);
  await sleep(100);
  await touch('touchStart', [[sx + sw * 0.4, sy], [sx - 10, sy]]);
  await sleep(100);
  await t.ev('Module.exitRequest = 1, 1');
  await t.until('!Module.gameMs && !self.bloomooGame && Module.pictureShown', 30000, 'back at the launcher');
  await touch('touchEnd', []);
  await sleep(200);
  const [x, y] = await toPage(t, ...ART[second]);
  await touch('touchStart', [[x, y]]);
  await sleep(40);
  await touch('touchEnd', []);
  await t.until(`Module.gameMs > 1000 && Module.gameId === '${second}'`, 60000, 'the second game');
  await t.ev(`Module.keyControls(1, 1, '', ''); self.__sent = []; { const k = Module._bloomoo_key; Module._bloomoo_key = (c, d, s) => { __sent.push([c, d]); k(c, d, s); }; } 1`);
  const [ax, ay, aw] = await t.ev("(() => { const b = document.querySelector('#keystick').getBoundingClientRect(); return [b.left + b.width / 2, b.top + b.height / 2, b.width]; })()");
  assert.equal(await t.ev("document.querySelector('#keystick').style.visibility"), 'visible', 'the stick shows');
  await touch('touchStart', [[ax + aw * 0.4, ay]]);
  await sleep(100);
  assert.deepEqual(await t.ev('__sent'), [[0xcd, 1]], 'the first press works: right down, ' + first + ' then ' + second);
  await touch('touchEnd', []);
  await sleep(100);
  assert.deepEqual(await t.ev('__sent'), [[0xcd, 1], [0xcd, 0]], 'and up');
  const [px, py] = await t.ev("(() => { const b = document.querySelector('.keyctl[data-key=space]').getBoundingClientRect(); return [b.left + b.width / 2, b.top + b.height / 2]; })()");
  await touch('touchStart', [[px, py]]);
  await sleep(60);
  await touch('touchEnd', []);
  await sleep(60);
  assert.deepEqual((await t.ev('__sent')).slice(2), [[0x39, 1], [0x39, 0]], 'space too');
  await send('Target.disposeBrowserContext', { browserContextId: t.browserContextId });
}

// a restart in the game (the saves loaded back) ends the game and starts it again in the page, never a reload, and
// what is written between the two stays
async function restartInPage() {
  const t = await tab();
  await t.go('?nosw&game=rikn');
  await t.until('Module.gameMs > 1500 && Module.saveSynced === 1', 90000, 'the game');
  const navs = t.navigations;
  await t.ev(`self.ctxMark = Module.SDL3.audioContext; 1`);
  await t.ev(`self.pageMark = 9; Module.reloadInGame(() => { FS.mkdirTree(Module.saveDir + '/common/save'); FS.writeFile(Module.saveDir + '/common/save/slot6.dta', Uint8Array.of(6)); }, 'test'); 1`);
  await t.until('!Module.gameMs', 20000, 'the game ended');
  await t.until(`Module.gameMs > 1000 && Module.gameId === 'rikn'`, 60000, 'the game again');
  assert.equal(t.navigations, navs, 'no navigation');
  assert.equal(await t.ev('self.pageMark'), 9, 'the same page');
  assert.equal(await t.ev('Module.SDL3.audioContext === self.ctxMark && self.ctxMark.state !== "closed"'), true, 'the same audio context, the page\'s one');
  assert.deepEqual(await t.ev(`Array.from(FS.readFile(Module.saveDir + '/common/save/slot6.dta'))`), [6], 'the file written between');
  await send('Target.disposeBrowserContext', { browserContextId: t.browserContextId });
}

async function gesturesOutside() {
  const t = await tab();
  await send('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 10 }, t.sessionId);
  await send('Emulation.setDeviceMetricsOverride', { width: 1000, height: 400, deviceScaleFactor: 1, mobile: false }, t.sessionId);
  await t.go('?nosw&game=rikwa&scene=LABIRYNTY&touchkeys');
  await t.until('Module.realPicture && Module.gameMs > 1500 && !!Module.showSaveBox', 90000, 'the scene');
  await t.ev(`self.pg = []; const f = Module._bloomoo_page_gesture; Module._bloomoo_page_gesture = (k) => { pg.push(k); f(k); }; self.boxes = 0; const s = Module.showSaveBox; Module.showSaveBox = () => { boxes++; }; 1`);
  const tapAll = async (pts) => {
    const down = [];
    for (let i = 0; i < pts.length; i++) {
      down.push({ x: pts[i][0], y: pts[i][1], id: i + 1 });
      await send('Input.dispatchTouchEvent', { type: 'touchStart', touchPoints: down }, t.sessionId);
      await sleep(10);
    }
    await sleep(30);
    await send('Input.dispatchTouchEvent', { type: 'touchEnd', touchPoints: [] }, t.sessionId);
    await sleep(300);
  };
  // the margins of a wide window, and one finger on the picture
  await tapAll([[20, 200], [60, 100], [980, 200], [940, 100], [500, 200]]);
  assert.equal(await t.ev('boxes'), 1, 'five, some on the margins: the save box');
  // the black around the picture is the game's too now: three there toggle the overlay through the engine
  await t.ev(`self.diag = []; { const d = Module.showDiag; Module.showDiag = (on, x) => { diag.push(on); return d(on, x); }; } 1`);
  await tapAll([[20, 200], [980, 200], [500, 200]]);
  assert.deepEqual(await t.ev('diag'), [1], 'three, some on the margins: the overlay on, its outlines');
  await tapAll([[20, 200], [980, 200], [500, 200]]);
  assert.deepEqual(await t.ev('diag'), [1, 2], 'then all of it');
  await tapAll([[20, 200], [980, 200], [500, 200]]);
  assert.deepEqual(await t.ev('diag'), [1, 2, 3], 'then the hidden ones too');
  await tapAll([[20, 200], [980, 200], [500, 200]]);
  assert.deepEqual(await t.ev('diag'), [1, 2, 3, 0], 'and off');
  // on a busy machine these fingers can land too far apart for one tap: one more go, and the count must end right
  const tapBox = async (pts, want, what) => {
    await tapAll(pts);
    if ((await t.ev('boxes')) === want - 1) { log('gesture again, busy machine:', what); await tapAll(pts); }
    assert.equal(await t.ev('boxes'), want, what);
  };
  await tapBox([[20, 200], [980, 200], [500, 100], [40, 20], [960, 380]], 2, 'all but one on the margins');
  // all on the picture and as wide as it gets
  await tapBox([[310, 10], [690, 390], [500, 200], [320, 380], [680, 10]], 3, 'five on the picture, wide');
  // four are the save box too
  await tapBox([[310, 10], [690, 390], [500, 200], [320, 380]], 4, 'four on the picture');
  await tapBox([[20, 200], [980, 200], [500, 200], [40, 20]], 5, 'four, some on the margins');
  // one finger on a margin is a click there, off the picture (the original's mouse outside its window); a drag
  // out of the picture goes on past its edge
  await t.ev('pg.length = 0, 1');
  await t.ev('self.clicks = 0; Module.gestureKey = (k, d) => { if (!k && d) clicks++; }; 1');
  await tapAll([[20, 200]]);
  assert.deepEqual(await t.ev('pg'), [], 'no page gesture');
  assert.equal(await t.ev('clicks'), 1, 'a click for the game');
  assert.ok(await t.ev('Module._bloomoo_mouse_at() >> 16') < 0, 'left of the picture');
  await tapAll([[500, 200]]);
  assert.equal(await t.ev('clicks'), 2, 'one on the picture too');
  await send('Input.dispatchTouchEvent', { type: 'touchStart', touchPoints: [{ x: 600, y: 200, id: 1 }] }, t.sessionId);
  for (const x of [700, 800, 900, 990]) {
    await send('Input.dispatchTouchEvent', { type: 'touchMove', touchPoints: [{ x, y: 200, id: 1 }] }, t.sessionId);
    await sleep(40);
  }
  await sleep(100);
  assert.ok(await t.ev('Module._bloomoo_mouse_at() >> 16') > 799, 'dragged out: past the right edge');
  await send('Input.dispatchTouchEvent', { type: 'touchEnd', touchPoints: [] }, t.sessionId);
  await sleep(100);
  log('gestures off the picture ok');
  await send('Target.disposeBrowserContext', { browserContextId: t.browserContextId });
}

// the black screens before the text: from the page's start to the first thing on it, and from a pick in the
// launcher to the text. what the page shows each animation frame (the text inked, a picture up), the press and
// its release, the page's hooks (the pick, the boot plan, the saves' store, the first download) and the requests
const GAP_RECORDER = `(() => {
  const g = self.gapLog = { first: {}, frames: [], hooks: [] };
  self.gapMark = (n, t) => { const at = t === undefined ? performance.now() : t; g.hooks.push([n, at]); if (!(n in g.first)) g.first[n] = at; };
  for (const [k, n] of [['pointerdown', 'press'], ['touchstart', 'press'], ['pointerup', 'release'], ['touchend', 'release']])
    addEventListener(k, (e) => gapMark(n, e.timeStamp), true);
  let last = '';
  (function f(ts) {
    const ld = document.getElementById('loading'), M = self.Module || {};
    // the text as it is drawn: the page marks what it inked (data-ink), a page without that mark by its text
    const text = !!(ld && ld.style.display !== 'none' && ld.textContent && (!('ink' in ld.dataset) || ld.dataset.ink === ld.textContent));
    const s = [text ? ld.textContent : '', !!M.pictureShown, !!M.realPicture, M.saveSynced, self.bloomooGame ? self.bloomooGame.id : ''].join('|');
    if (s !== last) { g.frames.push([ts, s]); last = s; }
    requestAnimationFrame(f);
  })(0);
})();`;
// the hooks around a pick, put on the page once it is up (they are set by then)
const GAP_HOOKS = `(() => {
  const wrap = (o, k, n) => { const f = o[k]; if (typeof f !== 'function' || f.gapped) return; (o[k] = function () { gapMark(n); return f.apply(this, arguments); }).gapped = 1; };
  wrap(Module, 'gameChosen', 'chosen'); wrap(Module, 'bootPlan', 'bootPlan'); wrap(Module, 'dataIndex', 'dataIndex');
  wrap(self, 'bloomooNeeds', 'needs'); wrap(self, 'bloomooFileCame', 'fileCame'); wrap(self, 'bloomooDl', 'dl'); wrap(self, 'bloomooFilesAsked', 'filesAsked');
  let v = Module.saveSynced;
  Object.defineProperty(Module, 'saveSynced', { configurable: true, enumerable: true, get: () => v, set: (x) => { gapMark('saveSynced=' + x); v = x; } });
  return 1;
})()`;
const GAP_PHONE = { width: 844, height: 390, deviceScaleFactor: 3, mobile: true };
const GAP_SLOW = { offline: false, latency: 40, downloadThroughput: 8000 * 1000 / 8, uploadThroughput: 4e6 / 8 };
let gapTabNow = null;
// where a hung page stands: paused, its frames named by the debug build's symbols (DIST/game(-mt).js.symbols)
async function gapStack(t) {
  const names = {};
  for (const f of ['game-mt.js.symbols', 'game.js.symbols']) {
    try { for (const l of fs.readFileSync(path.join(DIST, f), 'utf8').split('\n')) { const i = l.indexOf(':'); if (i > 0) names[f.split('.')[0] + ':' + l.slice(0, i)] = l.slice(i + 1); } } catch (e) {}
  }
  const paused = new Promise((res) => { const l = (m) => { if (m.sessionId === t.sessionId && m.method === 'Debugger.paused') { listeners.delete(l); res(m.params); } }; listeners.add(l); });
  send('Debugger.pause', {}, t.sessionId).catch(() => {});
  const p = await Promise.race([paused, sleep(20000).then(() => null)]);
  if (!p) return log('the page did not pause');
  const lines = p.callFrames.slice(0, 40).map((f) => {
    const m = /(?:wasm-function\[|\$func|^\$?)(\d+)\]?$/.exec(f.functionName) || [];
    const n = m[1];
    const named = n !== undefined ? (names['game-mt:' + n] || names['game:' + n] || '') : '';
    return `  ${f.functionName} ${named.replace(/std::__2::/g, '').slice(0, 140)} @${f.url.split('/').pop().slice(0, 40)}:${f.location.lineNumber}:${f.location.columnNumber}`;
  });
  log('hung page paused (' + p.reason + '):\n' + lines.join('\n'));
  if (process.env.GAPLOG) fs.appendFileSync(process.env.GAPLOG, 'hung page:\n' + lines.join('\n') + '\n');
  await send('Debugger.resume', {}, t.sessionId).catch(() => {});
}
async function gapTab(o) {
  const t = gapTabNow = await tab();
  await send('Page.addScriptToEvaluateOnNewDocument', { source: GAP_RECORDER }, t.sessionId);
  // GAPDEBUG=1: the debugger on from the start, so a page that hangs can still be paused (a pause asked of it is
  // an interrupt; enabling the debugger then would wait for the very thread that spins)
  if (process.env.GAPDEBUG) await send('Debugger.enable', {}, t.sessionId);
  if (o.phone) {
    await send('Emulation.setDeviceMetricsOverride', GAP_PHONE, t.sessionId);
    await send('Emulation.setTouchEmulationEnabled', { enabled: true, maxTouchPoints: 5 }, t.sessionId);
    await send('Emulation.setCPUThrottlingRate', { rate: 4 }, t.sessionId);
  } else await send('Emulation.setDeviceMetricsOverride', { width: 1000, height: 700, deviceScaleFactor: 1, mobile: false }, t.sessionId);
  if (o.slow) await send('Network.emulateNetworkConditions', GAP_SLOW, t.sessionId);
  return t;
}
const gapWhat = (o) => `${o.phone ? 'phone 4x cpu' : 'desktop'}, ${o.slow ? '8 mbit 40 ms' : 'unthrottled'}`;
// the requests since `from` (page clock): name, start, end
async function gapRequests(t, from) {
  return t.ev(`performance.getEntriesByType('resource').filter((e) => e.startTime >= ${from}).map((e) => [e.name.replace(/^https?:\\/\\/[^/]+\\//, '').replace(/\\?.*/, '').slice(0, 60), Math.round(e.startTime - ${from}), Math.round(e.responseEnd - ${from})])`);
}
// a page load: navigation to the first frame with the text inked, and to the first picture. q: the url's query; warm:
// a load before it in the same profile (the browser's cache, or the worker's with sw)
async function gapLoad(o) {
  const t = await gapTab(o);
  const q = o.q === undefined ? '?nosw' : o.q;
  const until = o.game ? 'Module.realPicture' : 'Module.pictureShown';
  if (o.warm) {
    await t.go(q);
    await t.until(until, 300000, 'the first load');
    if (o.sw) await t.until('!!navigator.serviceWorker.controller', 60000, 'the worker in control');
    await sleep(1500);
    if (o.sw) { await t.go(q); await t.until(until, 300000, 'the second load'); await sleep(1500); }
  }
  await t.go(q);
  await t.until(until, 300000, 'the picture');
  await sleep(300);
  const r = await t.ev(`(() => { const n = performance.getEntriesByType('navigation')[0], p = {}; performance.getEntriesByType('paint').forEach((e) => p[e.name] = e.startTime);
    const fr = gapLog.frames, text = fr.find((f) => f[1].split('|')[0]), pic = fr.find((f) => f[1].split('|')[${o.game ? 2 : 1}] === 'true');
    return { html: n.responseStart, htmlEnd: n.responseEnd, dom: n.domInteractive, fp: p['first-paint'], fcp: p['first-contentful-paint'], text: text && text[0], pic: pic && pic[0], sw: !!navigator.serviceWorker.controller }; })()`);
  const reqs = (await gapRequests(t, 0)).filter((x) => x[1] < (r.text || r.pic || 1e9) + 50 || /\.(js|wasm)$/.test(x[0]));
  const f = (v) => (v === undefined || v === null ? '-' : Math.round(v));
  const line = `load ${q || '(worker)'}${o.warm ? (o.sw ? ' warm (worker)' : ' warm') : ' cold'}, ${gapWhat(o)}: html ${f(r.html)}..${f(r.htmlEnd)}, dom ${f(r.dom)}, first paint ${f(r.fp)}, text ${f(r.text)} (${f(r.text - r.htmlEnd)} after the html), picture ${f(r.pic)} ms`;
  log(line);
  if (process.env.GAPLOG) fs.appendFileSync(process.env.GAPLOG, line + '\n' + reqs.slice(0, 30).map((x) => `    ${String(x[1]).padStart(6)}..${String(x[2]).padStart(6)} ${x[0]}`).join('\n') + '\n');
  await t.close();
  return r;
}
// a pick in the launcher: the release to the first frame with the text inked, and what happened between. warm: the
// same game picked once before in this profile (its files in the caches), the page reloaded into the launcher
let gapStage = '';
async function gapPick(game, o) {
  const t = await gapTab(o);
  const pickOnce = async () => {
    gapStage = `${game}${o.warm ? ' warm' : ''}, ${gapWhat(o)}: the launcher`;
    await t.go('?nosw' + (process.env.GAPQ || ''));
    await inLauncher(t);
    await t.until('Module.pictureShown', 300000, 'the launcher drawn');
    await sleep(800);
    await t.ev(GAP_HOOKS);
    const [x, y] = await toPage(t, ...ART[game]);
    await t.ev('gapLog.first = {}, gapLog.hooks = [], 1');
    gapStage = gapStage.replace(/: .*$/, ': the pick');
    if (o.phone) await t.tap(x, y);
    else await t.click(x, y);
    await t.until('Module.realPicture && Module.gameId === ' + JSON.stringify(game), 300000, game + "'s first picture");
    gapStage = gapStage.replace(/: .*$/, ': after the picture');
  };
  if (o.warm) { await pickOnce(); await sleep(1500); }
  await pickOnce();
  await sleep(300);
  const r = await t.ev(`(() => { const g = gapLog, at = g.first.release || g.first.press, fr = g.frames.filter((f) => f[0] >= at);
    const text = fr.find((f) => f[1].split('|')[0]), real = fr.find((f) => f[1].split('|')[2] === 'true');
    return { at, press: g.first.press - at, text: text ? text[0] - at : null, real: real ? real[0] - at : null, hooks: g.hooks.filter((h) => h[0] !== 'press' && h[0] !== 'release').map((h) => [h[0], Math.round(h[1] - at)]) }; })()`);
  const reqs = await gapRequests(t, r.at);
  // each hook once, its first time (the downloads' and files' many: the first)
  const seen = new Set(), hooks = r.hooks.filter((h) => !seen.has(h[0]) && seen.add(h[0]));
  const f = (v) => (v === undefined || v === null ? '-' : Math.round(v));
  const line = `pick ${game}${o.warm ? ' warm' : ' cold'}, ${gapWhat(o)}: the text ${f(r.text)} ms after the release, the first picture ${f(r.real)} ms; ${hooks.map((h) => h[0] + ' ' + h[1]).join(', ')}`;
  log(line);
  if (process.env.GAPLOG) fs.appendFileSync(process.env.GAPLOG, line + '\n' + reqs.filter((x) => x[1] < (r.text ?? r.real) + 100).slice(0, 25).map((x) => `    ${String(x[1]).padStart(6)}..${String(x[2]).padStart(6)} ${x[0]}`).join('\n') + '\n');
  await t.close();
  return r;
}
// the black before the text was too long, from the page's start and from a pick (a second on a phone). the text
// within 150 ms of the html's end and of the release on the desktop, unthrottled, and within GAP_PHONE_MS on a phone
// (4x cpu, touch); GAP_SLACK scales both for a loaded machine, and a run over its bound is tried once more
async function gapChecks() {
  const k = +(process.env.GAP_SLACK || 1);
  const again = async (f, ok) => { let r = await f(); if (!ok(r)) { log('over the bound, once more'); r = await f(); } return r; };
  for (const [o, ms] of [[{}, 150], [{ phone: true }, +(process.env.GAP_PHONE_MS || 250)]]) {
    const bound = ms * k, what = gapWhat(o);
    const l = await again(() => gapLoad(o), (r) => r.text - r.htmlEnd < bound);
    assert.ok(l.text - l.htmlEnd < bound, `${what}: the text ${Math.round(l.text - l.htmlEnd)} ms after the html, over ${bound}`);
    for (const g of (process.env.GAMES || 'riwc,risp').split(',')) {
      const p = await again(() => gapPick(g, o), (r) => r.text !== null && r.text < bound);
      assert.ok(p.text !== null && p.text < bound, `${what}: ${g}'s text ${Math.round(p.text)} ms after the release, over ${bound}`);
    }
  }
}
// GAPS: which (load, pick), GAMES, HOW (desk,phone x fast,slow), WARM=1 also warm. measures only
async function gapMeasure() {
  const hows = (process.env.HOW || 'desk-fast,desk-slow,phone-fast,phone-slow').split(',').map((h) => ({ phone: /phone/.test(h), slow: /slow/.test(h) }));
  const parts = (process.env.GAPS || 'load,pick').split(',');
  // a case that fails is said and the rest go on; one with no answer in 6 minutes (a renderer that hung) too, its
  // tabs closed
  const run = async (f) => {
    let timer;
    try {
      await Promise.race([f(), new Promise((_, no) => { timer = setTimeout(() => no(new Error('no answer in ' + (+process.env.GAPWAIT || 360) + ' s at ' + gapStage)), (+process.env.GAPWAIT || 360) * 1000); })]);
    } catch (e) {
      log('failed:', e.message);
      if (process.env.GAPDEBUG && gapTabNow) await gapStack(gapTabNow);
      const { browserContextIds } = await send('Target.getBrowserContexts');
      for (const id of browserContextIds) await Promise.race([send('Target.disposeBrowserContext', { browserContextId: id }).catch(() => {}), sleep(5000)]);
    } finally { clearTimeout(timer); }
  };
  for (const o of hows) {
    if (parts.includes('load')) {
      await run(() => gapLoad({ ...o }));
      await run(() => gapLoad({ ...o, warm: true }));
      await run(() => gapLoad({ ...o, q: '', warm: true, sw: true }));
      await run(() => gapLoad({ ...o, q: '?nosw&game=riwc', game: true }));
    }
    if (parts.includes('pick')) for (const g of (process.env.GAMES || 'risp,riu,ric,riwc,rikn,rikwa').split(',')) {
      await run(() => gapPick(g, o));
      if (process.env.WARM) await run(() => gapPick(g, { ...o, warm: true }));
    }
  }
}

// the whole run as named steps, in this order. CASES=a,b,c runs only those (still in this order, each
// with what it logs), for a gate that splits the run over several chromes; --list names them all
let currentCase = null;
function allSteps() {
  const each = (gs, f) => gs.map((g) => [g, () => f(g)]);
  return [
    ['theLauncher', theLauncher],
    ['riwcTile', riwcTile],
    ['ricTile', ricTile],
    ['riuTile', riuTile],
    ['rispTile', rispTile],
    ...each(['tile', 'direct', 'touch'], (how) => gameCursor('riu', RIU_CURSORS, how)).map(([h, f]) => ['riuCursor.' + h, f]),
    ...each(['tile', 'direct', 'touch'], (how) => gameCursor('risp', RISP_CURSORS, how)).map(([h, f]) => ['rispCursor.' + h, f]),
    ...each([false, true], (touch) => tapAway('riu', 'S14_3_PODWORKO', [630, 480], [185, 379], touch)).map(([h, f]) => ['tapAway.' + (h ? 'touch' : 'mouse'), f]),
    ...each(['rikn', 'rikwa', 'riwc', 'ric', 'risp', 'riu'], tapAwayGame).map(([g, f]) => ['tapAwayGame.' + g, f]),
    ['exitTaps.risp', () => exitTaps('risp')],
    ...each(['risp', 'riu'], tapToHot).map(([g, f]) => ['tapToHot.' + g, f]),
    ...each(['rikn', 'rikwa', 'riwc', 'ric'], (g) => noHourglass(g, NO_HOURGLASS[g])).map(([g, f]) => ['noHourglass.' + g, f]),
    ['pickChecks', pickChecks],
    ['directStarts', async () => { await directStarts(); log('pick frames ok'); }],
    ['settingsPane', settingsPane],
    ['tileMenu', async () => { await tileMenu(); log('tile menu ok'); }],
    ['dataRows', dataRows],
    ['launcherEsc', launcherEsc],
    ['showDownloads', showDownloads],
    ['allGamesData', allGamesData],
    ['clearRow', clearRow],
    ['cacheSize', cacheSize],
    ['playtimeKill', playtimeKill],
    ['playtimePauses', playtimePauses],
    ['scalingAndBars', scalingAndBars],
    ['aliasingDefault', aliasingDefault],
    ['fullscreenRow', fullscreenRow],
    ['handAcrossScaling', handAcrossScaling],
    ['tapSound', tapSound],
    ['backgroundPause', backgroundPause],
    ['mobileBackground', mobileBackground],
    ['filtersMatch', filtersMatch],
    ['wholePicture', wholePicture],
    ['soundOnce', async () => { await soundOnce(); log('launcher ok'); }],
    ['handThroughBlack.mouse', () => handThroughBlack(false)],
    ['handThroughBlack.touch', () => handThroughBlack(true)],
    ['instantTouch', instantTouch],
    ['handBack', handBack],
    ['cornerRises', cornerRises],
    ['gesturesOutside', gesturesOutside],
    ['restartInPage', async () => { await restartInPage(); log('restart in the page ok'); }],
    ['stickAcrossGames.rikn-rikwa', () => stickAcrossGames('rikn', 'rikwa')],
    ['stickAcrossGames.rikwa-rikn', async () => { await stickAcrossGames('rikwa', 'rikn'); log('the stick across games ok'); }],
    ['loadingText', async () => { await loadingText(); log('loading text ok'); }],
    ['loadingFirstVisit', async () => { await loadingFirstVisit(); log('loading on a first visit ok'); }],
    ['gapChecks', async () => { await gapChecks(); log('no black before the text ok'); }],
    ['edgeTap', async () => { await edgeTap(); log('edge tap ok'); }],
    ['exitToLauncher', exitToLauncher],
    ['keyboardPaths', async () => { await keyboardPaths(); log('the keys over the launcher and the box ok'); }],
    ['pointerKept', async () => { await pointerKept(); log('pointer kept through the start and the exit ok'); }],
    ['outroPointerKept', async () => { await outroPointerKept(); log('pointer kept through rikwa\'s outro ok'); }],
    ['exitWhileLoading', exitWhileLoading],
    ['exitTiming', () => exitTiming('')],
    ['exitTiming.st', () => exitTiming('&st=1')],
    ['oneCanvas', () => oneCanvas('')],
    ['oneCanvas.gpu', async () => { await oneCanvas('gpu'); log('exit to the launcher ok'); }],
    ['engineStops', engineStops],
    ['launcherTouch', async () => { await launcherTouch(); log('launcher touch ok'); }],
    ['noPreloadBeforeClick', noPreloadBeforeClick],
    ['penIsMouse', async () => { await penIsMouse(); log('pen ok'); }],
    ['migration', async () => { await migration(); log('migration ok'); }],
    ['mouseAndReload', async () => { await mouseAndReload(); log('mouse and reload ok'); }],
    ['loadSaveAfterPick', async () => { await loadSaveAfterPick(); log('load save after a pick ok'); }],
    ['stateFiles', stateFiles],
    ...each(['risp', 'riu', 'ric', 'rikn', 'rikwa'], stateMusic).map(([g, f]) => ['stateMusic.' + g, f]),
    ['stateMusic.riwc', async () => { await stateMusic('riwc'); log('state music ok'); }],
    ['sharedCache', async () => { await sharedCache(true); log('shared cache over tools/serve.py ok'); }],
    ['throughWorker', throughWorker],
    ['indexesHeld', async () => { await indexesHeld(); log('worker ok'); }],
    ['workerChange', async () => { await workerChange(); log('worker change ok'); }],
    ['debugRepeat', async () => { await debugRepeat(); log('debug repeat ok'); }],
    // the server becomes python's http.server here: the last step of any run that has it
    ['sharedCacheStatic', async () => { await host(true); await sharedCache(true); log('shared cache over http.server ok'); }],
  ];
}

(async () => {
  if (process.argv.includes('--list')) {
    console.log(allSteps().map(([n]) => n).join('\n'));
    process.exit(0);
  }
  const steps = allSteps();
  const names = steps.map(([n]) => n);
  const want = process.env.CASES ? process.env.CASES.split(',').map((n) => n.trim()).filter(Boolean) : names;
  const unknown = want.filter((n) => !names.includes(n));
  if (unknown.length || !want.length) {
    console.error('launcher_e2e: no such case:', unknown.join(' ') || '(none named)', '\ncases:', names.join(' '));
    process.exit(2);
  }
  await connect();
  // what a run that died left in this chrome: its tabs would go on asking the server below, and the
  // server's log is what sharedCache judges
  const { browserContextIds } = await send('Target.getBrowserContexts');
  for (const id of browserContextIds) await send('Target.disposeBrowserContext', { browserContextId: id }).catch(() => {});
  await host(false);
  // ONLY=name [REPEAT=n]: that check alone, n times (a flaky one's rate)
  if (process.env.ONLY) {
    const only = { loadingText, gesturesOutside, settingsPane, aliasingDefault, fullscreenRow, handAcrossScaling, handAfterTaps, tapSound, backgroundPause, scalingAndBars, filtersMatch, wholePicture, launcherTouch, throughWorker, indexesHeld: () => indexesHeld(+process.env.HOLD || 6), soundOnce, stateFiles, exitTiming: async () => { await exitTiming(''); await exitTiming('&st=1'); }, theLauncher, riwcTile, ricTile, riuTile, rispTile, tapAway: async () => { for (const touch of [false, true]) await tapAway('riu', 'S14_3_PODWORKO', [630, 480], [185, 379], touch); }, noHourglass: async () => { for (const g of (process.env.GAMES || 'rikn, rikwa, riwc, ric').split(', ')) await noHourglass(g, NO_HOURGLASS[g]); }, tapAwayAll: async () => { for (const g of (process.env.GAMES || 'rikn, rikwa, riwc, ric, risp, riu').split(', ')) await tapAwayGame(g); }, riuCursor: async () => { for (const h of (process.env.HOW || 'tile, direct, touch').split(', ')) await gameCursor('riu', RIU_CURSORS, h); }, rispCursor: async () => { for (const h of (process.env.HOW || 'tile, direct, touch').split(', ')) await gameCursor('risp', RISP_CURSORS, h); }, pickChecks, pickFrames: async () => { for (const g of (process.env.GAMES || 'ric, riwc, rikn, rikwa, riu').split(', ')) await pickFrames(g, !!process.env.SLOW); }, loadPhases: async () => { for (const g of (process.env.GAMES || 'riwc, ric, rikn, rikwa').split(', ')) await loadPhases(g, !!process.env.SLOW); }, oneCanvas: async () => { await oneCanvas(''); await oneCanvas('gpu'); }, instantTouch, handBack, pointerKept, outroPointerKept, cornerRises, edgeTap, mobileBackground, directStarts, tileMenu, sharedCache: () => sharedCache(false), dataRows, launcherEsc, showDownloads, allGamesData, clearRow, playtimeKill, playtimePauses, stateMusic: async () => { for (const g of (process.env.GAMES || 'risp, riu, ric, rikn, rikwa, riwc').split(', ')) await stateMusic(g); }, gapMeasure, gapChecks, noPreloadBeforeClick, exitTaps: async () => { for (const g of (process.env.GAMES || "risp").split(", ")) await exitTaps(g); }, tapToHot: async () => { for (const g of (process.env.GAMES || "risp, riu").split(", ")) await tapToHot(g); }, cacheSize }[process.env.ONLY];
    let fails = 0;
    for (let i = 0; i < (+process.env.REPEAT || 1); i++) {
      try { await only(); } catch (e) { fails++; log('run', i + 1, 'failed:', e.message); }
    }
    console.log(`launcher_e2e ${process.env.ONLY}: ${fails} of ${+process.env.REPEAT || 1} failed`);
    server.kill();
    process.exit(fails ? 1 : 0);
  }
  const timed = !!(process.env.CASES || process.env.CASE_TIMES);
  for (const [n, f] of steps) {
    if (!want.includes(n)) continue;
    const t0 = Date.now();
    currentCase = n;
    await f();
    if (timed) console.log(`[case] ${n} ${((Date.now() - t0) / 1000).toFixed(1)} s`);
  }
  if (process.env.CASES) {
    console.log(`launcher_e2e ok (${want.length} of ${names.length} cases)`);
    server.kill();
    process.exit(0);
  }
  console.log('launcher_e2e ok');
  server.kill();
  process.exit(0);
})().catch((e) => {
  console.error(e);
  if (currentCase) console.error('[case] failed:', currentCase);
  if (server) server.kill();
  process.exit(1);
});
