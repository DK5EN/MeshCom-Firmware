// MCDLG sites (operator 2026-12-13): the page's own dialogs replaced alert()/confirm(). These tests run the real
// converted handlers (decoded from the C++ string literals or cut from mc.js) against stubs and prove both answers.
//
//   node --test tools/tests/test_webgui_mcdlg_sites.mjs

import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync, readdirSync, statSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { dirname, join } from 'node:path';

const ROOT = join(dirname(fileURLToPath(import.meta.url)), '..', '..');
const WEB = join(ROOT, 'src', 'web_functions');
const read = (p) => readFileSync(join(WEB, p), 'utf8');
const MC = read('web/mc.js');
const CSS = read('web/mc.css');
// a C++ string literal's JS, as the browser sees it after HTML attribute decoding
const cdecode = (s) => s.replace(/\\"/g, '"').replace(/\\\\/g, '\\').replace(/&quot;/g, '"');

function attr(file, re) {
  const m = read(file).match(re);
  assert.ok(m, `${file}: ${re} not found`);
  return cdecode(m[1]);
}

// a confirm stub: records the call and answers yes or no
function confirmer(answer) {
  const log = [];
  const fn = (title, text, label, yes, warn, no) => { log.push({ title, text, label, warn: !!warn }); if (answer) yes(); else if (no) no(); };
  return { fn, log };
}

test('every converted onclick/onchange in the C++ sources parses as JS', () => {
  const files = ['web_functions.cpp', 'web_page_setup.cpp', 'web_page_mailbox.cpp', 'webUIComponents.cpp'];
  let n = 0;
  for (const f of files) {
    for (const m of read(f).matchAll(/on(?:click|change)=\\"([^"]*?mcConfirm[^"]*?)\\"/g)) {
      let js = cdecode(m[1]).replace(/%0?3u|%d|%u/g, '1');
      if (f === 'webUIComponents.cpp') js = js.replace(/%s/g, 'x');
      assert.doesNotThrow(() => new Function(js), `${f}: ${js}`);
      n++;
    }
  }
  assert.ok(n >= 7, `only ${n} converted handlers found`);
});

test('uic_button with a network confirmation text (quotes, concatenation) builds valid JS', () => {
  const fmt = attr('webUIComponents.cpp', /printf\("<button onclick=\\"(mcConfirm\([^"]*)", confirmationText\)/);
  const text = cdecode("Set &quot;SSID&quot; to &quot;'+document.getElementById('wifissid').value+'&quot;? The node can lose its network connection.");
  const js = fmt.replace('%s', text) + "setvalue('setssid', document.getElementById('wifissid').value,false)},1)";
  let got = null;
  const doc = { getElementById: () => ({ value: 'MyNet' }) };
  new Function('mcConfirm', 'document', 'setvalue', js)((t, m, l, yes, warn) => { got = { m, warn }; yes(); }, doc, (p, v) => { got.set = [p, v]; });
  assert.equal(got.m, 'Set "SSID" to "MyNet"? The node can lose its network connection.');
  assert.equal(got.warn, 1);
  assert.deepEqual(got.set, ['setssid', 'MyNet']);
});

test('the WiFi password confirmation never shows the typed password', () => {
  const src = read('web_functions.cpp');
  const i = src.indexOf('if (isPassword)   // the confirmation dialog never shows a typed password');
  assert.ok(i > 0);
  assert.ok(!/getElementById/.test(src.slice(i, src.indexOf('else', i))));
});

test('Store node select: Cancel keeps the old mode and saves nothing; yes saves the new mode; off saves at once', () => {
  const js = attr('web_page_mailbox.cpp', /<select id=\\"storemode\\"[^>]*?onchange=\\"(.*?)\\">/);
  const run = (prev, val, answer) => {
    const s = { value: val, attrs: { 'data-prev': prev }, getAttribute(k) { return this.attrs[k]; }, setAttribute(k, v) { this.attrs[k] = v; } };
    const saves = [], c = confirmer(answer);
    new Function('mcConfirm', 'setvalue', js).call(s, c.fn, (p, v, r) => saves.push([p, v, r]));
    return { s, saves, asked: c.log };
  };
  let r = run('off', 'own', false);
  assert.equal(r.s.value, 'off'); assert.equal(r.s.attrs['data-prev'], 'off'); assert.deepEqual(r.saves, []); assert.equal(r.asked[0].warn, true);
  r = run('off', 'own', true);
  assert.equal(r.s.value, 'own'); assert.equal(r.s.attrs['data-prev'], 'own'); assert.deepEqual(r.saves, [['store', 'own', true]]);
  r = run('own', 'off', false);
  assert.deepEqual(r.saves, [['store', 'off', true]]); assert.equal(r.asked.length, 0);
});

function block(name) {
  const a = MC.indexOf(`// ${name}-JS-BEGIN`), b = MC.indexOf(`// ${name}-JS-END`);
  assert.ok(a >= 0 && b > a, name);
  return MC.slice(a, b);
}
function fnSrc(name) {
  const i = MC.indexOf(`function ${name}(`);
  assert.ok(i >= 0, name);
  return MC.slice(i, MC.indexOf('\n', i));
}

test('uploadconfig: no file -> notice only; Cancel sends nothing; yes POSTs the file once', async () => {
  const src = fnSrc('uploadconfig') + '\n' + fnSrc('uploadcfgGo') + '\nreturn uploadconfig;';
  const run = (files, answer) => {
    const posts = [], alerts = [], c = confirmer(answer);
    class FR { readAsText(f) { this.result = f; this.onload(); } }
    const fetch = (u, o) => { posts.push([u, o.method, o.body]); return Promise.resolve({ ok: true, text: () => Promise.resolve('done') }); };
    const doc = { getElementById: () => ({ files }) };
    new Function('document', 'mcConfirm', 'mcAlert', 'FileReader', 'fetch', src)(doc, c.fn, (t, m) => alerts.push(m), FR, fetch)();
    return { posts, alerts, asked: c.log };
  };
  let r = run([], true);
  assert.deepEqual(r.posts, []); assert.equal(r.asked.length, 0); assert.match(r.alerts[0], /Choose a config file/);
  r = run(['{"a":1}'], false);
  assert.deepEqual(r.posts, []); assert.equal(r.asked[0].warn, true);
  r = run(['{"a":1}'], true);
  await new Promise((res) => setTimeout(res, 0));
  assert.deepEqual(r.posts, [['/config', 'POST', '{"a":1}']]);
});

test('setvalue refusal: the page reloads only after OK, so the dialog is not wiped and focus can return', () => {
  const src = fnSrc('setvalue');
  assert.match(src, /returncode'\]==1\)mcAlert\("Not saved",[^;]*,svReload\)/);
  assert.match(src, /returncode'\]==2\)mcAlert\("Not saved","Parameter unknown to node\.",svReload\)/);
  assert.ok(!/returncode'\]>0\)\{loadPage/.test(src), 'no reload right behind the dialog');
});

// WIFI-OFF-01: the setup page's WiFi switch
test('WiFi switch: off asks first, Cancel flips it back and posts nothing; on posts without a question', () => {
  const run = (value, answer) => {
    const c = confirmer(answer);
    const box = { checked: value === 'on' };
    const urls = [];
    const never = { then: () => never };
    const f = new Function('mcConfirm', 'document', 'fetch', 'mcAlert', 'loadPage', 'cpage', 'csender', fnSrc('setvalue') + '\nreturn setvalue;')(
      c.fn, { getElementById: () => box }, (u) => { urls.push(u); return never; }, () => {}, () => {}, 'setup', null);
    f('wifi', value, false);
    return { asked: c.log, urls, box };
  };
  let r = run('off', false);
  assert.equal(r.asked.length, 1);
  assert.equal(r.asked[0].warn, true);
  assert.match(r.asked[0].text, /Bluetooth.*--wifi on/);
  assert.deepEqual(r.urls, []);
  assert.equal(r.box.checked, true);
  r = run('off', true);
  assert.deepEqual(r.urls, ['/setparam/?wifi=off%20confirm']);
  r = run('on', false);
  assert.equal(r.asked.length, 0);
  assert.deepEqual(r.urls, ['/setparam/?wifi=on']);
});

test('Bluetooth switch: off asks first and posts the confirm form', () => {
  const run = (answer) => {
    const c = confirmer(answer), box = { checked: false }, urls = [];
    const never = { then: () => never };
    new Function('mcConfirm', 'document', 'fetch', 'mcAlert', 'loadPage', 'cpage', 'csender', fnSrc('setvalue') + '\nreturn setvalue;')(
      c.fn, { getElementById: () => box }, (u) => { urls.push(u); return never; }, () => {}, () => {}, 'setup', null)('ble', 'off', false);
    return { asked: c.log, urls, box };
  };
  let r = run(false);
  assert.match(r.asked[0].text, /5 minutes after every restart/);
  assert.deepEqual(r.urls, []);
  assert.equal(r.box.checked, true);
  r = run(true);
  assert.deepEqual(r.urls, ['/setparam/?ble=off%20confirm']);
});

test('WiFi switch: the setup page has it, and the parameter table routes it to --wifi (ESP32 only)', () => {
  assert.match(read('web_page_setup.cpp'), /#if defined\(ESP32\)\n[^\n]*\n\s*_create_setup_switch_element\("wifi", "WiFi",[^\n]*node_wifion\);\n\s*#endif/);
  assert.match(read('web_setup.cpp'), /#if defined\(ESP32\)\n\s*WSP_ONOFF \("wifi", "wifi", meshcom_settings\.node_wifion\)[^\n]*\n\s*#endif/);
});

test('the mailbox auto refresh pauses while a page dialog is open', () => {
  const m = read('web_functions.cpp').match(/function autorefreshMbox\(\)\{([^}]*)\}/);
  assert.ok(m);
  let loads = 0;
  const f = (open) => new Function('cpage', 'document', 'loadPage', 'csender', m[1])('mailbox', { querySelector: () => (open ? {} : null) }, () => loads++, null);
  f(true); assert.equal(loads, 0);
  f(false); assert.equal(loads, 1);
});

test('dialog box: focusable (tabindex -1) so Escape/Tab work after a click on its text; unique ids per dialog', () => {
  const b = block('MCDLG');
  assert.match(b, /setAttribute\('tabindex','-1'\)/);
  assert.match(b, /mcDlgN/);
  assert.ok(!/'mcdlgttl'\)/.test(b), 'fixed id');
});

test('dialog CSS: buttons take theme colours (not browser defaults), text wraps long tokens', () => {
  assert.match(CSS, /\.mcdlg \.dlgbtns button \{[^}]*background:var\(--mcbg\)[^}]*color:var\(--mcgray\)[^}]*border:1px solid var\(--mcbord\)/);
  assert.match(CSS, /\.mcdlg \.dlgtxt \{[^}]*overflow-wrap:anywhere/);
});

function walk(d, out = []) {
  for (const f of readdirSync(d)) { const p = join(d, f); if (statSync(p).isDirectory()) walk(p, out); else if (/\.(cpp|h|js)$/.test(f) && f !== 'web_assets.h') out.push(p); }
  return out;
}
test('no browser alert/confirm/prompt anywhere in src/web_functions (window.* and spaced forms too)', () => {
  const files = walk(WEB);
  assert.ok(files.length > 20);
  for (const p of files) {
    const code = readFileSync(p, 'utf8').split('\n').filter((l) => !/^\s*(\/\/|\*)/.test(l)).join('\n');
    assert.ok(!/\b(alert|confirm|prompt)\s*\(/.test(code), `${p} still calls a browser dialog`);
  }
});
