// which browsers go without threads: every webkit before 27, the page and the service worker alike
if (process.argv.includes('-h') || process.argv.includes('--help')) {
  console.log('usage: node tests/web/threads_rule_test.js\nwhich browsers go without threads: the rule in web/index.html and web/sw.js on a table of user agents.');
  process.exit(0);
}
const fs = require('fs');
const path = require('path');
const assert = require('assert');

function rule(file) {
  const text = fs.readFileSync(path.join(__dirname, '../../web', file), 'utf8');
  const m = /function webkitBefore27\(ua, jspi\) \{[\s\S]*?\n\}/.exec(text);
  assert.ok(m, file + ' has the rule');
  return new Function(m[0] + '; return webkitBefore27;')();
}

const safari = (os, v) => `Mozilla/5.0 (${os}) AppleWebKit/605.1.15 (KHTML, like Gecko) Version/${v} Mobile/15E148 Safari/604.1`;
const ios = 'iPhone; CPU iPhone OS 18_6 like Mac OS X';
const mac = 'Macintosh; Intel Mac OS X 10_15_7';
const cases = [
  [safari(ios, '26.0'), true],
  [safari(ios, '26.0.1'), true],
  [safari(ios, '26.1'), true],
  [safari(ios, '18.7'), true],
  [safari(ios, '27.0'), false],
  [safari(ios, '27.1'), false],
  [safari(ios, '100.0'), false],
  [safari(mac, '26.3'), true],
  [safari(mac, '27.0'), false],
  // chrome and firefox on ios: their webkit can't be told, jspi or not
  ['Mozilla/5.0 (iPhone; CPU iPhone OS 18_6 like Mac OS X) AppleWebKit/605.1.15 (KHTML, like Gecko) CriOS/140.0 Mobile/15E148 Safari/604.1', true],
  ['Mozilla/5.0 (iPhone; CPU iPhone OS 18_6 like Mac OS X) AppleWebKit/605.1.15 (KHTML, like Gecko) FxiOS/140.0 Mobile/15E148 Safari/605.1.15', true],
  ['Mozilla/5.0 (iPhone; CPU iPhone OS 18_6 like Mac OS X) AppleWebKit/605.1.15 (KHTML, like Gecko) CriOS/140.0 Mobile/15E148 Safari/604.1', true, true],
  ['Mozilla/5.0 (iPhone; CPU iPhone OS 18_6 like Mac OS X) AppleWebKit/605.1.15 (KHTML, like Gecko) FxiOS/140.0 Mobile/15E148 Safari/605.1.15', true, true],
  // a home screen app: no Version token, JSPI tells
  ['Mozilla/5.0 (iPhone; CPU iPhone OS 18_6 like Mac OS X) AppleWebKit/605.1.15 (KHTML, like Gecko) Mobile/15E148', true, false],
  ['Mozilla/5.0 (iPhone; CPU iPhone OS 18_6 like Mac OS X) AppleWebKit/605.1.15 (KHTML, like Gecko) Mobile/15E148', false, true],
  // a Version token decides, jspi or not
  [safari(ios, '26.0'), true, true],
  [safari(ios, '27.0'), false, false],
  // not webkit
  ['Mozilla/5.0 (Macintosh; Intel Mac OS X 10_15_7) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/140.0.0.0 Safari/537.36', false],
  ['Mozilla/5.0 (Linux; Android 14) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/140.0.0.0 Mobile Safari/537.36', false],
  ['Mozilla/5.0 (Windows NT 10.0; Win64; x64) AppleWebKit/537.36 (KHTML, like Gecko) Chrome/140.0.0.0 Safari/537.36 Edg/140.0.0.0', false],
  ['Mozilla/5.0 (Macintosh; Intel Mac OS X 10.15; rv:140.0) Gecko/20100101 Firefox/140.0', false],
  ['', false],
];
for (const file of ['index.html', 'sw.js']) {
  const f = rule(file);
  for (const [ua, want, jspi] of cases) assert.strictEqual(f(ua, !!jspi), want, file + ': ' + ua + ' jspi ' + !!jspi);
}
console.log('threads rule ok');
