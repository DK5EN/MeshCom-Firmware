// APRSWX-WEB: configurator and preview of the card "Weather to APRS-IS over Wi-Fi" (block APRSWX-JS of src/web_functions/web/mc.js),
// offline jsdom test with a fake fetch on /aprswxpreview and /setparam. The fixture builds the markup contract web_page_setup.cpp renders.
// Run:   NODE_PATH=$HOME/.cache/meshcom-jsdom/node_modules node tools/webgui_aprswx_test.js
// Mutation check (must FAIL): APRSWX_MUTATE=norm|nochk|noorder|noreplace|gustfree|nofit|nokey|nodata|nomiss|noenc|nooff|nodirty|nostatus|nofocus|nogrey|nowhy|noswitch|nodis|nokeep|noage|renew node tools/webgui_aprswx_test.js
const fs = require('fs');
const path = require('path');
const { JSDOM, VirtualConsole } = require('jsdom');

const MC = fs.readFileSync(process.env.MC_JS_SRC || path.join(__dirname, '..', 'src', 'web_functions', 'web', 'mc.js'), 'utf8');
const MUT = process.env.APRSWX_MUTATE || '';
let failures = 0;
function check(name, cond, detail) {
  console.log((cond ? 'PASS ' : 'FAIL ') + name + (detail !== undefined && !cond ? '  [' + detail + ']' : ''));
  if (!cond) failures++;
}
function mutate(s, from, to) { if (!s.includes(from)) throw new Error('mutation anchor missing: ' + from); return s.replace(from, to); }
const wait = (ms) => new Promise((r) => setTimeout(r, ms));

