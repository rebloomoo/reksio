// the save box's zip code (web/saves.js): node tests/web/saves_test.js
'use strict';
if (process.argv.includes('--help') || process.argv.includes('-h')) {
  console.log(`usage: node tests/web/saves_test.js
the save box's zip code (web/saves.js). ctest runs it as web_save_zip.

  -h, --help  this text

example:
  node tests/web/saves_test.js`);
  process.exit(0);
}
const assert = require('assert');
const fs = require('fs');
const os = require('os');
const path = require('path');
const { execFileSync } = require('child_process');
const Z = require(path.join(__dirname, '../../web/saves.js'));

const enc = (s) => new TextEncoder().encode(s);
const tmp = fs.mkdtempSync(path.join(os.tmpdir(), 'saves-test-'));
function have(tool) { return fs.existsSync(tool); }
// an older build's memory image of the page, as its save box wrote it (state.json + memory.bin + the mark): only
// ever refused now
function imageZip(game, mem, date) {
  const meta = { game, instance: 'abc', sp: 1, threads: 0, data: 2, gameMs: 3, size: mem.length };
  return Z.writeZip([{ name: 'state.json', data: enc(JSON.stringify(meta)), date }, { name: 'memory.bin', data: mem, date }, { name: Z.MARK, data: enc(game), date }]);
}
async function rejects(p, re, label) {
  let err = null;
  try { await p; } catch (e) { err = e; }
  assert.ok(err, label + ': should fail');
  assert.ok(re.test(err.message), label + ': ' + err.message);
}

