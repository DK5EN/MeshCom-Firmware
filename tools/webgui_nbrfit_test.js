// WEB-NBR-SCROLL-01: the neighbour matrix scrolls sideways only when it really overflows (Safari with classic scroll
// bars drew a bar under a small matrix that fit). Offline jsdom test of nbrFit() (block NBR-FIT-JS of
// src/web_functions/web/mc.js) with the widths a browser would measure, plus the hooks in web_functions.cpp.
// Run:   NODE_PATH=<dir>/node_modules node tools/webgui_nbrfit_test.js
const fs = require('fs');
const path = require('path');
const { JSDOM, VirtualConsole } = require('jsdom');

const WF = fs.readFileSync(path.join(__dirname, '..', 'src', 'web_functions', 'web_functions.cpp'), 'utf8');
const MC = fs.readFileSync(path.join(__dirname, '..', 'src', 'web_functions', 'web', 'mc.js'), 'utf8');
let failures = 0;
function check(name, cond, detail) {
  console.log((cond ? 'PASS ' : 'FAIL ') + name + (detail !== undefined && !cond ? '  [' + detail + ']' : ''));
  if (!cond) failures++;
}
function block(src, tag) {
  const a = src.indexOf('// ' + tag + '-BEGIN'), b = src.indexOf('// ' + tag + '-END');
  return a >= 0 && b > a ? src.slice(a, b) : '';
}

const js = block(MC, 'NBR-FIT-JS');
check('mc.js has the NBR-FIT-JS block', js.length > 0);

const vc = new VirtualConsole();
vc.on('jsdomError', (e) => { console.log('jsdomError ' + e.message); failures++; });
const dom = new JSDOM('<!doctype html><html><body><div id="content_layer"><div id="content_inner"></div></div></body></html>',
  { runScripts: 'dangerously', virtualConsole: vc, url: 'http://node.local/' });
const w = dom.window;
w.eval('var cpage="neighbours";');
if (js) w.eval(js);
const inner = w.document.getElementById('content_inner');

// a matrix whose browser-measured content width (scrollWidth, first row) and box width (clientWidth) are given
function matrix(content, box, rowWidth) {
  inner.innerHTML = '<table class="table" data-xscroll style="display:inline-block;overflow-x:auto;"><tr><td>x</td></tr></table>' +
    '<table class="table" id="other" style="overflow-x:auto;"><tr><td>y</td></tr></table>';
  const t = inner.querySelector('table[data-xscroll]');
  t._box = box;
  Object.defineProperty(t, 'scrollWidth', { get: () => content });
  Object.defineProperty(t, 'clientWidth', { get: () => t._box });
  t.querySelector('tr').getBoundingClientRect = () => ({ width: rowWidth === undefined ? content : rowWidth });
  return t;
}
function fit() { if (typeof w.nbrFit === 'function') w.nbrFit(); }

let t = matrix(483, 483);
fit();
check('a matrix that fits does not scroll (no bar)', t.style.overflowX === 'hidden', t.style.overflowX);
t = matrix(484, 483);
fit();
check('an overflow of 1 px does not scroll', t.style.overflowX === 'hidden', t.style.overflowX);
t = matrix(483, 483, 485.4);
fit();
check('a fractional row overflow of 2.4 px scrolls (more than 2 px)', t.style.overflowX === 'auto', t.style.overflowX);
t = matrix(1900, 600);
fit();
check('a wide matrix scrolls', t.style.overflowX === 'auto', t.style.overflowX);
check('other tables are not touched', inner.querySelector('#other').style.overflowX === 'auto');

// resize: the box narrows after load, the matrix must scroll again
t = matrix(483, 483);
fit();
t._box = 350;
w.dispatchEvent(new w.Event('resize'));
check('a window resize that makes the matrix too wide brings the scrolling back', t.style.overflowX === 'auto', t.style.overflowX);
w.eval('cpage="info";');
t = matrix(483, 483);
t.style.overflowX = 'auto';
w.dispatchEvent(new w.Event('resize'));
check('resize on another page does nothing', t.style.overflowX === 'auto', t.style.overflowX);

// hooks in the firmware page source
const lp = (WF.match(/function loadPage\(page,sender,useSpinner\) \{[^\n]*/) || [''])[0];
const iHtml = lp.indexOf('innerHTML=this.responseText;');
const hook = lp.indexOf("if(page=='neighbours'&&cpage=='neighbours'&&typeof nbrFit=='function')nbrFit();");
check('loadPage() calls nbrFit() after it set the neighbours fragment', iHtml > 0 && hook > iHtml, 'innerHTML@' + iHtml + ' hook@' + hook);
check('the neighbour matrix table carries data-xscroll', /<table class=\\"table\\" data-xscroll style=\\"display:inline-block;overflow-x:auto;/.test(WF));

console.log(failures ? failures + ' FAILED' : 'ALL PASS');
process.exit(failures ? 1 : 0);
