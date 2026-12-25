// OTA-BTN-01: offline jsdom test of otaGo() (src/web_functions/web/mc.js): the Setup button "Reboot into OTA Updater" reports a
// refusal and follows the node into Safeboot. Assets via tools/webgui_assets.js, fake fetch, virtual timers and Date.
// Run:   NODE_PATH=<dir>/node_modules node tools/webgui_otabtn_test.js
// OTABTN_MUTATE=stale  removes the stale-answer guard from the JS: the stale cases must go red (proof the test bites).
const { JSDOM, VirtualConsole } = require('jsdom');
const { loadAssets } = require('./webgui_assets');

const MC_JS = loadAssets().MC_JS;
// mc.js is the whole scaffold script (timers, DOM lookups at load); the OTA block is self-contained: from "var otaS=" to uploadconfig
const a = MC_JS.indexOf('var otaS='), b = MC_JS.indexOf('function uploadconfig');
let JS = a >= 0 && b > a ? MC_JS.slice(a, b) : '';
if (process.env.OTABTN_MUTATE === 'stale') {
  const n = JS.split('otaStale(g,').length - 1;
  JS = JS.replace('function otaStale(g,t0){return g!=otaS.g||otaS.end||t0<otaS.drop;}', 'function otaStale(g,t0){return false;}');
  console.log('MUTATION stale: otaStale() always false (' + n + ' call sites)');
}
let failures = 0;
function check(name, cond, detail) {
  console.log((cond ? 'PASS ' : 'FAIL ') + name + (detail !== undefined && !cond ? '  [' + detail + ']' : ''));
  if (!cond) failures++;
}
const flush = async () => { for (let i = 0; i < 8; i++) await new Promise((r) => setImmediate(r)); };
function mkClock() {
  const T = { now: 0, id: 1, list: new Map() };
  T.setTimeout = (fn, ms) => { const id = T.id++; T.list.set(id, { fn, at: T.now + (ms | 0) }); return id; };
  T.clear = (id) => { T.list.delete(id); };
  T.advance = async (ms) => {
    const end = T.now + ms;
    for (;;) {
      let best = null, bid = 0;
      for (const [id, t] of T.list) if (t.at <= end && (!best || t.at < best.at)) { best = t; bid = id; }
      if (!best) break;
      T.now = best.at; T.list.delete(bid); best.fn(); await flush();
    }
    T.now = end; await flush();
  };
  return T;
}
// the answers the real app and Safeboot give (test/test_web_diff golden js-068-get-ota-state: the app answers /ota/state with the scaffold)
const SCAFFOLD = '<!DOCTYPE html><html><script>var cpage="info";function loadPage(){cpage=page;}</script></html>';
const SAFEBOOT = JSON.stringify({ state: 'idle', reason: '', app_valid: true });
const REFUSE = (why) => ({ status: 422, body: JSON.stringify(why === undefined ? { otaupdate: 'failed' } : { otaupdate: 'failed', why }) });

// node.call(): answer of /callfunction/?otaupdate=; node.state(startedAt): answer of /ota/state; each: {drop}|{status,body}|{hang}|{late:ms,...}
async function mkPage(node) {
  const T = mkClock();
  const vc = new VirtualConsole();
  vc.on('jsdomError', (e) => { console.log('jsdomError: ' + e.message); failures++; });
  const dom = new JSDOM('<!doctype html><body><p id="ota_st"></p></body>', {
    url: 'http://dk5en-1.local/', runScripts: 'outside-only', virtualConsole: vc,
    beforeParse(w) {
      const RealDate = w.Date, BASE = 1700000000000;
      w.Date = class extends RealDate { constructor(...a) { if (a.length) super(...a); else super(BASE + T.now); } static now() { return BASE + T.now; } };
      w.setTimeout = T.setTimeout; w.clearTimeout = T.clear;
      w.fetch = (url) => {
        const u = String(url);
        node.log.push([T.now, u]);
        const a = u.indexOf('/callfunction/?otaupdate') === 0 ? node.call() : u === '/ota/state' ? node.state(T.now) : { status: 404, body: '' };
        const mk = () => (a.drop ? Promise.reject(new TypeError('Failed to fetch')) : Promise.resolve({ status: a.status || 200, ok: (a.status || 200) < 400, text: () => Promise.resolve(a.body || ''), json: () => Promise.resolve(JSON.parse(a.body || '')) }));
        if (a.hang) return new Promise(() => {});
        if (a.late) return new Promise((res, rej) => { T.setTimeout(() => mk().then(res, rej), a.late); });
        return mk();
      };
      w.alert = () => { throw new Error('alert() must not be used'); };
    },
  });
  const w = dom.window;
  w.eval(JS);
  const nav = [];
  w.otaNav = (u) => nav.push(u);   // location.href is not implemented in jsdom
  return { w, T, nav, txt: () => w.document.getElementById('ota_st').textContent, probes: () => node.log.filter((l) => l[1] === '/ota/state') };
}
const mkNode = (o) => Object.assign({ log: [], call: () => ({ drop: true }), state: () => ({ drop: true }) }, o);

