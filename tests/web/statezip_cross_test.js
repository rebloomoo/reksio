// a save state zip of the desktop's box loads on the page and one of the page's on the desktop, its preview with it:
// the desktop's code (bloomoo_tests, test_stateslots.cpp "across") writes a state zip as its box keeps it, the
// page's code (web/saves.js) reads it as its slot list and its drop do and checks the thumb, then writes a zip of its
// own of those entries, which the desktop's code reads as a slot with its picture. ctest runs it as statezip_cross
'use strict';
if (process.argv.includes('--help') || process.argv.includes('-h') || process.argv.length < 3) {
  console.log(`usage: node tests/web/statezip_cross_test.js BLOOMOO_TESTS
a save state zip of the desktop read by the page's code and the other way round, the thumb in both. ctest runs it
as statezip_cross.

  BLOOMOO_TESTS  the test binary (build/mac/bloomoo_tests)
  -h, --help     this text

example:
  node tests/web/statezip_cross_test.js build/mac/bloomoo_tests`);
  process.exit(process.argv.length < 3 ? 2 : 0);
}
const assert = require('assert');
const fs = require('fs');
const os = require('os');
const path = require('path');
const { execFileSync } = require('child_process');
const Z = require(path.join(__dirname, '../../web/saves.js'));

const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'statezip-cross-'));
const run = (read) => execFileSync(process.argv[2], ['--test-case=stateslots: across*'],
  { env: Object.assign({}, process.env, { STATEZIP_CROSS: dir }, read ? { STATEZIP_CROSS_READ: '1' } : {}), stdio: 'inherit' });
// a lossy webp's size from its VP8 frame header
function webpSize(b) {
  assert.equal(Buffer.from(b.slice(0, 4)).toString(), 'RIFF');
  assert.equal(Buffer.from(b.slice(8, 12)).toString(), 'WEBP');
  assert.equal(Buffer.from(b.slice(12, 16)).toString(), 'VP8 ');
  assert.deepEqual([b[23], b[24], b[25]], [0x9d, 0x01, 0x2a], 'a vp8 key frame');
  return [(b[26] | b[27] << 8) & 0x3fff, (b[28] | b[29] << 8) & 0x3fff];
}

(async () => {
  // the desktop's slot zip, read as the page reads a picked or dropped state and keeps it in a slot (semPut's row)
  run(false);
  const cpp = new Uint8Array(fs.readFileSync(path.join(dir, 'cpp-state.zip')));
  const s = await Z.semStateFromZip(cpp);
  assert.equal(s.meta.game, 'rikwa');
  assert.equal(s.meta.scene, 'S01_START');
  assert.equal(s.meta.savedAt, 1762950000);
  assert.equal(s.meta.release, 'packed');
  assert.equal(typeof s.meta.format, 'number');
  assert.ok(s.zip === cpp, 'the slot keeps the very bytes');
  // the preview the page's list shows: the zip's thumb.webp, 200 x 150
  assert.ok(s.thumb && s.thumb.length > 30, 'a thumb');
  assert.deepEqual(webpSize(s.thumb), [200, 150]);
  const entries = await Z.readZip(cpp);
  const d = Z.dropOf(entries, { game: 'rikwa', release: 'packed', known: ['rikn', 'rikwa'] });
  assert.equal(d.kind, 'state');
  assert.equal(d.why, '', 'it loads into rikwa on the page');
  assert.equal(Z.dropOf(entries, { game: 'rikn', release: 'packed', known: ['rikn', 'rikwa'] }).why, 'that state is of another game.');
  assert.equal(Z.dropOf(entries, { game: 'rikwa', release: 'disc-45f53c61-3d4ab6e9b1528f6a', known: ['rikwa'] }).why,
    'this state is from another disc or data release and cannot be loaded.');
  assert.equal(Z.semStateLine(s.meta).split(' · ')[0], 'S01_START');

  // the page's: its own state.json, the stream and the thumb as they came, zipped by the page's writer
  const at = new Date(1762950600 * 1000);
  const meta = Object.assign({}, s.meta, { scene: 'S02_WEB', savedAt: 1762950600 });
  const bin = entries.filter((e) => e.name === 'state.bin')[0].data;
  // the cursor kept with it (cursor.webp, state.json cursorX...): the page reads it as this side wrote it
  assert.ok(s.cursor && s.cursor.length > 12, 'a cursor');
  assert.equal(Buffer.from(s.cursor.slice(12, 16)).toString(), 'VP8L', 'lossless');
  assert.deepEqual([s.meta.cursorX, s.meta.cursorY, s.meta.cursorHotX, s.meta.cursorHotY], [300, 200, 1, 0]);
  // the picture kept with it (screenshot.webp, lossless)
  assert.ok(s.screenshot && s.screenshot.length > 12, 'a picture');
  assert.equal(Buffer.from(s.screenshot.slice(12, 16)).toString(), 'VP8L', 'lossless');
  const web = await Z.writeZip([{ name: 'state.json', data: new TextEncoder().encode(JSON.stringify(meta)), date: at },
    { name: 'state.bin', data: bin, date: at }, { name: 'thumb.webp', data: s.thumb, date: at }, { name: 'cursor.webp', data: s.cursor, date: at },
    { name: 'screenshot.webp', data: s.screenshot, date: at }]);
  fs.writeFileSync(path.join(dir, 'web-state.zip'), web);
  fs.writeFileSync(path.join(dir, 'thumb.webp'), s.thumb);
  // the page reads its own back the same
  const w = await Z.semStateFromZip(web);
  assert.equal(w.meta.scene, 'S02_WEB');
  assert.ok(Buffer.from(w.thumb).equals(Buffer.from(s.thumb)));
  run(true);
  fs.rmSync(dir, { recursive: true, force: true });
  console.log('state zips across: ok');
})().catch((e) => {
  console.error(e);
  process.exit(1);
});
