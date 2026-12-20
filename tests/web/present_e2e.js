// the web presenter end to end, in a chrome started with --remote-debugging-port (not part of
// ctest): for each way of drawing the bytes it shows equal the game's screen widened like a frame
// dump, a screenshot agrees, a lost context falls to the 2d canvas and comes back, with the
// picture right at each step
'use strict';
if (process.argv.includes('--help') || process.argv.includes('-h')) {
  console.log(`usage: node tests/web/present_e2e.js BASE_URL [CDP_URL]
the web presenter end to end in a chrome with --remote-debugging-port. not in ctest.
cdp default http://127.0.0.1:9333.

  -h, --help  this text

example:
  python3 tools/serve.py 8720 build/web/dist &
  node tests/web/present_e2e.js http://127.0.0.1:8720`);
  process.exit(0);
}
const assert = require('assert');

const BASE = process.argv[2];
const CDP = process.argv[3] || 'http://127.0.0.1:9333';
if (!BASE) {
  console.error('usage: node present_e2e.js BASE_URL [CDP_URL]');
  process.exit(2);
}
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const log = (...a) => console.log('[present]', ...a);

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
    await sleep(50);
  }
}

// bytes shown against the screen in memory, in one task so the game can't move on in between;
// the number of pixels that differ
const COMPARE = `(() => {
  const p = Module.present, m = Module.picture, px = Module.presentPixels;
  const got = p.read(m[0], m[1], m[2], m[3], m[4], m[5]);
  const w = 800, h = 600, stride = p.kind() === '2d' ? 800 : m[4];
  const ox = p.kind() === '2d' ? 0 : m[0], oy = p.kind() === '2d' ? 0 : m[1];
  let bad = 0;
  for (let y = 0; y < h; y++) for (let x = 0; x < w; x++) {
    const v = px[y * w + x], r = v >> 11 & 31, g = v >> 5 & 63, b = v & 31;
    const o = ((y + oy) * stride + x + ox) * 4;
    if (got[o] !== (r << 3 | r >> 2) || got[o + 1] !== (g << 2 | g >> 4) || got[o + 2] !== (b << 3 | b >> 2)) bad++;
  }
  return bad;
})()`;

// what the compositor shows against the screen in memory
async function screenshotDiffers() {
  await ev('new Promise(requestAnimationFrame)');
  const d = (await send('Page.captureScreenshot', { format: 'png', clip: { x: 0, y: 0, width: 800, height: 600, scale: 1 } })).data;
  return ev(`(async () => {
    const bm = await createImageBitmap(await (await fetch('data:image/png;base64,${d}')).blob());
    const c = new OffscreenCanvas(bm.width, bm.height), g = c.getContext('2d');
    g.drawImage(bm, 0, 0);
    const got = g.getImageData(0, 0, 800, 600).data, px = Module.presentPixels;
    let bad = 0;
    for (let i = 0; i < 480000; i++) {
      const v = px[i], r = v >> 11 & 31, gg = v >> 5 & 63, b = v & 31, o = i * 4;
      if (got[o] !== (r << 3 | r >> 2) || got[o + 1] !== (gg << 2 | gg >> 4) || got[o + 2] !== (b << 3 | b >> 2)) bad++;
    }
    return bad;
  })()`);
}

async function open(renderer) {
  const t = await (await fetch(CDP + '/json/new?about:blank', { method: 'PUT' })).json();
  await new Promise((res, rej) => {
    ws = new WebSocket(t.webSocketDebuggerUrl);
    ws.onopen = res;
    ws.onerror = rej;
    ws.onmessage = (m) => {
      const d = JSON.parse(m.data);
      if (d.id && waiting.has(d.id)) {
        const w = waiting.get(d.id);
        waiting.delete(d.id);
        if (d.error) w.rej(new Error(w.method + ': ' + d.error.message));
        else w.res(d.result);
      }
    };
  });
  await send('Page.enable');
  await send('Runtime.enable');
  await send('Emulation.setDeviceMetricsOverride', { width: 800, height: 600, deviceScaleFactor: 1, mobile: false });
  // the page's pixels are compared with the game's own: nearest aliasing, integer scaling, density 1
  await send('Page.addScriptToEvaluateOnNewDocument', { source: `try { localStorage.setItem('bloomooSettings', JSON.stringify({ aliasing: 0, scaling: 0 })); } catch (e) {}` });
  await send('Page.navigate', { url: BASE + '/?nosw&game=rikn&scene=TARGOWISKO&renderer=' + renderer });
  await until('!!(Module.present && Module.presentPixels && Module.picture && Module.gameMs > 2000)', 120000, renderer + ' start');
  return t.id;
}

async function close(id) {
  ws.close();
  await fetch(CDP + '/json/close/' + id);
}

async function samePicture(what) {
  // the game moving on can only change it between frames, not inside the task
  assert.strictEqual(await ev(COMPARE), 0, what + ': bytes');
  log(what, 'bytes equal');
}

// the game holds still for the screenshot, as behind the save box
async function sameShot(what) {
  await ev('Module.saveBoxOpen = 1');
  await sleep(400);
  const bad = await screenshotDiffers();
  await ev('Module.saveBoxOpen = 0');
  assert.strictEqual(bad, 0, what + ': screenshot');
  log(what, 'screenshot equal');
}

(async () => {
  for (const [renderer, kind] of [['webgl2', 'webgl2'], ['webgl1', 'webgl1'], ['software', '2d'], ['auto', null]]) {
    const id = await open(renderer);
    const got = await ev('Module.present.kind()');
    if (kind) assert.strictEqual(got, kind);
    log(renderer, 'draws with', got);
    await samePicture(renderer);
    await sameShot(renderer);
    if (got !== '2d') {
      await ev("Module.lostExt = Module.canvas.getContext('" + (got === 'webgl2' ? 'webgl2' : 'webgl') + "').getExtension('WEBGL_lose_context'), Module.lostExt.loseContext()");
      await until("Module.present.kind() === '2d'", 5000, 'falls to 2d');
      await until("document.getElementById('canvas2d').style.display === 'block'", 5000);
      await sleep(300);
      await samePicture(renderer + ' lost');
      await sameShot(renderer + ' lost');
      await ev('Module.lostExt.restoreContext()');
      await until(`Module.present.kind() === '${got}'`, 5000, 'comes back');
      await sleep(300);
      assert.strictEqual(await ev("document.getElementById('canvas2d').style.display"), 'none');
      await samePicture(renderer + ' restored');
      await sameShot(renderer + ' restored');
    }
    await close(id);
  }
  log('ok');
  process.exit(0);
})().catch((e) => {
  console.error(e);
  process.exit(1);
});