(async () => {
  check('mc.js blob carries otaGo', typeof JS === 'string' && /function otaGo\(/.test(JS));

  // S1a: refusal per reason, then stop (no probes)
  const TXT = {
    dio: /DIO mode; the OTA updater would damage the settings\. Flash the node once with the web flasher\./,
    nopart: /no OTA updater partition\. Flash the node once with the web flasher\./,
    bootset: /OTA updater image is not valid\. Flash the node once with the web flasher\./,
    other: /^The node refused to start the OTA updater\.$/,
  };
  for (const [k, why] of [['dio', 'dio'], ['nopart', 'nopart'], ['bootset', 'bootset'], ['other', 'weird'], ['other', undefined]]) {
    const n = mkNode({ call: () => REFUSE(why) });
    const P = await mkPage(n);
    P.w.otaGo();
    check('S0: status line says restarting at once (' + why + ')', /^Restarting into the OTA updater/.test(P.txt()), P.txt());
    await P.T.advance(1);
    check('S1a ' + why + ': refusal text', TXT[k].test(P.txt()), P.txt());
    await P.T.advance(70000);
    check('S1a ' + why + ': stops, no probe, no navigation', P.probes().length === 0 && P.nav.length === 0 && TXT[k].test(P.txt()));
  }
  // S1b
  for (const a of [{ status: 200, body: '{"otaupdate":"ok"}' }, { status: 500, body: 'x' }, { status: 403, body: '' }]) {
    const P = await mkPage(mkNode({ call: () => a }));
    P.w.otaGo(); await flush(); await P.T.advance(70000);
    check('S1b HTTP ' + a.status + ': "did not restart (HTTP n)", stop', P.txt() === 'The node did not restart (HTTP ' + a.status + ')' && P.probes().length === 0, P.txt());
  }
  // S1c -> S3: connection drops at once, Safeboot answers JSON from the 4th probe (t = 10 s)
  {
    const n = mkNode({ state: (t) => (t >= 10000 ? { body: SAFEBOOT } : { drop: true }) });
    const P = await mkPage(n);
    P.w.otaGo(); await flush(); await P.T.advance(3999);
    check('S1c: no probe before t+4 s', P.probes().length === 0 && /^Waiting for the OTA updater \.\.\. 0 s$/.test(P.txt()), P.txt());
    await P.T.advance(1);
    check('S2: first probe at t+4 s', P.probes().length === 1 && P.probes()[0][0] === 4000);
    await P.T.advance(5000);
    check('S2: probes every 2 s (4, 6, 8 s)', P.probes().map((l) => l[0]).join() === '4000,6000,8000', P.probes().map((l) => l[0]).join());
    check('S2: counter text', /^Waiting for the OTA updater \.\.\. 8 s$/.test(P.txt()), P.txt());
    await P.T.advance(1000);
    check('S3: JSON answer -> /update, once', P.nav.join() === '/update', P.nav.join());
    await P.T.advance(30000);
    check('S3: probing stops after the hand-over', P.probes().length === 4 && P.nav.length === 1, String(P.probes().length));
  }
  // S1c by 8 s timeout (request hangs) -> S3; probes count from the timeout
  {
    const n = mkNode({ call: () => ({ hang: true }), state: () => ({ body: SAFEBOOT }) });
    const P = await mkPage(n);
    P.w.otaGo(); await flush(); await P.T.advance(7999);
    check('S1c timeout: still "Restarting" before 8 s, no probe', /^Restarting/.test(P.txt()) && P.probes().length === 0);
    await P.T.advance(4001);
    check('S1c timeout -> S3: first probe at 8 s + 4 s answers JSON -> /update', P.probes()[0][0] === 12000 && P.nav.join() === '/update', JSON.stringify([P.probes(), P.nav]));
  }
  // S1c -> S4: the app answers with its scaffold (and a probe error page without cpage= does not count)
  {
    const n = mkNode({ state: (t) => (t < 8000 ? { body: '<html>Bad Gateway</html>' } : { body: SCAFFOLD }) });
    const P = await mkPage(n);
    P.w.otaGo(); await flush(); await P.T.advance(7000);
    check('S4: 2xx HTML without cpage= keeps waiting', /^Waiting for the OTA updater/.test(P.txt()) && P.nav.length === 0, P.txt());
    await P.T.advance(1000);
    check('S4: scaffold answer -> "started the normal firmware again", no navigation', /^The node started the normal firmware again, not the OTA updater\./.test(P.txt()) && P.nav.length === 0, P.txt());
    const c = P.probes().length; await P.T.advance(30000);
    check('S4: probing stops', P.probes().length === c);
  }
  {
    const P = await mkPage(mkNode({ state: () => ({ status: 401, body: '' }) }));
    P.w.otaGo(); await flush(); await P.T.advance(4000);
    check('S4: the app login refusal (401) also means the app is back', /normal firmware again/.test(P.txt()), P.txt());
  }
  // S1c -> S5: 60 s of silence
  {
    const P = await mkPage(mkNode({}));
    P.w.otaGo(); await flush(); await P.T.advance(59999);
    check('S5: not before 60 s after the drop', /^Waiting for the OTA updater/.test(P.txt()), P.txt());
    await P.T.advance(1);
    const t = P.txt();
    check('S5: access point hint', /No answer\./.test(t) && /192\.168\.4\.1/.test(t) && /hostname/.test(t) && P.nav.length === 0, t);
    const c = P.probes().length; await P.T.advance(30000);
    check('S5: probing stops', P.probes().length === c, c + ' vs ' + P.probes().length);
  }
  // stale: the callfunction answer (200 scaffold) arrives after the 8 s timeout declared the drop: it must not turn into S1b/S4
  {
    const n = mkNode({ call: () => ({ late: 9000, status: 200, body: SCAFFOLD }) });
    const P = await mkPage(n);
    P.w.otaGo(); await flush(); await P.T.advance(10000);
    check('stale: a callfunction answer after the drop is ignored (still waiting)', /^Waiting for the OTA updater/.test(P.txt()), P.txt());
  }
  // stale: a probe of an older click answers (app scaffold) after the user clicked again
  {
    let n0 = 0;
    const n = mkNode({ state: () => (n0++ === 0 ? { late: 6000, body: SCAFFOLD } : { drop: true }) });
    const P = await mkPage(n);
    P.w.otaGo(); await flush(); await P.T.advance(5000);          // probe 1 at 4 s, answer due at 10 s
    P.w.otaGo(); await flush();                                    // second click starts a new run
    await P.T.advance(1500);                        // t = 6.5 s: stale answer arrives at 10 s -> advance below
    await P.T.advance(4000);
    check('stale: a probe answer of an older click does not trigger S4', !/normal firmware again/.test(P.txt()) && P.nav.length === 0, P.txt());
  }
  // control: after a click the page still works as a fresh run (second run reaches S3)
  {
    const n = mkNode({ call: () => REFUSE('dio'), state: () => ({ body: SAFEBOOT }) });
    const P = await mkPage(n);
    P.w.otaGo(); await flush(); await P.T.advance(100);
    n.call = () => ({ drop: true });
    P.w.otaGo(); await flush(); await P.T.advance(4100);
    check('second click after a refusal starts a clean run -> S3', P.nav.join() === '/update', P.txt());
  }

  console.log(failures ? failures + ' FAILED' : 'ALL PASSED');
  process.exit(failures ? 1 : 0);
})();
