// MC5-FORMAT-01: the web GUI joins the parts of a long text into one entry (mcLT in src/web_functions/web/mc.js, as shipped
// in web_assets.h). Same rules as the header of src/long_text.h: prefix grammar, marker, JOIN RULE, group key.
// The pure logic (parse, group, join, estimate) is lifted out of the shipped blob and run without a DOM.
//
//   node --test tools/tests/test_webgui_longtext.mjs

import { test } from 'node:test';
import assert from 'node:assert/strict';
import { createRequire } from 'node:module';

const { loadAssets } = createRequire(import.meta.url)('../webgui_assets.js');

const js = loadAssets().MC_JS;
const m = js.match(/var mcLT=\(function\(\)\{[\s\S]*?\n\}\)\(\);|var mcLT=\(function\(\)\{[\s\S]*?return\{[^\n]*\};\}\)\(\);/);
assert.ok(m, 'mcLT not found in mc.js');
const LT = new Function(`${m[0]}; return mcLT;`)();

// an entry as mcMergeEntry() makes it: id = (gateway id << 10) | counter, ts in seconds
const GW = 77 << 10;
let nextTs = 1000;
const E = (counter, txt, o = {}) => ({ id: GW + counter, src: 'DK5EN-1', to: '9999', txt, ts: o.ts ?? (nextTs += 2), rx: true, st: 0, ...o });

test('parts in order: one unit, pieces joined with nothing in between, spaces kept', () => {
  const us = LT.join([E(10, '(1/3) Hello '), E(11, '(2/3) big '), E(12, '(3/3) world')]);
  assert.equal(us.length, 1);
  assert.equal(us[0].text, 'Hello big world');
  assert.equal(us[0].total, 3);
  assert.equal(us[0].got, 3);
  assert.equal(us[0].e.txt, '(1/3) Hello ', 'time and path of the first received part');
});

test('a piece with leading and trailing blanks is not trimmed', () => {
  const us = LT.join([E(1, '(1/2)  a '), E(2, '(2/2)  b ')]);
  assert.equal(us[0].text, ' a  b ');
});

test('parts out of order are put in order', () => {
  const us = LT.join([E(11, '(2/3) B'), E(12, '(3/3) C'), E(10, '(1/3) A')]);
  assert.equal(us.length, 1);
  assert.equal(us[0].text, 'ABC');
});

test('gap: the missing part is named in place; two in a row are one range', () => {
  let us = LT.join([E(10, '(1/3) A'), E(12, '(3/3) C')]);
  assert.equal(us[0].text, 'A[part 2 missing]C');
  assert.deepEqual(us[0].segs.map((s) => s.t), ['t', 'g', 't']);
  assert.equal(us[0].got, 2);
  us = LT.join([E(10, '(1/4) A')]);
  assert.equal(us[0].text, 'A[parts 2-4 missing]');
  us = LT.join([E(11, '(2/5) B'), E(13, '(4/5) D')]);
  assert.equal(us[0].text, '[part 1 missing]B[part 3 missing]D[part 5 missing]');
});

test('late part: the unit fills in, at its old place; later messages stay behind it', () => {
  const list = [E(10, '(1/3) A'), E(12, '(3/3) C'), E(500, 'other')];
  let us = LT.join(list);
  assert.equal(us.length, 2);
  assert.equal(us[0].text, 'A[part 2 missing]C');
  list.push(E(11, '(2/3) B'));
  us = LT.join(list);
  assert.equal(us.length, 2);
  assert.equal(us[0].text, 'ABC');
  assert.equal(us[1].text, 'other');
});

test('duplicate part is ignored (first copy counts), but stays a member', () => {
  const us = LT.join([E(10, '(1/2) A'), E(10, '(1/2) X'), E(11, '(2/2) B')]);
  assert.equal(us.length, 1);
  assert.equal(us[0].text, 'AB');
  assert.equal(us[0].members.length, 3);
  assert.equal(us[0].uniq.length, 2);
});

test('two interleaved long texts of one sender stay apart', () => {
  const us = LT.join([E(10, '(1/2) A1'), E(12, '(1/2) B1'), E(11, '(2/2) A2'), E(13, '(2/2) B2')]);
  assert.equal(us.length, 2);
  assert.equal(us[0].text, 'A1A2');
  assert.equal(us[1].text, 'B1B2');
});

