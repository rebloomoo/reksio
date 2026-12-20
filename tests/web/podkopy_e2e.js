// riu's PODKOPY (S44_511_PODKOP) reset in webkit with an iphone's stack: the restart button (BUT_PAUSE) sets
// B_PODKOP_AR and goes to the scene again, whose BEHINIT lays the board out with BEH_LEVEL_FIELDS_RESTART_LOOP, a
// RUNC of itself as its last line, once per cell (220, one inside the other as in the dll). an iphone stopped
// there with "RangeError: Maximum call stack size exceeded"; the tail hop (objects/behaviour_riu_risp.cpp) keeps it
// to a few behaviours. with half an iphone's stack a build without it stops at the 84th cell of the first entry,
// the game's clock still from then on. the page must say nothing, its clock must go on after each entry and the
// board must be as the first entry left it. not in ctest: it needs playwright's webkit and a dist with riu
'use strict';
const HELP = `usage: node tests/web/podkopy_e2e.js [DIST] [PORT]
the scene entered from the url, the board's counters read, the restart button clicked, the scene's second entry
checked against the first, in playwright's webkit. defaults: build/web/dist, 8973.

environment:
  PLAYWRIGHT_CORE    the playwright-core package to require (default: require('playwright-core'))
  E2E_WEBKIT         webkit's pw_run.sh (default: the newest ms-playwright/webkit-* in the user's cache)
  E2E_STACK          the page's stack in bytes, JSC's maxPerThreadStackUsage (default 524288, half an iphone's
                     main thread; 0 leaves webkit's own)
  E2E_HOP            ?hop=N on a --debug dist (BLOOMOO_HOP: -1 nests as the desktop does, what it costs without)

example:
  node tests/web/podkopy_e2e.js build/web/dist 8973`;
if (process.argv.includes('--help') || process.argv.includes('-h')) { console.log(HELP); process.exit(0); }
const assert = require('assert');
const fs = require('fs');
const os = require('os');
const path = require('path');
const { spawn } = require('child_process');

const DIST = path.resolve(process.argv[2] || path.join(__dirname, '../../build/web/dist'));
const PORT = +(process.argv[3] || 8973);
const STACK = process.env.E2E_STACK === undefined ? 524288 : +process.env.E2E_STACK;
const sleep = (ms) => new Promise((r) => setTimeout(r, ms));
const log = (...a) => console.log('[podkopy]', ...a);

function webkitPath() {
  if (process.env.E2E_WEBKIT) return process.env.E2E_WEBKIT;
  const cache = path.join(os.homedir(), 'Library/Caches/ms-playwright');
  const all = fs.existsSync(cache) ? fs.readdirSync(cache).filter((d) => /^webkit-\d+$/.test(d)) : [];
  all.sort((a, b) => +b.split('-')[1] - +a.split('-')[1]);
  return all.length ? path.join(cache, all[0], 'pw_run.sh') : undefined;
}

// the board's counters BEH_LEVEL_FIELDS_RESTART and its loop leave, and the mole's cell (I_ITERATOR and I_BOUND
// are the dynamites' timer's too)
const VARS = ['I_LEVEL_FIELDS_NO', 'I_CLONES_CNT_DYNAMITE', 'I_CLONES_CNT_STONE',
  'I_CLONES_CNT_WALL_WEAK', 'I_CLONES_CNT_ENEMY', 'I_MOLE_FIELD_CURR', 'I_MOLE_DYNAMITES_NO'];

