// WEB-CARD-01: collapsible cards (Settings page) keep their open/closed state across page reloads, offline jsdom test.
// JS: block CARDS-JS-BEGIN / CARDS-JS-END of src/web_functions/web/mc.js. Hook: the loadPage() literal of
// src/web_functions/web_functions.cpp must call mcCardsApply() after it has put the fragment into #content_layer.
// Run:   NODE_PATH=<dir>/node_modules node tools/webgui_cards_test.js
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

// the fragment as sub_page_setup() sends it: label, hint, toggle button, body
function card(label) {
  return '<div class="cardlayout collapsablecard"><label class="cardlabel">' + label + '</label><span>Open this.</span>' +
    '<button class="cardtoggle" aria-label="Open/close ' + label + '" aria-expanded="false" onclick="togglecard(this);"><i></i></button><div class="grid">x</div></div>';
}
const FRAG = card('IP network') + card('Position frame') + card('Telemetry over LoRa');

const js = block(MC, 'CARDS-JS');
check('mc.js has the CARDS-JS block', js.length > 0);

const vc = new VirtualConsole();
vc.on('jsdomError', (e) => { console.log('jsdomError ' + e.message); failures++; });
const dom = new JSDOM('<!doctype html><html><body><div id="content_layer"></div></body></html>', { runScripts: 'dangerously', virtualConsole: vc, url: 'http://node.local/' });
const w = dom.window;
w.eval('var cpage="setup";');
if (js) w.eval(js);
const cl = w.document.getElementById('content_layer');
const cards = () => [...cl.querySelectorAll('.collapsablecard')];
const open = () => cards().map((c) => c.classList.contains('cardopen'));
function reload(page) { w.eval('cpage=' + JSON.stringify(page) + ';'); cl.innerHTML = FRAG; if (typeof w.mcCardsApply === 'function') w.mcCardsApply(); }

reload('setup');
check('fresh browser: every card closed', open().every((o) => !o), JSON.stringify(open()));
cards()[0].querySelector('.cardtoggle').click();
cards()[2].querySelector('.cardtoggle').click();
check('toggle opens the cards', JSON.stringify(open()) === '[true,false,true]', JSON.stringify(open()));
reload('setup');
check('reload of the page keeps the opened cards open', JSON.stringify(open()) === '[true,false,true]', JSON.stringify(open()));
cards()[0].querySelector('.cardtoggle').click();
reload('setup');
check('a card closed again stays closed after a reload', JSON.stringify(open()) === '[false,false,true]', JSON.stringify(open()));
reload('remote');
check('the state is per page: another page with the same titles starts closed', open().every((o) => !o), JSON.stringify(open()));
w.localStorage.setItem('mcCards', '{broken');
reload('setup');
check('a broken stored value does not throw and leaves the cards closed', open().every((o) => !o), JSON.stringify(open()));

// loadPage(): the hook runs after innerHTML, for every page (cards also exist outside Settings)
const lp = (WF.match(/function loadPage\(page,sender,useSpinner\) \{[^\n]*/) || [''])[0];
const iHtml = lp.indexOf('innerHTML=this.responseText;'), hook = lp.indexOf("typeof mcCardsApply=='function')mcCardsApply();");
check('loadPage() calls mcCardsApply() after it set the fragment', iHtml > 0 && hook > iHtml, 'innerHTML@' + iHtml + ' hook@' + hook);

console.log(failures ? failures + ' FAILED' : 'ALL PASS');
process.exit(failures ? 1 : 0);
