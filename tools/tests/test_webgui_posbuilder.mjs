// POSFRAME-BUILDER w3: byte budget of the position frame builder (block POSB-JS of src/web_functions/web/mc.js).
// The page counts comment, name and tags the way the node does (posBudgetCheck(): text + /B /A /N at their longest
// + the groups tag + every selected value at its longest, strict > 100), so a frame it calls "fits" is never refused
// by the node and a refusal is shown before the save. The test lifts the TELE-JS and POSB-JS blocks out of the source
// file (not the generated blob: it is rebuilt at the wave gate) and runs them against a small stub DOM. No jsdom.
//
//   node --test tools/tests/test_webgui_posbuilder.mjs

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

// the chips of the pool: kw -> {now, max, src, off}; the longest tags as the table of src/pos_values.h has them
const CHIPS = {
  press: { now: '/P=1005.1', max: '/P=1100.0' },
  hum: { now: '/H=42.5', max: '/H=100.0' },
  temp: { now: '/T=21.3', max: '/T=-55.0' },
  onewire: { now: '/O=18.2', max: '/O=-55.0' },
  baroalt: { now: '/F=481', max: '/F=-500' },
  qnh: { now: '/Q=1013.2', max: '/Q=1100.0' },
  gasres: { now: '/G=12.3', max: '/G=9999.9' },
  co2: { now: '/C=420', max: '/C=8192' },
  vbus: { now: '/U=12.40', max: '/U=36.00' },
  vcurrent: { now: '/I=1.5', max: '/I=-3200.0' },
};

function el(extra) {
  return Object.assign({
    dataset: {}, value: '', defaultValue: '', textContent: '', innerHTML: '', title: '', draggable: false,
    classList: { toggle() {}, add() {}, remove() {}, contains() { return false; } },
    setAttribute() {}, addEventListener() {},
  }, extra);
}

// d: the data-* of #poscard; comment/name: the values of the two fields; S: the selected keywords; tel: telemetry rows
function mount({ d = {}, comment = ['', ''], name = ['', ''], S = [], tel = false, sw = 0, noReading = [] } = {}) {
  const dataset = Object.assign({ inuse: '1', budget: '100', pos: '4807.12N/01128.34E-', b: '/B=080', a: '/A=001578', n: '/N3', grc: '0', r: '' }, d);
  const els = {
    poscard: el({ dataset }), posrows: el(), posptime: el({ value: '1800' }), posprev: el(), possave: el(), posstat: el(), posclassic: el(),
    pfcomment: el({ value: comment[0], defaultValue: comment[1] }), pfname: el({ value: name[0], defaultValue: name[1] }),
    pfpre: el({ textContent: 'SERVER FRAME' }), pfcap: el({ textContent: 'Preview: the frame the next beacon carries' }), pfbytes: el({ textContent: 'payload 40 bytes' }),
    pfair: el(), pfcard: el({ dataset: { sf: '11', bw: '250000', cr: '6', pre: '8', ovh: '26', plen: '40', int: '1800', hops: '0' } }),
  };
  const chips = Object.entries(CHIPS).map(([kw, c]) => el({ dataset: { kw, unit: '', now: noReading.includes(kw) ? '' : c.now, max: c.max, src: kw } }));
  const document = {
    getElementById: (id) => els[id] || null,
    querySelector: (sel) => chips.find((c) => sel.includes(`data-kw="${c.dataset.kw}"`)) || null,
    querySelectorAll: (sel) => (sel.includes('.telchip') ? chips : []),
    createElement: () => el(),
    addEventListener() {},
    dispatchEvent() {},
  };
  const api = new Function('document', `${block('TELE')}\n${block('POSB')}\n${block('POSFRAME')}
    return {R: posbR, over: function(){return posOver;}, S: function(a){posS=a.slice();posSw=${sw};},
            D: function(v){posDirty=v;}, W: function(v){posWhy=v;}, A: function(k){posbAdd(k);}, T: function(a){telS=a;}, M: typeof posbModel=='function'?posbModel:null, dirty: function(){return posDirty;}};`)(document);
  api.S(S);
  api.T(tel ? [{ k: 'temp', l: 'T', u: 'C' }, null, null, null, null] : []);
  api.R();
  const total = () => {
    const m = /class="pfb">(\d+)\/(\d+)<\/span>/.exec(els.posrows.innerHTML);
    assert.ok(m, 'no total row in #posrows');
    return { max: +m[1], budget: +m[2] };
  };
  return { api, els, total, stat: () => els.posstat.textContent };
}

const T25 = 'A'.repeat(25);

