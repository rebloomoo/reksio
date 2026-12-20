// the web presenter (web/present.js) with a stubbed page: which context it takes, what goes up,
// a lost context falling to the 2d canvas and coming back
'use strict';
if (process.argv.includes('--help') || process.argv.includes('-h')) {
  console.log(`usage: node tests/web/present_test.js
the web presenter (web/present.js) with a stubbed gl and page. runs in ctest as web_present.

  -h, --help  this text`);
  process.exit(0);
}
const assert = require('assert');
const fs = require('fs');
const path = require('path');
const vm = require('vm');

const context = { Module: {} };
vm.createContext(context);
vm.runInContext(fs.readFileSync(path.join(__dirname, '../../web/present.js'), 'utf8'), context);
const make = context.Module.makePresenter;

function stubGL(kind) {
  const gl = { kind, calls: [], lost: false, isContextLost() { return this.lost; } };
  for (const k of ['VERTEX_SHADER', 'FRAGMENT_SHADER', 'ARRAY_BUFFER', 'STATIC_DRAW', 'FLOAT', 'TEXTURE_2D', 'TEXTURE_MIN_FILTER', 'TEXTURE_MAG_FILTER', 'TEXTURE_WRAP_S', 'TEXTURE_WRAP_T', 'NEAREST', 'CLAMP_TO_EDGE', 'UNPACK_ALIGNMENT', 'UNPACK_ROW_LENGTH', 'RGB', 'UNSIGNED_SHORT_5_6_5', 'BLEND', 'DEPTH_TEST', 'NO_ERROR', 'LINK_STATUS', 'COLOR_BUFFER_BIT', 'TRIANGLE_STRIP']) gl[k] = k;
  gl.getProgramParameter = () => true;
  gl.getError = () => 'NO_ERROR';
  gl.createProgram = () => ({});
  gl.createShader = () => ({});
  gl.createBuffer = () => ({});
  gl.createTexture = () => ({});
  for (const k of ['shaderSource', 'compileShader', 'attachShader', 'bindAttribLocation', 'linkProgram', 'useProgram', 'bindBuffer', 'bufferData', 'enableVertexAttribArray', 'vertexAttribPointer', 'bindTexture', 'texParameteri', 'pixelStorei', 'texImage2D', 'clearColor', 'disable', 'viewport', 'clear', 'drawArrays', 'texSubImage2D'])
    gl[k] = (...a) => { gl.calls.push([k, ...a]); };
  return gl;
}

function stubPage(contexts) {
  const put = [];
  const ctx2d = {
    createImageData: (w, h) => ({ data: new Uint8ClampedArray(w * h * 4), width: w, height: h }),
    putImageData: (image, x, y, dx, dy, dw, dh) => put.push({ image, rect: [dx, dy, dw, dh] }),
  };
  const canvas = {
    listeners: {}, style: {}, asked: [], attrs: [],
    addEventListener(t, f) { this.listeners[t] = f; },
    getContext(name, attrs) {
      this.asked.push(name);
      this.attrs.push(attrs);
      return contexts[name] || null;
    },
    getBoundingClientRect: () => ({ width: 800, height: 600 }),
    parentNode: { insertBefore(el) { canvas.over = el; } },
    ownerDocument: {
      createElement: () => ({ style: {}, getContext(n) { assert.strictEqual(n, '2d'); return ctx2d; } }),
    },
  };
  return { canvas, put };
}

const count = (gl, name) => gl.calls.filter((c) => c[0] === name).length;

