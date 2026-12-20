// the picture on the page: webgl2, then webgl1, then a canvas 2d laid over the game's canvas.
// linked in front of game.js (--pre-js), video.cpp drives it. the game's 16 bit screen goes up
// as it is (dirty parts only), the gpu or the browser does the scaling with the launcher's aliasing
// (filter(kind)): nearest, bilinear, or a bicubic (mitchell, b-spline, catmull-rom) in a shader;
// a filter's blend put back on the 565 levels in the shader.
// a lost context falls to the 2d canvas until the browser gives the context back; both ways
// takeRedraw() tells the engine to send the whole picture again.
// tests/web/present_test.js runs this with a stubbed page
Module['makePresenter'] = function (canvas, w, h, want) {
  var kind = '';        // what shows the picture now: webgl2, webgl1 or 2d
  var gl = null, glKind = '', tex = null;
  var redraw = false;
  var over = null, ctx = null, image = null, words = null, lut = null;  // the 2d canvas
  var placed = '';
  var copy = null;
  // mode: 0 nearest, 1 bilinear, 2 mitchell, 3 b-spline, 4 catmull-rom (video.h Filter)
  var mode = 0, pixProg = null, cubicProg = null;
  var CUBIC = [null, [-1, 0], [1 / 3, 1 / 3], [1, 0], [0, 0.5]];

  // a 565 value to the bytes of a frame dump (formats/png.cpp toRgba), as little endian abgr
  function makeLut() {
    lut = new Uint32Array(65536);
    for (var i = 0; i < 65536; i++) {
      var r = i >> 11 & 31, g = i >> 5 & 63, b = i & 31;
      lut[i] = (0xff000000 | (b << 3 | b >> 2) << 16 | (g << 2 | g >> 4) << 8 | (r << 3 | r >> 2)) >>> 0;
    }
  }

  var vs = 'attribute vec2 a;varying highp vec2 v;' +
    'void main(){v=vec2(a.x,1.0-a.y);gl_Position=vec4(a*2.0-1.0,0.0,1.0);}';
  // the 565 values back out of the sampled floats and widened by repeating their top bits: the
  // same bytes as a frame dump and the old 8 bit upload, where the gpu's own c/31 is off by one
  var fs = '#ifdef GL_FRAGMENT_PRECISION_HIGH\nprecision highp float;\n#else\nprecision mediump float;\n#endif\n' +
    'varying highp vec2 v;uniform sampler2D t;' +
    'void main(){vec3 n=floor(texture2D(t,v).rgb*vec3(31.0,63.0,31.0)+0.5);' +
    'gl_FragColor=vec4((n.r*8.0+floor(n.r/4.0))/255.0,(n.g*4.0+floor(n.g/16.0))/255.0,(n.b*8.0+floor(n.b/4.0))/255.0,1.0);}';

  // the filters, as video.cpp's metal one: one kernel with mitchell-netravali's b and c (k; b < 0 the triangle,
  // bilinear, one fetch), each axis's weights over their sum, clamped to the edge, fetched on the linear
  // filter: 4 for b-spline, 9 for mitchell and catmull-rom; the blend put on the 565 levels as fs does
  var fsCubic = '#ifdef GL_FRAGMENT_PRECISION_HIGH\nprecision highp float;\n#else\nprecision mediump float;\n#endif\n' +
    'varying highp vec2 v;uniform sampler2D t;uniform vec2 s;uniform vec2 k;' +
    'float kw(float x){x=abs(x);float B=k.x,C=k.y;if(B<0.0)return max(0.0,1.0-x);' +
    'if(x<1.0)return((12.0-9.0*B-6.0*C)*x*x*x+(-18.0+12.0*B+6.0*C)*x*x+(6.0-2.0*B))/6.0;' +
    'if(x<2.0)return((-B-6.0*C)*x*x*x+(6.0*B+30.0*C)*x*x+(-12.0*B-48.0*C)*x+(8.0*B+24.0*C))/6.0;return 0.0;}' +
    // one axis's taps as linear fetches (video.cpp axisTaps): where in texels (a) and how much (w)
    'void taps(float d,float f,out vec3 a,out vec3 w){float k0=kw(d+1.0),k1=kw(d),k2=kw(d-1.0),k3=kw(d-2.0),n=k0+k1+k2+k3;' +
    'k0/=n;k1/=n;k2/=n;k3/=n;if(k0>=0.0&&k3>=0.0){w=vec3(k0+k1,k2+k3,0.0);a=vec3(f-1.0+k1/max(w.x,1e-6),f+1.0+k3/max(w.y,1e-6),f);}' +
    'else{w=vec3(k0,k1+k2,k3);a=vec3(f-1.0,f+k2/w.y,f+2.0);}}' +
    'void main(){vec3 c;if(k.x<0.0)c=texture2D(t,v).rgb;else{vec2 p=v*s-0.5;vec2 f=floor(p);vec2 d=p-f;vec3 ax,wx,ay,wy;' +
    'taps(d.x,f.x,ax,wx);taps(d.y,f.y,ay,wy);c=vec3(0.0);' +
    'for(int j=0;j<3;j++){float yw=j==0?wy.x:j==1?wy.y:wy.z;if(yw==0.0)continue;float ty=((j==0?ay.x:j==1?ay.y:ay.z)+0.5)/s.y;' +
    'for(int i=0;i<3;i++){float xw=i==0?wx.x:i==1?wx.y:wx.z;if(xw==0.0)continue;' +
    'c+=xw*yw*texture2D(t,vec2(((i==0?ax.x:i==1?ax.y:ax.z)+0.5)/s.x,ty)).rgb;}}}c=clamp(c,0.0,1.0);' +
    'vec3 n=floor(c*vec3(31.0,63.0,31.0)+0.5);c=vec3((n.r*8.0+floor(n.r/4.0))/255.0,(n.g*4.0+floor(n.g/16.0))/255.0,(n.b*8.0+floor(n.b/4.0))/255.0);' +
    'gl_FragColor=vec4(c,1.0);}';

  function shader(type, text) {
    var s = gl.createShader(type);
    gl.shaderSource(s, text);
    gl.compileShader(s);
    return s;
  }

  function program(f) {
    var p = gl.createProgram();
    if (!p) return null;
    gl.attachShader(p, shader(gl.VERTEX_SHADER, vs));
    gl.attachShader(p, shader(gl.FRAGMENT_SHADER, f));
    gl.bindAttribLocation(p, 0, 'a');
    gl.linkProgram(p);
    return gl.getProgramParameter(p, gl.LINK_STATUS) ? p : null;
  }

  // nearest, or linear; the 565 shader puts what it samples on the game's levels (the exact widening
  // for nearest). the other filters are their own shader, reading the texels on nearest; without it (it did not
  // build) the sampler's bilinear stands in
  function filter() {
    if (!gl || !tex || gl.isContextLost()) return;
    var cubic = CUBIC[mode] && cubicProg, f = mode === 0 ? gl.NEAREST : gl.LINEAR;
    if (cubic) {
      gl.useProgram(cubicProg);
      gl.uniform2f(gl.getUniformLocation(cubicProg, 's'), w, h);
      gl.uniform2f(gl.getUniformLocation(cubicProg, 'k'), CUBIC[mode][0], CUBIC[mode][1]);
    } else gl.useProgram(pixProg);
    gl.bindTexture(gl.TEXTURE_2D, tex);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, f);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, f);
  }

  // the programs, the quad and the texture on a new or a restored context; false when it fails. they stay with
  // the context (gl.bloomooKept): the page keeps its one canvas and its context from the launcher through every
  // game, and the next instance's presenter takes them over as they are, nothing compiled again
  var reused = false;
  function glObjects(fresh) {
    var k = gl.bloomooKept;
    if (!fresh && k && k.w === w && k.h === h) {
      pixProg = k.pix, cubicProg = k.cubic, tex = k.tex;
      reused = true;
      gl.useProgram(pixProg);
      gl.bindBuffer(gl.ARRAY_BUFFER, k.quad);
      gl.enableVertexAttribArray(0);
      gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 0, 0);
      gl.bindTexture(gl.TEXTURE_2D, tex);
      gl.pixelStorei(gl.UNPACK_ALIGNMENT, 2);
      gl.clearColor(0, 0, 0, 1);
      gl.disable(gl.BLEND);
      gl.disable(gl.DEPTH_TEST);
      filter();
      return gl.getError() === gl.NO_ERROR && !gl.isContextLost();
    }
    reused = false;
    gl.bloomooKept = null;
    pixProg = program(fs);
    if (!pixProg) return false;
    cubicProg = program(fsCubic);
    gl.useProgram(pixProg);
    var quad = gl.createBuffer();
    gl.bindBuffer(gl.ARRAY_BUFFER, quad);
    gl.bufferData(gl.ARRAY_BUFFER, new Float32Array([0, 0, 1, 0, 0, 1, 1, 1]), gl.STATIC_DRAW);
    gl.enableVertexAttribArray(0);
    gl.vertexAttribPointer(0, 2, gl.FLOAT, false, 0, 0);
    tex = gl.createTexture();
    gl.bindTexture(gl.TEXTURE_2D, tex);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MIN_FILTER, gl.NEAREST);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_MAG_FILTER, gl.NEAREST);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_S, gl.CLAMP_TO_EDGE);
    gl.texParameteri(gl.TEXTURE_2D, gl.TEXTURE_WRAP_T, gl.CLAMP_TO_EDGE);
    gl.pixelStorei(gl.UNPACK_ALIGNMENT, 2);
    gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGB, w, h, 0, gl.RGB, gl.UNSIGNED_SHORT_5_6_5, null);
    gl.clearColor(0, 0, 0, 1);
    gl.disable(gl.BLEND);
    gl.disable(gl.DEPTH_TEST);
    filter();
    var ok = gl.getError() === gl.NO_ERROR && !gl.isContextLost();
    if (ok) gl.bloomooKept = { w: w, h: h, pix: pixProg, cubic: cubicProg, tex: tex, quad: quad };
    return ok;
  }

  // auto asks for a real gpu; a browser drawing webgl on the cpu says so through the caveat flag,
  // and the 2d canvas does less work there. gpu takes whatever webgl there is
  function openGL(name, attempt, caveat) {
    if (gl) return false;
    var c = null;
    try {
      c = canvas.getContext(name, { alpha: false, antialias: false, depth: false, stencil: false,
                                    premultipliedAlpha: false, preserveDrawingBuffer: false,
                                    failIfMajorPerformanceCaveat: caveat });
    } catch (e) {}
    if (!c || c.isContextLost()) return false;
    gl = c;
    glKind = attempt;
    if (glObjects()) return true;
    // this canvas has its context now, whichever way it went
    return false;
  }

  function showOver(on) {
    if (on && !over) {
      var doc = canvas.ownerDocument;
      over = doc.createElement('canvas');
      over.id = 'canvas2d';
      over.width = w;
      over.height = h;
      over.style.pointerEvents = 'none';
      over.style.imageRendering = mode ? 'auto' : 'pixelated';
      canvas.parentNode.insertBefore(over, canvas.nextSibling);
      ctx = over.getContext('2d', { alpha: false });
      if (!lut) makeLut();
      image = ctx.createImageData(w, h);
      words = new Uint32Array(image.data.buffer);
      placed = '';
    }
    if (over) over.style.display = on ? 'block' : 'none';
  }

  function use2d() {
    showOver(true);
    kind = '2d';
    redraw = true;
  }

  function onLost(e) {
    // without this the browser never restores it
    e.preventDefault();
    use2d();
  }

  function onRestored() {
    if (!glObjects(true)) return;
    showOver(false);
    kind = glKind;
    redraw = true;
  }

  var ok = false;
  if (want === 'webgl1') ok = openGL('webgl', 'webgl1', false);
  else if (want === 'webgl2') ok = openGL('webgl2', 'webgl2', false);
  else if (want !== 'software') {
    var caveat = want !== 'gpu';
    ok = openGL('webgl2', 'webgl2', caveat);
    // a webgl2 context that came up broken has taken the canvas: only the 2d canvas is left
    if (!ok && !gl) ok = openGL('webgl', 'webgl1', caveat);
  }
  if (gl) {
    canvas.addEventListener('webglcontextlost', onLost, false);
    canvas.addEventListener('webglcontextrestored', onRestored, false);
  }
  if (ok) kind = glKind;
  else use2d();

  return {
    kind: function () { return kind; },
    // the next instance's presenter takes the canvas over: this one lets go of its listeners and its 2d canvas,
    // the context and what is in it stay for that one
    release: function () {
      if (gl) {
        canvas.removeEventListener('webglcontextlost', onLost, false);
        canvas.removeEventListener('webglcontextrestored', onRestored, false);
      }
      if (over && over.parentNode) over.parentNode.removeChild(over);
      over = null;
    },
    // checks: the context drawn with (null for the 2d canvas) and whether its objects came from an earlier presenter
    context: function () { return kind === '2d' ? null : gl; },
    reused: function () { return reused; },
    // the aliasing (0 nearest, 1 bilinear, 2 mitchell, 3 b-spline, 4 catmull-rom), the blend on the 565 levels;
    // the next draw shows it. the 2d canvas has the browser's smoothing for all but nearest
    filter: function (kind) {
      mode = kind >= 0 && kind <= 4 ? kind | 0 : 0;
      filter();
      if (over) over.style.imageRendering = mode ? 'auto' : 'pixelated';
      redraw = true;
    },
    // a bicubic shader built (the checks)
    cubic: function () { return !!cubicProg; },
    // true once after anything that lost what the picture holds
    takeRedraw: function () {
      var r = redraw;
      redraw = false;
      return r ? 1 : 0;
    },
    // a picture of another size from here on (a race's two games side by side, 1600 x 600, and back: video.cpp
    // resizePicture); the next uploads are of it, the whole picture first
    resize: function (nw, nh) {
      if (nw === w && nh === h) return;
      w = nw, h = nh;
      copy = null;
      if (gl && !gl.isContextLost() && tex) {
        gl.bindTexture(gl.TEXTURE_2D, tex);
        gl.texImage2D(gl.TEXTURE_2D, 0, gl.RGB, w, h, 0, gl.RGB, gl.UNSIGNED_SHORT_5_6_5, null);
        // (the bicubic's texel size with it, when that is the filter)
        filter();
        if (gl.bloomooKept) gl.bloomooKept.w = w, gl.bloomooKept.h = h;
      }
      if (over) {
        over.width = w;
        over.height = h;
        image = ctx.createImageData(w, h);
        words = new Uint32Array(image.data.buffer);
        placed = '';
      }
      redraw = true;
    },
    // a part of the screen: pixels is the whole w x h screen, 16 bits a pixel
    upload: function (pixels, x, y, bw, bh) {
      // ?copyup, a test on a phone: the upload gets a copy, not a view of the shared memory
      if (Module['copyUp']) {
        if (!copy) copy = new Uint16Array(w * h);
        copy.set(pixels.subarray(y * w, (y + bh) * w), y * w);
        pixels = copy;
      }
      if (kind === '2d') {
        for (var row = y; row < y + bh; row++) {
          var i = row * w + x, end = i + bw;
          for (; i < end; i++) words[i] = lut[pixels[i]];
        }
        ctx.putImageData(image, 0, 0, x, y, bw, bh);
        return;
      }
      if (glKind === 'webgl2') {
        // the rectangle out of the whole screen, in place
        gl.pixelStorei(gl.UNPACK_ROW_LENGTH, w);
        gl.texSubImage2D(gl.TEXTURE_2D, 0, x, y, bw, bh, gl.RGB, gl.UNSIGNED_SHORT_5_6_5, pixels, y * w + x);
      } else {
        // webgl1 has no row length: whole rows
        gl.texSubImage2D(gl.TEXTURE_2D, 0, 0, y, w, bh, gl.RGB, gl.UNSIGNED_SHORT_5_6_5, pixels.subarray(y * w, (y + bh) * w));
      }
    },
    // the picture at x y dw dh of the pw x ph physical pixels of the page's canvas
    draw: function (x, y, dw, dh, pw, ph) {
      if (kind === '2d') {
        // the browser scales it; only a changed place touches the style
        var at = [x, y, dw, dh, pw, ph, canvas.style.left, canvas.style.top].join();
        if (at !== placed) {
          placed = at;
          var r = canvas.getBoundingClientRect(), k = pw > 0 && r.width > 0 ? r.width / pw : 1;
          var s = over.style;
          s.left = (parseFloat(canvas.style.left) || 0) + x * k + 'px';
          s.top = (parseFloat(canvas.style.top) || 0) + y * k + 'px';
          s.width = dw * k + 'px';
          s.height = dh * k + 'px';
        }
        return;
      }
      gl.viewport(0, 0, pw, ph);
      gl.clear(gl.COLOR_BUFFER_BIT);
      gl.viewport(x, ph - y - dh, dw, dh);
      gl.drawArrays(gl.TRIANGLE_STRIP, 0, 4);
    },
    // checks: the bytes the page shows, row by row from the top, right after a draw
    read: function (x, y, dw, dh, pw, ph) {
      if (kind === '2d') return ctx.getImageData(0, 0, w, h).data;
      this.draw(x, y, dw, dh, pw, ph);
      var o = new Uint8Array(pw * ph * 4);
      gl.readPixels(0, 0, pw, ph, gl.RGBA, gl.UNSIGNED_BYTE, o);
      var f = new Uint8Array(o.length), row = pw * 4;
      for (var i = 0; i < ph; i++) f.set(o.subarray((ph - 1 - i) * row, (ph - i) * row), i * row);
      return f;
    }
  };
};