test('105 of 100 is refused, 100 fits, 101 is over by one', () => {
  // unedited fields: the node's own numbers (data-atxt, data-name)
  const over = mount({ comment: [T25, T25], name: ['Max', 'Max'], S: ['press', 'qnh', 'gasres', 'hum', 'temp'], d: { atxt: '25', name: '4' } });
  // 25 + 4 + 19 + 9 + 9 + 9 + 8 + 8 + 4 (the /V= key of gasres) = 95
  assert.deepEqual(over.total(), { max: 95, budget: 100 });
  assert.equal(over.api.over(), -5);
  const o105 = mount({ comment: [T25, ''], name: ['N'.repeat(25), ''], S: ['press', 'qnh', 'hum', 'temp', 'onewire'] });
  // 25 + 26 + 19 + 9 + 9 + 8 + 8 + 8 = 112
  assert.equal(o105.total().max, 112);
  assert.equal(o105.api.over(), 12);
  assert.match(o105.stat(), /Over budget by 12 bytes/);
  const o105b = mount({ comment: [T25, ''], name: ['N'.repeat(25), ''], S: ['press', 'qnh', 'gasres', 'hum'] });
  // 25 + 26 + 19 + 9 + 9 + 9 + 8 + 4 (key) = 109
  assert.equal(o105b.total().max, 109);
  assert.equal(o105b.api.over(), 9);
});

test('93 of 100 fits and the save stays enabled', () => {
  const m = mount({ comment: [T25, T25], S: ['press', 'qnh', 'baroalt', 'hum', 'temp', 'onewire'], d: { atxt: '25', name: '0' } });
  // 25 + 0 + 19 + 9 + 9 + 7 + 8 + 8 + 8 = 93
  assert.deepEqual(m.total(), { max: 93, budget: 100 });
  assert.equal(m.api.over(), -7);
  assert.equal(m.stat(), '');
});

test('classic frame with telemetry on: the values still count and keep their buttons', () => {
  const m = mount({ d: { inuse: '0' }, comment: ['', ''], S: ['press', 'hum'], tel: true });
  // 0 + 19 + 9 + 8 = 36 (sent as soon as this frame is saved)
  assert.equal(m.total().max, 36);
  const rows = m.els.posrows.innerHTML;
  assert.match(rows, /not sent now: telemetry is on \(sent once you save this frame\)/);
  for (const k of ['press', 'hum']) {
    assert.ok(rows.includes(`aria-label="Remove ${k} from the frame"`), `${k} can be removed`);
  }
  assert.ok(rows.includes('aria-label="Move press down"') && rows.includes('aria-label="Move hum up"'));
});

test('no position: the groups tag is still counted', () => {
  const m = mount({ d: { pos: '', b: '', a: '', n: '', grc: '12' }, S: ['press'] });
  // 0 + 19 + 12 (/R=232;2321;) + 9 = 40
  assert.equal(m.total().max, 40);
  assert.ok(m.els.posrows.innerHTML.includes('>12 B<'), 'the groups row shows its bytes');
});

test('saved comment and name count with the node numbers until the fields are edited', () => {
  // the node counted 12 B of comment and 7 B of name (with the #); the fields hold other text of the same saved value
  const saved = mount({ d: { atxt: '12', name: '7' }, comment: ['saved text ', 'saved text '], name: ['Ann', 'Ann'], S: [] });
  assert.equal(saved.total().max, 12 + 7 + 19);
  const edited = mount({ d: { atxt: '12', name: '7' }, comment: ['abc', 'saved text '], name: ['Ann', 'Ann'], S: [] });
  assert.equal(edited.total().max, 3 + 7 + 19);   // the name is untouched: the node's 7 B
});

test('live fields: bytes not characters, comment capped at 25, "none" is nothing', () => {
  const pl = mount({ comment: ['ą'.repeat(5), ''], S: [] });
  assert.equal(pl.total().max, 10 + 19);
  const long = mount({ comment: ['x'.repeat(40), ''], S: [] });
  assert.equal(long.total().max, 25 + 19);
  const none = mount({ comment: ['none', ''], name: ['none', ''], S: [] });
  assert.equal(none.total().max, 19);
});

test('the pure model agrees with the page and reports the first value over the budget', () => {
  const m = mount({ S: [] });
  assert.ok(m.api.M, 'posbModel() is the pure part of posbR()');
  const chip = (k) => CHIPS[k] || null;
  const r = m.api.M({ inuse: '1', budget: '100', b: '/B=080', a: '/A=001578', n: '/N3', grc: '0' }, ['press', 'qnh', 'gasres', 'hum', 'temp'], chip, 25, 26, false, 0);
  // 25 + 26 + 19 + 9 + 9 = 88, gasres 9 + its 4 B key = 101 at 'gasres' (index 2)
  assert.equal(r.max > 100, true);
  assert.equal(r.first, 2);
  assert.equal(r.over, r.max - 100);
});

