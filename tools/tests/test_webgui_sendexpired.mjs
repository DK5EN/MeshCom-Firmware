// IDEE-08: the page's sendMessage() (src/web_functions/web/mc.js, as shipped in web_assets.h) clears the fields only on
// "sendmessage ok"; on "sendmessage expired" it shows one in-page dialog (mcAlert) and keeps the typed text and call.
// Runs the real function against a stub DOM and a fake XMLHttpRequest. No node modules needed.
//
//   node --test tools/tests/test_webgui_sendexpired.mjs

import { test } from 'node:test';
import assert from 'node:assert/strict';
import { createRequire } from 'node:module';

const { loadAssets } = createRequire(import.meta.url)('../webgui_assets.js');

const TEXT = 'Not sent: this firmware has expired. Please update the firmware.';

function run(answer, status = 200) {
  const js = loadAssets()
    .MC_JS.split('\n')
    .find((l) => l.startsWith('function sendMessage()'));
  assert.ok(js, 'sendMessage() not found in mc.js');
  const els = { sendcall: { value: 'DK5EN-1' }, messagetext: { value: 'hello' } };
  const document = { getElementById: (id) => els[id] };
  const dialogs = [];
  const mcAlert = (title, text) => dialogs.push({ title, text });
  let charsLeft = 0;
  const updateCharsLeft = () => charsLeft++;
  class XHR {
    open(m, url) { this.url = url; }
    send() { this.readyState = 4; this.status = status; this.responseText = answer; this.onreadystatechange(); }
  }
  new Function('document', 'XMLHttpRequest', 'mcAlert', 'updateCharsLeft', `${js}; sendMessage();`)(
    document, XHR, mcAlert, updateCharsLeft);
  return { els, dialogs, charsLeft };
}

test('expired: one dialog with the text, fields kept', () => {
  const r = run('sendmessage expired\r\n');
  assert.equal(r.dialogs.length, 1);
  assert.equal(r.dialogs[0].text, TEXT);
  assert.equal(r.els.sendcall.value, 'DK5EN-1');
  assert.equal(r.els.messagetext.value, 'hello');
});

test('ok: fields cleared (DM call too), no dialog', () => {
  const r = run('sendmessage ok\r\n');
  assert.equal(r.dialogs.length, 0);
  assert.equal(r.els.sendcall.value, '');
  assert.equal(r.els.messagetext.value, '');
});

for (const a of ['sendmessage refused', 'sendmessage dropped', 'sendmessage invalid', 'sendmessage failed']) {
  test(`${a}: fields kept, no dialog`, () => {
    const r = run(a);
    assert.equal(r.dialogs.length, 0);
    assert.equal(r.els.messagetext.value, 'hello');
    assert.equal(r.els.sendcall.value, 'DK5EN-1');
  });
}

test('HTTP error with the expired text: nothing happens', () => {
  assert.equal(run('sendmessage expired', 500).dialogs.length, 0);
});
