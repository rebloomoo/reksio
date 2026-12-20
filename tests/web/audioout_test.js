// the worklet's own mixing (web/audioout.js) against the mixer's (audio/mixer.cpp), sample by sample.
// usage: node tests/web/audioout_test.js DUMP_DIR, the dir from BLOOMOO_MIX_DUMP=DIR bloomoo_tests --source-file='*/test_audio.cpp'
'use strict';
const fs = require('fs'), path = require('path'), assert = require('assert');
if (process.argv.includes('--help') || process.argv.includes('-h') || !process.argv[2]) {
  console.log('usage: node tests/web/audioout_test.js DUMP_DIR\nthe worklet\'s mixing (web/audioout.js) against the mixer\'s, sample by sample. DUMP_DIR: from\nBLOOMOO_MIX_DUMP=DUMP_DIR bloomoo_tests --source-file=\'*/test_audio.cpp\'');
  process.exit(0);
}
const dir = process.argv[2];
let Cls = null;
global.AudioWorkletProcessor = class { constructor() { this.port = { postMessage() {}, onmessage: null }; } };
global.registerProcessor = (n, c) => { Cls = c; };
global.sampleRate = 44100;
global.currentFrame = 0;
global.Module = {};
global.URL = { createObjectURL: () => '' };
global.Blob = class {};
const src = fs.readFileSync(path.join(__dirname, '../../web/audioout.js'), 'utf8');
// the worklet's code is the function handed to the blob: run it here
const m = /var code = (function \(\) \{[\s\S]*?\n  \});\n  var node/.exec(src);
assert.ok(m, 'the worklet code');
eval('(' + m[1] + ')()');
const raw = (f) => { const b = fs.readFileSync(path.join(dir, f)); return new Int16Array(b.buffer, b.byteOffset, b.length / 2); };
for (const speed of [1, 3]) {
  const w = new Cls();
  const p1 = raw('pcm1.raw'), p2 = raw('pcm2.raw');
  w.port.onmessage({ data: { pcm: 1, ch: 2, total: p1.length / 2, from: 0, d: p1 } });
  w.port.onmessage({ data: { pcm: 2, ch: 1, total: p2.length, from: 0, d: p2 } });
  const lines = fs.readFileSync(path.join(dir, 'mix' + speed + '.txt'), 'utf8').trim().split('\n');
  const [phase, sp, gain] = lines[0].split(' ').map(Number);
  const v = [];
  for (const l of lines.slice(1)) v.push(...l.split(' ').map(Number));
  w.port.onmessage({ data: { state: 1, at: 0, phase, speed: sp, gain, silent: 0, v: Float64Array.from(v) } });
  w.take(0);
  const out = new Int16Array(40000 * 2);
  w.mix(out, 40000);
  const want = raw('mix' + speed + '.pcm');
  let diff = 0, first = -1;
  for (let i = 0; i < want.length; i++) if (out[i] !== want[i]) { diff++; if (first < 0) first = i; }
  console.log('speed ' + speed + ': ' + diff + ' of ' + want.length + ' samples differ' + (first >= 0 ? ', first at ' + first + ' (' + out[first] + ' vs ' + want[first] + ')' : ''));
  assert.strictEqual(diff, 0, 'the same samples at speed ' + speed);
}
// a state that comes late, after frames already mixed: moved on, the rest the same as the mixer's from there
{
  const w = new Cls();
  const p1 = raw('pcm1.raw'), p2 = raw('pcm2.raw');
  w.port.onmessage({ data: { pcm: 1, ch: 2, total: p1.length / 2, from: 0, d: p1 } });
  w.port.onmessage({ data: { pcm: 2, ch: 1, total: p2.length, from: 0, d: p2 } });
  const lines = fs.readFileSync(path.join(dir, 'mix1.txt'), 'utf8').trim().split('\n');
  const [phase, sp, gain] = lines[0].split(' ').map(Number);
  const v = [];
  for (const l of lines.slice(1)) v.push(...l.split(' ').map(Number));
  w.port.onmessage({ data: { state: 1, at: 0, phase, speed: sp, gain, silent: 0, v: Float64Array.from(v) } });
  w.take(5000);
  const out = new Int16Array(35000 * 2);
  w.mix(out, 35000);
  const want = raw('mix1.pcm').subarray(5000 * 2);
  let diff = 0;
  for (let i = 0; i < out.length; i++) if (out[i] !== want[i]) diff++;
  console.log('late by 5000 frames: ' + diff + ' samples differ');
  assert.strictEqual(diff, 0, 'a late state goes on from where it would be');
}
// a state meant for far after what the worklet mixes next (the page's clock ahead of the audio thread's): taken
// at once, its sound heard from the next frame mixed and not seconds later; one a few frames ahead waits for its frame
{
  const w = new Cls();
  const p1 = raw('pcm1.raw'), p2 = raw('pcm2.raw');
  w.port.onmessage({ data: { pcm: 1, ch: 2, total: p1.length / 2, from: 0, d: p1 } });
  w.port.onmessage({ data: { pcm: 2, ch: 1, total: p2.length, from: 0, d: p2 } });
  const lines = fs.readFileSync(path.join(dir, 'mix1.txt'), 'utf8').trim().split('\n');
  const [phase, sp, gain] = lines[0].split(' ').map(Number);
  const v = [];
  for (const l of lines.slice(1)) v.push(...l.split(' ').map(Number));
  w.at = 1000;
  w.port.onmessage({ data: { state: 1, at: 1000 + 44100 * 3, phase, speed: sp, gain, silent: 0, v: Float64Array.from(v) } });
  assert.strictEqual(w.queue[0].at, 1000, 'three seconds early: taken at the next frame');
  assert.strictEqual(w.early, 1);
  w.port.onmessage({ data: { state: 1, at: 1000 + 256, phase, speed: sp, gain, silent: 0, v: Float64Array.from(v) } });
  assert.strictEqual(w.queue[1].at, 1256, 'the usual lead waits for its frame');
  w.need(1000 + 4000);
  const want = raw('mix1.pcm');
  let diff = 0;
  for (let i = 0; i < 256 * 2; i++) if (w.buf[i] * 32768 !== want[i]) diff++;
  console.log('early by 3 s: ' + diff + ' samples differ from the start');
  assert.strictEqual(diff, 0, 'heard from the next frame');
}
// the engine's clock against the worklet's: behind, ahead, jittering, and a load where no state comes for
// seconds and the next one is far behind. a sound whose every frame is its own number: what comes out only
// ever goes up, nothing is heard twice
for (const [name, skew] of [['behind', (t) => -3000], ['ahead', (t) => 1500], ['jitter', (t) => Math.round(Math.sin(t / 997) * 2500)],
                            ['load', (t) => (t > 60000 && t < 150000 ? -(t - 60000) : 0)]]) {
  const w = new Cls();
  const n = 30000, d = new Int16Array(n);
  for (let i = 0; i < n; i++) d[i] = i + 1;
  w.port.onmessage({ data: { pcm: 1, ch: 1, total: n, from: 0, d } });
  const out = [];
  let frame = 0, sent = 0;
  const step = 0.5;  // 22.05 khz: 60000 frames of output
  while (frame < 120000) {
    // the engine's state every 735 frames (a 60 hz pass), its place at its own clock, not during a load
    if (frame >= sent && !(name === 'load' && frame > 60000 && frame < 150000 && frame % 735 !== 0)) {
      const t = frame + skew(frame), pos = Math.max(0, t) * step;
      if (!(name === 'load' && frame > 60000 && frame < 90000))
        w.port.onmessage({ data: { state: 1, at: frame + 256, phase: 0, speed: 1, gain: 1, silent: 0, stride: 10, v: Float64Array.from([1, pos, step, 1, 1, 0, 0, -1, 7, 0]) } });
      sent = frame + 735;
    }
    w.need(frame + 128);
    for (let i = 0; i < 128; i++) out.push(Math.round(w.buf[(frame - w.bufAt + i) * 2] * 32768));
    w.buf.copyWithin(0, 128 * 2, w.bufN * 2); w.bufN -= 128; w.bufAt += 128;
    frame += 128;
  }
  let replays = 0, last = 0;
  for (const x of out) { if (x && x <= last - 1) replays++; if (x) last = Math.max(last, x); }
  console.log('clock ' + name + ': ' + replays + ' frames heard again, back ' + (w.back || 0) + ', late ' + (w.late || 0));
  assert.strictEqual(replays, 0, 'nothing heard twice with the clock ' + name);
}
// a clear (a loaded state, a new instance, the way back from the background) drops the sounds too: the engine sends
// them all again, and an id it gives another sound since is that sound, from its own first frame, never the rest of
// the old one's samples (a state loaded after the music changed: the saved music's id was the new music's)
{
  const w = new Cls();
  const n = 4000, a = new Int16Array(n), b = new Int16Array(n / 2);
  a.fill(1000);
  b.fill(-2000);
  w.port.onmessage({ data: { pcm: 3, ch: 1, total: n, from: 0, d: a } });
  w.port.onmessage({ data: { state: 1, at: 0, phase: 0, speed: 1, gain: 1, silent: 0, stride: 10, v: Float64Array.from([3, 0, 1, 1, 1, 1, 0, -1, 5, 1]) } });
  w.take(0);
  w.mix(new Int16Array(100 * 2), 100);
  w.port.onmessage({ data: { clear: 1 } });
  assert.deepStrictEqual(Object.keys(w.pcm), [], 'the sounds dropped');
  assert.strictEqual(w.voices.length, 0, 'the voices dropped');
  // the same id and length, half of it sent so far: the rest is not the old sound's
  w.port.onmessage({ data: { pcm: 3, ch: 1, total: n, from: 0, d: b } });
  assert.strictEqual(w.pcm[3].ready, n / 2, 'only what came after the clear is ready');
  w.port.onmessage({ data: { state: 1, at: 0, phase: 0, speed: 1, gain: 1, silent: 0, stride: 10, v: Float64Array.from([3, 0, 1, 1, 1, 0, 0, -1, 5, 1]) } });
  w.take(0);
  const out = new Int16Array(n * 2);
  w.mix(out, n);
  let old = 0;
  for (const x of out) if (x > 0) old++;
  console.log('after a clear: ' + old + ' samples of the old sound');
  assert.strictEqual(old, 0, 'nothing of the sound before the clear');
}
console.log('ok');
