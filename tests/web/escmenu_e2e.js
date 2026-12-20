// escape in a game on a keyboard (src/platform/esckey.h, always): the page's save box opens and escape closes it, the
// game never gets escape (Module.gameKeys, the presses it got by dinput code) while another key still reaches it, the
// game holds while the box is up; in the launcher escape opens no box. § and ` do the same as escape (the browser
// keeps escape while fullscreen or holding the pointer). in a chrome started with
// --remote-debugging-port (not part of ctest):
//   python3 tools/serve.py 8997 build/web/dist &
//   node tests/web/escmenu_e2e.js http://127.0.0.1:8997 [http://127.0.0.1:9497] [OUT_DIR]
'use strict';
if (process.argv.includes('--help') || process.argv.includes('-h')) {
  console.log(`usage: node tests/web/escmenu_e2e.js BASE_URL [CDP_URL] [OUT_DIR]
escape opens and closes the game options box in a game, the game gets no escape, the launcher opens none. not in
ctest. cdp default http://127.0.0.1:9497, out default a new temp folder.

  -h, --help  this text`);
  process.exit(0);
}
const assert = require('assert');
const fs = require('fs');
const path = require('path');

const BASE = process.argv[2];
const CDP = process.argv[3] || 'http://127.0.0.1:9497';
const OUT = process.argv[4] || fs.mkdtempSync(path.join(require('os').tmpdir(), 'escmenu-e2e-'));
if (!BASE) {
  console.error('usage: node escmenu_e2e.js BASE_URL [CDP_URL] [OUT_DIR]');
  process.exit(2);
}
const origin = new URL(BASE).origin;
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const log = (...a) => console.log('[e2e]', ...a);

