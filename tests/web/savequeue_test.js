// web/savequeue.js with a fake FS (idbfs's rule: a file is stored when its time differs from the
// stored one, with what it holds when the push reads it), fake timers and a fake clock
'use strict';
if (process.argv.includes('--help') || process.argv.includes('-h')) {
  console.log('usage: node tests/web/savequeue_test.js\n\nweb/savequeue.js with a fake FS, timers and clock. no flags, no environment variables.');
  process.exit(0);
}
const assert = require('assert');
const path = require('path');
const Q = require(path.join(__dirname, '../../web/savequeue.js'));

function world(opts = {}) {
  let clock = 1000;
  const timers = [];
  const files = new Map();   // path -> { data, mtime }
  const stored = new Map();  // path -> { data, mtime }
  const pushes = [];         // the pushes still running: their callbacks
  let running = 0, most = 0, fails = opts.fails || 0, calls = 0;
  const warnings = [];
  const FS = {
    syncfs(populate, cb) {
      assert.strictEqual(populate, false);
      calls++;
      running++;
      most = Math.max(most, running);
      // idbfs reads the files when the push runs, the store ends later
      const snap = [];
      for (const [p, f] of files) {
        const s = stored.get(p);
        if (!s || s.mtime !== f.mtime) snap.push([p, { data: f.data, mtime: f.mtime }]);
      }
      pushes.push(() => {
        running--;
        if (fails > 0) { fails--; return cb(new Error('quota')); }
        for (const [p, e] of snap) stored.set(p, e);
        cb(null);
      });
    },
    utime(p, a, m) { files.get(p).mtime = m; },
  };
  const Module = {};
  const q = Q.create({
    Module, FS: () => FS,
    setTimeout: (f, ms) => { const t = { f, at: clock + ms }; timers.push(t); return t; },
    clearTimeout: (t) => { const i = timers.indexOf(t); if (i >= 0) timers.splice(i, 1); },
    now: () => clock,
    console: { warn: (...a) => warnings.push(a.join(' ')) },
  });
  const w = {
    Module, q, files, stored, warnings, timers,
    get calls() { return calls; }, get most() { return most; }, get running() { return pushes.length; },
    write(p, data) { files.set(p, { data, mtime: clock }); q.touch(p); q.store(false); },
    end() { pushes.shift()(); },
    tick(ms) {
      clock += ms;
      for (;;) {
        timers.sort((a, b) => a.at - b.at);
        if (!timers.length || timers[0].at > clock) break;
        timers.shift().f();
      }
    },
  };
  return w;
}

// asking never waits: store and touch return before the push's store ends, the push runs on
{
  const w = world();
  const t0 = process.hrtime.bigint();
  w.write('/save-rikn/common/save/slot0.dta', 'a');
  const ms = Number(process.hrtime.bigint() - t0) / 1e6;
  assert.ok(ms < 5, 'the write returned in ' + ms + ' ms');
  assert.strictEqual(w.running, 1);
  assert.strictEqual(w.Module.savePushing, 1);
  assert.strictEqual(w.stored.size, 0);
  w.end();
  assert.strictEqual(w.stored.get('/save-rikn/common/save/slot0.dta').data, 'a');
  assert.strictEqual(w.Module.savePushing, 0);
}

// one push at a time, in order; writes during a push ask for one more, which stores the newest
{
  const w = world();
  w.write('/s/a', '1');
  w.write('/s/a', '2');
  w.write('/s/b', 'x');
  assert.strictEqual(w.calls, 1);
  assert.strictEqual(w.Module.savePending, 1);
  w.end();
  assert.strictEqual(w.calls, 2);
  assert.strictEqual(w.most, 1);
  w.end();
  assert.strictEqual(w.stored.get('/s/a').data, '2');
  assert.strictEqual(w.stored.get('/s/b').data, 'x');
  assert.strictEqual(w.Module.savePushing, 0);
  assert.strictEqual(w.Module.savePending, 0);
}

// a write in the millisecond the push read the file: without touch the time is the same and
// idbfs would keep the older file; touch gives it the next millisecond
{
  const w = world();
  w.write('/s/a', '1');
  w.end();
  const t = w.stored.get('/s/a').mtime;
  w.write('/s/a', '2');  // the clock did not move
  assert.ok(w.files.get('/s/a').mtime > t);
  w.end();
  assert.strictEqual(w.stored.get('/s/a').data, '2');
}

// a failed push is tried again after 0.25, 0.5, 1, 2, 4 s, the newest content pending meanwhile;
// after the last try a warning, and the next ask tries again
{
  const w = world({ fails: 6 });
  w.write('/s/a', '1');
  w.end();
  assert.strictEqual(w.Module.savePushing, 1);
  assert.strictEqual(w.Module.savePending, 1);
  w.files.set('/s/a', { data: '2', mtime: 5 });
  for (const d of Q.DELAYS) {
    w.tick(d - 1);
    assert.strictEqual(w.running, 0, 'not before ' + d + ' ms');
    w.tick(1);
    assert.strictEqual(w.running, 1);
    w.end();
  }
  assert.strictEqual(w.warnings.length, 1);
  assert.ok(/save store failed/.test(w.warnings[0]));
  assert.strictEqual(w.Module.savePushing, 0);
  assert.strictEqual(w.Module.savePending, 1);
  assert.strictEqual(w.stored.size, 0);
  w.q.store(false);
  w.end();
  assert.strictEqual(w.stored.get('/s/a').data, '2');
  assert.strictEqual(w.Module.savePending, 0);
}

// a hidden page or pagehide does not wait out a retry's delay
{
  const w = world({ fails: 1 });
  w.write('/s/a', '1');
  w.end();
  assert.strictEqual(w.timers.length, 1);
  w.q.store(true);
  assert.strictEqual(w.timers.length, 0);
  assert.strictEqual(w.running, 1);
  w.end();
  assert.strictEqual(w.stored.get('/s/a').data, '1');
  assert.strictEqual(w.Module.savePushing, 0);
  // and while a push runs it only asks for one more
  w.write('/s/a', '2');
  w.q.store(true);
  assert.strictEqual(w.running, 1);
  w.end();
  w.end();
  assert.strictEqual(w.stored.get('/s/a').data, '2');
}

console.log('savequeue: ok');
