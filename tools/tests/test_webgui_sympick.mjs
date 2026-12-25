// SYMPICK: APRS symbol picker of the Position page (block SYMPICK-JS of src/web_functions/web/mc.js, names in mcsym.js).
// Operator 2026-12-13: about 8 KB of flash on every board. The sprite holds the 32 most-used symbols (SYMTOP, 8 tiles of
// 24 px per row); every symbol has a name; tabs Most used / Primary / Alternate / Overlay and a name search. The test lifts
// the block out of the source file and runs it with the real name table against a small stub DOM. No jsdom.
//
//   node --test tools/tests/test_webgui_sympick.mjs

import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { dirname, join } from 'node:path';

const WEB = join(dirname(fileURLToPath(import.meta.url)), '..', '..', 'src', 'web_functions', 'web');
const MC = readFileSync(join(WEB, 'mc.js'), 'utf8');
const NAMES = readFileSync(join(WEB, 'mcsym.js'), 'utf8');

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
  btn.dataset = { t, c, s: '/aprs-sym-top.png?v=aaaa' };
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
  const api = new Function('document', 'setvalue', `${NAMES}\n${block('SYMPICK')}
    return {idx: sympIdx, name: sympName, tile: sympTile, open: sympOpen, close: sympClose, pick: sympPick, draw: sympDraw, tab: sympTab, ov: sympOv, top: SYMTOP};`)(document, setvalue);
  return { api, btn, body, calls };
}


const btns = (root) => all(root, (x) => x.tagName === 'BUTTON');
const dlg = (body) => all(body, (x) => x.attrs.role === 'dialog')[0];
const tiles = (body) => all(body, (x) => x.tagName === 'BUTTON' && /\bsymt\b/.test(x.className));
const rows = (body) => all(body, (x) => x.tagName === 'BUTTON' && /\bsymrow\b/.test(x.className));
const search = (body) => all(body, (x) => x.tagName === 'INPUT')[0];

test('the sprite holds 32 pairs; tile position is 8 per row of 24 px', () => {
  const { api, btn } = mount();
  assert.equal(api.top.length, 64);
  assert.equal(api.idx('/', '#'), 0);
  assert.equal(api.idx('/', '-'), 1);
  const t = api.tile('/', '-');
  assert.equal(t.style.backgroundPosition, '-24px 0px');
  assert.equal(t.style.backgroundImage, 'url(/aprs-sym-top.png?v=aaaa)');
  const n = api.top.indexOf('/?') / 2;   // index 8: first tile of row 1
  assert.equal(api.tile('/', '?').style.backgroundPosition, `${-(n % 8) * 24}px ${-Math.floor(n / 8) * 24}px`);
  assert.equal(api.tile('/', '!'), null, 'a symbol outside the 32 has no tile');
  void btn;
});

test('names: / table from SYMN0, \\ table and overlays from SYMN1', () => {
  const { api } = mount();
  assert.equal(api.name('/', '#'), 'Digipeater');
  assert.equal(api.name('/', '-'), 'House');
  assert.equal(api.name('/', '!'), 'Police station');
  assert.ok(api.name('\\', '#').length > 0);
  assert.equal(api.name('G', '#'), api.name('\\', '#'), 'overlay G# names like \\#');
});