(async () => {
  if (!fs.existsSync(path.join(DIST, 'data/riu'))) { log('no riu in', DIST, '- skipped'); process.exit(77); }
  const { webkit } = require(process.env.PLAYWRIGHT_CORE || 'playwright-core');
  const server = spawn('python3', [path.join(__dirname, '../../tools/serve.py'), String(PORT), DIST], { stdio: 'ignore' });
  const env = { ...process.env };
  // webkit's web content is an xpc service: what it gets of the environment goes with the __XPC_ prefix
  if (STACK > 0) env.__XPC_JSC_maxPerThreadStackUsage = String(STACK);
  const browser = await webkit.launch({ executablePath: webkitPath(), env });
  let failed = false;
  try {
    await sleep(500);
    const page = await browser.newPage({ viewport: { width: 800, height: 600 } });
    const said = [];
    page.on('console', (m) => { const t = m.text(); if (/rejection|error|RangeError|abort/i.test(t)) said.push(t); });
    page.on('pageerror', (e) => said.push('pageerror: ' + e.message));
    const depth = await page.evaluate(() => { let n = 0; try { (function f() { n++; f(); })(); } catch (x) {} return n; });
    log('js recursion depth on this stack', depth);
    const hop = process.env.E2E_HOP !== undefined ? '&hop=' + process.env.E2E_HOP : '';
    await page.goto(`http://127.0.0.1:${PORT}/?nosw&game=riu&scene=S44_511_PODKOP${hop}`);
    const until = async (fn, arg, ms, what) => {
      const t0 = Date.now();
      for (;;) {
        if (said.length) throw new Error(what + ': the page said ' + said.join(' | ').slice(0, 2000));
        if (await page.evaluate(fn, arg).catch(() => false)) return;
        if (Date.now() - t0 > ms) throw new Error('timed out: ' + what);
        await sleep(200);
      }
    };
    // the game's clock goes on: a stack that ran out leaves it where it was
    const alive = async (what) => {
      const t = await page.evaluate(() => Module.gameMs);
      await until((t0) => Module.gameMs > t0 + 2000, t, 30000, what + ': the game goes on');
    };
    const vars = () => page.evaluate((names) => {
      const o = {};
      for (const n of names) o[n] = Module.ccall('bloomoo_var_int', 'number', ['string'], [n]);
      o.AR = Module.ccall('bloomoo_var_int', 'number', ['string'], ['B_PODKOP_AR']);
      return o;
    }, VARS);
    await until(() => typeof Module !== 'undefined' && Module.ccall && Module.ccall('bloomoo_scene', 'string', [], []) === 'S44_511_PODKOP' &&
      Module.ccall('bloomoo_var_int', 'number', ['string'], ['I_LEVEL_FIELDS_NO']) === 220, null, 120000, 'the first entry');
    await alive('the first entry');
    const first = await vars();
    log('first entry', JSON.stringify(first));
    // the restart button's picture (BRESTART.IMG) is at 670,537, 64 x 63
    const at = await page.evaluate(() => { const c = Module.canvas, p = Module.picture, b = c.getBoundingClientRect(), sx = b.width / p[4], sy = b.height / p[5];
      return [b.left + (p[0] + 702 * p[2] / 800) * sx, b.top + (p[1] + 568 * p[3] / 600) * sy]; });
    await page.mouse.move(at[0], at[1]);
    await sleep(300);
    await page.mouse.down();
    await sleep(150);
    await page.mouse.up();
    // B_PODKOP_AR is a global (the scene's GOTO keeps it): TRUE once BUT_PAUSE's ONRELEASED ran
    await until(() => Module.ccall('bloomoo_var_int', 'number', ['string'], ['B_PODKOP_AR']) === 1 &&
      Module.ccall('bloomoo_scene', 'string', [], []) === 'S44_511_PODKOP' &&
      Module.ccall('bloomoo_var_int', 'number', ['string'], ['I_LEVEL_FIELDS_NO']) === 220, null, 60000, 'the reset');
    await alive('the reset');
    assert.deepStrictEqual(said, [], 'nothing said on the page');
    const again = await vars();
    log('after the reset', JSON.stringify(again));
    for (const n of VARS) assert.strictEqual(again[n], first[n], n + ' as the first entry left it');
    log('ok');
  } catch (e) {
    failed = true;
    console.error('[podkopy] FAILED', e.message);
  } finally {
    await browser.close();
    server.kill();
  }
  process.exit(failed ? 1 : 0);
})();
