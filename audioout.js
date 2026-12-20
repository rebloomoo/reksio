// the sound out: an audio worklet that mixes on its own, off the page's thread, so a busy page (a load) goes on
// sounding as the original's directsound does. the engine (app_main.cpp's webAudio) sends the decoded sound as it
// comes and the voices as they are, to take over at a frame number on the context's 44.1 khz clock; the mixing is
// the mixer's own (audio/mixer.cpp's mixVoices), float by float, so the samples are the same
(function () {
  'use strict';
  var RATE = 44100;
  var code = function () {
    var GRAIN = 2048, FADE = 128, f32 = Math.fround;
    // the engine sends a state 256 frames ahead (app_main.cpp's webAudio); more than this is a clock gone wrong
    var AHEAD_MAX = 1024;
    class Out extends AudioWorkletProcessor {
      constructor() {
        super();
        this.pcm = {};
        this.voices = [];
        this.phase = 0; this.speed = 1; this.gain = 1; this.silent = true;
        this.queue = [];
        this.ended = new Set();     // voices that came to their end here, by the engine's id
        this.at = -1;            // the next 44.1 khz frame to mix
        this.buf = new Float32Array(0); this.bufAt = 0; this.bufN = 0;  // mixed 44.1 khz frames from bufAt
        this.stat = null;
        this.watch = false;   // each voice's start, end and drop told to the page (for the checks)
        this.port.onmessage = (e) => {
          const m = e.data;
          if (m.watch) { this.watch = true; return; }
          if (m.clear) {
            // the sounds go too: the engine sends them all again under ids it may have given others since
            // (a loaded state's, a new instance's)
            for (const v of this.voices) this.tell('clear', v);
            this.voices = []; this.queue = []; this.ended.clear(); this.silent = true; this.at = -1; this.pcm = {};
            return;
          }
          if (m.pcm) {
            let p = this.pcm[m.pcm];
            if (!p || p.total !== m.total) p = this.pcm[m.pcm] = { ch: m.ch, total: m.total, data: new Int16Array(m.total * m.ch), ready: 0 };
            p.data.set(m.d, m.from * m.ch);
            p.ready = Math.max(p.ready, m.from + m.d.length / m.ch);
            return;
          }
          if (m.drop) { delete this.pcm[m.drop]; return; }
          if (m.state) {
            // a state meant for well after what this one mixes next (the page's clock ahead of the audio thread's,
            // as when ios restarts its output): taken now, so a sound the game starts is never heard late
            if (this.at >= 0 && m.at > this.at + AHEAD_MAX) {
              m.at = this.at;
              this.early = (this.early || 0) + 1;
              for (const q of this.queue) if (q.at > m.at) q.at = m.at;
            }
            this.queue.push(m);
            return;
          }
        };
      }
      tell(what, v) {
        if (this.watch && v.vid !== undefined) this.port.postMessage({ ev: what, vid: v.vid, pos: Math.round(v.pos), at: this.at });
      }
      take(frame) {
        while (this.queue.length && this.queue[0].at <= frame) {
          const m = this.queue.shift(), d = m.v, k = m.stride || 8, vs = [];
          for (let i = 0; i < d.length; i += k)
            vs.push({ pcm: d[i], pos: d[i + 1], step: d[i + 2], gl: d[i + 3], gr: d[i + 4], loop: !!d[i + 5], paused: !!d[i + 6], grainPos: d[i + 7],
                      vid: k > 8 ? d[i + 8] : undefined, own: k > 9 && !!d[i + 9] });
          this.phase = m.phase; this.speed = m.speed; this.gain = m.gain; this.silent = !!m.silent;
          // a voice already playing here keeps its place when the state's is behind it: the engine's places lag what
          // was heard after a load (its passes stopped, this did not), and going back would play that part again. a
          // music file keeps its own place for good, one that ended here stays ended
          const late = Math.max(0, frame - m.at), had = new Map(), ids = new Set(), keep = [], fresh = [];
          for (const v of this.voices) if (v.vid !== undefined) had.set(v.vid, v);
          for (const v of vs) {
            if (v.vid === undefined) { fresh.push(v); continue; }
            ids.add(v.vid);
            if (this.ended.has(v.vid)) continue;
            const o = had.get(v.vid);
            if (!o || o.pcm !== v.pcm) { fresh.push(v); continue; }
            let ahead = v.pos + (v.paused ? 0 : late * v.step * this.speed) - o.pos;
            const p = this.pcm[v.pcm], n = p ? p.total : 0;
            if (v.loop && n) { ahead %= n; if (ahead > n / 2) ahead -= n; else if (ahead < -n / 2) ahead += n; }
            if (!v.own && ahead > 64) { fresh.push(v); continue; }
            if (ahead < -64) this.back = (this.back || 0) + 1;
            o.step = v.step; o.gl = v.gl; o.gr = v.gr; o.loop = v.loop; o.paused = v.paused;
            keep.push(o);
          }
          for (const id of this.ended) if (!ids.has(id)) this.ended.delete(id);
          // a state meant for a frame already mixed (the page's clock behind this one's, as on ios): its new voices
          // are moved on by what was mixed since, never back, so nothing is heard twice
          if (late && fresh.length) {
            const was = this.voices, silent = this.silent;
            this.voices = fresh; this.silent = false;
            this.mix(new Int16Array(late * 2), late);
            fresh.length = 0;
            for (const v of this.voices) fresh.push(v);
            this.voices = was; this.silent = silent;
            this.late = (this.late || 0) + 1;
          }
          if (this.watch) {
            for (const v of this.voices) if (keep.indexOf(v) < 0) this.tell('drop', v);
            for (const v of fresh) this.tell('start', v);
          }
          this.voices = keep.concat(fresh);
        }
      }
      // mixVoices, the same steps in float32 (fround after each float operation, doubles where the mixer has them)
      mix(out, frames) {
        if (this.silent) { out.fill(0, 0, frames * 2); return; }
        const acc = new Float32Array(frames * 2), speed = this.speed, grains = speed > 1, start = this.phase;
        const keep = [];
        for (const v of this.voices) {
          const p = this.pcm[v.pcm];
          if (!p) { keep.push(v); continue; }
          const n = p.total, ready = p.ready;
          let done = false;
          if (!v.paused) {
            let phase = start;
            for (let f = 0; f < frames; f++) {
              let env = 1;
              if (grains) {
                if (phase === 0 || v.grainPos < 0) v.grainPos = v.pos;
                env = Math.min(1, f32(Math.min(phase, GRAIN - 1 - phase) / FADE));
                if (++phase === GRAIN) phase = 0;
              }
              let i = Math.floor(v.pos);
              if (i >= n) {
                if (!v.loop) { done = true; break; }
                v.pos -= n;
                i = Math.floor(v.pos);
                if (i >= n) i = 0;
              }
              if (grains) {
                i = Math.floor(v.grainPos);
                if (i >= n) {
                  if (v.loop) { v.grainPos -= n; i = Math.floor(v.grainPos); if (i >= n) i = 0; }
                  else { env = 0; i = 0; }
                }
                v.grainPos += v.step;
              }
              let l, r;
              if (i >= ready) l = r = 0;
              else if (p.ch === 1) l = r = p.data[i];
              else { l = p.data[i * p.ch]; r = p.data[i * p.ch + 1]; }
              acc[f * 2] = f32(acc[f * 2] + f32(f32(l * v.gl) * env));
              acc[f * 2 + 1] = f32(acc[f * 2 + 1] + f32(f32(r * v.gr) * env));
              v.pos += v.step * speed;
            }
          }
          if (!done) keep.push(v);
          else if (v.vid !== undefined) { this.ended.add(v.vid); this.tell('end', v); }
        }
        this.voices = keep;
        this.phase = grains ? (start + frames) % GRAIN : 0;
        for (let i = 0; i < frames * 2; i++) {
          const s = Math.max(-32768, Math.min(32767, f32(acc[i] * this.gain)));
          out[i] = Math.trunc(s);
        }
      }
      // the 44.1 khz frames up to end (not taken) mixed on from where the last block stopped, after the ones kept
      need(end) {
        const n = end - this.at;
        if (n <= 0) return;
        const tmp = new Int16Array(n * 2);
        let done = 0;
        while (done < n) {
          this.take(this.at + done);
          let upto = n;
          if (this.queue.length) upto = Math.min(n, Math.max(done + 1, this.queue[0].at - this.at));
          this.mix(tmp.subarray(done * 2), upto - done);
          done = upto;
        }
        const total = this.bufN + n;
        if (this.buf.length < total * 2) { const b = new Float32Array(total * 2 + 1024); b.set(this.buf.subarray(0, this.bufN * 2)); this.buf = b; }
        for (let i = 0; i < n * 2; i++) this.buf[this.bufN * 2 + i] = tmp[i] / 32768;
        this.bufN = total;
        this.at = end;
      }
      process(inputs, outputs) {
        const o = outputs[0], l = o[0], r = o[1] || o[0], k = 44100 / sampleRate, len = l.length;
        if (!this.stat) this.stat = { had: 0, silent: 0, at: currentFrame };
        const first = Math.floor(currentFrame * k), end = Math.floor((currentFrame + len - 1) * k) + 2;
        // a start or a gap (the context stopped meanwhile): mixing goes on from here, nothing is mixed twice
        if (this.at < 0 || first >= this.at) { this.at = first; this.bufAt = first; this.bufN = 0; }
        // what came before this block goes, the last frame stays for the step between
        if (first > this.bufAt) {
          const drop = first - this.bufAt;
          this.buf.copyWithin(0, drop * 2, this.bufN * 2);
          this.bufN -= drop;
          this.bufAt = first;
        }
        this.need(end);
        for (let i = 0; i < len; i++) {
          const t = (currentFrame + i) * k, ft = Math.floor(t), a = t - ft, j = (ft - this.bufAt) * 2;
          l[i] = a ? this.buf[j] + (this.buf[j + 2] - this.buf[j]) * a : this.buf[j];
          r[i] = a ? this.buf[j + 1] + (this.buf[j + 3] - this.buf[j + 1]) * a : this.buf[j + 1];
          if (l[i] || r[i]) this.stat.had++; else this.stat.silent++;
        }
        if (currentFrame - this.stat.at >= sampleRate / 2) {
          this.port.postMessage({ had: this.stat.had, silent: this.stat.silent, voices: this.voices.length, late: this.late || 0, early: this.early || 0, back: this.back || 0, rate: sampleRate });
          this.stat = { had: 0, silent: 0, at: currentFrame };
        }
        return true;
      }
    }
    registerProcessor('bloomoo-out', Out);
  };
  var node = null, nodeCtx = null, starting = null, gain = null;
  function ctx() { return Module.SDL3 && Module.SDL3.audioContext; }
  function start(c) {
    if (starting === c || !c.audioWorklet) return;
    starting = c;
    var url = URL.createObjectURL(new Blob(['(' + code.toString() + ')()'], { type: 'text/javascript' }));
    c.audioWorklet.addModule(url).then(function () {
      if (ctx() !== c) return;
      node = new AudioWorkletNode(c, 'bloomoo-out', { numberOfInputs: 0, numberOfOutputs: 1, outputChannelCount: [2] });
      // what the worklet reports twice a second, for ?memwatch
      node.port.onmessage = function (e) {
        if (e.data.ev) { if (Module.audioOutEvents) Module.audioOutEvents.push(e.data); return; }
        Module.audioOutStat = e.data; Module.audioOutStatAt = performance.now();
      };
      if (Module.audioOutEvents) node.port.postMessage({ watch: 1 });
      gain = c.createGain();
      node.connect(gain);
      gain.connect(c.destination);
      nodeCtx = c;
      Module.audioOutFresh = 1;
      Module.audioOutNode = node;  // for the checks
    }, function (e) { console.error('audio out: ' + e); Module.audioOutError = String(e); });
  }
  // the frame now on the 44.1 khz clock, -1 while nothing can play (the context not running yet, or its worklet)
  Module.audioOutNow = function () {
    var c = ctx();
    if (!c || c.state !== 'running') return -1;
    if (nodeCtx !== c) { start(c); return -1; }
    return Math.floor(c.currentTime * RATE);
  };
  Module.audioOutPcm = function (id, ch, total, from, d) {
    if (node) node.port.postMessage({ pcm: id, ch: ch, total: total, from: from, d: new Int16Array(d) });
  };
  Module.audioOutDrop = function (id) { if (node) node.port.postMessage({ drop: id }); };
  Module.audioOutState = function (at, phase, speed, gain, silent, v) {
    if (node) node.port.postMessage({ state: 1, at: at, phase: phase, speed: speed, gain: gain, silent: silent, stride: 10, v: new Float64Array(v) });
  };
  // the page going away: down to silence in a few ms (a cut mid wave clicks), then nothing is left to play; and back
  Module.audioOutFade = function (on, ms) {
    var c = ctx();
    if (!gain || nodeCtx !== c) return;
    var t = c.currentTime;
    gain.gain.cancelScheduledValues(t);
    gain.gain.setValueAtTime(gain.gain.value, t);
    gain.gain.linearRampToValueAtTime(on ? 1 : 0, t + ms / 1000);
  };
  // the checks: each voice's start, end, drop and clear in the worklet, in Module.audioOutEvents from now
  Module.audioOutWatch = function () {
    Module.audioOutEvents = [];
    if (node) node.port.postMessage({ watch: 1 });
  };
  Module.audioOutClear = function () {
    if (node) node.port.postMessage({ clear: 1 });
    Module.audioOutFresh = 1;
  };
})();
