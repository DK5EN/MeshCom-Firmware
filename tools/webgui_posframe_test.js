// POS-CFG-01 wave 5: airtime of the "Position frame" card (block POSFRAME-JS of src/web_functions/web/mc.js), offline jsdom test.
// The card prints the radio settings as data attributes (#pfcard data-sf|bw|cr|pre|ovh|plen|int); mc.js computes the Semtech LoRa time on air.
// Run:   NODE_PATH=$HOME/.cache/meshcom-jsdom/node_modules node tools/webgui_posframe_test.js
const fs = require('fs');
const path = require('path');
const { JSDOM, VirtualConsole } = require('jsdom');

const MC = fs.readFileSync(path.join(__dirname, '..', 'src', 'web_functions', 'web', 'mc.js'), 'utf8');
let failures = 0;
function check(name, cond, detail) {
  console.log((cond ? 'PASS ' : 'FAIL ') + name + (detail !== undefined && !cond ? '  [' + detail + ']' : ''));
  if (!cond) failures++;
}
const a = MC.indexOf('// POSFRAME-JS-BEGIN'), b = MC.indexOf('// POSFRAME-JS-END');
check('mc.js has the POSFRAME-JS block', a >= 0 && b > a);
const js = a >= 0 && b > a ? MC.slice(a, b) : '';

const vc = new VirtualConsole();
vc.on('jsdomError', (e) => { console.log('jsdomError ' + e.message); failures++; });
function page(attrs) {
  const dom = new JSDOM('<!doctype html><html><body><div id="pfcard" ' + attrs + '><span id="pfair"></span></div></body></html>', { runScripts: 'dangerously', virtualConsole: vc, url: 'http://node.local/' });
  const w = dom.window;
  if (js) w.eval(js);
  return w;
}
const near = (x, y) => Math.abs(x - y) < 1e-9;

// Case 1: SF11, BW 250 kHz, CR 4/6, preamble 8 (the EU8 default), frame 132 bytes (106 B payload + 26 B header/trailer).
//   Tsym = 2^11 / 250000 = 8.192 ms  (< 16 ms: no low-data-rate optimisation, DE = 0)
//   Tpre = (8 + 4.25) * 8.192 = 100.352 ms
//   n    = 8*132 - 4*11 + 28 + 16 (CRC on) - 20*0 (explicit header) = 1056 - 44 + 44 = 1056
//   ceil(1056 / (4*(11 - 0))) = ceil(24) = 24;  symbols = 8 + 24 * (4/6 -> 6) = 152
//   Tpay = 152 * 8.192 = 1245.184 ms;  Tair = 100.352 + 1245.184 = 1345.536 ms
// Case 2: SF12, BW 125 kHz, CR 4/5, preamble 8, 60 bytes.
//   Tsym = 4096 / 125000 = 32.768 ms (>= 16 ms: LDRO on, DE = 1)
//   Tpre = 12.25 * 32.768 = 401.408 ms
//   n    = 8*60 - 4*12 + 28 + 16 = 476;  ceil(476 / (4*(12 - 2))) = ceil(11.9) = 12 (without LDRO: ceil(476/48) = 10)
//   symbols = 8 + 12 * 5 = 68;  Tpay = 68 * 32.768 = 2228.224 ms;  Tair = 401.408 + 2228.224 = 2629.632 ms
const w1 = page('');
check('posToA() exists', typeof w1.posToA === 'function');
if (typeof w1.posToA === 'function') {
  check('SF11 BW250k CR4/6 pre8 132 B = 1.345536 s', near(w1.posToA(11, 250000, 6, 8, 132), 1.345536), w1.posToA(11, 250000, 6, 8, 132));
  check('SF12 BW125k CR4/5 pre8 60 B (LDRO on) = 2.629632 s', near(w1.posToA(12, 125000, 5, 8, 60), 2.629632), w1.posToA(12, 125000, 5, 8, 60));
  check('SF10 BW125k: symbol time 8.192 ms stays below the LDRO limit',
    near(w1.posToA(10, 125000, 5, 8, 60), (12.25 + 8 + Math.ceil((8 * 60 - 40 + 44) / 40) * 5) * 0.008192), w1.posToA(10, 125000, 5, 8, 60));
  check('a longer frame never takes less time', w1.posToA(11, 250000, 6, 8, 133) >= w1.posToA(11, 250000, 6, 8, 132));
}
const w2 = page('data-sf="11" data-bw="250000" data-cr="6" data-pre="8" data-ovh="26" data-plen="106" data-int="1800" data-hops="2"');
if (typeof w2.posFrameInit === 'function') w2.posFrameInit();
const t2 = w2.document.getElementById('pfair').textContent;
check('posFrameInit() prints the airtime of payload + overhead', /1\.35 s per send/.test(t2), t2);
// 1.345536 s * 3600 / 1800 * (1 + 2 hops) transmissions = 8.073 s; "at least": relayed copies carry a longer path
check('per hour with 1 + 2 hops = 3 transmissions, "at least", at the set interval', /at least 8 s per hour at the set interval of 1800 s \(2 hops: up to 3 transmissions, relayed copies carry a longer path\)/.test(t2), t2);
function airtext(hops) {
  const w = page('data-sf="11" data-bw="250000" data-cr="6" data-pre="8" data-ovh="26" data-plen="106" data-int="1800"' + (hops === null ? '' : ' data-hops="' + hops + '"'));
  if (typeof w.posFrameInit === 'function') w.posFrameInit();
  return w.document.getElementById('pfair').textContent;
}
// hop count 0: one transmission, 1.345536 s * 3600 / 1800 = 2.69 s -> 3
check('hop count 0: one transmission per beacon', /at least 3 s per hour at the set interval of 1800 s \(0 hops: up to 1 transmission,/.test(airtext(0)), airtext(0));
// hop count 5 (any runtime value the Info page shows as "Max Hop: ... position N"): 6 transmissions, 1.345536 * 2 * 6 = 16.14 s -> 16
check('hop count 5: six transmissions', /at least 16 s per hour at the set interval of 1800 s \(5 hops: up to 6 transmissions/.test(airtext(5)), airtext(5));
check('no hop attribute: one transmission, no NaN', /at least 3 s per hour/.test(airtext(null)) && !/NaN/.test(airtext(null)), airtext(null));
const w3 = page('data-sf="11" data-bw="250000" data-cr="6" data-pre="8" data-ovh="26" data-plen="0" data-int="1800"');
if (typeof w3.posFrameInit === 'function') w3.posFrameInit();
check('no position, no frame: no airtime claimed', !/ s per send/.test(w3.document.getElementById('pfair').textContent), w3.document.getElementById('pfair').textContent);
process.exit(failures ? 1 : 0);
