// web/net.js against a stub server that fails every way a phone's line does: a dropped connection,
// 429 with a Retry-After, 503, 500, a body cut under its Content-Length, a short body that says it
// is whole, a false 404, a line that stops moving. each download must come back whole, only ever
// whole, and a 404 of a file nobody named at once.
// node tests/web/net_test.js
'use strict';
if (process.argv.includes('--help') || process.argv.includes('-h')) {
  console.log(`usage: node tests/web/net_test.js
web/net.js's downloads against a stub server that misbehaves. ctest runs it as web_net.

  -h, --help  this text

example:
  node tests/web/net_test.js`);
  process.exit(0);
}
const assert = require('assert');
const http = require('http');
const path = require('path');
const Net = require(path.join(__dirname, '../../web/net.js'));
Net.first = 5;
Net.most = 40;
Net.stall = 300;

const body = Buffer.alloc(200000);
for (let i = 0; i < body.length; i++) body[i] = (i * 7 + (i >> 8)) & 255;
// per url, what each try gets: the plan's steps in order, then the whole file
let plans = {}, hits = {};
const srv = http.createServer((req, res) => {
  const u = new URL(req.url, 'http://x');
  const k = u.pathname;
  const n = hits[k] = (hits[k] || 0) + 1;
  const step = (plans[k] || [])[n - 1] || 'ok';
  if (step === 'drop') return req.socket.destroy();
  if (step === '429') { res.writeHead(429, { 'Retry-After': '0' }); return res.end(); }
  if (step === '503') { res.writeHead(503, { 'Retry-After': '0' }); return res.end(); }
  if (step === '500') { res.writeHead(500); return res.end('busy'); }
  if (step === '404' || k === '/gone') { res.writeHead(404); return res.end('no'); }
  if (step === 'cut') {
    res.writeHead(200, { 'Content-Length': body.length });
    res.write(body.subarray(0, 70000));
    return setTimeout(() => res.destroy(), 10);
  }
  // a whole answer of the wrong size: only the index's size can tell
  if (step === 'short') { res.writeHead(200, { 'Content-Length': 70000 }); return res.end(body.subarray(0, 70000)); }
  if (step === 'stall') { res.writeHead(200, { 'Content-Length': body.length }); res.write(body.subarray(0, 1000)); return; }
  res.writeHead(200, { 'Content-Length': body.length });
  res.end(body);
});

srv.listen(0, '127.0.0.1', async () => {
  const at = 'http://127.0.0.1:' + srv.address().port;
  let faults = 0;
  try {
    const all = ['drop', '429', '503', '500', 'cut', 'short', '404', 'stall'];
    // every fault once, in every order's first place
    for (let i = 0; i < all.length; i++) {
      const plan = all.slice(i).concat(all.slice(0, i));
      plans = { ['/f' + i]: plan };
      hits = {};
      const seen = [];
      const b = await Net.get(at + '/f' + i, { known: true, size: body.length, progress: (n) => seen.push(n) });
      assert.ok(Buffer.from(b).equals(body), plan.join(' ') + ': whole');
      assert.strictEqual(hits['/f' + i], plan.length + 1, plan.join(' ') + ': a try for each fault, then one that came');
      faults += plan.length;
    }
    assert.strictEqual(Net.down(), 0, 'no note once it came');
    // the note: after six failures in a row, gone when it comes
    plans = { '/note': ['500', '500', '500', '500', '500', '500', '500', '500'] };
    hits = {};
    let shown = false;
    const watch = setInterval(() => { if (Net.down()) shown = true; }, 2);
    await Net.get(at + '/note', { known: true });
    clearInterval(watch);
    faults += 8;
    assert.ok(shown, 'the note showed');
    assert.strictEqual(Net.down(), 0, 'and went');
    // a file nobody named: a 404 is missing, at once
    hits = {};
    assert.strictEqual(await Net.get(at + '/gone'), null);
    assert.strictEqual(hits['/gone'], 1, 'one try');
    // one the build lists is there: its 404 is tried again
    Net.listed = ['data/x/index.txt'];
    plans = { '/data/x/index.txt': ['404', '404'] };
    hits = {};
    assert.ok(Buffer.from(await Net.get(at + '/data/x/index.txt')).equals(body));
    assert.strictEqual(hits['/data/x/index.txt'], 3);
    faults += 2;
    // a short body is never taken without a size to tell, if the Content-Length tells
    plans = { '/cut': ['cut', 'cut', 'cut'] };
    hits = {};
    assert.ok(Buffer.from(await Net.get(at + '/cut')).equals(body), 'cut under its length');
    faults += 3;
    // a page that moved on: no more tries
    plans = { '/left': ['500', '500', '500', '500'] };
    hits = {};
    let alive = true;
    const p = Net.get(at + '/left', { known: true, live: () => alive });
    setTimeout(() => { alive = false; }, 15);
    const r = await Promise.race([p, new Promise((res) => setTimeout(res, 400, 'stopped'))]);
    assert.strictEqual(r, 'stopped');
    const n = hits['/left'];
    await new Promise((res) => setTimeout(res, 200));
    assert.strictEqual(hits['/left'], n, 'no try after the page moved on');
    // the pause: doubling, capped, honouring Retry-After
    Net.first = 250;
    Net.most = 8000;
    for (let i = 0; i < 12; i++) {
      const d = Net.pause(i);
      const top = Math.min(8000, 250 * 2 ** i);
      assert.ok(d >= top / 2 && d <= top, 'pause ' + i + ': ' + d);
    }
    assert.ok(Net.pause(0, 5000) >= 5000, 'a Retry-After is waited out');
    console.log('net: ok, ' + faults + ' faults survived');
    srv.close();
    process.exit(0);
  } catch (e) {
    console.error(e);
    process.exit(1);
  }
});