test('different sender, destination or total are different texts', () => {
  const us = LT.join([
    E(10, '(1/2) a'), E(11, '(2/2) b', { src: 'OE1ABC-1' }),
    E(20, '(1/2) c'), E(21, '(2/2) d', { to: '262' }),
    E(30, '(1/2) e'), E(31, '(2/3) f'),
  ]);
  assert.equal(us.length, 6);
});

// LT-STORE-01: a store node delivers with ids of its own; the node names the sender's counter in data-ctr
test('parts from a store node: the counter given by the node groups them, not the id', () => {
  const S = (id, ctr, txt) => ({ ...E(0, txt), id: String(id), ctr });
  let us = LT.join([S(5000000, 424, '(1/2) A '), S(5012345, 425, '(2/2) B')]);
  assert.equal(us.length, 1);
  assert.equal(us[0].text, 'A B');
  // one part came directly, the other one from the store node
  us = LT.join([E(424, '(1/2) A '), S(5012345, 425, '(2/2) B')]);
  assert.equal(us.length, 1);
  assert.match(js, /ctr:idx>=0\?mcHistory\[idx\]\.ctr:mcCtr\(el\.getAttribute\('data-ctr'\)\)/, 'mcMergeEntry() takes data-ctr once');
  const ctr = new Function(`${js.match(/function mcCtr\([^\n]*/)[0]}; return mcCtr;`)();
  assert.equal(ctr('0'), 0);
  assert.equal(ctr('425'), 425);
  assert.equal(ctr(null), undefined, 'no attribute: the id counts');
});

test('counter wrap 999 -> 0 is one text; the key is (counter - (part-1)) mod 1000', () => {
  assert.equal(LT.gk(0, 3), 998);
  assert.equal(LT.gk(999, 1), 999);
  assert.equal(LT.gk(1, 2), 0);
  const us = LT.join([E(998, '(1/3) A'), E(999, '(2/3) B'), E(0, '(3/3) C')]);
  assert.equal(us.length, 1);
  assert.equal(us[0].text, 'ABC');
});

test('same key after 15 minutes is a new message', () => {
  const t0 = 50000;
  let us = LT.join([E(10, '(1/2) A', { ts: t0 }), E(11, '(2/2) B', { ts: t0 + 900 })]);
  assert.equal(us.length, 1, '15 minutes exactly still joins');
  us = LT.join([E(10, '(1/2) A', { ts: t0 }), E(11, '(2/2) B', { ts: t0 + 901 })]);
  assert.equal(us.length, 2);
  assert.equal(us[0].text, 'A[part 2 missing]');
  assert.equal(us[1].text, '[part 1 missing]B');
});

test('near misses of the prefix are ordinary texts', () => {
  const miss = [
    '(1/1) x', '(0/2) x', '(3/2) x', '(1/17) x', '(01/2) x', '(1/02) x', '(100/200) x', '(1/2)x', '(1/2) ',
    '( 1/2) x', '(1/ 2) x', '(1/2 ) x', '(-1/2) x', '(a/2) x', ' (1/2) x', '[EMCOM](1/2) x',
    '[emcom] (1/2) x', '(1/2]) x', '1/2) x', '(1\\2) x',
  ];
  for (const t of miss) {
    assert.equal(LT.parse(t), null, `${JSON.stringify(t)} must not parse`);
    const us = LT.join([E(10, t)]);
    assert.equal(us[0].long, false);
    assert.equal(us[0].text, t, 'shown as typed');
  }
  const ok = LT.parse('(10/16) x');
  assert.deepEqual([ok.part, ok.total, ok.piece], [10, 16, 'x']);
  assert.equal(LT.parse('(2/2) a(1/2) b').piece, 'a(1/2) b');
});

test('HTML in a piece stays raw text (the page sets it as a text node)', () => {
  const us = LT.join([E(1, '(1/2) <img src=x onerror=alert(1)>'), E(2, '(2/2) </p><script>x</script>')]);
  assert.equal(us[0].text, '<img src=x onerror=alert(1)></p><script>x</script>');
  assert.ok(us[0].segs.every((s) => typeof s.s === 'string'));
  // the page: tp.appendChild(document.createTextNode(...)), never innerHTML for a text
  const fn = js.slice(js.indexOf('function mcUnitEl'), js.indexOf('function mcPaint'));
  assert.ok(fn.includes('createTextNode(s.s)') && !/tp\.innerHTML|u\.text|u\.segs[^;]*innerHTML/.test(fn));
});

