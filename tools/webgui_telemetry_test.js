// TELE-WEB-02: telemetry card script (block TELE-JS of src/web_functions/web/mc.js), offline jsdom test with a fake fetch on /setparam.
// The fixture builds the markup contract the server renders (#telcard data-*, #telpool .telchip, #telrows, #telptime, #teloff, #telsave, #telprev, #telstat).
// Run:   NODE_PATH=$HOME/.cache/meshcom-jsdom/node_modules node tools/webgui_telemetry_test.js
// Mutation check (must FAIL): TELE_MUTATE=noswap|nogap|notrim|nolimit|nolabel|nochars|noptime|twocalls|noenc|noreplace|nounsup|nokey|nousedmsg|oldempty|nodirty|nosavedirty node tools/webgui_telemetry_test.js
const fs = require('fs');
const path = require('path');
const { JSDOM, VirtualConsole } = require('jsdom');

const MC = fs.readFileSync(process.env.MC_JS_SRC || path.join(__dirname, '..', 'src', 'web_functions', 'web', 'mc.js'), 'utf8');
const MUT = process.env.TELE_MUTATE || '';
let failures = 0;
function check(name, cond, detail) {
  console.log((cond ? 'PASS ' : 'FAIL ') + name + (detail !== undefined && !cond ? '  [' + detail + ']' : ''));
  if (!cond) failures++;
}
function mutate(s, from, to) { if (!s.includes(from)) throw new Error('mutation anchor missing: ' + from); return s.replace(from, to); }

