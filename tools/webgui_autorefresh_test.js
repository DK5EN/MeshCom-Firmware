// WEB-UI-02 (operator 2026-12-12): the WX and Position pages carry settings cards and refresh themselves.
// autorefresh() must not reload them while the user edits a field (focus, or a changed text value).
// Run:   NODE_PATH=<dir>/node_modules node tools/webgui_autorefresh_test.js
// Mutation check (must FAIL):  AUTOREF_MUTATE=noguard|nonumpass|nodirty|oldopen node tools/webgui_autorefresh_test.js
const fs = require('fs');
const path = require('path');
const { JSDOM } = require('jsdom');
const MC0 = fs.readFileSync(path.join(__dirname, '..', 'src', 'web_functions', 'web', 'mc.js'), 'utf8');
const MUT = process.env.AUTOREF_MUTATE || '';
let failures = 0;
function check(name, cond, detail) {
  console.log((cond ? 'PASS ' : 'FAIL ') + name + (detail !== undefined && !cond ? '  [' + detail + ']' : ''));
  if (!cond) failures++;
}
function line(src, start) {
  const a = src.indexOf(start);
  if (a < 0) throw new Error('not found: ' + start);
  return src.slice(a, src.indexOf('\n', a));
}
let MC = line(MC0, 'function mcEditing()') + '\n' + line(MC0, 'function autorefresh()');
if (MUT === 'nonumpass') MC = MC.replace(',.cardlayout input[type=number],.cardlayout input[type=password]', '');
if (MUT === 'nodirty') MC = MC.replace(/if\(\(typeof telDirty[^;]*?return true;/, '');
if (MUT === 'oldopen') MC = MC.replace("var f=c.querySelectorAll", "if(c.querySelector('.cardopen #telcard,.cardopen #awxcard'))return true;var f=c.querySelectorAll");
if (MUT === 'noguard') MC = MC.replace(/&&!mcEditing\(\)/g, '');

function run(page, setup) {
  const dom = new JSDOM('<div id="content_inner"><table><tr><td>x</td></tr></table><div class="cardlayout"><input type="text" id="t1" value="1.0"><input type="number" id="n1" value="15"><input type="password" id="p1" value=""><select id="s1"><option>a</option></select></div><div class="collapsablecard cardopen"><div id="telcard"></div><div id="awxcard"></div></div></div><input id="outside">', { runScripts: 'outside-only' });
  const w = dom.window;
  w.eval('var cpage=' + JSON.stringify(page) + ',csender=null,loads=[];function loadPage(p){loads.push(p);}function updateMessages(){}\n' + MC);
  setup(w.document);
  w.eval('autorefresh()');
  return w.eval('loads.length');
}
for (const page of ['wx', 'position']) {
  check(page + ': reloads when nothing is edited', run(page, () => {}) === 1);
  check(page + ': no reload while a card field has the focus', run(page, (d) => d.getElementById('t1').focus()) === 0);
  check(page + ': no reload while a select has the focus', run(page, (d) => d.getElementById('s1').focus()) === 0);
  check(page + ': no reload while a text field holds an unsaved value', run(page, (d) => { d.getElementById('t1').value = '2.5'; }) === 0);
  check(page + ': focus outside the page content does not block', run(page, (d) => d.getElementById('outside').focus()) === 1);
  // WX card review 2026-12-13: an open Telemetry / APRS-IS weather card alone must not stop the 30 s refresh; only unsaved edits do
  check(page + ': an open telemetry / weather card with nothing edited does not block', run(page, () => {}) === 1);
  check(page + ': unsaved telemetry edits (telDirty) block', run(page, (d) => d.defaultView.eval('var telDirty=true')) === 0);
  check(page + ': unsaved weather-field edits (awxDirty) block', run(page, (d) => d.defaultView.eval('var awxDirty=true')) === 0);
  check(page + ': telDirty=false and awxDirty=false do not block', run(page, (d) => d.defaultView.eval('var telDirty=false,awxDirty=false')) === 1);
  check(page + ': no block while a number field still holds its rendered value', run(page, () => {}) === 1);
  check(page + ': no reload while a number field (telemetry interval) holds an unsaved value', run(page, (d) => { d.getElementById('n1').value = '30'; }) === 0);
  check(page + ': no reload while a password field (APRS-IS passcode) holds typed text', run(page, (d) => { d.getElementById('p1').value = 'secret'; }) === 0);
}
// WX card review round 2: after a passcode save the field is cleared and its placeholder shows the setter's answer ("set")
(async () => {
  const dom = new JSDOM('<input type="password" id="aprsispass" placeholder="not set" value="12345">', { runScripts: 'outside-only' });
  const w = dom.window;
  w.fetch = () => Promise.resolve({ json: () => Promise.resolve({ returncode: 0, returnValue: 'set' }) });
  w.eval('var cpage="wx",csender=null,loads=[];function loadPage(p){loads.push(p);}function updateMessages(){}\n' + line(MC0, 'function setvalue('));
  w.eval('setvalue("aprsispass","12345")');
  for (let i = 0; i < 5; i++) await new Promise((r) => setImmediate(r));
  const f = w.document.getElementById('aprsispass');
  check('passcode save: field cleared, placeholder from the answer ("set")', f.value === '' && f.placeholder === 'set', f.value + '|' + f.placeholder);
  console.log(failures ? 'FAILED: ' + failures : 'ALL PASS');
  process.exit(failures ? 1 : 0);
})();
