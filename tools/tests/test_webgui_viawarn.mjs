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
  const api = new Function('document', 'setvalue', 'viaSync', `${block('VIAWARN')}\nreturn {warn: viaWarn};`)(document, setvalue, viaSync);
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

test('the empty-call guard opens a dialog in the same style, not a browser alert', () => {
  const i = MC.indexOf("if(t.id=='via'&&t.checked&&c&&!c.value.trim())");
  const g = MC.slice(i, MC.indexOf('return;}', i));
  assert.ok(!/alert\(/.test(g), 'no alert()');
  assert.match(g, /mcDlg\('Via call sign missing','Enter a via call sign first, then switch Via on\.'/);
});

test('mcDlg: one OK button is focused, Escape and OK close it and run the action', () => {
  let ran = 0;
  const m = mount();
  const api2 = new Function('document', 'setvalue', 'viaSync', `${block('VIAWARN')}\nreturn mcDlg;`)({ body: m.body, createElement: el }, () => {}, () => {});
  api2('Via call sign missing', 'Enter a via call sign first, then switch Via on.', [['OK', '', () => { ran++; }]]);
  const ok = all(m.body, (x) => x.tagName === 'BUTTON' && x.textContent === 'OK')[0];
  assert.equal(ACTIVE, ok);
  all(m.body, (x) => x.attrs.role === 'alertdialog')[0].fire('keydown', { key: 'Escape' });
  assert.equal(ran, 1);
  assert.equal(all(m.body, (x) => x.attrs.role === 'alertdialog').length, 0);
});
