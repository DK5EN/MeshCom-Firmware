// VIAWARN: turning Via on asks first (operator 2026-12-13). Block VIAWARN-JS of src/web_functions/web/mc.js:
// switching on opens a red warning dialog, Cancel (focused) leaves Via off and saves nothing, "Turn Via on anyway"
// saves "on"; switching off saves at once without a dialog. Stub DOM, no jsdom.
//
//   node --test tools/tests/test_webgui_viawarn.mjs

import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { dirname, join } from 'node:path';

const MC = readFileSync(join(dirname(fileURLToPath(import.meta.url)), '..', '..', 'src', 'web_functions', 'web', 'mc.js'), 'utf8');
const SETUP = readFileSync(join(dirname(fileURLToPath(import.meta.url)), '..', '..', 'src', 'web_functions', 'web_page_setup.cpp'), 'utf8');

function block(name) {
  const a = MC.indexOf(`// ${name}-JS-BEGIN`);
  const b = MC.indexOf(`// ${name}-JS-END`);
  assert.ok(a >= 0 && b > a, `mc.js has no ${name}-JS block`);
  return MC.slice(a, b);
}

let ACTIVE = null;
function el(tag) {
  const e = {
    tagName: String(tag).toUpperCase(), children: [], attrs: {}, handlers: {}, dataset: {}, className: '', _text: '', checked: false, removed: false,
    appendChild(c) { c.parent = e; e.children.push(c); return c; },
    setAttribute(k, v) { e.attrs[k] = String(v); },
    getAttribute(k) { return k in e.attrs ? e.attrs[k] : null; },
    addEventListener(t, f) { (e.handlers[t] = e.handlers[t] || []).push(f); },
    focus() { ACTIVE = e; },
    remove() { e.removed = true; if (e.parent) e.parent.children = e.parent.children.filter((x) => x !== e); },
    fire(t, ev) { (e.handlers[t] || []).forEach((f) => f(Object.assign({ preventDefault() {}, target: e }, ev))); },
    get textContent() { return e._text + e.children.map((c) => c.textContent).join(''); },
    set textContent(v) { e._text = String(v); e.children = []; },
  };
  return e;
}
function all(root, pred, out = []) { if (pred(root)) out.push(root); root.children.forEach((c) => all(c, pred, out)); return out; }

function mount() {
  const sw = el('input');
  const body = el('body');
  const calls = [];
  const call = el('input'); call.value = 'DK5EN-1'; call.classes = new Set();
  call.classList = { toggle(c, on) { if (on) call.classes.add(c); else call.classes.delete(c); } };
  const document = { body, createElement: el, getElementById: (id) => (id === 'via' ? sw : id === 'viacall' ? call : null) };
  const viaSync = () => { call.classList.toggle('dim', !sw.checked); call.setAttribute('aria-disabled', sw.checked ? 'false' : 'true'); };
  const setvalue = (p, v) => calls.push([p, v]);
  const api = new Function('document', 'setvalue', 'viaSync', `${block('MCDLG')}\n${block('VIAWARN')}\nreturn {warn: viaWarn};`)(document, setvalue, viaSync);
  return { api, sw, call, viaSync, body, calls, dlg: () => all(body, (x) => x.attrs.role === 'alertdialog')[0], btn: (t) => all(body, (x) => x.tagName === 'BUTTON' && x.textContent === t)[0] };
}

test('the Via switch goes through viaWarn, not straight to setvalue', () => {
  assert.match(SETUP, /id=\\"via\\" %s onchange=\\"viaWarn\(this\)\\"/);
});

test('switching on opens the red warning, Cancel is focused and nothing is saved', () => {
  const m = mount();
  m.sw.checked = true;
  m.api.warn(m.sw);
  const d = m.dlg();
  assert.ok(d, 'no alertdialog');
  assert.equal(d.attrs['aria-modal'], 'true');
  assert.match(d.textContent, /Not recommended\. Do not turn this on unless you fully understand the consequences: a via path causes packet loss and makes your own transmissions less reliable\./);
  assert.equal(m.sw.checked, false, 'the switch stays off until confirmed');
  assert.equal(ACTIVE, m.btn('Cancel'));
  assert.deepEqual(m.calls, []);
  m.btn('Cancel').fire('click');
  assert.equal(m.dlg(), undefined);
  assert.equal(m.sw.checked, false);
  assert.deepEqual(m.calls, []);
  assert.equal(ACTIVE, m.sw, 'focus back on the switch');
});

test('Escape cancels like the Cancel button', () => {
  const m = mount();
  m.sw.checked = true;
  m.api.warn(m.sw);
  m.dlg().fire('keydown', { key: 'Escape' });
  assert.equal(m.dlg(), undefined);
  assert.equal(m.sw.checked, false);
  assert.deepEqual(m.calls, []);
});

test('"Turn Via on anyway" saves on', () => {
  const m = mount();
  m.sw.checked = true;
  m.api.warn(m.sw);
  m.btn('Turn Via on anyway').fire('click');
  assert.equal(m.sw.checked, true);
  assert.deepEqual(m.calls, [['via', 'on']]);
  assert.equal(m.dlg(), undefined);
});

