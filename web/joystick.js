// the two finger joystick, drawn over the canvas while it is held (gestures.cpp decides,
// app_main.cpp calls Module.joystick only when something changed). a square base where the
// fingers' midpoint started, the dead zone as the classifier has it, a knob at the midpoint
// now and the arrow keys being sent lit. it never takes a touch (pointer-events:none)
(function () {
  'use strict';
  var BASE = 3;   // the base's half size, in dead zones
  var KNOB = 0.45;  // the knob's half size, in dead zones
  var el = null, g = null;

  function make() {
    el = document.createElement('canvas');
    el.id = 'joystick';
    el.style.cssText = 'position:fixed;left:0;top:0;z-index:15;display:none;pointer-events:none;' +
      'border:0;border-radius:0;touch-action:none';
    document.body.appendChild(el);
    g = el.getContext('2d');
  }

  // game pixels -> css pixels: the picture's place on the canvas (video.cpp's Module.picture,
  // in device pixels) and the canvas's own box on the page. the picture may be wider than the
  // game (a race's two games side by side, the player's on the left): its own size, video.cpp's
  // Module.pictureSize
  function mapper(gw, gh) {
    var c = Module.canvas, b = c.getBoundingClientRect();
    var p = Module.picture;
    var ow = p ? p[4] : c.width, oh = p ? p[5] : c.height;
    var px = p ? p[0] : 0, py = p ? p[1] : 0, pw = p ? p[2] : ow, ph = p ? p[3] : oh;
    var q = Module.pictureSize;
    if (p && q && q[0] > 0 && q[1] > 0) gw = q[0], gh = q[1];
    var sx = b.width / ow, sy = b.height / oh;
    return {
      x: function (x) { return b.left + (px + x * pw / gw) * sx; },
      y: function (y) { return b.top + (py + y * ph / gh) * sy; },
      k: pw / gw * sx
    };
  }

  // where the fingers really are, in css pixels: the base goes exactly on the midpoint the two
  // fingers had when the second one landed, the knob on their midpoint now. the engine only
  // has whole game pixels, so it says when and which keys, the page says where
  // once the joystick runs it keeps going until the last finger is up (gestures.cpp): a finger
  // lifting or coming back moves nothing, the fingers down steer on from where the stick is
  var land = null, now = null, off = { x: 0, y: 0 };
  // a pen is the mouse, never a finger of the joystick. ios marks its touches, chrome's come with a
  // pen pointer on the same spot
  var pens = {};
  ['pointerdown', 'pointermove'].forEach(function (t) {
    window.addEventListener(t, function (e) { if (e.pointerType === 'pen') pens[e.pointerId] = { x: e.clientX, y: e.clientY }; }, { capture: true, passive: true });
  });
  ['pointerup', 'pointercancel'].forEach(function (t) {
    window.addEventListener(t, function (e) { delete pens[e.pointerId]; }, { capture: true, passive: true });
  });
  // a second finger on a joystick one finger is driving: it does not steer until it stays or moves,
  // a quick tap of it is space and must not nudge the knob (gestures.cpp's tapMs, tapSlop)
  var TAP_MS = 500, TAP_SLOP = 4 / 3;  // in dead zones
  var cand = null;
  var FAR = 200;  // gestures.cpp's farFinger, game pixels: a finger landing that far holds space, it never steers
  var farId = null;
  function steering(ts) {
    return ts.filter(function (t) { return !(cand && t.identifier === cand.id) && t.identifier !== farId; });
  }
  function isFar(t, ts) {
    var last = Module.joystickLast;
    if (!last || farId !== null) return false;
    var d = FAR * mapper(last[7], last[8]).k, any = false;
    for (var i = 0; i < ts.length && i < 3; i++) {
      if (ts[i].identifier === t.identifier) continue;
      any = true;
      if (Math.hypot(ts[i].clientX - t.clientX, ts[i].clientY - t.clientY) <= d) return false;
    }
    return any;
  }
  function settle(ts) {
    if (!cand) return;
    var t = ts.filter(function (x) { return x.identifier === cand.id; })[0];
    var last = Module.joystickLast;
    var slop = last ? TAP_SLOP * last[6] * mapper(last[7], last[8]).k : 0;
    if (t && performance.now() - cand.at <= TAP_MS && Math.hypot(t.clientX - cand.x, t.clientY - cand.y) <= slop) {
      cand.lx = t.clientX;
      cand.ly = t.clientY;
      return;
    }
    // as the engine: it steers from where it last was, this move counts
    var c = cand;
    cand = null;
    refit(steering(ts).map(function (x) { return x.identifier === c.id ? { clientX: c.lx, clientY: c.ly } : x; }));
  }
  function isPen(t) {
    if (t.touchType === 'stylus') return true;
    for (var k in pens) if (Math.abs(pens[k].x - t.clientX) <= 2 && Math.abs(pens[k].y - t.clientY) <= 2) return true;
    return false;
  }
  // and a finger on the on screen keys is theirs
  function fingers(list) { return [].filter.call(list, function (t) { return !isPen(t) && (fwd[t.identifier] || !(t.target && t.target.classList && t.target.closest('.keyctl,.keyswitch,.keystickpad'))); }); }
  function mid(ts) {
    var n = Math.min(2, ts.length), x = 0, y = 0;
    for (var i = 0; i < n; i++) { x += ts[i].clientX; y += ts[i].clientY; }
    return n ? { x: x / n, y: y / n } : null;
  }
  function running() { return !!(land && Module.joystickLast); }
  function refit(ts) {
    var m = mid(ts);
    if (m && now) off = { x: now.x - m.x, y: now.y - m.y };
  }
  // the canvas never sees a finger on a control, so two landing on one (or on one and the picture, together)
  // are handed to the engine from here on: the two finger joystick wins and the control lets go. the stick
  // takes a second finger at any time, one held long and a tap beside it on anything else stay what they are
  var fwd = {}, landedAt = {}, firstAt = 0, TOGETHER_MS = 200, fingersDown = 0;
  ['touchstart', 'touchend', 'touchcancel'].forEach(function (type) {
    window.addEventListener(type, function (e) { fingersDown = e.touches.length; }, { capture: true, passive: true });
  });
  // the first finger of a new touch, ahead of the stick's own press (a touchstart comes after it)
  // no other finger is down anywhere then: what is still held of an earlier one is of a lift that never came
  // (ios cancels the touches of its own three finger gestures, a cancel can go astray). the stick and the keys let
  // go, the engine drops the fingers it still has of the canvas (pointers.cpp freshTouch). ahead of sdl's own
  // pointerdown on the canvas, so before this finger's down
  window.addEventListener('pointerdown', function (e) {
    if (e.pointerType !== 'touch' || !e.isPrimary) return;
    stickLocked = false;
    if (ctl) {
      if (stickId !== null) letGoOf(ctl.stick);
      [ctl.space].concat(ctl.digits, Object.keys(ctl.letters).map(function (n) { return ctl.letters[n]; })).forEach(letGoOf);
    }
    if (Module._bloomoo_touch_fresh) Module._bloomoo_touch_fresh();
  }, { capture: true, passive: true });
  // fingers handed over, and where they landed, of touches no longer down: told lifted, forgotten
  function dropStale(list) {
    var live = {};
    [].forEach.call(list, function (t) { live[t.identifier] = true; });
    Object.keys(landedAt).forEach(function (i) { if (!live[i]) delete landedAt[i]; });
    Object.keys(fwd).forEach(function (i) {
      if (live[i]) return;
      var b = Module.canvas.getBoundingClientRect();
      toEngine(2, { identifier: +i, clientX: b.left + b.width / 2, clientY: b.top + b.height / 2 });
      delete fwd[i];
    });
    if (cand && !live[cand.id]) cand = null;
    if (farId !== null && !live[farId]) farId = null;
  }
  function toEngine(kind, t) {
    var b = Module.canvas.getBoundingClientRect();
    // as sdl gives the canvas's own touches: over the size less one (pointers.cpp takes it back)
    if (Module._bloomoo_finger) Module._bloomoo_finger(kind, t.identifier, (t.clientX - b.left) / Math.max(1, b.width - 1), (t.clientY - b.top) / Math.max(1, b.height - 1));
  }
  function controlOf(t) {
    var h = t.target && t.target.closest && t.target.closest('canvas.keyctl,label.keyswitch,.keystickpad');
    if (h && h.className === 'keystickpad') return ctl.stick;
    return h ? h.keyCtl || h : null;
  }
  function letGoOf(c) {
    if (c === ctl.stick) {
      if (stickId !== null) { stickId = null; stickAt = null; steer(0, 0, 1); paintStick(); }
    } else if (Object.keys(c.down).length) {
      c.down = {};
      send(c.dataset.key, false, BUTTON);
      paintButton(c);
    }
  }
  // in the ring round the stick, not on it, with something of the game's under it (app_main.cpp)
  function ringGivesWay(x, y) {
    if (!ctl || !Module._bloomoo_ring_wants) return false;
    var r = ctl.stick.getBoundingClientRect();
    if (x >= r.left && x < r.right && y >= r.top && y < r.bottom) return false;
    var m = mapper(800, 600);
    return !!Module._bloomoo_ring_wants((x - m.x(0)) / m.k, (y - m.y(0)) / m.k);
  }
  window.addEventListener('touchstart', function (e) {
    dropStale(e.touches);
    var ts = [].filter.call(e.touches, function (t) { return !isPen(t); });
    if (ctl && !stickLocked) [].forEach.call(e.changedTouches, function (t) {
      if (!isPen(t) && controlOf(t) === ctl.stick && ringGivesWay(t.clientX, t.clientY)) {
        fwd[t.identifier] = true;
        toEngine(0, t);
      }
    });
    // where each finger landed: a quick swipe has moved by the time the second one comes
    [].forEach.call(e.changedTouches, function (t) { landedAt[t.identifier] = { x: t.clientX, y: t.clientY, at: e.timeStamp }; });
    if (ts.length === e.changedTouches.length) {
      firstAt = e.timeStamp;
      // a new touch: nothing of an old one that never saw its lift is left
      stickLocked = false;
    }
    if (ts.length !== 2 || !ctl || Object.keys(fwd).length) return;
    var a = controlOf(ts[0]), b = controlOf(ts[1]), together = e.timeStamp - firstAt <= TOGETHER_MS;
    // a touch on a button is the button's, always: only two on the stick itself are the joystick's
    var wins = a && a === b && a === ctl.stick;
    if (!wins) return;
    [[ts[0], a], [ts[1], b]].forEach(function (f) {
      if (!f[1]) return;
      letGoOf(f[1]);
      fwd[f[0].identifier] = true;
      var l = landedAt[f[0].identifier];
      toEngine(0, together && l ? { identifier: f[0].identifier, clientX: l.x, clientY: l.y } : f[0]);
      if (together && l) toEngine(1, f[0]);
    });
    if (Object.keys(fwd).length) twoFingerMode(true);
  }, { capture: true, passive: true });
  window.addEventListener('touchmove', function (e) {
    [].forEach.call(e.changedTouches, function (t) { if (fwd[t.identifier]) toEngine(1, t); });
  }, { capture: true, passive: true });
  ['touchend', 'touchcancel'].forEach(function (type) {
    window.addEventListener(type, function (e) {
      [].forEach.call(e.changedTouches, function (t) {
        delete landedAt[t.identifier];
        if (fwd[t.identifier]) { toEngine(2, t); delete fwd[t.identifier]; }
      });
      if (!e.touches.length) {
        stickLocked = false;
        // the engine never took it as a joystick
        if (!Module.joystickLast) twoFingerMode(false);
      }
    }, { capture: true, passive: true });
  });
  window.addEventListener('touchstart', function (e) {
    var ts = fingers(e.touches);
    if (running()) {
      var fresh = e.changedTouches[0];
      if (fresh && !isPen(fresh) && !cand && isFar(fresh, steering(ts).concat([fresh]))) {
        farId = fresh.identifier;
        return refit(steering(ts));
      }
      if (ts.length === 2 && !cand && fresh && !isPen(fresh)) cand = { id: fresh.identifier, x: fresh.clientX, y: fresh.clientY, lx: fresh.clientX, ly: fresh.clientY, at: performance.now() };
      return refit(steering(ts));
    }
    cand = null;
    farId = null;
    if (ts.length === 2) {
      // on a control the two landed together where they first touched
      land = now = mid(Object.keys(fwd).length ? ts.map(function (t) {
        var l = landedAt[t.identifier];
        return fwd[t.identifier] && l && l.at >= firstAt ? { clientX: l.x, clientY: l.y } : t;
      }) : ts);
      off = { x: 0, y: 0 };
    } else if (ts.length < 2) land = null;
  }, { capture: true, passive: true });
  // three and five finger taps the picture only partly saw, some fingers on the margins or the controls: counted
  // here, over the whole page, among the fingers landing within the tap's time. the game gets none of that touch.
  // all on the picture is gestures.cpp's
  var tapSet = [], TAP_MS = 500;
  // the black around the picture is the game's too (its nearest point there): only the on screen controls are not
  function onPicture(t) { return t.target === Module.canvas; }
  // a mouse or pen pressed on the canvas keeps its moves and its release when it leaves it, as a window's own capture
  window.addEventListener('pointerdown', function (e) {
    if (e.target === Module.canvas && e.pointerType !== 'touch') try { Module.canvas.setPointerCapture(e.pointerId); } catch (x) {}
  }, { capture: true, passive: true });
  function pageGesture(k) { if (Module._bloomoo_page_gesture) Module._bloomoo_page_gesture(k); }
  window.addEventListener('touchstart', function (e) {
    if (Module.saveBoxOpen) { tapSet = []; return; }
    if (tapSet.length && e.timeStamp - tapSet.at0 > TAP_MS) tapSet = [];
    [].forEach.call(e.changedTouches, function (t) {
      if (isPen(t) || tapSet.some(function (f) { return f.id === t.identifier; })) return;
      if (!tapSet.length) { tapSet.at0 = e.timeStamp; tapSet.peak = 0; }
      tapSet.lastAt = e.timeStamp;
      tapSet.push({ id: t.identifier, x: t.clientX, y: t.clientY, canvas: onPicture(t), stick: !!ctl && controlOf(t) === ctl.stick, up: false });
    });
    tapSet.peak = Math.max(tapSet.peak || 0, e.touches.length);
    // landing together, and not two on the picture with one far off: that one is the joystick with its space.
    // one of them on the fixed stick is the three finger tap all the same (the owner's choice): the overlay and
    // nothing else, no joystick of the two on the picture, no space of theirs, the stick lets go until all are up
    var on = tapSet.filter(function (f) { return f.canvas; }).length;
    var onStick = tapSet.some(function (f) { return f.stick; });
    if (tapSet.length >= 3 && on < tapSet.length && e.timeStamp - tapSet.at0 <= 200 && (tapSet.length >= 4 || on < 2 || onStick)) {
      pageGesture(1);
      if (onStick && ctl) {
        letGoOf(ctl.stick);
        stickLocked = true;
      }
    }
  }, { capture: true, passive: true });
  window.addEventListener('touchmove', function (e) {
    // no layout read on every move of every finger: only while a tap is being counted
    if (!tapSet.length) return;
    var b = Module.canvas.getBoundingClientRect(), far = 64 * Math.min(b.width / 800, b.height / 600);
    [].forEach.call(e.changedTouches, function (t) {
      tapSet.forEach(function (f) { if (f.id === t.identifier && Math.hypot(t.clientX - f.x, t.clientY - f.y) > far) tapSet.moved = true; });
    });
  }, { capture: true, passive: true });
  function tapLifted(e) {
    [].forEach.call(e.changedTouches, function (t) {
      tapSet.forEach(function (f) { if (f.id === t.identifier) f.up = true; });
    });
    if (!tapSet.length || tapSet.some(function (f) { return !f.up; })) return;
    var outside = tapSet.some(function (f) { return !f.canvas; }), n = tapSet.length, quick = e.timeStamp - tapSet.at0 <= TAP_MS, moved = tapSet.moved;
    // fingers down at once and landing together, not taps adding up
    var together = tapSet.peak === n && tapSet.lastAt - tapSet.at0 <= 200;
    tapSet = [];
    if (!outside || !quick || !together) return;
    if (n >= 4) pageGesture(4);
    else if (n === 3 && !moved) pageGesture(2);
  }
  window.addEventListener('touchend', tapLifted, { capture: true, passive: true });
  window.addEventListener('touchcancel', tapLifted, { capture: true, passive: true });
  var joyOn = false, joyTouch = false, joyLifted = false;
  function lifted(e) {
    var ts = fingers(e.touches);
    // the tap itself lifting, or another finger before it (then it steers): over either way
    cand = null;
    if (!ts.some(function (t) { return t.identifier === farId; })) farId = null;
    // in the touch's own event, the engine would say it a frame later and out of the gesture
    if (!ts.length && joyOn && joyTouch && !joyLifted && e.type === 'touchend') { joyLifted = true; tick(); }
    if (!ts.length) land = null;
    else if (running()) refit(steering(ts));
  }
  window.addEventListener('touchend', lifted, { capture: true, passive: true });
  window.addEventListener('touchcancel', lifted, { capture: true, passive: true });
  window.addEventListener('touchmove', function (e) {
    var ts = fingers(e.touches);
    settle(ts);
    var st = steering(ts), m = land && mid(st);
    if (m && (running() || ts.length >= 2)) now = { x: m.x + off.x, y: m.y + off.y };
    if (el && el.style.display !== 'none' && Module.joystickLast) Module.joystick.apply(null, Module.joystickLast);
  }, { capture: true, passive: true });

  // the fills at 35% as the whole overlay used to be, each button with a 2px black border at 50%
  var FILL = 0.35, EDGE = 'rgba(0,0,0,.5)';
  function paint() {
    g.globalAlpha = FILL;
    g.fill();
    g.globalAlpha = 1;
    g.lineWidth = 2;
    g.strokeStyle = EDGE;
    g.stroke();
  }
  function tri(ax, ay, bx, by, cx, cy) {
    g.beginPath();
    g.moveTo(ax, ay);
    g.lineTo(bx, by);
    g.lineTo(cx, cy);
    g.closePath();
    paint();
  }

  // the touch screen's keys, in a scene that listens to the keyboard (app_main.cpp, engine/keyuse.h): a
  // stick that takes one finger at the bottom right, space at the bottom left (or the scene's action key there,
  // riwc's SAMOCHODZIK has up), the digits at the top left,
  // the scene's letter keys (rtype's Z and X) next to space, each only when the scene names it. they look like the joystick above, take
  // their own touches, and send what a keyboard sends
  var DZ = 24, DIK = { left: 0xcb, right: 0xcd, up: 0xc8, down: 0xd0, space: 0x39, 1: 2, 2: 3, 3: 4, 4: 5, 5: 6, 6: 7, 7: 8, 8: 9, 9: 10, 0: 11, Z: 0x2c, X: 0x2d };
  var ctl = null, stickAt = null, stickId = null, stickWanted = false, twoFinger = false;
  // from the two finger joystick's start until every finger is up the fixed stick takes nothing
  var stickLocked = false;
  // while two fingers drive the joystick the fixed one is not there
  function twoFingerMode(on) {
    // not while a finger handed over is still down, whatever the engine says
    if (!on && Object.keys(fwd).length) return;
    // the engine says so a frame on: with every finger up by then there is nothing to lock out
    if (on && fingersDown) stickLocked = true;
    if (on === twoFinger) return;
    twoFinger = on;
    if (!ctl) return;
    if (on && stickId !== null) { stickId = null; stickAt = null; steer(0, 0, 1); paintStick(); }
    // a finger on the stick when it goes stays there: display none would lose ios its touch
    put(ctl.stick.style, 'display', stickWanted && (!on || Object.keys(fwd).length) ? 'block' : 'none');
    put(ctl.stick.style, 'visibility', on ? 'hidden' : 'visible');
  }
  function touchScreen() {
    return /[?&]touchkeys/.test(location.search) || (navigator.maxTouchPoints > 0 && matchMedia('(pointer: coarse)').matches);
  }
  // the engine's too: a touch screen's launcher settings have no fullscreen row (gamepicker.cpp)
  Module.touchScreen = touchScreen;
  // the stick and the buttons are each a source of their own (platform/keymerge.h's KeySource): the engine merges
  // them with every other holder of a key, the action button's up and the stick's up among them. nothing is
  // counted here, the stick knows only its own keys
  var STICK = 4, BUTTON = 5;
  function send(name, down, src) { Module._bloomoo_key(DIK[name], down ? 1 : 0, src); }
  var KEY_ORDER = 'QWERTYUIOPASDFGHJKLZXCVBNM';
  var CTL_STYLE = 'position:fixed;z-index:14;touch-action:none;border:0;border-radius:0;display:block;image-rendering:auto;' +
    '-webkit-user-select:none;user-select:none;-webkit-touch-callout:none;-webkit-tap-highlight-color:transparent';
  // ios's long press (selection, callout) stays off them; their pointer events come all the same
  function noLongPress(c) {
    c.addEventListener('touchstart', function (e) { e.preventDefault(); }, { passive: false });
    c.addEventListener('touchmove', function (e) { e.preventDefault(); }, { passive: false });
    c.addEventListener('contextmenu', function (e) { e.preventDefault(); });
    c.addEventListener('selectstart', function (e) { e.preventDefault(); });
  }
  // ios ticks only for a switch a finger really flips, on ios 26 and 27 alike: where there is no vibration api a
  // see-through one lies over the control and takes its touches. its touchstart stays uncancelled so ios flips it
  // at the end of a tap (no tick on the press, or for a hold or drag that ends in no tap); the page's css keeps
  // selection and callout off
  // grow: how much wider all round than the control, in parts of its width
  // ?haptic=off: no switch at all, to tell on a phone whether the switches cost frames
  var noSwitch = /[?&]haptic=off\b/.test(location.search);
  // the launcher's settings (platform/settings.cpp): haptics off is no tick, at once
  var hapticsOn = true, switches = [];
  try { hapticsOn = (JSON.parse(localStorage.getItem('bloomooSettings') || '{}').haptics) !== 0; } catch (e) {}
  window.addEventListener('bloomoo-settings', function (e) {
    hapticsOn = e.detail.haptics !== 0;
    switches.forEach(function (f) { f(); });
  });
  function touchTarget(c, grow) {
    if (navigator.vibrate || noSwitch) {
      noLongPress(c);
      return c;
    }
    var l = document.createElement('label'), i = document.createElement('input');
    l.keyCtl = c;
    l.className = 'keyswitch';
    // a layer of its own, contained: the switch flipping (ios animates it) redraws nothing else
    l.style.cssText = 'position:fixed;z-index:15;touch-action:none;display:none;overflow:hidden;contain:strict;will-change:transform;-webkit-tap-highlight-color:transparent;-webkit-user-select:none;user-select:none;-webkit-touch-callout:none';
    i.type = 'checkbox';
    i.setAttribute('switch', '');
    i.tabIndex = -1;
    i.className = 'keyswitch';
    i.style.cssText = 'position:absolute;left:0;top:0;width:100%;height:100%;margin:0;opacity:0;touch-action:none;-webkit-tap-highlight-color:transparent;-webkit-user-select:none;user-select:none;-webkit-touch-callout:none';
    l.appendChild(i);
    l.addEventListener('click', function (e) {
      e.stopPropagation();
      if (e.target === i) i.blur();
    });
    // ios makes no click for a finger lifting while another is down, so no flip of its own. a last try from here
    l.addEventListener('touchend', function (e) { if (e.touches.length) i.click(); });
    // after the first move: a tap it never touches, a drag does not scroll or wait
    l.addEventListener('touchmove', function (e) { e.preventDefault(); }, { passive: false });
    l.addEventListener('contextmenu', function (e) { e.preventDefault(); });
    l.addEventListener('selectstart', function (e) { e.preventDefault(); });
    // off: the switch itself takes no touch (nothing flips, nothing ticks), its label still does
    function quiet() { put(i.style, 'pointerEvents', hapticsOn ? '' : 'none'); }
    switches.push(quiet);
    quiet();
    // the switch's layer is written only when the control's place or display really changed
    function follow() {
      var f = c.style, t = l.style, m = grow ? parseFloat(f.width) * grow : 0;
      put(t, 'left', m ? (parseFloat(f.left) - m) + 'px' : f.left);
      put(t, 'top', m ? (parseFloat(f.top) - m) + 'px' : f.top);
      put(t, 'width', m ? (parseFloat(f.width) + 2 * m) + 'px' : f.width);
      put(t, 'height', m ? (parseFloat(f.height) + 2 * m) + 'px' : f.height);
      put(t, 'transform', f.transform);
      put(t, 'display', f.display);
    }
    new MutationObserver(follow).observe(c, { attributes: true, attributeFilter: ['style'] });
    var gone = c.remove;
    c.remove = function () { l.remove(); switches.splice(switches.indexOf(quiet), 1); gone.call(c); };
    follow();
    document.documentElement.appendChild(l);
    return l;
  }
  function button(name, label, round) {
    var c = document.createElement('canvas');
    c.className = 'keyctl';
    c.dataset.key = name;
    c.style.cssText = CTL_STYLE;
    c.label = label;
    c.round = round;
    c.down = {};
    function press(e) {
      e.preventDefault();
      try { e.currentTarget.setPointerCapture(e.pointerId); } catch (x) {}
      if (Object.keys(c.down).length === 0) { send(c.dataset.key, true, BUTTON); tick(e); }
      c.down[e.pointerId] = 1;
      paintButton(c);
    }
    function lift(e) {
      if (!c.down[e.pointerId]) return;
      delete c.down[e.pointerId];
      if (Object.keys(c.down).length === 0) {
        send(c.dataset.key, false, BUTTON);
        if (e.type === 'pointerup') tick(e);
      }
      paintButton(c);
    }
    document.documentElement.appendChild(c);
    var hit = touchTarget(c);
    hit.addEventListener('pointerdown', press);
    hit.addEventListener('pointerup', lift);
    hit.addEventListener('pointercancel', lift);
    return c;
  }
  // an inline style written only when it changes: a write of the same value still sends the browser through
  // style again, and the controls' observers (touchTarget's follow) with it
  function put(st, k, v) { if (st[k] !== v) st[k] = v; }
  // true when the canvas was made anew (it is blank then)
  function sized(c, side) {
    var n = Math.round(side * (window.devicePixelRatio || 1));
    put(c.style, 'width', side + 'px');
    put(c.style, 'height', side + 'px');
    c.side = side;
    if (c.width === n && c.height === n) return false;
    c.width = c.height = n;
    return true;
  }
  // tri and paint draw through g: each painter sets it to its own canvas and puts the one before back, so a
  // painter called from inside another (paintStick from Module.joystick's twoFingerMode) never draws there
  function paintButton(c) {
    var was = g;
    try { paintButtonOn(c); } finally { g = was; }
  }
  function paintButtonOn(c) {
    var q = c.getContext('2d'), dpr = window.devicePixelRatio || 1, s = c.side;
    g = q;
    q.setTransform(dpr, 0, 0, dpr, 0, 0);
    q.clearRect(0, 0, s, s);
    q.beginPath();
    if (c.round) q.arc(s / 2, s / 2, s / 2 - 2, 0, 2 * Math.PI);
    else q.rect(2, 2, s - 4, s - 4);
    q.fillStyle = Object.keys(c.down).length ? '#fff' : '#48484a';
    paint();
    // the action button as up (Module.keyControls' action): an up arrow where space has no label
    if (c === (ctl && ctl.space) && c.dataset.key === 'up') {
      q.fillStyle = 'rgba(255,255,255,.5)';
      q.beginPath();
      q.moveTo(s / 2, s * 0.32);
      q.lineTo(s * 0.68, s * 0.62);
      q.lineTo(s * 0.32, s * 0.62);
      q.closePath();
      q.fill();
    }
    if (c.label) {
      q.fillStyle = 'rgba(255,255,255,.5)';
      q.font = Math.round(s * 0.3) + 'px Lato,system-ui,sans-serif';
      q.textAlign = 'center';
      q.textBaseline = 'middle';
      q.fillText(c.label, s / 2, s / 2);
    }
  }
  function paintStick() {
    var was = g;
    try { paintStickOn(); } finally { g = was; }
  }
  function paintStickOn() {
    var c = ctl.stick, q = c.getContext('2d'), dpr = window.devicePixelRatio || 1, side = c.side, r = side / 2, k = side / (2 * BASE * DZ);
    g = q;
    var dz = DZ * k;
    q.setTransform(dpr, 0, 0, dpr, r * dpr, r * dpr);
    q.clearRect(-r, -r, side, side);
    q.fillStyle = '#2c2c2e';
    q.beginPath();
    q.arc(0, 0, dz, 0, 2 * Math.PI);
    q.globalAlpha = FILL;
    q.fill();
    q.globalAlpha = 1;
    // its own keys only: a button holding the same key (the action button's up) lights nothing here
    var a = 0.55 * dz, e = r - 0.25 * dz, h = e - a, lit = '#fff', dim = '#48484a', held = ctl.dir;
    q.fillStyle = held.left ? lit : dim; tri(-e, 0, -h, -a, -h, a);
    q.fillStyle = held.right ? lit : dim; tri(e, 0, h, -a, h, a);
    q.fillStyle = held.up ? lit : dim; tri(0, -e, -a, -h, a, -h);
    q.fillStyle = held.down ? lit : dim; tri(0, e, -a, h, a, h);
    var kr = KNOB * dz, lim = r - kr - 2;
    var kx = stickAt ? Math.max(-lim, Math.min(lim, stickAt.x)) : 0, ky = stickAt ? Math.max(-lim, Math.min(lim, stickAt.y)) : 0;
    q.fillStyle = stickAt && (held.left || held.right || held.up || held.down) ? '#fff' : '#8e8e93';
    q.beginPath();
    q.rect(kx - kr, ky - kr, 2 * kr, 2 * kr);
    paint();
    var keys = String((held.left ? 1 : 0) | (held.right ? 2 : 0) | (held.up ? 4 : 0) | (held.down ? 8 : 0));
    if (c.dataset.keys !== keys) c.dataset.keys = keys;
    // for the tests: where the knob is drawn, from the middle
    c.knob = [kx, ky];
  }
  // eight sectors past the dead zone, as gestures.cpp's joystick
  // the shortest tick a finger can feel. the vibration api where there is one; ios has none, its tick is the
  // real switch over each control (touchTarget), flipped by ios itself at the end of a tap
  Module.haptic = function () { if (navigator.vibrate && hapticsOn) navigator.vibrate(5); };
  function tick(e) { if (!e || e.pointerType === 'touch') Module.haptic(); }
  function steer(dx, dy, dz) {
    var want = {}, t = Module._bloomoo_diagonal_tan();
    if (Math.hypot(dx, dy) > dz) {
      want.left = dx < 0 && Math.abs(dx) > t * Math.abs(dy);
      want.right = dx > 0 && Math.abs(dx) > t * Math.abs(dy);
      want.up = dy < 0 && Math.abs(dy) > t * Math.abs(dx);
      want.down = dy > 0 && Math.abs(dy) > t * Math.abs(dx);
    }
    ['left', 'right', 'up', 'down'].forEach(function (n) {
      if (!!want[n] !== !!ctl.dir[n]) {
        ctl.dir[n] = !!want[n];
        send(n, !!want[n], STICK);
      }
    });
  }
  function makeControls() {
    ctl = { dir: {}, buttons: [] };
    var st = ctl.stick = document.createElement('canvas');
    st.className = 'keyctl';
    st.id = 'keystick';
    st.style.cssText = CTL_STYLE;
    // measured from the stick's middle, like a real one. a press alone gives one direction, the side it
    // landed on: never two keys. two keys (a diagonal) only once the finger has moved
    var press = null, dragged = false, SLOP = 10;
    // the stick's box, read once a press (it does not move under a finger): reading it on every move after the
    // knob is painted made the browser lay the page out again for each one
    var box = null;
    function centre(e) {
      var b = box || st.getBoundingClientRect();
      return { x: e.clientX - b.left - b.width / 2, y: e.clientY - b.top - b.height / 2 };
    }
    function single(c) {
      return Math.abs(c.x) >= Math.abs(c.y) ? { x: c.x, y: 0 } : { x: 0, y: c.y };
    }
    // a swipe: the first move past the slop comes this soon after the press
    var SWIPE_MS = 200, swipe = false;
    function moved(e) {
      if (e.pointerId !== stickId || stickLocked) return;
      var mv = { x: e.clientX - press.x, y: e.clientY - press.y }, dz = st.side / (2 * BASE);
      if (!dragged && Math.hypot(mv.x, mv.y) > SLOP) {
        dragged = true;
        // decided once, as the drag starts: a quick one going back against the arrow it landed on goes by its
        // movement from the press, so a swipe down that landed on the up arrow is down at once. a finger held
        // and then moved goes by where it is, like every other drag
        swipe = e.timeStamp - press.at <= SWIPE_MS && mv.x * press.dir.x + mv.y * press.dir.y < 0;
      }
      // the knob is where the finger is, always
      stickAt = centre(e);
      if (swipe) steer(mv.x, mv.y, SLOP);
      // a held key lets go only inside half the dead zone: the drag starting moves no key
      else if (dragged) steer(stickAt.x, stickAt.y, dz * (ctl.dir.left || ctl.dir.right || ctl.dir.up || ctl.dir.down ? 0.5 : 1));
      else {
        var one = single(stickAt);
        // a press has half the dead zone, a tap off the middle is meant as a direction
        steer(one.x, one.y, dz * 0.5);
      }
      paintStick();
    }
    document.documentElement.appendChild(st);
    // a finger just off the stick still counts, in a ring 1.5 times its size: with a native switch that switch is
    // made wider (a tick there too), else a pad lies under the stick. other controls lie over it
    var RING = 0.25, hit = touchTarget(st, RING), targets = [hit];
    if (hit === st) {
      var pad = document.createElement('div');
      pad.className = 'keystickpad';
      pad.style.cssText = 'position:fixed;z-index:13;touch-action:none;display:none;-webkit-user-select:none;user-select:none;-webkit-touch-callout:none;-webkit-tap-highlight-color:transparent';
      noLongPress(pad);
      document.documentElement.appendChild(pad);
      var padFollow = function () {
        var f = st.style, t = pad.style, m = parseFloat(f.width) * RING;
        t.left = (parseFloat(f.left) - m) + 'px';
        t.top = (parseFloat(f.top) - m) + 'px';
        t.width = (parseFloat(f.width) + 2 * m) + 'px';
        t.height = (parseFloat(f.height) + 2 * m) + 'px';
        t.display = f.display;
      };
      new MutationObserver(padFollow).observe(st, { attributes: true, attributeFilter: ['style'] });
      targets.push(pad);
    }
    function both(type, f) { targets.forEach(function (t) { t.addEventListener(type, f); }); }
    both('pointerdown', function (e) {
      e.preventDefault();
      if (stickId !== null || stickLocked) return;
      // the ring gives way to what the game has under the finger; the touchstart hands that finger over
      if (ringGivesWay(e.clientX, e.clientY)) { tick(e); return; }
      stickId = e.pointerId;
      box = st.getBoundingClientRect();
      press = { x: e.clientX, y: e.clientY, at: e.timeStamp, dir: single(centre(e)) };
      dragged = swipe = false;
      try { e.currentTarget.setPointerCapture(e.pointerId); } catch (x) {}
      moved(e);
      tick(e);
    });
    both('pointermove', moved);
    function up(e) {
      if (e.pointerId !== stickId) return;
      stickId = null;
      box = null;
      stickAt = null;
      steer(0, 0, 1);
      paintStick();
      if (e.type === 'pointerup') tick(e);
    }
    both('pointerup', up);
    both('pointercancel', up);
    ctl.space = button('space', '', true);
    ctl.digits = '1234567890'.split('').map(function (n) { return button(n, n, false); });
    ctl.letters = {};
    window.addEventListener('resize', replace);
    window.addEventListener('orientationchange', replace);
  }
  // one margin, mirrored, from the physical edges of what is visible: the stick's right edge and the left
  // edge of everything else, twice what the rest asks for (the owner's choice). a side bar too narrow to hold the keys doesn't count, they go on the picture
  // just inside it; the notch only where it is, on the left when the phone lies that way. the top and
  // bottom keep the safe area. asked every frame (ios settles sizes and insets late), moved on a change
  var GAP = 12, placed = '';
  function layout() {
    var vv = window.visualViewport, ins = Module.safeInsets || [0, 0, 0, 0];
    var app = document.documentElement.hasAttribute('data-app');
    var w = Module.viewW || innerWidth, h = Module.viewH || innerHeight;
    var x = !app && vv ? vv.offsetLeft : 0, y = !app && vv ? vv.offsetTop : 0;
    var k = Math.min(w / 800, h / 600), side = Math.max(96, Math.round(2 * BASE * DZ * k));
    var round = Math.max(56, Math.round(side / 2)), key = Math.max(36, Math.round(side * 0.3));
    side = Math.round(side * 1.15);  // the stick alone, the two finger one has its own size
    var bar = (w - 800 * k) / 2;
    var angle = screen.orientation && typeof screen.orientation.angle === 'number' ? screen.orientation.angle : ((window.orientation || 0) + 360) % 360;
    // 90: the top of the phone to the left, and the notch with it. -90 / 270: to the right
    var notch = angle === 270 ? 0 : ins[0];
    var margin = 2 * Math.round(GAP + Math.max(notch, bar < round + 2 * GAP ? bar : 0));
    return { left: x + margin, right: x + w - margin, top: y + ins[1] + GAP, bottom: y + h - ins[3] - GAP, side: side, round: round, key: key, margin: margin };
  }
  function placeControls() {
    if (!ctl) return;
    var v = layout(), dpr = window.devicePixelRatio || 1, side = v.side, round = v.round, key = v.key;
    var left = v.left, top = v.top, right = v.right, bottom = v.bottom;
    placed = [left, top, right, bottom, side, dpr].join();
    sized(ctl.stick, side);
    put(ctl.stick.style, 'left', right - side + 'px');
    put(ctl.stick.style, 'top', bottom - side + 'px');
    paintStick();
    // space and the letter keys: from the same left edge, their middle 2 below the stick's
    var middle = bottom - side / 2 + 2, rowTop = middle - round / 2, n = 0;
    if (sized(ctl.space, round)) paintButton(ctl.space);
    put(ctl.space.style, 'left', left + 'px');
    put(ctl.space.style, 'top', rowTop + 'px');
    if (ctl.space.style.display !== 'none') n = 1;
    // the ones shown, side by side
    var shown = 0;
    ctl.digits.forEach(function (b) {
      if (sized(b, key)) paintButton(b);
      if (b.style.display === 'none') return;
      var i = shown++;
      put(b.style, 'left', left + i * (key + 6) + 'px');
      put(b.style, 'top', top + 'px');
    });
    // as on a keyboard, after space
    Object.keys(ctl.letters).sort(function (p, q) {
      return KEY_ORDER.indexOf(p.toUpperCase()) - KEY_ORDER.indexOf(q.toUpperCase());
    }).forEach(function (l) {
      var b = ctl.letters[l];
      if (sized(b, round)) paintButton(b);
      put(b.style, 'left', left + n++ * (round + 8) + 'px');
      put(b.style, 'top', rowTop + 'px');
    });
  }
  // again only when something moved: ios sends resizes (and the page's settle its own) for much else
  function replace() {
    if (!ctl) return;
    var v = layout();
    if ([v.left, v.top, v.right, v.bottom, v.side, window.devicePixelRatio || 1].join() !== placed) placeControls();
  }
  var measure = Module.measure;
  Module.measure = function () {
    if (measure) measure();
    replace();
  };
  // a game over: what its fingers left behind goes with it, the lifts may never come (its canvas is gone)
  Module.touchReset = function () {
    var ids = Object.keys(fwd);
    ids.forEach(function (i) { delete fwd[i]; });
    Object.keys(landedAt).forEach(function (i) { delete landedAt[i]; });
    tapSet = [];
    land = now = null;
    cand = null;
    farId = null;
    stickLocked = false;
    twoFinger = false;
    stickId = null;
    stickAt = null;
    if (ctl) {
      ctl.dir = {};
      put(ctl.stick.style, 'visibility', 'visible');
      paintStick();
    }
  };
  // only what the scene names (app_main.cpp, engine/keyuse.h). action: the dinput code space's button presses
  // instead, 0 for space (GameProfile::touchActionKey: riwc's SAMOCHODZIK drives with up)
  Module.keyControls = function (stick, space, digits, letters, action) {
    if (!touchScreen()) return;
    if (!ctl) {
      if (!stick && !space && !digits) return;
      makeControls();
    }
    function letGo(c) {
      if (c.down && Object.keys(c.down).length) { c.down = {}; send(c.dataset.key, false, BUTTON); }
    }
    if (!stick && stickId !== null) { stickId = null; stickAt = null; steer(0, 0, 1); }
    stickWanted = !!stick;
    put(ctl.stick.style, 'display', stick && !twoFinger ? 'block' : 'none');
    var act = 'space';
    Object.keys(DIK).forEach(function (n) { if (action && DIK[n] === action) act = n; });
    if (!space || ctl.space.dataset.key !== act) letGo(ctl.space);
    if (ctl.space.dataset.key !== act) {
      ctl.space.dataset.key = act;
      if (ctl.space.side) paintButton(ctl.space);
    }
    put(ctl.space.style, 'display', space ? 'block' : 'none');
    ctl.digits.forEach(function (c) {
      var on = digits.indexOf(c.dataset.key) >= 0;
      if (!on) letGo(c);
      put(c.style, 'display', on ? 'block' : 'none');
    });
    Object.keys(ctl.letters).forEach(function (n) {
      if (letters.indexOf(n) < 0) { letGo(ctl.letters[n]); ctl.letters[n].remove(); delete ctl.letters[n]; }
    });
    letters.split('').forEach(function (n) { if (DIK[n] && !ctl.letters[n]) ctl.letters[n] = button(n, n.toLowerCase(), true); });
    placeControls();
  };

  Module.joystick = function (on, ox, oy, x, y, keys, dead, gw, gh) {
    if (!el) make();
    // a finger still on the fixed stick as the joystick starts: twoFingerMode lets it go and paints the stick.
    // before that drawing went on in the stick's canvas, the joystick's arrows over the stick's own (and the
    // joystick's own canvas left blank), seen once the stick came back
    twoFingerMode(!!on);
    // the on screen keys paint through g too
    g = el.getContext('2d');
    // the engine calls this inside its frame: the tick comes right after it
    if (!!on !== joyOn) {
      joyOn = !!on;
      if (on) {
        joyTouch = !!land;
        joyLifted = false;
        if (joyTouch) setTimeout(tick);
      } else if (joyTouch && !joyLifted) setTimeout(tick);
    }
    if (!on) {
      Module.joystickLast = null;
      put(el.style, 'display', 'none');
      return;
    }
    Module.joystickLast = [on, ox, oy, x, y, keys, dead, gw, gh];
    // the engine's game pixels only when no touch was seen (a mouse driven test); a game pixel
    // is a whole one wherever the finger fell in it, so then measure from its middle
    var m = mapper(gw, gh), dpr = window.devicePixelRatio || 1;
    var cx = land ? land.x : m.x(ox + 0.5), cy = land ? land.y : m.y(oy + 0.5);
    var dz = dead * m.k, r = BASE * dz, kr = KNOB * dz;
    var side = Math.ceil(2 * r);
    if (el.width !== Math.round(side * dpr)) {
      el.width = el.height = Math.round(side * dpr);
      el.style.width = el.style.height = side + 'px';
    }
    put(el.style, 'transform', 'translate(' + (cx - side / 2) + 'px, ' + (cy - side / 2) + 'px)');
    g.setTransform(dpr, 0, 0, dpr, side * dpr / 2, side * dpr / 2);
    g.clearRect(-r, -r, 2 * r, 2 * r);
    // no background: only the dead zone and the buttons are drawn, each with its border
    // the dead zone: past this circle the keys go down
    g.fillStyle = '#2c2c2e';
    g.beginPath();
    g.arc(0, 0, dz, 0, 2 * Math.PI);
    g.globalAlpha = FILL;
    g.fill();
    g.globalAlpha = 1;
    // the four arrows at the edges, lit while their key is held
    var a = 0.55 * dz, e = r - 0.25 * dz, h = e - a;
    var lit = '#fff', dim = '#48484a';
    g.fillStyle = keys & 1 ? lit : dim; tri(-e, 0, -h, -a, -h, a);
    g.fillStyle = keys & 2 ? lit : dim; tri(e, 0, h, -a, h, a);
    g.fillStyle = keys & 4 ? lit : dim; tri(0, -e, -a, -h, a, -h);
    g.fillStyle = keys & 8 ? lit : dim; tri(0, e, -a, h, a, h);
    // the knob at the midpoint now, kept inside the base
    var lim = r - kr - 2;  // room for its border
    var kx = Math.max(-lim, Math.min(lim, (land ? now.x : m.x(x + 0.5)) - cx));
    var ky = Math.max(-lim, Math.min(lim, (land ? now.y : m.y(y + 0.5)) - cy));
    g.fillStyle = keys ? '#fff' : '#8e8e93';
    g.beginPath();
    g.rect(kx - kr, ky - kr, 2 * kr, 2 * kr);
    paint();
    put(el.style, 'display', '');
    if (el.dataset.keys !== String(keys)) el.dataset.keys = keys;
  };
})();
