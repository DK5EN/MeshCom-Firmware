// SPECTRUM-AUTO-01: the "Scan now" button of the Spectrum page latches (operator 2026-12-05). One click starts
// back-to-back scans (no pause), at most 10; a second click stops after the scan in flight; leaving the page or a
// failed scan stops too; never two scans at once. Offline jsdom test of block SPEC-AUTO-JS of
// src/web_functions/web/mc.js with a fake fetch and a fake loadPage(), plus the hooks in web_functions.cpp.
// Run:   NODE_PATH=<dir>/node_modules node tools/webgui_specauto_test.js
const fs = require('fs');
const path = require('path');
const { JSDOM, VirtualConsole } = require('jsdom');

const WF = fs.readFileSync(path.join(__dirname, '..', 'src', 'web_functions', 'web_functions.cpp'), 'utf8');
const MC = fs.readFileSync(path.join(__dirname, '..', 'src', 'web_functions', 'web', 'mc.js'), 'utf8');
const CSS = fs.readFileSync(path.join(__dirname, '..', 'src', 'web_functions', 'web', 'mc.css'), 'utf8');
let failures = 0;
function check(name, cond, detail) {
  console.log((cond ? 'PASS ' : 'FAIL ') + name + (detail !== undefined && !cond ? '  [' + detail + ']' : ''));
  if (!cond) failures++;
}
function block(src, tag) {
  const a = src.indexOf('// ' + tag + '-BEGIN'), b = src.indexOf('// ' + tag + '-END');
  return a >= 0 && b > a ? src.slice(a, b) : '';
}

const js = block(MC, 'SPEC-AUTO-JS');
check('mc.js has the SPEC-AUTO-JS block', js.length > 0);