test('switching off saves at once, no dialog', () => {
  const m = mount();
  m.sw.checked = false;
  m.api.warn(m.sw);
  assert.equal(m.dlg(), undefined);
  assert.deepEqual(m.calls, [['via', 'off']]);
});

test('after Cancel the call field is dimmed again (the capture guard had un-dimmed it with the switch on)', () => {
  const m = mount();
  m.sw.checked = true;
  m.viaSync();   // what the capture guard in mc.js does before viaWarn runs
  m.api.warn(m.sw);
  m.btn('Cancel').fire('click');
  assert.ok(m.call.classes.has('dim'));
  assert.equal(m.call.attrs['aria-disabled'], 'true');
});

test('the empty-call guard is a capture listener that stops viaWarn, so no dialog and no save', () => {
  // mc.js: the document capture listener checks the via call before the inline onchange (viaWarn) runs
  const i = MC.indexOf("if(t.id=='via'&&t.checked&&c&&!c.value.trim()){ev.stopImmediatePropagation();t.checked=false;");
  assert.ok(i > 0, 'guard missing');
  assert.match(MC.slice(i - 400, i), /addEventListener\('change',function\(ev\)\{/);
  assert.match(MC.slice(i, i + 400), /\},true\)/, 'capture phase');
});

test('the empty-call guard opens the page dialog (normal text, not a severe warning), not a browser alert', () => {
  const i = MC.indexOf("if(t.id=='via'&&t.checked&&c&&!c.value.trim())");
  const g = MC.slice(i, MC.indexOf('return;}', i));
  assert.ok(!/alert\(/.test(g), 'no alert()');
  assert.match(g, /mcAlert\('Via call sign missing','Enter a via call sign first, then switch Via on\.'/);
});

function dlgApi() {
  const body = el('body');
  const doc = { body, createElement: el };
  const api = new Function('document', `${block('MCDLG')}\nreturn {mcDlg, mcAlert, mcConfirm};`)(doc);
  return { api, body, dlg: () => all(body, (x) => x.attrs.role === 'dialog' || x.attrs.role === 'alertdialog')[0], btn: (t) => all(body, (x) => x.tagName === 'BUTTON' && x.textContent === t)[0] };
}

test('mcAlert: one OK button is focused, Escape and OK close it and run the action', () => {
  let ran = 0;
  const m = dlgApi();
  m.api.mcAlert('Not saved', 'Value could not be set.', () => { ran++; });
  assert.equal(ACTIVE, m.btn('OK'));
  m.dlg().fire('keydown', { key: 'Escape' });
  assert.equal(ran, 1);
  assert.equal(m.dlg(), undefined);
});

test('normal dialog: role dialog, no warn class; severe: role alertdialog and class dlgwarn (red via CSS)', () => {
  const m = dlgApi();
  m.api.mcAlert('Not saved', 'x');
  assert.equal(m.dlg().attrs.role, 'dialog');
  assert.ok(!/dlgwarn/.test(m.dlg().className));
  m.btn('OK').fire('click');
  m.api.mcConfirm('Purge all?', 'y', 'Purge all', () => {}, 1);
  assert.equal(m.dlg().attrs.role, 'alertdialog');
  assert.match(m.dlg().className, /\bdlgwarn\b/);
  assert.match(m.btn('Purge all').className, /\bdlgdanger\b/);
});

test('mcConfirm: Cancel is focused; Escape, backdrop and Cancel never run the action; the action button does once', () => {
  let yes = 0, no = 0;
  const m = dlgApi();
  const open = () => m.api.mcConfirm('Reboot?', 'The node reboots now.', 'Reboot', () => { yes++; }, 0, () => { no++; });
  open(); assert.equal(ACTIVE, m.btn('Cancel')); m.dlg().fire('keydown', { key: 'Escape' });
  open(); m.btn('Cancel').fire('click');
  open(); const back = m.body.children[0]; back.fire('click', { target: back });
  assert.deepEqual([yes, no], [0, 3]);
  open(); m.btn('Reboot').fire('click');
  assert.deepEqual([yes, no], [1, 3]);
  assert.equal(m.dlg(), undefined);
});

// the source-wide no-alert sweep lives in test_webgui_mcdlg_sites.mjs

test('dialog CSS uses theme tokens and font-relative sizes only (light/dark and font size S/M/L follow)', () => {
  const css = readFileSync(join(dirname(fileURLToPath(import.meta.url)), '..', '..', 'src', 'web_functions', 'web', 'mc.css'), 'utf8');
  const rules = css.split('\n').filter((l) => /^\.mcdlg/.test(l));
  assert.ok(rules.length >= 5);
  for (const r of rules) {
    assert.ok(!/#[0-9a-f]{3,6}\b|rgba?\(/i.test(r), `hard-coded colour: ${r}`);
    assert.ok(!/font-size:\s*\d+px/.test(r), `fixed px font size: ${r}`);
  }
  assert.match(css, /\.mcdlg\.dlgwarn \.dlgtxt \{color:var\(--mcred\)/);
  assert.match(css, /\.mcdlg \.dlgtxt \{color:var\(--mcgray\)/);
});
