// raw deflate (rfc 1951) for browsers without DecompressionStream('deflate-raw'), in its shape:
// new BloomooInflate() gives { writable, readable }. only used where the browser's own is missing.
// a block that is not all in yet is decoded again from its start once more input came
(function (g) {
  'use strict';
  var NEED = {};
  var LBASE = [3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258];
  var LEXTRA = [0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0];
  var DBASE = [1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073,
    4097, 6145, 8193, 12289, 16385, 24577];
  var DEXTRA = [0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13];
  var ORDER = [16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15];
  var WINDOW = 32768;

  function bad(why) { return new Error('deflate: ' + why); }

  // a lookup by the next `bits` input bits (lowest first): symbol << 4 | code length, 0 for none
  function table(lens, n) {
    var max = 0, i;
    for (i = 0; i < n; i++) if (lens[i] > max) max = lens[i];
    var count = new Uint16Array(16), next = new Uint16Array(16);
    for (i = 0; i < n; i++) count[lens[i]]++;
    count[0] = 0;
    for (var code = 0, b = 1; b < 16; b++) {
      code = (code + count[b - 1]) << 1;
      next[b] = code;
    }
    if (!max) max = 1;
    var t = new Int32Array(1 << max);
    for (i = 0; i < n; i++) {
      var len = lens[i];
      if (!len) continue;
      var c = next[len]++, r = 0;
      for (var k = 0; k < len; k++) {
        r = (r << 1) | (c & 1);
        c >>= 1;
      }
      for (var j = r; j < t.length; j += 1 << len) t[j] = i << 4 | len;
    }
    return { t: t, bits: max };
  }

  var fixedLit = null, fixedDist = null;
  function fixed() {
    if (fixedLit) return;
    var l = new Uint8Array(288), i;
    for (i = 0; i < 144; i++) l[i] = 8;
    for (; i < 256; i++) l[i] = 9;
    for (; i < 280; i++) l[i] = 7;
    for (; i < 288; i++) l[i] = 8;
    fixedLit = table(l, 288);
    var d = new Uint8Array(30);
    for (i = 0; i < 30; i++) d[i] = 5;
    fixedDist = table(d, 30);
  }

  function Inflater() {
    // the input from the current block's start on, and the bits taken from it then
    this.inp = new Uint8Array(0);
    this.pos = 0;
    this.bb = 0;
    this.bc = 0;
    this.win = new Uint8Array(0);
    this.done = false;
  }

  // the output of every block the input so far holds whole; `last`: no more input comes
  Inflater.prototype.push = function (chunk, last) {
    if (chunk && chunk.length && !this.done) {
      var keep = this.inp.length - this.pos, a = new Uint8Array(keep + chunk.length);
      a.set(this.inp.subarray(this.pos));
      a.set(chunk, keep);
      this.inp = a;
      this.pos = 0;
    }
    var outs = [];
    while (!this.done) {
      var r = this.block(last);
      if (r === NEED) break;
      if (r.length) outs.push(r);
    }
    if (last && !this.done) throw bad('cut short');
    return outs;
  };

  Inflater.prototype.block = function (last) {
    var inp = this.inp, n = inp.length, pos = this.pos, bb = this.bb, bc = this.bc;
    var win = this.win, out = new Uint8Array(Math.max(65536, win.length * 2)), o = win.length;
    out.set(win);
    function more() {
      if (pos >= n) throw last ? bad('cut short') : NEED;
      bb |= inp[pos++] << bc;
      bc += 8;
    }
    function bits(k) {
      while (bc < k) more();
      var v = bb & ((1 << k) - 1);
      bb >>>= k;
      bc -= k;
      return v;
    }
    function sym(h) {
      while (bc < h.bits && pos < n) {
        bb |= inp[pos++] << bc;
        bc += 8;
      }
      var e = h.t[bb & ((1 << h.bits) - 1)], len = e & 15;
      if (!e || len > bc) {
        if (len > bc || bc < h.bits) more();
        throw bad('bad code');
      }
      bb >>>= len;
      bc -= len;
      return e >> 4;
    }
    function grow(k) {
      if (k <= out.length) return;
      var b = new Uint8Array(Math.max(k, out.length * 2));
      b.set(out.subarray(0, o));
      out = b;
    }
    var final;
    try {
      final = bits(1);
      var type = bits(2);
      if (type === 0) {
        bits(bc & 7);
        var len = bits(16), nlen = bits(16);
        if ((len ^ 0xffff) !== nlen) throw bad('stored length');
        grow(o + len);
        // whole bytes still in the bit buffer first
        while (len && bc) {
          out[o++] = bits(8);
          len--;
        }
        if (pos + len > n) throw last ? bad('cut short') : NEED;
        out.set(inp.subarray(pos, pos + len), o);
        o += len;
        pos += len;
      } else if (type === 3) {
        throw bad('block type');
      } else {
        var lt, dt;
        if (type === 1) {
          fixed();
          lt = fixedLit;
          dt = fixedDist;
        } else {
          var hlit = bits(5) + 257, hdist = bits(5) + 1, hclen = bits(4) + 4, i;
          var cl = new Uint8Array(19);
          for (i = 0; i < hclen; i++) cl[ORDER[i]] = bits(3);
          var ct = table(cl, 19), lens = new Uint8Array(hlit + hdist);
          for (i = 0; i < hlit + hdist;) {
            var s = sym(ct), rep = 0, val = 0;
            if (s < 16) {
              lens[i++] = s;
              continue;
            }
            if (s === 16) {
              if (!i) throw bad('repeat with nothing before');
              val = lens[i - 1];
              rep = 3 + bits(2);
            } else if (s === 17) {
              rep = 3 + bits(3);
            } else {
              rep = 11 + bits(7);
            }
            if (i + rep > hlit + hdist) throw bad('lengths overrun');
            while (rep--) lens[i++] = val;
          }
          if (!lens[256]) throw bad('no end code');
          lt = table(lens.subarray(0, hlit), hlit);
          dt = table(lens.subarray(hlit), hdist);
        }
        for (;;) {
          var c = sym(lt);
          if (c < 256) {
            if (o >= out.length) grow(o + 1);
            out[o++] = c;
          } else if (c === 256) {
            break;
          } else {
            c -= 257;
            if (c >= 29) throw bad('length code');
            var l = LBASE[c] + bits(LEXTRA[c]), d = sym(dt);
            if (d >= 30) throw bad('distance code');
            var dist = DBASE[d] + bits(DEXTRA[d]);
            if (dist > o) throw bad('distance too far');
            grow(o + l);
            for (var f = o - dist; l--;) out[o++] = out[f++];
          }
        }
      }
    } catch (e) {
      if (e === NEED) return NEED;
      throw e;
    }
    this.pos = pos;
    this.bb = bb;
    this.bc = bc;
    if (final) this.done = true;
    this.win = out.slice(Math.max(0, o - WINDOW), o);
    return out.slice(win.length, o);
  };

  function BloomooInflate() {
    var z = new Inflater();
    function bytes(c) { return c instanceof Uint8Array ? c : new Uint8Array(c.buffer ? c.buffer.slice(c.byteOffset, c.byteOffset + c.byteLength) : c); }
    var ts = new TransformStream({
      transform: function (chunk, ctl) { z.push(bytes(chunk), false).forEach(function (b) { ctl.enqueue(b); }); },
      flush: function (ctl) { z.push(null, true).forEach(function (b) { ctl.enqueue(b); }); },
    });
    this.writable = ts.writable;
    this.readable = ts.readable;
  }
  BloomooInflate.Inflater = Inflater;

  g.BloomooInflate = BloomooInflate;
  // the browser's own where it has it
  g.bloomooInflater = function () {
    try {
      if (typeof DecompressionStream !== 'undefined') return new DecompressionStream('deflate-raw');
    } catch (e) {}
    return typeof TransformStream !== 'undefined' ? new BloomooInflate() : null;
  };
  if (typeof module !== 'undefined' && module.exports) module.exports = BloomooInflate;
})(typeof self !== 'undefined' ? self : globalThis);