const a = MC.indexOf('// TELE-JS-BEGIN'), b = MC.indexOf('// TELE-JS-END');
check('mc.js has the TELE-JS block', a >= 0 && b > a);
let js = a >= 0 && b > a ? MC.slice(a, b) : '';
const sv = (MC.match(/^function setvalue\([^\n]*/m) || [''])[0];
check('mc.js has setvalue()', sv.length > 0);
const edit = (MC.match(/^function mcEditing\(\)[^\n]*/m) || [''])[0];
check('mc.js has mcEditing()', edit.length > 0);
if (MUT === 'noswap') js = mutate(js, 't=telS[i];telS[i]=telS[d.i];telS[d.i]=t;', '');
if (MUT === 'nogap') js = mutate(js, "v.push(s?s.k:'')", 'if(s)v.push(s.k)');
if (MUT === 'notrim') js = mutate(js, 'for(i=0;i<n;i++){s=telS[i];', 'for(i=0;i<5;i++){s=telS[i];');
if (MUT === 'nolimit') js = mutate(js, 'if(telB(x[1])>49)', 'if(0)');
if (MUT === 'nolabel') js = mutate(js, "if(!s.l.trim())r.push(", 'if(0)r.push(');
if (MUT === 'nochars') js = mutate(js, '/[|~{,]/.test(s.l+s.u)', 'false');
if (MUT === 'noptime') js = mutate(js, 't>=5&&t<=120&&t%1==0', 'true');
if (MUT === 'twocalls') js = mutate(js, "'|'+telQ('telptime').value,true);}", "'|'+telQ('telptime').value,true);setvalue('ptime',telQ('telptime').value);}");
if (MUT === 'noenc') js = mutate(js, "setvalue('telemetry',", "setvalue('telemetry',decodeURIComponent('x')+");
if (MUT === 'noreplace') js = mutate(js, 'if(d.k){if(telU(d.k))return;telAdd(i,d.k);}', 'if(d.k){if(telU(d.k)||telS[i])return;telAdd(i,d.k);}');
if (MUT === 'nounsup') js = mutate(js, "(s.x?' (unsupported)':'')", "''");
if (MUT === 'nousedmsg') js = mutate(js, "telSay(k+' is already in channel '+(n+1));", '');
if (MUT === 'oldempty') js = mutate(js, 'empty (tap a value above)', 'empty channel: drop a value here');
if (MUT === 'nodirty') js = mutate(js, 'telQ(\'telrows\').innerHTML=h;telDirty=true;', "telQ('telrows').innerHTML=h;");
if (MUT === 'nosavedirty') js = mutate(js, "telSay('Sending ...');telDirty=false;", "telSay('Sending ...');");
if (MUT === 'nokey') js = mutate(js, "if(ev.key=='Enter'||ev.key==' ')", 'if(ev.key==\'Enter\')');

const KW = [['temp', 'Temp', 'degC'], ['hum', 'Hum', '%'], ['press', 'Press', 'hPa'], ['gasres', 'Gas', 'kOhm', 1], ['batt', 'Batt', 'V'], ['wind', 'Wind', 'km/h']];
const esc = (s) => s.replace(/&/g, '&amp;').replace(/"/g, '&quot;').replace(/</g, '&lt;');
function markup(values, parm, unit, ptime) {
  return '<div id="content_inner"><div class="cardlayout"><div class="collapsablecard cardopen"><div id="telcard" data-values="' + esc(values) + '" data-parm="' + esc(parm) + '" data-unit="' + esc(unit) + '" data-ptime="' + ptime + '">' +
    '<div id="telpool">' + KW.map((k) => '<span class="telchip" data-kw="' + k[0] + '" data-label="' + k[1] + '" data-unit="' + k[2] + '"' + (k[3] ? ' data-off="1"' : '') + '></span>').join('') + '</div>' +
    '<div id="telrows"></div><input id="telptime" type="number" min="5" max="120"><button id="teloff">off</button><button id="telsave">ok</button>' +
    '<pre id="telprev"></pre><div id="telstat" role="status" aria-live="polite"></div></div></div></div></div>';
}

function page(values, parm, unit, ptime, reply) {
  const vc = new VirtualConsole();
  vc.on('jsdomError', (e) => { console.log('jsdomError ' + e.message); failures++; });
  const dom = new JSDOM('<!doctype html><html><body></body></html>', { runScripts: 'dangerously', virtualConsole: vc, url: 'http://node.local/' });
  const w = dom.window;
  w.reqs = []; w.alerts = [];
  w.fetch = (u) => { w.reqs.push(u); return Promise.resolve({ json: () => Promise.resolve(reply || { returncode: 0 }) }); };
  w.alert = () => { throw new Error('browser alert() used; the page uses mcAlert'); };
  w.mcAlert = (t, m) => w.alerts.push(m);   // the page dialog of mc.js (MCDLG-JS); text, not title
  w.eval('var cpage="setup",csender="";function loadPage(){window.reloads=(window.reloads||0)+1;}');
  w.eval(sv); w.eval(edit); w.eval(js);
  w.document.body.innerHTML = markup(values, parm, unit, ptime);
  w.telInit();
  const d = w.document;
  const P = {
    w, d,
    chip: (k) => d.querySelector('.telchip[data-kw="' + k + '"]'),
    row: (i) => d.querySelector('.telrow[data-i="' + i + '"]'),
    inp: (i, f) => d.querySelector('.telrow[data-i="' + i + '"] input[data-f="' + f + '"]'),
    ev: (el, t, key) => { const e = new w.Event(t, { bubbles: true, cancelable: true }); if (key) e.key = key; el.dispatchEvent(e); },
    type: (el, v) => { el.value = v; P.ev(el, 'input'); },
    status: () => d.getElementById('telstat').textContent,
    prev: () => d.getElementById('telprev').textContent,
    kws: () => [0, 1, 2, 3, 4].map((i) => { const s = P.row(i).querySelector('span'); return P.row(i).querySelector('input') ? s.textContent : ''; }),
    save: () => d.getElementById('telsave').click(),
    editing: () => w.eval('mcEditing()'),
  };
  P.drag = (src, dst) => { P.ev(src, 'dragstart'); P.ev(dst, 'dragover'); P.ev(dst, 'drop'); };
  return P;
}
const J = (x) => JSON.stringify(x);

// preselect
let P = page('temp,,press', 'Temp,,Press', 'degC,,hPa', 20);
check('preselect: slots by position, gap kept', J(P.kws()) === J(['temp', '', 'press', '', '']), J(P.kws()));
check('preselect: label and unit from PARM/UNIT', P.inp(2, 'l').value === 'Press' && P.inp(2, 'u').value === 'hPa');
check('preselect: interval', P.d.getElementById('telptime').value === '20');
check('preselect: used chips greyed, free chips draggable', P.chip('temp').classList.contains('teldis') && !P.chip('hum').classList.contains('teldis') && P.chip('hum').draggable === true && P.chip('temp').draggable === false);
check('chip text carries keyword and unit; sensor off suffix', P.chip('hum').textContent === 'hum %' && /sensor off/.test(P.chip('gasres').textContent), P.chip('gasres').textContent);
check('preview shows the three lists with byte counts', /--values temp,,press {3}\(11\/49 bytes\)/.test(P.prev()) && /--parm Temp,,Press {3}\(11\/49 bytes\)/.test(P.prev()) && /--unit degC,,hPa {3}\(9\/49 bytes\)/.test(P.prev()) && /--ptime 20/.test(P.prev()), P.prev());
for (const v of ['none', '', 'T:1,2']) { const q = page(v, 'x', 'y', 15); check('preselect "' + v + '": all rows empty', J(q.kws()) === J(['', '', '', '', '']) && /--values none/.test(q.prev())); }
P = page('temp,foo', 'A,B', 'u,v', 15);
check('unsupported keyword shown as "foo (unsupported)"', /foo \(unsupported\)/.test(P.row(1).textContent) && P.inp(1, 'l').value === 'B', P.row(1).textContent);
P = page('temp,hum', 'none', 'none', 15);
check('stored PARM none: defaults from the chips', P.inp(1, 'l').value === 'Hum' && P.inp(1, 'u').value === '%');

// drag and keyboard add
P = page('none', 'none', 'none', 15);
P.drag(P.chip('hum'), P.row(2));
check('drag chip onto a row 3 fills it with defaults, gap stays', J(P.kws()) === J(['', '', 'hum', '', '']) && P.inp(2, 'l').value === 'Hum', J(P.kws()));
check('the chip is greyed after the drop and ignores a second drop', P.chip('hum').classList.contains('teldis') && (P.drag(P.chip('hum'), P.row(4)), P.kws()[4] === ''));
P.drag(P.chip('press'), P.row(2));
check('drag chip onto a used row replaces it, replaced chip is free again', P.kws()[2] === 'press' && !P.chip('hum').classList.contains('teldis'), J(P.kws()));
P.ev(P.chip('temp'), 'keydown', 'Enter');
check('Enter on a chip adds to the first free row', P.kws()[0] === 'temp', J(P.kws()));
P.ev(P.chip('hum'), 'keydown', ' ');
check('Space on a chip adds to the next free row', P.kws()[1] === 'hum', J(P.kws()));
check('empty row reads "empty (tap a value above)"', /^empty \(tap a value above\)$/.test(P.row(3).querySelector('span').textContent), P.row(3).textContent);
P.ev(P.chip('hum'), 'keydown', 'Enter');
check('Enter on an already used chip says which channel holds it (and adds nothing)', P.status() === 'hum is already in channel 2' && J(P.kws()) === J(['temp', 'hum', 'press', '', '']), P.status() + ' ' + J(P.kws()));
P.chip('temp').click();
check('tap on an already used chip says which channel holds it', P.status() === 'temp is already in channel 1', P.status());
P.ev(P.chip('batt'), 'keydown', 'Enter'); P.ev(P.chip('wind'), 'keydown', 'Enter');
P.ev(P.chip('gasres'), 'keydown', 'Enter');
check('all five rows in use: a sixth value is refused with a message', /All 5 channels are in use/.test(P.status()) && !P.chip('gasres').classList.contains('teldis'), P.status());

// swap, move, remove
P.drag(P.row(0), P.row(1));
check('drag row onto row swaps them', P.kws()[0] === 'hum' && P.kws()[1] === 'temp', J(P.kws()));
P.d.querySelector('.telrow[data-i="1"] [data-a="down"]').click();
check('down button moves the row; focus stays on its down button', P.kws()[2] === 'temp' && P.d.activeElement === P.d.querySelector('.telrow[data-i="2"] [data-a="down"]'), J(P.kws()) + ' focus=' + (P.d.activeElement && P.d.activeElement.outerHTML));
P.d.querySelector('.telrow[data-i="2"] [data-a="up"]').click();
check('up button moves back', P.kws()[1] === 'temp', J(P.kws()));
check('every row control has an aria-label naming the channel', [...P.d.querySelectorAll('.telrow input,.telrow button')].every((e) => /channel \d/i.test(e.getAttribute('aria-label') || '')));
P.d.querySelector('.telrow[data-i="3"] [data-a="rm"]').click();
check('remove button empties the row', P.kws()[3] === '', J(P.kws()));
P.drag(P.row(4), P.d.getElementById('telpool'));
check('drag row onto the pool removes it', P.kws()[4] === '' && !P.chip('wind').classList.contains('teldis'), J(P.kws()));

// gap kept, trailing dropped, preview
P = page('none', 'none', 'none', 15);
P.drag(P.chip('temp'), P.row(0)); P.drag(P.chip('press'), P.row(2)); P.drag(P.chip('hum'), P.row(4));
P.d.querySelector('.telrow[data-i="4"] [data-a="rm"]').click();
check('trailing empty rows are dropped, the gap stays in all three lists', /--values temp,,press {3}\(11\/49/.test(P.prev()) && /--parm Temp,,Press/.test(P.prev()) && /--unit degC,,hPa/.test(P.prev()), P.prev());
P.type(P.inp(0, 'l'), 'Aussen'); P.type(P.inp(0, 'u'), ' C ');
check('typing updates the preview, label and unit are trimmed', /--parm Aussen,,Press {3}\(13\/49/.test(P.prev()) && /--unit C,,hPa {3}\(6\/49/.test(P.prev()), P.prev());
check('label and unit inputs carry maxlength 7', P.inp(0, 'l').maxLength === 7 && P.inp(0, 'u').maxLength === 7);

// refusals: no request
function refuse(name, setup, re) {
  const q = page('none', 'none', 'none', 15);
  q.drag(q.chip('temp'), q.row(0)); setup(q); q.save();
  check('refusal: ' + name, q.w.reqs.length === 0 && re.test(q.status()), q.w.reqs.length + ' reqs, status=' + q.status());
}
refuse('empty label in a used row', (q) => q.type(q.inp(0, 'l'), ' '), /channel 1: label is empty/);
for (const c of ['|', '~', '{', ',']) refuse('"' + c + '" in the label', (q) => q.type(q.inp(0, 'l'), 'a' + c + 'b'), /no \| ~ \{ or comma/);
refuse('"|" in the unit', (q) => q.type(q.inp(0, 'u'), 'a|b'), /channel 1: no/);
for (const t of ['4', '121', '', '15.5']) refuse('interval "' + t + '"', (q) => q.type(q.d.getElementById('telptime'), t), /interval must be 5 to 120/);
refuse('PARM over 49 bytes', (q) => { ['hum', 'press', 'batt', 'wind'].forEach((k) => q.ev(q.chip(k), 'keydown', 'Enter')); q.d.querySelectorAll('input[data-f="l"]').forEach((x) => q.type(x, 'abcdefghijkl')); }, /PARM is longer than 49 bytes/);

// save: one request, encoded
P = page('none', 'none', 'none', 15);
P.drag(P.chip('temp'), P.row(0)); P.drag(P.chip('press'), P.row(2)); P.type(P.inp(2, 'l'), 'Druck');
P.type(P.d.getElementById('telptime'), '30');
P.save();
check('save sends exactly one request', P.w.reqs.length === 1, J(P.w.reqs));
const want = '/setparam/?telemetry=' + encodeURIComponent('temp,,press|Temp,,Druck|degC,,hPa|30');
check('the request is /setparam/?telemetry= with the encoded values|parm|unit|ptime', P.w.reqs[0] === want, P.w.reqs[0] + ' vs ' + want);
check('the request holds no other parameter', !/ptime=|values=|parm=/.test(P.w.reqs[0]));

// off
P = page('temp,hum', 'Temp,Hum', 'degC,%', 15);
P.d.getElementById('teloff').click();
check('Telemetry off clears all rows and the preview says none', J(P.kws()) === J(['', '', '', '', '']) && /--values none/.test(P.prev()));
P.save();
check('save after off sends none|none|none|ptime', P.w.reqs.length === 1 && P.w.reqs[0] === '/setparam/?telemetry=' + encodeURIComponent('none|none|none|15'), J(P.w.reqs));

// WX card review 2026-12-13 (MUST 2): the refresh hold keys on unsaved edits (telDirty), not on "card open"
P = page('temp,hum', 'Temp,Hum', 'degC,%', 15);
check('open card, nothing edited: mcEditing() is false (the 30 s refresh runs); the interval field alone is no edit', P.editing() === false);
P.d.querySelector('.telrow[data-i="1"] [data-a="rm"]').click();
check('removing a channel holds the refresh', P.editing() === true);
P = page('temp', 'Temp', 'degC', 15);
P.ev(P.chip('hum'), 'keydown', 'Enter');
check('adding a channel holds the refresh', P.editing() === true);
P = page('temp', 'Temp', 'degC', 15);
P.drag(P.chip('hum'), P.row(3));
check('a drag holds the refresh', P.editing() === true);
P = page('temp', 'Temp', 'degC', 15);
P.type(P.inp(0, 'l'), 'Aussen');
check('typing a label holds the refresh', P.editing() === true);
P = page('temp', 'Temp', 'degC', 15);
P.d.getElementById('telptime').value = '30'; P.ev(P.d.getElementById('telptime'), 'input');
check('changing the interval holds the refresh', P.editing() === true);
P = page('temp', 'Temp', 'degC', 15);
P.d.getElementById('teloff').click();
check('Telemetry off holds the refresh', P.editing() === true);
P.save();
check('after the save the hold is released', P.editing() === false);
P = page('temp', 'Temp', 'degC', 15);
P.type(P.inp(0, 'l'), ' ');
P.save();
check('a refused save (client check) keeps the hold', P.editing() === true);

// server refusal shows why
P = page('temp', 'Temp', 'degC', 15, { returncode: 1, why: 'PARM: longer than 49 bytes' });
P.save();
setTimeout(() => {
  check('a server refusal shows why', P.w.alerts.length === 1 && /Value could not be set: PARM: longer than 49 bytes/.test(P.w.alerts[0]), J(P.w.alerts));
  console.log(failures ? failures + ' FAILED' : 'ALL PASS');
  process.exit(failures ? 1 : 0);
}, 50);
