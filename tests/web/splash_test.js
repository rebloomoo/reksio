// the installed app's launch is black: the images all zero, one for each tag of the page, no other
// colour in the manifest or the page's head
'use strict';
if (process.argv.includes('--help') || process.argv.includes('-h')) {
  console.log('usage: node tests/web/splash_test.js\n\nweb/index.html and web/manifest.webmanifest against tools/blacksplash.py. no flags, no environment variables.');
  process.exit(0);
}
const assert = require('assert');
const { execFileSync } = require('child_process');
const fs = require('fs');
const os = require('os');
const path = require('path');
const zlib = require('zlib');
const root = path.join(__dirname, '../..');
const page = fs.readFileSync(path.join(root, 'web/index.html'), 'utf8');
const manifest = JSON.parse(fs.readFileSync(path.join(root, 'web/manifest.webmanifest'), 'utf8'));
assert.strictEqual(manifest.background_color, '#000000');
assert.strictEqual(manifest.theme_color, '#000000');
assert(/name="theme-color" content="#000000"/.test(page));
assert(/<html style="background:#000/.test(page));
const dir = fs.mkdtempSync(path.join(os.tmpdir(), 'splash'));
execFileSync('python3', [path.join(root, 'tools/blacksplash.py'), dir]);
const tags = [...page.matchAll(/apple-touch-startup-image" href="([^"]+)"/g)].map((m) => m[1]);
assert(tags.length >= 44, 'every screen, both ways');
for (const t of tags) {
  const d = fs.readFileSync(path.join(dir, t));
  assert(d.length < 2000, t + ' stays tiny');
  const m = /splash-(\d+)x(\d+)/.exec(t);
  assert.strictEqual(d.readUInt32BE(16), +m[1]);
  assert.strictEqual(d.readUInt32BE(20), +m[2]);
  const n = d.readUInt32BE(33), raw = zlib.inflateSync(d.subarray(41, 41 + n));
  assert(raw.every((b) => b === 0), t + ' is black');
}
fs.rmSync(dir, { recursive: true });
console.log('splash: ok');
