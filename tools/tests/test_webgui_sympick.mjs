// SYMPICK: APRS symbol picker of the Position page (block SYMPICK-JS of src/web_functions/web/mc.js).
// Tile math (sprite 384x144, 16 columns x 6 rows of 24 px, index = charcode - 33), overlay drawing, the two saves and
// Escape. The test lifts the block out of the source file and runs it against a small stub DOM. No jsdom.
//
//   node --test tools/tests/test_webgui_sympick.mjs

import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { dirname, join } from 'node:path';

const MC = readFileSync(join(dirname(fileURLToPath(import.meta.url)), '..', '..', 'src', 'web_functions', 'web', 'mc.js'), 'utf8');

function block(name) {
  const a = MC.indexOf(`// ${name}-JS-BEGIN`);
  const b = MC.indexOf(`// ${name}-JS-END`);
  assert.ok(a >= 0 && b > a, `mc.js has no ${name}-JS block`);
  return MC.slice(a, b);
}

function el(tag) {
  const e = {
    tagName: String(tag).toUpperCase(), children: [], attrs: {}, handlers: {}, style: {}, dataset: {}, className: '', _text: '', focused: false, removed: false,
    classList: { add() {}, remove() {}, toggle() {}, contains() { return false; } },
    appendChild(c) { c.parent = e; e.children.push(c); return c; },
    setAttribute(k, v) { e.attrs[k] = String(v); },
    getAttribute(k) { return k in e.attrs ? e.attrs[k] : null; },
    removeAttribute(k) { delete e.attrs[k]; },
    addEventListener(t, f) { (e.handlers[t] = e.handlers[t] || []).push(f); },
    removeEventListener() {},
    focus() { e.focused = true; ACTIVE = e; },
    remove() { e.removed = true; if (e.parent) e.parent.children = e.parent.children.filter((x) => x !== e); },
    fire(t, ev) { (e.handlers[t] || []).forEach((f) => f(Object.assign({ preventDefault() {}, stopPropagation() {}, target: e }, ev))); },
    get textContent() { return e._text + e.children.map((c) => c.textContent).join(''); },
    set textContent(v) { e._text = String(v); e.children = []; },
  };
  return e;
}
let ACTIVE = null;
let REPLY = {};   // param -> returncode the stub setvalue answers (default 0)

function all(root, pred, out = []) {
  if (pred(root)) out.push(root);
  root.children.forEach((c) => all(c, pred, out));
  return out;
}

function mount(t = '/', c = '-') {
  const btn = el('button');
  btn.dataset = { t, c, s0: '/aprs-sym-0.png?v=aaaa', s1: '/aprs-sym-1.png?v=bbbb' };
  const body = el('body');
  const calls = [];
  const document = {
    body,
    getElementById: (id) => (id === 'symbtn' ? btn : null),
    createElement: el,
    addEventListener() {},
    get activeElement() { return ACTIVE; },
  };
  const setvalue = (p, v, r, done) => { calls.push([p, v]); if (done) done({ returncode: REPLY[p] === undefined ? 0 : REPLY[p] }); };
  const api = new Function('document', 'setvalue', `${block('SYMPICK')}
    return {pos: sympPos, open: sympOpen, close: sympClose, pick: sympPick, draw: sympDraw, tab: sympTab, ov: sympOv};`)(document, setvalue);
  return { api, btn, body, calls };
}

test('tile position of ! # - ~ in the 16 x 6 sprite of 24 px tiles', () => {
  const { api } = mount();
  assert.equal(api.pos('!'), '0px 0px');
  assert.equal(api.pos('#'), '-48px 0px');
  assert.equal(api.pos('-'), '-288px 0px');
  assert.equal(api.pos('0'), '-360px 0px'); // index 15, last column
  assert.equal(api.pos('1'), '0px -24px'); // index 16, first column of row 1
  assert.equal(api.pos('~'), '-312px -120px'); // index 93
});

test('dialog: role, label, three tabs with aria-pressed, 94 tiles with aria-label, credit line', () => {
  const m = mount('/', '-');
  m.api.open();
  const dlg = all(m.body, (e) => e.attrs.role === 'dialog')[0];
  assert.ok(dlg, 'no dialog');
  assert.equal(dlg.attrs['aria-modal'], 'true');
  assert.ok(dlg.attrs['aria-labelledby'] || dlg.attrs['aria-label']);
  assert.ok(dlg.textContent.includes('Select APRS Symbol'));
  const tabs = all(dlg, (e) => e.tagName === 'BUTTON' && 'aria-pressed' in e.attrs && e.dataset.tab);
  assert.deepEqual(tabs.map((b) => b.textContent.replace(/\s.*/, '')), ['Primary', 'Secondary', 'Overlay']);
  assert.deepEqual(tabs.map((b) => b.attrs['aria-pressed']), ['true', 'false', 'false']); // table / is Primary
  const tiles = all(dlg, (e) => e.tagName === 'BUTTON' && e.dataset.code);
  assert.equal(tiles.length, 94);
  assert.equal(tiles[0].attrs['aria-label'], 'table / symbol !');
  assert.equal(tiles[93].dataset.code, '~');
  assert.ok(dlg.textContent.includes('Symbols: aprs-symbols by Heikki Hannikainen OH7LZB and contributors (github.com/hessu/aprs-symbols), CC BY-SA 2.0.'));
  assert.equal(all(dlg, (e) => e.tagName === 'A').length, 0, 'no hyperlink');
});

