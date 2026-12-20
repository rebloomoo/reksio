// the save box: a five finger tap (gestures.cpp -> Module.showSaveBox) or escape (esckey.h) opens it over the game,
// which holds while it is open (app_main.cpp reads Module.saveBoxOpen like a hidden page).
// "download save" packs the save folder into a .zip, "load save" puts one back and reloads.
// "save state" / "load state" are the semantic state (the engine's own save, state.json +
// state.bin, the same file the desktop loads), in every game: "save state" puts a state into a slot of this browser
// (indexeddb bloomoo-states-<game>: it stays over a reload, a restart and a new build), the slots are listed under
// the buttons with load, download and delete, "load state" loads the newest; held down (600 ms), "save state" also
// downloads the new slot's zip and "load state" loads a state's zip from a file. a load ends the running game and
// starts it again from the state (app_main.cpp, Module.semStateIn); the save folder is never touched by them.
// a memory image's zip of an older build (state.json + memory.bin) is refused in the format's words (OLD_IMAGE)
// the zip code also runs under node (tests/web/saves_test.js)
(function () {
  'use strict';

  // zip, the plain kind: no zip64, no encryption, stored or deflated entries
  var CRC = (function () {
    var t = new Uint32Array(256);
    for (var n = 0; n < 256; n++) {
      var c = n;
      for (var k = 0; k < 8; k++) c = c & 1 ? 0xedb88320 ^ (c >>> 1) : c >>> 1;
      t[n] = c >>> 0;
    }
    return t;
  })();
  function crc32(b) {
    var c = 0xffffffff;
    for (var i = 0; i < b.length; i++) c = CRC[(c ^ b[i]) & 255] ^ (c >>> 8);
    return (c ^ 0xffffffff) >>> 0;
  }

  // limits for a file being loaded: saves are small, a zip far past these is not one
  var MAX_ENTRIES = 4096;
  var MAX_FILE = 32 << 20;
  var MAX_TOTAL = 128 << 20;
  // a state file's biggest entry: an older build's memory image (the engine's whole memory, up to -sMAXIMUM_MEMORY)
  // is read this far to be refused in its own words
  var MAX_STATE = 512 << 20;

  function streamAll(bytes, stream, limit) {
    var w = stream.writable.getWriter();
    w.write(bytes).catch(function () {});
    w.close().catch(function () {});
    var r = stream.readable.getReader(), parts = [], got = 0;
    return (function pump() {
      return r.read().then(function (x) {
        if (x.done) {
          var out = new Uint8Array(got), o = 0;
          parts.forEach(function (p) { out.set(p, o); o += p.length; });
          return out;
        }
        got += x.value.length;
        if (limit >= 0 && got > limit) {
          r.cancel().catch(function () {});
          throw new Error('bigger than it says');
        }
        parts.push(x.value);
        return pump();
      });
    })();
  }
  function deflateRaw(bytes) {
    if (typeof CompressionStream === 'undefined') return Promise.resolve(null);
    try {
      return streamAll(bytes, new CompressionStream('deflate-raw'), -1).catch(function () { return null; });
    } catch (e) {
      return Promise.resolve(null);  // no deflate-raw in this browser: stored
    }
  }
  function inflateRaw(bytes, size) {
    // web/inflate.js where the browser has no DecompressionStream
    var ds = typeof self !== 'undefined' && self.bloomooInflater ? self.bloomooInflater() : typeof DecompressionStream !== 'undefined' ? new DecompressionStream('deflate-raw') : null;
    if (!ds) return Promise.reject(new Error('this browser cannot unpack compressed zips'));
    return streamAll(bytes, ds, size);
  }

  function dosTime(d) {
    if (!(d instanceof Date) || isNaN(d) || d.getFullYear() < 1980) d = new Date(1980, 0, 1);
    return {
      time: (d.getHours() << 11) | (d.getMinutes() << 5) | (d.getSeconds() >> 1),
      date: ((d.getFullYear() - 1980) << 9) | ((d.getMonth() + 1) << 5) | d.getDate(),
    };
  }

  // entries [{name, data: Uint8Array, date}] -> Promise<Uint8Array>; deflated where that is
  // smaller and the browser can, stored otherwise
  function writeZip(entries, opts) {
    var deflate = !opts || opts.deflate !== false;
    var enc = new TextEncoder();
    return Promise.all(entries.map(function (e) {
      return (deflate && e.data.length > 0 ? deflateRaw(e.data) : Promise.resolve(null)).then(function (z) {
        var stored = !z || z.length >= e.data.length;
        return { name: enc.encode(e.name), data: e.data, body: stored ? e.data : z, method: stored ? 0 : 8,
          crc: crc32(e.data), t: dosTime(e.date) };
      });
    })).then(function (list) {
      var size = 22;
      list.forEach(function (f) { size += 30 + f.name.length + f.body.length + 46 + f.name.length; });
      var out = new Uint8Array(size), v = new DataView(out.buffer), o = 0;
      function u16(x) { v.setUint16(o, x, true); o += 2; }
      function u32(x) { v.setUint32(o, x >>> 0, true); o += 4; }
      function bytes(b) { out.set(b, o); o += b.length; }
      list.forEach(function (f) {
        f.offset = o;
        u32(0x04034b50); u16(20); u16(0x0800); u16(f.method); u16(f.t.time); u16(f.t.date);
        u32(f.crc); u32(f.body.length); u32(f.data.length); u16(f.name.length); u16(0);
        bytes(f.name); bytes(f.body);
      });
      var cd = o;
      list.forEach(function (f) {
        // made by unix (3), plain rw-r--r-- files
        u32(0x02014b50); u16(0x031e); u16(20); u16(0x0800); u16(f.method); u16(f.t.time); u16(f.t.date);
        u32(f.crc); u32(f.body.length); u32(f.data.length); u16(f.name.length); u16(0); u16(0);
        u16(0); u16(0); u32((0x81a4 << 16) >>> 0); u32(f.offset);
        bytes(f.name);
      });
      var cdSize = o - cd;
      u32(0x06054b50); u16(0); u16(0); u16(list.length); u16(list.length); u32(cdSize); u32(cd); u16(0);
      return out;
    });
  }

  // Uint8Array -> Promise<[{name, data, dir}]>, every entry checked against its crc; throws
  // an Error with a message for the box on anything broken or odd. maxFile: a bigger limit per file
  function readZip(buf, maxFile) {
    var maxOne = maxFile || MAX_FILE, maxAll = Math.max(MAX_TOTAL, maxOne + MAX_FILE);
    return Promise.resolve().then(function () {
      if (!(buf instanceof Uint8Array)) buf = new Uint8Array(buf);
      var v = new DataView(buf.buffer, buf.byteOffset, buf.byteLength), n = buf.length;
      var bad = function (why) { throw new Error('not a usable zip file (' + why + ')'); };
      if (n < 22) bad('too short');
      var eocd = -1;
      for (var i = n - 22; i >= Math.max(0, n - 22 - 65535); i--)
        if (v.getUint32(i, true) === 0x06054b50 && i + 22 + v.getUint16(i + 20, true) <= n) { eocd = i; break; }
      if (eocd < 0) bad('no end record, cut short?');
      var count = v.getUint16(eocd + 10, true), cdSize = v.getUint32(eocd + 12, true), cdOff = v.getUint32(eocd + 16, true);
      if (v.getUint16(eocd + 4, true) || v.getUint16(eocd + 6, true)) bad('split archive');
      if (count === 0xffff || cdSize === 0xffffffff || cdOff === 0xffffffff) bad('zip64');
      if (count > MAX_ENTRIES) bad('too many files');
      if (cdOff + cdSize > eocd) bad('directory out of place');
      var dec = new TextDecoder('utf-8'), list = [], o = cdOff, total = 0;
      for (var k = 0; k < count; k++) {
        if (o + 46 > cdOff + cdSize || v.getUint32(o, true) !== 0x02014b50) bad('damaged directory');
        var flags = v.getUint16(o + 8, true), method = v.getUint16(o + 10, true), crc = v.getUint32(o + 16, true);
        var csize = v.getUint32(o + 20, true), size = v.getUint32(o + 24, true);
        var nl = v.getUint16(o + 28, true), xl = v.getUint16(o + 30, true), cl = v.getUint16(o + 32, true);
        var lo = v.getUint32(o + 42, true);
        if (o + 46 + nl + xl + cl > cdOff + cdSize) bad('damaged directory');
        var name = dec.decode(buf.subarray(o + 46, o + 46 + nl));
        o += 46 + nl + xl + cl;
        if (flags & 1) bad('encrypted');
        if (method !== 0 && method !== 8) bad('unknown compression');
        if (size > maxOne || csize > maxOne) bad('a file is too big');
        total += size;
        if (total > maxAll) bad('too big');
        if (method === 0 && csize !== size) bad('damaged entry');
        if (lo + 30 > cdOff || v.getUint32(lo, true) !== 0x04034b50) bad('damaged entry');
        var start = lo + 30 + v.getUint16(lo + 26, true) + v.getUint16(lo + 28, true);
        if (start + csize > cdOff) bad('cut short');
        list.push({ name: name, method: method, crc: crc, size: size, body: buf.subarray(start, start + csize) });
      }
      return Promise.all(list.map(function (e) {
        var dir = /\/$/.test(e.name);
        var got = e.method === 0 ? Promise.resolve(e.body) : inflateRaw(e.body, e.size);
        return got.then(function (d) {
          if (d.length !== e.size || crc32(d) !== e.crc) throw new Error('crc');
          return { name: e.name, data: d, dir: dir };
        }, function () { throw new Error('crc'); }).catch(function () { bad('damaged data in ' + e.name); });
      }));
    });
  }

  // a path inside the save folder, or null for one that would leave it
  function safePath(name) {
    var p = name.replace(/\\/g, '/');
    if (/^\//.test(p) || /^[a-zA-Z]:/.test(p) || /[\0-\x1f]/.test(p)) return null;
    var parts = p.split('/').filter(function (s) { return s !== '' && s !== '.'; });
    if (!parts.length || parts.some(function (s) { return s === '..' || /:/.test(s); })) return null;
    return parts.join('/');
  }
  // macos adds these when it zips a folder
  function junk(path) {
    var base = path.split('/').pop();
    return /^__MACOSX(\/|$)/.test(path) || base === '.DS_Store' || /^\._/.test(base) || base === 'Thumbs.db';
  }
  // a file in each zip saying which game it is from (older zips, all rikn's, have none)
  var MARK = '.bloomoo-game';
  // a game's zip's play record beside the mark (savezip.h kPlay): "played=<seconds>" and
  // "lastPlayed=<unix seconds>" lines. an older page loads such a zip as before, the file then lies unused in the store
  var PLAY = '.bloomoo-play';
  // a game's state slots in its zip and in all data (savezip.h kStates): .bloomoo-states/<name>.zip
  // beside the saves (all data: saves/<game>/.bloomoo-states/), each slot's zip as it is, named by its saved time
  // (stateFileName). the folder's own entry is always there: a load replaces the slots, by none too; a zip of before
  // (no such entry) leaves them. an older reader loads such a zip as before, the states then lie unused in the store
  var STATES = '.bloomoo-states';
  function notASave(p) { return p === PLAY || p === STATES || p.indexOf(STATES + '/') === 0; }
  function stateSlotName(n) { return /^[^./][^/]*\.zip$/.test(n); }
  // {has, files: [{path, data}]} of the slots under prefix ('' a game's zip, 'saves/<key>/' all data)
  function statesOf(entries, prefix) {
    var dir = prefix + STATES, head = dir + '/', out = { has: false, files: [] };
    entries.forEach(function (e) {
      var p = safePath(e.name);
      if (p === dir) { if (e.dir) out.has = true; return; }
      if (p && p.indexOf(head) === 0 && !e.dir && stateSlotName(p.slice(head.length))) out.files.push({ path: p.slice(head.length), data: e.data });
    });
    if (out.files.length) out.has = true;
    return out;
  }
  function stateEntries(prefix, files, date) {
    return [{ name: prefix + STATES + '/', data: new Uint8Array(0), date: date }].concat((files || []).map(function (f) {
      return { name: prefix + STATES + '/' + f.path, data: f.data, date: f.date || date };
    }));
  }
  // "YYYY-MM-DD_HH-MM-SS" of unix seconds, local (stateslots.h stamp), and the names of slots saved then, oldest first
  // (stateslots.h freeName): "<game>-state-<that>.zip", a second in the same second "<game>-state-<that>_2.zip"; games
  // the game's key of each (state.json's game), or one key for all, '' or none rikn
  function stateStamp(unix) {
    function p(x) { return (x < 10 ? '0' : '') + x; }
    var d = new Date((unix > 0 ? unix : Date.now() / 1000) * 1000);
    return d.getFullYear() + '-' + p(d.getMonth() + 1) + '-' + p(d.getDate()) + '_' + p(d.getHours()) + '-' + p(d.getMinutes()) + '-' + p(d.getSeconds());
  }
  function stateFileNames(savedAts, games) {
    var taken = {};
    return savedAts.map(function (t, i) {
      var g = (Array.isArray(games) ? games[i] : games) || 'rikn';
      var base = g + '-state-' + stateStamp(t), n = base + '.zip';
      for (var k = 2; taken[n]; k++) n = base + '_' + k + '.zip';
      taken[n] = 1;
      return n;
    });
  }
  // {seconds, last} of a zip's play record, null for none or one that does not read
  function playOf(entries) {
    var f = entries.filter(function (e) { return safePath(e.name) === PLAY; })[0];
    if (!f || f.data.length > 4096) return null;
    var out = {}, ok = true;
    new TextDecoder().decode(f.data).split('\n').forEach(function (l) {
      var i = l.indexOf('=');
      if (i < 0) return;
      var k = l.slice(0, i).trim(), v = l.slice(i + 1).trim();
      if (!/^\d{1,18}$/.test(v)) { ok = false; return; }
      if (k === 'played') out.seconds = +v;
      else if (k === 'lastPlayed') out.last = +v;
    });
    return ok && 'seconds' in out && 'last' in out ? out : null;
  }
  function playEntry(play, date) {
    return { name: PLAY, data: new TextEncoder().encode('played=' + play.seconds + '\nlastPlayed=' + play.last + '\n'), date: date };
  }
  // a game's play record in the page's settings (localStorage bloomooSettings, settings.cpp's keys), null for none
  function playIn(json, game) {
    if (!json || !(('played.' + game) in json || ('lastPlayed.' + game) in json)) return null;
    return { seconds: +json['played.' + game] || 0, last: +json['lastPlayed.' + game] || 0 };
  }
  // the page's settings with a game's play record replaced
  function withPlay(json, game, play) {
    var j = Object.assign({}, json || {});
    j['played.' + game] = play.seconds;
    j['lastPlayed.' + game] = play.last;
    return j;
  }
  function zipIsFor(entries, name, game) {
    var marked = entries.filter(function (e) { return safePath(e.name) === MARK; })[0];
    if (marked) return new TextDecoder().decode(marked.data).trim() === game;
    var said = zipGame(name);
    return said ? said === game : game === 'rikn';
  }
  // zip entries -> the files for the save folder; a zip of the unpacked download (one
  // <game>-save-... folder around it) loads too
  function saveFiles(entries) {
    var out = [];
    entries.forEach(function (e) {
      var p = safePath(e.name);
      if (p === null) throw new Error('not a save: unsafe path "' + e.name + '"');
      if (e.dir || junk(p) || p === MARK || notASave(p)) return;
      out.push({ path: p, data: e.data });
    });
    var top = out.length && out[0].path.split('/')[0];
    if (top && /^[a-z0-9]+-save/i.test(top) && out.every(function (f) { return f.path.indexOf(top + '/') === 0; }))
      out.forEach(function (f) { f.path = f.path.slice(top.length + 1); });
    if (!out.length) throw new Error('no save files in this zip');
    var seen = {};
    out.forEach(function (f) {
      var k = f.path.toLowerCase();
      if (seen[k]) throw new Error('not a save: "' + f.path + '" twice');
      seen[k] = 1;
    });
    return out;
  }
  function unpackSave(buf) { return readZip(buf).then(saveFiles); }

  // the game a zip's own name says it is from, '' when it says none
  function zipGame(name) {
    var m = /^([a-z0-9]+)-save[-.]/i.exec(name || '');
    return m ? m[1].toLowerCase() : '';
  }
  // "<game>-save-YYYY-MM-DD_HH-MM-SS.zip", local time, as the states' names (savezip.cpp zipName)
  function zipName(d, game) {
    return (game || 'rikn') + '-save-' + stateStamp(+d / 1000) + '.zip';
  }

  // an older build's memory image of the page (state.json + memory.bin, the engine's memory up to its heap's top):
  // known only to be refused (OLD_IMAGE, the engine's Refusal::OldImage)
  var STATE_JSON = 'state.json', STATE_MEM = 'memory.bin';
  function isStateZip(entries) {
    return entries.some(function (e) { return safePath(e.name) === STATE_JSON; }) && entries.some(function (e) { return safePath(e.name) === STATE_MEM; });
  }
  // a state's download: "<game>-state-YYYY-MM-DD_HH-MM-SS.zip" (stateslots.h zipName), the game's key in front as a
  // downloads folder holds every game's
  function stateName(d, game) {
    return (game || 'rikn') + '-state-' + stateStamp(+d / 1000) + '.zip';
  }

  // the semantic state's zip (src/engine/state/container.h): state.json {format, game, build, engineVersion,
  // savedAt, scene, gameMs, passCount}, state.bin, thumb.webp. the engine checks everything else
  var STATE_BIN = 'state.bin', STATE_THUMB = 'thumb.webp';
  // the cursor as the game showed it at the save (cursor.webp, lossless with its alpha; state.json cursorX, cursorY,
  // cursorHotX, cursorHotY), drawn over the load's dim (app_main.cpp); a state of before has none
  var STATE_CURSOR = 'cursor.webp';
  // the game's picture at the save without its cursor (screenshot.webp, lossless), the load's dim drawn from it
  var STATE_SCREENSHOT = 'screenshot.webp';
  // the engine's words for a memory snapshot's zip (Refusal::OldImage)
  var OLD_IMAGE = 'this state is from an older build and cannot be loaded';
  function isSemStateZip(entries) {
    return entries.some(function (e) { return safePath(e.name) === STATE_JSON; }) && entries.some(function (e) { return safePath(e.name) === STATE_BIN; });
  }
  // zip bytes -> Promise<{meta, thumb, cursor, screenshot, zip}>; a memory snapshot's zip is refused with the format's message
  function semStateFromZip(buf) {
    if (!(buf instanceof Uint8Array)) buf = new Uint8Array(buf);
    return readZip(buf, MAX_STATE).then(function (entries) {
      if (!isSemStateZip(entries)) throw new Error(isStateZip(entries) ? OLD_IMAGE : 'this is not a save state');
      var meta = null, thumb = null, cursor = null, screenshot = null;
      entries.forEach(function (e) {
        if (safePath(e.name) === STATE_THUMB) thumb = e.data;
        if (safePath(e.name) === STATE_CURSOR) cursor = e.data;
        if (safePath(e.name) === STATE_SCREENSHOT) screenshot = e.data;
        if (safePath(e.name) === STATE_JSON) try { meta = JSON.parse(new TextDecoder().decode(e.data)); } catch (x) {}
      });
      if (!meta || typeof meta !== 'object' || typeof meta.game !== 'string' || typeof meta.format !== 'number') throw new Error('this is not a save state');
      return { meta: meta, thumb: thumb, cursor: cursor, screenshot: screenshot, zip: buf };
    });
  }
  // a state of another disc or data release (engine/state/container.h Meta::release): the refusal's
  // text, or '' when it loads here. a state of before (no release) and a page that does not know its own load anywhere
  function releaseRefusal(meta, running) {
    var saved = meta && typeof meta.release === 'string' ? meta.release : '';
    if (!saved || !running || saved === running) return '';
    return 'this state is from another disc or data release and cannot be loaded.';
  }
  // what a list shows of a state: its scene and when it was saved (its format stays in state.json, not shown)
  function semStateLine(meta) {
    function p(x) { return (x < 10 ? '0' : '') + x; }
    var d = new Date((+meta.savedAt || 0) * 1000);
    var when = isNaN(d) || !meta.savedAt ? '' : d.getFullYear() + '-' + p(d.getMonth() + 1) + '-' + p(d.getDate()) + ' ' + p(d.getHours()) + ':' + p(d.getMinutes());
    return (meta.scene || '?') + (when ? ' · ' + when : '');
  }

  // all data (the launcher's settings, "save all data"; src/platform/savezip.h has the same):
  //   .bloomoo-game       "all" (an older page refuses it as a save of another game)
  //   bloomoo-data.json   {"format":"bloomoo-data","version":1,"games":[...]}: every game of the build that made it
  //   settings.ini        the launcher's settings, every key, key=value lines
  //   stats.ini           the play records, played.<game>= and lastPlayed.<game>=
  //   saves/<game>/...    each game's save folder as its own zip has it
  //   saves/<game>-disc-<tag>/...  a disc's own, listed in the manifest's "discs" (none: no key)
  // no cache, no downloaded game data
  // a game's own "load save" (its menu, the save box) takes that game's part of an all data zip too;
  // false: it refuses one. src/platform/savezip.h kGameLoadTakesAllData the same
  var GAME_LOAD_TAKES_ALL_DATA = true;
  var MANIFEST = 'bloomoo-data.json', SETTINGS_INI = 'settings.ini', STATS_INI = 'stats.ini', ALL = 'all', DATA_VERSION = 1;
  function isDataZip(entries) {
    return entries.some(function (e) { return safePath(e.name) === MANIFEST; });
  }
  function dataName(d) {
    return zipName(d, 'reksio');
  }
  // a disc's own folder's name, "<game>-disc-<tag>" (savezip.h discFolder)
  var DISC_FOLDER = /^([a-z0-9]+)-disc-([0-9a-f-]+)$/;
  // games [{id, files: [{name, data, date}]}], discs the same with "<game>-disc-<tag>" ids -> Promise<Uint8Array>
  function packData(games, settingsText, statsText, date, discs) {
    var enc = new TextEncoder();
    discs = discs || [];
    var manifest = { format: 'bloomoo-data', version: DATA_VERSION, games: games.map(function (g) { return g.id; }) };
    if (discs.length) manifest.discs = discs.map(function (g) { return g.id; });
    var list = [{ name: MARK, data: enc.encode(ALL), date: date }, { name: MANIFEST, data: enc.encode(JSON.stringify(manifest)), date: date },
      { name: SETTINGS_INI, data: enc.encode(settingsText), date: date }, { name: STATS_INI, data: enc.encode(statsText), date: date }];
    games.concat(discs).forEach(function (g) {
      g.files.forEach(function (f) {
        if (!notASave(f.path || f.name)) list.push({ name: 'saves/' + g.id + '/' + (f.path || f.name), data: f.data, date: f.date });
      });
      // its state slots (g.states, [{path, data}]: an array, none too)
      if (Array.isArray(g.states)) list = list.concat(stateEntries('saves/' + g.id + '/', g.states, date));
    });
    return writeZip(list);
  }
  function twice(files) {
    var seen = {};
    files.forEach(function (f) {
      var k = f.path.toLowerCase();
      if (seen[k]) throw new Error('not a save: "' + f.path + '" twice');
      seen[k] = 1;
    });
  }
  // the entries of an all data zip, checked whole (layout, manifest, every entry): {games: {id: [{path, data}]},
  // settings, stats}, the games limited to known; throws on anything wrong, nothing written yet
  function dataFiles(entries, known) {
    var bad = function (why) { throw new Error('not a usable data zip (' + why + ')'); };
    var dec = new TextDecoder(), byName = {};
    entries.forEach(function (e) { var p = safePath(e.name); if (p && !(p in byName)) byName[p] = e; });
    var m;
    try { m = JSON.parse(dec.decode(byName[MANIFEST].data)); } catch (e) { bad('its manifest is no json'); }
    if (!m || typeof m !== 'object' || Array.isArray(m)) bad('its manifest is no json');
    if (m.format !== 'bloomoo-data') bad("its manifest is not bloomoo's");
    if (typeof m.version !== 'number') bad('its manifest has no version');
    if (m.version > DATA_VERSION) bad('made by a newer version');
    if (m.version !== DATA_VERSION) bad('unknown version');
    if (!Array.isArray(m.games)) bad('its manifest lists no games');
    var games = {}, discs = {};
    m.games.forEach(function (g) {
      if (typeof g !== 'string' || !/^[a-z0-9]+$/.test(g)) bad("a game's name in the manifest");
      if (games[g]) bad('a game twice in the manifest');
      games[g] = [];
    });
    if ('discs' in m) {
      if (!Array.isArray(m.discs)) bad("its manifest's discs");
      m.discs.forEach(function (g) {
        if (typeof g !== 'string' || !DISC_FOLDER.test(g)) bad("a disc's name in the manifest");
        if (discs[g]) bad('a disc twice in the manifest');
        discs[g] = [];
      });
    }
    if (byName[MARK] && dec.decode(byName[MARK].data).trim() !== ALL) bad('its mark');
    var out = { games: {}, discs: {}, settings: null, stats: null, states: {} }, states = {};
    entries.forEach(function (e) {
      var p = safePath(e.name);
      if (p === null) bad('unsafe path "' + e.name + '"');
      // a folder's states (its own entry: the slots replaced, by none too)
      var sm = p && /^saves\/([^/]+)\/(.*)$/.exec(p);
      if (sm && notASave(sm[2]) && sm[2] !== PLAY) {
        if (!games[sm[1]] && !discs[sm[1]]) bad('states of ' + sm[1] + ', which the manifest does not list');
        var l = states[sm[1]] || (states[sm[1]] = []);
        if (!e.dir && sm[2] !== STATES) {
          var n = sm[2].slice(STATES.length + 1);
          if (!stateSlotName(n)) bad('"' + p + '" is no state\'s name');
          l.push({ path: n, data: e.data });
        }
        return;
      }
      if (e.dir || junk(p) || p === MARK || p === MANIFEST) return;
      if (p === SETTINGS_INI || p === STATS_INI) {
        for (var i = 0; i < e.data.length; i++) {
          var c = e.data[i];
          if (c < 0x20 && c !== 9 && c !== 10 && c !== 13) bad(p + ' is not text');
        }
        out[p === SETTINGS_INI ? 'settings' : 'stats'] = dec.decode(e.data);
        return;
      }
      if (p.indexOf('saves/') !== 0) bad('"' + p + '" is not part of it');
      var rest = p.slice(6), sl = rest.indexOf('/');
      if (sl < 0) bad('"' + p + '" is in no game\'s folder');
      var g = rest.slice(0, sl);
      if (discs[g]) return discs[g].push({ path: rest.slice(sl + 1), data: e.data });
      if (!games[g]) bad('saves of ' + g + ', which the manifest does not list');
      games[g].push({ path: rest.slice(sl + 1), data: e.data });
    });
    if (out.settings === null) bad('no settings.ini');
    if (out.stats === null) bad('no stats.ini');
    Object.keys(games).forEach(function (g) {
      twice(games[g]);
      if (known.indexOf(g) >= 0) out.games[g] = games[g];
    });
    Object.keys(discs).forEach(function (g) {
      twice(discs[g]);
      if (known.indexOf(DISC_FOLDER.exec(g)[1]) >= 0) out.discs[g] = discs[g];
    });
    Object.keys(states).forEach(function (k) {
      var m = DISC_FOLDER.exec(k);
      if (known.indexOf(m ? m[1] : k) >= 0) out.states[k] = states[k];
    });
    return out;
  }
  // a game's own saves zip known by its content alone (savezip.h isGameZip): its mark, or an old rikn zip of before
  // the mark (isOldRiknZip); no state, no all data, its files a save folder's
  function markedGame(entries) {
    var m = entries.filter(function (e) { return safePath(e.name) === MARK; })[0];
    if (m) return new TextDecoder().decode(m.data).trim();
    return isOldRiknZip(entries) ? 'rikn' : '';
  }
  // an old rikn zip (this box of 2026-10-29: rikn's save folder zipped whole, before the mark), known by rikn's own
  // files (savezip.cpp isOldRiknZip has why): nemo.ini, common/save/global_info.dta or common/save/slot<name>.dta,
  // and nothing another game alone writes (another exe's ini at the top, rikwa's common/save_bd/)
  var OTHER_INIS = ['rex5.ini', 'wehikul.ini', 'czarodzieje.ini', 'ufo.ini', 'template.ini'];
  function isOldRiknZip(entries) {
    if (entries.some(function (e) { return safePath(e.name) === MARK; }) || isStateZip(entries) || isSemStateZip(entries) || isDataZip(entries)) return false;
    var files;
    try { files = saveFiles(entries); } catch (e) { return false; }
    var rikn = false;
    for (var i = 0; i < files.length; i++) {
      var p = files[i].path.toLowerCase();
      if (OTHER_INIS.indexOf(p) >= 0 || p.indexOf('common/save_bd/') === 0) return false;
      if (p === 'nemo.ini' || p === 'common/save/global_info.dta' || /^common\/save\/slot[^/]+\.dta$/.test(p)) rikn = true;
    }
    return rikn;
  }
  function isGameZip(entries) {
    if (isStateZip(entries) || isSemStateZip(entries) || isDataZip(entries) || !markedGame(entries)) return false;
    try { saveFiles(entries); } catch (e) { return false; }
    return true;
  }
  // a picked zip as all data: an all data zip, known by its manifest whatever the file is called (an older
  // bloomoo-data- one too), or a game's own zip: {only: its game} and that game's saves alone, no
  // settings, no discs. a state or anything else is refused, nothing written. {games, discs, settings, stats, only}
  function readData(buf, name, known) {
    return readZip(buf).then(function (entries) { return dataOf(entries, known); });
  }
  function dataOf(entries, known) {
    if (isDataZip(entries)) return dataFiles(entries, known);
    if (!isGameZip(entries)) throw new Error('that is not an all-data save: its manifest is missing.');
    var g = markedGame(entries);
    if (known.indexOf(g) < 0) throw new Error('that is a save of a game this build does not have.');
    var games = {};
    games[g] = saveFiles(entries);
    var old = isOldRiknZip(entries);
    var st = statesOf(entries, ''), sts = {};
    if (st.has) sts[g] = st.files;
    return { games: games, discs: {}, settings: null, stats: null, states: sts, only: g, oldRikn: old, onlyName: old ? 'RiKN' : g, play: playOf(entries) };
  }
  // a game's part of an all data zip, for its own load
  function gameOfData(entries, game) {
    var files = dataFiles(entries, [game]).games[game];
    if (!files || !files.length) throw new Error('that zip has no saves of this game.');
    return files;
  }
  // the page's settings (localStorage bloomooSettings) as the zip's two files, and back
  function settingsInis(j) {
    var s = '', st = '';
    Object.keys(j || {}).forEach(function (k) {
      var l = k + '=' + (+j[k]) + '\n';
      if (/^(played|lastPlayed)\./.test(k)) st += l;
      else s += l;
    });
    return { settings: s, stats: st };
  }
  function settingsJson(settings, stats) {
    var j = {};
    (settings + '\n' + stats).split(/\r?\n/).forEach(function (l) {
      var i = l.indexOf('=');
      if (i <= 0) return;
      var v = +l.slice(i + 1);
      if (!isNaN(v)) j[l.slice(0, i)] = v;
    });
    return j;
  }

  // a zip dropped on the page (web/disc.js) or picked as a state, by its content alone (src/platform/dropzip.h has the
  // desktop's and the launcher's): {kind: 'state' | 'image' | 'data' | 'game' | 'none', game, meta, data, files, why}.
  // why: the refusal where it cannot load here, '' when it can. where: {game, release, known}: the running game,
  // its release (Module.stateRelease), the games of this build
  var NOT_OURS = 'not a bloomoo save or state zip';
  // a zip of a game's data dropped over a game (src/platform/dropzip.cpp decide, the same words)
  var GAME_DATA_HERE = "a game's data opens in the launcher: leave the game, then drop the zip there.";
  function dropOf(entries, where) {
    var out = { kind: 'none', game: '', meta: null, data: null, files: null, why: NOT_OURS };
    if (isSemStateZip(entries)) {
      out.kind = 'state';
      var j = entries.filter(function (e) { return safePath(e.name) === STATE_JSON; })[0];
      try { out.meta = JSON.parse(new TextDecoder().decode(j.data)); } catch (e) {}
      if (!out.meta || typeof out.meta !== 'object' || typeof out.meta.game !== 'string' || typeof out.meta.format !== 'number') {
        out.why = 'this is not a save state';
        return out;
      }
      out.game = out.meta.game;
      out.why = out.game !== where.game ? 'that state is of another game.' : releaseRefusal(out.meta, where.release);
      return out;
    }
    if (isStateZip(entries)) {
      out.kind = 'image';
      out.why = OLD_IMAGE;
      return out;
    }
    if (isDataZip(entries)) {
      out.kind = 'data';
      try {
        out.data = dataFiles(entries, where.known || []);
        out.why = '';
      } catch (e) { out.why = e.message; }
      return out;
    }
    if (isGameZip(entries)) {
      out.kind = 'game';
      out.game = markedGame(entries);
      out.oldRikn = isOldRiknZip(entries);
      out.files = saveFiles(entries);
      out.play = playOf(entries);
      out.states = statesOf(entries, '');
      out.why = out.game !== where.game ? 'that is a save of another game.' : '';
    }
    return out;
  }

  // escape, or § or ` standing for it (the browser keeps escape while the page is fullscreen or holds the pointer):
  // by the physical key, the code (Backquote and IntlBackslash, the keys left of 1 and of z; a mac's iso keyboard has
  // § on IntlBackslash), and by the character for a layout that has them elsewhere. the engine's side is esckey.h
  function isEscKey(e) {
    return e.key === 'Escape' || e.code === 'Backquote' || e.code === 'IntlBackslash' || e.key === '`' || e.key === '\u00a7';
  }

  var api = { isEscKey: isEscKey, crc32: crc32, writeZip: writeZip, readZip: readZip, safePath: safePath, saveFiles: saveFiles,
    unpackSave: unpackSave, zipName: zipName, zipGame: zipGame, zipIsFor: zipIsFor, MARK: MARK, MAX_FILE: MAX_FILE, MAX_ENTRIES: MAX_ENTRIES,
    stateName: stateName, isStateZip: isStateZip,
    isSemStateZip: isSemStateZip, semStateFromZip: semStateFromZip, semStateLine: semStateLine, releaseRefusal: releaseRefusal, OLD_IMAGE: OLD_IMAGE,
    isDataZip: isDataZip, dataName: dataName, packData: packData, readData: readData, dataOf: dataOf, gameOfData: gameOfData,
    isGameZip: isGameZip, STATES: STATES, statesOf: statesOf, stateEntries: stateEntries, stateStamp: stateStamp, stateFileNames: stateFileNames, PLAY: PLAY, playOf: playOf, playIn: playIn, withPlay: withPlay, playEntry: playEntry, isOldRiknZip: isOldRiknZip, markedGame: markedGame, dropOf: dropOf, NOT_OURS: NOT_OURS, GAME_DATA_HERE: GAME_DATA_HERE,
    settingsInis: settingsInis, settingsJson: settingsJson, MANIFEST: MANIFEST, DATA_VERSION: DATA_VERSION };
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  if (typeof document === 'undefined' || typeof Module === 'undefined') return;
  self.BloomooSaves = api;

  // the page part. the engine's save folder (app_main.cpp defaultSaveDir), an idbfs mount; each
  // game has its own, the page knows which (launcher.js)
  var DIR = Module.saveDir || '/save-rikn', GAME = Module.gameId || 'rikn';
  // the states' store: the game's, or a disc's own (app_main.cpp webDiscSaves: "<game>-disc-<tag>")
  var STORE = Module.saveStore || GAME;

  // one push to indexeddb through the page's queue (index.html storeSaves, shared with
  // vfs.cpp), resolved once nothing is waiting any more
  function flushSaves() {
    return new Promise(function (resolve, reject) {
      if (typeof FS === 'undefined' || !FS.syncfs) return reject(new Error('the game is not running yet'));
      if (typeof storeSaves === 'function') storeSaves();
      var t0 = Date.now();
      (function wait() {
        if (!Module.savePushing && !Module.savePending) return resolve();
        if (Date.now() - t0 > 15000) return reject(new Error('the browser did not store the saves'));
        setTimeout(wait, 20);
      })();
    });
  }
  function walk(dir, prefix, out) {
    FS.readdir(dir).forEach(function (n) {
      if (n === '.' || n === '..') return;
      var p = dir + '/' + n, st = FS.stat(p);
      if (FS.isDir(st.mode)) walk(p, prefix + n + '/', out);
      else if (FS.isFile(st.mode)) out.push({ name: prefix + n, data: FS.readFile(p), date: new Date(+st.mtime) });
    });
    return out;
  }
  function clearDir(dir) {
    FS.readdir(dir).forEach(function (n) {
      if (n === '.' || n === '..') return;
      var p = dir + '/' + n;
      if (FS.isDir(FS.stat(p).mode)) {
        clearDir(p);
        FS.rmdir(p);
      } else FS.unlink(p);
    });
  }
  function savedFiles(dir) {
    try { return walk(dir || DIR, '', []); } catch (e) { return []; }
  }
  // the saves of a folder as the zip "download save" hands over, made now: {name, bytes, count}, null when
  // there are none
  // store: the state slots' (bloomoo-states-<store>; the game's own by default), in the zip with them
  function packSaves(dir, game, at, store) {
    // the running game's play clock written down first (playtime.cpp): the zip has the game's play time as it is now
    if (Module._bloomoo_play_flush && Module.gameId === game) try { Module._bloomoo_play_flush(); } catch (e) {}
    var files = null;
    return flushSaves().then(function () {
      files = savedFiles(dir).filter(function (f) { return !notASave(f.name); });
      if (!files.length) return null;
      return storeStates(store || game).catch(function () { return null; });
    }).then(function (states) {
      if (!files || !files.length) return null;
      var extra = [{ name: MARK, data: new TextEncoder().encode(game), date: at }], play = null;
      try { play = playIn(JSON.parse(localStorage.getItem('bloomooSettings') || '{}'), game); } catch (e) {}
      if (play) extra.push(playEntry(play, at));
      // its state slots: none too, so a load empties them; a store that does not read: not in it
      if (states) extra = extra.concat(stateEntries('', states, at));
      return writeZip(files.concat(extra)).then(function (z) {
        return { name: zipName(at, game), bytes: z, count: files.length, states: states ? states.length : -1 };
      });
    });
  }
  // a picked file as the saves of that game, or why not
  function readSaveFile(f, game) {
    if (f.size > MAX_TOTAL) return Promise.reject(new Error('That file is too big to be a save.'));
    return f.arrayBuffer().then(readZip).then(function (entries) {
      if (isStateZip(entries) || isSemStateZip(entries)) throw new Error('that is a state: hold "Load state" to load it.');
      // an all data zip: this game's part of it, or refused (GAME_LOAD_TAKES_ALL_DATA)
      if (isDataZip(entries)) {
        if (!GAME_LOAD_TAKES_ALL_DATA) throw new Error('that is an all-data save: load it with "load all data" in the settings.');
        return gameOfData(entries, game);
      }
      if (!zipIsFor(entries, f.name, game)) throw new Error('that is a save of another game.');
      var files = saveFiles(entries);
      // its play record and its state slots ride along (null / has false: none, they stay)
      files.play = playOf(entries);
      files.states = statesOf(entries, '');
      return files;
    });
  }
  // the folder's saves replaced by these, stored; nothing on disk changes before the old ones are read, and
  // they come back when the new ones cannot be written
  function putSaves(dir, list) {
    clearDir(dir);
    list.forEach(function (f) {
      var p = dir + '/' + (f.path || f.name), d = p.slice(0, p.lastIndexOf('/'));
      if (d !== dir) FS.mkdirTree(d);
      FS.writeFile(p, f.data);
    });
  }
  function replaceSaves(dir, files) {
    return flushSaves().then(function () {
      var old = savedFiles(dir);
      try {
        putSaves(dir, files);
      } catch (e) {
        putSaves(dir, old);  // back as it was
        throw new Error('could not write the saves');
      }
      return flushSaves();
    });
  }

  // the states' slots: indexeddb bloomoo-states-<game> (a disc's own: STORE), the rows a list shows (state.json's fields, the thumb) apart from
  // the zips, under one id
  function semDb() { return semDbOf(STORE); }
  function semDbOf(store) {
    return new Promise(function (resolve, reject) {
      var rq;
      try { rq = indexedDB.open('bloomoo-states-' + store, 1); } catch (e) { return reject(new Error('this browser keeps no states')); }
      rq.onupgradeneeded = function () {
        rq.result.createObjectStore('slots', { keyPath: 'id', autoIncrement: true });
        rq.result.createObjectStore('zips');
      };
      rq.onsuccess = function () { resolve(rq.result); };
      rq.onerror = rq.onblocked = function () { reject(new Error('this browser keeps no states')); };
    });
  }
  // fn(slots, zips, done): done(value) is the promise's value once the transaction is through
  function semTx(mode, fn) { return semTxOf(STORE, mode, fn); }
  function semTxOf(store, mode, fn) {
    return semDbOf(store).then(function (db) {
      return new Promise(function (resolve, reject) {
        var tx = db.transaction(['slots', 'zips'], mode), out;
        tx.oncomplete = function () { db.close(); resolve(out); };
        tx.onerror = tx.onabort = function () { db.close(); reject(new Error('the browser did not store the state')); };
        fn(tx.objectStore('slots'), tx.objectStore('zips'), function (v) { out = v; });
      });
    });
  }
  // the newest first
  function semList() {
    return semTx('readonly', function (slots, zips, done) {
      var rq = slots.getAll();
      // the newest saved first, the same time by the id (by the saved time)
      rq.onsuccess = function () { done(rq.result.sort(function (a, b) { return (b.savedAt || 0) - (a.savedAt || 0) || b.id - a.id; })); };
    });
  }
  function semZip(id) {
    return semTx('readonly', function (slots, zips, done) {
      var rq = zips.get(id);
      rq.onsuccess = function () { done(rq.result || null); };
    }).then(function (z) {
      if (!z) throw new Error('that state is gone.');
      return z;
    });
  }
  function semPut(s) {
    var row = { game: s.meta.game, format: s.meta.format, build: s.meta.build || '', engineVersion: s.meta.engineVersion || '', savedAt: +s.meta.savedAt || 0,
      scene: s.meta.scene || '', gameMs: +s.meta.gameMs || 0, passCount: +s.meta.passCount || 0, size: s.zip.length, thumb: s.thumb || null };
    return semTx('readwrite', function (slots, zips, done) {
      var rq = slots.add(row);
      rq.onsuccess = function () { row.id = rq.result; zips.put(s.zip, row.id); done(row); };
    });
  }
  // a store's slots as files for a zip: each under its game's and saved time's name, the oldest first
  // (the rows keep no name; a row of no game goes by the store's game, a disc's store "<key>-disc-<tag>" by its key)
  function storeStates(store) {
    return semTxOf(store, 'readonly', function (slots, zips, done) {
      var rq = slots.getAll();
      rq.onsuccess = function () {
        var rows = rq.result.sort(function (a, b) { return (a.savedAt || 0) - (b.savedAt || 0) || a.id - b.id; }), out = [], left = rows.length;
        var key = store.split('-disc-')[0];
        var names = stateFileNames(rows.map(function (r) { return r.savedAt; }), rows.map(function (r) { return r.game || key; }));
        if (!left) return done(out);
        rows.forEach(function (r, i) {
          var zr = zips.get(r.id);
          zr.onsuccess = function () {
            if (zr.result) out[i] = { path: names[i], data: zr.result, date: new Date((r.savedAt || 0) * 1000) };
            if (--left === 0) done(out.filter(Boolean));
          };
        });
      };
    });
  }
  // a store's slots replaced by these (a zip's, opaque: a row of what its state.json says, the bytes as they are),
  // in their saved order
  function putStoreStates(store, files) {
    return Promise.all((files || []).map(function (f) {
      return semStateFromZip(f.data).catch(function () { return { meta: { game: '', format: 0, savedAt: 0 }, thumb: null, zip: f.data }; });
    })).then(function (list) {
      list.sort(function (a, b) { return (+a.meta.savedAt || 0) - (+b.meta.savedAt || 0); });
      return semTxOf(store, 'readwrite', function (slots, zips, done) {
        slots.clear();
        zips.clear();
        list.forEach(function (s) {
          var row = { game: s.meta.game, format: s.meta.format, build: s.meta.build || '', engineVersion: s.meta.engineVersion || '', savedAt: +s.meta.savedAt || 0,
            scene: s.meta.scene || '', gameMs: +s.meta.gameMs || 0, passCount: +s.meta.passCount || 0, size: s.zip.length, thumb: s.thumb || null };
          var rq = slots.add(row);
          rq.onsuccess = function () { zips.put(s.zip, rq.result); };
        });
        done(list.length);
      });
    });
  }
  function semDelete(id) {
    return semTx('readwrite', function (slots, zips) { slots.delete(id); zips.delete(id); });
  }
  // a request the engine answers at the end of a pass (app_main.cpp, Module.semRequest): 'save' with the state's
  // zip, 'check' with nothing when the running game can load that zip; rejected with the engine's reason
  function semAsk(req, wait) {
    return new Promise(function (resolve, reject) {
      var timer = setTimeout(function () {
        if (Module.semRequest !== req) return;
        Module.semRequest = null;
        reject(new Error(req.why || 'the game does not answer'));
      }, wait || 10000);
      req.done = function (r) { clearTimeout(timer); resolve(r); };
      req.fail = function (e) { clearTimeout(timer); reject(e); };
      Module.semRequest = req;
    });
  }
  // the running game's state as a slot's row, stored
  function semSave() {
    return semAsk({ op: 'save' }).then(semStateFromZip).then(semPut);
  }
  // the game ends and starts again from this zip, once the running game said it can load it (the box holds the
  // game: it closes first, or the game never gets to end). from the start the engine draws its picture 20% darker
  // with "loading save state..." in the middle (Module.stateLoading, app_main.cpp drawLoadingState, as the desktop's),
  // the page holds that picture over the restart until the next game's first one (index.html holdPicture). no wait
  // before the restart: the 150 ms there were gave "Loaded, restarting…" time to be read, the picture says it now
  function semLoad(zip) {
    Module.stateLoading = 1;
    return semAsk({ op: 'check', zip: zip }).then(function () {
      Module.semStateIn = { game: GAME, zip: zip };
      semBusy(false);
      close();
      (Module.loadStateInPlace || Module.reloadInGame)(null, 'state loaded');
    }, function (e) {
      delete Module.stateLoading;
      throw e;
    });
  }
  // the engine's reason in the box's words
  function semWhy(e) {
    var t = String(e && e.message || e).split('\n')[0], m = /^not yet serialized: (.*)$/.exec(t);
    return m ? 'this part of the game cannot be saved yet (' + m[1] + ')' : t;
  }

  var css =
    // laid over what is on screen (the visual viewport, place()), so the panel sits in its exact middle, the
    // keyboard or a zoomed page as well (it was off to a side)
    '#savebox{position:fixed;left:0;top:0;width:100%;height:100%;z-index:30;display:flex;align-items:center;justify-content:center;' +
    'background:rgba(0,0,0,.72);touch-action:none;overscroll-behavior:none;-webkit-user-select:none;user-select:none;overflow:hidden;box-sizing:border-box;' +
    // clear of the notch and the home bar, the same on both sides so the middle stays the middle; the panel scrolls
    // within what is left (a phone held sideways is shorter than it)
    'padding:max(8px,env(safe-area-inset-top),env(safe-area-inset-bottom)) max(8px,env(safe-area-inset-left),env(safe-area-inset-right));' +
    'font:15px/1.4 -apple-system,system-ui,sans-serif;color:#eee}' +
    '#savebox .panel{position:relative;background:#000;border:0;border-radius:0;box-shadow:none;outline:0;padding:22px 20px 18px;' +
    // a column: the buttons on top keep their place, the slot list below takes what height is left (it shrinks on a
    // short screen and scrolls); the panel itself scrolls only when not even that fits
    'width:min(470px,100%);max-height:100%;overflow-y:auto;overscroll-behavior:contain;-webkit-overflow-scrolling:touch;touch-action:pan-y;' +
    'display:flex;flex-direction:column;box-sizing:border-box;text-align:center}' +
    '#savebox .panel > *{flex:none}' +
    '#savebox h1{font-size:17px;font-weight:600;margin:0 0 14px}' +
    '#savebox button{display:block;width:100%;margin:8px 0;padding:11px 12px;border:0;border-radius:0;box-shadow:none;outline:0;' +
    '-webkit-appearance:none;appearance:none;background:#1c1c1e;color:#fff;font:inherit;cursor:pointer}' +
    '#savebox button:disabled{color:#777;cursor:default}' +
    // a pointer over a button lights it 10%; a finger has no hover, so none sticks after a tap
    // the arrows' button the same (keyNav), and then the pointer's none: one lit at a time (src/platform/navgrid.h)
    '@media (hover:hover){#savebox:not(.keys) button:not(:disabled):not(.close):hover{filter:brightness(1.1)}}' +
    '#savebox button.kb{filter:brightness(1.1)}' +
    // "exit to launcher", the last button: the launcher's yellow, as the desktop's "exit game" (gamepicker.h kLauncherYellow)
    // 5 px lower than the others' 8 px margins, the box as high
    '#savebox button.tl{color:#ffd060;margin:13px 0 3px}' +
    '#savebox button.held{background:#2c2c2e}' +
    '#savebox button.wait{color:#777;pointer-events:none}' +
    '#savebox button.warn{background:#3a1010}' +
    '#savebox .sep{height:1px;margin:14px 0;background:#3a3a3c}' +
    '#savebox .close{position:absolute;right:6px;top:6px;width:36px;height:36px;margin:0;padding:0;border:0;' +
    'background:none;color:#aaa;font-size:24px;line-height:36px}' +
    '#savebox .msg{min-height:1.4em;margin-top:10px;font-size:13px;color:#aaa;white-space:pre-wrap}' +
    '#savebox .msg.err{color:#ff7b7b}' +
    '#savebox input{display:none}' +
    // "load state" with its file picker laid over it, see through: a held press lets the picker open by the release's
    // own click (the gesture ios asks for), a tap is the button's (holdPick)
    '#savebox .lswrap{position:relative;margin:8px 0}' +
    '#savebox .lswrap > button{margin:0}' +
    '#savebox .lswrap > input.over{display:block;position:absolute;left:0;top:0;width:100%;height:100%;margin:0;padding:0;opacity:0;' +
    'cursor:pointer;font-size:0;-webkit-touch-callout:none;-webkit-appearance:none;appearance:none}' +
    // two and a half slots in view, the rest scrolled inside the list; its height set from the rows (semShow)
    '#savebox .panel > .states{flex:0 1 auto;min-height:72px}' +
    '#savebox .panel > .states:empty{min-height:0}' +
    '#savebox .states{overflow-y:auto;overscroll-behavior:contain;-webkit-overflow-scrolling:touch;touch-action:pan-y;text-align:left}' +
    // a slot: its picture, and right of it its line with load / download / delete under it, the picture centred on
    // the two
    '#savebox .state{display:flex;align-items:center;gap:8px;margin:8px 0;font-size:13px;color:#aaa}' +
    // the line's leading and the room above its capitals push the eye's middle 2.4 px under the box's (measured
    // on 13 px system-ui): a 5 px top margin moves the centred picture down by half that
    '#savebox .state img{flex:none;width:64px;height:48px;margin-top:5px;background:#1c1c1e}' +
    '#savebox .state .side{flex:1;min-width:0;display:flex;flex-direction:column;gap:6px}' +
    '#savebox .state .what{overflow-wrap:anywhere}' +
    '#savebox .state .acts{display:flex;gap:6px}' +
    '#savebox .state button{flex:1;min-width:0;margin:0;padding:7px 2px;font-size:13px}' +
    '#savebox .state button.sx{color:#ff6b6b}' +
    // the page under it never scrolls while it is open (a home screen app's page can)
    'html.boxopen,html.boxopen body{overflow:hidden !important;overscroll-behavior:none}';

  var box = null, ui = {}, prepared = null, openedAt = 0;
  function el(tag, cls, text, parent) {
    var e = document.createElement(tag);
    if (cls) e.className = cls;
    if (text) e.textContent = text;
    if (parent) parent.appendChild(e);
    return e;
  }
  function say(t, err) {
    if (!ui.msg) return;
    ui.msg.textContent = t || '';
    ui.msg.className = 'msg' + (err ? ' err' : '');
  }
  // the confirmation's yes: the button's words and what it does (null: "Replace saves", the load of a picked save)
  var confirmAct = null;
  function confirmView(text, yes, act) {
    confirmAct = act;
    mainView(false);
    ui.yes.textContent = yes;
    say(text);
  }
  function mainView(on) {
    if (on || !confirmAct) { confirmAct = on ? null : confirmAct; if (ui.yes) ui.yes.textContent = 'Replace saves'; }
    ui.ss.style.display = ui.lsWrap.style.display = ui.states.style.display = on ? '' : 'none';
    // the game's own saves (download, load) only in a box escape or the mouse opened: one a touch opened
    // (the five finger tap) has the states alone
    ui.dl.style.display = ui.load.style.display = ui.sep.style.display = on && !touchOpened ? '' : 'none';
    if (ui.tasRec) ui.tasRec.style.display = ui.tasPlay.style.display = on && !touchOpened ? '' : 'none';
    ui.yes.style.display = ui.no.style.display = on ? 'none' : '';
    if (ui.tl) ui.tl.style.display = on ? '' : 'none';
  }
  function build() {
    var st = el('style', '', css);
    document.head.appendChild(st);
    // on <html>, not <body>: sdl hides everything in the body but the canvas
    box = el('div');
    box.id = 'savebox';
    var panel = ui.panel = el('div', 'panel', '', box);
    ui.close = el('button', 'close', '×', panel);
    ui.close.setAttribute('aria-label', 'Close');
    el('h1', '', 'Saves', panel);
    ui.dl = el('button', 'dl', 'Download save', panel);
    ui.load = el('button', 'load', 'Load save', panel);
    // the tas tools: a recording from here, a movie played (a mouse's or a key's box only, as the saves')
    ui.tasRec = el('button', 'tasrec', 'start tas recording', panel);
    ui.tasPlay = el('button', 'tasplay', 'play tas recording', panel);
    // (hidden; before the state's picker, the first file input of the box as it always was)
    ui.file = el('input', '', '', panel);
    ui.sep = el('div', 'sep', '', panel);
    ui.ss = el('button', 'ss', 'Save state', panel);
    ui.lsWrap = el('div', 'lswrap', '', panel);
    ui.ls = el('button', 'ls', 'Load state', ui.lsWrap);
    ui.states = el('div', 'states', '', panel);
    ui.yes = el('button', 'warn', 'Replace saves', panel);
    ui.no = el('button', 'no', 'Cancel', panel);
    ui.msg = el('div', 'msg', '', panel);
    // the very bottom: the game ends as for an exit and the page's launcher comes back (index.html launcherBack,
    // gameEnded), only when there is one (a page of one game has none: its exit starts that game again)
    if (typeof GAMES !== 'undefined' && GAMES.length > 1) ui.tl = el('button', 'tl', 'Exit to launcher', panel);
    ui.file.type = 'file';
    ui.file.accept = '.zip,application/zip';
    ui.stateFile = el('input', 'over', '', ui.lsWrap);
    ui.stateFile.type = 'file';
    ui.stateFile.accept = '.zip,application/zip';
    // the box lies over the canvas, so touches stay off it; mouse buttons stay off sdl's
    // document listeners too (the page's own touch handlers still see touches: no scrolling,
    // no zoom, the sound unlock)
    ['pointerdown', 'pointerup', 'mousedown', 'mouseup', 'contextmenu'].forEach(function (t) {
      box.addEventListener(t, function (e) { e.stopPropagation(); }, { passive: true });
    });
    box.addEventListener('click', function (e) { if (e.target === box && Date.now() - openedAt > 400) close(); });
    ui.close.onclick = close;
    if (ui.tl) ui.tl.onclick = function () {
      if (busy) return;
      close();
      Module.exitRequest = 1;
    };
    // the keys' highlight gives way to a real move of the mouse; a button the pointer is on is where the arrows start
    box.addEventListener('pointermove', function (e) {
      if (e.pointerType && e.pointerType !== 'mouse') return;
      var moved = e.clientX !== mouseAt[0] || e.clientY !== mouseAt[1];
      mouseAt = [e.clientX, e.clientY];
      if (moved && kb) keyLight(null);
    }, { passive: true });
    panel.addEventListener('pointerover', function (e) { mouseOn = e.target.closest ? e.target.closest('button') : null; });
    panel.addEventListener('pointerout', function (e) { if (!e.relatedTarget || !panel.contains(e.relatedTarget)) mouseOn = null; });
    ui.dl.onclick = download;
    ui.tasRec.onclick = function () {
      if (busy) return;
      close();
      if (Module.tasAsk) Module.tasAsk('here');
    };
    // (shift held on the click: the movie plays in enhanced mode)
    ui.tasPlay.onclick = function (e) {
      if (busy) return;
      if (Module.tasPick) Module.tasPick(function () { close(); }, GAME, !!(e && e.shiftKey));
    };
    ui.load.onclick = function () { ui.file.value = ''; ui.file.click(); };
    ui.file.onchange = picked;
    ui.no.onclick = function () { pending = null; confirmAct = null; mainView(true); say(''); };
    ui.yes.onclick = function () { (confirmAct || replace)(); };
    ui.ss.onclick = function () {
      // ios: the tap after a held save hands its file over, in the gesture the share sheet and a download need
      if (saveReady) return handSaved();
      if (!held(ui.ss)) semSaveTap();
    };
    ui.ls.onclick = function () { if (!held(ui.ls)) loadTap(); };
    longPress(ui.ss, 'Release to download state', semSaveFile, handStateFile, handStateNextTap);
    holdPick(ui.ls, ui.stateFile, 'Release to load a state file', 'Tap to choose a state file', loadTap);
    ui.stateFile.onchange = statePicked;
  }

  // a long press: armed after LONG_MS (the label says so, arm() starts what can start early), done at the
  // release on the button, which is the gesture a file picker or a download needs (a touch's
  // pointerdown is none). the click that follows a long press is not a tap
  var LONG_MS = 600;
  // touchRelease: what a finger's release does on ios in place of release (no gesture there after a long press)
  function longPress(btn, armedText, arm, release, touchRelease) {
    var text = btn.textContent, timer = null, armed = false, touching = false, byTouch = false, pressedAt = null;
    function reset() {
      clearTimeout(timer);
      timer = null;
      armed = false;
      touching = false;
      btn.textContent = text;
      btn.classList.remove('held');
      document.removeEventListener('pointerup', up, true);
      document.removeEventListener('pointercancel', cancel, true);
      document.removeEventListener('touchend', touchEnd, true);
      document.removeEventListener('touchcancel', cancel, true);
    }
    function up(e) {
      // a finger lets go in touchend: ios opens a file picker or a download only from that (or a click), never
      // from a touch's pointerup (a held "load state" opened nothing on an iphone)
      if (e.pointerType && e.pointerType !== 'mouse' && touching) return;
      done(e.clientX, e.clientY);
    }
    function done(x, y) {
      var was = armed, finger = byTouch, at = pressedAt;
      byTouch = false;
      reset();
      if (!was) return;
      btn.longDone = true;
      if (onButton(btn, at, x, y)) (finger && IOS && touchRelease ? touchRelease : release)();
    }
    function touchEnd(e) {
      var t = e.changedTouches && e.changedTouches[0];
      byTouch = true;
      if (t) done(t.clientX, t.clientY);
      else reset();
    }
    function cancel() {
      if (armed) btn.longDone = true;
      reset();
    }
    btn.addEventListener('pointerdown', function (e) {
      btn.longDone = false;
      pressedAt = btn.getBoundingClientRect();
      if (busy || btn.disabled || (e.pointerType === 'mouse' && e.button !== 0)) return;
      reset();
      document.addEventListener('pointerup', up, true);
      document.addEventListener('pointercancel', cancel, true);
      if (e.pointerType && e.pointerType !== 'mouse') {
        touching = true;
        document.addEventListener('touchend', touchEnd, true);
        document.addEventListener('touchcancel', cancel, true);
      }
      timer = setTimeout(function () {
        timer = null;
        armed = true;
        btn.textContent = armedText;
        btn.classList.add('held');
        if (arm) arm();
      }, LONG_MS);
    });
    // android's long press menu
    btn.addEventListener('contextmenu', function (e) { e.preventDefault(); });
  }
  // a release on the button: where it is now, or where it was at the press. a held save's new slot row moves the
  // centred panel under the still finger (the release then fell beside the button and nothing was handed over)
  function onButton(btn, at, x, y) {
    return [btn.getBoundingClientRect(), at].some(function (b) { return b && x >= b.left && x < b.right && y >= b.top && y < b.bottom; });
  }
  function loadTap() { semLoadNewest(); }
  // ios opens a file picker only from a gesture, and a press held past its tap time is none: its touchend is no
  // gesture there and input.click() from it opens nothing (an iphone: "Release to load a state
  // file", then nothing). so the picker itself lies over the button (input, see through): what reaches it is the
  // browser's own click on a file input, which opens the picker with no script in between. a tap (shorter than
  // LONG_MS) cancels that click and is the button's own (tap); held, the release's click is let through. a mouse's
  // click comes at its release however long it was held; a finger held long gets no click on chromium (its long
  // press), so there the touchend opens it (a touchend is a gesture there); on ios a finger's release lets the next
  // click through, the release's own if ios sends one, else a tap within PICK_MS on the button, which then says so
  // (tapText)
  var PICK_MS = 6000;
  var IOS = typeof navigator !== 'undefined' && (/iPhone|iPad|iPod/.test(navigator.userAgent) || (/Macintosh/.test(navigator.userAgent) && navigator.maxTouchPoints > 1));
  function holdPick(btn, input, armedText, tapText, tap) {
    var text = btn.textContent, timer = null, armed = false, touching = false, openUntil = 0, opened = 0, offTimer = null, pressedAt = null;
    function off() {
      return busy || btn.disabled || btn.classList.contains('wait');
    }
    function label(t, on) {
      btn.textContent = t;
      btn.classList.toggle('held', on);
    }
    function reset() {
      clearTimeout(timer);
      timer = null;
      armed = false;
      touching = false;
      document.removeEventListener('pointerup', up, true);
      document.removeEventListener('pointercancel', cancel, true);
      document.removeEventListener('touchend', touchEnd, true);
      document.removeEventListener('touchcancel', cancel, true);
    }
    function allowNext(ms, t) {
      clearTimeout(offTimer);
      openUntil = Date.now() + ms;
      label(t, true);
      offTimer = setTimeout(function () { openUntil = 0; label(text, false); }, ms);
    }
    function inside(x, y) { return onButton(btn, pressedAt, x, y); }
    function up(e) {
      if (e.pointerType && e.pointerType !== 'mouse' && touching) return;
      var was = armed;
      reset();
      // the mouse's click follows at once: let it open the picker
      if (was && inside(e.clientX, e.clientY)) allowNext(1000, text);
      else label(text, false);
    }
    function touchEnd(e) {
      var t = e.changedTouches && e.changedTouches[0], was = armed;
      reset();
      if (!was || !t || !inside(t.clientX, t.clientY)) return label(text, false);
      if (IOS) return allowNext(PICK_MS, tapText);
      label(text, false);
      // chromium: the touchend is the gesture; a click of the browser's after it is passed over
      opened = Date.now();
      input.value = '';
      input.click();
    }
    function cancel() {
      reset();
      label(text, false);
    }
    input.addEventListener('pointerdown', function (e) {
      if (off() || (e.pointerType === 'mouse' && e.button !== 0)) return;
      pressedAt = btn.getBoundingClientRect();
      reset();
      document.addEventListener('pointerup', up, true);
      document.addEventListener('pointercancel', cancel, true);
      if (e.pointerType && e.pointerType !== 'mouse') {
        touching = true;
        document.addEventListener('touchend', touchEnd, true);
        document.addEventListener('touchcancel', cancel, true);
      }
      timer = setTimeout(function () {
        timer = null;
        armed = true;
        label(armedText, true);
      }, LONG_MS);
    });
    input.addEventListener('click', function (e) {
      // ours (touchEnd above): the picker opens
      if (!e.isTrusted) return;
      if (off() || Date.now() - opened < 1500) return e.preventDefault();
      if (Date.now() < openUntil) {
        // the picker opens by this click itself
        clearTimeout(offTimer);
        openUntil = 0;
        label(text, false);
        input.value = '';
        return;
      }
      // a tap: the button's own, no picker
      e.preventDefault();
      tap();
    });
    input.addEventListener('contextmenu', function (e) { e.preventDefault(); });
  }
  function held(btn) {
    var h = btn.longDone;
    btn.longDone = false;
    return h;
  }
  // the arrows over the buttons as the desktop's box has them (gamepicker.cpp Modal::key, src/platform/navgrid.h
  // navLines): up and down a row of buttons at a time (a slot's load, download and delete are one), round at the
  // ends, in the column left and right last chose; left and right on the row; none lit, the one under the pointer or
  // the first. enter or space presses the lit one. a real move of the mouse takes the highlight back
  var kb = null, kbCol = -1, mouseOn = null, mouseAt = [-1, -1];
  function keyRows() {
    var rows = [];
    [].forEach.call(ui.panel.querySelectorAll('button'), function (b) {
      if (b === ui.close || b.disabled || b.classList.contains('wait') || !b.offsetParent) return;
      var acts = b.parentNode.classList.contains('acts') ? b.parentNode : null, last = rows[rows.length - 1];
      if (acts && last && last.acts === acts) return last.push(b);
      var r = [b];
      r.acts = acts;
      rows.push(r);
    });
    return rows;
  }
  function keyLight(b) {
    if (kb) kb.classList.remove('kb');
    kb = b;
    if (!b) kbCol = -1;
    else {
      b.classList.add('kb');
      if (b.scrollIntoView) b.scrollIntoView({ block: 'nearest' });
    }
    box.classList.toggle('keys', !!b);
  }
  function keyNav(key) {
    var rows = keyRows(), from = kb || mouseOn, at = -1, c = 0;
    if (!rows.length) return;
    rows.forEach(function (r, i) { var k = r.indexOf(from); if (k >= 0) at = i, c = k; });
    if (at < 0) {
      kbCol = -1;
      return keyLight(rows[0][0]);
    }
    if (key === 'ArrowLeft' || key === 'ArrowRight') {
      var to = c + (key === 'ArrowRight' ? 1 : -1);
      if (to < 0 || to >= rows[at].length) return keyLight(rows[at][c]);
      keyLight(rows[at][to]);
      kbCol = to;
      return;
    }
    var col = kbCol < 0 ? c : kbCol, n = rows.length, r = rows[(at + (key === 'ArrowDown' ? 1 : -1) + n) % n];
    keyLight(r[Math.min(col, r.length - 1)]);
    kbCol = col;
  }
  function keys(e) {
    if (!box || !box.parentNode) return;
    e.stopPropagation();
    if (e.type === 'keydown' && /^Arrow(Up|Down|Left|Right)$/.test(e.key)) {
      e.preventDefault();
      if (!busy) keyNav(e.key);
      return;
    }
    if (e.type === 'keydown' && (e.key === 'Enter' || e.key === ' ') && kb && kb.parentNode && !busy) {
      e.preventDefault();
      if (!e.repeat) kb.click();
      return;
    }
    // the repeats of the press that opened it (escape, app_main.cpp esckey.h) close nothing
    if (isEscKey(e) && e.type === 'keydown' && !e.repeat && !busy) close();
  }

  var busy = false, pending = null, touchOpened = false;
  // while the engine loads (Module.engineLoading, app_main.cpp: what a state save refuses as "the game is
  // loading") save state, load state and each slot's load are greyed and take no tap; a slot's download and
  // delete stay. greyed at once, back a quarter second after the loading ended (no flicker between files)
  var loadingOff = null;
  function waitOn(on) {
    [ui.ss, ui.ls].concat([].slice.call(ui.states.querySelectorAll('.sl'))).forEach(function (b) { b.classList.toggle('wait', on); });
  }
  function loadingShown() {
    if (!ui.ss) return;
    clearTimeout(loadingOff);
    loadingOff = null;
    if (Module.engineLoading) return waitOn(true);
    if (ui.ss.classList.contains('wait')) loadingOff = setTimeout(function () { loadingOff = null; waitOn(!!Module.engineLoading); }, 250);
  }
  Module.onEngineLoading = loadingShown;
  // how: 'touch' when the five finger tap opened it (pointers.cpp), none for escape
  function open(how) {
    if (box && box.parentNode) return;
    if (!box) build();
    touchOpened = how === 'touch';
    openedAt = Date.now();
    Module.saveBoxOpen = 1;
    document.documentElement.classList.add('boxopen');
    // a mouse locked for the game (app_main.cpp, a scene that recentres it) is the box's again
    if (document.pointerLockElement && document.exitPointerLock) document.exitPointerLock();
    // the sound holds with the game, as on a hidden page (index.html holdAudio)
    if (Module._bloomoo_audio_hold) Module._bloomoo_audio_hold(1);
    document.documentElement.appendChild(box);
    place();
    window.addEventListener('keydown', keys, true);
    window.addEventListener('keyup', keys, true);
    keyLight(null);
    pending = null;
    mainView(true);
    say('');
    // the zip is made now, so the button can hand it over inside the tap (ios's share sheet
    // needs the gesture, which an await would lose); the game is held, the saves stay as they are
    semShow();
    loadingShown();
    prepared = null;
    if (touchOpened) return;
    ui.dl.disabled = true;
    ui.dl.textContent = 'Download save (packing…)';
    packSaves(DIR, GAME, new Date(), STORE).then(function (p) {
      prepared = p;
      if (!p) say('No saves yet.');
    }).then(function () {
      ui.dl.disabled = !prepared;
      ui.dl.textContent = 'Download save';
    }, function (e) {
      ui.dl.textContent = 'Download save';
      say(e.message, true);
    });
  }
  // the visual viewport (what is on screen: safari's bars and its keyboard leave less, a zoomed page shows a part)
  // in the layout viewport's pixels, where a fixed box goes; again whenever the page changes size (ios settles
  // its sizes late after a rotation)
  function place() {
    if (!box || !box.parentNode) return;
    var s = box.style, vv = window.visualViewport;
    var l = 0, t = 0, w = window.innerWidth, h = window.innerHeight;
    if (vv && vv.width > 0 && vv.height > 0) {
      l = vv.offsetLeft;
      t = vv.offsetTop;
      w = vv.width;
      h = vv.height;
    }
    s.left = l + 'px';
    s.top = t + 'px';
    s.width = w + 'px';
    s.height = h + 'px';
  }
  if (typeof ResizeObserver !== 'undefined') new ResizeObserver(place).observe(Module.canvas);
  window.addEventListener('resize', place);
  window.addEventListener('orientationchange', place);
  if (window.visualViewport) {
    window.visualViewport.addEventListener('resize', place);
    window.visualViewport.addEventListener('scroll', place);
  }
  function close() {
    if (!box || !box.parentNode || busy) return;
    if (saveReady) forgetSaved();
    box.parentNode.removeChild(box);
    box.style.display = '';
    window.removeEventListener('keydown', keys, true);
    window.removeEventListener('keyup', keys, true);
    Module.saveBoxOpen = 0;
    document.documentElement.classList.remove('boxopen');
    if (Module.syncAudioHold) Module.syncAudioHold();
    else if (Module._bloomoo_audio_hold) Module._bloomoo_audio_hold(0);
  }

  function saveLink(blob, name, said) {
    said = said || say;
    var url = URL.createObjectURL(blob);
    var a = document.createElement('a');
    a.href = url;
    a.download = name;
    a.style.display = 'none';
    document.documentElement.appendChild(a);
    a.click();
    a.parentNode.removeChild(a);
    setTimeout(function () { URL.revokeObjectURL(url); }, 60000);
    said('Saved as ' + name);
  }
  function download() {
    if (prepared) handOver(prepared);
  }
  // a zip {name, bytes} to the user: a download, or the share sheet
  function handOver(p, said) {
    said = said || say;
    var blob = new Blob([p.bytes], { type: 'application/zip' });
    var file = null;
    try { file = new File([blob], p.name, { type: 'application/zip' }); } catch (e) {}
    // the installed ios app has no downloads: the share sheet (save to files) instead
    if (file && navigator.canShare && navigator.share && navigator.canShare({ files: [file] })) {
      navigator.share({ files: [file] }).then(function () {
        said('Shared ' + p.name);
      }, function (e) {
        if (e && e.name === 'AbortError') return said('');
        saveLink(blob, p.name, said);
      });
      return;
    }
    saveLink(blob, p.name, said);
  }

  function picked() {
    var f = ui.file.files && ui.file.files[0];
    if (!f) return;
    if (f.size > MAX_TOTAL) return say('That file is too big to be a save.', true);
    say('Reading ' + f.name + '…');
    readSaveFile(f, GAME).then(function (files) {
      pending = { files: files, name: f.name, play: files.play || null, states: files.states || null };
      if (!savedFiles().length) return replace();
      mainView(false);
      say('Replace the saves on this device with ' + f.name + ' (' + files.length + ' file' +
        (files.length === 1 ? '' : 's') + ')? The current saves will be lost.');
    }).catch(function (e) {
      pending = null;
      say(f.name + ': ' + e.message, true);
    });
  }
  function replace() {
    if (!pending || busy) return;
    var files = pending.files, play = pending.play || null, states = pending.states && pending.states.has ? pending.states.files : null;
    busy = true;
    ui.yes.disabled = ui.no.disabled = ui.dl.disabled = ui.load.disabled = ui.ss.disabled = ui.ls.disabled = true;
    say('Loading…');
    // nothing on disk changes before this point; the game stays held until the reload
    // the zip's play time too, once the game that ran has written its own on its way out (its play clock)
    // and its state slots, once the game that ran is gone (a zip of before: they stay)
    function put(list) {
      putSaves(DIR, list);
      settingsBack();
      playBack(play);
      if (states) putStoreStates(STORE, states).catch(function (e) { console.warn('states: ' + (e && e.message)); });
    }
    replaceSaves(DIR, files).then(function () {
      say('Loaded, restarting…');
      // the game ends and starts again in this page; what it writes on its way out goes under these
      // (the box holds the game: it closes first, or the game never gets to end)
      setTimeout(function () {
        busy = false;
        ui.yes.disabled = ui.no.disabled = ui.dl.disabled = ui.load.disabled = ui.ss.disabled = ui.ls.disabled = false;
        close();
        Module.reloadInGame(function () { put(files); }, 'saves loaded back');
      }, 150);
    }, function (e) {
      busy = false;
      ui.yes.disabled = ui.no.disabled = ui.dl.disabled = ui.load.disabled = ui.ss.disabled = ui.ls.disabled = false;
      say(e.message, true);
    });
  }

  // held "save state": the slot's zip, handed over at the release (semSaveFile)
  var stateFile = null;
  function handStateFile() {
    var p = stateFile;
    stateFile = null;
    if (p) p.then(function (f) { if (f) handOver(f); });
  }
  // ios: a finger's release after the hold is no gesture (holdPick), and the share sheet or a download needs one.
  // the file, once saved, waits for a tap on the button, which then says so (SAVE_TAP_MS), and that tap's click
  // hands it over
  var SAVE_TAP_MS = 15000, saveReady = null, saveReadyOff = null;
  function handStateNextTap() {
    var p = stateFile;
    stateFile = null;
    if (!p) return;
    p.then(function (f) {
      if (!f || !ui.ss) return;
      saveReady = f;
      ui.ss.textContent = 'Tap to save the state file';
      ui.ss.classList.add('held');
      clearTimeout(saveReadyOff);
      saveReadyOff = setTimeout(forgetSaved, SAVE_TAP_MS);
    });
  }
  function forgetSaved() {
    clearTimeout(saveReadyOff);
    saveReady = null;
    if (!ui.ss) return;
    ui.ss.textContent = 'Save state';
    ui.ss.classList.remove('held');
  }
  function handSaved() {
    var f = saveReady;
    forgetSaved();
    ui.ss.longDone = false;
    handOver(f);
  }
  // the box's state buttons and slots
  function semBusy(on) {
    busy = on;
    if (ui.ss) ui.ss.disabled = ui.ls.disabled = ui.load.disabled = on;
  }
  function semSize(n) {
    return n < 1048576 ? Math.max(1, Math.round(n / 1024)) + ' kB' : (n / 1048576).toFixed(1) + ' MB';
  }
  // "save state": a new slot. a promise of its row, null when the engine refused (the box says why)
  function semSaveTap() {
    if (busy) return Promise.resolve(null);
    semBusy(true);
    say('Saving state…');
    return semSave().then(function (row) {
      say('State saved (' + semSize(row.size) + ').');
      return row;
    }, function (e) {
      say('No state saved: ' + semWhy(e) + '.', true);
      return null;
    }).then(function (row) {
      semBusy(false);
      return semShow().then(function () { return row; });
    });
  }
  // a load from the box shows at once:
  // in the tap itself, before the state is read from
  // indexeddb and checked, the box goes out of sight and the engine darkens the running game's picture with
  // "loading save state..." from its next frame on; the state's own picture (screenshot.webp) and cursor take its
  // place once its zip is read (Module.semRequest's check carries it, app_main.cpp). the box stays open to the game
  // the while (Module.saveBoxOpen: the game held, a finger's events dropped) and closes once the game takes the
  // state; a load that fails or is refused brings the box back over the game's own picture with why
  function semLoadShown() {
    semBusy(true);
    say('');
    Module.stateLoading = 1;
    if (box) box.style.display = 'none';
    // the engine out of its 100 ms sleep under the box, its dim drawn in this frame (app_main.cpp boxSleep)
    if (Module.wakeEngine) Module.wakeEngine();
  }
  function semLoadBack(why) {
    delete Module.stateLoading;
    if (box) box.style.display = '';
    semBusy(false);
    say(why, true);
  }
  function semLoadSlot(id) {
    if (busy) return;
    semLoadShown();
    semZip(id).then(semLoad).catch(function (e) { semLoadBack('Not loaded: ' + semWhy(e) + '.'); });
  }
  // the newest: the box's first slot, as listed; the store asked only while the list is not there yet
  function semLoadNewest() {
    if (busy) return;
    var first = ui.states && ui.states.querySelector('.state');
    if (first) return semLoadSlot(first.semId);
    semList().then(function (rows) {
      if (!rows.length) return say('No state saved yet.', true);
      semLoadSlot(rows[0].id);
    }, function (e) { say(e.message, true); });
  }
  // the slots under the buttons, the newest first: its picture, its line, load / download / delete
  var semUrls = [];
  function semShow() {
    return semList().then(function (rows) {
      if (!ui.states) return;
      ui.states.textContent = '';
      semUrls.splice(0).forEach(function (u) { URL.revokeObjectURL(u); });
      rows.forEach(function (r) {
        var row = el('div', 'state', '', ui.states);
        row.setAttribute('data-id', r.id);
        row.semId = r.id;
        var im = el('img', '', '', row);
        im.alt = '';
        if (r.thumb) {
          var u = URL.createObjectURL(new Blob([r.thumb], { type: 'image/webp' }));
          semUrls.push(u);
          im.src = u;
        }
        var side = el('div', 'side', '', row);
        el('div', 'what', semStateLine(r), side);
        var acts = el('div', 'acts', '', side);
        el('button', 'sl', 'Load', acts).onclick = function () { semLoadSlot(r.id); };
        el('button', 'sd', 'Download', acts).onclick = function () {
          semZip(r.id).then(function (z) {
            handOver({ name: stateName(new Date(r.savedAt * 1000), GAME), bytes: z });
          }, function (e) { say(e.message, true); });
        };
        // one tap deletes (no second tap)
        var del = el('button', 'sx', 'Delete', acts);
        del.onclick = function () {
          if (busy) return;
          semDelete(r.id).then(semShow, function (e) { say(e.message, true); });
        };
      });
      if (Module.engineLoading) waitOn(true);
      // two and a half rows high: the third row cut in its middle says there is more below
      var rs = ui.states.children;
      ui.states.style.maxHeight = rs.length > 2 ? Math.round(rs[2].offsetTop - rs[0].offsetTop + rs[2].offsetHeight / 2 + 8) + 'px' : '';
    }, function (e) { say(e.message, true); });
  }
  // held "save state": saved into a slot and handed over as its zip at the release
  function semSaveFile() {
    stateFile = semSaveTap().then(function (row) {
      if (!row) return null;
      return semZip(row.id).then(function (z) { return { name: stateName(new Date(row.savedAt * 1000), GAME), bytes: z }; }, function () { return null; });
    });
    ui.ss.disabled = false;
  }
  // a state file picked by a held "load state": a state loads at once (no "Load this state?" in the
  // box), what cannot load says why in the box's message; a save or all data zip picked there asks as a dropped one
  function statePicked() {
    var f = ui.stateFile.files && ui.stateFile.files[0];
    if (!f || busy) return;
    if (f.size > MAX_STATE + MAX_FILE) return say('That file is too big to be a state.', true);
    readDropped(f, true);
  }

  // a zip dropped on the page over the game (web/disc.js; src/platform/dropzip.h is the launcher's and the desktop's)
  // or a state file picked: what it is by its content alone, never its name, and nothing done before the
  // confirmation in the box (what it is, of which game and release, when, what it replaces; "Load" or "Import" and
  // "Cancel"). what cannot load here says the same refusal the box's own load does
  function releaseWords(r) {
    if (!r) return 'any release';
    if (r === 'packed') return 'packed game';
    return /^disc-/.test(r) ? 'disc ' + r.slice(5) : r;
  }
  function gameWords() { return GAME + (STORE !== GAME ? ' (disc)' : ''); }
  // picked: a state picked by the box's held "load state" loads without the confirmation
  function readDropped(f, picked) {
    if (busy) return;
    if (f.size > MAX_STATE + MAX_TOTAL) return say(f.name + ': ' + NOT_OURS, true);
    mainView(true);
    say('Reading ' + f.name + '…');
    var bytes = null;
    var refuse = function (why) { mainView(true); say(f.name + ': ' + why, true); };
    f.arrayBuffer().then(function (b) {
      bytes = new Uint8Array(b);
      return readZip(bytes, MAX_STATE).catch(function () { throw new Error(NOT_OURS); });
    }).then(function (entries) {
      var games = (self.GAMES || []).map(function (g) { return { id: g.id, save: g.save }; });
      var d = dropOf(entries, { game: GAME, release: Module.stateRelease, known: games.map(function (g) { return g.id; }) });
      if (d.why) throw new Error(d.why);
      var now = function (act) { act(); };
      if (d.kind === 'state') return (picked ? now : function (act) {
        confirmView('Load this state? Save state of ' + d.game + ', ' + releaseWords(d.meta.release) + ', ' +
          semStateLine(d.meta) + '. It replaces the running game.', 'Load', act);
      })(function () {
        if (busy) return;
        confirmAct = null;
        mainView(true);
        semLoadShown();
        semLoad(bytes).catch(function (e) { semLoadBack(f.name + ': ' + semWhy(e)); });
      });
      if (d.kind === 'data') {
        var n = Object.keys(d.data.games).length, discs = Object.keys(d.data.discs || {}).length;
        return confirmView('Load all data? ' + n + (n === 1 ? " game's" : " games'") + ' saves, the settings and play records' +
          (discs ? ', ' + discs + (discs === 1 ? ' disc' : ' discs') : '') + '. It replaces all saves and the settings; the game starts again.', 'Load',
        function () { loadAllHere(games, d.data); });
      }
      if (d.kind === 'game') {
        pending = { files: d.files, name: f.name, play: d.play || null, states: d.states || null };
        return confirmView('Replace ' + (d.oldRikn ? 'RiKN' : gameWords()) + "'s saves only with " + f.name + ' (' + d.files.length + ' file' + (d.files.length === 1 ? '' : 's') +
          ')? The current saves will be lost; the game starts again.', 'Import', null);
      }
      throw new Error(NOT_OURS);
    }).catch(function (e) {
      pending = null;
      refuse(semWhy(e));
    });
  }
  // the settings an all data load wrote, put back once the game that ran has ended (null: none); the page's own
  // fullscreen key as it stands then
  var keptSettings = null;
  function playBack(play) {
    if (!play) return;
    try { localStorage.setItem('bloomooSettings', JSON.stringify(withPlay(JSON.parse(localStorage.getItem('bloomooSettings') || '{}'), GAME, play))); } catch (e) {}
  }
  function settingsBack() {
    if (keptSettings === null) return;
    try {
      var j = JSON.parse(keptSettings), now = JSON.parse(localStorage.getItem('bloomooSettings') || '{}');
      delete j.fullscreen;
      if ('fullscreen' in now) j.fullscreen = now.fullscreen;
      localStorage.setItem('bloomooSettings', JSON.stringify(j));
    } catch (e) {}
    keptSettings = null;
  }
  // all data over a running game: the other games' stores (and discs) as the launcher's "load all data" writes them,
  // the settings with them; the running game's own folder as a load of its saves does (the game starts again)
  function loadAllHere(games, d) {
    if (busy || !self.BloomooTileMenu || !BloomooTileMenu.writeData) return say('this page cannot load all data here.', true);
    var mine = STORE !== GAME ? (d.discs || {})[STORE] : d.games[GAME];
    // (the state slots of every store it covers, this game's too: they are no mount, the page writes them now)
    var rest = { games: {}, discs: {}, settings: d.settings, stats: d.stats, states: d.states || {} };
    Object.keys(d.games).forEach(function (k) { if (k !== GAME || STORE !== GAME) rest.games[k] = d.games[k]; });
    Object.keys(d.discs || {}).forEach(function (k) { if (k !== STORE) rest.discs[k] = d.discs[k]; });
    // the running game's store is the game's own mount: written here, not by a second mount of it
    if (STORE === GAME) delete rest.games[GAME];
    busy = true;
    say('Loading…');
    BloomooTileMenu.writeData(games, rest).then(function (r) {
      busy = false;
      confirmAct = null;
      // the running game writes its own copy of the settings on its way out (playtime.cpp, the time played since its
      // last write): the loaded ones go in again after it, as its saves do
      if (r && r.settings) try { keptSettings = localStorage.getItem('bloomooSettings'); } catch (e) {}
      if (mine) {
        pending = { files: mine, name: 'all data' };
        return replace();
      }
      say('Loaded, restarting…');
      setTimeout(function () { close(); Module.reloadInGame(settingsBack, 'all data loaded'); }, 150);
    }, function (e) {
      busy = false;
      say(e.message, true);
    });
  }
  // the same ways for the launcher's menu of a game (web/tilemenu.js), on that game's folder
  api.page = { flush: flushSaves, files: savedFiles, pack: packSaves, handOver: handOver, read: readSaveFile, replace: replaceSaves,
    // a store's state slots for a zip and back (web/tilemenu.js: a game's menu, all data)
    states: { read: storeStates, write: putStoreStates },
    // the semantic state's ways, for the checks too (tests/web/semstate_e2e.js)
    sem: { ask: semAsk, save: semSave, load: semLoad, list: semList, zip: semZip, put: semPut, remove: semDelete, read: semStateFromZip } };
  // the box only once a game runs: the launcher has none
  if (!Module.gameId) return;
  // a zip dropped on the page while the game runs (web/disc.js)
  // kind 'gamedata': a zip of a game's data (web/disc.js isGameData), refused here as the desktop's game box does
  // (src/platform/dropzip.cpp decide)
  Module.saveBoxDrop = function (f, kind) {
    if (busy) return;
    open();
    if (kind === 'gamedata') {
      mainView(true);
      return say(f.name + ': ' + GAME_DATA_HERE, true);
    }
    readDropped(f);
  };
  Module.showSaveBox = open;
  Module.hideSaveBox = close;
  // a state the game could not start from (index.html keeps the engine's reason over the restart): said in the box
  if (self.bloomooStateNote) {
    var note = self.bloomooStateNote;
    self.bloomooStateNote = null;
    (function wait() {
      if (!Module.gameMs) return setTimeout(wait, 200);
      open();
      // (after the box's own first words)
      setTimeout(function () { say('Not loaded: ' + semWhy(note) + '.', true); }, 600);
    })();
  }
})();