(async () => {
  // crc32 of the usual check string
  assert.strictEqual(Z.crc32(enc('123456789')), 0xcbf43926);
  assert.strictEqual(Z.safePath('common/save/slot0.dta'), 'common/save/slot0.dta');
  assert.strictEqual(Z.safePath('./a//b'), 'a/b');
  for (const p of ['../x', 'a/../../x', '/etc/passwd', 'C:/x', 'c:x', '\\\\server\\x', 'a\\..\\..\\x', '', 'a/\0b'])
    assert.strictEqual(Z.safePath(p), null, p);
  assert.match(Z.zipName(new Date(2026, 9, 29, 7, 5)), /^rikn-save-2026-10-29_07-05-00\.zip$/);
  assert.match(Z.zipName(new Date(2026, 9, 29, 7, 5), 'rikwa'), /^rikwa-save-2026-10-29_07-05-00\.zip$/);
  assert.equal(Z.zipGame('rikwa-save-20261029-0705.zip'), 'rikwa');
  assert.equal(Z.zipGame('RIKN-save-20261029-0705 (1).zip'), 'rikn');
  assert.equal(Z.zipGame('my saves.zip'), '');
  // which game a zip may load into: its mark, else its name, else only rikn (all old zips are)
  const marked = (g) => [{ name: Z.MARK, data: enc(g) }];
  assert.equal(Z.zipIsFor(marked('rikwa'), 'rikn-save-1.zip', 'rikwa'), true);
  assert.equal(Z.zipIsFor(marked('rikwa'), 'x.zip', 'rikn'), false);
  assert.equal(Z.zipIsFor([], 'rikn-save-20261029-0705.zip', 'rikwa'), false);
  assert.equal(Z.zipIsFor([], 'rikn-save-20261029-0705.zip', 'rikn'), true);
  assert.equal(Z.zipIsFor([], 'old.zip', 'rikn'), true);
  assert.equal(Z.zipIsFor([], 'old.zip', 'rikwa'), false);
  assert.deepEqual(Z.saveFiles([{ name: Z.MARK, data: enc('rikn') }, { name: 'a.dta', data: enc('x') }]).map((f) => f.path), ['a.dta']);

  // round trip: deflated and stored, empty files, utf-8 names, a big compressible one
  const big = new Uint8Array(300000);
  for (let i = 0; i < big.length; i++) big[i] = (i % 97) & 255;
  const rnd = new Uint8Array(5000);
  for (let i = 0; i < rnd.length; i++) rnd[i] = (i * 2654435761) >>> 24;
  const files = [
    { name: 'common/save/global_info.dta', data: enc('[global]\nx=1\n'.repeat(40)), date: new Date(2026, 9, 29, 12, 34, 56) },
    { name: 'common/save/slot0.dta', data: big, date: new Date() },
    { name: 'common/save/empty.dta', data: new Uint8Array(0), date: new Date() },
    { name: 'common/save/zażółć.dta', data: rnd, date: new Date(1970, 0, 1) },
  ];
  for (const deflate of [true, false]) {
    const z = await Z.writeZip(files, { deflate });
    if (deflate) assert.ok(z.length < 100000, 'deflated: ' + z.length);
    const back = await Z.readZip(z);
    assert.deepStrictEqual(back.map((e) => e.name), files.map((f) => f.name));
    back.forEach((e, i) => assert.ok(Buffer.from(e.data).equals(Buffer.from(files[i].data)), e.name));
    const sf = await Z.unpackSave(z);
    assert.strictEqual(sf.length, 4);
    // the system's own unzip takes it as it is (macos's archive tools read the same format)
    const f = path.join(tmp, 'ours-' + deflate + '.zip');
    fs.writeFileSync(f, z);
    if (have('/usr/bin/unzip')) execFileSync('/usr/bin/unzip', ['-tq', f]);
    if (have('/usr/bin/ditto')) {
      const out = path.join(tmp, 'x-' + deflate);
      execFileSync('/usr/bin/ditto', ['-x', '-k', f, out]);
      assert.ok(fs.readFileSync(path.join(out, 'common/save/slot0.dta')).equals(Buffer.from(big)));
      assert.ok(fs.readFileSync(path.join(out, 'common/save/zażółć.dta')).equals(Buffer.from(rnd)));
    }
  }

  // zips made on a mac: /usr/bin/zip (deflate, directory entries, .DS_Store) and ditto as
  // finder's compress does (a folder around it, __MACOSX/._ files for the extended attributes)
  const src = path.join(tmp, 'rikn-save-20261029-1200');
  fs.mkdirSync(path.join(src, 'common/save'), { recursive: true });
  fs.writeFileSync(path.join(src, 'common/save/slot1.dta'), Buffer.from(big));
  fs.writeFileSync(path.join(src, 'common/save/global_info.dta'), 'hello');
  fs.writeFileSync(path.join(src, '.DS_Store'), 'junk');
  fs.writeFileSync(path.join(src, 'common/.DS_Store'), 'junk');
  if (have('/usr/bin/xattr')) execFileSync('/usr/bin/xattr', ['-w', 'com.example.note', 'x', path.join(src, 'common/save/slot1.dta')]);
  const want = (sf) => {
    assert.deepStrictEqual(sf.map((f) => f.path).sort(), ['common/save/global_info.dta', 'common/save/slot1.dta']);
    assert.ok(Buffer.from(sf.find((f) => f.path.endsWith('slot1.dta')).data).equals(Buffer.from(big)));
  };
  if (have('/usr/bin/zip')) {
    const f = path.join(tmp, 'zip.zip');
    execFileSync('/usr/bin/zip', ['-qr', f, 'common', '.DS_Store'], { cwd: src });
    const raw = await Z.readZip(fs.readFileSync(f));
    assert.ok(raw.some((e) => e.dir), 'zip writes directory entries');
    want(await Z.unpackSave(fs.readFileSync(f)));
    // the whole folder zipped: the rikn-save-... folder is taken off
    const g = path.join(tmp, 'zipdir.zip');
    execFileSync('/usr/bin/zip', ['-qr', g, path.basename(src)], { cwd: tmp });
    want(await Z.unpackSave(fs.readFileSync(g)));
  } else console.log('skipped: no /usr/bin/zip');
  if (have('/usr/bin/ditto')) {
    const f = path.join(tmp, 'finder.zip');
    execFileSync('/usr/bin/ditto', ['-c', '-k', '--sequesterRsrc', '--keepParent', src, f]);
    const raw = await Z.readZip(fs.readFileSync(f));
    assert.ok(raw.some((e) => e.name.startsWith('__MACOSX/')), 'ditto adds __MACOSX: ' + raw.map((e) => e.name));
    want(await Z.unpackSave(fs.readFileSync(f)));
    const g = path.join(tmp, 'finder2.zip');
    execFileSync('/usr/bin/ditto', ['-c', '-k', '--sequesterRsrc', path.join(src, 'common'), g]);
    // without --keepParent: save/... at the top, which is not where the game keeps it, but
    // it is a safe path and loads as given
    assert.ok((await Z.unpackSave(fs.readFileSync(g))).every((x) => x.path.startsWith('save/')));
  } else console.log('skipped: no /usr/bin/ditto');

  // bad files: nothing comes out of them
  const one = (name) => Z.writeZip([{ name, data: enc('x'), date: new Date() }]);
  for (const n of ['../evil.dta', 'common/../../evil', '/etc/passwd', 'C:/Windows/x', 'a\\..\\..\\x'])
    await rejects(Z.unpackSave(await one(n)), /unsafe path/, n);
  await rejects(Z.unpackSave(await Z.writeZip([{ name: '__MACOSX/._x', data: enc('x') }, { name: '.DS_Store', data: enc('x') }])), /no save files/, 'only junk');
  await rejects(Z.unpackSave(await Z.writeZip([{ name: 'a/B.dta', data: enc('x') }, { name: 'a/b.dta', data: enc('y') }])), /twice/, 'twice');
  await rejects(Z.unpackSave(new Uint8Array(0)), /too short/, 'empty');
  await rejects(Z.unpackSave(enc('PK\x03\x04 this is not really a zip at all, just text')), /no end record/, 'text');
  const good = await Z.writeZip(files);
  // cut short: the end record gone, or the data gone under a kept end record
  await rejects(Z.unpackSave(good.subarray(0, good.length - 30)), /no end record/, 'truncated end');
  await rejects(Z.unpackSave(good.subarray(0, good.length >> 1)), /no end record/, 'truncated half');
  {
    const v = new DataView(good.buffer.slice(0));
    const eocd = good.length - 22;
    const cut = new Uint8Array(v.buffer).slice();
    // move the directory offset past the data: the entries no longer fit before it
    new DataView(cut.buffer).setUint32(eocd + 16, 10, true);
    await rejects(Z.unpackSave(cut), /directory out of place|damaged/, 'bad offset');
  }
  // huge declared sizes are refused before anything is unpacked
  const patchSize = (z, value) => {
    const c = z.slice(), v = new DataView(c.buffer);
    const cd = v.getUint32(c.length - 22 + 16, true);
    v.setUint32(cd + 24, value, true);
    return c;
  };
  await rejects(Z.unpackSave(patchSize(good, 0xfffffff0)), /too big/, 'huge size');
  await rejects(Z.unpackSave(patchSize(good, 100)), /damaged data/, 'smaller than the data');
  {
    const c = good.slice(), v = new DataView(c.buffer);
    v.setUint16(c.length - 22 + 10, 0xffff, true);
    await rejects(Z.unpackSave(c), /zip64|too many/, 'zip64 count');
  }
  {
    // a flipped byte in the data: the crc says so
    const z = await Z.writeZip([{ name: 'a.dta', data: enc('hello world'), date: new Date() }], { deflate: false });
    z[30 + 5 + 2] ^= 1;
    await rejects(Z.unpackSave(z), /damaged data/, 'crc');
  }
  {
    // encrypted entries
    const z = await one('a.dta'), v = new DataView(z.buffer);
    const cd = v.getUint32(z.length - 22 + 16, true);
    v.setUint16(cd + 8, 0x0801, true);
    await rejects(Z.unpackSave(z), /encrypted/, 'encrypted');
  }
  // too many entries
  {
    const many = [];
    for (let i = 0; i < Z.MAX_ENTRIES + 1; i++) many.push({ name: 'f' + i, data: new Uint8Array(0) });
    await rejects(Z.unpackSave(await Z.writeZip(many)), /too many/, 'entries');
  }
  // an older build's memory image: its memory past a save's limit, known as one with a state's limit; a save is none;
  // a state's file name
  {
    const z = await imageZip('rikn', new Uint8Array(Z.MAX_FILE + 5), new Date());
    assert.equal(Z.isStateZip(await Z.readZip(z, 1 << 30)), true);
    await rejects(Z.readZip(z), /too big/, 'a save\'s limit');
    assert.equal(Z.isStateZip(await Z.readZip(await one('a.dta'))), false, 'a save as a state');
    assert.match(Z.stateName(new Date(2026, 0, 2, 3, 4), 'rikwa'), /^rikwa-state-2026-01-02_03-04-00\.zip$/);
  }
  // the semantic state's zip (state.json + state.bin): told from a save and from a memory snapshot, its row
  {
    const d = new Date(2026, 10, 14, 15, 2);
    const meta = { format: 1, game: 'rikwa', build: '', engineVersion: '1', savedAt: Math.floor(d / 1000), scene: 'MAPA', gameMs: 4800, passCount: 1200 };
    const ENC = new TextEncoder();
    const z = await Z.writeZip([{ name: 'state.json', data: ENC.encode(JSON.stringify(meta)), date: d }, { name: 'state.bin', data: Uint8Array.of(66, 77, 83, 84, 1, 0, 0, 0), date: d },
      { name: 'thumb.webp', data: Uint8Array.of(82, 73, 70, 70), date: d }]);
    const e = await Z.readZip(z);
    assert.equal(Z.isSemStateZip(e), true);
    assert.equal(Z.isStateZip(e), false, 'no memory snapshot');
    const s = await Z.semStateFromZip(z);
    assert.deepEqual(s.meta, meta);
    assert.deepEqual([...s.thumb], [82, 73, 70, 70]);
    assert.equal(s.zip.length, z.length);
    assert.equal(Z.semStateLine(s.meta), 'MAPA · 2026-11-14 15:02');
    // the release a state was saved on (engine/state/container.h Meta::release): another disc's or data release's is
    // refused with the engine's words, one of before (none) or a page that knows no release of its own takes it
    const OTHER = 'this state is from another disc or data release and cannot be loaded.';
    assert.equal(Z.releaseRefusal({ release: 'disc-45f53c61-3d4ab6e9b1528f6a' }, 'packed'), OTHER, "a disc's state into the packed game");
    assert.equal(Z.releaseRefusal({ release: 'packed' }, 'disc-45f53c61-3d4ab6e9b1528f6a'), OTHER, "the packed game's into a disc");
    assert.equal(Z.releaseRefusal({ release: 'disc-a' }, 'disc-b'), OTHER, 'one disc into another');
    assert.equal(Z.releaseRefusal({ release: 'disc-a' }, 'disc-a'), '');
    assert.equal(Z.releaseRefusal({}, 'disc-a'), '', 'a state of before');
    assert.equal(Z.releaseRefusal({ release: 'packed' }, undefined), '');
    // a memory snapshot's zip: the format's words; anything else is no state
    const old = await imageZip('rikn', new Uint8Array(8), d);
    assert.equal(Z.isSemStateZip(await Z.readZip(old)), false);
    await rejects(Z.semStateFromZip(old), /^this state is from an older build and cannot be loaded$/, 'a memory snapshot as a state');
    await rejects(Z.semStateFromZip(await one('a.dta')), /not a save state/, 'a save as a state');
    await rejects(Z.semStateFromZip(await Z.writeZip([{ name: 'state.json', data: ENC.encode('{'), date: d }, { name: 'state.bin', data: Uint8Array.of(1), date: d }])),
      /not a save state/, 'a broken state.json');
    // each game's memory snapshot zip is an older build's, refused, nothing of it read further
    for (const g of ['rikn', 'rikwa', 'riwc', 'ric', 'riu', 'risp']) {
      const oldZip = await imageZip(g, new Uint8Array(8), d);
      await rejects(Z.semStateFromZip(oldZip), new RegExp('^' + Z.OLD_IMAGE + '$'), 'a ' + g + ' memory snapshot');
    }
  }
  // all data: the layout, a round trip, a check of the whole zip before anything, a game's zip as that game only
  {
    const d = new Date(2026, 10, 12, 13, 40);
    assert.equal(Z.dataName(d), 'reksio-save-2026-11-12_13-40-00.zip');
    const z = await Z.packData([{ id: 'rikn', files: [{ name: 'common/save/slot1.dta', data: Uint8Array.of(1, 2), date: d }] }, { id: 'rikwa', files: [] }],
      'aliasing=1\n', 'played.rikn=100\n', d);
    const e = await Z.readZip(z);
    assert.deepEqual(e.map((x) => x.name), ['.bloomoo-game', 'bloomoo-data.json', 'settings.ini', 'stats.ini', 'saves/rikn/common/save/slot1.dta']);
    assert.equal(new TextDecoder().decode(e[1].data), '{"format":"bloomoo-data","version":1,"games":["rikn","rikwa"]}');
    const r = await Z.readData(z, 'x.zip', ['rikn', 'rikwa']);
    assert.equal(r.settings, 'aliasing=1\n');
    assert.equal(r.stats, 'played.rikn=100\n');
    assert.deepEqual(Object.keys(r.games), ['rikn', 'rikwa']);
    assert.deepEqual(Array.from(r.games.rikn[0].data), [1, 2]);
    assert.deepEqual(r.games.rikwa, []);
    assert.deepEqual(Object.keys((await Z.readData(z, 'x.zip', ['rikn'])).games), ['rikn'], 'a game this build lacks passed over');
    assert.deepEqual(r.discs, {}, 'no discs');
    // a disc's own store beside its game's: listed in "discs", under saves/<game>-disc-<tag>/, back
    // only for a game this build has
    {
      const T = 'rikwa-disc-45f53c61-3d4ab6e9b1528f6a';
      const zd = await Z.packData([{ id: 'rikn', files: [] }, { id: 'rikwa', files: [] }], 'aliasing=1\n', '', d,
        [{ id: T, files: [{ name: 'common/save/slot2.dta', data: Uint8Array.of(7), date: d }] }]);
      const ed = await Z.readZip(zd);
      assert.equal(new TextDecoder().decode(ed[1].data), '{"format":"bloomoo-data","version":1,"games":["rikn","rikwa"],"discs":["' + T + '"]}');
      assert.ok(ed.some((x) => x.name === 'saves/' + T + '/common/save/slot2.dta'));
      const rd = await Z.readData(zd, 'x.zip', ['rikn', 'rikwa']);
      assert.deepEqual(Object.keys(rd.discs), [T]);
      assert.deepEqual(Array.from(rd.discs[T][0].data), [7]);
      assert.equal(rd.discs[T][0].path, 'common/save/slot2.dta');
      assert.deepEqual(Object.keys(rd.games), ['rikn', 'rikwa'], 'the games as before');
      assert.deepEqual((await Z.readData(zd, 'x.zip', ['rikn'])).discs, {}, "a disc of a game this build lacks passed over");
      const bad = await Z.writeZip([['.bloomoo-game', 'all'], ['bloomoo-data.json', '{"format":"bloomoo-data","version":1,"games":["rikn"],"discs":["rikn-disc-XY"]}'],
        ['settings.ini', ''], ['stats.ini', '']].map(([n, v]) => ({ name: n, data: enc(v), date: d })));
      await rejects(Z.readData(bad, 'x.zip', ['rikn']), /a disc's name in the manifest/, 'a bad disc name');
    }
    const good = [['.bloomoo-game', 'all'], ['bloomoo-data.json', '{"format":"bloomoo-data","version":1,"games":["rikn"]}'], ['settings.ini', 'aliasing=0\n'],
      ['stats.ini', ''], ['saves/rikn/a.dta', '\x01']];
    const zipOf = (l) => Z.writeZip(l.map(([n, v]) => ({ name: n, data: enc(v), date: d })));
    const set = (l, n, v) => l.filter(([a]) => a !== n).concat(v === null ? [] : [[n, v]]);
    for (const [what, list, re] of [
      ['a stray entry', set(good, 'elsewhere/x.dta', 'x'), /is not part of it/],
      ['an unlisted game', set(good, 'saves/riwc/x.dta', 'x'), /does not list/],
      ['no game folder', set(good, 'saves/x.dta', 'x'), /no game's folder/],
      ['newer', set(good, 'bloomoo-data.json', '{"format":"bloomoo-data","version":2,"games":["rikn"]}'), /newer version/],
      ['format', set(good, 'bloomoo-data.json', '{"format":"x","version":1,"games":[]}'), /not bloomoo's/],
      ['no json', set(good, 'bloomoo-data.json', '{"format":'), /no json/],
      ['no settings', set(good, 'settings.ini', null), /no settings\.ini/],
      ['no stats', set(good, 'stats.ini', null), /no stats\.ini/],
      ['not text', set(good, 'settings.ini', 'a=\0'), /not text/],
      ['the mark', set(good, '.bloomoo-game', 'rikn'), /its mark/],
      ['twice', set(good, 'saves/rikn/A.dta', 'y'), /twice/],
    ]) await rejects(Z.readData(await zipOf(list), 'x.zip', ['rikn']), re, what);
    const all = await zipOf(good);
    await rejects(Z.readData(all.subarray(0, all.length - 3), 'x.zip', ['rikn']), /not a usable zip/, 'cut short');
    // a game's own zip by its mark whatever the name: that game's saves only, no settings, no discs
    const own = await Z.writeZip([{ name: Z.MARK, data: enc('rikwa'), date: d }, { name: 'p.ini', data: enc('x'), date: d }]);
    for (const name of ['rikwa-save-20261112-1200.zip', 'reksio-save-20261112-1200.zip', 'x.zip']) {
      const o = await Z.readData(own, name, ['rikn', 'rikwa']);
      assert.equal(o.only, 'rikwa', name);
      assert.deepEqual(Object.keys(o.games), ['rikwa'], name);
      assert.deepEqual(o.games.rikwa.map((f) => f.path), ['p.ini'], name);
      assert.deepEqual(o.discs, {}, name);
      assert.equal(o.settings, null, name);
    }
    await rejects(Z.readData(own, 'x.zip', ['rikn']), /a game this build does not have/, "a game's zip of a game this build lacks");
    // no mark, a state: no save of ours
    await rejects(Z.readData(await Z.writeZip([{ name: 'p.ini', data: enc('x'), date: d }]), 'rikwa-save-1.zip', ['rikwa']), /not an all-data save/, 'no mark');
    await rejects(Z.readData(await Z.writeZip([{ name: 'state.json', data: enc('{}'), date: d }, { name: 'state.bin', data: enc('x'), date: d }, { name: Z.MARK, data: enc('rikwa'), date: d }]), 'x.zip', ['rikwa']), /not an all-data save/, 'a state');
    assert.equal((await Z.readData(all, 'bloomoo-data-20261112-1200.zip', ['rikn'])).settings, 'aliasing=0\n', 'an older one by its manifest');
    // an all data zip in a game's own load: its part, or refused
    assert.equal(Z.gameOfData(await Z.readZip(all), 'rikn')[0].path, 'a.dta');
    assert.throws(() => Z.gameOfData(e, 'rikwa'), /no saves of this game/);
    // a dropped zip by its content (web/disc.js -> saves.js dropOf): its kind and whether it loads over this game
    {
      const where = { game: 'rikwa', release: 'packed', known: ['rikn', 'rikwa'] };
      const sem = (meta) => Z.writeZip([{ name: 'state.json', data: enc(JSON.stringify(meta)), date: d }, { name: 'state.bin', data: enc('BMST'), date: d }]).then((z) => Z.readZip(z));
      const st = Z.dropOf(await sem({ format: 1, game: 'rikwa', release: 'packed', savedAt: 1762950000, scene: 'S1' }), where);
      assert.deepEqual([st.kind, st.game, st.why], ['state', 'rikwa', '']);
      assert.equal(Z.dropOf(await sem({ format: 1, game: 'rikn' }), where).why, 'that state is of another game.');
      assert.match(Z.dropOf(await sem({ format: 1, game: 'rikwa', release: 'disc-45f53c61' }), where).why, /another disc or data release/);
      const img = await Z.readZip(await imageZip('rikwa', new Uint8Array(8), d));
      assert.deepEqual([Z.dropOf(img, where).kind, Z.dropOf(img, where).why], ['image', Z.OLD_IMAGE]);
      const g = Z.dropOf(await Z.readZip(own), where);
      assert.deepEqual([g.kind, g.game, g.why, g.files.length], ['game', 'rikwa', '', 1]);
      assert.equal(Z.dropOf(await Z.readZip(own), Object.assign({}, where, { game: 'rikn' })).why, 'that is a save of another game.');
      const da = Z.dropOf(await Z.readZip(all), where);
      assert.deepEqual([da.kind, da.why, Object.keys(da.data.games).join()], ['data', '', 'rikn']);
      assert.deepEqual(Object.keys(Z.dropOf(await Z.readZip(all), Object.assign({}, where, { known: ['rikn'] })).data.games), ['rikn']);
      // an old rikn zip as this box first made it (the save folder whole, no mark; made-up bytes): rikn's by its files
      const oldOf = (names) => Z.writeZip(names.map((n) => ({ name: n, data: enc('x'), date: d }))).then((z) => Z.readZip(z));
      const oldRikn = await oldOf(['nemo.ini', 'common/save/global_info.dta', 'common/save/slot1FREE.dta']);
      for (const names of [['nemo.ini'], ['common/save/slot2.dta'], ['COMMON/SAVE/GLOBAL_INFO.DTA', 'dane/mapa1.arr'],
        ['rikn-save-20261029-1200/nemo.ini', 'rikn-save-20261029-1200/common/save/slot1.dta']])
        assert.ok(Z.isOldRiknZip(await oldOf(names)), 'rikn: ' + names);
      for (const names of [['common/save/other.dta'], ['common/save/slot0.dta', 'rex5.ini'], ['common/save/slot0.dta', 'common/save_bd/bd_clev0.fld'], ['common/save/slot.dta']])
        assert.ok(!Z.isOldRiknZip(await oldOf(names)), 'not rikn: ' + names);
      const og = Z.dropOf(oldRikn, Object.assign({}, where, { game: 'rikn' }));
      assert.deepEqual([og.kind, og.game, og.oldRikn, og.why, og.files.length], ['game', 'rikn', true, '', 3]);
      assert.equal(Z.dropOf(oldRikn, where).why, 'that is a save of another game.', 'an old rikn zip over rikwa');
      const od = Z.dataOf(oldRikn, ['rikn', 'rikwa']);
      assert.deepEqual([od.only, od.oldRikn, od.onlyName, od.games.rikn.length, od.settings], ['rikn', true, 'RiKN', 3, null], 'load all data: RiKN only');
      for (const plain of [[{ name: 'a.dta', data: enc('x'), date: d }], []])
        assert.deepEqual([Z.dropOf(await Z.readZip(await Z.writeZip(plain)), where).kind, Z.dropOf(await Z.readZip(await Z.writeZip(plain)), where).why], ['none', Z.NOT_OURS]);
    }
    // a game's zip's play record: .bloomoo-play beside the mark, no save of the folder
    {
      const withRec = await Z.writeZip([{ name: Z.MARK, data: enc('rikwa'), date: d }, { name: 'common/save/slot1.dta', data: enc('a'), date: d },
        Z.playEntry({ seconds: 3725, last: 1762950000 }, d)]);
      const ent = await Z.readZip(withRec);
      assert.equal(new TextDecoder().decode(ent.find((x) => x.name === Z.PLAY).data), 'played=3725\nlastPlayed=1762950000\n');
      assert.deepEqual(Z.playOf(ent), { seconds: 3725, last: 1762950000 });
      assert.deepEqual(Z.saveFiles(ent).map((f) => f.path), ['common/save/slot1.dta'], 'the record is no save');
      assert.equal(Z.playOf(await Z.readZip(own)), null, 'a zip of before: none');
      for (const bad of ['played=x\nlastPlayed=1\n', 'played=5\n', 'played=-1\nlastPlayed=2\n'])
        assert.equal(Z.playOf(await Z.readZip(await Z.writeZip([{ name: Z.PLAY, data: enc(bad), date: d }]))), null, bad);
      const dd = Z.dataOf(ent, ['rikn', 'rikwa']);
      assert.deepEqual([dd.only, dd.play], ['rikwa', { seconds: 3725, last: 1762950000 }], 'load all data: its play record');
      assert.deepEqual(Z.dropOf(ent, { game: 'rikwa', known: ['rikwa'] }).play, { seconds: 3725, last: 1762950000 }, 'a drop: its play record');
      // the page's settings: that game's record replaced, the rest as it was; read back
      const js = { aliasing: 2, 'played.rikn': 100, 'lastPlayed.rikn': 5, 'played.rikwa': 50 };
      const w = Z.withPlay(js, 'rikwa', { seconds: 3725, last: 1762950000 });
      assert.deepEqual(w, { aliasing: 2, 'played.rikn': 100, 'lastPlayed.rikn': 5, 'played.rikwa': 3725, 'lastPlayed.rikwa': 1762950000 });
      assert.deepEqual(js['played.rikwa'], 50, 'the settings given are not changed');
      assert.deepEqual(Z.playIn(w, 'rikwa'), { seconds: 3725, last: 1762950000 });
      assert.equal(Z.playIn(w, 'riwc'), null, 'a game never played: none');
    }
    // the state slots in a game's zip and in all data: .bloomoo-states/<game>-state-<saved time>.zip
    // (the names of before read too), the folder's own entry always there, a zip of before none
    {
      const st = [{ path: '2025-11-12_13-20-00.zip', data: enc('S1') }, { path: '2025-11-12_13-20-00_2.zip', data: enc('S2') }];
      const gz = await Z.writeZip([{ name: Z.MARK, data: enc('rikwa'), date: d }, { name: 'a.dta', data: enc('a'), date: d }].concat(Z.stateEntries('', st, d)));
      const ge = await Z.readZip(gz);
      assert.deepEqual(Z.saveFiles(ge).map((f) => f.path), ['a.dta'], 'the slots are no saves');
      const got = Z.statesOf(ge, '');
      assert.deepEqual([got.has, got.files.map((f) => f.path)], [true, ['2025-11-12_13-20-00.zip', '2025-11-12_13-20-00_2.zip']]);
      assert.deepEqual(Z.dataOf(ge, ['rikwa']).states.rikwa.length, 2, 'load all data with the game zip');
      assert.equal(Z.dropOf(ge, { game: 'rikwa', known: ['rikwa'] }).states.files.length, 2);
      const none = await Z.readZip(await Z.writeZip([{ name: Z.MARK, data: enc('rikwa'), date: d }, { name: 'a.dta', data: enc('a'), date: d }].concat(Z.stateEntries('', [], d))));
      assert.deepEqual([Z.statesOf(none, '').has, Z.statesOf(none, '').files.length], [true, 0], 'none: the folder alone, the slots emptied by a load');
      assert.equal(Z.statesOf(await Z.readZip(own), '').has, false, 'a zip of before: the slots stay');
      assert.ok(!('rikwa' in Z.dataOf(await Z.readZip(own), ['rikwa']).states));
      // all data: under each game's and disc's folder, read back; one of before has none
      const T = 'rikwa-disc-45f53c61-3d4ab6e9b1528f6a';
      const az = await Z.packData([{ id: 'rikn', files: [{ name: 'a.dta', data: enc('1'), date: d }], states: st }, { id: 'rikwa', files: [] }], '', '', d,
        [{ id: T, files: [], states: [] }]);
      const names = (await Z.readZip(az)).map((x) => x.name);
      assert.ok(names.includes('saves/rikn/.bloomoo-states/') && names.includes('saves/rikn/.bloomoo-states/2025-11-12_13-20-00.zip'));
      assert.ok(names.includes('saves/' + T + '/.bloomoo-states/'));
      assert.ok(!names.some((n) => n.indexOf('saves/rikwa/.bloomoo-states') === 0), 'a game with no states given: none of it');
      const ad = await Z.readData(az, 'x.zip', ['rikn', 'rikwa']);
      assert.deepEqual(Object.keys(ad.states).sort(), ['rikn', T].sort());
      assert.equal(ad.states.rikn.length, 2);
      assert.deepEqual(ad.games.rikn.map((f) => f.path), ['a.dta']);
      assert.deepEqual((await Z.readData(all, 'x.zip', ['rikn'])).states, {}, 'all data of before: none');
      const stray = await zipOf(good.concat([['saves/riwc/.bloomoo-states/x.zip', 'z']]));
      await rejects(Z.readData(stray, 'x.zip', ['rikn', 'riwc']), /does not list/, 'states of an unlisted game');
      // the names: the game's key and the saved time, local, _2 in the same second
      assert.deepEqual(Z.stateFileNames([1762950000, 1762950000, 1762950001], 'rikwa'),
        ['rikwa-state-' + Z.stateStamp(1762950000) + '.zip', 'rikwa-state-' + Z.stateStamp(1762950000) + '_2.zip', 'rikwa-state-' + Z.stateStamp(1762950001) + '.zip']);
      // the download's name, the same
      assert.equal(Z.stateFileNames([1762950000], 'riwc')[0], Z.stateName(new Date(1762950000 * 1000), 'riwc'));
      // a key each, none rikn; another game's in the same second is no clash
      assert.deepEqual(Z.stateFileNames([1762950000, 1762950000, 1762950000], ['ric', '', 'ric']),
        ['ric-state-' + Z.stateStamp(1762950000) + '.zip', 'rikn-state-' + Z.stateStamp(1762950000) + '.zip', 'ric-state-' + Z.stateStamp(1762950000) + '_2.zip']);
      assert.equal(Z.stateFileNames([1762950000])[0], 'rikn-state-' + Z.stateStamp(1762950000) + '.zip');
      // the names of before still read as a slot's, the new ones too
      for (const n of ['1.zip', Z.stateStamp(1762950000) + '.zip', Z.stateStamp(1762950000) + '_2.zip', 'risp-state-' + Z.stateStamp(1762950000) + '.zip']) {
        const got = Z.statesOf(await Z.readZip(await zipOf([['.bloomoo-states/', ''], ['.bloomoo-states/' + n, 'z']])), '');
        assert.deepEqual(got.files.map((f) => f.path), [n], n);
      }
      assert.match(Z.stateStamp(1762950000), /^\d{4}-\d\d-\d\d_\d\d-\d\d-\d\d$/);
    }
    // the page's settings as the two files and back
    const inis = Z.settingsInis({ aliasing: 2, mix: 1, 'played.rikn': 5, 'lastPlayed.rikn': 6 });
    assert.equal(inis.settings, 'aliasing=2\nmix=1\n');
    assert.equal(inis.stats, 'played.rikn=5\nlastPlayed.rikn=6\n');
    assert.deepEqual(Z.settingsJson(inis.settings, inis.stats), { aliasing: 2, mix: 1, 'played.rikn': 5, 'lastPlayed.rikn': 6 });
  }
  fs.rmSync(tmp, { recursive: true, force: true });
  // escape and the two keys that stand for it on the web (the engine's: esckey.h escAlias)
  for (const e of [{ key: 'Escape', code: 'Escape' }, { key: '§', code: 'IntlBackslash' }, { key: '`', code: 'Backquote' },
    { key: '<', code: 'IntlBackslash' }, { key: '^', code: 'Backquote' }, { key: '§', code: 'Digit6' }, { key: '`', code: 'Equal' }])
    assert.ok(Z.isEscKey(e), 'escape: ' + JSON.stringify(e));
  for (const e of [{ key: 'a', code: 'KeyA' }, { key: '1', code: 'Digit1' }, { key: '\\', code: 'Backslash' }, { key: 'F1', code: 'F1' }])
    assert.ok(!Z.isEscKey(e), 'not escape: ' + JSON.stringify(e));
  console.log('saves zip: ok');
})().catch((e) => {
  console.error(e);
  process.exit(1);
});
