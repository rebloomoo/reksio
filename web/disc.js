// a game's own disc image on the page: dropped on the page or picked by the
// launcher's "load custom iso", it is a File the engine reads in place (src/platform/isofs_web.cpp), never loaded
// whole. the engine takes it as "webdisc:<id>/<name>" (Module.disc.take, while the launcher says Module.discOpen),
// identifies it and shows its engine picker (gamepicker.cpp discChosen), as on the desktop.
// the main thread reads a slice of the File and awaits it. a worker thread of the threaded build cannot await: the
// disc reader here, a plain worker holding every File, reads for it with FileReaderSync straight into the wasm memory;
// the two meet on a block of that memory (isofs_web.cpp Ask: state 0 idle, 1 asked, 2 answered at +0, the file's id
// +4, the offset a double at +8, the length +16, the place +20, ok +24).
// a disc that ran has its game's files kept in the origin's private file system, a folder each:
// discs/<key>/files.bin (one pack, src/platform/isofs.h packOf; the engine says which files, discid.h keptFiles, and
// the key, keptKey) and kept.json, when the browser's quota has room for it and 256 mb more; no room: it runs for this
// session only and its row says so, no other disc's pack goes for it. a pack is written as files.bin.part, read back,
// renamed, and only then its kept.json written: a folder without a whole record (or whose pack is not the size and
// header the record says) is never offered, it goes at the next visit and the settings say so. the launcher's settings
// have a row a disc, most recent first, that runs its pack (the engine identifies it as the disc). what an earlier
// build kept (discs/disc.iso, a whole image; discs/files.bin, one pack for all) is converted at the launcher, its row
// saying "converting n%", and goes only once its folder's pack is whole.
// the pure parts also run under node (tests/web/disc_test.js)
(function (root) {
  'use strict';

  // the path the engine is handed
  function discPath(id, name) { return 'webdisc:' + id + '/' + String(name || 'disc.iso').replace(/[\r\n]/g, ' '); }

  // one ask of a worker thread answered, when there is one: true; null when its file is not here yet (a message
  // still to come), false when nothing is asked. readSync(file, off, n) -> ArrayBuffer
  function serveAsk(mem, ctl, files, readSync) {
    var buf = mem.buffer, i32 = new Int32Array(buf), at = ctl >> 2;
    if (Atomics.load(i32, at) !== 1) return false;
    var id = i32[at + 1], n = i32[at + 4], to = i32[at + 5] >>> 0, off = new Float64Array(buf, ctl + 8, 1)[0];
    var f = files[id];
    if (!f) return null;
    var ok = 0;
    try {
      var b = readSync(f, off, n);
      if (b && b.byteLength === n) {
        // the memory may have grown while it read
        new Uint8Array(mem.buffer).set(new Uint8Array(b), to);
        ok = 1;
      }
    } catch (e) { ok = 0; }
    i32 = new Int32Array(mem.buffer);
    i32[at + 6] = ok;
    Atomics.store(i32, at, 2);
    Atomics.notify(i32, at);
    return true;
  }

  // the disc reader's body (a worker of its own, made from this text): asks answered for a while, then a turn for its
  // messages (a file, a new instance's block)
  function readerMain() {
    var mem = null, ctl = 0, files = {};
    function readSync(f, off, n) { return new FileReaderSync().readAsArrayBuffer(f.slice(off, off + n)); }
    self.onmessage = function (e) {
      var d = e.data || {};
      if (d.file) files[d.id] = d.file;
      if (d.memory) { mem = d.memory; ctl = d.ctl; }
    };
    (function loop() {
      var until = Date.now() + 200;
      while (mem && Date.now() < until) {
        var i32 = new Int32Array(mem.buffer), v = Atomics.load(i32, ctl >> 2);
        if (v !== 1) { Atomics.wait(i32, ctl >> 2, v, 50); continue; }
        if (serveAsk(mem, ctl, files, readSync) === null) break;
      }
      setTimeout(loop, mem ? 0 : 20);
    })();
  }
  function readerSource() { return serveAsk.toString() + '\n(' + readerMain.toString() + ')();\n'; }

  // a pack of a disc's files written (src/platform/isofs.h packOf: the engine makes its header and the copies): the
  // header at 0, then each copy [from, size, to] of the source file in pieces, each piece read back and compared, so a
  // pack that is there is whole and right. h: a sync access handle's write, read, truncate, flush; readSync(file, a, b)
  // -> Uint8Array; progress(done, total) now and then. throws on a short write or a piece that reads back otherwise
  function packCopy(src, header, copies, h, readSync, progress) {
    var step = 8 << 20, total = 0, done = 0;
    for (var i = 0; i < copies.length; i += 3) total += copies[i + 1];
    h.truncate(0);
    function put(b, at) {
      if (h.write(b, { at: at }) !== b.length) throw new Error('short write');
      var back = new Uint8Array(b.length);
      if (h.read(back, { at: at }) !== b.length) throw new Error('short read back');
      for (var k = 0; k < b.length; k++) if (back[k] !== b[k]) throw new Error('the copy reads back otherwise at ' + (at + k));
    }
    if (header && header.length) put(header, 0);
    for (var c = 0; c < copies.length; c += 3) {
      var from = copies[c], size = copies[c + 1], to = copies[c + 2];
      for (var at = 0; at < size; at += step) {
        var n = Math.min(step, size - at), b = readSync(src, from + at, from + at + n);
        if (b.length !== n) throw new Error('the disc read short');
        put(b, to + at);
        done += n;
        if (progress) progress(done, total);
      }
    }
    h.flush();
  }

  // the copy into opfs, in a worker (safari has no writable stream on the main thread): {file, to, header, copies}
  // (no copies: the whole file). answers {ok}, {why}, {done, total} on the way
  function copierMain() {
    self.onmessage = function (e) {
      var d = e.data, last = 0;
      navigator.storage.getDirectory().then(function (top) {
        return top.getDirectoryHandle('discs', { create: true });
      }).then(function (dir) {
        return d.dir ? dir.getDirectoryHandle(d.dir, { create: true }) : dir;
      }).then(function (dir) {
        return dir.getFileHandle(d.to, { create: true });
      }).then(function (fh) {
        return fh.createSyncAccessHandle();
      }).then(function (h) {
        try {
          var rd = new FileReaderSync();
          var copies = d.copies ? Array.prototype.slice.call(d.copies) : [0, d.file.size, 0];
          packCopy(d.file, d.header || null, copies, h, function (f, a, b) { return new Uint8Array(rd.readAsArrayBuffer(f.slice(a, b))); }, function (done, total) {
            if (Date.now() - last > 250) { last = Date.now(); self.postMessage({ done: done, total: total }); }
          });
          h.close();
          self.postMessage({ ok: true });
        } catch (err) {
          try { h.close(); } catch (e2) {}
          self.postMessage({ why: String(err && err.message || err) });
        }
      }).catch(function (err) { self.postMessage({ why: String(err && err.message || err) }); });
    };
  }
  function copierSource() { return packCopy.toString() + '\n(' + copierMain.toString() + ')();\n'; }

  // what a kept record says: {name, label, size, at, headerSize, headerHash, version: 3} in a disc's own folder
  // (discs/<key>/kept.json); of the builds before, at discs/kept.json: {name, size, version: 2} for the one pack
  // (discs/files.bin), {name, size} for a whole image (discs/disc.iso)
  function keptKind(m) {
    if (!m || typeof m.name !== 'string' || !(m.size > 0)) return '';
    if (m.version === 3) return typeof m.headerHash === 'number' && m.headerSize > 0 ? 'disc' : '';
    return m.version === 2 ? 'files' : 'image';
  }
  // a pack's header as its record has it: fnv-1a 32 of its bytes
  function fnv32(b) {
    var h = 0x811c9dc5;
    for (var i = 0; i < b.length; i++) h = Math.imul(h ^ b[i], 0x01000193) >>> 0;
    return h;
  }
  // the records in the order the rows show them: the most recent first
  function byRecent(list) { return list.slice().sort(function (a, b) { return (b.at || 0) - (a.at || 0); }); }

  // room for a copy of `size` bytes: the quota less what is used, a margin left for the game's own data and saves
  function roomFor(size, est) {
    if (!est || !est.quota) return false;
    return est.quota - (est.usage || 0) - size > (256 << 20);
  }

  // a zip's file names from its central directory alone (src/platform/isofs.h zipNames), zip64 too: size, and
  // readSlice(a, b) -> Promise<Uint8Array> of those bytes. -> Promise<[names]>, null when it is no zip read here
  function zipNames(size, readSlice) {
    var tailLen = Math.min(size, 22 + 65535), tailAt = size - tailLen;
    if (size < 22) return Promise.resolve(null);
    var u64 = function (v, o) { return v.getUint32(o, true) + v.getUint32(o + 4, true) * 4294967296; };
    return readSlice(tailAt, size).then(function (tail) {
      var v = new DataView(tail.buffer, tail.byteOffset, tail.byteLength), eocd = -1;
      for (var i = tail.length - 22; i >= 0; i--)
        if (v.getUint32(i, true) === 0x06054b50 && i + 22 + v.getUint16(i + 20, true) <= tail.length) { eocd = i; break; }
      if (eocd < 0 || v.getUint16(eocd + 4, true) || v.getUint16(eocd + 6, true)) return null;
      var count = v.getUint16(eocd + 10, true), cdSize = v.getUint32(eocd + 12, true), cdOff = v.getUint32(eocd + 16, true);
      var where = Promise.resolve({ count: count, cdSize: cdSize, cdOff: cdOff });
      if (count === 0xffff || cdSize === 0xffffffff || cdOff === 0xffffffff) {
        var at = tailAt + eocd;
        if (at < 20) return null;
        where = readSlice(at - 20, at).then(function (loc) {
          var lv = new DataView(loc.buffer, loc.byteOffset, loc.byteLength);
          if (lv.getUint32(0, true) !== 0x07064b50) return null;
          var z = u64(lv, 8);
          return readSlice(z, z + 56).then(function (b) {
            var zv = new DataView(b.buffer, b.byteOffset, b.byteLength);
            if (b.length < 56 || zv.getUint32(0, true) !== 0x06064b50) return null;
            return { count: u64(zv, 32), cdSize: u64(zv, 40), cdOff: u64(zv, 48) };
          });
        });
      }
      return where.then(function (w) {
        if (!w || w.cdOff + w.cdSize > size || w.cdSize > (256 << 20)) return null;
        return readSlice(w.cdOff, w.cdOff + w.cdSize).then(function (cd) {
          var cv = new DataView(cd.buffer, cd.byteOffset, cd.byteLength), o = 0, names = [];
          var latin = new TextDecoder('latin1');
          for (var k = 0; k < w.count; k++) {
            if (o + 46 > cd.length || cv.getUint32(o, true) !== 0x02014b50) return null;
            var nl = cv.getUint16(o + 28, true), xl = cv.getUint16(o + 30, true), cl = cv.getUint16(o + 32, true);
            if (o + 46 + nl + xl + cl > cd.length) return null;
            var raw = cd.subarray(o + 46, o + 46 + nl), name;
            try { name = new TextDecoder('utf-8', { fatal: true }).decode(raw); } catch (e) { name = latin.decode(raw); }
            o += 46 + nl + xl + cl;
            if (!/\/$/.test(name)) names.push(name);
          }
          return names;
        });
      });
    }).catch(function () { return null; });
  }

  // a game's data by its files' names alone (src/platform/dropzip.h isGameData, the same rule): the marks of a saves
  // zip, a state and all data first (at the top or in the one folder around them: never game data), then a game's
  // dane/application.def, an engine dll or an ann file
  function isGameData(names) {
    var game = false;
    for (var i = 0; i < names.length; i++) {
      var l = String(names[i]).toLowerCase().replace(/\\/g, '/'), base = l.slice(l.lastIndexOf('/') + 1);
      var depth = l.split('/').length - 1;
      if (depth <= 1 && (base === '.bloomoo-game' || base === 'bloomoo-data.json' || base === 'state.json')) return false;
      // what macos and windows add (savezip.h junk)
      var orig = String(names[i]), ob = orig.slice(orig.lastIndexOf('/') + 1);
      if (orig === '__MACOSX' || orig.indexOf('__MACOSX/') === 0 || ob === '.DS_Store' || ob.indexOf('._') === 0 || ob === 'Thumbs.db') continue;
      if (l === 'dane/application.def' || /\/dane\/application\.def$/.test(l)) game = true;
      if (base === 'bloomoodll.dll' || base === 'dpiklib.dll' || (base.indexOf('piklib') === 0 && base.length > 10 && /\.dll$/.test(base))) game = true;
      if (base.length > 4 && /\.ann$/.test(base)) game = true;
    }
    return game;
  }

  var api = { discPath: discPath, serveAsk: serveAsk, readerMain: readerMain, readerSource: readerSource, roomFor: roomFor,
    packCopy: packCopy, copierSource: copierSource, keptKind: keptKind, fnv32: fnv32, byRecent: byRecent,
    zipNames: zipNames, isGameData: isGameData };
  if (typeof module !== 'undefined' && module.exports) module.exports = api;
  if (typeof document === 'undefined' || typeof Module === 'undefined') return;
  root.BloomooDisc = api;

  // the files of this page's life (a new instance keeps them: Module outlives it), the one waiting for the launcher
  var files = [], kept = {}, pending = '', reader = null, input = null;
  function workerOf(src) {
    var u = URL.createObjectURL(new Blob([src], { type: 'text/javascript' }));
    var w = new Worker(u);
    setTimeout(function () { URL.revokeObjectURL(u); }, 10000);
    return w;
  }
  // a file for the engine: waiting for the launcher (Module.disc.take), or for its conversion (convertTake)
  function add(file, fromKept, convert) {
    var id = files.length;
    files.push(file);
    if (fromKept) kept[id] = true;
    if (reader) reader.postMessage({ id: id, file: file });
    var p = discPath(id, file.name);
    if (convert) converting = p;
    else pending = p;
    console.log('disc: ' + file.name + ' (' + (file.size / 1048576).toFixed(1) + ' MB) for the ' + (convert ? 'conversion' : 'launcher'));
    return p;
  }
  function idOf(path) { var m = /^webdisc:(\d+)\//.exec(path || ''); return m ? +m[1] : -1; }

  // what is kept: key -> its record (discs/<key>/kept.json), the discs of this session that could not be kept
  // (key -> {label, id, at, note}), what an earlier build kept and is being converted ({kind, name, note}), and how many
  // unfinished copies a visit before left (gone now)
  var keptDiscs = {}, sessionDiscs = {}, legacy = null, cleanedCount = 0, converting = '', convertedKey = '';
  function discsDir() { return navigator.storage.getDirectory().then(function (top) { return top.getDirectoryHandle('discs', { create: true }); }); }
  function fileOf(dir, name) { return dir.getFileHandle(name).then(function (h) { return h.getFile(); }); }
  function named(f, name) {
    try { return new File([f], name, { type: f.type }); } catch (e) { return f; }
  }
  // a folder's record and pack checked: the record whole, the pack of its size and its header's hash
  function checkFolder(dir) {
    return fileOf(dir, 'kept.json').then(function (f) { return f.text(); }).then(function (t) {
      var m = JSON.parse(t);
      if (keptKind(m) !== 'disc') throw new Error('no whole record');
      return fileOf(dir, 'files.bin').then(function (f) {
        if (f.size !== m.size) throw new Error('the pack is not its size');
        return f.slice(0, m.headerSize).arrayBuffer();
      }).then(function (b) {
        if (fnv32(new Uint8Array(b)) !== m.headerHash) throw new Error('the pack is not its header');
        return m;
      });
    });
  }
  function scanKept() {
    if (!navigator.storage || !navigator.storage.getDirectory) return Promise.resolve();
    return discsDir().then(function (top) {
      var names = [], topRecord = null;
      return (async function () { for await (var e of top.entries()) names.push([e[0], e[1].kind]); })().then(function () {
        return Promise.all(names.filter(function (n) { return n[1] === 'directory'; }).map(function (n) {
          return top.getDirectoryHandle(n[0]).then(checkFolder).then(function (m) { keptDiscs[n[0]] = m; }, function (e) {
            // a copy cut short (files.bin.part, no record) or broken: never offered, and gone
            cleanedCount++;
            console.log('disc: an unfinished copy removed (' + n[0] + ': ' + (e && e.message) + ')');
            return top.removeEntry(n[0], { recursive: true }).catch(function () {});
          });
        }));
      }).then(function () {
        // what an earlier build kept at the top
        return fileOf(top, 'kept.json').then(function (f) { return f.text(); }).then(function (t) { topRecord = JSON.parse(t); }, function () {});
      }).then(function () {
        var kind = keptKind(topRecord), file = kind === 'files' ? 'files.bin' : kind === 'image' ? 'disc.iso' : '';
        var stray = ['files.bin', 'disc.iso', 'kept.json'].filter(function (n) { return names.some(function (x) { return x[0] === n; }); });
        if (!file) {
          // files of a build before with no record that says they are whole
          if (!stray.length) return;
          cleanedCount++;
          return Promise.all(stray.map(function (n) { return top.removeEntry(n).catch(function () {}); }));
        }
        return fileOf(top, file).then(function (f) {
          if (f.size !== topRecord.size) throw new Error('not its size');
          legacy = { kind: kind, name: topRecord.name, note: 'converting...', at: 0 };
          add(named(f, topRecord.name), true, true);
        }).catch(function (e) {
          cleanedCount++;
          console.log('disc: an unfinished copy of a build before removed: ' + (e && e.message));
          return Promise.all(stray.map(function (n) { return top.removeEntry(n).catch(function () {}); }));
        });
      });
    }).catch(function (e) { console.log('disc: the kept discs did not read: ' + (e && e.message)); });
  }
  scanKept();

  // a disc that ran: its game's files into discs/<key>/ (the engine's pack: header, copies), unless that disc is kept
  // already or it came from there. no room for this pack and 256 mb more: this session only, said on its row; no
  // other disc's pack goes for it. convert: the copy an earlier build kept, which goes once this pack is whole
  var copying = false;
  function keep(path, header, copies, packSize, convert, key, label) {
    var id = idOf(path), f = files[id];
    if (!f || !key || !self.Worker) return;
    if (keptDiscs[key] || (!convert && kept[id])) return;
    if (copying || !navigator.storage || !navigator.storage.getDirectory || !navigator.storage.estimate) {
      sessionDiscs[key] = { label: label, id: id, at: Date.now(), note: 'this session only' };
      return;
    }
    copying = true;
    var top = null, dir = null, at = Date.now();
    var progress = convert && legacy ? legacy : (sessionDiscs[key] = { label: label, id: id, at: at, note: 'keeping...' });
    navigator.storage.estimate().then(function (est) {
      if (!roomFor(packSize, est)) throw Object.assign(new Error('no room (' + Math.round((est.quota - (est.usage || 0)) / 1048576) + ' MB free)'), { room: true });
      if (navigator.storage.persist) navigator.storage.persist().catch(function () {});
      return discsDir();
    }).then(function (t) {
      top = t;
      return top.getDirectoryHandle(key, { create: true });
    }).then(function (d) {
      dir = d;
      return dir.removeEntry('kept.json').catch(function () {});
    }).then(function () {
      return copyInto(key, 'files.bin.part', { file: f, header: header, copies: copies }, function (done, total) {
        progress.note = (convert ? 'converting ' : 'keeping ') + Math.floor(done * 100 / total) + '%';
      });
    }).then(function () {
      return renamed(dir, key, 'files.bin.part', 'files.bin', packSize);
    }).then(function () {
      var m = { name: f.name, label: label, size: packSize, at: at, headerSize: header.length, headerHash: fnv32(header), version: 3 };
      return writeSmall(key, 'kept.json', JSON.stringify(m)).then(function () { return m; });
    }).then(function (m) {
      keptDiscs[key] = m;
      delete sessionDiscs[key];
      console.log('disc: ' + f.name + ': its game\'s files kept for the next visit (' + (packSize / 1048576).toFixed(1) + ' MB)');
      if (!convert || !legacy) return;
      // whole and recorded: what the build before kept goes
      var was = legacy;
      legacy = null;
      // the row the launcher made for it before runs its folder now
      convertedKey = key;
      return Promise.all(['kept.json', was.kind === 'files' ? 'files.bin' : 'disc.iso'].map(function (n) { return top.removeEntry(n).catch(function () {}); })).then(function () {
        console.log('disc: the copy of a build before converted and removed');
      });
    }, function (e) {
      console.log('disc: ' + f.name + ' not kept: ' + (e && e.message));
      if (convert && legacy) legacy.note = 'open, not converted';
      else sessionDiscs[key] = { label: label, id: id, at: at, note: e && e.room ? 'this session only, no room' : 'this session only' };
      // nothing half written stays
      if (dir) return top.removeEntry(key, { recursive: true }).catch(function () {});
    }).then(function () { copying = false; });
  }
  function copyInto(dirName, to, what, progress) {
    return new Promise(function (resolve, reject) {
      var w = workerOf(copierSource());
      w.onmessage = function (e) {
        var d = e.data || {};
        if (d.total) { if (progress) progress(d.done, d.total); return; }
        w.terminate();
        if (d.ok) resolve(); else reject(new Error(d.why || 'copy failed'));
      };
      w.onerror = function (e) { w.terminate(); reject(new Error(e.message || 'copy failed')); };
      w.postMessage(Object.assign({ dir: dirName, to: to }, what));
    });
  }
  // .part to its name: a move where the browser has one, else a copy read back and the .part gone
  function renamed(dir, key, from, to, size) {
    return dir.getFileHandle(from).then(function (h) {
      if (h.move) return h.move(to);
      return h.getFile().then(function (f) { return copyInto(key, to, { file: f }); }).then(function () { return dir.removeEntry(from); });
    }).then(function () {
      return fileOf(dir, to);
    }).then(function (f) {
      if (f.size !== size) throw new Error('the pack is not its size after the rename');
    });
  }
  // a small file: through the copier too, from a blob (safari's main thread has no writable stream)
  function writeSmall(dirName, name, text) {
    return copyInto(dirName, name, { file: new Blob([text]) });
  }
  // a row's disc run again: its pack, or this session's file
  function openKept(key) {
    if (sessionDiscs[key]) return add(files[sessionDiscs[key].id], true);
    if (key === 'converting' && !legacy && convertedKey) key = convertedKey;
    if (key === 'converting' && legacy) {
      return discsDir().then(function (top) { return fileOf(top, legacy.kind === 'files' ? 'files.bin' : 'disc.iso'); }).then(function (f) { add(named(f, legacy.name), true); });
    }
    var m = keptDiscs[key];
    if (!m) return;
    discsDir().then(function (top) { return top.getDirectoryHandle(key); }).then(function (dir) { return fileOf(dir, 'files.bin'); }).then(function (f) {
      add(named(f, m.name), true);
    }).catch(function (e) { console.log('disc: the kept copy did not open: ' + (e && e.message)); });
  }
  // the rows (gamepicker.cpp): "key\tlabel\tnote" lines, the most recent first
  function keptList() {
    var list = [];
    Object.keys(keptDiscs).forEach(function (k) { list.push({ key: k, label: keptDiscs[k].label || keptDiscs[k].name, at: keptDiscs[k].at }); });
    Object.keys(sessionDiscs).forEach(function (k) { if (!keptDiscs[k]) list.push({ key: k, label: sessionDiscs[k].label, at: sessionDiscs[k].at }); });
    if (legacy) list.push({ key: 'converting', label: legacy.name, at: 0 });
    return byRecent(list).map(function (x) { return x.key + '\t' + String(x.label).replace(/[\t\n]/g, ' ') + '\t' + keptNote(x.key); }).join('\n');
  }
  function keptNote(key) {
    if (key === 'converting') return legacy ? legacy.note : convertedKey ? 'open' : '';
    if (keptDiscs[key]) return 'open';
    return sessionDiscs[key] ? sessionDiscs[key].note : '';
  }

  // the settings' "load custom iso", inside the press (index.html launcherDiscPress): a file picker. no type filter on
  // ios, whose picker greys out what it has no type for
  function pick() {
    if (!input) {
      input = document.createElement('input');
      input.type = 'file';
      var ios = /iPhone|iPad|iPod/.test(navigator.userAgent) || (/Macintosh/.test(navigator.userAgent) && navigator.maxTouchPoints > 1);
      if (!ios) input.accept = '.iso,.zip,application/x-iso9660-image,application/zip';
      input.style.display = 'none';
      input.id = 'discInput';
      document.documentElement.appendChild(input);
      input.onchange = function () {
        var f = input.files && input.files[0];
        if (f && Module.discOpen) add(f);
      };
    }
    input.value = '';
    input.click();
  }

  // a file dropped on the page: the launcher's disc while it is up; never the browser's own opening of the file. a zip,
  // known by its first bytes (never its name), is a save or a state (src/platform/dropzip.h): the launcher's engine
  // asks about it in its pane (Module.zipDropped, web/tilemenu.js), over a running game the save box does
  // (Module.saveBoxDrop, web/saves.js). touch screens have no drag and drop: nothing changes there
  function isZipHead(b) {
    return b.length >= 4 && b[0] === 0x50 && b[1] === 0x4b && ((b[2] === 3 && b[3] === 4) || (b[2] === 5 && b[3] === 6));
  }
  function dropped(f, shift) {
    // a tas movie: it plays as on the desktop, in the game its header names (index.html tasOpen); shift
    // held as it is dropped: in enhanced mode
    if (/\.tas$/i.test(f.name || '') && Module.tasOpen) return Module.tasOpen(f, !!shift);
    var slice = function (a, b) { return f.slice(a, b).arrayBuffer().then(function (x) { return new Uint8Array(x); }); };
    f.slice(0, 4).arrayBuffer().then(function (h) {
      if (!isZipHead(new Uint8Array(h))) {
        if (Module.discOpen) add(f);
        return;
      }
      // a zip of a game's data (isGameData, its names read in place whatever its size): the disc's way in the
      // launcher, the save box's refusal over a game; anything else as before
      return zipNames(f.size, slice).then(function (names) {
        if (names && isGameData(names)) {
          if (Module.discOpen) return add(f);
          if (Module.saveBoxDrop) return Module.saveBoxDrop(f, 'gamedata');
        }
        return zipDropped(f);
      });
    }).catch(function (e) { console.warn('drop: ' + (e && e.message)); });
  }
  function zipDropped(f) {
    return Promise.resolve().then(function () {
      if (Module.zipDropOpen) {
        if (f.size > (160 << 20)) return Module.zipDropped && Module.zipDropped(new Uint8Array(0));
        return f.arrayBuffer().then(function (b) { if (Module.zipDropOpen && Module.zipDropped) Module.zipDropped(new Uint8Array(b)); });
      }
      if (Module.saveBoxDrop) Module.saveBoxDrop(f);
    }).catch(function (e) { console.warn('drop: ' + (e && e.message)); });
  }
  function dragged(e) {
    var dt = e.dataTransfer;
    if (!dt || Array.prototype.indexOf.call(dt.types || [], 'Files') < 0) return;
    e.preventDefault();
    // the page's alone: sdl's own handler on the canvas would copy the file into /tmp/filedrop (a whole disc image
    // too) and that folder, not empty, throws when the game's window goes (a load that starts the game again)
    e.stopPropagation();
    if (e.type === 'dragover') dt.dropEffect = Module.discOpen || Module.zipDropOpen || Module.saveBoxDrop || Module.tasOpen ? 'copy' : 'none';
    if (e.type !== 'drop') return;
    var f = dt.files && dt.files[0];
    if (f) dropped(f, e.shiftKey);
  }
  // on the window before anything under it (the canvas has sdl's)
  ['dragenter', 'dragover', 'drop'].forEach(function (t) { window.addEventListener(t, dragged, true); });

  Module.disc = {
    file: function (id) { return files[id] || null; },
    take: function () { var p = pending; pending = ''; return p; },
    add: add,
    pick: pick,
    keep: keep,
    openKept: openKept,
    keptList: keptList,
    keptNote: keptNote,
    cleaned: function () { return cleanedCount; },
    // the checks: what the page keeps
    kept: function () { return { discs: keptDiscs, session: sessionDiscs, legacy: legacy, cleaned: cleanedCount }; },
    // the copy a build before kept, for the engine to say which files to take (gamepicker.cpp), taken; and its answer
    // when it cannot (the copy stays as it is, the row runs it)
    convertTake: function () { var p = converting; converting = ''; return p; },
    convertFailed: function (why) { if (legacy) legacy.note = 'open, not converted'; console.log('disc: not converted: ' + why); },
    // the checks (tests/web/disc_e2e.js): the threaded build made its reader
    hasReader: function () { return !!reader; },
    // the threaded build's block (isofs_web.cpp readerUp): to the reader, made once, with every file
    reader: function (memory, ctl) {
      if (!reader) {
        reader = workerOf(readerSource());
        files.forEach(function (f, id) { reader.postMessage({ id: id, file: f }); });
      }
      reader.postMessage({ memory: memory, ctl: ctl });
    }
  };
})(typeof self !== 'undefined' ? self : this);
