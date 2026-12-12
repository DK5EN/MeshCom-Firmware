// WEB-UI-02 (operator 2026-12-12): the WX and Position pages carry settings cards and refresh themselves.
// autorefresh() must not reload them while the user edits a field (focus, or a changed text value).
// Run:   NODE_PATH=<dir>/node_modules node tools/webgui_autorefresh_test.js
// Mutation check (must FAIL):  AUTOREF_MUTATE=noguard node tools/webgui_autorefresh_test.js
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
if (MUT === 'noguard') MC = MC.replace(/&&!mcEditing\(\)/g, '');

function run(page, setup) {
  const dom = new JSDOM('<div id="content_inner"><table><tr><td>x</td></tr></table><div class="cardlayout"><input type="text" id="t1" value="1.0"><select id="s1"><option>a</option></select></div></div><input id="outside">', { runScripts: 'outside-only' });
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
}
console.log(failures ? 'FAILED: ' + failures : 'ALL PASS');
process.exit(failures ? 1 : 0);