const a = MC.indexOf('// APRSWX-JS-BEGIN'), b = MC.indexOf('// APRSWX-JS-END');
check('mc.js has the APRSWX-JS block', a >= 0 && b > a);
let js = a >= 0 && b > a ? MC.slice(a, b) : '';
const sv = (MC.match(/^function setvalue\([^\n]*/m) || [''])[0];
check('mc.js has setvalue()', sv.length > 0);
const cards = (MC.match(/^function mcCardsApply\(\)[^\n]*/m) || [''])[0];
check('mcCardsApply() starts awxInit()', /awxInit/.test(cards));
const edit = (MC.match(/^function mcEditing\(\)[^\n]*/m) || [''])[0];
check('mcEditing() holds the refresh only while unsaved (telDirty / awxDirty), not while the card is open', /telDirty/.test(edit) && /awxDirty/.test(edit) && !/cardopen/.test(edit));
if (MUT === 'norm') js = mutate(js, "if(r=='wind')awxS.gust='';", '');
if (MUT === 'nochk') js = mutate(js, 'if(!awxS.temp&&!awxS.hum&&!awxS.press){', 'if(0){');
if (MUT === 'noorder') js = mutate(js, "['wind','gust','temp','rain','hum','press']", "['press','hum','rain','temp','gust','wind']");
if (MUT === 'noreplace') js = mutate(js, 'awxS[r]=k;awxDirty=true;awxR();awxSay', 'if(awxS[r])return;awxS[r]=k;awxDirty=true;awxR();awxSay');
if (MUT === 'gustfree') js = mutate(js, "if(r=='gust'&&!awxS.wind){awxSay('gust needs wind; place wind first.',1);return;}", '');
if (MUT === 'nofit') js = mutate(js, 'if(awxRow(d)!=r){', 'if(0){');
if (MUT === 'nokey') js = mutate(js, "if(ev.key=='Enter'||ev.key==' ')", "if(ev.key=='Enter')");
if (MUT === 'nodata') js = mutate(js, 'awxSet(c.dataset.fields);', "awxSet('hum');");
if (MUT === 'nomiss') js = mutate(js, "m.textContent=ms?'Not sent: '+j.missing:'';", "m.textContent='';");
if (MUT === 'noenc') js = mutate(js, "setvalue('aprswxfields',v,false)", "setvalue('aprswxfields',v+'&x=1',false)");
if (MUT === 'nodirty') js = mutate(js, "awxS[r]='';awxDirty=true;", "awxS[r]='';");
if (MUT === 'nostatus') js = mutate(js, "'Saved.'", "''");
if (MUT === 'nofocus') js = mutate(js, 'awxRm(r.dataset.r);awxFocus();', 'awxRm(r.dataset.r);');
if (MUT === 'nogrey') js = mutate(js, 'if(!v&&!awxHave(r))', 'if(!r[2])');
if (MUT === 'nowhy') js = mutate(js, "'Not sent: '+j.why", "''+j.why");
if (MUT === 'noswitch') js = mutate(js, "if(sw)sw.addEventListener('change',function(){awxSendSay('');awxPrevSoon();});", '');
if (MUT === 'nodis') js = mutate(js, "awxQ('awxsave').disabled=!awxK;", '');
if (MUT === 'nokeep') js = mutate(js, "awxBack('awxstat',awxSay);awxBack('awx_sendst',awxSendSay);", '');
if (MUT === 'noage') js = mutate(js, '&&Date.now()-m[2]<60000', '');
if (MUT === 'renew') js = mutate(js, 'f(m[0],m[1]);awxMsg[i]=m;', 'f(m[0],m[1]);');
if (MUT === 'nooff') js = mutate(js, "e.textContent=AWX_LBL[k]+(e.dataset.off?' (sensor off)':'');", 'e.textContent=AWX_LBL[k];');

const CHIPS = [['wind', 'wind'], ['gust', 'gust'], ['t:main', 'temp main'], ['t:second', 'temp second', 1], ['rain', 'rain', 1], ['hum', 'hum'], ['b:qnh', 'press QNH'], ['b:station', 'press station']];
const escA = (x) => String(x).replace(/&/g, '&amp;').replace(/"/g, '&quot;').replace(/</g, '&lt;');
// o.fields = data-fields of #awxcard (the stored list the server renders), o.chips = the pool (a build without wind has no wind chips)
function markup(open, o) {
  const chips = o.chips || CHIPS;
  return '<div id="content_inner"><div class="cardlayout"><input type="checkbox" role="switch" id="aprswx" onchange="setvalue(this.id,this.checked?\'on\':\'off\',false)"/>' +
    '<div class="collapsablecard' + (open ? ' cardopen' : '') + '"><button class="cardtoggle" onclick="this.parentNode.classList.toggle(\'cardopen\')"></button>' +
    '<p id="awx_missing" hidden></p><div id="awxcard"' + (o.fields === undefined ? '' : ' data-fields="' + escA(o.fields) + '"') + '><div id="awxpool">' +
    chips.map((k) => '<span class="telchip" data-kw="' + k[0] + '" data-label="' + k[1] + '"' + (k[2] ? ' data-off="1"' : '') + '></span>').join('') + '</div>' +
    '<div id="awxrows"></div><button id="awxsave"></button><pre id="awxcmd"></pre><div id="awxstat"></div><pre id="awxline"></pre><div id="awxtext"></div><div id="awxlast"></div></div>' +
    '<button id="aprswx_send" onclick="awxSendNow()"></button><p id="awx_sendst" role="status"></p></div></div></div>';
}

// preview: object = JSON reply, 'down' = fetch rejects, 'html' = body is not JSON
// o: fields (data-fields; default = the preview's fields), chips, call (reply of /callfunction/?sendaprswx=), noEcho (a save does not change the preview)
async function page(preview, open, setReply, o) {
  o = o || {};
  if (o.fields === undefined && preview && typeof preview === 'object' && typeof preview.fields === 'string') o = { ...o, fields: preview.fields };
  const st = { preview };
  const vc = new VirtualConsole();
  vc.on('jsdomError', (e) => { console.log('jsdomError ' + e.message); failures++; });
  const dom = new JSDOM('<!doctype html><html><body></body></html>', { runScripts: 'dangerously', virtualConsole: vc, url: 'http://node.local/' });
  const w = dom.window;
  w.reqs = []; w.alerts = [];
  w.fetch = (u) => {
    w.reqs.push(u);
    if (u.indexOf('/aprswxpreview') === 0) {
      if (st.preview === 'down') return Promise.reject(new Error('down'));
      if (st.preview === 'html') return Promise.resolve({ json: () => Promise.reject(new Error('not json')) });
      return Promise.resolve({ json: () => Promise.resolve(st.preview) });
    }
    if (u.indexOf('/callfunction/?sendaprswx') === 0) return Promise.resolve({ status: o.call && o.call.sendaprswx === 'failed' ? 422 : 200, json: () => Promise.resolve(o.call || { sendaprswx: 'ok' }) });
    const reply = setReply || { returncode: 0 };
    const m = /\/setparam\/\?aprswxfields=([^&]*)/.exec(u);
    if (m && reply.returncode === 0 && !o.noEcho && st.preview && typeof st.preview === 'object') st.preview = { ...st.preview, fields: decodeURIComponent(m[1]) };
    return Promise.resolve({ json: () => Promise.resolve(reply) });
  };
  w.alert = () => { throw new Error('browser alert() used; the page uses mcAlert'); };
  w.mcAlert = (t, m) => w.alerts.push(m);   // the page dialog of mc.js (MCDLG-JS); text, not title
  w.eval('var cpage="wx",csender="";function loadPage(){window.reloads=(window.reloads||0)+1;}');
  w.eval(sv); w.eval(edit); w.eval(js);
  w.document.body.innerHTML = markup(open !== false, o);
  w.awxInit();
  await wait(20);
  const d = w.document;
  const P = {
    w, d, st,
    chip: (k) => d.querySelector('#awxpool .telchip[data-kw="' + k + '"]'),
    row: (r) => d.querySelector('.telrow[data-r="' + r + '"]'),
    ev: (el, t, key) => { const e = new w.Event(t, { bubbles: true, cancelable: true }); if (key) e.key = key; el.dispatchEvent(e); },
    cmd: () => d.getElementById('awxcmd').textContent,
    stat: () => d.getElementById('awxstat').textContent,
    line: () => d.getElementById('awxline').textContent,
    text: () => d.getElementById('awxtext').textContent,
    last: () => d.getElementById('awxlast').textContent,
    miss: () => d.getElementById('awx_missing'),
    sendst: () => d.getElementById('awx_sendst'),
    editing: () => w.eval('mcEditing()'),
    sel: () => ['wind', 'gust', 'temp', 'rain', 'hum', 'press'].map((r) => { const s = P.row(r).querySelector('span'); return s && s.textContent === 'empty (tap a value above)' ? '' : s.textContent; }),
    click: (k) => P.chip(k).click(),
    save: () => d.getElementById('awxsave').click(),
    drag: (k, r) => { P.ev(P.chip(k), 'dragstart'); P.ev(P.row(r), 'dragover'); P.ev(P.row(r), 'drop'); },
    prevs: () => w.reqs.filter((u) => u.indexOf('/aprswxpreview') === 0).length,
  };
  return P;
}
const J = (x) => JSON.stringify(x);
const OK = { on: true, fields: 'wind,gust,t:main,hum,b:qnh', line: 'DK5EN-13>APRS,TCPIP*:!4824.47N/01144.28E_.../...g...t031h96b09940', text: '-0.5 C (main sensor) · 96 %', missing: '', last: { t: '08:40', result: 'sent' } };

(async () => {
  // chips, rows, initial selection from the node
  let P = await page({ ...OK, fields: 't:second,b:station', missing: 'no APRS-IS passcode.' });
  check('chip text: label, "(sensor off)" on the off chip', P.chip('t:main').textContent === 'temp main' && P.chip('t:second').textContent === 'temp second (sensor off)', P.chip('t:second').textContent);
  check('chips are buttons with a label and tab stop', P.chip('hum').getAttribute('role') === 'button' && P.chip('hum').tabIndex === 0 && /hum/.test(P.chip('hum').getAttribute('aria-label')));
  const names = [...P.d.querySelectorAll('.telrow > b')].map((x) => x.textContent);
  check('fixed rows in report order', J(names) === J(['Wind direction', 'Wind', 'Gust', 'Temperature', 'Rain', 'Humidity', 'Pressure', 'Luminosity']), J(names));
  check('a row without a sensor is grey "no sensor"', P.row('lum').textContent.includes('no sensor'));
  check('the direction row says where it comes from', P.row('wdir').textContent.includes('sent with wind'), P.row('wdir').textContent);
  check('initial selection from the preview fields', J(P.sel()) === J(['', '', 'temp second', '', '', 'press station']), J(P.sel()));
  check('console command mirrors the selection', P.cmd() === '--aprswxfields t:second,b:station', P.cmd());
  {
    const R = await page({ ...OK, fields: 'wind,t:main,rain,hum' });
    check('rain: placed between temperature and humidity, in the command too', J(R.sel()) === J(['wind', '', 'temp main', 'rain', 'hum', '']) && R.cmd() === '--aprswxfields wind,t:main,rain,hum', J(R.sel()) + R.cmd());
  }
  check('selected chips are greyed', P.chip('t:second').classList.contains('teldis') && !P.chip('hum').classList.contains('teldis'));
  // operator 2026-12-13: with weather reports off the missing setting is no warning; it shows when they are on
  P = await page({ ...OK, on: false, missing: 'Set a WX call first.' });
  check('reports off: no "Not sent" line, even with a missing setting', P.miss().hidden && P.miss().textContent === '', P.miss().textContent);
  P = await page({ ...OK, fields: 't:second,b:station', missing: 'no APRS-IS passcode.' });
  check('missing shown red line "Not sent: ..."', !P.miss().hidden && P.miss().textContent === 'Not sent: no APRS-IS passcode.', P.miss().textContent);

  // placing
  P = await page(OK);
  check('default selection applied', P.cmd() === '--aprswxfields wind,gust,t:main,hum,b:qnh', P.cmd());
  P.click('t:second');
  check('a second chip for the same row replaces the first', J(P.sel()) === J(['wind', 'gust', 't'.length ? 'temp second' : '', '', 'hum', 'press QNH']) && P.cmd() === '--aprswxfields wind,gust,t:second,hum,b:qnh', P.cmd());
  P.chip('b:station').dispatchEvent(new P.w.Event('click'));
  check('press station replaces press QNH', P.cmd() === '--aprswxfields wind,gust,t:second,hum,b:station', P.cmd());
  P.row('hum').querySelector('button').click(); P.ev(P.chip('hum'), 'keydown', ' '); P.ev(P.chip('t:main'), 'keydown', 'Enter');
  check('Enter and Space place a chip', P.cmd() === '--aprswxfields wind,gust,t:main,hum,b:station', P.cmd());
  P.drag('b:qnh', 'press');
  check('drag onto the matching row places the chip', /b:qnh$/.test(P.cmd()), P.cmd());
  P.drag('b:station', 'temp');
  check('drag onto a foreign row is refused', /b:qnh$/.test(P.cmd()) && /does not fit/.test(P.stat()), P.cmd() + ' / ' + P.stat());
  P.drag('hum', 'gust');
  check('drag onto the gust row with hum is refused', P.cmd() === '--aprswxfields wind,gust,t:main,hum,b:qnh', P.cmd());

  // wind / gust coupling
  P.row('wind').querySelector('button').click();
  check('removing wind also removes gust', J(P.sel().slice(0, 2)) === J(['', '']) && P.cmd() === '--aprswxfields t:main,hum,b:qnh', P.cmd());
  P.click('gust');
  check('gust without wind is not placeable', P.cmd() === '--aprswxfields t:main,hum,b:qnh' && /gust needs wind/.test(P.stat()), P.cmd() + ' / ' + P.stat());
  P.click('wind'); P.click('gust');
  check('gust is placeable once wind is in', P.cmd() === '--aprswxfields wind,gust,t:main,hum,b:qnh', P.cmd());
  P.row('gust').querySelector('button').click();
  check('removing gust keeps wind', P.cmd() === '--aprswxfields wind,t:main,hum,b:qnh', P.cmd());

  // save: one request, report order, no reload
  P.click('gust'); P.click('t:second'); P.click('b:station');
  const before = P.w.reqs.length;
  P.save();
  check('save sends one /setparam request in report order', P.w.reqs.length === before + 1 && P.w.reqs[before] === '/setparam/?aprswxfields=' + encodeURIComponent('wind,gust,t:second,hum,b:station'), P.w.reqs[before]);
  check('save does not reload the page', !P.w.reloads);
  await wait(750);
  check('the preview is fetched again after the save', P.prevs() === 2, String(P.prevs()));

  // client check: no request
  P = await page(OK);
  ['hum', 't:main', 'b:qnh'].forEach((k) => P.row({ 'hum': 'hum', 't:main': 'temp', 'b:qnh': 'press' }[k]).querySelector('button').click());
  const n0 = P.w.reqs.length;
  P.save();
  check('no temperature, humidity or pressure: message and no request', P.w.reqs.length === n0 && P.stat() === 'Choose at least one of temperature, humidity, pressure.', P.stat());
  P.click('hum'); P.row('wind').querySelector('button').click(); P.save();
  check('one of the three is enough (wind and gust may be absent)', P.w.reqs.length === n0 + 1 && P.w.reqs[n0] === '/setparam/?aprswxfields=hum', J(P.w.reqs.slice(n0)));
  await wait(750);

  // server refusal shows why (setvalue)
  P = await page(OK, true, { returncode: 1, why: 'two temperatures' });
  P.save(); await wait(750);
  check('a server refusal shows why', P.w.alerts.length === 1 && /Value could not be set: two temperatures/.test(P.w.alerts[0]), J(P.w.alerts));

  // preview texts
  P = await page(OK);
  check('preview line in the monospace box, text under it', P.line() === OK.line && P.text() === OK.text, P.line());
  check('last attempt shown', P.last() === 'Last attempt: 08:40 sent', P.last());
  check('no missing: red line hidden and empty', P.miss().hidden && P.miss().textContent === '');
  P = await page({ ...OK, line: '', text: 'No report possible: no position', last: {}, missing: '' });
  check('no line: the "No report possible" text takes the box', P.line() === 'No report possible: no position' && P.text() === '' && P.last() === 'Last attempt: none', P.line() + '|' + P.last());
  P = await page({ ...OK, line: '<img src=x onerror=alert(1)>', text: '<b>x</b>', missing: '<i>m</i>' });
  check('server strings are text, never markup', P.d.querySelectorAll('#awxline img, #awxtext b, #awx_missing i').length === 0 && P.line() === '<img src=x onerror=alert(1)>' && P.miss().textContent === 'Not sent: <i>m</i>');

  // endpoint missing: the selection comes from data-fields (the stored list); without one, saving is off (MUST 1)
  for (const bad of ['down', 'html', null]) {
    P = await page(bad, true, null, { fields: 't:second,b:station' });
    check('preview ' + J(bad) + ': "Preview not available.", the stored list from data-fields, save enabled', P.line() === 'Preview not available.' && P.cmd() === '--aprswxfields t:second,b:station' && P.miss().hidden && !P.d.getElementById('awxsave').disabled, P.line() + ' / ' + P.cmd());
    P.save();
    check('preview ' + J(bad) + ': a save sends the stored list, not defaults', P.w.reqs[P.w.reqs.length - 1] === '/setparam/?aprswxfields=' + encodeURIComponent('t:second,b:station'), P.w.reqs[P.w.reqs.length - 1]);
    await wait(750);
    P = await page(bad, true, null, { fields: '' });
    check('preview ' + J(bad) + ' and no stored list: nothing seeded, save disabled', P.cmd() === '--aprswxfields ' && J(P.sel()) === J(['', '', '', '', '', '']) && P.d.getElementById('awxsave').disabled === true, P.cmd() + ' / disabled=' + P.d.getElementById('awxsave').disabled);
    P.click('hum'); P.save();
    check('preview ' + J(bad) + ' and no stored list: a click on save sends nothing', P.w.reqs.filter((u) => u.indexOf('/setparam') === 0).length === 0);
  }
  P = await page('down', false, null, { fields: '' });
  P.st.preview = OK;
  P.d.querySelector('.cardtoggle').click(); await wait(20);
  check('no stored list, the preview comes later: the list is seeded from it and save is enabled', P.cmd() === '--aprswxfields wind,gust,t:main,hum,b:qnh' && P.d.getElementById('awxsave').disabled === false, P.cmd());
  P = await page({ ...OK, fields: 'hum' }, true, null, { fields: 't:main,b:qnh' });
  check('the stored list (data-fields) wins over the preview for the initial selection', P.cmd() === '--aprswxfields t:main,b:qnh', P.cmd());
  P = await page(OK, true, null, { fields: 'a<b"c,hum' });
  check('data-fields is read as an attribute value, unknown words are dropped', P.cmd() === '--aprswxfields hum', P.cmd());

  // MUST 2: the refresh hold keys on unsaved edits, not on "card open"
  P = await page(OK);
  check('card open, nothing edited: mcEditing() is false (the 30 s refresh runs)', P.editing() === false);
  P.click('t:second');
  check('placing a chip holds the refresh', P.editing() === true);
  P.save(); await wait(750);
  check('after the save the hold is released', P.editing() === false);
  P.row('hum').querySelector('button').click();
  check('removing a row holds the refresh', P.editing() === true);
  P = await page(OK);
  P.drag('t:second', 'temp');
  check('a drag placement holds the refresh', P.editing() === true);
  P = await page(OK);
  check('a fresh load (new card) starts without a hold', P.editing() === false);

  // SHOULD 3: the status line after the save comes from the follow-up preview
  P = await page(OK);
  P.click('t:second'); P.save();
  check('save: "Sending ..." while the request runs', P.stat() === 'Sending ...', P.stat());
  await wait(750);
  check('save: the status says "Saved." once the preview shows the stored list, and the preview stays visible', P.stat() === 'Saved.' && P.line() === OK.line, P.stat() + ' / ' + P.line());
  P = await page(OK, true, null, { noEcho: true });
  P.click('t:second'); P.save(); await wait(750);
  check('save: a preview that does not show the new list does not say "Saved."', P.stat() !== 'Saved.' && P.stat() !== 'Sending ...', P.stat());
  P = await page(OK);
  P.click('t:second'); P.save(); P.st.preview = 'down'; await wait(750);
  check('save: no preview after the save does not leave "Sending ..."', P.stat() !== 'Sending ...' && /preview not available/i.test(P.stat()), P.stat());

  // SHOULD 4: keyboard remove keeps the focus inside the card
  P = await page(OK);
  const rm = P.row('hum').querySelector('button'); rm.focus(); rm.click();
  check('removing with the keyboard moves the focus to a free chip', P.d.activeElement && P.d.activeElement.classList.contains('telchip') && !P.d.activeElement.classList.contains('teldis'), P.d.activeElement && P.d.activeElement.outerHTML);

  // SHOULD 5: a row without any chip in the pool is "no sensor", a row with chips is "empty (tap ...)"
  P = await page(OK, true, null, { fields: 't:main,hum', chips: CHIPS.filter((c) => c[0] !== 'wind' && c[0] !== 'gust') });
  check('no wind sensor: the wind and gust rows are grey "no sensor"', ['wind', 'gust'].every((r) => /^no sensor$/.test(P.row(r).querySelector('span').textContent) && P.row(r).querySelector('span').classList.contains('awxgrey')), P.row('wind').textContent + '|' + P.row('gust').textContent);
  check('the press row (chips present, nothing placed) still reads "empty (tap a value above)"', P.row('press').querySelector('span').textContent === 'empty (tap a value above)', P.row('press').textContent);

  // SHOULD 6: "Send weather report now" shows why
  P = await page(OK, true, null, { call: { sendaprswx: 'failed', why: 'Set the APRS-IS passcode first.' } });
  P.d.getElementById('aprswx_send').click(); await wait(20);
  const p6 = P.prevs();
  check('send now refused: the reason is shown in the card', P.sendst().textContent === 'Not sent: Set the APRS-IS passcode first.' && P.w.alerts.length === 0, P.sendst().textContent);
  check('send now: one /callfunction/?sendaprswx= request', P.w.reqs.filter((u) => u === '/callfunction/?sendaprswx=').length === 1, J(P.w.reqs));
  await wait(1600);
  check('send now refused: the preview is refreshed', P.prevs() === p6 + 1, String(P.prevs()));
  P = await page(OK);
  P.sendst().textContent = 'old'; P.d.getElementById('aprswx_send').click(); await wait(20);
  check('send now accepted: the press is confirmed, not in red', P.sendst().textContent === 'Requested. The result appears under "Last attempt".' && P.sendst().style.color === 'inherit', P.sendst().textContent + '|' + P.sendst().style.color);
  // an upload takes up to 15 s: the "Last attempt" line is read again after it
  P = await page(OK);
  const t6 = []; const st6 = P.w.setTimeout; P.w.setTimeout = (f, ms) => { t6.push([f, ms]); return 0; };
  P.d.getElementById('aprswx_send').click(); await wait(20);
  P.w.setTimeout = st6;
  check('send now accepted: preview refreshed soon and after the upload', J(t6.map((x) => x[1]).sort((a, b) => a - b)) === '[1500,16000]', J(t6.map((x) => x[1])));
  const q6 = P.prevs(); t6.forEach((x) => x[0]()); await wait(20);
  check('both timers fetch the preview', P.prevs() === q6 + 2, String(P.prevs()));
  P = await page({ ...OK, last: { t: '', result: 'skipped: no position' } });
  check('last attempt without a clock: the result is shown', P.last() === 'Last attempt: skipped: no position', P.last());
  P = await page(OK, true, null, { call: { sendaprswx: 'failed' } });
  P.d.getElementById('aprswx_send').click(); await wait(20);
  check('send now refused without a reason: a plain line', /could not be started|refused/i.test(P.sendst().textContent), P.sendst().textContent);

  // SHOULD 7: switching aprswx refreshes the preview
  P = await page(OK);
  const p7 = P.prevs(); const sw = P.d.getElementById('aprswx'); sw.checked = true; P.sendst().textContent = 'Not sent: Weather reports are off: switch them on first.'; P.ev(sw, 'change');
  check('switching aprswx clears an old refusal', P.sendst().textContent === '', P.sendst().textContent);
  check('the switch still sends its setvalue', P.w.reqs.includes('/setparam/?aprswx=on'), J(P.w.reqs));
  await wait(1600);
  check('switching aprswx refreshes the preview (awx_missing)', P.prevs() === p7 + 1, String(P.prevs()));

  // APRSWX-MSG-01: the redraw every 30 s builds the card anew; a message stays, but not for ever
  const redraw = async (p) => { p.d.body.innerHTML = markup(true, { fields: OK.fields }); p.w.awxInit(); await wait(20); };
  const clock = (p) => { const t = p.w.Date.now(); const c = { add: 0 }; p.w.Date.now = () => t + c.add; return c; };
  P = await page(OK, true, null, { call: { sendaprswx: 'failed', why: 'X.' } });
  let ck = clock(P);
  P.d.getElementById('aprswx_send').click(); await wait(20);
  ck.add = 30000; await redraw(P);
  check('redraw: the refusal stays, in red', P.sendst().textContent === 'Not sent: X.' && P.sendst().style.color === 'var(--mcred)', P.sendst().textContent + '|' + P.sendst().style.color);
  ck.add = 61000; await redraw(P);
  check('redraw after 60 s: the old message is gone', P.sendst().textContent === '', P.sendst().textContent);
  P = await page(OK);
  P.d.getElementById('aprswx_send').click(); await wait(20); await redraw(P);
  check('redraw: the confirmation stays, not in red', /^Requested\./.test(P.sendst().textContent) && P.sendst().style.color === 'inherit', P.sendst().textContent + '|' + P.sendst().style.color);
  P.ev(P.d.getElementById('aprswx'), 'change'); await redraw(P);
  check('redraw: a message cleared by the switch does not come back', P.sendst().textContent === '', P.sendst().textContent);
  P = await page(OK);
  P.save(); await wait(700);
  check('save: "Saved." is shown', P.stat() === 'Saved.', P.stat());
  await redraw(P);
  check('redraw: "Saved." stays', P.stat() === 'Saved.', P.stat());

  // closed card: no fetch until opened
  P = await page(OK, false);
  check('closed card: no preview request at load', P.prevs() === 0, String(P.prevs()));
  P.d.querySelector('.cardtoggle').click(); await wait(20);
  check('opening the card fetches the preview and applies the node selection', P.prevs() === 1 && P.line() === OK.line, String(P.prevs()));
  P.d.querySelector('.cardtoggle').click(); await wait(20);
  check('a later toggle refreshes without resetting the selection', P.prevs() === 2);

  // send-now hook
  P = await page(OK);
  const p0 = P.prevs();
  P.w.awxPrevSoon(); await wait(1600);
  check('awxPrevSoon() refreshes the preview', P.prevs() === p0 + 1, String(P.prevs()));

  console.log(failures ? failures + ' FAILED' : 'ALL PASS');
  process.exit(failures ? 1 : 0);
})();
