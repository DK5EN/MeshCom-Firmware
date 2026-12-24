// Settings page "External Interfaces" card: offline jsdom test (src/web_functions/web_functions.cpp).
//
// The card markup (between the C++ comments RA-HTML-BEGIN / RA-HTML-END in sub_page_setup()) is extracted by
// concatenating the string literals of its web_client.println calls, its scaffold JS is the block between the
// comments RA-JS-BEGIN / RA-JS-END of src/web_functions/web/mc.js; both run in jsdom against a fake fetch that speaks /rmstatus, /rmpasswd and /setparam. Timers are virtual.
//
// The card reuses the helpers of the Remote page scaffold (rmEl, rmPost, rmJson, rmPwProblem, rmEnc, rmErrText), which
// /mcrm.js defines; the test loads that script from src/web_functions/web_assets.h (the rmLen line from
// web_rm_page.cpp, RM_PAGE_SRC overrides the path) and the loadPage() literal from web_functions.cpp to prove the raSt() hook.
//
// Prerequisites (not part of the repo):  npm i jsdom@24   (anywhere; set NODE_PATH to its node_modules)
// Run:   NODE_PATH=<dir>/node_modules node tools/webgui_settings_test.js
// Mutation check (the test must then FAIL):  SETTINGS_MUTATE=noconfirm|pwurl|noval|nohook|silentst|nodisarm|nomsg|nologin|kissnogrey|kissnopw|vianoguard|vianogrey|viadisable|viafocusgone|kissauthkeep|noariaexp node tools/webgui_settings_test.js
const fs = require('fs');
const path = require('path');
const { JSDOM, VirtualConsole } = require('jsdom');
const { loadAssets } = require('./webgui_assets');

const SRC = process.env.SETTINGS_SRC || path.join(__dirname, '..', 'src', 'web_functions', 'web_functions.cpp');
// WEB-UI-02 wave 0: the pages moved out of web_functions.cpp into web_page_*.cpp; read them all as one text
function readWebFunctions() {
  const d = path.join(__dirname, '..', 'src', 'web_functions');
  return ['web_functions.cpp', 'web_page_common.h', 'web_page_setup.cpp', 'web_page_info.cpp', 'web_page_wx.cpp', 'web_page_pins.cpp', 'web_page_mailbox.cpp']
    .map((f) => fs.readFileSync(path.join(d, f), 'utf8')).join('\n');
}
const SRC_TEXT = () => (process.env.SETTINGS_SRC ? fs.readFileSync(SRC, 'utf8') : readWebFunctions());
const RM_SRC = process.env.RM_PAGE_SRC || path.join(__dirname, '..', 'src', 'web_functions', 'web_rm_page.cpp');
const MC_JS_SRC = process.env.MC_JS_SRC || path.join(__dirname, '..', 'src', 'web_functions', 'web', 'mc.js');
const ASSETS = loadAssets();
const MUT = process.env.SETTINGS_MUTATE || '';

let failures = 0;
function check(name, cond, detail) {
  console.log((cond ? 'PASS ' : 'FAIL ') + name + (detail !== undefined && !cond ? '  [' + detail + ']' : ''));
  if (!cond) failures++;
}

function decodeLiteral(s) {
  let o = '';
  for (let i = 0; i < s.length; i++) {
    if (s[i] !== '\\') { o += s[i]; continue; }
    const c = s[++i];
    if (c === 'n') o += '\n';
    else if (c === 't') o += '\t';
    else if (c === '\\' || c === '"' || c === "'") o += c;
    else throw new Error('unsupported escape \\' + c);
  }
  return o;
}

const PLAIN_JS = ['PW-JS', 'RA-JS', 'WP-JS', 'KISS-JS', 'CARDS-JS', 'MCDLG-JS', 'VIAWARN-JS'];   // MCDLG-JS: mcDlg/mcAlert/mcConfirm, the page's own dialogs   // plain JS of web/mc.js, no C++ literals
function block(tag) {
  const src = PLAIN_JS.includes(tag) ? fs.readFileSync(MC_JS_SRC, 'utf8') : SRC_TEXT();
  const a = src.indexOf('// ' + tag + '-BEGIN'), b = src.indexOf('// ' + tag + '-END');
  if (a < 0 || b < a) throw new Error('marker ' + tag + ' not found');
  const text = src.slice(src.indexOf('\n', a), b).split('\n').filter((l) => !/^\s*\/\//.test(l)).join('\n');
  if (PLAIN_JS.includes(tag)) return text.trim() + '\n';   // plain JS (web/mc.js), no C++ literals
  let out = '';
  for (const m of text.matchAll(/"((?:[^"\\]|\\.)*)"/g)) out += decodeLiteral(m[1]);
  return out;
}

// rmScaffoldJs() of web_rm_page.cpp (the rmLen printf, %u limits) and then /mcrm.js
function scaffold() {
  const src = fs.readFileSync(RM_SRC, 'utf8');
  const a = src.indexOf('void rmScaffoldJs()'), b = src.indexOf('\n}\n', a);
  let out = '';
  for (const m of src.slice(a, b).matchAll(/web_client\.(println|print|printf)\s*\(((?:\s*"(?:[^"\\]|\\.)*")+)/g)) {
    for (const l of m[2].matchAll(/"((?:[^"\\]|\\.)*)"/g)) out += decodeLiteral(l[1]);
    out += '\n';
  }
  return out.replace(/%u/g, '0') + ASSETS.MC_RM_JS;
}
// the loadPage() literal of web_functions.cpp (one println line)
function loadPageJs() {
  const line = SRC_TEXT().split('\n').find((l) => l.indexOf('function loadPage(') >= 0);
  if (!line) throw new Error('loadPage literal not found');
  return [...line.matchAll(/"((?:[^"\\]|\\.)*)"/g)].map((m) => decodeLiteral(m[1])).join('');
}
function mutate(t, from, to) { if (!t.includes(from)) throw new Error('mutation anchor not found: ' + from); return t.replace(from, to); }

