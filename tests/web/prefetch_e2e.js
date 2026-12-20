// fetching ahead on a slow line, end to end in a headless muted chrome (not part of ctest: it needs chrome and
// a dist with the games). over tools/serve.py (a host that only serves files), the line throttled by the devtools (8 mbit, 40 ms by default):
//   a scene change after the next scene was fetched ahead waits on no file (Module.fileWaits stays empty
//   from the change until the new scene runs) and holds the game no longer than a pass or two;
//   a file wanted now (the queue's urgent get) while the next scenes come in the background is served first:
//   the background is cut, the file comes in about the time it alone takes on the line;
//   no frame takes longer than the page's limit while the background downloads run (50 ms, as
//   launcher_e2e's checks).
// a click in rikwa's PIRACI on its help button, which reads the help table and plays its sounds: no wait.
// riwc's CS_PREKOPIEC goes on by itself into the arcade game KONTROLA.
// riu's menu jumps into chapter 2 (the page's goto; a click on its button half a second after the menu came), a scene
// the background has not reached: its start (its pack, the files no pack holds), no background request beside them,
// its first picture within the start's bytes at the line's rate and 1.5 s.
// ric's START goes on by itself after 3 s into INTRO_1, whose start is 4 mb: cold, the line is full until those
// came, so the change waits. the start comes alone at the line's rate, a sound START reads meanwhile in about its
// own time beside it, and the game goes on with its last byte.
// per game: rikn (its title to the menu by itself, CUTSCENKI to MENUSLOTY, while CUTSCENKI's 61 MB of later files
// come; MENUSLOTY, then the page again at ZAJEZDNIA) and riwc (its intro, CS_INTRO0 to CS_INTRO1 by itself).
// --ref DIST runs the same scene changes on another dist (one without fetching ahead) and only measures.
//   chrome --headless=new --mute-audio --remote-debugging-port=9481 --user-data-dir=/tmp/pf about:blank &
//   node tests/web/prefetch_e2e.js build/web/dist 9481 8981 [--ref DIST]
'use strict';
if (process.argv.includes('--help') || process.argv.includes('-h')) {
  console.log(`usage: node tests/web/prefetch_e2e.js [DIST] [CDP_PORT] [PORT] [--ref DIST] [--only GAME]
fetching ahead on a throttled line in a headless muted chrome. not in ctest. defaults: build/web/dist, 9481,
8981. --ref DIST: the same scene changes on another dist, measured only (the numbers before).

  -h, --help  this text

environment:
  E2E_KBPS, E2E_RTT  the line (default 8000 kbit/s, 40 ms)

example:
  chrome --headless=new --mute-audio --remote-debugging-port=9481 --user-data-dir=/tmp/pf about:blank &
  node tests/web/prefetch_e2e.js build/web/dist 9481 8981`);
  process.exit(0);
}
const assert = require('assert');
const path = require('path');
const { spawn } = require('child_process');

const args = process.argv.slice(2);
const opt = (name) => { const i = args.indexOf(name); if (i < 0) return null; const v = args[i + 1]; args.splice(i, 2); return v; };
const REF = opt('--ref'), ONLY = opt('--only');
const DIST = path.resolve(REF || args[0] || path.join(__dirname, '../../build/web/dist'));
const CDP = args[1] || '9481', PORT = +(args[2] || 8981);
const KBPS = +(process.env.E2E_KBPS || 8000), RTT = +(process.env.E2E_RTT || 40);
const FRAME_LIMIT = 50;
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const log = (...a) => console.log('[prefetch]', ...a);

let seq = 0, ws;
const waiting = new Map(), listeners = new Set();
function send(method, params, sessionId) {
  return new Promise((resolve, reject) => {
    const id = ++seq;
    waiting.set(id, { resolve, reject });
    ws.send(JSON.stringify({ id, method, params: params || {}, sessionId }));
  });
}