// The button as the firmware renders it (taken from sub_page_spectrum), so the test follows the real markup.
const btnSrc = (WF.match(/<button id=\\"spec_btn\\"[^]*?<\/button>/) || [''])[0].replace(/\\"/g, '"');
check('the Spectrum page renders <button id="spec_btn"> calling specToggle()', /onclick="specToggle\(\)"/.test(btnSrc), btnSrc);

const vc = new VirtualConsole();
vc.on('jsdomError', (e) => { console.log('jsdomError ' + e.message); failures++; });
const dom = new JSDOM('<!doctype html><html><body><div id="content_layer"></div></body></html>',
  { runScripts: 'dangerously', virtualConsole: vc, url: 'http://node.local/' });
const w = dom.window;

// Fake fetch: every call is parked until the test resolves it (one scan = one pending fetch).
const pending = [];
let fetchCalls = 0;
w.fetch = function (url) {
  fetchCalls++;
  return new w.Promise(function (res) { pending.push({ url: url, res: res }); });
};
function finishScan(ok) {
  const p = pending.shift();
  if (!p) return false;
  p.res({ ok: ok, status: ok ? 200 : 422, json: function () { return w.Promise.resolve({ spectrumscan: ok ? 'ok' : 'failed' }); } });
  return true;
}
// Fake loadPage(): like the firmware's, it runs the leave hook for the page being left, re-injects the fragment
// (a fresh button each time) and runs the after-load hook.
let loads = 0, deferLoad = false, deferred = [], now = 1000000;
w.Date.now = function () { return now; };
w.eval('var cpage="spectrum",csender=null;');
w.loadPage = function (page) {
  loads++;
  if (w.cpage == 'spectrum' && page != 'spectrum' && typeof w.specLeave == 'function') w.specLeave();
  w.cpage = page;
  const inject = function () {
    w.document.getElementById('content_layer').innerHTML = page == 'spectrum' ? '<div id="content_inner"><p>' + btnSrc + '</p></div>' : '<p>other</p>';
    if (page == 'spectrum' && typeof w.specAfterLoad == 'function') w.specAfterLoad();
  };
  if (deferLoad) deferred.push(inject); else inject();  // deferLoad: the ?page= XHR has not answered yet
};
if (js) w.eval(js);
// sections 1-8 test the latch mechanics from an idle page; section 9 tests the start on page entry
if (js && !process.env.SPECAUTO_MUTATE) w.eval('specAuto.entry=false;');
const tick = () => new Promise((r) => setTimeout(r, 0));
async function settle() { for (let i = 0; i < 6; i++) await tick(); }
const btn = () => w.document.getElementById('spec_btn');

(async function main() {
  w.loadPage('spectrum');
  check('idle button reads "Scan now", not pressed', btn() && btn().textContent == 'Scan now' && btn().getAttribute('aria-pressed') == 'false',
    btn() && btn().outerHTML);

  // 1. one click: latched, first scan starts at once
  btn().click();
  await settle();
  check('a click starts the first scan at once', fetchCalls == 1 && pending.length == 1, fetchCalls);
  check('the scan goes to /callfunction/?spectrumscan=', pending[0] && pending[0].url == '/callfunction/?spectrumscan=', pending[0] && pending[0].url);
  check('latched button: aria-pressed true, reads "Stop (1/10)"', btn().getAttribute('aria-pressed') == 'true' && btn().textContent == 'Stop (1/10)', btn().outerHTML);

  // 2. back to back, no pause, never two at once, stops by itself after 10
  let maxParallel = pending.length;
  for (let n = 1; n <= 10; n++) {
    finishScan(true);
    await settle();
    maxParallel = Math.max(maxParallel, pending.length);
    if (n < 10) check('after scan ' + n + ' the next one is already running (no pause), button "Stop (' + (n + 1) + '/10)"',
      pending.length == 1 && fetchCalls == n + 1 && btn().textContent == 'Stop (' + (n + 1) + '/10)', fetchCalls + ' ' + btn().textContent);
  }
  check('never more than one scan in flight', maxParallel <= 1, maxParallel);
  check('after 10 scans it stops by itself', fetchCalls == 10 && pending.length == 0, fetchCalls);
  check('after 10 scans the page shows the last result (reloaded after every scan)', loads == 11, loads);
  check('after 10 scans the button is released', btn().getAttribute('aria-pressed') == 'false' && btn().textContent == 'Scan now', btn().outerHTML);

  // 3. second click stops: the scan in flight ends, no further scan
  fetchCalls = 0;
  btn().click();
  await settle();
  finishScan(true);
  await settle();
  check('restart works: scan 2 running', fetchCalls == 2 && btn().textContent == 'Stop (2/10)', btn().textContent);
  btn().click();
  await settle();
  check('second click releases the button at once', btn().getAttribute('aria-pressed') == 'false', btn().outerHTML);
  check('while the scan in flight ends the released button is disabled (no overlapping start)', btn().disabled === true, btn().outerHTML);
  btn().click();
  await settle();
  check('a click on the disabled button starts nothing', fetchCalls == 2, fetchCalls);
  finishScan(true);
  await settle();
  check('after the stop no further scan starts', fetchCalls == 2 && pending.length == 0, fetchCalls);
  check('after the scan in flight the button is enabled again', btn().disabled === false && btn().textContent == 'Scan now', btn().outerHTML);

  // 4. a failed scan stops the series and shows the page (with the node's error text)
  fetchCalls = 0;
  const l0 = loads;
  btn().click();
  await settle();
  finishScan(false);
  await settle();
  check('a failed scan stops the series', fetchCalls == 1 && pending.length == 0 && btn().getAttribute('aria-pressed') == 'false', fetchCalls);
  check('a failed scan still reloads the page (error text)', loads == l0 + 1, loads - l0);

  // 5. leaving the page stops the series; no reload of the spectrum page behind the user's back
  fetchCalls = 0;
  btn().click();
  await settle();
  w.loadPage('info');
  const l1 = loads;
  finishScan(true);
  await settle();
  check('after leaving the page no further scan starts', fetchCalls == 1 && pending.length == 0, fetchCalls);
  check('after leaving the page the spectrum page is not loaded again', loads == l1 && w.cpage == 'info', w.cpage);
  w.loadPage('spectrum');
  check('9. back on the page (operator 2026-12-12) a new series starts by itself', fetchCalls == 2 && pending.length == 1 && btn().textContent == 'Stop (1/10)', fetchCalls + ' ' + btn().outerHTML);
  btn().click();
  finishScan(true);
  await settle();
  check('9. stopped by a click, the reload after that scan starts nothing new', fetchCalls == 2 && pending.length == 0 && btn().textContent == 'Scan now', fetchCalls + ' ' + btn().outerHTML);

  // 7. the page reload after a scan is slow (ESP32): the button must not keep saying "Stop" once the series ended
  fetchCalls = 0;
  btn().click();
  await settle();
  deferLoad = true;
  finishScan(false);
  await settle();
  check('a failed scan releases the button before the page has reloaded', btn().getAttribute('aria-pressed') == 'false' && btn().textContent == 'Scan now' && !btn().disabled, btn().outerHTML);
  deferLoad = false;
  deferred.shift()();
  await settle();
  check('the late reload starts no scan', fetchCalls == 1 && pending.length == 0, fetchCalls);

  // 8. the page reload fails (reboot, expired login): the series ends instead of resuming on a later visit
  fetchCalls = 0;
  btn().click();
  await settle();
  deferLoad = true;
  finishScan(true);
  await settle();
  check('mid-series, before the reload, the button still reads "Stop (1/10)"', btn().textContent == 'Stop (1/10)', btn().textContent);
  deferred.length = 0;          // that XHR never answers
  deferLoad = false;
  now += 60000;                 // a minute later the user opens the Spectrum page again
  w.loadPage('spectrum');
  await settle();
  check('a page load long after the last scan does not resume the series', fetchCalls == 1 && pending.length == 0, fetchCalls);
  check('... and shows the released button', btn().getAttribute('aria-pressed') == 'false' && btn().textContent == 'Scan now', btn().outerHTML);

  // 6. firmware hooks and style
  const lp = (WF.match(/function loadPage\(page,sender,useSpinner\) \{[^\n]*/) || [''])[0];
  const iHtml = lp.indexOf('innerHTML=this.responseText;');
  const after = lp.indexOf("if(page=='spectrum'&&cpage=='spectrum'&&typeof specAfterLoad=='function')specAfterLoad();");
  const leave = lp.indexOf("if(cpage=='spectrum'&&page!='spectrum'&&typeof specLeave=='function')specLeave();");
  const setC = lp.indexOf('cpage=page;');
  check('loadPage() calls specAfterLoad() after it set the spectrum fragment', iHtml > 0 && after > iHtml, 'innerHTML@' + iHtml + ' hook@' + after);
  check('loadPage() calls specLeave() before cpage changes', leave >= 0 && setC > leave, 'leave@' + leave + ' cpage=@' + setC);
  check('the old one-shot inline fetch is gone from the page', !/this\.textContent='Scanning \.\.\.'/.test(WF));
  check('mc.css styles the latched button', /#content_inner button\[aria-pressed="true"\]\s*\{[^}]*border-style:inset/.test(CSS));

  console.log(failures ? failures + ' FAILED' : 'ALL PASS');
  process.exit(failures ? 1 : 0);
})().catch(function (e) { console.log('FAIL exception ' + e.message); console.log((failures + 1) + ' FAILED'); process.exit(1); });