// the two printf placeholders (%s) of the server: no password set -> the field names, as the page ships them
let html = (block('RA-HTML') + block('RA-RM-HTML') + block('WP-HTML')).replace('placeholder="%s"><button id="ra_clr"', 'placeholder="New password"><button id="ra_clr"').replace('id="ra_pw2" maxlength="14" size="10" autocomplete="new-password" placeholder="%s"', 'id="ra_pw2" maxlength="14" size="10" autocomplete="new-password" placeholder="Repeat"').replace('placeholder="%s"><button id="wp_clr"', 'placeholder="New web password"><button id="wp_clr"').replace('id="wp_pw2" maxlength="19" size="10" autocomplete="new-password" placeholder="%s"', 'id="wp_pw2" maxlength="19" size="10" autocomplete="new-password" placeholder="Repeat"'), js = block('PW-JS') + block('RA-JS') + block('WP-JS') + block('KISS-JS') + block('MCDLG-JS') + block('CARDS-JS') + block('VIAWARN-JS'), sc = scaffold(), lp = loadPageJs();
if (MUT === 'noconfirm') js = mutate(js, 'if(!pwA[p]){', 'if(0){');
if (MUT === 'pwurl') sc = mutate(sc, "fetch(u,{method:'POST'", "fetch(u+'?'+b,{method:'POST'");
if (MUT === 'noval') js = mutate(js, 'if(e){pwM(p,e,1);return;}', '');
if (MUT === 'nohook') lp = mutate(lp, "if(page=='setup'&&typeof raSt=='function')raSt();", '');
if (MUT === 'silentst') js = mutate(js, "pwX('ra',e,'Could not read the state of this node. Reload the page.');", '');
if (MUT === 'nodisarm') js = mutate(js, 'e=pr(v);pwDis(p);', 'e=pr(v);');
if (MUT === 'nomsg') js = mutate(js, 'pwM(p,rmErrText(j),1)', "pwM(p,'The request was refused.',1)");
if (MUT === 'nologin') js = mutate(js, "e===0?'Log in again to change these settings.':t", 't');
if (MUT === 'wpnoconfirm') js = mutate(js, 'if(!pwA[p]){', 'if(0){');
if (MUT === 'wpnomatch') js = mutate(js, 'if(!e&&r&&v!=r.value)', 'if(0)');
if (MUT === 'kissnogrey') js = mutate(js, 'if(e)e.disabled=!on;});', '});');
if (MUT === 'kissnopw') js = mutate(js, 'a.disabled=!on||raPw===false;', 'a.disabled=!on;');
if (MUT === 'vianoguard') js = mutate(js, 'c&&!c.value.trim()', '0');
if (MUT === 'vianogrey') js = mutate(js, "c.classList.toggle('dim',!v.checked);", '');
if (MUT === 'viadisable') js = mutate(js, "c.classList.toggle('dim',!v.checked);", "c.disabled=!v.checked;");
if (MUT === 'viafocusgone') js = mutate(js, 'c.focus();', '');
if (MUT === 'kissauthkeep') js = mutate(js, 'if(a.disabled&&raPw===false)a.checked=false;', '');
if (MUT === 'noariaexp') js = mutate(js, "t.setAttribute('aria-expanded',", "t.setAttribute('data-x',");
if (MUT) console.log('NOTE mutation active: ' + MUT);

const calls = [];
let fail = {}, passwdReply = null, webReply = null;
let status = { on: 0, pw: 0, lock: 0, lockS: 0 };
let timers = [], now = 0;
function runTimers(ms) { now += ms; const due = timers.filter((t) => t.at <= now); timers = timers.filter((t) => t.at > now); due.forEach((t) => t.fn()); }

const vc = new VirtualConsole();
vc.on('jsdomError', (e) => { console.log('JSDOM ERROR ' + e.message); failures++; });
const dom = new JSDOM('<!doctype html><body><div id="content_inner">' + html + '</div></body>', { runScripts: 'outside-only', virtualConsole: vc });
const w = dom.window;
w.setTimeout = (fn, ms) => { timers.push({ fn, at: now + ms, id: timers.length + 1 }); return timers.length; };
w.clearTimeout = (id) => { timers = timers.filter((t) => t.id !== id); };
w.fetch = (url, opt) => {
  calls.push({ url, method: (opt && opt.method) || 'GET', body: opt && opt.body });
  const key = url.split('?')[0].replace('/setparam/', '/setparam'), f = fail[key];
  if (f === 'net') return Promise.reject(new TypeError('Failed to fetch'));
  if (f === 401 || f === 403) return Promise.resolve({ status: f, ok: false, json: () => Promise.resolve({}) });
  if (f === 'nojson') return Promise.resolve({ status: 200, ok: true, json: () => Promise.reject(new SyntaxError('Unexpected token')) });
  let j = {};
  if (url === '/rmstatus') j = status;
  else if (url === '/rmpasswd') {
    if (passwdReply) j = passwdReply;
    else if (opt.body.indexOf('act=set') === 0) { status.pw = 1; j = { ok: true }; }
    else if (opt.body === 'act=clear') { status.pw = 0; status.on = 0; j = { ok: true }; }
  } else if (url === '/rmwebpwd') { j = webReply || { ok: true };
  } else if (url.indexOf('/setparam/?rm=') === 0) { status.on = url.endsWith('on') ? 1 : 0; j = { returncode: 0 }; }
  return Promise.resolve({ status: 200, json: () => Promise.resolve(j) });
};
w.eval("var cpage='setup';");
w.eval(sc);
w.eval(js);
w.eval('var mcRenderQueue=function(){},mcRenderHistory=function(){},rmPageInit=function(){},rmPageLeave=function(){};');
w.eval(lp);
const $ = (i) => w.document.getElementById(i);
// the repeat field ra_pw2 comes from the page markup (checked below); a fixture copy keeps the other cases running if it is missing
if (!$('ra_pw2')) w.document.body.insertAdjacentHTML('beforeend', '<input type="password" id="ra_pw2">');
const rapw = (v) => { $('ra_pw').value = v; $('ra_pw2').value = v; };
const flush = () => new Promise((r) => setImmediate(r));
async function settle() { for (let i = 0; i < 6; i++) await flush(); }