// webgl2 goes first and asks not to run on a cpu
{
  const gl = stubGL('webgl2');
  const { canvas } = stubPage({ webgl2: gl });
  const p = make(canvas, 4, 3, 'auto');
  assert.strictEqual(p.kind(), 'webgl2');
  assert.deepStrictEqual(canvas.asked, ['webgl2']);
  assert.strictEqual(canvas.attrs[0].failIfMajorPerformanceCaveat, true);
  const px = new Uint16Array(12);
  p.upload(px, 1, 1, 2, 2);
  const up = gl.calls.find((c) => c[0] === 'texSubImage2D');
  assert.deepStrictEqual(up.slice(3, 7), [1, 1, 2, 2]);
  assert.strictEqual(up[10], 5);  // row 1, column 1 of the whole screen
  p.draw(10, 20, 30, 40, 100, 200);
  assert.strictEqual(count(gl, 'drawArrays'), 1);
  // the bottom up gl viewport
  assert.deepStrictEqual(gl.calls.filter((c) => c[0] === 'viewport').pop().slice(1), [10, 140, 30, 40]);
}
// webgl1 when there is no webgl2: whole rows, no row length
{
  const gl = stubGL('webgl1');
  const { canvas } = stubPage({ webgl: gl });
  const p = make(canvas, 4, 3, 'auto');
  assert.strictEqual(p.kind(), 'webgl1');
  assert.deepStrictEqual(canvas.asked, ['webgl2', 'webgl']);
  const px = new Uint16Array(12).map((_, i) => i);
  p.upload(px, 1, 1, 2, 2);
  const up = gl.calls.find((c) => c[0] === 'texSubImage2D');
  assert.deepStrictEqual(up.slice(3, 7), [0, 1, 4, 2]);
  assert.deepStrictEqual(Array.from(up[9]), [4, 5, 6, 7, 8, 9, 10, 11]);
  assert.ok(!gl.calls.some((c) => c[1] === 'UNPACK_ROW_LENGTH'));
}
// software, or no webgl at all: 2d, only what changed, the bytes of a frame dump
for (const [want, contexts] of [['software', { webgl2: stubGL('x') }], ['auto', {}]]) {
  const { canvas, put } = stubPage(contexts);
  const p = make(canvas, 4, 3, want);
  assert.strictEqual(p.kind(), '2d');
  if (want === 'software') assert.deepStrictEqual(canvas.asked, []);
  const px = new Uint16Array(12);
  px[5] = 0xf81f;  // 31, 0, 31
  px[6] = 0x07e0;  // 0, 63, 0
  px[9] = 0x18e3;  // 3, 7, 3: where the gpu's own c/31 rounds up
  p.upload(px, 1, 1, 2, 2);
  assert.deepStrictEqual(put[0].rect, [1, 1, 2, 2]);
  const d = put[0].image.data;
  assert.deepStrictEqual(Array.from(d.slice(20, 24)), [255, 0, 255, 255]);
  assert.deepStrictEqual(Array.from(d.slice(24, 28)), [0, 255, 0, 255]);
  assert.deepStrictEqual(Array.from(d.slice(36, 40)), [24, 28, 24, 255]);
  // outside the rectangle nothing was touched
  assert.deepStrictEqual(Array.from(d.slice(0, 4)), [0, 0, 0, 0]);
  p.draw(10, 0, 80, 60, 100, 60);
  assert.strictEqual(canvas.over.style.left, 80 + 'px');  // 10 physical pixels, 8 css ones per 10
  assert.strictEqual(canvas.over.style.width, 640 + 'px');
  assert.strictEqual(canvas.over.style.pointerEvents, 'none');
}
// the shader widens like the dump: the same arithmetic as the lookup table, for every value
for (const [bits, bytes] of [[31, (v) => v << 3 | v >> 2], [63, (v) => v << 2 | v >> 4]]) {
  for (let v = 0; v <= bits; v++) {
    const n = Math.floor(v / bits * bits + 0.5);
    const mul = bits === 31 ? 8 : 4, div = bits === 31 ? 4 : 16;
    assert.strictEqual(n * mul + Math.floor(n / div), bytes(v));
  }
}
// a lost context: the 2d canvas with the whole picture, the context back: gl with the whole picture
{
  const gl = stubGL('webgl2');
  const { canvas, put } = stubPage({ webgl2: gl });
  const p = make(canvas, 4, 3, 'auto');
  assert.strictEqual(p.takeRedraw(), 0);
  let prevented = 0;
  canvas.listeners.webglcontextlost({ preventDefault() { prevented++; } });
  assert.strictEqual(prevented, 1);
  assert.strictEqual(p.kind(), '2d');
  assert.strictEqual(p.takeRedraw(), 1);
  assert.strictEqual(p.takeRedraw(), 0);
  assert.strictEqual(canvas.over.style.display, 'block');
  p.upload(new Uint16Array(12), 0, 0, 4, 3);
  assert.strictEqual(put.length, 1);
  const before = count(gl, 'texImage2D');
  canvas.listeners.webglcontextrestored();
  assert.strictEqual(p.kind(), 'webgl2');
  assert.strictEqual(p.takeRedraw(), 1);
  assert.strictEqual(canvas.over.style.display, 'none');
  assert.strictEqual(count(gl, 'texImage2D'), before + 1);
  p.upload(new Uint16Array(12), 0, 0, 4, 3);
  assert.strictEqual(put.length, 1);
}
// a picture of another size (a race's two games side by side, video.cpp resizePicture): the texture made again at it,
// the uploads of rows that long, the whole picture asked for; the 2d canvas the same
{
  const gl = stubGL('webgl2');
  const { canvas } = stubPage({ webgl2: gl });
  const p = make(canvas, 4, 3, 'auto');
  p.takeRedraw();
  const before = count(gl, 'texImage2D');
  p.resize(8, 3);
  assert.strictEqual(count(gl, 'texImage2D'), before + 1);
  assert.deepStrictEqual(gl.calls.filter((c) => c[0] === 'texImage2D').pop().slice(4, 6), [8, 3]);
  assert.strictEqual(p.takeRedraw(), 1);
  p.upload(new Uint16Array(24), 5, 1, 2, 2);
  assert.strictEqual(gl.calls.filter((c) => c[0] === 'pixelStorei' && c[1] === 'UNPACK_ROW_LENGTH').pop()[2], 8);
  assert.strictEqual(gl.calls.filter((c) => c[0] === 'texSubImage2D').pop()[10], 13);  // row 1, column 5 of 8
  // the same size again: nothing made
  p.resize(8, 3);
  assert.strictEqual(count(gl, 'texImage2D'), before + 1);
  assert.strictEqual(p.takeRedraw(), 0);
  p.resize(4, 3);
  assert.deepStrictEqual(gl.calls.filter((c) => c[0] === 'texImage2D').pop().slice(4, 6), [4, 3]);
}
{
  const { canvas, put } = stubPage({});
  const p = make(canvas, 4, 3, 'software');
  p.resize(8, 3);
  assert.strictEqual(canvas.over.width, 8);
  const px = new Uint16Array(24);
  px[13] = 0xf81f;
  p.upload(px, 5, 1, 1, 1);
  assert.strictEqual(put[0].image.width, 8);
  assert.deepStrictEqual(Array.from(put[0].image.data.slice(52, 56)), [255, 0, 255, 255]);
}
console.log('present_test ok');
