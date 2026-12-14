// docs/lora-reichweite-433mhz-x50.html is a computed page (tables, Rechenweg, zone table, SVG charts). Its inline
// <script> runs here against a hand-written stub DOM (no jsdom, no network) and the rendered numbers are checked against
// closed forms and against each other. Sections: G = values that must hold on every revision, R = regression cases.
// Every R case guards one behaviour of the page and fails when that behaviour is reverted; the stub models focus()
// (document.activeElement) and a querySelector that returns null on no match, like a browser.
//
//   node --test tools/tests/test_lora_reichweite_page.mjs

import { test } from 'node:test';
import assert from 'node:assert/strict';
import { readFileSync } from 'node:fs';
import { fileURLToPath } from 'node:url';
import { dirname, join } from 'node:path';
import vm from 'node:vm';

const HTML = readFileSync(join(dirname(fileURLToPath(import.meta.url)), '..', '..', 'docs', 'lora-reichweite-433mhz-x50.html'), 'utf8');
const SCRIPTS = [...HTML.matchAll(/<script>([\s\S]*?)<\/script>/g)];
assert.equal(SCRIPTS.length, 1, 'page must hold exactly one inline <script>');
const SCRIPT = SCRIPTS[0][1];
const BODY = HTML.replace(/<script[\s\S]*?<\/script>/g, '').replace(/<style[\s\S]*?<\/style>/g, '');