let ws, seq = 0;
const waiting = new Map();
function send(method, params = {}) {
  const id = ++seq;
  ws.send(JSON.stringify({ id, method, params }));
  return new Promise((res, rej) => waiting.set(id, { res, rej, method }));
}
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
async function shot(name) {
  const d = (await send('Page.captureScreenshot', { format: 'png' })).data;
  fs.writeFileSync(path.join(OUT, name + '.png'), Buffer.from(d, 'base64'));
}
const KEYS = {
  Escape: { key: 'Escape', code: 'Escape', windowsVirtualKeyCode: 27 },
  A: { key: 'a', code: 'KeyA', windowsVirtualKeyCode: 65, text: 'a' },
  // § and ` stand for escape on the web (esckey.h webEscAlias, saves.js isEscKey): a mac iso keyboard's two
  Section: { key: '\u00a7', code: 'IntlBackslash', windowsVirtualKeyCode: 226, text: '\u00a7' },
  Backquote: { key: '`', code: 'Backquote', windowsVirtualKeyCode: 192, text: '`' },
};
async function key(k, type) {
  const p = Object.assign({ type }, KEYS[k]);
  if (type === 'keyUp') delete p.text;
  await send('Input.dispatchKeyEvent', p);
}
async function press(k, holdMs = 60) {
  await key(k, 'keyDown');
  await sleep(holdMs);
  await key(k, 'keyUp');
}
const boxUp = "!!document.getElementById('savebox') && !!document.getElementById('savebox').parentNode";
const escToGame = '(Module.gameKeys && Module.gameKeys[1]) || 0';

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
    }
  };
  try {
    await send('Page.enable');
    await send('Runtime.enable');
    await send('Emulation.setDeviceMetricsOverride', { width: 1024, height: 768, deviceScaleFactor: 1, mobile: false });
    await send('Storage.clearDataForOrigin', { origin, storageTypes: 'all' });

    // 1. the launcher: escape opens no box (there is none before a game runs)
    await send('Page.navigate', { url: BASE + '/?nosw' });
    await until("typeof Module !== 'undefined' && !!Module.canvas && (Module.launcherSounds !== undefined || !!document.querySelector('canvas'))", 60000, 'launcher');
    await sleep(3000);
    await press('Escape');
    await sleep(500);
    assert.ok(!(await ev(boxUp)), 'no box in the launcher');
    assert.ok(!(await ev('!!Module.showSaveBox')), 'the launcher has no save box');
    for (const k of ['Section', 'Backquote']) await press(k);
    await sleep(500);
    assert.ok(!(await ev(boxUp)), 'no box in the launcher (§, `)');
    log('launcher: escape opened nothing');

    // 2. a game
    await send('Page.navigate', { url: BASE + '/?nosw&game=rikn' });
    await sleep(300);
    await until("typeof Module !== 'undefined' && Module.gameMs > 4000 && !!Module.showSaveBox", 90000, 'game running');
    // the counter works: a letter reaches the game
    await press('A');
    await until('Module.gameKeys && Module.gameKeys[0x1e] > 0', 3000, 'the game got A');
    log('a letter reached the game:', JSON.stringify(await ev('Module.gameKeys')));

    // 3. escape: the box, at once (a short press), the game gets nothing of it and holds
    await press('Escape');
    await until(boxUp, 3000, 'box open on escape');
    assert.strictEqual(await ev('Module.saveBoxOpen'), 1);
    await sleep(300);
    const g0 = await ev('Module.gameMs');
    await sleep(700);
    assert.strictEqual(await ev('Module.gameMs'), g0, 'game clock held while the box is open');
    await shot('1-box');
    assert.strictEqual(await ev(escToGame), 0, 'no escape for the game (open)');

    // 4. escape again closes it; still nothing for the game, and the game goes on
    await press('Escape');
    await until('!(' + boxUp + ')', 3000, 'box closed on escape');
    assert.strictEqual(await ev('Module.saveBoxOpen'), 0);
    await sleep(500);
    assert.strictEqual(await ev(escToGame), 0, 'no escape for the game (close)');
    const g1 = await ev('Module.gameMs');
    await sleep(700);
    assert.ok((await ev('Module.gameMs')) > g1, 'the game runs again');

    // 5. a long press opens it too, its repeats close nothing, and the game still gets nothing
    await key('Escape', 'keyDown');
    for (let i = 0; i < 5; i++) {
      await sleep(100);
      await send('Input.dispatchKeyEvent', Object.assign({ type: 'keyDown', autoRepeat: true }, KEYS.Escape));
    }
    await key('Escape', 'keyUp');
    await until(boxUp, 3000, 'box open on a long press');
    await sleep(300);
    assert.ok(await ev(boxUp), 'still open after the repeats');
    await press('Escape');
    await until('!(' + boxUp + ')', 3000, 'closed again');
    await sleep(300);
    assert.strictEqual(await ev(escToGame), 0, 'no escape for the game (long press)');
    await shot('2-closed');

    // 6. § and ` do what escape does: the box opens and closes, the game gets neither them nor escape
    for (const k of ['Section', 'Backquote']) {
      await press(k);
      await until(boxUp, 3000, 'box open on ' + k);
      await sleep(300);
      await press(k);
      await until('!(' + boxUp + ')', 3000, 'box closed on ' + k);
      await sleep(300);
      assert.strictEqual(await ev(escToGame), 0, 'no escape for the game (' + k + ')');
      assert.strictEqual(await ev('(Module.gameKeys && (Module.gameKeys[0x29] || Module.gameKeys[0x56])) || 0'), 0, k + ' never reached the game');
      log(k, 'opened and closed the box');
    }
    await shot('3-section-backquote');
    log('ok, files in', OUT);
  } catch (e) {
    console.error(e);
    process.exitCode = 1;
  } finally {
    try { await send('Storage.clearDataForOrigin', { origin, storageTypes: 'all' }); } catch (e) {}
    ws.close();
    await fetch(CDP + '/json/close/' + tab.id).catch(() => {});
  }
})();