test('EMCOM badge: stripped from single messages and from long parts', () => {
  let us = LT.join([E(1, '[EMCOM] help')]);
  assert.deepEqual([us[0].m, us[0].text], [1, 'help']);
  us = LT.join([E(1, '[EMCOM!] help')]);
  assert.deepEqual([us[0].m, us[0].text], [2, 'help']);
  us = LT.join([E(1, '[EMCOM] ')]);
  assert.deepEqual([us[0].m, us[0].text], [0, '[EMCOM] '], 'a marker with nothing behind it stays as typed');
  us = LT.join([E(1, '[EMCOM!] x [EMCOM] y')]);
  assert.equal(us[0].text, 'x [EMCOM] y', 'only the leading marker');
  us = LT.join([E(10, '[EMCOM] (1/2) A '), E(11, '[EMCOM] (2/2) B')]);
  assert.equal(us.length, 1);
  assert.deepEqual([us[0].m, us[0].text], [1, 'A B']);
  us = LT.join([E(10, '[EMCOM] (1/2) A'), E(11, '(2/2) B')]);
  assert.equal(us[0].m, 1, 'the marker of one part is enough');
  us = LT.join([E(10, '[EMCOM] (1/2) A'), E(11, '[EMCOM!] (2/2) B')]);
  assert.equal(us[0].m, 2, 'urgent wins');
});

test('ticks: the joined entry shows the weakest state of its parts; a failed part shows as failed', () => {
  const own = (c, txt, st) => E(c, txt, { rx: false, st });
  const w = (...st) => LT.weakest(LT.join(st.map((s, i) => own(10 + i, `(${i + 1}/${st.length}) x`, s)))[0]);
  assert.equal(w(2, 2, 2), 2);
  assert.equal(w(2, 1, 2), 1);
  assert.equal(w(2, 0, 2), 0);
  assert.equal(w(2, 4, 2), 4, 'held is weaker than ACK');
  assert.equal(w(4, 1), 1);
  assert.equal(w(2, 3, 0), 3);
});

test('message count estimate: one message up to 149 bytes, destination and marker charged', () => {
  assert.equal(LT.est('a'.repeat(149), ''), 1);
  assert.equal(LT.est('a'.repeat(150), ''), 2);
  assert.equal(LT.est('a'.repeat(143 * 2), ''), 2);
  assert.equal(LT.est('a'.repeat(143 * 2 + 1), ''), 3);
  assert.equal(LT.est('a'.repeat(700), ''), 5);
  assert.equal(LT.est('a'.repeat(140), 'DK5EN-1'), 1);
  assert.equal(LT.est('a'.repeat(141), 'DK5EN-1'), 2);
  assert.equal(LT.est('\u00e4'.repeat(100), ''), 2, 'bytes, not characters');
  assert.equal(LT.note('hi', ''), '');
  assert.equal(LT.note('a'.repeat(300), ''), ', 3 messages');
});

test('counter: data-max above 149 lifts the limit, shows the messages, charges the destination', () => {
  const line = js.split('\n').find((l) => l.includes('function updateCharsLeft()'));
  const els = {
    sendcall: { value: '' },
    messagetext: { value: '', getAttribute: (n) => (n === 'data-max' ? '699' : null) },
    indicator_charsleft: { innerHTML: '' },
    indicator_parts: { textContent: 'x' },
  };
  const document = { getElementById: (id) => els[id] };
  const run = new Function('document', 'mcLT', `${line}; return updateCharsLeft;`)(document, LT);
  els.messagetext.value = 'a'.repeat(300);
  els.sendcall.value = 'DK5EN-1';
  run();
  assert.equal(els.indicator_charsleft.innerHTML, 699 - 9 - 300, 'the destination and its braces are charged as today');
  assert.equal(els.indicator_parts.textContent, ', 3 messages');
  els.messagetext.value = 'a'.repeat(800);
  run();
  assert.equal(els.messagetext.value.length, 699 - 9);
  els.messagetext.value = 'hi';
  run();
  assert.equal(els.indicator_parts.textContent, '');
});
