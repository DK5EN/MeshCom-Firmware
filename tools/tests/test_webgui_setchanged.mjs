// The latitude, longitude and altitude fields hold the real value, so it can be edited. setChanged() (mc.js, as shipped in
// web_assets.h) sends a position only when it was edited: the page shows 4 decimals, the node stores more.
// The source pins keep the values out of the placeholders and the NTP hint on the server in use.
//
//   node --test tools/tests/test_webgui_setchanged.mjs

import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { createRequire } from 'node:module';

const { loadAssets } = createRequire(import.meta.url)('../webgui_assets.js');
const setup = readFileSync(new URL('../../src/web_functions/web_page_setup.cpp', import.meta.url), 'utf8');

function page(shown, returncode = 0) {
  const js = loadAssets().MC_JS.split('\n').find((l) => l.startsWith('function setChanged('));
  assert.ok(js, 'setChanged() not found in mc.js');
  const f = { value: shown, defaultValue: shown };
  const sent = [];
  const setvalue = (param, value, refresh, done) => { sent.push([param, value, refresh]); done({ returncode }); };
  const click = new Function('document', 'setvalue', `${js}; return () => setChanged('latitude','setlat');`)(
    { getElementById: (id) => (id === 'latitude' ? f : null) }, setvalue);
  return { f, sent, click };
}

test('unedited, only blanks added, or emptied: nothing is sent', () => {
  for (const v of ['48.4078', ' 48.4078 ', '', '  ']) {
    const p = page('48.4078');
    p.f.value = v;
    p.click();
    assert.deepEqual(p.sent, [], JSON.stringify(v));
  }
});

test('an edited value is sent once, and the old value can be set again', () => {
  const p = page('48.4078');
  p.f.value = ' 48.5 ';
  p.click();
  p.f.value = '48.5';
  p.click();
  p.f.value = '48.4078';
  p.click();
  assert.deepEqual(p.sent, [['setlat', '48.5', false], ['setlat', '48.4078', false]]);
});

test('a refused value stays unsaved, so the check mark sends it again', () => {
  const p = page('48.4078', 1);
  p.f.value = '99';
  p.click();
  p.click();
  assert.equal(p.sent.length, 2);
});

test('the page puts the values into the fields, not into the placeholders', () => {
  assert.match(setup, /value=\\"%s\\" maxlength=\\"12\\" size=\\"10\\" inputmode=\\"decimal\\">/);
  assert.match(setup, /id=\\"altitude\\" value=\\"%s\\"/);
  assert.match(setup, /setChanged\('%s','%s'\)/);
});

test('the NTP hint is the server in use, not an example address', () => {
  const line = setup.split('\n').find((l) => l.includes('"ownntp"'));
  assert.match(line, /getEffectiveNtpServer\(\)/);
  assert.doesNotMatch(line, /192\.168/);
});
