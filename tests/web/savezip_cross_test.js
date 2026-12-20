// a save zip from the page loads on the desktop and the other way round: web/saves.js writes a game's zip and an all
// data zip, the desktop's code (bloomoo_tests, test_savezip.cpp "across") reads them and writes its own, which
// web/saves.js reads back. ctest runs it as savezip_cross
'use strict';
if (process.argv.includes('--help') || process.argv.includes('-h') || process.argv.length < 3) {
  console.log(`usage: node tests/web/savezip_cross_test.js BLOOMOO_TESTS
a save zip from the page read by the desktop's code and the other way round. ctest runs it as savezip_cross.

  BLOOMOO_TESTS  the test binary (build/mac/bloomoo_tests)
  -h, --help     this text

example:
  node tests/web/savezip_cross_test.js build/mac/bloomoo_tests`);
  process.exit(process.argv.length < 3 ? 2 : 0);
}
const assert = require('assert');
const fs = require('fs');
const os = require('os');
const path = require('path');
const { execFileSync } = require('child_process');
const Z = require(path.join(__dirname, '../../web/saves.js'));

const enc = (s) => new TextEncoder().encode(s);
const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'savezip-cross-'));

(async () => {
  const d = new Date(2026, 10, 12, 13, 40);
  // deflated where the page can (node has deflate-raw), as a browser's would be
  // with its state slots, opaque bytes here
  const game = await Z.writeZip([{ name: 'common/save/slot7.dta', data: enc('q'.repeat(3000)), date: d }, { name: 'profile.ini', data: enc('NAME=reksio'), date: d },
    { name: Z.MARK, data: enc('rikwa'), date: d }].concat(Z.stateEntries('', [{ path: '2026-11-12_13-40-00.zip', data: enc('web state') }], d)));
  assert.equal(new DataView(game.buffer).getUint16(8, true), 8, 'the page deflated it');
  fs.writeFileSync(path.join(dir, 'web-game.zip'), game);
  const data = await Z.packData([{ id: 'rikn', files: [{ name: 'x/y.dta', data: enc('z'.repeat(4000)), date: d }],
    states: [{ path: '2026-11-12_13-40-00.zip', data: enc('rikn state') }, { path: '2026-11-12_13-40-00_2.zip', data: enc('rikn state 2') }] }, { id: 'rikwa', files: [], states: [] },
    { id: 'riwc', files: [] }], 'aliasing=2\naliasingSet=1\nhaptics=1\n', 'played.rikn=77\n', d,
    [{ id: 'rikwa-disc-45f53c61-3d4ab6e9b1528f6a', files: [{ name: 'common/save/slot3.dta', data: enc('disc'), date: d }] }]);
  fs.writeFileSync(path.join(dir, 'web-data.zip'), data);
  fs.writeFileSync(path.join(dir, 'web-stored.zip'), await Z.writeZip([{ name: 'a.dta', data: enc('abc'), date: d }, { name: 'b/c.dta', data: enc('hello'), date: d }],
    { deflate: false }));
  fs.writeFileSync(path.join(dir, 'stamp.txt'), String(Math.floor(d / 1000)));
  execFileSync(process.argv[2], ['--test-case=savezip: across*'], { env: Object.assign({}, process.env, { SAVEZIP_CROSS: dir }), stdio: 'inherit' });
  // the desktop's, read by the page's code
  const cg = fs.readFileSync(path.join(dir, 'cpp-game.zip'));
  assert.equal(cg.readUInt16LE(8), 8, 'the desktop deflated it');
  const files = Z.saveFiles(await Z.readZip(cg));
  assert.deepEqual(files.map((f) => f.path), ['common/save/slot2.dta', 'profile.ini']);
  assert.equal(new TextDecoder().decode(files[0].data), 'w'.repeat(3000));
  assert.equal(Z.zipIsFor(await Z.readZip(cg), 'x.zip', 'rikwa'), true);
  const cs = Z.statesOf(await Z.readZip(cg), '');
  assert.deepEqual([cs.has, cs.files.map((f) => f.path), new TextDecoder().decode(cs.files[0].data)], [true, ['2025-11-12_13-20-00.zip'], 'cpp state'], "the desktop's game zip's slots");
  assert.equal(Z.zipIsFor(await Z.readZip(cg), 'x.zip', 'rikn'), false);
  const cd = await Z.readData(fs.readFileSync(path.join(dir, 'cpp-data.zip')), 'cpp-data.zip', ['rikn', 'rikwa']);
  assert.equal(cd.settings, 'aliasing=3\nhaptics=0\n');
  assert.equal(cd.stats, 'played.rikwa=55\n');
  assert.deepEqual(Object.keys(cd.games), ['rikn', 'rikwa']);
  assert.equal(cd.games.rikn[0].path, 'a/b.dta');
  assert.equal(new TextDecoder().decode(cd.games.rikn[0].data), 'y'.repeat(4000));
  assert.deepEqual(Object.keys(cd.discs), ['rikn-disc-45f53c61-3d4ab6e9b1528f6a'], "the desktop's disc folder");
  assert.equal(new TextDecoder().decode(cd.discs['rikn-disc-45f53c61-3d4ab6e9b1528f6a'][0].data), 'on the desktop');
  assert.deepEqual(Object.keys(cd.states).sort(), ['rikn', 'rikwa'], "the desktop's all data's slots: rikn's, rikwa's none");
  assert.equal(new TextDecoder().decode(cd.states.rikn[0].data), 'cpp all state');
  assert.equal(cd.states.rikwa.length, 0);
  // the same bytes both ways for the same entries stored (a deflated body may differ by the deflater, never the
  // headers round it)
  assert.ok(fs.readFileSync(path.join(dir, 'cpp-stored.zip')).equals(fs.readFileSync(path.join(dir, 'web-stored.zip'))), "the desktop's zip is the page's byte for byte");
  fs.rmSync(dir, { recursive: true, force: true });
  console.log('save zips across: ok');
})().catch((e) => {
  console.error(e);
  process.exit(1);
});