test('dialog: role, search box, four tabs, Most used shows the 32 tiles with names, both credit lines', () => {
  const { api, body } = mount('/', '-');
  api.open();
  const d = dlg(body);
  assert.ok(d && d.attrs['aria-modal'] === 'true');
  assert.equal(search(body).attrs['aria-label'], 'Search symbol by name');
  const tabs = all(body, (x) => /\bsymtab\b/.test(x.className));
  assert.deepEqual(tabs.map((x) => x.textContent), ['Most used', 'Primary (/)', 'Alternate (\\)', 'Overlay (0-9 A-Z)']);
  assert.equal(tabs[0].attrs['aria-pressed'], 'true');
  const t = tiles(body);
  assert.equal(t.length, 32);
  assert.match(t[0].attrs['aria-label'], /^Digipeater, table \/ symbol #$/);
  assert.equal(t[1].attrs['aria-current'], 'true', 'current /- marked');
  assert.match(d.textContent, /CC BY-SA 2\.0/);
  assert.match(d.textContent, /aprs-symbol-index.*CC BY-SA 4\.0/);
});

test('a current symbol outside the 32 opens its table as a named list, marked current, with a placeholder tile', () => {
  const { api, body } = mount('/', '!');
  api.open();
  const r = rows(body);
  assert.equal(r.length, 94);
  const cur = r.find((x) => x.attrs['aria-current'] === 'true');
  assert.equal(cur.dataset.code, '!');
  assert.match(cur.textContent, /Police station/);
  assert.ok(all(cur, (x) => /symnone/.test(x.className)).length === 1, 'placeholder instead of an image');
  const dig = r.find((x) => x.dataset.code === '#');
  assert.ok(all(dig, (x) => /\bsymtile\b/.test(x.className) && x.style.backgroundImage).length === 1, 'a top symbol shows its tile');
});

test('overlay: the current overlay opens the Overlay tab; rows carry the overlay character over the alternate tile', () => {
  const { api, body } = mount('G', '#');
  api.open();
  assert.ok(all(body, (x) => /\bsymovb\b/.test(x.className)).length === 36);
  const r = rows(body).find((x) => x.dataset.code === '#');
  assert.equal(r.dataset.tab, 'G');
  assert.ok(all(r, (x) => /\bsymov\b/.test(x.className) && x.textContent === 'G').length === 1);
});

test('search filters both tables by name; no match says so; clearing returns to the tabs', () => {
  const { api, body } = mount();
  api.open();
  const q = search(body);
  q.value = 'car';
  q.fire('input');
  const r = rows(body);
  assert.ok(r.length > 0);
  assert.ok(r.every((x) => /car/i.test(x.textContent)), 'only matches');
  assert.ok(r.some((x) => x.dataset.tab === '/') , 'primary hits');
  const q2 = search(body);
  q2.value = 'zzzz';
  q2.fire('input');
  assert.equal(rows(body).length, 0);
  assert.match(dlg(body).textContent, /No symbol name contains "zzzz"/);
  const q3 = search(body);
  q3.value = '';
  q3.fire('input');
  assert.equal(tiles(body).length, 32);
});

test('picking saves table then code, closes, focus returns, button shows tile and name', () => {
  const { api, btn, body, calls } = mount('/', '-');
  api.open();
  tiles(body)[0].fire('click');
  assert.deepEqual(calls, [['symid', '/'], ['symcd', '#']]);
  assert.equal(dlg(body), undefined);
  assert.equal(ACTIVE, btn);
  assert.match(btn.attrs['aria-label'], /^APRS symbol: Digipeater, table \/ symbol #\. Change symbol$/);
  assert.ok(all(btn, (x) => /\bsymname\b/.test(x.className) && x.textContent === 'Digipeater').length === 1);
});

test('a picked symbol outside the 32 shows no image on the button, only code and name', () => {
  const { api, btn, body } = mount('/', '-');
  api.open();
  api.tab('pri');
  rows(body).find((x) => x.dataset.code === '!').fire('click');
  assert.equal(all(btn, (x) => /\bsymtile\b/.test(x.className)).length, 0);
  assert.match(btn.textContent, /\/!Police station/);
});

test('Escape and Close close the dialog', () => {
  const { api, body } = mount();
  api.open();
  dlg(body).fire('keydown', { key: 'Escape' });
  assert.equal(dlg(body), undefined);
  api.open();
  btns(body).find((x) => x.dataset.close === '1').fire('click');
  assert.equal(dlg(body), undefined);
});

test('the "~" row is disabled (the node accepts ! to } only)', () => {
  const { api, body, calls } = mount('/', '!');
  api.open();
  const t = rows(body).find((x) => x.dataset.code === '~');
  assert.equal(t.attrs.disabled, 'disabled');
  t.fire('click');
  assert.deepEqual(calls, []);
});

test('picking an overlay character keeps the keyboard focus on that button', () => {
  const { api, body } = mount('G', '#');
  api.open();
  api.ov('M');
  assert.equal(ACTIVE && ACTIVE.dataset.ov, 'M');
});

test('symid saved but symcd refused: the button shows the table the node now has', () => {
  REPLY = { symcd: 1 };
  const { api, btn, body } = mount('/', '-');
  api.open();
  api.tab('sec');
  rows(body).find((x) => x.dataset.code === '#').fire('click');
  assert.equal(btn.dataset.t, '\\');
  assert.equal(btn.dataset.c, '-');
  REPLY = {};
});