test('POS-VKEY-01: the /V= key of the APRS-IS layout is counted once, at the first U/I/G/C value', () => {
  const chip = (k) => CHIPS[k] || null;
  const d = { inuse: '1', budget: '100', b: '/B=080', a: '/A=001578', n: '/N3', grc: '0' };
  const base = (S, cm = 0) => m0.api.M(d, S, chip, cm, 0, false, 0);
  const m0 = mount({ S: [] });
  // 19 B of /B /A /N; vbus is 8 B, the key 4 B
  assert.equal(base(['vbus']).max, 19 + 8 + 4);
  assert.equal(base(['vbus']).now, 6 + 9 + 3 + 8 + 4, 'now counts the saved /B /A /N lengths');
  assert.equal(base(['press', 'hum', 'temp']).max, 19 + 9 + 8 + 8, 'no U/I/G/C: no key');
  assert.equal(base(['vbus', 'vcurrent', 'co2']).max, 19 + 8 + 10 + 7 + 4, 'once, not per value');
  assert.equal(base(['co2']).max, 19 + 7 + 4);
  assert.equal(base(['gasres']).max, 19 + 9 + 4);
  assert.equal(base(['vbus']).key, '/V=5');
  assert.equal(base(['co2', 'gasres']).key, '/V=2');
  assert.equal(base(['gasres']).key, '/V=3');
  assert.equal(base(['press']).key, '');
  // exactly 100 B without the key: fits, with the key over by 4 and the first over value is the keyed one
  const edge = base(['press', 'vbus'], 100 - 19 - 9 - 8);
  assert.equal(edge.max, 104);
  assert.equal(edge.over, 4);
  assert.equal(edge.first, 1);
  assert.equal(base(['press', 'hum'], 100 - 19 - 9 - 8).over, 0);
});

test('POS-VKEY-01: the preview table has a row for the key only when the selection needs it', () => {
  const on = mount({ S: ['vbus', 'vcurrent'] });
  assert.match(on.els.posrows.innerHTML, /APRS-IS key/);
  assert.match(on.els.posrows.innerHTML, /\/V=5/);
  assert.doesNotMatch(mount({ S: ['press'] }).els.posrows.innerHTML, /APRS-IS key/);
  assert.equal(on.total().max, 19 + 8 + 10 + 4);
});

test('POS-VKEY-01: the built preview frame carries the /V= key after the groups tag', () => {
  const m = mount({ d: { atxt: '0', name: '0', r: '/R=232;', grc: '7' }, S: ['press', 'vbus'] });
  m.api.D(true);
  m.api.R();
  assert.equal(m.els.pfpre.textContent, '4807.12N/01128.34E-/B=080/A=001578/N3/P=1005.1/U=12.40/R=232;/V=5');
});

test('POS-VKEY-01: a keyed value without a reading sends no key; the budget still counts it', () => {
  const m = mount({ d: { atxt: '0', name: '0', r: '/R=232;', grc: '7' }, S: ['press', 'vbus'], noReading: ['vbus'] });
  m.api.D(true);
  m.api.R();
  assert.equal(m.els.pfpre.textContent, '4807.12N/01128.34E-/B=080/A=001578/N3/P=1005.1/R=232;');
  assert.doesNotMatch(m.els.posrows.innerHTML, /APRS-IS key/);
  assert.equal(m.total().max, 7 + 19 + 9 + 8 + 4, 'budget by selection, as the node checks it');
});

test('preview: the server frame while nothing changed, the built frame with unsaved changes', () => {
  const m = mount({ d: { atxt: '0', name: '0', r: '/R=232;', grc: '7' }, S: ['press', 'hum'] });
  assert.equal(m.els.pfpre.textContent, 'SERVER FRAME');
  assert.equal(m.els.pfcap.textContent, 'Preview: the frame the next beacon carries');
  m.api.D(true);
  m.api.R();
  // head + /B /A /N + the values with a reading + groups; no comment, no name
  assert.equal(m.els.pfpre.textContent, '4807.12N/01128.34E-/B=080/A=001578/N3/P=1005.1/H=42.5/R=232;');
  assert.match(m.els.pfcap.textContent, /^Preview with your unsaved changes/);
  assert.equal(m.els.pfbytes.textContent, 'payload 60 bytes');
  assert.match(m.els.pfair.textContent, /^Frame on air 86 bytes \(payload 60 \+ header and trailer 26\)/);
  assert.match(m.els.pfair.textContent, /interval of 1800 s/);
  m.api.D(false);
  m.api.R();
  assert.equal(m.els.pfpre.textContent, 'SERVER FRAME');
  assert.match(m.els.pfair.textContent, /^Frame on air 66 bytes/, 'back to the server frame (plen 40 + ovh 26)');
});