// every frame the page draws: its time, the game clock, the scene
const WATCH = `self.__fr = []; self.__sc = [];
(function f(t) {
  var M = self.Module, g = M && M.gameMs || 0, s = '';
  try { s = M && M._bloomoo_scene && M.UTF8ToString ? M.UTF8ToString(M._bloomoo_scene()) : ''; } catch (e) {}
  __fr.push([t, g]);
  if (s && s !== '-' && (!__sc.length || __sc[__sc.length - 1][1] !== s)) __sc.push([t, s]);
  requestAnimationFrame(f);
})(0);`;

async function tab() {
  const { browserContextId } = await send('Target.createBrowserContext');
  const { targetId } = await send('Target.createTarget', { url: 'about:blank', browserContextId, width: 1000, height: 700 });
  const { sessionId } = await send('Target.attachToTarget', { targetId, flatten: true });
  const t = { sessionId, browserContextId, errors: [], console: [], reqs: new Map() };
  listeners.add((m) => {
    if (m.sessionId !== sessionId) return;
    // the game's requests (node's clock): sent, last byte, bytes on the wire, priority (the background asks at low priority)
    if (m.method === 'Network.requestWillBeSent' && /\/(api\/bundle|data\/)/.test(m.params.request.url) && !t.reqs.has(m.params.requestId))
      t.reqs.set(m.params.requestId, { u: m.params.request.url.replace(/^https?:\/\/[^/]+\//, '').split('?')[0], pri: m.params.request.initialPriority, sent: Date.now(), last: 0, bytes: 0 });
    if (m.method === 'Network.dataReceived' && t.reqs.has(m.params.requestId)) t.reqs.get(m.params.requestId).bytes += m.params.encodedDataLength;
    if ((m.method === 'Network.loadingFinished' || m.method === 'Network.loadingFailed') && t.reqs.has(m.params.requestId))
      t.reqs.get(m.params.requestId).last = Date.now();
    if (m.method === 'Runtime.exceptionThrown') t.errors.push(m.params.exceptionDetails.exception?.description || m.params.exceptionDetails.text);
    if (m.method === 'Runtime.consoleAPICalled') t.console.push(m.params.args.map((a) => a.value).join(' '));
  });
  await send('Page.bringToFront', {}, sessionId);
  await send('Page.enable', {}, sessionId);
  await send('Runtime.enable', {}, sessionId);
  await send('Network.enable', {}, sessionId);
  await send('Network.emulateNetworkConditions', { offline: false, latency: RTT, downloadThroughput: KBPS * 1000 / 8, uploadThroughput: 4e6 / 8 }, sessionId);
  await send('Page.addScriptToEvaluateOnNewDocument', { source: WATCH }, sessionId);
  t.ev = async (expr) => {
    const r = await send('Runtime.evaluate', { expression: expr, returnByValue: true, awaitPromise: true }, sessionId);
    if (r.exceptionDetails) throw new Error(expr.slice(0, 80) + ': ' + (r.exceptionDetails.exception?.description || r.exceptionDetails.text));
    return r.result.value;
  };
  t.until = async (expr, ms, what) => {
    const t0 = Date.now();
    for (;;) {
      try { const v = await t.ev(expr); if (v) return v; } catch (e) {}
      if (Date.now() - t0 > ms) throw new Error('timed out: ' + (what || expr));
      await sleep(100);
    }
  };
  t.go = (q) => send('Page.navigate', { url: `http://127.0.0.1:${PORT}/${q}` }, sessionId);
  t.close = () => send('Target.disposeBrowserContext', { browserContextId });
  return t;
}

const scene = "(() => { const s = self.__sc; return s.length ? s[s.length - 1][1] : ''; })()";
const hasQueue = 'self.BloomooBundle && !!BloomooBundle.queue';

// the longest stretch the game clock stood still (the picture held) between two page times, and the longest frame
async function frames(t, from, to) {
  const fr = await t.ev(`__fr.filter((f) => f[0] >= ${from} && f[0] <= ${to})`);
  let held = 0, since = null, worst = 0;
  for (let i = 1; i < fr.length; i++) {
    worst = Math.max(worst, fr[i][0] - fr[i - 1][0]);
    const still = fr[i][1] > 0 && fr[i][1] === fr[i - 1][1];
    if (still && since === null) since = fr[i - 1][0];
    if (!still && since !== null) { held = Math.max(held, fr[i][0] - since); since = null; }
  }
  if (since !== null && fr.length) held = Math.max(held, fr[fr.length - 1][0] - since);
  return { held: Math.round(held), worst: Math.round(worst), n: fr.length };
}

// from scene `from` (reached by `query`) to `to`, by `trigger` (a key, or nothing: the scene goes on by itself)
async function change(game, query, from, to, key, beside) {
  const t = await tab();
  const out = { game, from, to };
  try {
    await t.go(query);
    await t.until(`Module.gameMs > 1000 && ${scene} === ${JSON.stringify(from)}`, 240000, game + ': ' + from);
    const queue = await t.ev(hasQueue) && !REF;
    // the next scenes come in the background meanwhile; the frames then
    const t0 = await t.ev('performance.now()');
    if (queue) {
      await t.until(`BloomooBundle.queue.stats.ahead.some((a) => a[0] === ${JSON.stringify(to)}) || ${scene} === ${JSON.stringify(to)}`, 240000, game + ': ' + to + ' fetched ahead');
      out.ahead = await t.ev(`BloomooBundle.queue.stats.ahead.find((a) => a[0] === ${JSON.stringify(to)}) || null`);
      // the scene went on before its next one came: nothing this case can tell (a slower line than the game's pace)
      assert.ok(out.ahead, game + ': ' + from + ' went on to ' + to + ' before that was fetched ahead');
      // its start files came while the current scene's later files were still on their way
      if (beside) assert.ok(out.ahead[3] > 0, game + ': ' + to + ' came only after ' + from + "'s later files");
    } else await sleep(+(process.env.E2E_REF_WAIT || 30000));
    const t1 = await t.ev('performance.now()');
    out.background = await frames(t, t0, t1);
    // the change
    await t.ev('Module.fileWaits = [], 1');
    let t2 = await t.ev('performance.now()');
    if (key === 'reload') {
      // the same browser (its cache) starting again at that scene: what it reads comes from the cache
      await t.go(`?nosw&game=${game}&scene=${to}`);
      await sleep(500);
      await t.until('!!self.__fr && __fr.length > 0', 60000, 'the page again');
      t2 = 0;
    } else if (key) {
      for (let i = 0; i < 40 && (await t.ev(scene)) === from; i++) {
        await t.ev(`Module._bloomoo_key(${key}, 1), setTimeout(() => Module._bloomoo_key(${key}, 0), 60), 1`);
        await sleep(500);
      }
    }
    await t.until(`${scene} === ${JSON.stringify(to)}`, 240000, game + ': on to ' + to);
    const at = await t.ev(`__sc.find((s) => s[1] === ${JSON.stringify(to)})[0]`);
    // the new scene running a while (its own fetch ahead starts meanwhile)
    await t.until(`(() => { const f = __fr[__fr.length - 1], a = __fr.find((x) => x[0] >= ${at}); return f[1] - a[1] > 2000; })()`, 120000, to + ' runs');
    const t3 = await t.ev('performance.now()');
    out.waits = await t.ev(`(Module.fileWaits || []).filter((w) => w[3] >= ${t2} && w[3] <= ${at + 1500})`);
    out.change = await frames(t, t2, t3);
    const read = t.console.filter((l) => /read at run time|which names no scene/.test(l));
    if (read.length) log(game, 'targets read at run time:', read.map((l) => l.replace(/^prefetch: /, '')).join(' | '));
    const peek = await t.ev('Module.peekStats || null');
    if (peek) log(game, 'reading them:', peek.n, 'times,', (peek.us / peek.n).toFixed(1), 'us each,', peek.most.toFixed(1), 'us at most');
    log(game, from, '->', to, REF ? '(ref)' : '', 'held', out.change.held, 'ms, waits', JSON.stringify(out.waits),
      'longest frame', out.change.worst, 'ms; while fetching ahead: longest frame', out.background.worst, 'ms', out.ahead ? 'ahead ' + JSON.stringify(out.ahead) : '');
    if (!REF) {
      // a read of the old scene's own later files as it ends may still wait a pass or two for one asked for first
      assert.deepStrictEqual(out.waits.filter((w) => w[1] >= 100), [], game + ': the change waited on the network');
      assert.ok(out.background.worst < FRAME_LIMIT, game + ': a frame of ' + out.background.worst + ' ms while fetching ahead');
      assert.deepStrictEqual(t.errors, [], game + ': no errors');
    }
  } finally {
    await t.close();
  }
  return out;
}

// a click that loads files the scene names only at run time (rikwa's help: its table, the table's sounds and
// pictures): with the rest of the scene fetched in the background first, the click waits on nothing
async function clickCase(game, query, at, what) {
  const t = await tab();
  try {
    await t.go(query);
    await t.until('Module.gameMs > 1000 && !!Module.picture', 240000, game);
    // the rest of the scene came (nothing of the page's own on the way); the old page only gets the time
    if (!REF && (await t.ev(hasQueue))) await t.until('(q => !q.holds && !q.cur.length && !q.running.some((j) => j.current) && q.stats.current > 0)(BloomooBundle.queue)', 240000, game + ': the rest of the scene');
    else await sleep(+(process.env.E2E_REF_WAIT || 30000));
    // the game's 800 x 600 in the page: Module.picture is x, y, w, h in device pixels
    const [x, y] = await t.ev(`(() => { const p = Module.picture, k = devicePixelRatio, b = Module.canvas.getBoundingClientRect();
      return [b.left + (p[0] + ${at[0]} * p[2] / 800) / k, b.top + (p[1] + ${at[1]} * p[3] / 600) / k]; })()`);
    await t.ev('Module.fileWaits = [], 1');
    const t0 = await t.ev('performance.now()');
    await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y }, t.sessionId);
    await sleep(300);
    await send('Input.dispatchMouseEvent', { type: 'mousePressed', x, y, button: 'left', clickCount: 1 }, t.sessionId);
    await sleep(60);
    await send('Input.dispatchMouseEvent', { type: 'mouseReleased', x, y, button: 'left', clickCount: 1 }, t.sessionId);
    await sleep(6000);
    const t1 = await t.ev('performance.now()');
    const waits = await t.ev(`(Module.fileWaits || []).filter((w) => w[3] >= ${t0})`);
    const f = await frames(t, t0, t1);
    const waited = waits.reduce((a, w) => a + w[1], 0);
    log(game, what, REF ? '(ref)' : '', 'held', f.held, 'ms, waits', waited, 'ms', JSON.stringify(waits.slice(0, 6)), 'longest frame', f.worst, 'ms');
    if (!REF) {
      assert.deepStrictEqual(waits, [], game + ': ' + what + ' waited on files');
      assert.ok(f.worst < FRAME_LIMIT, game + ': a frame of ' + f.worst + ' ms');
      assert.deepStrictEqual(t.errors, [], game + ': no errors');
    }
    return { game, held: f.held, waited };
  } finally {
    await t.close();
  }
}

// a jump from a menu into a scene nothing fetched ahead (riu's MENUGLOWNE into chapter 2: "its so slow when i need
// scene data immediately"), the browser cold (a context of its own). `how`: the page's query, what runs until the menu
// came (`before`, every 1.6 s), how long the menu is up (`look`) and the jump (`go`: a click, or the page's goto by
// default). the scene's start goes out at once (its pack whole, the files no pack holds), the background asks for nothing while they
// are on their way, and the scene's first picture comes within the start's bytes at the line's rate and 1.5 s
async function jumpCase(game, menu, to, how) {
  how = how || {};
  const fs = require('fs');
  const man = fs.readFileSync(path.join(DIST, 'data', game, 'manifest.txt'), 'utf8').split('\n').map((l) => l.split('\t'));
  const size = new Map(fs.readFileSync(path.join(DIST, 'data', game, 'index.txt'), 'utf8').split('\n').map((l) => l.split('\t'))
    .filter((c) => c.length >= 4).map((c) => [c[0].toLowerCase(), +c[2]]));
  const startBytes = (man.find((c) => c[0] === 'scene' && c[1] === to) || []).slice(2).reduce((a, f) => a + (size.get(f.toLowerCase()) || 0), 0);
  const t = await tab();
  try {
    await t.go(how.query || `?nosw&game=${game}&scene=${menu}`);
    for (let k = 0; !(await t.ev(`Module.gameMs > 1000 && ${scene} === ${JSON.stringify(menu)}`).catch(() => false)); k++) {
      if (k > 1200) throw new Error(game + ': ' + menu + ' never came');
      if (how.before && k % 8 === 0) await how.before(t).catch(() => {});
      await sleep(200);
    }
    await sleep(how.look === undefined ? 3000 : how.look);
    const busy = await t.ev('BloomooBundle.queue.running.length');
    await t.ev('Module.fileWaits = [], 1');
    const at = await t.ev('performance.now()'), atNode = Date.now();
    if (how.go) await how.go(t);
    else await t.ev(`Module.ccall('bloomoo_goto', null, ['string'], [${JSON.stringify(to)}]), 1`);
    // its first picture: the first frame of the scene with its clock running on
    const pic = await t.until(`(() => { const s = __sc.find((x) => x[1] === ${JSON.stringify(to)} && x[0] >= ${at}); if (!s) return 0;
      const f = __fr.filter((x) => x[0] >= s[0]); return f.length > 1 && f[f.length - 1][1] > f[0][1] ? f.find((x) => x[1] > f[0][1])[0] : 0; })()`, 120000, to + "'s picture");
    const ms = Math.round(pic - at), picNode = atNode + ms;
    const reqs = [...t.reqs.values()].filter((r) => r.sent >= atNode - 50 && r.sent <= picNode);
    const demand = reqs.filter((r) => r.pri !== 'Low' && r.pri !== 'VeryLow');
    // the background's requests sent while one of the scene's was on its way
    const bg = reqs.filter((r) => !demand.includes(r) && demand.some((d) => d.sent <= r.sent && (!d.last || d.last > r.sent)));
    // the scene's requests on their way at once, at most
    let most = 0;
    for (const r of demand) most = Math.max(most, demand.filter((x) => x.sent <= r.sent && (!x.last || x.last > r.sent)).length);
    const bound = Math.round(startBytes * 8 / KBPS + 1500);
    const waits = await t.ev(`(Module.fileWaits || []).filter((w) => w[3] >= ${at})`);
    log(game, menu, '->', to, how.go ? '(a click)' : "(the page's goto)", REF ? '(ref)' : '', 'its first picture', ms, 'ms (bound', bound, 'ms: its start',
      (startBytes / 1e6).toFixed(2), 'MB), background loads at the jump', busy, '; requests: the scene', demand.length, '(', most, 'at once), the background beside them',
      bg.length, '; waits', waits.length, waits.reduce((a, w) => a + w[1], 0), 'ms');
    if (!REF) {
      assert.ok(ms <= bound, `${game}: ${to}'s first picture ${ms} ms after the jump, past ${bound} ms`);
      assert.deepStrictEqual(bg.map((r) => r.u), [], game + ': the background asked for more beside ' + to + "'s start");
      assert.deepStrictEqual(t.errors, [], game + ': no errors');
    }
    return { game, ms, bound, most };
  } finally {
    await t.close();
  }
}
// a scene that goes on by itself into one whose start the line cannot bring in time (ric's START, 3 s, into
// INTRO_1, 4 mb), the browser cold: the next scene's start is the first the background asks for (its pack and the
// start files no pack holds), its bytes and those of the urgent gets beside it at the line's rate and a few round trips; each urgent get (a sound the
// scene reads meanwhile) takes about what it takes alone; the change's wait ends with the request's last byte
async function sureCase(game, query, from, to) {
  const fs = require('fs');
  const size = new Map(fs.readFileSync(path.join(DIST, 'data', game, 'index.txt'), 'utf8').split('\n').map((l) => l.split('\t'))
    .filter((c) => c.length >= 4).map((c) => ['data/' + c[1], +c[2]]));
  const t = await tab();
  try {
    await t.go(query);
    await t.until(`${scene} === ${JSON.stringify(to)}`, 240000, game + ': on to ' + to);
    const at = await t.ev(`__sc.find((s) => s[1] === ${JSON.stringify(to)})[0]`);
    await t.until(`(() => { const f = __fr[__fr.length - 1], a = __fr.find((x) => x[0] >= ${at}); return f[1] - a[1] > 1000; })()`, 120000, to + ' runs');
    // the page's clock on node's
    const off = Date.now() - await t.ev('performance.now()');
    const ahead = await t.ev('BloomooBundle.queue.stats.ahead');
    // the start's requests: its pack and the start files no pack holds, each a background (low) request
    const man = fs.readFileSync(path.join(DIST, 'data', game, 'manifest.txt'), 'utf8').split('\n').map((l) => l.split('\t'));
    const stored = new Map(fs.readFileSync(path.join(DIST, 'data', game, 'index.txt'), 'utf8').split('\n').map((l) => l.split('\t'))
      .filter((c) => c.length >= 4).map((c) => [c[0].toLowerCase(), 'data/' + c[1]]));
    const own = new Set((man.find((c) => c[0] === 'scene' && c[1] === to) || []).slice(2).map((f) => stored.get(f.toLowerCase())).filter(Boolean));
    const packRx = new RegExp('/packs/' + to + '\\.bmz$', 'i');
    const bg = [...t.reqs.values()].filter((r) => (r.pri === 'Low' || r.pri === 'VeryLow') && (packRx.test(decodeURIComponent(r.u)) || own.has(r.u)))
      .sort((a, b) => a.sent - b.sent);
    assert.ok(bg.length, game + ': ' + to + "'s start was not fetched ahead");
    const first = { u: bg[0].u, sent: bg[0].sent, last: Math.max(...bg.map((r) => r.last || 0)) }, wire = bg.reduce((a, r) => a + r.bytes, 0);
    const urgent = [...t.reqs.values()].filter((r) => !bg.includes(r) && r.pri !== 'Low' && r.pri !== 'VeryLow' && size.has(r.u) && r.sent >= first.sent && r.sent <= first.last);
    const beside = urgent.reduce((a, r) => a + size.get(r.u), 0);
    const took = first.last - first.sent, bound = Math.round((wire + beside) * 8 / KBPS + 4 * RTT + bg.length * RTT);
    const waits = await t.ev(`(Module.fileWaits || []).filter((w) => w[3] >= ${at} && w[3] <= ${at + 5000})`);
    const end = waits.reduce((a, w) => Math.max(a, w[3]), 0);
    const late = end ? Math.round(end + off - first.last) : 0;
    const slow = urgent.filter((r) => r.last - r.sent > size.get(r.u) * 8 / KBPS * 2 + 4 * RTT);
    log(game, from, '->', to, 'its start', (wire / 1e6).toFixed(2), 'MB in', took, 'ms (bound', bound, 'ms),', urgent.length, 'urgent gets beside it',
      urgent.map((r) => r.last - r.sent).join(' '), 'ms; waits', JSON.stringify(waits), 'ending', late, 'ms after its last byte');
    assert.strictEqual(ahead.length && ahead[0][0], to, game + ': ' + to + "'s start is not the first fetched ahead");
    if (man.some((c) => c[0] === 'pack' && c[1] === to))
      assert.ok(bg.some((r) => packRx.test(decodeURIComponent(r.u))), game + ': ' + to + "'s start not by its pack: " + bg.map((r) => r.u).join(' '));
    assert.ok(took <= bound, `${game}: ${to}'s start took ${took} ms, past ${bound} ms`);
    assert.deepStrictEqual(slow.map((r) => r.u + ' ' + (r.last - r.sent)), [], game + ': an urgent get behind the background');
    assert.ok(late <= 150, `${game}: the change waited ${late} ms past the start's last byte`);
    assert.deepStrictEqual(t.errors, [], game + ': no errors');
    return { game, took, bound };
  } finally {
    await t.close();
  }
}
// riu's save with chapters 1 and 2 open, given to the intros (as stalls_e2e's riu-chapter2): the first intro clicked
// through, the second goes to the menu by itself; then the chapter 2 button (BUTTONROZDZIAL2, 160,418 .. 303,572)
async function riuSave(t) {
  const set = (n, v) => `Module.ccall('bloomoo_setvar', null, ['string', 'string'], ['${n}', '${v}'])`;
  await t.ev(`${set('VARROZDZIAL1', '1')}, ${set('VARROZDZIAL2', '1')}, ${set('VARLEVEL2', 'S14_3_PODWORKO')}, 1`);
  if ((await t.ev(scene)) === 'S1_0_INTRO1') await click(t, 400, 300);
}
async function click(t, gx, gy) {
  const [x, y] = await t.ev(`(() => { const p = Module.picture, k = devicePixelRatio, b = Module.canvas.getBoundingClientRect();
    return [b.left + (p[0] + ${gx} * p[2] / 800) / k, b.top + (p[1] + ${gy} * p[3] / 600) / k]; })()`);
  await send('Input.dispatchMouseEvent', { type: 'mouseMoved', x, y }, t.sessionId);
  await sleep(120);
  await send('Input.dispatchMouseEvent', { type: 'mousePressed', x, y, button: 'left', clickCount: 1 }, t.sessionId);
  await sleep(60);
  await send('Input.dispatchMouseEvent', { type: 'mouseReleased', x, y, button: 'left', clickCount: 1 }, t.sessionId);
}

// an urgent get while the background runs: the background is cut, the file first
async function urgentFirst(game, query) {
  const t = await tab();
  try {
    await t.go(query);
    await t.until('Module.gameMs > 1000', 240000, game);
    await t.until('(q => q.running.some((j) => !j.current) && !q.holds)(BloomooBundle.queue)', 240000, game + ': fetching ahead');
    // a file of the index nothing asked for yet (100 to 400 kb, the last such the index lists), on its own
    const pick = await t.ev(`(async () => {
      const idx = await (await fetch('data/${game}/index.txt')).text();
      const rows = idx.split('\\n').map((l) => l.split('\\t')).filter((c) => c.length >= 4 && /^${game}\\//.test(c[1]) && +c[2] > 100000 && +c[2] < 400000);
      // two the cache does not have yet
      const cache = BloomooCacheSize, out = [];
      for (let i = rows.length - 1; i >= 0 && out.length < 2; i--) {
        const u = 'data/' + rows[i][1] + '?h=' + rows[i][3];
        if (!(await cache.match(u))) out.push([u, +rows[i][2]]);
      }
      return out;
    })()`);
    // the same kind of file by a plain get beside the background, for the numbers: what it took before
    const plain = await t.ev(`(async () => {
      const t0 = performance.now(), running = BloomooBundle.queue.running.some((j) => !j.current);
      const b = await BloomooNet.get(${JSON.stringify(pick[1][0])}, { known: true });
      return { ms: Math.round(performance.now() - t0), bytes: b ? b.length : -1, running };
    })()`);
    await t.until('(q => q.running.some((j) => !j.current) && !q.holds)(BloomooBundle.queue)', 240000, game + ': fetching ahead again');
    const cut0 = await t.ev('BloomooBundle.queue.stats.cut');
    const r = await t.ev(`(async () => {
      const q = BloomooBundle.queue, keys = () => q.running.filter((j) => !j.current).map((j) => j.key).join(','), job = keys(), t0 = performance.now();
      const b = await q.urgent(${JSON.stringify(pick[0][0])}, { known: true });
      return { ms: Math.round(performance.now() - t0), bytes: b ? b.length : -1, job, still: keys() === job };
    })()`);
    const cut = (await t.ev('BloomooBundle.queue.stats.cut')) - cut0;
    // what the file alone takes on the line: its bytes at the rate, and a few round trips
    const alone = Math.round(pick[0][1] * 8 / KBPS + 4 * RTT);
    log(game, 'urgent', pick[0][1], 'bytes in', r.ms, 'ms (alone on the line about', alone, 'ms), background cut', cut, 'time(s), the job', r.job,
      r.still ? 'resumed' : 'ended', '; a plain get of', pick[1][1], 'bytes beside the background', plain.ms, 'ms', plain.running ? '' : '(it had ended)');
    assert.strictEqual(r.bytes, pick[0][1], 'the urgent file whole');
    assert.ok(cut >= 1, 'the background was cut');
    assert.ok(r.ms < alone * 2 + 500, `the urgent file not behind the background: ${r.ms} ms, alone ${alone} ms`);
    // and the background goes on after it
    await t.until('BloomooBundle.queue.stats.ahead.length > 0', 240000, game + ': ahead goes on');
    return { game, ms: r.ms, alone, bytes: pick[0][1], plain: plain.ms };
  } finally {
    await t.close();
  }
}

(async () => {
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
  // another server on the port would be measured instead of this dist
  try { await fetch(`http://127.0.0.1:${PORT}/`); throw new Error('port ' + PORT + ' is taken'); } catch (e) { if (/taken/.test(e.message)) throw e; }
  const server = spawn('python3', [path.join(__dirname, '../../tools/serve.py'), String(PORT), DIST], { stdio: ['ignore', 'ignore', 'ignore'] });
  try {
    for (let i = 0; i < 100; i++) {
      try { await fetch(`http://127.0.0.1:${PORT}/`); break; } catch (e) { await sleep(100); }
    }
    log('line', KBPS, 'kbit/s', RTT, 'ms', REF ? 'ref ' + DIST : DIST);
    const cases = [
      // rikn's title cutscene goes on to MENUSLOTY by itself: the menu's start files come beside CUTSCENKI's
      // own later files (every cutscene, 61 MB), before those are through
      ['rikn', () => change('rikn', '?nosw&game=rikn', 'CUTSCENKI', 'MENUSLOTY', 0, true)],
      ['rikn', () => change('rikn', '?nosw&game=rikn&scene=MENUSLOTY', 'MENUSLOTY', 'ZAJEZDNIA', 'reload')],
      ['riwc', () => change('riwc', '?nosw&game=riwc', 'CS_INTRO0', 'CS_INTRO1', 0)],
      // a cutscene that goes on by itself into one of the arcade games
      ['riwc', () => change('riwc', '?nosw&game=riwc&scene=CS_PREKOPIEC', 'CS_PREKOPIEC', 'KONTROLA', 0)],
      ['rikn', () => REF ? null : urgentFirst('rikn', '?nosw&game=rikn&scene=DZUNGLA')],
      ['riwc', () => REF ? null : urgentFirst('riwc', '?nosw&game=riwc')],
      ['ric', () => REF ? null : sureCase('ric', '?nosw&game=ric', 'START', 'INTRO_1')],
      // piraci's help button (b_help.ann, 772,26 23 x 23)
      ['rikwa', () => clickCase('rikwa', '?nosw&game=rikwa&scene=PIRACI', [783, 37], 'help click')],
      // a menu's jump into a scene the background has not reached (riu's chapter 2, 3.5 MB of start files)
      ['riu', () => jumpCase('riu', 'MENUGLOWNE', 'S14_3_PODWORKO')],
      // the chapter's button clicked half a second after the menu came (the click's goto held for the start too)
      ['riu', () => jumpCase('riu', 'MENUGLOWNE', 'S14_3_PODWORKO', { query: '?nosw&game=riu', before: riuSave, look: 500, go: (t) => click(t, 231, 495) })],
    ];
    for (const [g, c] of cases) if (!ONLY || ONLY === g) await c();
    log('ok');
    server.kill();
    process.exit(0);
  } catch (e) {
    console.error(e);
    server.kill();
    process.exit(1);
  }
})();