(async () => {
  check('card title External Interfaces, no Remote Admin card', /<label class="cardlabel">External Interfaces<\/label>/.test(html) && !/Remote Admin/.test(html));
  check('A.3 card description and head text', html.includes('<span>Open this for the node password and the interfaces it protects.</span>') && html.includes('This sets the password used to access App Link (LAN port 8002), Net Console (LAN port 2323), KISS (LAN port 8001, with KISS Auth on) and RM1 LoRa remote management.'));
  check('A.3 RM switch label', html.includes('<label for="ra_on">RM1 LoRa remote management</label>') && !/Enable remote management/.test(html));
  check('A.3 order: New password + Clear, Repeat + check mark (aria-label), message, RM', html.indexOf('id="ra_clr"') > html.indexOf('id="ra_pw"') && html.indexOf('id="ra_clr"') < html.indexOf('id="ra_pw2"') && html.indexOf('id="ra_set"') > html.indexOf('id="ra_pw2"') && html.indexOf('id="ra_msg"') > html.indexOf('id="ra_set"') && html.indexOf('id="ra_on"') > html.indexOf('id="ra_msg"') && /id="ra_set"[^>]*><i class="btncheckmark" role="img" aria-label="[^"]+"><\/i><\/button>/.test(html));
  check('A.4 no status lines ra_st / wp_st', !$('ra_st') && !$('wp_st') && !/ra_st|wp_st/.test(html));
  check('handlers wired', ['raOn()', 'raSet()', 'raClr()'].every((h) => html.indexOf('="' + h + '"') >= 0));
  // WEB-UI-02: the inline style="grid-column:1/-1" became the shared class .hint; the full-width row is now proved by that class in the shipped mc.css
  const hintRule = (ASSETS.MC_CSS.match(/(?:^|\n)\.hint\s*\{([^}]*)\}/) || [])[1] || '';
  check('N1 hint sits in its own full-width row, not in the narrow middle column', /id="ra_hint"[^>]*class="hint"/.test(html) && /grid-column:\s*1\/-1/.test(hintRule) && !/<label for="ra_on">Remote management<\/label><span id="ra_hint"/.test(html), hintRule);

  const shown = (id) => w.getComputedStyle($(id)).display !== 'none';
  check('empty hint and message rows take no space (no gap above the note)', !shown('ra_hint') && !shown('ra_msg'), shown('ra_hint') + '|' + shown('ra_msg'));
  w.raSt(); await settle();
  check('the hint row shows once it has text', shown('ra_hint'));
  check('toggle disabled without password', $('ra_on').disabled === true);
  check('hint without password', $('ra_hint').textContent === 'Set a password first, then switch remote management on.');
  check('no password: placeholders New password / Repeat', $('ra_pw').placeholder === 'New password' && $('ra_pw2').placeholder === 'Repeat');

  // invalid password: error shown, no request
  let n = calls.length;
  rapw('');
  w.raSet(); await settle();
  check('both fields empty: Nothing to set., no request', $('ra_msg').textContent === 'Nothing to set.' && calls.length === n);
  $('ra_pw').value = ''; $('ra_pw2').value = 'x'; w.raSet(); await settle();
  check('empty password with a repeat: error shown', $('ra_msg').textContent === 'Enter a password.');
  rapw('x'.repeat(15));
  w.raSet(); await settle();
  check('15 chars: error shown', /at most 14/.test($('ra_msg').textContent));
  check('invalid password sends no request', calls.length === n, JSON.stringify(calls.slice(n)));

  // Set
  rapw('geheim&1');
  w.raSet(); await settle();
  const setc = calls.find((c) => c.url.indexOf('/rmpasswd') === 0 && c.body && c.body.indexOf('act=set') === 0);
  check('Set posts act=set with password in body', !!setc && setc.method === 'POST' && setc.body === 'act=set&pw=geheim%261', JSON.stringify(setc));
  check('password not in any URL', calls.every((c) => c.url.indexOf('geheim') < 0 && c.url.indexOf('pw=') < 0), JSON.stringify(calls.map((c) => c.url)));
  check('Set shows success', $('ra_msg').textContent === 'Password set.');
  check('password field cleared', $('ra_pw').value === '');
  check('toggle enabled after Set', $('ra_on').disabled === false);
  check('after Set the placeholders are ***** (from /rmstatus), fields empty', $('ra_pw').placeholder === '*****' && $('ra_pw2').placeholder === '*****' && $('ra_pw').value === '' && $('ra_pw2').value === '');
  check('hint gone after Set', $('ra_hint').textContent === '');

  // toggle
  $('ra_on').checked = true;
  w.raOn();
  await settle();
  check('toggle sends /setparam/?rm=on', calls.some((c) => c.url === '/setparam/?rm=on'));
  check('toggle shows result', $('ra_msg').textContent === 'Remote management is on.' && $('ra_on').checked === true);

  // Clear needs confirm
  n = calls.length;
  w.raClr(); await settle();
  check('first Clear click sends nothing', !calls.slice(n).some((c) => c.url === '/rmpasswd'), JSON.stringify(calls.slice(n)));
  check('first Clear click arms with hint', /Really/.test($('ra_clr').textContent) && /Clear the password/.test($('ra_msg').textContent));
  runTimers(4001);
  check('arm times out', $('ra_clr').textContent === 'Clear');
  w.raClr(); w.raClr(); await settle();
  const clr = calls.slice(n).filter((c) => c.url === '/rmpasswd');
  check('second Clear click posts act=clear', clr.length === 1 && clr[0].body === 'act=clear', JSON.stringify(clr));
  check('Clear shows success', /Password cleared/.test($('ra_msg').textContent));
  check('after Clear: toggle disabled and off, placeholders back to the field names', $('ra_on').disabled === true && $('ra_on').checked === false && $('ra_pw').placeholder === 'New password' && $('ra_pw2').placeholder === 'Repeat');
  check('no leaked timers', timers.length === 0, String(timers.length));

  // N2: Set disarms an armed Clear
  w.raClr(); await settle();
  check('N2 armed Clear before Set', /Really/.test($('ra_clr').textContent));
  rapw('neu');
  n = calls.length;
  w.raSet(); await settle();
  check('N2 Set disarms Clear: label back, no leaked timer', $('ra_clr').textContent === 'Clear' && timers.length === 0, $('ra_clr').textContent + '|' + timers.length);
  w.raClr(); await settle();
  check('N2 the next Clear click arms again, sends no act=clear', !calls.slice(n).some((c) => c.body === 'act=clear') && /Really/.test($('ra_clr').textContent));
  w.pwDis('ra', 1);

  // loadPage hook: showing the setup page fills the card (no inline script runs in the injected fragment)
  {
    const f = w.document.createElement('div'); f.id = 'content_layer'; w.document.body.appendChild(f);
    const page = '<div id="x">' + html + '</div>';
    w.XMLHttpRequest = function () { this.open = function () {}; this.send = function () { this.readyState = 4; this.status = 200; this.responseText = page; this.onreadystatechange(); }; };
    status = { on: 1, pw: 1, lock: 0, lockS: 0 };
    const sender = w.document.createElement('button');
    n = calls.length;
    w.loadPage('setup', sender, false); await settle();
    check('loadPage(setup) calls raSt: /rmstatus is read and the toggle shows the state', calls.slice(n).some((c) => c.url === '/rmstatus') && $('ra_on') && $('ra_on').checked === true && $('ra_pw').placeholder === '*****', JSON.stringify(calls.slice(n)));
    n = calls.length;
    w.loadPage('remote', sender, false); await settle();
    check('loadPage(other page) does not read /rmstatus for the card', !calls.slice(n).some((c) => c.url === '/rmstatus'));
    const src = SRC_TEXT();
    check('loadPage literal carries the raSt hook', src.includes("if(page=='setup'&&typeof raSt=='function')raSt();"));
    // WEB-TX-01: a cut (chunked, incomplete) or refused page response must not leave the spinner running.
    // XHR reports a cut chunked body as readyState 4 with status 0.
    const MSG = 'Node did not answer completely. Please reload.';
    for (const st of [0, 404, 500]) {
      w.XMLHttpRequest = function () { this.open = function () {}; this.send = function () { this.readyState = 4; this.status = st; this.responseText = ''; this.onreadystatechange(); }; };
      w.loadPage('info', sender, true); await settle();
      check('loadPage with status ' + st + ' replaces the spinner by the incomplete-page message', f.textContent === MSG && !f.querySelector('.loader'), f.innerHTML);
    }
    w.XMLHttpRequest = function () { this.open = function () {}; this.send = function () { this.readyState = 4; this.status = 0; this.responseText = ''; this.onreadystatechange(); }; };
    f.innerHTML = '<p>good table</p>';
    w.loadPage('mheard', sender, false); await settle();
    check('a failed background refresh keeps the page on screen', f.textContent === 'good table', f.innerHTML);
    w.XMLHttpRequest = function () { this.open = function () {}; this.send = function () { this.readyState = 3; this.status = 200; this.responseText = 'part'; this.onreadystatechange(); }; };
    w.loadPage('info', sender, true); await settle();
    check('loadPage keeps the spinner while the response is still arriving (readyState 3)', !!f.querySelector('.loader') && f.textContent !== MSG, f.innerHTML);
    w.XMLHttpRequest = function () { this.open = function () {}; this.send = function () { this.readyState = 4; this.status = 200; this.responseText = '<p>ok</p>'; this.onreadystatechange(); }; };
    w.loadPage('info', sender, true); await settle();
    check('loadPage with status 200 shows the page, not the message', f.innerHTML === '<p>ok</p>', f.innerHTML);
  }

  // WEB-UI-02: repeat field of the node password
  {
    check('RA card has the repeat field ra_pw2 (password input)', /id="ra_pw2"/.test(html) && $('ra_pw2').type === 'password');
    const n0 = calls.length;
    $('ra_pw').value = 'abc1'; $('ra_pw2').value = 'abc2'; w.raSet(); await settle();
    check('RA repeat mismatch refused: same sentence as WP, no request, red', calls.length === n0 && $('ra_msg').textContent === 'The two entries do not match.' && $('ra_msg').style.color === 'var(--mcred)', $('ra_msg').textContent);
    check('RA mismatch keeps the typed fields', $('ra_pw').value === 'abc1');
    rapw('');
  }

  // WEB-UI-02: KISS card greying and the node-password signal; Via row guard (fixture ids = setparam names)
  {
    const setv = [], alerts = [];
    w.setvalue = (k, v) => { setv.push(k + '=' + v); };
    w.alert = (m) => { alerts.push(m); };
    const sw = (id, on, dis, pre) => (pre || '') + '<input type="checkbox" role="switch" id="' + id + '"' + (on ? ' checked' : '') + (dis ? ' disabled' : '') + '>';
    w.document.body.insertAdjacentHTML('beforeend', '<div id="fx">' + sw('kiss', 1) + sw('kisstx', 1) + sw('kissmeta', 0) + sw('kissauth', 0, 1) + '<span id="kissauth_pw">Set a node password first.</span>' + sw('via', 0) + '<input type="text" id="viacall" value=""></div>');
    // jsdom runs no inline handlers here: wire what the inline onchange does (setvalue(this.id, on|off)) as a target-phase listener
    w.document.querySelectorAll('#fx input[role=switch]').forEach((e) => e.addEventListener('change', () => w.setvalue(e.id, e.checked ? 'on' : 'off', false)));
    const dis = (id) => $(id).disabled;
    const flip = (id, on) => { $(id).checked = on; $(id).dispatchEvent(new w.Event('change', { bubbles: true })); };
    status = { on: 0, pw: 0, lock: 0, lockS: 0 };
    w.raSt(); await settle();
    check('KISS on, no node password: tx/meta enabled, kissauth disabled, hint shown', !dis('kisstx') && !dis('kissmeta') && dis('kissauth') && !$('kissauth_pw').hidden, [dis('kisstx'), dis('kissmeta'), dis('kissauth'), $('kissauth_pw').hidden].join());
    status = { on: 0, pw: 1, lock: 0, lockS: 0 };
    w.raSt(); await settle();
    check('KISS on, node password set: kissauth enabled, hint hidden', !dis('kissauth') && $('kissauth_pw').hidden);
    setv.length = 0;
    flip('kiss', false);
    check('kiss off disables kisstx, kissmeta and kissauth, request still sent', dis('kisstx') && dis('kissmeta') && dis('kissauth') && setv.join() === 'kiss=off', setv.join());
    flip('kiss', true);
    check('kiss on enables kisstx/kissmeta and (password set) kissauth', !dis('kisstx') && !dis('kissmeta') && !dis('kissauth') && setv.join() === 'kiss=off,kiss=on', setv.join());
    // clearing the password through the card greys kissauth again
    w.raClr(); w.raClr(); await settle();
    check('after Clear of the node password kissauth is disabled and the hint is back', dis('kissauth') && !$('kissauth_pw').hidden && !dis('kisstx'));
    $('kissauth').checked = true; w.kissSync();
    check('no node password: kissauth is also switched off (server turns KISS auth off when the password is cleared)', $('kissauth').checked === false && dis('kissauth'));
    flip('kiss', false); flip('kiss', true);
    check('kiss off/on with no password keeps kissauth disabled', dis('kissauth') && !dis('kisstx'));
    rapw('neu1'); w.raSet(); await settle();
    check('after Set of the node password kissauth is enabled', !dis('kissauth') && $('kissauth_pw').hidden);
    status = { on: 0, pw: 1, lock: 0, lockS: 0 };

    // Via row: #viacall is never disabled (a disabled field cannot be typed into, so via could never be switched on); dimmed + aria-disabled only
    setv.length = 0;
    w.viaSync();
    check('via off dims viacall (class dim, aria-disabled) but leaves it editable', !dis('viacall') && $('viacall').classList.contains('dim') && $('viacall').getAttribute('aria-disabled') === 'true');
    $('viacall').value = '  ';
    flip('via', true);
    // operator 2026-12-13: the refusal is a dialog in the Via warning style (mcDlg), not a browser alert
    const vdlg = w.document.querySelector('[role=dialog],[role=alertdialog]');
    check('via on with empty (blank) viacall is refused: no request, switch back off, reason shown', setv.length === 0 && $('via').checked === false && alerts.length === 0 && !!vdlg && /via call sign/i.test(vdlg.textContent), setv.join() + '|' + alerts.join() + '|' + (vdlg && vdlg.textContent));
    if (vdlg) [...vdlg.querySelectorAll('button')].find((b) => b.textContent === 'OK').click();
    check('after the refusal (OK) #viacall is editable (not disabled) and focused', !w.document.querySelector('[role=dialog],[role=alertdialog]') && !dis('viacall') && w.document.activeElement === $('viacall'), 'disabled=' + dis('viacall') + ' active=' + (w.document.activeElement && w.document.activeElement.id));
    $('viacall').value = 'DK5EN-12';
    flip('via', true);
    check('via on with a call sign is sent, undims viacall', setv.join() === 'via=on' && $('via').checked === true && !dis('viacall') && !$('viacall').classList.contains('dim') && $('viacall').getAttribute('aria-disabled') === 'false', setv.join());
    flip('via', false);
    check('via off is sent and dims viacall again (still editable)', setv.join() === 'via=on,via=off' && !dis('viacall') && $('viacall').classList.contains('dim'), setv.join());

    // card toggle keeps aria-expanded on the .cardtoggle button in sync (BITV)
    const ls = {}; Object.defineProperty(w, 'localStorage', { configurable: true, value: { getItem: (k) => (k in ls ? ls[k] : null), setItem: (k, v) => { ls[k] = String(v); }, removeItem: (k) => { delete ls[k]; } } });
    let cl = w.document.getElementById('content_layer'); if (!cl) { cl = w.document.createElement('div'); cl.id = 'content_layer'; w.document.body.appendChild(cl); }
    cl.insertAdjacentHTML('beforeend', '<div id="cfx"><div class="collapsablecard" id="cfx1"><label class="cardlabel">Via</label><button type="button" class="cardtoggle" aria-expanded="false" onclick="togglecard(this);"><i></i></button><div>x</div></div></div>');
    const ct = w.document.querySelector('#cfx1 .cardtoggle');
    w.togglecard(ct);
    check('togglecard opens: aria-expanded=true', $('cfx1').classList.contains('cardopen') && ct.getAttribute('aria-expanded') === 'true', ct.getAttribute('aria-expanded'));
    w.togglecard(ct);
    check('togglecard closes: aria-expanded=false', !$('cfx1').classList.contains('cardopen') && ct.getAttribute('aria-expanded') === 'false', ct.getAttribute('aria-expanded'));
    w.togglecard(ct); $('cfx1').classList.remove('cardopen'); ct.setAttribute('aria-expanded', 'false');
    w.mcCardsApply();
    check('mcCardsApply reopens a remembered card and sets aria-expanded=true', $('cfx1').classList.contains('cardopen') && ct.getAttribute('aria-expanded') === 'true', ct.getAttribute('aria-expanded'));
    w.document.getElementById('cfx').remove();
    delete w.localStorage;
    w.document.getElementById('fx').remove();
    delete w.setvalue; delete w.alert;
  }

  // lock text (W1d)
  {
    const stText = async (o) => { status = Object.assign({ on: 0, pw: 1, lock: 0, lockS: 0 }, o); w.raSt(); await settle(); return $('ra_msg').textContent; };
    $('ra_msg').textContent = 'Password set.';
    let t = await stText({ lock: 1, lockS: 42 });
    check('W1d lock does not overwrite a confirmation in ra_msg', t === 'Password set.', t);
    $('ra_msg').textContent = '';
    t = await stText({ lock: 1, lockS: 42 });
    check('W1d lock shows the seconds', /blocked for 42 s after wrong attempts/.test(t), t);
    t = await stText({ lock: 1, lockS: 0 });
    check('W1d lock with 0 s shows "1 s"', /blocked for 1 s after/.test(t), t);
    t = await stText({ lock: 0, lockS: 42 });
    check('W1d lock ended: the lock text is cleared', t === '', t);
    t = await stText({ lock: 0, lockS: 42 });
    check('W1d not locked: no lock text, never "not locked"', !/blocked|not locked/.test(t), t);
    status = { on: 0, pw: 1, lock: 0, lockS: 0 };
  }

  // DRY-02: /rmpasswd refusals
  {
    $('ra_msg').textContent = '';
    passwdReply = { ok: false, err: 'pw', msg: 'Server says: no leading space.' };
    rapw(' bad'); w.raSet(); await settle();
    check('DRY-02 /rmpasswd refusal shows the server msg verbatim', $('ra_msg').textContent === 'Server says: no leading space.', $('ra_msg').textContent);
    passwdReply = { ok: false, err: 'pw' };
    rapw(' bad'); w.raSet(); await settle();
    check('DRY-02 refusal without msg falls back to a generic sentence', $('ra_msg').textContent === 'The request was refused (pw).', $('ra_msg').textContent);
    passwdReply = { ok: false };
    rapw(' bad'); w.raSet(); await settle();
    check('DRY-02 refusal with neither err nor msg is still a sentence', $('ra_msg').textContent === 'The request was refused.', $('ra_msg').textContent);
    passwdReply = null;
  }

  // error paths: failed or unauthorised calls say so
  {
    const LOGIN = 'Log in again to change these settings.', READ = 'Could not read the state of this node. Reload the page.', DNA = 'The node did not answer. Try again.';
    const msg = () => $('ra_msg').textContent, red = () => $('ra_msg').style.color;
    const rs = async (f) => { fail = { '/rmstatus': f }; $('ra_msg').textContent = ''; w.raSt(); await settle(); fail = {}; };
    await rs(401);
    check('/rmstatus 401 shows the log-in sentence, in red', msg() === LOGIN && red() !== '', msg());
    await rs(403);
    check('/rmstatus 403 shows the log-in sentence', msg() === LOGIN, msg());
    await rs('net');
    check('/rmstatus network error shows "Could not read the state"', msg() === READ, msg());
    await rs('nojson');
    check('/rmstatus non-JSON answer shows "Could not read the state"', msg() === READ, msg());
    status = { on: 0, pw: 1, lock: 0, lockS: 0 };
    fail = { '/rmpasswd': 401 }; $('ra_msg').textContent = ''; rapw('abc'); w.raSet(); await settle(); fail = {};
    check('/rmpasswd 401 shows the log-in sentence', msg() === LOGIN, msg());
    fail = { '/rmpasswd': 'net' }; rapw('abc'); w.raSet(); await settle(); fail = {};
    check('/rmpasswd network error shows "did not answer"', msg() === DNA, msg());
    fail = { '/setparam': 401 }; $('ra_on').checked = true; w.raOn(); await settle(); fail = {};
    check('/setparam 401 shows the log-in sentence', msg() === LOGIN, msg());
    fail = { '/setparam': 'net' }; $('ra_on').checked = true; w.raOn(); await settle(); fail = {};
    check('/setparam network error shows "did not answer"', msg() === DNA, msg());
    check('error paths leave no timers', timers.length === 0, String(timers.length));
  }

  { // WEB-PWD-01: Web login password card, apart from External Interfaces
    const wl = (txt) => txt.replace(/\s+/g, ' ');
    check('WP card title Web login password', /<label class="cardlabel">Web login password<\/label>/.test(html));
    check('WP card is a separate card from External Interfaces', (html.match(/class="cardlabel"/g) || []).length === 2 && html.indexOf('Web login password') > html.indexOf('External Interfaces'));
    check('WP text says web page login, not the node password', html.includes('This is the login of this web page. It is not the node password of External Interfaces above.'));
    check('WP handlers wired and own ids', ['wpSet()', 'wpClr()'].every((h) => html.indexOf('="' + h + '"') >= 0) && !!$('wp_pw') && !!$('wp_pw2') && $('wp_pw').id !== 'ra_pw');
    check('WP fields are password inputs', $('wp_pw').type === 'password' && $('wp_pw2').type === 'password');
    let n0 = calls.length;
    $('wp_pw').value = 'abc1'; $('wp_pw2').value = 'abc2'; w.wpSet(); await settle();
    check('WP mismatch blocked client-side, no request', calls.length === n0 && /do not match/.test($('wp_msg').textContent), $('wp_msg').textContent);
    $('wp_pw').value = ''; $('wp_pw2').value = ''; w.wpSet(); await settle();
    check('WP both empty: Nothing to set., no request', calls.length === n0 && $('wp_msg').textContent === 'Nothing to set.');
    $('wp_pw').value = 'x'.repeat(20); $('wp_pw2').value = 'x'.repeat(20); w.wpSet(); await settle();
    check('WP 20 chars blocked', calls.length === n0 && /at most 19/.test($('wp_msg').textContent));
    $('wp_pw').value = 'none'; $('wp_pw2').value = 'none'; w.wpSet(); await settle();
    check('WP "none" blocked', calls.length === n0);
    n0 = calls.length;
    $('wp_pw').value = 'ge&heim 1'; $('wp_pw2').value = 'ge&heim 1'; w.wpSet(); await settle();
    const pc = calls.filter((c) => c.url === '/rmwebpwd');
    check('WP set POSTs /rmwebpwd act=set&pw= with the encoded password in the body', pc.length === 1 && pc[0].method === 'POST' && pc[0].body === 'act=set&pw=ge%26heim%201', JSON.stringify(pc));
    check('WP no password in any URL', calls.every((c) => c.url.indexOf('ge') < 0));
    check('WP fields cleared after set, password not rendered back', $('wp_pw').value === '' && $('wp_pw2').value === '' && w.document.body.innerHTML.indexOf('ge&amp;heim') < 0 && w.document.body.textContent.indexOf('geheim') < 0);
    check('WP placeholder ***** after set, message tells to log in again', $('wp_pw').placeholder === '*****' && $('wp_pw2').placeholder === '*****' && /log in again/.test($('wp_msg').textContent));
    check('WP node password state untouched by the web password', !calls.slice(n0).some((c) => c.url === '/rmpasswd'));
    // reload is scheduled only after a set
    timers = [];
    n0 = calls.length;
    w.wpClr(); await settle();
    check('WP clear first tap only asks, no request', calls.length === n0 && $('wp_clr').textContent === 'Really? tap again' && /Clear the web password/.test($('wp_msg').textContent));
    runTimers(4001);
    check('WP clear confirmation disarms after 4 s', calls.length === n0 && $('wp_clr').textContent === 'Clear' && $('wp_msg').textContent === '');
    w.wpClr(); w.wpClr(); await settle();
    const cc = calls.filter((c) => c.url === '/rmwebpwd');
    check('WP second tap POSTs act=clear', cc.length === 2 && cc[1].body === 'act=clear', JSON.stringify(cc));
    check('WP placeholder New web password after clear', $('wp_pw').placeholder === 'New web password' && $('wp_pw2').placeholder === 'Repeat' && /open without a login/.test($('wp_msg').textContent));
    webReply = { ok: false, err: 'pw', msg: 'The web password needs 1 to 19 plain characters.' };
    $('wp_pw').value = 'okok'; $('wp_pw2').value = 'okok'; w.wpSet(); await settle(); webReply = null;
    check('WP server refusal shows its sentence in red', $('wp_msg').textContent === 'The web password needs 1 to 19 plain characters.' && $('wp_msg').style.color === 'var(--mcred)');
    fail = { '/rmwebpwd': 401 }; $('wp_pw').value = 'okok'; $('wp_pw2').value = 'okok'; w.wpSet(); await settle(); fail = {};
    check('WP network/401 error is reported', $('wp_msg').textContent.length > 0 && $('wp_msg').style.color === 'var(--mcred)');
    timers = [];
    const src = SRC_TEXT();
    check('WP route POST /rmwebpwd dispatches sub_web_passwd behind the same guards', /\{"\/rmwebpwd",\s+NULL,\s+NULL,\s+WRM_POST,\s+WR_WEB_PASSWD,/.test(fs.readFileSync(path.join(__dirname, '..', 'src', 'web_functions', 'web_route.h'), 'utf8')) && /case WR_WEB_PASSWD:[^\n]*\n\s*sub_web_passwd\(web_content_length\);/.test(src));
    check('WP card prints only a ***** placeholder from node_webpwd, no status macros', /webPwSet \? "\*\*\*\*\*" : "New web password"/.test(src) && !/WP_ST_(SET|NOT)/.test(src));
  }

  { // LED-08: setup controls, setparam handlers and info rows (source level; the markup comes from C++ printf calls)
    const wf = SRC_TEXT();
    const ws = fs.readFileSync(process.env.SETUP_SRC || path.join(__dirname, '..', 'src', 'web_functions', 'web_setup.cpp'), 'utf8');
    const fn = (name) => { const a = wf.indexOf('\n' + name); const b = wf.indexOf('\n}\n', a); return a < 0 ? '' : wf.slice(a, b); };
    const setup = fn('void sub_page_setup()'), info = fn('void sub_page_info()');
    check('Setup page no longer carries the Board LED control (it lives on the Pins page, operator 2026-11-07)', !/_create_setup_led_mode_element\("boardled"/.test(setup) && /id=\\"pn_led\\"/.test(wf));
    // WEB-UI-02 slimming item 2 (operator): the Charge LED switch lives only on the Pins page; the setup page shows a hint to it on a node that has the LED
    const setupAll = fs.readFileSync(path.join(__dirname, '..', 'src', 'web_functions', 'web_page_setup.cpp'), 'utf8');
    const pinsAll = fs.readFileSync(path.join(__dirname, '..', 'src', 'web_functions', 'web_page_pins.cpp'), 'utf8');
    check('LED-08 setup page has NO Charge LED switch (chargeled), only the pins hint when fitted; the Pins page keeps pn_chg', !/_create_setup_switch_element\("chargeled"/.test(setupAll) && !/chargeled/.test(setupAll.replace(/\/\/[^\n]*/g, '')) && /if \(ledHw\.charge\)\s*setupPinsHint\("Charge LED"\)/.test(setupAll) && /id=\\"pn_chg\\"/.test(pinsAll) && /pinsChg\('auto'\)/.test(pinsAll));
    check('LED-08 info page: both status rows exist with "not fitted"', /"Board LED: %s<br>"[^;]*"not fitted"/.test(info) && /"Charge LED: %s<br>"[^;]*"not fitted"/.test(info));
    const bat = info.slice(info.indexOf('if (usbOnly)'), info.indexOf('// ---- Station')); // WEB-UI-02: the battery branch ends before the Station section (auto update moved)
    check('LED-08 charge LED status is no longer inside the battery branch', !/Charge/.test(bat) && /USB \(no battery\)/.test(bat), bat.length);
    const lf = fs.readFileSync(path.join(__dirname, '..', 'src', 'loop_functions.cpp'), 'utf8');
    check('LED-08 fitted decision is the shared ledFittedNow() = ledFitted() of board_led.h, charge LED from chargeLedFitted()', /#include "board_led\.h"/.test(wf) && /ledFittedNow\(\)/.test(wf) && !/static LedFitted/.test(wf) && /return ledFitted\(boardPin, neo, true, chargeLedFitted\(\)\)/.test(lf));
    check('LED-08 setparam boardled handler keeps the #if defined(BOARD_LED) || NeoPixel guard (the Pins page posts it)', new RegExp('#if defined\\(BOARD_LED\\) \\|\\| \\(defined\\(LED_PIN\\) && defined\\(LED_PIXEL\\) && LED_PIXEL > 0\\)\\s*\\n\\s*if\\(setupData->paramName\\.equals\\("boardled"\\)\\) \\{   // LED-08').test(ws));
    check('LED-08 setparam boardled issues --board led off|on|steady through commandAction (WEB-LED-01)', /paramName\.equals\("boardled"\)[\s\S]{0,700}"--board led %s"[\s\S]{0,200}commandAction\(message_text/.test(ws) && /equals\("steady"\)/.test(ws) && /equals\("flash"\) \|\| setupData->paramValue\.equals\("on"\)/.test(ws));
    { // WEB-LED-01: render the three-way helper from its printf format and check the stored mode shows as pressed
      const m = /_create_setup_led_mode_element\(const char id\[\][^;{]*\)\n\{([\s\S]*?)\n\}\n/.exec(wf);
      const body = m ? m[1] : '';
      const fmt = /web_client\.printf\("(<button[^\n]*?)",\s*\n/.exec(body);
      const render = (mode) => ['off', 'flash', 'steady'].map((n, i) => { const on = mode === i; return fmt ? fmt[1].replace(/\\"/g, '"').replace(/\\n/g, '').replace('class="mctab%s"', 'class="mctab' + (on ? ' mctab-on' : '') + '"').replace('id="%s_%s"', 'id="boardled_' + n + '"').replace('aria-pressed="%s"', 'aria-pressed="' + (on ? 'true' : 'false') + '"').replace("setvalue('%s','%s',true)", "setvalue('boardled','" + n + "',true)").replace('>%s<', '>' + n + '<') : ''; }).join('');
      const dom = new JSDOM('<div id="c">' + render(2) + '</div>');
      const bt = [...dom.window.document.querySelectorAll('button')];
      check('WEB-LED-01 three-way control renders off/flash/steady buttons', bt.length === 3 && bt.map((b) => b.textContent).join() === 'off,flash,steady', body.length);
      check('WEB-LED-01 stored mode steady is the pressed button', bt.map((b) => b.getAttribute('aria-pressed')).join() === 'false,false,true');
      check('WEB-LED-01 buttons post setparam boardled=off|flash|steady', bt.map((b) => b.getAttribute('onclick')).join('|') === "setvalue('boardled','off',true)|setvalue('boardled','flash',true)|setvalue('boardled','steady',true)");
      const dom2 = new JSDOM('<div id="c">' + render(1) + '</div>');
      check('WEB-LED-01 stored mode flash is the pressed button', [...dom2.window.document.querySelectorAll('button')].map((b) => b.getAttribute('aria-pressed')).join() === 'false,true,false');
      check('WEB-LED-01 info page and getparam report the mode name', /boardLedModeName\(boardLedModeGet\(\)\)/.test(info) && /boardLedModeName\(boardLedModeGet\(\)\)/.test(ws));
    }
    { // WEB-DUP-01: every id the setup page generates is unique (helper first argument = DOM id; literal id="..." too)
      const ids = [...setup.matchAll(/_create_setup_\w+_element\(\s*"([^"]+)"/g)].map((x) => x[1]).concat([...setup.matchAll(/\bid=\\"([\w-]+)\\"/g)].map((x) => x[1]));
      const dups = ids.filter((x, i) => ids.indexOf(x) !== i);
      check('WEB-DUP-01 setup page has no duplicate DOM ids (' + ids.length + ' ids)', ids.length > 20 && dups.length === 0, dups.join());
      check('WEB-DUP-01 ext. UDP IP text field keeps POST name extudpip, switch keeps extudp', /_create_setup_textinput_element\("extudpip", extLabel,[^;]*"extudpip", sizeof\(meshcom_settings\.node_extern\) - 1/.test(setup) && /_create_setup_switch_element\("extudp", "Enable external UDP"/.test(setup));
    }
    { // WEB-LED-02: the three LED buttons carry one width class, the shipped CSS gives it one fixed width
      const body = (/_create_setup_led_mode_element\(const char id\[\][^;{]*\)\n\{([\s\S]*?)\n\}\n/.exec(wf) || [])[1] || '';
      const cls = /class=\\"([^"\\]*)\\" id=\\"%s_%s\\"/.exec(body);
      const css = ASSETS.MC_CSS.replace(/\/\*[\s\S]*?\*\//g, '');
      const rule = /\.mcledgrp\s+\.mcledbtn\s*\{([^}]*)\}/.exec(css);
      check('WEB-LED-02 all three LED buttons share the mcledbtn class (one loop, one format)', !!cls && /\bmcledbtn\b/.test(cls[1]) && /mcledgrp/.test(body), cls && cls[1]);
      check('WEB-LED-02 shipped mc.css gives .mcledbtn one fixed width', !!rule && /(^|;)\s*width:\s*[\d.]+(em|px|rem)/.test(rule[1]) && /box-sizing:\s*border-box/.test(rule[1]), rule && rule[1]);
      check('WEB-LED-02 LED group is one non-wrapping row, left on the pins page (right edge only inside .mcsegrow) and uses no hard colours (dark mode follows the .mctab vars)', /#content_inner \.mcledgrp\s*\{[^}]*flex-wrap:\s*nowrap/.test(css) && !/#content_inner \.mcledgrp\s*\{[^}]*margin-left/.test(css) && !/#[0-9a-f]{3,6}\b/i.test(rule ? rule[1] : '#'));
    }
    check('LED-08 setparam chargeled issues --charge led on|off through commandAction', /paramName\.equals\("chargeled"\)[\s\S]{0,260}"--charge led %s"[\s\S]{0,200}commandAction\(message_text/.test(ws));
    check('LED-08 both parameters can be read back (getparam)', (ws.match(/paramName\.equals\("boardled"\)/g) || []).length === 2 && (ws.match(/paramName\.equals\("chargeled"\)/g) || []).length === 2);
  }

  console.log(failures ? 'FAILED: ' + failures : 'ALL PASS');
  process.exit(failures ? 1 : 0);
})();