// ---------- text helpers ----------
const ENT = { nbsp: ' ', amp: '&', lt: '<', gt: '>', quot: '"', minus: '−' };
const decode = (s) => s.replace(/&(#x?[0-9a-f]+|[a-z]+);/gi, (m, e) => (e[0] === '#' ? String.fromCodePoint(e[1].toLowerCase() === 'x' ? parseInt(e.slice(2), 16) : +e.slice(1)) : ENT[e] ?? m));
const strip = (s) => decode(String(s).replace(/<br\s*\/?>/gi, ' ').replace(/<[^>]*>/g, '')).replace(/\s+/g, ' ').trim();
const attrsOf = (s) => Object.fromEntries([...s.matchAll(/([\w:-]+)(?:="([^"]*)")?/g)].map((m) => [m[1], m[2] ?? '']));
const camel = (k) => k.replace(/-(\w)/g, (_, c) => c.toUpperCase());
const parseNum = (s) => +s.replace('−', '-').replace(/\./g, '').replace(',', '.');
const nums = (s) => (s.match(/[−-]?\d[\d.]*(?:,\d+)?/g) || []).map(parseNum);
const decimals = (s) => { const m = s.match(/,(\d+)/); return m ? m[1].length : 0; };
const rowsOf = (html) => html.split('</tr>').map((r) => [...r.matchAll(/<t[dh][^>]*>([\s\S]*?)<\/t[dh]>/g)].map((m) => strip(m[1]))).filter((r) => r.length);

// ---------- stub DOM ----------
class El {
  constructor(page, tag, attrs = {}) {
    Object.assign(this, { page, tagName: tag.toUpperCase(), attrs: { ...attrs }, handlers: {}, parent: null, _html: '', _text: '', _kids: null, clientWidth: 700, clientHeight: 380, value: attrs.value ?? '', checked: false, className: attrs.class ?? '', hidden: false });
    this.id = attrs.id ?? '';
    this.dataset = Object.fromEntries(Object.entries(attrs).filter(([k]) => k.startsWith('data-')).map(([k, v]) => [camel(k.slice(5)), v]));
    this.style = { setProperty() {}, removeProperty() {}, getPropertyValue: () => '' };
    const cl = new Set(this.className.split(/\s+/).filter(Boolean));
    this.classList = { add: (...c) => c.forEach((x) => cl.add(x)), remove: (...c) => c.forEach((x) => cl.delete(x)), contains: (c) => cl.has(c), toggle: (c, on) => { const v = on ?? !cl.has(c); v ? cl.add(c) : cl.delete(c); return v; } };
    page.all.push(this);
  }
  get innerHTML() { return this._html; }
  set innerHTML(v) { this._html = String(v); this._text = strip(this._html); this._kids = null; }
  get textContent() { return this._text; }
  set textContent(v) { this._text = String(v); this._html = this._text.replace(/&/g, '&amp;').replace(/</g, '&lt;'); this._kids = null; }
  get children() {
    if (!this._kids) this._kids = [...this._html.matchAll(/<button\b([^>]*)>([\s\S]*?)<\/button>/g)].map((m) => { const c = new El(this.page, 'button', attrsOf(m[1])); c.parent = this; c._html = m[2]; c._text = strip(m[2]); return c; });
    return this._kids;
  }
  get firstElementChild() { return this.children[0] ?? null; }
  get parentNode() { return this.parentElement; }
  get parentElement() { return this.parent ?? (this.parent = new El(this.page, 'div')); }
  get nextElementSibling() { return null; }
  get previousElementSibling() { return null; }
  setAttribute(k, v) { this.attrs[k] = String(v); if (k.startsWith('data-')) this.dataset[camel(k.slice(5))] = String(v); }
  getAttribute(k) { return k in this.attrs ? this.attrs[k] : null; }
  removeAttribute(k) { delete this.attrs[k]; }
  hasAttribute(k) { return k in this.attrs; }
  toggleAttribute(k, on) { const v = on ?? !(k in this.attrs); if (v) this.attrs[k] = ''; else delete this.attrs[k]; return v; }
  addEventListener(t, f) { (this.handlers[t] = this.handlers[t] || []).push(f); }
  removeEventListener() {}
  dispatchEvent(ev) { this.page.fire(this, ev.type, ev); return true; }
  closest(sel) { for (let e = this; e; e = e.parent) if (sel.split(',').some((s) => s.trim().toLowerCase() === e.tagName.toLowerCase())) return e; return null; }
  matches(sel) { return this.closest(sel) === this; }
  contains(o) { for (let e = o; e; e = e.parent) if (e === this) return true; return false; }
  focus() { this.page.active = this; } blur() {} select() {} click() {} scrollIntoView() {} remove() {} replaceWith() {} replaceChildren() {} setCustomValidity() {}
  checkValidity() { return true; }
  getBoundingClientRect() { return { x: 0, y: 0, top: 0, left: 0, right: 700, bottom: 380, width: 700, height: 380 }; }
  getBBox() { return { x: 0, y: 0, width: 0, height: 0 }; }
  cloneNode() { return new El(this.page, this.tagName, this.attrs); }
  appendChild(c) { c.parent = this; return c; }
  append(...c) { c.forEach((x) => { if (x && typeof x === 'object') x.parent = this; }); }
  prepend(...c) { this.append(...c); }
  after(...c) { this.append(...c); }
  before(...c) { this.append(...c); }
  removeChild(c) { return c; }
  insertBefore(c) { c.parent = this; return c; }
  insertAdjacentElement(_w, c) { return c; }
  insertAdjacentHTML(w, h) { if (w === 'beforeend') this.innerHTML = this._html + h; else if (w === 'afterbegin') this.innerHTML = h + this._html; else this.page.extra.push(h); }
  querySelector(sel) { return this.page.query(sel)[0] ?? null; }
  querySelectorAll(sel) { return this.page.query(sel); }
}

function boot(timeoutMs = 5000, widths = {}) {
  const page = { all: [], ids: {}, extra: [], timers: [], tid: 0, observers: [], timeoutMs, active: null, widths };
  page.query = (sel) => sel.split(',').flatMap((s) => { s = s.trim(); if (s[0] === '#') return page.ids[s.slice(1)] ? [page.ids[s.slice(1)]] : []; if (s[0] === '.') return (page.cls[s.slice(1)] ??= classed(s.slice(1))); return /^(input|select|button)$/i.test(s) ? Object.values(page.ids).filter((e) => e.tagName === s.toUpperCase()) : []; });
  page.cls = {};
  const classed = (c) => [...BODY.matchAll(/<(\w+)\b([^>]*\bclass="([^"]*)"[^>]*)>/g)].filter((m) => m[3].split(/\s+/).includes(c)).map((m) => new El(page, m[1], attrsOf(m[2])));
  for (const m of BODY.matchAll(/<(\w+)\b([^>]*\bid="([^"]+)"[^>]*)>/g)) {
    const a = attrsOf(m[2]); const e = new El(page, m[1], a);
    if (m[1] === 'select') { const o = BODY.slice(m.index).match(/<option\b([^>]*)>/); e.value = o ? (attrsOf(o[1]).value ?? '') : ''; }
    if (widths[m[3]]) e.clientWidth = widths[m[3]];
    page.ids[m[3]] = e;
  }
  const runJob = (f, args) => { ctx.__job = [f, args]; vm.runInContext('__job[0](...__job[1])', ctx, { timeout: page.timeoutMs }); };
  page.flush = () => { for (let i = 0; i < 20 && page.timers.length; i++) page.timers.splice(0).forEach((t) => runJob(t.f, [])); };
  const later = (f) => { page.timers.push({ id: ++page.tid, f }); return page.tid; };
  const cancel = (id) => { page.timers = page.timers.filter((t) => t.id !== id); };
  page.resize = () => page.observers.forEach((cb) => runJob(cb, [[]])); // a layout change, timers left pending
  page.fire = (el, type, ev = {}) => {
    const e = { type, target: el, currentTarget: el, preventDefault() {}, stopPropagation() {}, ...ev };
    for (let n = el; n; n = n.parent) (n.handlers[type] || []).forEach((f) => runJob(f, [{ ...e, currentTarget: n }]));
    page.flush();
  };
  const mkDoc = () => ({ getElementById: (id) => page.ids[id] ?? null, querySelectorAll: (s) => page.query(s), querySelector: (s) => page.query(s)[0] ?? null, createElement: (t) => new El(page, t), createElementNS: (_n, t) => new El(page, t), createTextNode: (t) => ({ textContent: String(t) }), addEventListener() {}, removeEventListener() {}, body: new El(page, 'body'), documentElement: new El(page, 'html'), head: new El(page, 'head'), get activeElement() { return page.active; }, readyState: 'complete', fonts: { ready: Promise.resolve() } });
  const ctx = { document: mkDoc(), ResizeObserver: class { constructor(cb) { page.observers.push(cb); } observe() {} unobserve() {} disconnect() {} }, console: { log() {}, warn() {}, info() {}, error() {}, debug() {} }, setTimeout: later, clearTimeout: cancel, setInterval: () => 0, clearInterval() {}, requestAnimationFrame: later, cancelAnimationFrame: cancel, getComputedStyle: () => ({ getPropertyValue: () => '' }), matchMedia: () => ({ matches: false, addEventListener() {}, addListener() {} }), navigator: { language: 'de-DE' }, localStorage: { getItem: () => null, setItem() {}, removeItem() {} }, location: { hash: '', href: '' }, Event: class { constructor(t) { this.type = t; } }, CustomEvent: class { constructor(t) { this.type = t; } } };
  page.doc = ctx.document;
  ctx.window = ctx; ctx.globalThis = ctx; ctx.self = ctx; ctx.addEventListener = () => {};
  vm.createContext(ctx);
  vm.runInContext(SCRIPT, ctx, { timeout: 5000 });
  page.flush();
  page.set = (inputs) => { for (const [id, v] of Object.entries(inputs)) { assert.ok(page.ids[id], `no control #${id}`); page.ids[id].value = String(v); page.fire(page.ids[id], 'input'); page.fire(page.ids[id], 'change'); } };
  page.click = (container, which) => { const c = page.ids[container]; assert.ok(c, `no #${container}`); const b = typeof which === 'number' ? c.children[which] : c.children.find((x) => x.textContent.includes(which)); assert.ok(b, `no button ${which} in #${container}`); page.fire(b, 'click'); };
  page.state = () => { const t = (id) => page.ids[id].textContent; return { t, h: (id) => page.ids[id].innerHTML, attr: (id, k) => page.ids[id].getAttribute(k), rows: (id) => rowsOf(page.ids[id].innerHTML),
    err: (id) => page.ids[id].parentElement.getAttribute('data-err'), q: (sel) => page.query(sel),
    // displayed text only: textContent, the tag-stripped innerHTML, the validation text in data-err and aria-valuetext (never raw markup)
    shown: () => page.all.flatMap((e, i) => [e.textContent, strip(e.innerHTML), e.attrs['data-err'] ?? '', e.attrs['aria-valuetext'] ?? ''].map((x) => [e.id || `${e.tagName}#${i}`, x])),
    blobs: () => page.all.flatMap((e, i) => [[e.id || `${e.tagName}#${i}`, e.textContent], [e.id || `${e.tagName}#${i}`, e.innerHTML], ...Object.values(e.attrs).map((v) => [e.id, v])]).concat(page.extra.map((x) => ['extra', x])) }; };
  return page;
}

function render(inputs = {}, actions = [], widths = {}) {
  const p = boot(5000, widths); p.set(inputs);
  for (const [c, w] of actions) p.click(c, w);
  return p.state();
}
const N0IDX = 0, N10IDX = 2;
const rowBy = (rows, col, text) => rows.find((r) => (r[col] ?? '').includes(text));
const zoneRow = (st, p) => st.rows('tZ').slice(1).find((r) => r[0].startsWith(`${p} `));
const nums0 = (s) => (String(s).match(/[−-]?\d[\d.]*(?:,\d+)?/) || [''])[0];
const kms = (s) => [...s.matchAll(/(\d[\d.]*(?:,\d+)?) km/g)].map((m) => m[1]);

// ---------- G: must hold on every revision ----------
const EXP_A = [[166.4, 11501], [167.9, 13669], [161.4, 6468], [162.9, 7687], [156.4, 3637], [157.9, 4323]];
const EXP_B = [[166.4, 54.5], [167.9, 56.4], [161.4, 48.1], [162.9, 50], [156.4, 41.8], [157.9, 43.7]];
const tableVals = (st, id) => st.rows(id).slice(1).flatMap((r) => [r[1], r[2]]).map((c) => nums(c));

test('G1 defaults: header tiles, free-space and smooth-earth tables', () => {
  const st = render();
  assert.match(st.t('hd'), /^41,8–56,4$/);
  assert.match(st.t('k0'), /^−114(,0)? dBm$/); // the committed page prints "−114", newer revisions "−114,0"
  assert.equal(st.t('k1'), '36,4 dBm');
  assert.equal(st.t('k2'), '54,5 / 41,8 km');
  assert.equal(st.t('hz'), '26,1 km');
  // table cells run per scenario row: stabil, Abbruch; expected order below is row-major the same way
  assert.deepEqual(tableVals(st, 'tA'), EXP_A.map((x) => x), 'free space');
  assert.deepEqual(tableVals(st, 'tB'), EXP_B.map((x) => x), 'smooth earth');
});

test('G2 closed forms recomputed without page code', () => {
  const st = render();
  const lg = Math.log10;
  const n0 = 10 * lg(1.380649e-23 * 290 * 1000) + 10 * lg(250000) + 6;
  const fs1 = 20 * lg(4 * Math.PI * 1e9 / 299792458) + 20 * lg(433.175);
  const near = (shown, want, what) => assert.ok(Math.abs(parseNum(shown) - want) <= 0.5 * 10 ** -decimals(shown) + 1e-9, `${what}: shown ${shown}, expected ${want}`);
  near(st.t('k0').split(' ')[0], n0, 'N0 tile');
  near(st.t('hz').split(' ')[0], Math.sqrt(2 * 1.333 * 6371) * 2 * Math.sqrt(0.010), 'radio horizon');
  const want = [];
  for (let i = 0; i < 3; i++) for (const th of [-16, -17.5]) want.push(36.4 - (n0 + 5 * i) - th);
  const cells = [...st.rows('tA').slice(1), ...st.rows('tB').slice(1)];
  [st.rows('tA').slice(1), st.rows('tB').slice(1)].forEach((rows, t) => rows.forEach((r, i) => [1, 2].forEach((c, j) => {
    const L = want[i * 2 + j]; const [ls, ds] = r[c].split('·').map((x) => x.trim().split(' ')[0]);
    near(ls, L, `L_max ${t ? 'B' : 'A'}[${i}][${j}]`);
    if (!t) near(ds, 10 ** ((L - fs1) / 20), `free-space distance [${i}][${j}]`);
  })));
  assert.equal(cells.length, 6);
});

test('G3 smooth-earth distance is monotone in threshold and noise', () => {
  const rows = render().rows('tB').slice(1);
  const d = rows.map((r) => [nums(r[1])[1], nums(r[2])[1]]);
  d.forEach(([stab, abbr], i) => assert.ok(stab <= abbr, `stabil <= Abbruch in row ${i}`));
  for (let i = 1; i < 3; i++) { assert.ok(d[i][0] <= d[i - 1][0] && d[i][1] <= d[i - 1][1], `distance falls with noise (row ${i})`); assert.ok(nums(rows[i][0]).at(-1) >= nums(rows[i - 1][0]).at(-1) + 5 - 1e-9, `noise rises by 5 dB (row ${i})`); }
});

// ---------- R: regression cases ----------
test('R1 ground constant K (ITU-R P.526-15 eq. 11a, factor 0.36)', () => {
  const r = rowBy(render().rows('tR'), 1, 'Bodenparameter K');
  assert.ok(r, 'no Bodenparameter K row');
  assert.ok(r.at(-1).includes('9,35') && r.at(-1).includes('−3'), `K result is "${r.at(-1)}", expected 9,35·10^−3`);
});

test('R2 "Kontrolle in Zeile n" points at the NF-from-datasheet row', () => {
  const rows = render().rows('tR');
  const ref = rows.find((r) => /Zeile \d+/.test(r[2] ?? ''));
  assert.ok(ref, 'no row cross-references a Zeile');
  const target = rows.find((r) => r[0] === ref[2].match(/Zeile (\d+)/)[1]);
  assert.ok(target && target[1].includes('NF aus Datenblatt'), `Zeile ${ref[2].match(/Zeile (\d+)/)[1]} is "${target?.[1]}"`);
});

test('R3 no broken numbers or ASCII minus signs over a grid of inputs', () => {
  const D = {}, factors = { pt: [22, 27, 30, 33, 36], cap: [0, 1, 3, 6], lna: [0, 3, 6, 12], h: [2, 10, 10.5, 100], vs: ['', 0], ts: [-16, -20], zm: ['b', 'a'] };
  const states = [D, { ts: -40 }, { cap: -20 }, { vs: -40 }, { g: -9 }, { nf: -1 }, { h: 0.2 }];
  for (const [k, vals] of Object.entries(factors)) for (const v of vals) { states.push({ [k]: v }); if (k !== 'pt') for (const pt of [33, 36]) states.push({ pt, [k]: v }); }
  assert.ok(states.length >= 60);
  const bad = [];
  for (const s of states) {
    const st = render(s);
    for (const [id, txt] of st.blobs()) { const m = String(txt).match(/NaN|Infinity|undefined|\+-|\+−/); if (m) bad.push(`${JSON.stringify(s)} #${id}: ${m[0]}`); }
    const shown = st.shown(); assert.ok(shown.length > 50, 'too few displayed texts scanned');
    for (const [id, txt] of shown) { const m = txt.match(/(?<![\w#.])-\d/); if (m) bad.push(`${JSON.stringify(s)} #${id}: hyphen-minus in "${txt.slice(Math.max(0, m.index - 20), m.index + 12)}"`); }
  }
  assert.deepEqual([...new Set(bad)].slice(0, 8), [], `${bad.length} broken values`);
});

test('R4 LNA model: capped, and 33 dBm hears 42,1 km at N0+10 with LNA 3', () => {
  const st = render({ lna: 3 }, [['sel', N10IDX], ['psel', '33']]);
  assert.equal(zoneRow(st, 33)[1], '42,1 km');
  const hear = (l) => [30, 33].map((p) => zoneRow(render({ lna: l }), p)[1]);
  assert.deepEqual(hear(12), hear(6), 'LNA 12 equals LNA 6 at N0');
});

test('R5 Rechenweg block agrees with section 7; mismatching noise is flagged', () => {
  const st = render({ lna: 3 }, [['sel', N10IDX], ['psel', '33'], ['rwN', N10IDX], ['rwT', 'stabil']]);
  const z = zoneRow(st, 33), last = st.rows('tR').slice(-4).map((r) => r.at(-1)).join(' | ');
  for (const [col, name] of [[1, 'hear'], [2, 'decoded'], [3, 'interferes']]) assert.ok(kms(last).includes(kms(z[col])[0]), `${name} ${z[col]} missing in Rechenweg tail "${last}"`);
  const hr = rowBy(st.rows('tR'), 1, 'Hörreichweite');
  assert.ok(hr && hr[3].includes('NF′ = 3,0 dB'), `LNA row does not print the lowered noise figure: "${hr?.[3]}"`);
  const neg = rowBy(render({ cap: -3 }).rows('tR'), 1, 'Störschwelle');
  assert.ok(neg && neg[3].endsWith('− (−3,0)'), `negative capture operand: "${neg?.[3]}"`);
  const mism = render({ lna: 3 }, [['sel', N10IDX], ['rwN', N0IDX]]);
  assert.ok(mism.h('tR').includes('Abschnitt 7'), 'no note about Abschnitt 7 when noise selectors differ');
});

test('R6 input validation flags the field, names the clamped value, computes with it, and clears again', () => {
  // [input, bad value, valid value, clamped value in the message, Rechenweg label, Rechenweg result]
  for (const [id, bad, ok, clamp, label, res] of [['h', '0.2', '10', '0,5', 'Antennenhöhe', '0,5 m'], ['bw', '0', '250', '1', 'Bandbreite', '1 kHz'], ['nf', '-1', '6', '0', 'Rauschzahl NF', '0,0 dB'], ['ts', '-40', '-16', '−30', 'SNR-Schwelle stabil', '−30,0 dB'], ['f', '1', '433.175', '10', 'Frequenz f', '10,000 MHz']]) {
    const p = boot(); p.set({ [id]: bad }); const st = p.state();
    assert.equal(st.attr(id, 'aria-invalid'), 'true', `#${id}=${bad}`);
    assert.equal(st.err(id), `ungültig, gerechnet mit ${clamp}`, `data-err of #${id}=${bad}`);
    const row = rowBy(st.rows('tR'), 1, label);
    assert.ok(row, `no Rechenweg row "${label}"`);
    assert.equal(row.at(-1), res, `Rechenweg result of "${label}" after #${id}=${bad}`);
    p.set({ [id]: ok }); const fixed = p.state();
    assert.equal(fixed.attr(id, 'aria-invalid'), null, `aria-invalid stays after #${id}=${ok}`);
    assert.equal(fixed.err(id), null, `data-err stays after #${id}=${ok}`);
  }
  const p = boot(); p.set({ pt: '' });
  assert.equal(p.state().attr('pt', 'aria-invalid'), 'true', 'empty TX must be flagged');
  assert.equal(p.state().err('pt'), 'ungültig, gerechnet mit 22');
  p.set({ vs: '' });
  assert.equal(p.state().attr('vs', 'aria-invalid'), null, 'empty victim SNR is optional');
  assert.equal(p.state().err('vs'), null);
});

test('R7 absurd antenna height is flagged, computed with 10 000 m, and does not throw or stall', () => {
  const t0 = performance.now();
  let st = null, err = null;
  try { st = render({ h: '1e9' }); } catch (e) { err = e; }
  assert.equal(err, null, `render threw ${err}`);
  assert.ok(performance.now() - t0 < 2000, 'render took longer than 2 s');
  assert.equal(st.attr('h', 'aria-invalid'), 'true');
  assert.ok(st.t('cut').includes('Höhe 10.000 m'), `#cut is "${st.t('cut')}"`);
});

test('R8 swapped thresholds: header range spans min..max of table B', () => {
  const st = render({ ts: '-20' });
  const all = st.rows('tB').slice(1).flatMap((r) => [nums(r[1])[1], nums(r[2])[1]]);
  const [lo, hi] = st.t('hd').split('–').map(parseNum);
  assert.deepEqual([lo, hi], [Math.min(...all), Math.max(...all)], `header "${st.t('hd')}"`);
});

test('R9 signed deltas use one minus, a sign, and the right values', () => {
  const rows = render({ pt: '36' }).rows('tZ').slice(1);
  assert.ok(rows.length >= 3);
  for (const r of rows) for (const c of [r[4], r[6]]) assert.match(c.trim(), /^(–|[+−]?\d+ (%|Pp))$/, `delta cell "${c}" in row ${r[0]}`);
  for (const [pt, p, pct, pp] of [[36, 30, '−19 %', '−23 Pp'], [36, 33, '−10 %', '−12 Pp'], [33, 30, '−10 %', '−12 Pp']]) {
    const r = zoneRow(render({ pt }), p);
    assert.ok(r, `no ${p} dBm row at TX ${pt}`);
    assert.deepEqual([r[4], r[6]], [pct, pp], `TX ${pt}, ${p} dBm row`);
  }
  // Free space, 30 dB more power: the interference area grows by 10^(30/10) = 1000, i.e. +99 900 %.
  const big = zoneRow(render({ pt: 0, zm: 'a' }), 30);
  assert.ok(big, 'no 30 dBm row at TX 0');
  assert.equal(big[4], '+99.900 %', 'large delta needs the German thousands separator');
});


// ---------- R: one case per fix ----------
test('R10 datasheet NF row states the deviation from the input', () => {
  const row = (nf) => rowBy(render({ nf }).rows('tR'), 1, 'NF aus Datenblatt');
  const r10 = row(10), r6 = row(6);
  assert.ok(r10 && r6, 'no "NF aus Datenblatt" row');
  assert.ok(r10.at(-1).includes('6,0 dB') && r10.at(-1).includes('Eingabe +4,0 dB'), `NF 10 row result "${r10.at(-1)}"`);
  assert.ok(r6.at(-1).includes('= Eingabe') && !r6.at(-1).includes('Eingabe +'), `NF 6 row result "${r6.at(-1)}"`);
});

test('R11 probe row compares against L_max and says so when the solver misses', () => {
  const probe = (inputs, actions = []) => { const r = rowBy(render(inputs, actions).rows('tR'), 1, 'Probe Bisektion'); assert.ok(r, 'no "Probe Bisektion" row'); return r.at(-1); };
  const ok = probe({});
  assert.ok(ok.includes('= L') && !ok.includes('≠'), `defaults: "${ok}"`);
  const low = probe({ pt: 0, g: -5, bw: 1000, nf: 30, ts: 20 }, [['rwN', N10IDX]]); // L_max below the free-space loss at 10 m
  assert.ok(low.includes('nicht lösbar') && !low.includes('= L'), `unreachable low: "${low}"`);
  // The "≠" branch is not reachable within the input bounds (even 264 dB, the maximum, is still met before the 5000 km search
  // ceiling); the "nicht lösbar" state above is what shows the comparison is real: with the comparison forced true it prints "= L".
});

test('R12 Ring delta equals the difference of the printed rings', () => {
  for (const s of [{}, { pt: 36 }, { pt: 33 }, { cap: 0 }, { cap: 1 }, { vs: 0 }, { lna: 3 }, { pt: 27, zm: 'a' }]) {
    const rows = render(s).rows('tZ').slice(1); assert.ok(rows.length >= 3, JSON.stringify(s));
    const ring = rows.map((r) => nums(r[5])[0]);
    rows.slice(1).forEach((r, i) => assert.equal(nums(r[6])[0], ring[i + 1] - ring[0], `${JSON.stringify(s)} row ${r[0]}: Ring ${r[5]}, reference ${rows[0][5]}, delta ${r[6]}`));
  }
});

test('R13 one height formatter: 10,5 everywhere, never 10.5 or a rounded 11 m', () => {
  const st = render({ h: 10.5 }), rows = st.rows('tR');
  const hB = st.q('.hB'); assert.ok(hB.length >= 3, 'no .hB spans');
  hB.forEach((e) => assert.equal(e.textContent, '10,5'));
  const head = rows.find((r) => r.length === 1 && r[0].startsWith('Glatte Erde:'));
  assert.ok(head && head[0].includes('10,5 m'), `smooth-earth group heading "${head}"`);
  const cell = (label, col) => { const r = rowBy(rows, 1, label); assert.ok(r, `no row ${label}`); return r[col]; };
  assert.equal(cell('Antennenhöhe', 4), '10,5 m');
  assert.ok(cell('Radiohorizont', 3).includes('√(10,5/1000)'), cell('Radiohorizont', 3));
  assert.ok(cell('Normierte Höhe Y', 3).endsWith(' · 10,5'), cell('Normierte Höhe Y', 3));
  assert.ok(cell('Freiheit in Pfadmitte', 3).startsWith('10,5 −'), cell('Freiheit in Pfadmitte', 3));
  assert.ok(st.t('cut').includes('Höhe 10,5 m'), st.t('cut'));
  assert.ok(!st.h('tR').includes('10.5'), 'Rechenweg prints 10.5');
  assert.ok(!/(?<![\d,.])11 m\b/.test(st.t('tR')), 'Rechenweg prints a rounded 11 m');
});

test('R14 only the reference row of the zone table is marked (Ref.)', () => {
  const rows = render().rows('tZ').slice(1); assert.ok(rows.length >= 3);
  assert.ok(rows[0][0].includes('(Ref.)'), rows[0][0]);
  rows.slice(1).forEach((r) => assert.ok(!r[0].includes('(Ref.)'), r[0]));
});

test('R15 zone bars stay inside the track at a strong victim signal', () => {
  for (const s of [{ vs: 0 }, {}, { vs: 0, pt: 36 }]) {
    const seg = [...render(s).h('zbars').matchAll(/left:([\d.e+-]+)%?;width:([\d.e+-]+)%/g)].map((m) => [+m[1], +m[2]]);
    assert.ok(seg.length >= 9, `${JSON.stringify(s)}: ${seg.length} segments`);
    seg.forEach(([l, w]) => { assert.ok(w >= 0, `${JSON.stringify(s)}: negative width ${w}`); assert.ok(l + w <= 100 + 1e-9, `${JSON.stringify(s)}: left ${l} + width ${w} > 100`); });
  }
});

test('R16 chart warning appears when an intersection leaves the chart on either side', () => {
  assert.ok(!render().t('cut').startsWith('Achtung'), 'defaults must not warn');
  assert.ok(render().t('cut').startsWith('Schnittpunkte'), render().t('cut'));
  for (const [what, s] of [['L_max < 70 dB', { pt: 0, g: -5, bw: 1000, nf: 30, ts: 20 }], ['0,5 km distance floor', { pt: 0, g: -5, bw: 1000, nf: 30, ts: 0 }], ['L_max > 185 dB', { pt: 50, g: 20, bw: 1, nf: 0, ts: -30 }]])
    assert.ok(render(s).t('cut').startsWith('Achtung'), `${what}: "${render(s).t('cut')}"`);
});

test('R17 section 5 noise selector re-renders the Rechenweg', () => {
  assert.ok(render({}, [['sel', N10IDX]]).h('tR').includes('Abschnitt 7'));
  assert.ok(!render().h('tR').includes('Abschnitt 7'), 'no note expected when both selectors agree');
});

test('R18 ring chart: discs nested inside the chart, labels apart, font scaled for narrow screens', () => {
  const R = 460 / 2 - 14;
  for (const [what, inputs, acts] of [['defaults', {}, []], ['capture 0', { cap: 0 }, []], ['capture 1', { cap: 1 }, []], ['victim SNR 0', { vs: 0 }, []], ['TX 36', { pt: 36 }, []]])
    for (const cw of [700, 280]) {
      const svg = render(inputs, acts, { rg: cw }).h('rg'), at = `${what}, clientWidth ${cw}`;
      const radii = [...svg.matchAll(/ r="([\d.]+)" fill="#[0-9a-f]{6}" stroke="#000"\/>/g)].map((m) => +m[1]);
      const lab = [...svg.matchAll(/<text x="[\d.]+" y="([\d.]+)" text-anchor="middle" font-size="([\d.]+)"/g)].map((m) => [+m[1], +m[2]]);
      const ref = [...svg.matchAll(/ r="([\d.]+)" fill="none"[^>]*stroke-dasharray/g)].map((m) => +m[1]);
      assert.equal(radii.length, 3, `${at}: discs`); assert.equal(lab.length, 3, `${at}: labels`); assert.equal(ref.length, 1, `${at}: reference circle`);
      assert.ok(ref[0] <= R + 1e-9, `${at}: reference circle radius ${ref[0]} > ${R}`);
      radii.forEach((r, i) => { assert.ok(r <= R + 1e-9, `${at}: radius ${r} > ${R}`); if (i) assert.ok(r <= radii[i - 1], `${at}: radii ${radii} not descending`); });
      lab.forEach(([y, fs], i) => { assert.ok(fs >= 13 * 460 / cw - 0.05 && fs >= 13, `${at}: font ${fs}`); if (i) assert.ok(y - lab[i - 1][0] >= 1.25 * fs - 0.15, `${at}: label gap ${y - lab[i - 1][0]} < 1.25 x ${fs}`); });
    }
});

test('R19 Rechenweg stays complete on narrow screens (no rule hides the number column)', () => {
  const css = [...HTML.matchAll(/<style>([\s\S]*?)<\/style>/g)].map((m) => m[1]).join('\n');
  const rules = [...css.matchAll(/([^{}]*\.rw\s+td:first-child[^{}]*)\{([^{}]*)\}/g)];
  assert.ok(rules.length >= 1, 'no .rw td:first-child rule found');
  rules.forEach((m) => assert.ok(!/display\s*:\s*none/.test(m[2]), `rule hides the column: ${m[0]}`));
});

test('R20 keyboard focus lands on the rebuilt Rechenweg button', () => {
  for (const [id, idx] of [['rwN', N10IDX], ['rwT', 1]]) {
    const p = boot(), before = p.ids[id].children[idx]; assert.ok(before, `no button ${idx} in #${id}`);
    p.click(id, idx);
    const cur = p.ids[id].children[idx];
    assert.notEqual(cur, before, 'the group must have been rebuilt');
    assert.equal(p.doc.activeElement, cur, `focus is not on the current #${id} button`);
    assert.equal(cur.getAttribute('aria-pressed'), 'true');
  }
});

test('R21 exponent formatter survives zero and renormalises a rounded mantissa', () => {
  const grab = (re, what) => { const m = SCRIPT.match(re); assert.ok(m, `cannot find ${what} in the page script`); return m[0]; };
  assert.ok(/\blg=Math\.log10\b/.test(SCRIPT), 'lg is no longer Math.log10');
  const ex = vm.runInNewContext(`const lg=Math.log10;${grab(/^const n=.*;$/m, 'n')}\n${grab(/^const ex=.*;$/m, 'ex')}\nex`);
  assert.ok(!ex(0).includes('NaN'), `ex(0) = ${ex(0)}`);
  assert.equal(ex(9.999e-5), '1,00·10<sup>−4</sup>');
  assert.equal(ex(6.231e-4), '6,23·10<sup>−4</sup>');
});

// ---------- R: markup and announcements ----------
test('R22 every data row of the seven result tables starts with a row header', () => {
  const p = boot();
  for (const id of ['tH', 'tM', 'tA', 'tB', 'tF', 'tZ']) {
    const rows = p.ids[id].innerHTML.split('</tr>').filter((r) => r.includes('<tr')).map((r) => r.slice(r.indexOf('<tr')).replace(/^<tr[^>]*>/, ''));
    assert.ok(rows.length >= 4, `#${id}: ${rows.length} rows`);
    assert.ok(rows[0].startsWith('<th>'), `#${id}: first row is the column header row`);
    rows.slice(1).forEach((r) => assert.ok(r.startsWith('<th scope="row">'), `#${id}: data row starts with "${r.slice(0, 40)}"`));
  }
  // Rechenweg: the number stays in column 0 (R2), the quantity cell right after it is the row header; group and note rows have one cell
  const rw = p.ids.tR.innerHTML.split('</tr>').filter((r) => r.includes('<tr')).map((r) => r.slice(r.indexOf('<tr')).replace(/^<tr[^>]*>/, ''));
  const data = rw.filter((r) => !r.startsWith('<th>') && !r.startsWith('<td colspan'));
  assert.ok(data.length >= 40, `${data.length} Rechenweg data rows`);
  data.forEach((r) => assert.ok(/^<td>\d+<\/td><th scope="row">/.test(r), `Rechenweg row starts with "${r.slice(0, 50)}"`));
});

test('R23 the seven result tables have an accessible name', () => {
  for (const id of ['tR', 'tH', 'tM', 'tA', 'tB', 'tF', 'tZ']) {
    const m = BODY.match(new RegExp(`<table\\b[^>]*\\bid="${id}"[^>]*>`));
    assert.ok(m, `no table #${id}`);
    assert.ok((attrsOf(m[0].slice(6, -1))['aria-label'] ?? '').length > 3, `#${id} has no aria-label`);
  }
});

test('R24 the distance slider announces its value with the unit', () => {
  const p = boot(), s = p.ids.fd;
  assert.ok(s, 'no slider #fd');
  assert.equal(s.getAttribute('aria-valuetext'), '20 km', 'value text at load');
  for (const d of [1, 35, 80]) { p.set({ fd: d }); assert.equal(s.getAttribute('aria-valuetext'), `${d} km`, `value text at ${d} km`); }
});

test('R25 one status line names the result after an input change, debounced, and stays silent at load', () => {
  const live = [...BODY.matchAll(/<(\w+)\b[^>]*\brole="status"[^>]*>/g)];
  assert.equal(live.length, 1, 'exactly one role="status" element');
  const p = boot(), el = p.ids.live;
  assert.ok(el && el.getAttribute('role') === 'status', 'the status element is #live');
  assert.equal(el.textContent, '', 'status line is empty at load');
  assert.ok(!BODY.match(/aria-live=/), 'no aria-live container (they re-render on every input and resize)');
  // run the input handlers without flushing the timers: the announcement must wait for the debounce
  p.ids.pt.value = '30';
  p.ids.pt.handlers.input.forEach((f) => f({ type: 'input', target: p.ids.pt }));
  assert.equal(el.textContent, '', 'announced before the debounce fired');
  assert.equal(p.timers.length, 1, 'no debounce timer queued');
  p.ids.pt.value = '27';
  p.ids.pt.handlers.input.forEach((f) => f({ type: 'input', target: p.ids.pt }));
  assert.equal(p.timers.length, 1, 'a second keystroke must replace the pending announcement, not add one');
  p.flush();
  assert.match(el.textContent, /^Reichweite über glatter Erde: \d+,\d–\d+,\d km$/, `status text "${el.textContent}"`);
  assert.equal(el.textContent, `Reichweite über glatter Erde: ${p.ids.hd.textContent} km`, 'status names the headline result');
  // resizing and section 8 inputs must not touch it
  assert.ok(p.observers.length >= 1, 'the page registers no ResizeObserver');
  el.textContent = ''; p.resize();
  assert.equal(p.timers.length, 0, 'a resize queued an announcement'); assert.equal(el.textContent, '', 'a resize wrote the status line');
  p.set({ cap: 3 }); assert.equal(el.textContent, '', 'a section 8 input wrote the status line');
});

test('R26 every element id and live span the script writes to exists exactly once', () => {
  const ids = 'bw cap ch cut dc f fc fd fdv fpct ftxt fz60 g h hc1 hc3 hd hfs hse hz hz60 k0 k1 k2 k3 k3b kf live lna nf pf psel pt rechenweg rg rgc rwN rwT sel ta tA tB tF tH tM tR ts tZ vs zbars zm'.split(' ');
  const all = [...HTML.replace(/<script[\s\S]*?<\/script>/g, '').matchAll(/<\w+\b[^>]*?[\s]id="([^"]+)"/g)].map((m) => m[1]);
  ids.forEach((id) => assert.equal(all.filter((x) => x === id).length, 1, `#${id} must exist exactly once`));
  assert.deepEqual([...new Set(all)].filter((x) => !ids.includes(x)), [], 'an id this test does not know about');
  assert.equal(all.length, ids.length, 'duplicate ids');
  const cls = (c) => [...BODY.matchAll(/<\w+\b[^>]*\bclass="([^"]*)"/g)].filter((m) => m[1].split(/\s+/).includes(c)).length;
  assert.ok(cls('hB') >= 5, `${cls('hB')} .hB spans`);
  assert.ok(cls('vst') >= 1, 'no .vst span');
  const refs = [...BODY.matchAll(/\baria-(?:describedby|labelledby)="([^"]+)"/g)].flatMap((m) => m[1].split(/\s+/));
  assert.ok(refs.length >= 3, `${refs.length} aria references`);
  refs.forEach((id) => assert.ok(all.includes(id), `aria reference to a missing id "${id}"`));
});

// ---------- R: header summary, wording, MeshCore reference ----------
const km1 = (c) => parseNum(kms(c)[0]);

test('R27 header table: four fixed antenna heights, loss stages, free space; independent of the height input', () => {
  const st = render(), rows = st.rows('tH');
  assert.equal(rows.length, 6, 'header row, four heights, free space');
  assert.equal(rows[0].length, 7, 'height, four loss stages, horizon, 60 % limit');
  const HS = [1.8, 10, 100, 300];
  HS.forEach((h, i) => {
    const r = rows[i + 1], own = render({ h }), low = render({ h, pt: 2 }); // 20 dB less power = 20 dB loss
    assert.ok(r[0].startsWith(`${String(h).replace('.', ',')} m `), `row ${i} is labelled "${r[0]}"`);
    assert.ok(Math.abs(km1(r[5]) - 2 * Math.sqrt(2 * 1.333 * 6371 * h / 1000)) <= 0.05 + 1e-9, `radio horizon at ${h} m: shown ${r[5]}`);
    // the same numbers the page shows when that height (and that loss) is typed into the inputs
    assert.equal(kms(r[1])[0], kms(own.rows('tB')[1][1])[0], `no loss at ${h} m`);
    assert.equal(kms(r[2])[0], kms(own.rows('tB')[3][1])[0], `10 dB loss at ${h} m`);
    assert.equal(kms(r[3])[0], kms(low.rows('tB')[1][1])[0], `20 dB loss at ${h} m`);
    assert.equal(kms(r[4])[0], kms(low.rows('tB')[3][1])[0], `30 dB loss at ${h} m`);
    assert.equal(r[5], own.t('hz'), `horizon at ${h} m`);
    assert.equal(r[6], own.t('fz60'), `60 % limit at ${h} m`);
    assert.deepEqual(own.rows('tH'), rows, `the header table must not follow the height input (${h} m)`);
    for (let c = 2; c <= 4; c++) assert.ok(km1(r[c]) < km1(r[c - 1]), `more loss must shorten the range at ${h} m`);
  });
  for (const c of [1, 2, 3, 4, 5]) for (let i = 2; i <= 4; i++) assert.ok(km1(rows[i][c]) > km1(rows[i - 1][c]), `column ${c} must grow with the height`);
  assert.equal(rows[1][6], '< 0,1 km', 'the 60 % search starts at 0,1 km and must say so at 1,8 m');
  assert.equal(st.t('fz60'), '1,6 km');
  const fs = rows[5];
  assert.equal(kms(fs[1])[0], kms(st.rows('tA')[1][1])[0], 'free-space row, no loss');
  assert.equal(kms(fs[2])[0], kms(st.rows('tA')[3][1])[0], 'free-space row, 10 dB');
  assert.ok(Math.abs(km1(fs[3]) - km1(fs[1]) / 10) <= 0.6 && Math.abs(km1(fs[4]) - km1(fs[2]) / 10) <= 0.06, '20 dB in free space is a factor of ten');
  for (const c of [1, 2]) assert.ok(km1(fs[c]) > 20 * km1(rows[4][c]), 'free space must dwarf every smooth-earth row');
  // lead statement: free space, smooth earth at the input height, 10 and 30 dB loss
  assert.deepEqual(['hfs', 'hse', 'hc1', 'hc3'].map((id) => st.t(id)), ['11.501', '54,5', '41,8', '21']);
  const at = render({ h: 100 });
  assert.deepEqual(['hse', 'hc1', 'hc3'].map((id) => at.t(id)), [1, 2, 4].map((c) => kms(rows[3][c])[0]), 'the lead follows the height input');
});

test('R28 no arbitrary case labels, no station names, no internal documents', () => {
  const p = boot(); p.set({ zm: 'a', lna: 3 }); p.click('sel', N10IDX);
  const texts = [HTML, ...p.state().shown().map(([, x]) => x)];
  for (const bad of [/\bFall [AB]\b/, /\b[A-Z]{1,2}\d[A-Z]{1,3}(?:-\d{1,2})?\b/, /docs\/[\w-]+\.md/, /d<sub>[AB]<\/sub>/, /\bQ\d\b/, /Messreihe [A-Z]\d/]) texts.forEach((t) => assert.ok(!bad.test(t), `${bad} in "${(t.match(new RegExp(`.{0,40}${bad.source}.{0,20}`)) || [''])[0]}"`));
});

test('R29 the page builds up: plain lead, sections 1 to 11 in order, each abbreviation introduced at first use', () => {
  const st = render();
  // the lead as the reader sees it: static header text plus what the script writes into it
  const head = [strip(HTML.slice(HTML.indexOf('<header'), HTML.indexOf('</header>'))), ...st.rows('tH').flat(), ...['k0', 'k1', 'k2', 'k3', 'hz', 'hz60'].map((id) => st.t(id))].join(' ');
  for (const abbr of ['SNR', 'NF', 'N0', 'N₀', 'F1', 'P.526', 'kTB', 'kB', 'Lmax', 'EIRP', 'ERP', 'CAD', 'LNA', ' PA', 'Radiohorizont', 'Störpegel']) assert.ok(!head.includes(abbr), `the lead uses "${abbr}" before it is introduced`);
  const h2 = [...BODY.matchAll(/<h2>([\s\S]*?)<\/h2>/g)].map((m) => strip(m[1]));
  assert.deepEqual(h2.map((t) => parseInt(t, 10)), [1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11], 'section numbers');
  const at = (re) => { const i = h2.findIndex((t) => re.test(t)); assert.ok(i >= 0, `no section ${re}`); return i; };
  assert.ok(at(/Rechenweg/) > at(/Fresnelzone/) && at(/Rechenweg/) > at(/Asymmetrische/), 'Rechenweg must follow Fresnelzone and the high-power section');
  assert.ok(at(/Freiraum/) < at(/glatter Erde/), 'free space before smooth earth');
  assert.ok(at(/MeshCore/) > at(/Rechenweg/) && at(/MeshCore/) < at(/Formeln und Quellen/), 'the MeshCore reference sits at the end, before the sources');
  // first use of each abbreviation in the static text comes with its long form
  const text = strip(BODY);
  for (const [abbr, long] of [['SNR', 'Signal-Rausch-Abstand (SNR)'], ['SF11', 'Spreizfaktor 11 (SF11)'], ['CAD', '(CAD, Channel Activity Detection)'], ['LNA', 'Vorverstärker (LNA)'], ['F1', 'Fresnelzone, kurz F1'], ['P.526', 'ITU-R P.526, kurz P.526'], ['PA', 'Endstufe (PA)'], ['Hidden Terminal', 'verdeckte Stationen (Hidden Terminal)'], ['ERP', 'Strahlungsleistung (ERP)'], ['Pp', 'Prozentpunkten (Pp)'], ['Troposcatter', 'Troposphäre (Troposcatter)']]) {
    const first = text.search(new RegExp(`(?<![A-Za-z-])${abbr.replace('.', '\\.')}(?![A-Za-z0-9])`)), intro = text.indexOf(long);
    assert.ok(intro >= 0, `"${long}" is missing`);
    assert.ok(first >= intro && first <= intro + long.length, `"${abbr}" is used at ${first} before its introduction at ${intro}: "${text.slice(Math.max(0, first - 40), first + 20)}"`);
  }
});

test('R30 MeshCore reference: closed forms at 869,618 MHz and 62,5 kHz, same station, same solver as the main tables', () => {
  const st = render(), rows = st.rows('tM'), by = (q) => { const r = rows.find((x) => x[0].startsWith(q)); assert.ok(r, `no row "${q}"`); return r.slice(1); };
  assert.deepEqual(rows[0], ['Größe', 'MeshCom 433 MHz, SF11', 'MeshCore 868 MHz, SF8', 'MeshCore 868 MHz, SF7']);
  assert.deepEqual(by('Frequenz'), ['433,175 MHz', '869,618 MHz', '869,618 MHz']);
  // data rate = SF · BW / 2^SF · code rate
  assert.deepEqual(by('Datenrate'), [11 * 250000 / 2048 * 4 / 6, 8 * 62500 / 256 * 4 / 8, 7 * 62500 / 128 * 4 / 5].map((x) => `${Math.round(x).toLocaleString('de-DE')} bit/s`));
  const kT = 10 * Math.log10(1.380649e-23 * 290 * 1000), n0 = (bw) => kT + 10 * Math.log10(bw) + 6, lim = [-17.5, -10, -7.5], bws = [250e3, 62.5e3, 62.5e3], fs = [433.175, 869.618, 869.618];
  const L = lim.map((l, i) => 22 + 2 * 7.2 - n0(bws[i]) - (l + 1.5));
  const close = (shown, want, tol, what) => assert.ok(Math.abs(parseNum(nums0(shown)) - want) <= tol, `${what}: shown ${shown}, expected ${want}`);
  by('Rauschboden').forEach((c, i) => close(c, n0(bws[i]), 0.051, 'noise floor'));
  by('SNR-Schwelle stabil').forEach((c, i) => close(c, lim[i] + 1.5, 1e-9, 'stable threshold = demodulation limit + the MeshCom reserve'));
  by('Zulässige Pfaddämpfung').forEach((c, i) => close(c, L[i], 0.051, 'allowed path loss'));
  const fspl = (f, d) => 20 * Math.log10(4 * Math.PI * 1e9 / 299792458) + 20 * Math.log10(f) + 20 * Math.log10(d);
  by('Freiraumdämpfung bei 10 km').forEach((c, i) => close(c, fspl(fs[i], 10), 0.051, 'free-space loss at 10 km'));
  by('Radius der ersten Fresnelzone').forEach((c, i) => close(c, 0.5 * Math.sqrt(299.792458 / fs[i] * 20000), 0.051, 'F1 radius at 20 km'));
  by('Reichweite im Freiraum').forEach((c, i) => { const want = 10 ** ((L[i] - fspl(fs[i], 1)) / 20); assert.ok(Math.abs(km1(c) / want - 1) < 0.006, `free-space range: shown ${c}, expected ${want}`); });
  close(render({ ts: -15 }).rows('tM').find((x) => x[0].startsWith('SNR-Schwelle'))[2], -7.5, 1e-9, 'the reserve follows the thresholds');
  // smooth earth: the MeshCom column is the header table, the MeshCore columns equal the page fed with those parameters
  const tH = st.rows('tH');
  [1.8, 10, 100, 300].forEach((h, k) => {
    const r = by(`Reichweite über glatter Erde, ${String(h).replace('.', ',')} m`);
    assert.equal(kms(r[0])[0], kms(tH[k + 1][1])[0], `MeshCom column at ${h} m`);
    [[1, -8.5, -10], [2, -6, -7.5]].forEach(([col, ts, ta]) => assert.equal(kms(r[col])[0], kms(render({ f: 869.618, bw: 62.5, ts, ta, h }).rows('tB')[1][1])[0], `MeshCore column ${col} at ${h} m`));
    assert.ok(km1(r[0]) > km1(r[1]) && km1(r[1]) > km1(r[2]), `at ${h} m: MeshCom > SF8 > SF7`);
  });
  // the reference follows the station inputs and leaves the main tables alone
  const hi = render({ pt: 30 });
  assert.equal(by.call(null, 'Frequenz')[1], '869,618 MHz');
  assert.ok(km1(hi.rows('tM').find((x) => x[0].startsWith('Reichweite über glatter Erde, 10 m'))[2]) > km1(by('Reichweite über glatter Erde, 10 m')[1]), 'more power must reach farther in the MeshCore column');
  assert.deepEqual(tableVals(st, 'tB'), EXP_B.map((x) => x), 'the main smooth-earth table must not be touched by the reference');
});