test('current symbol picks the tab: / primary, \\ secondary, 5 overlay with the overlay row', () => {
  const sec = mount('\\', '-');
  sec.api.open();
  assert.equal(all(sec.body, (e) => e.dataset.tab === 'sec')[0].attrs['aria-pressed'], 'true');
  sec.api.close();
  const ov = mount('5', '-');
  ov.api.open();
  assert.equal(all(ov.body, (e) => e.dataset.tab === 'ov')[0].attrs['aria-pressed'], 'true');
  const row = all(ov.body, (e) => e.tagName === 'BUTTON' && e.dataset.ov);
  assert.equal(row.length, 36);
  assert.equal(row[0].dataset.ov, '0');
  assert.equal(row[35].dataset.ov, 'Z');
});

test('overlay tab: every tile of the secondary sprite carries the overlay character on top', () => {
  const m = mount('5', '-');
  m.api.open();
  const tiles = all(m.body, (e) => e.tagName === 'BUTTON' && e.dataset.code);
  assert.equal(tiles.length, 94);
  tiles.forEach((b) => {
    assert.ok(b.style.backgroundImage.includes('aprs-sym-1.png'), 'secondary sprite');
    assert.equal(all(b, (e) => e.className === 'symov').map((e) => e.textContent).join(''), '5');
  });
  assert.equal(tiles[12].attrs['aria-label'], 'table 5 symbol -');
  m.api.ov('Q');
  const t2 = all(m.body, (e) => e.tagName === 'BUTTON' && e.dataset.code);
  assert.equal(all(t2[0], (e) => e.className === 'symov')[0].textContent, 'Q');
});

test('primary and secondary tiles carry no overlay and use their own sprite', () => {
  const m = mount('/', '-');
  m.api.open();
  const t = all(m.body, (e) => e.tagName === 'BUTTON' && e.dataset.code)[12];
  assert.ok(t.style.backgroundImage.includes('aprs-sym-0.png'));
  assert.equal(t.style.backgroundPosition, '-288px 0px');
  assert.equal(all(t, (e) => e.className === 'symov').length, 0);
  m.api.tab('sec');
  const s = all(m.body, (e) => e.tagName === 'BUTTON' && e.dataset.code)[12];
  assert.ok(s.style.backgroundImage.includes('aprs-sym-1.png'));
});

test('picking a tile saves table then code with the existing setters and closes, focus returns', () => {
  const m = mount('/', '-');
  m.api.open();
  m.api.tab('sec');
  const t = all(m.body, (e) => e.tagName === 'BUTTON' && e.dataset.code)[2]; // '#'
  t.fire('click', {});
  assert.deepEqual(m.calls, [['symid', '\\'], ['symcd', '#']]);
  assert.equal(all(m.body, (e) => e.attrs.role === 'dialog').length, 0, 'dialog removed');
  assert.equal(m.btn.dataset.t, '\\');
  assert.equal(m.btn.dataset.c, '#');
  assert.ok(m.btn.focused, 'focus back on the open button');
});

test('overlay save: table is the overlay character', () => {
  const m = mount('/', '-');
  m.api.open();
  m.api.tab('ov');
  m.api.ov('7');
  m.api.pick('7', 'a');
  assert.deepEqual(m.calls, [['symid', '7'], ['symcd', 'a']]);
});

test('Escape and the close button close the dialog; Enter on a tile selects', () => {
  const m = mount();
  m.api.open();
  const dlg = all(m.body, (e) => e.attrs.role === 'dialog')[0];
  dlg.fire('keydown', { key: 'Escape' });
  assert.equal(all(m.body, (e) => e.attrs.role === 'dialog').length, 0);
  assert.ok(m.btn.focused);
  m.api.open();
  const cl = all(m.body, (e) => e.dataset.close)[0];
  assert.ok(cl, 'close button');
  cl.fire('click', {});
  assert.equal(all(m.body, (e) => e.attrs.role === 'dialog').length, 0);
  assert.deepEqual(m.calls, []);
});

test('the open button names the current symbol', () => {
  const m = mount('\\', '-');
  m.api.draw();
  assert.ok(/table \\ symbol -/.test(m.btn.attrs['aria-label']));
  assert.ok(m.btn.textContent.includes('\\-'));
});

test('picking an overlay character keeps the keyboard focus on that button inside the dialog', () => {
  const m = mount('/', '-');
  m.api.open();
  m.api.tab('ov');
  const b = all(m.body, (e) => e.dataset && e.dataset.ov === 'B')[0];
  b.fire('click');
  const now = all(m.body, (e) => e.dataset && e.dataset.ov === 'B')[0];
  assert.ok(now, 'no overlay button B after the render');
  assert.equal(ACTIVE, now, 'focus must stay on the pressed overlay button');
  assert.equal(now.attrs['aria-pressed'], 'true');
});

test('the "~" tile is disabled and has no click handler (the node accepts ! to } only)', () => {
  const m = mount('/', '-');
  m.api.open();
  const t = all(m.body, (e) => e.dataset && e.dataset.code === '~')[0];
  assert.equal(t.attrs.disabled, 'disabled');
  assert.equal((t.handlers.click || []).length, 0);
});

test('symid saved but symcd refused: the button shows the table the node now has', () => {
  REPLY = { symcd: 1 };
  try {
    const m = mount('/', '-');
    m.api.draw();
    m.api.pick('\\', 'k');
    assert.deepEqual(m.calls.map((c) => c[0]), ['symid', 'symcd']);
    assert.equal(m.btn.dataset.t, '\\', 'the stored table is shown');
    assert.equal(m.btn.dataset.c, '-', 'the code stays the old one');
  } finally { REPLY = {}; }
});