test('preview: an edited comment and name are in the built frame, "none" is not', () => {
  const m = mount({ d: { r: '' }, comment: ['hello', ''], name: ['Ann', ''], S: [] });
  assert.equal(m.els.pfpre.textContent, '4807.12N/01128.34E-hello#Ann/B=080/A=001578/N3');
  assert.match(m.els.pfcap.textContent, /^Preview with your unsaved changes/);
  const n = mount({ comment: ['none', ''], name: ['', ''], S: [] });
  assert.equal(n.els.pfpre.textContent, '4807.12N/01128.34E-/B=080/A=001578/N3');
});

test('a classic frame with telemetry says the mandatory tags come with the save', () => {
  const m = mount({ d: { inuse: '0', b: '', a: '', n: '' }, S: ['press'], tel: true });
  m.api.D(true);
  m.api.R();
  assert.match(m.els.pfcap.textContent, /battery, altitude and neighbours are added once this frame is saved/);
});

test('the node budget vectors of test_web_pos_frame give the same totals here', () => {
  // test/test_web_pos_frame/test_web_pos_frame.cpp test_apply_budget_edge_and_the_103_byte_case: comment bytes,
  // "#name" bytes, groups bytes -> up to N of 100 (over = N - 100)
  for (const [atxt, name, grc, max] of [[22, 26, 0, 100], [23, 26, 0, 101], [25, 26, 0, 103], [22, 26, 8, 108]]) {
    const c = 'C'.repeat(atxt), n = 'N'.repeat(name - 1);
    const m = mount({ comment: [c, c], name: [n, n], S: ['press', 'hum', 'temp', 'onewire'], d: { atxt: String(atxt), name: String(name), grc: String(grc) } });
    assert.equal(m.total().max, max, `comment ${atxt}, name ${name}, groups ${grc}`);
    assert.equal(m.api.over(), max - 100);
  }
});

test('the node refusal stays in the status line until the next edit', () => {
  const m = mount({ d: { atxt: '0', name: '0' }, S: ['press'] });
  m.api.W('Not saved by the node: over budget by 2 bytes.');
  m.api.R();   // the reload: posbInit and the telchange re-render both run posbR
  m.api.R();
  assert.match(m.stat(), /Not saved by the node: over budget by 2 bytes/);
  m.api.A('hum');   // an edit clears it
  assert.equal(m.stat(), '');
});

test('the position row shows the symbol character apart, so a "#" symbol is not read as a separator', () => {
  const m = mount({ d: { pos: '4824.46N/01144.31E#' } });
  const rows = m.els.posrows.innerHTML;
  assert.match(rows, /4824\.46N\/01144\.31E<br><span class="pfmax">then symbol # \(not a separator\)<\/span>/);
  assert.match(rows, />19 B</);
});

test('a value row shows its longest size as a number of bytes, not as the tag text', () => {
  const rows = mount({ S: ['press'] }).els.posrows.innerHTML;
  assert.match(rows, /class="pfb">9 B<\/span>/);           // '/P=1005.1' now, '/P=1100.0' at its longest
  const none = mount({ S: ['hum'] }).els.posrows.innerHTML;
  assert.match(none, /class="pfb">7&ndash;8 B<\/span>/);   // '/H=42.5' now, '/H=100.0' at its longest
  assert.doesNotMatch(rows + none, /class="pfb">[^<]*\/[A-Z]=/);
});

test('the columns of the position table fit the 600px card at font size L', () => {
  const css = readFileSync(join(dirname(fileURLToPath(import.meta.url)), '..', '..', 'src', 'web_functions', 'web', 'mc.css'), 'utf8');
  const m = /#poscard #posrows \.telrow \{display:grid;grid-template-columns:([^;]+);column-gap:(\d+)px/.exec(css);
  assert.ok(m, 'grid rule of the position table not found');
  const scale = +/html\[data-font=l\] \{--fscale:([\d.]+);\}/.exec(css)[1];
  const cols = m[1].match(/minmax\([^)]*\)|\S+/g);
  assert.equal(cols.length, 6);
  // the least width of a column: the first value of minmax(), else the em value itself
  const em = cols.reduce((sum, c) => sum + parseFloat(c.replace('minmax(', '')), 0);
  const need = em * 14 * scale + 5 * +m[2];
  // 584px = card 600px less 7px padding and 1px border per side; 120px stay for the two text columns
  assert.ok(need + 120 <= 584, `fixed columns need ${need.toFixed(0)}px of 584px`);
});
