// WEB-DARK-01 / WEB-A11Y-01: theme + contrast test of the web GUI CSS (src/web_functions/*.cpp).
//
// The page and Remote page CSS is read from the shipped gzip asset (web/mc.css via web_assets.h). A small CSS parser resolves the
// custom properties for the light palette (:root) and the dark palette (@media (prefers-color-scheme:dark)) and the
// WCAG 2.1 contrast ratio of every fg/bg pair the GUI uses is computed and checked (text 4.5:1, icons/UI 3:1).
// Also: at most 4 distinct font sizes, nav icons carry no hard-coded white, login error colour comes from the palette.
//
// Run:   NODE_PATH=$HOME/.cache/meshcom-jsdom/node_modules node tools/webgui_theme_test.js
// Optional screenshots (playwright):  THEME_SHOTS=<dir> node tools/webgui_theme_test.js
const fs = require('fs');
const path = require('path');

const DIR = path.join(__dirname, '..', 'src', 'web_functions');
const WF = fs.readFileSync(path.join(DIR, 'web_functions.cpp'), 'utf8');
const RM = fs.readFileSync(path.join(DIR, 'web_rm_page.cpp'), 'utf8');
const LOGIN = fs.readFileSync(path.join(DIR, 'web_login_page.cpp'), 'utf8');

let failures = 0;
function check(name, cond, detail) {
  console.log((cond ? 'PASS ' : 'FAIL ') + name + (detail !== undefined && !cond ? '  [' + detail + ']' : ''));
  if (!cond) failures++;
}

function decode(s) {
  return s.replace(/\\(.)/g, (m, c) => (c === 'n' ? '\n' : c === 't' ? '\t' : c));
}
function literals(text) {
  const lines = text.split('\n').filter((l) => !/^\s*\/\//.test(l));
  let out = '';
  for (const m of lines.join('\n').matchAll(/"((?:[^"\\]|\\.)*)"/g)) out += decode(m[1]);
  return out;
}

// ---- CSS source -----------------------------------------------------------------------------------------------
// The page and Remote page rules ship as one gzip blob (web/mc.css -> web_assets.h, tools/gen_web_assets.py); test what
// the firmware serves.
const { loadAssets } = require('./webgui_assets');
const css = loadAssets().MC_CSS;
if (!css || css.indexOf(':root') < 0) throw new Error('MC_CSS asset not found in web_assets.h');

// ---- tiny CSS parser: [{sel, decl:{prop:value}, media}] ----------------------------------------------------------
function parse(src, media, out) {
  src = src.replace(/\/\*[\s\S]*?\*\//g, '');
  let i = 0;
  while (i < src.length) {
    const o = src.indexOf('{', i);
    if (o < 0) break;
    const head = src.slice(i, o).trim();
    let depth = 1, j = o + 1, inStr = null;
    for (; j < src.length && depth; j++) {
      const c = src[j];
      if (inStr) { if (c === inStr) inStr = null; continue; }
      if (c === '"' || c === "'") inStr = c;
      else if (c === '{') depth++;
      else if (c === '}') depth--;
    }
    const body = src.slice(o + 1, j - 1);
    if (head.startsWith('@media')) parse(body, head.replace(/\s+/g, '').replace('@media', ''), out);
    else if (!head.startsWith('@')) {
      const decl = {};
      let k = 0, cur = '', par = 0, q = null;
      const parts = [];
      for (; k < body.length; k++) {
        const c = body[k];
        if (q) { if (c === q) q = null; }
        else if (c === '"' || c === "'") q = c;
        else if (c === '(') par++;
        else if (c === ')') par--;
        else if (c === ';' && !par) { parts.push(cur); cur = ''; continue; }
        cur += c;
      }
      parts.push(cur);
      for (const p of parts) {
        const x = p.indexOf(':');
        if (x > 0) decl[p.slice(0, x).trim()] = p.slice(x + 1).replace(/!important/, '').trim();
      }
      for (const sel of head.split(',')) out.push({ sel: sel.trim().replace(/\s+/g, ' ').replace(':root:not([data-theme=light])', ':root'), decl, media }); // WEB-LOOK-01: the OS-dark block excludes a forced Light page
    }
    i = j;
  }
  return out;
}
const rules = parse(css, null, []);
const DARKMQ = '(prefers-color-scheme:dark)';
function applies(r, theme) {
  return r.media === null || (theme === 'dark' && r.media === DARKMQ);
}
// value of prop for the first selector chain entry that defines it (later chain entries are more specific)
function lookup(sels, prop, theme) {
  let val;
  for (const sel of sels) for (const r of rules) if (applies(r, theme) && r.sel === sel && prop in r.decl) val = r.decl[prop];
  return val;
}
function resolve(v, theme, depth) {
  depth = depth || 0;
  if (v === undefined || depth > 8) return v;
  return v.replace(/var\((--[\w-]+)(?:\s*,\s*([^)]*))?\)/g, (m, name, fb) => {
    const r = lookup([':root'], name, theme);
    return r !== undefined ? resolve(r, theme, depth + 1) : fb !== undefined ? fb : 'UNDEFINED(' + name + ')';
  });
}
function parseColor(v) {
  if (!v) return null;
  v = v.trim().toLowerCase();
  if (v === 'white') return [255, 255, 255];
  if (v === 'black') return [0, 0, 0];
  let m = v.match(/^#([0-9a-f]{3,8})$/);
  if (m) {
    let h = m[1];
    if (h.length === 3 || h.length === 4) h = h.split('').map((c) => c + c).join('');
    return [0, 2, 4].map((k) => parseInt(h.slice(k, k + 2), 16));
  }
  m = v.match(/^rgba?\(([^)]*)\)/);
  if (m) return m[1].split(/[ ,]+/).slice(0, 3).map(Number);
  return null;
}
function lum(c) {
  const f = c.map((x) => { x /= 255; return x <= 0.03928 ? x / 12.92 : Math.pow((x + 0.055) / 1.055, 2.4); });
  return 0.2126 * f[0] + 0.7152 * f[1] + 0.0722 * f[2];
}
function ratio(c1, c2) {
  const l1 = lum(c1), l2 = lum(c2);
  return (Math.max(l1, l2) + 0.05) / (Math.min(l1, l2) + 0.05);
}
// colour of prop (color | background-color | background | border-color), expanded through the cascade chain
function colour(sels, prop, theme) {
  let v = lookup(sels, prop, theme);
  if (v === undefined && prop === 'background-color') v = lookup(sels, 'background', theme);
  v = resolve(v, theme);
  return parseColor(v);
}

// ---- palette ----------------------------------------------------------------------------------------------------
check('light palette defined on :root', lookup([':root'], '--mcbg', 'light') !== undefined);
check('dark palette under @media (prefers-color-scheme:dark)', rules.some((r) => r.media === DARKMQ && r.sel === ':root'));
check('dark palette overrides the page background',
  resolve('var(--mcbg)', 'dark') !== resolve('var(--mcbg)', 'light'));

// ---- WEB-LOOK-01: forced theme (data-theme) repeats the OS-dark tokens; font scale via --fscale ---------------------------------
{
  const merge = (f) => Object.assign({}, ...rules.filter(f).map((r) => r.decl));
  const osDark = merge((r) => r.media === DARKMQ && r.sel === ':root');
  const forced = merge((r) => r.media === null && r.sel === ':root[data-theme=dark]');
  delete osDark['color-scheme']; delete forced['color-scheme'];
  const diff = Object.keys(osDark).filter((k) => osDark[k] !== forced[k]).concat(Object.keys(forced).filter((k) => !(k in osDark)));
  check('forced dark (:root[data-theme=dark]) carries exactly the OS-dark tokens (' + Object.keys(osDark).length + ')', Object.keys(osDark).length > 20 && diff.length === 0, diff.join(','));
  check('OS-dark block is skipped for a forced light page', /@media \(prefers-color-scheme:dark\) \{:root:not\(\[data-theme=light\]\)/.test(css));
  check('forced light sets color-scheme:light', merge((r) => r.media === null && r.sel === ':root[data-theme=light]')['color-scheme'] === 'light');
  check('font size S/M/L scale on html[data-font]', lookup(['html[data-font=s]'], '--fscale', 'light') === '.85' && lookup(['html[data-font=l]'], '--fscale', 'light') === '1.2' && lookup([':root'], '--fscale', 'light') === '1');
  check('html font-size follows --fscale in every width class', rules.filter((r) => r.sel === 'html' && 'font-size' in r.decl).every((r) => /var\(--fscale\)/.test(r.decl['font-size'])));
}

// WEB-A11Y-02: no :disabled rule fades with opacity (it multiplies into the browser's own disabled gray, 1.3:1 on the
// AU button), and the base disabled rule sets its own text colour so the browser gray never applies.
{
  const dis = rules.filter((r) => /:disabled/.test(r.sel));
  const faded = dis.filter((r) => 'opacity' in r.decl && parseFloat(r.decl.opacity) < 1);
  check('no :disabled rule uses opacity < 1', faded.length === 0, faded.map((r) => r.sel).join(' | '));
  const base = dis.find((r) => r.sel === '#content_inner button:disabled' && 'color' in r.decl);
  check('#content_inner button:disabled sets its own text colour', !!base);
}

// ---- contrast pairs ---------------------------------------------------------------------------------------------
const BODY = ['body'];
const pairs = [
  // name, fg chain, fg prop, bg chain, bg prop, min ratio
  ['body text', BODY, 'color', BODY, 'background', 4.5],
  ['head bar', ['#head_layer'], 'color', ['#head_layer'], 'background-color', 4.5],
  ['content title (text on bar)', BODY, 'color', ['#content_title'], 'background-color', 4.5],
  ['nav normal: icon', ['.nav_button'], 'color', ['.nav_button'], 'background-color', 3],
  ['nav hover: icon', ['.nav_button', '.nav_button:hover'], 'color', ['.nav_button', '.nav_button:hover'], 'background-color', 3],
  ['nav selected: icon', ['.nav_button', '.nav_button.nbactive'], 'color', ['.nav_button', '.nav_button.nbactive'], 'background-color', 3],
  ['nav selected tile vs nav bar', ['.nav_button', '.nav_button.nbactive'], 'background-color', ['#nav_layer'], 'background-color', 3],
  ['nav hover tile vs nav bar (visible)', ['.nav_button', '.nav_button:hover'], 'background-color', ['#nav_layer'], 'background-color', 1.15],
  ['link', ['#content_inner a'], 'color', ['#content_inner > table'], 'background', 4.5],
  ['link on page', ['#content_inner a'], 'color', BODY, 'background', 4.5],
  ['button', ['#content_inner button'], 'color', ['#content_inner button'], 'background-color', 4.5],
  ['button hover', ['#content_inner button', '#content_inner button:hover'], 'color', ['#content_inner button', '#content_inner button:hover'], 'background-color', 4.5],
  ['button border vs page', ['#content_inner button'], 'border-color', BODY, 'background', 3],
  ['red (Install now) button', ['#content_inner button.au-red'], 'color', ['#content_inner button.au-red'], 'background-color', 4.5],
  ['table header', ['#content_inner > table thead'], 'color', ['#content_inner > table thead'], 'background-color', 4.5],
  ['table odd row', BODY, 'color', ['#content_inner > table'], 'background', 4.5],
  ['table even row', BODY, 'color', ['#content_inner > table tr:nth-child(even)'], 'background-color', 4.5],
  ['table border vs page', ['#content_inner > table'], 'border-color', BODY, 'background', 3],
  ['green AU row', BODY, 'color', ['#content_inner tr.au-green td'], 'background-color', 4.5],
  ['input', ['select,input,textarea'.split(',')[0]], 'color', ['select'], 'background-color', 4.5],
  ['input focus', ['select'], 'color', ['select:focus'], 'background-color', 4.5],
  ['input border vs page', ['select'], 'border-color', BODY, 'background', 3],
  ['toggle off track outline vs page', ['input:where([type="checkbox"][role="switch"])'], 'border-color', BODY, 'background', 3],
  ['toggle off knob outline vs off track', ['input:where([type="checkbox"][role="switch"])::before'], 'border-color', ['input:where([type="checkbox"][role="switch"])'], 'background-color', 3],
  ['toggle off knob outline vs page', ['input:where([type="checkbox"][role="switch"])::before'], 'border-color', BODY, 'background', 3],
  ['toggle off knob vs off track (fill)', ['input:where([type="checkbox"][role="switch"])::before'], 'background', ['input:where([type="checkbox"][role="switch"])'], 'background-color', 1.3],
  ['toggle on track vs page', ['input:where([type="checkbox"][role="switch"]):checked'], 'background-color', BODY, 'background', 3],
  ['toggle on knob vs on track', ['input:where([type="checkbox"][role="switch"])::before', 'input:where([type="checkbox"][role="switch"]):checked::before'], 'background', ['input:where([type="checkbox"][role="switch"])', 'input:where([type="checkbox"][role="switch"]):checked'], 'background-color', 3],
  ['toggle indeterminate vs page', ['.rmsw:indeterminate'], 'background-color', BODY, 'background', 3],
  ['received message', ['.message'], 'color', ['.message-received'], 'background-color', 4.5],
  ['sent message', ['.message'], 'color', ['.message-send'], 'background-color', 4.5],
  ['card label', BODY, 'color', ['.cardlabel'], 'background-color', 4.5],
  ['card border vs page', ['.cardlayout'], 'border-color', BODY, 'background', 3],
  ['mailbox cooldown chip', BODY, 'color', ['.mbx-cooldown'], 'background'.replace('background', 'background'), 4.5],
  ['mailbox held chip', BODY, 'color', ['.mbx-held'], 'background', 4.5],
  ['mailbox legend text', ['.mbx-legend'], 'color', BODY, 'background', 4.5],
  ['mailbox stale text', ['.mbx-stale'], 'color', BODY, 'background', 4.5],
  ['warn box', BODY, 'color', ['.mbx-warn'], 'background', 4.5],
  ['remote ok text', ['.rmok'], 'color', BODY, 'background', 4.5],
  ['remote bad text', ['.rmbad'], 'color', BODY, 'background', 4.5],
  ['remote armed chip', BODY, 'color', ['.rmarmed'], 'background', 4.5],
  ['remote saved chip', BODY, 'color', ['#content_inner .rmchip.rmsaved'], 'background', 4.5],
  ['neighbours own row', BODY, 'color', ['#content_inner tr.nbr-me td'], 'background-color', 4.5],
  ['neighbours super-node row', BODY, 'color', ['#content_inner tr.nbr-super td'], 'background-color', 4.5],
  ['neighbours E_self row', BODY, 'color', ['#content_inner tr.nbr-eself td'], 'background-color', 4.5],
  ['AU hint text', ['#au_hint'], 'color', BODY, 'background', 4.5],
  // WEB-A11Y-02: a disabled button keeps readable text (the AU button shows progress in it) and a visible border
  ['disabled button text', ['#content_inner button', '#content_inner button:disabled'], 'color', ['#content_inner button', '#content_inner button:disabled'], 'background-color', 4.5],
  ['disabled button border vs green AU row', ['#content_inner button', '#content_inner button:disabled'], 'border-color', ['#content_inner tr.au-green td'], 'background-color', 3],
  ['disabled button border vs page', ['#content_inner button', '#content_inner button:disabled'], 'border-color', BODY, 'background', 3],
  ['queue bar empty cell vs page', ['.mcq-cell-empty'], 'border-color', BODY, 'background', 1.0],
];
for (const theme of ['light', 'dark']) {
  for (const [name, fgc, fgp, bgc, bgp, min] of pairs) {
    // an unset colour falls back to the body colour / page background (inheritance)
    let fg = colour(fgc, fgp, theme) || (fgp === 'color' ? colour(BODY, 'color', theme) : null);
    let bg = colour(bgc, bgp, theme) || (bgp.startsWith('background') ? colour(BODY, 'background', theme) : null);
    if (fgp === 'border-color' && !fg) { const bd = resolve(lookup(fgc, 'border', theme), theme); const m = bd && bd.match(/(#[0-9a-fA-F]{3,8}|rgb[^)]*\))/); fg = m ? parseColor(m[1]) : null; }
    if (!fg || !bg) { check(theme + ' ' + name + ': colours resolvable', false, 'fg=' + fg + ' bg=' + bg); continue; }
    const r = ratio(fg, bg);
    check(theme + ' ' + name + ' ' + r.toFixed(2) + ':1 >= ' + min, r >= min, r.toFixed(2));
  }
}

// ---- WEB-TD-01 stray-light targets: body text >= 7:1, secondary text >= 5.5:1, outlines and controls >= 3:1 ----------------
// Every pair above that asks for 4.5:1 is text: body text unless listed in SECONDARY. Pairs at 3:1 are outlines/controls/icons and
// keep 3:1. Extra pairs cover the --mcmute secondary text and control outlines on the table surface. A pair that misses its new
// target is KNOWN-LOW: reported, not failing. A miss that is NOT listed in KNOWN_LOW fails (the palette must not get worse); a
// KNOWN_LOW entry that now passes is reported so it can be removed. The palette itself is the operator's call.
const SECONDARY = new Set(['disabled button text', 'mailbox legend text', 'mailbox stale text', 'AU hint text', 'remote ok text', 'remote bad text', 'secondary text (--mcmute) on page', 'secondary text (--mcmute) on table']);
const extraPairs = [
  ['secondary text (--mcmute) on page', ['.mbx-legend'], 'color', BODY, 'background', 5.5],
  ['secondary text (--mcmute) on table', ['.mbx-legend'], 'color', ['#content_inner > table'], 'background', 5.5],
  ['control border (--mcbord) vs table', ['select'], 'border-color', ['#content_inner > table'], 'background', 3],
  ['tab/button outline vs page', ['#content_inner .mctab'], 'border-color', BODY, 'background', 3],
  ['tab selected: text', BODY, 'color', ['#content_inner .mctab-on'], 'background-color', 7],
  ['tab idle: text', BODY, 'color', ['#content_inner .mctab'], 'background-color', 7],
];
const KNOWN_LOW = new Set([]);
const lowRows = [];
for (const theme of ['light', 'dark']) {
  for (const [name, fgc, fgp, bgc, bgp, min] of [...pairs, ...extraPairs]) {
    if (min < 3) continue; // decorative fill pairs (nav hover tile, queue bar, toggle knob fill) keep their own floor
    const target = min === 3 ? 3 : SECONDARY.has(name) ? 5.5 : 7;
    let fg = colour(fgc, fgp, theme) || (fgp === 'color' ? colour(BODY, 'color', theme) : null);
    let bg = colour(bgc, bgp, theme) || (bgp.startsWith('background') ? colour(BODY, 'background', theme) : null);
    if (fgp === 'border-color' && !fg) { const bd = resolve(lookup(fgc, 'border', theme), theme); const m = bd && bd.match(/(#[0-9a-fA-F]{3,8}|rgb[^)]*\))/); fg = m ? parseColor(m[1]) : null; }
    if (!fg || !bg) { check('target ' + theme + ' ' + name + ': colours resolvable', false); continue; }
    const r = ratio(fg, bg);
    const key = theme + ' ' + name;
    if (r >= target) {
      check('target ' + key + ' ' + r.toFixed(2) + ':1 >= ' + target + (KNOWN_LOW.has(key) ? '  (now passes: remove from KNOWN_LOW)' : ''), true);
    } else if (KNOWN_LOW.has(key)) {
      console.log('KNOWN-LOW target ' + key + ' ' + r.toFixed(2) + ':1 < ' + target);
      lowRows.push([key, r.toFixed(2), target]);
    } else {
      check('target ' + key + ' ' + r.toFixed(2) + ':1 >= ' + target, false, r.toFixed(2));
      lowRows.push([key + ' (NEW)', r.toFixed(2), target]);
    }
  }
}
console.log('KNOWN-LOW total: ' + lowRows.length);

// ---- font sizes -------------------------------------------------------------------------------------------------
const sizes = new Set();
for (const r of rules) {
  if (r.sel === 'html' || !('font-size' in r.decl)) continue;
  if (r.decl['font-size'] === 'inherit') continue;
  sizes.add(r.decl['font-size']);
}
for (const m of WF.matchAll(/font-size:\s*([^;"\\}]+)/g)) {
  const v = m[1].trim();
  if (/^\d+(\.\d+)?px$/.test(v) && !/63(\.5)?px/.test(v) && v !== '12px' && v !== '14px') sizes.add(v);
}
const tokens = [...(lookup([':root'], '--fs-s', 'light') ? [1] : []), ...(lookup([':root'], '--fs-xl', 'light') ? [1] : [])];
check('font sizes: ' + [...sizes].join(', ') + ' (<= 4 distinct)', sizes.size <= 4, sizes.size);
check('every font-size is a --fs-* token', [...sizes].every((s) => /^var\(--fs-(s|m|l|xl)\)$/.test(s)), [...sizes].join(' '));
check('font tokens defined', tokens.length === 2);

// ---- nav icons ----------------------------------------------------------------------------------------------------
// IMAGE-SLIM-01: the nav icons are <i class="ic ic-NAME"> CSS masks (mc.css) painted in the button's text colour, so every
// icon follows --navfg / --navselfg in both themes; no inline SVG and no hard-coded icon colour is left in the page.
const navLines = WF.split('\n').filter((l) => l.includes('class=\\"nav_button') && l.includes('<i class=\\"ic ic-'));
check('nav icon buttons found (>= 8)', navLines.length >= 8, navLines.length);
check('no inline <svg> or <img> is left in a nav button', !WF.split('\n').some((l) => l.includes('class=\\"nav_button') && /<svg|<img/.test(l)));
const icNames = navLines.map((l) => (l.match(/ic ic-(\w+)/) || [])[1]);
const icMissing = icNames.filter((n) => lookup(['.ic-' + n], '--i', 'light') === undefined);
check('every nav icon class has its mask image in mc.css', icMissing.length === 0, icMissing.join(','));
const icDefs = css.split('\n').filter((l) => /^\.ic-\w+\{--i:/.test(l));
check('every .ic-* mask is one complete SVG data URI (xmlns, closed, single-quoted attributes, # escaped)', icDefs.length >= 8 && icDefs.every((l) => /^\.ic-\w+\{--i:url\("data:image\/svg\+xml,<svg xmlns='http:\/\/www\.w3\.org\/2000\/svg'[^"#]*<\/svg>"\)\}$/.test(l) || /^\.ic-\w+\{--i:url\("data:image\/svg\+xml,<svg [^"#]*xmlns='http:\/\/www\.w3\.org\/2000\/svg'[^"#]*<\/svg>"\)\}$/.test(l)), icDefs.length);
check('the mask is painted in the text colour (background-color:currentColor)', lookup(['.ic'], 'background-color', 'light') === 'currentColor', lookup(['.ic'], 'background-color', 'light'));
check('no icon mask hard-codes white (#fff / %23fff / white)', !/(?:%23f{3,6}\b|#f{3,6}\b|white)/i.test(css.split('\n').filter((l) => /^\.ic-/.test(l)).join('\n')));
// without the mask an icon is a solid square, without a paint it is empty
const icRule = (css.split('\n').find((l) => l.startsWith('.ic {')) || '');
check('.ic masks with and without the -webkit- prefix', ['-webkit-mask', ';mask'].every((k) => icRule.includes(k + ':var(--i) center/contain no-repeat;')), icRule);
check('every icon mask has a visible stroke or fill', icDefs.every((l) => /(?:stroke|fill)\s*[=:]\s*'?(?:%23|black)/.test(l) || !/fill='none'|fill:none/.test(l)), icDefs.filter((l) => !/(?:stroke|fill)\s*[=:]\s*'?(?:%23|black)/.test(l) && /fill='none'|fill:none/.test(l)).map((l) => l.slice(0, 20)).join(','));
const icUnused = icDefs.map((l) => l.match(/^\.ic-(\w+)/)[1]).filter((n) => !icNames.includes(n));
check('no unused .ic-* rule', icUnused.length === 0, icUnused.join(','));
check('forced-colors mode keeps the icons visible', /@media \(forced-colors:active\) \{\.ic \{background-color:ButtonText;\}\}/.test(css));
check('the logo art is the background of #mc_logo', /^#mc_logo \{[^\n]*background:url\("data:image\/svg\+xml,<svg [^"#]*<path[^"#]*<\/svg>"\)/m.test(css));
check('nav_button sets an explicit colour', lookup(['.nav_button'], 'color', 'light') !== undefined);
// WEB-NAV-03 (replaces the WEB-NAV-02 75 % button): the button fills the bar up to a small left inset, right-aligned so
// the active one still touches the content area; no colour border eats the icon's room; the icon has a fixed size
// (24 px desktop, 20 px phone) instead of 90 % of what border and padding leave (was 18.9 px at 60 px, 13.6 px at 42 px)
const navW = lookup(['.nav_button'], 'width', 'light') || '';
check('nav_button fills the bar up to a left inset (calc(100% - ...))', /^calc\(100% - [^)]*var\(--widthfactor\)\)?\)$/.test(navW), navW);
check('nav_button is right-aligned (margin-left auto, right 0)', /^calc\(.*\) 0(px)? calc\(.*\) auto$/.test(lookup(['.nav_button'], 'margin', 'light') || ''), lookup(['.nav_button'], 'margin', 'light'));
check('nav_button has no border that eats the icon room', /^(0|none)(px)?$/.test(lookup(['.nav_button'], 'border', 'light') || ''), lookup(['.nav_button'], 'border', 'light'));
check('nav_button sizes padding inside its width (box-sizing border-box)', lookup(['.nav_button'], 'box-sizing', 'light') === 'border-box', lookup(['.nav_button'], 'box-sizing', 'light'));
check('nav icon has a fixed size (var(--navicon))', lookup(['.nav_button>i'], 'width', 'light') === 'var(--navicon)' && lookup(['.nav_button>i'], 'height', 'light') === 'var(--navicon)', lookup(['.nav_button>i'], 'width', 'light'));
check('nav icon is 24 px on the desktop', lookup([':root'], '--navicon', 'light') === '24px', lookup([':root'], '--navicon', 'light'));
const cssFlat = css.replace(/\/\*[\s\S]*?\*\//g, '');
check('phone (max-width:600px) gets a 20 px icon and the 0.7 bar', /@media screen and \(max-width:600px\)\s*\{[^@]*--widthfactor:0\.7;[^@]*--navicon:20px;/.test(cssFlat));
check('windows from 601 px keep the full bar (--widthfactor 1.0)', /@media screen and \(min-width:601px\)\s*\{[^@]*--widthfactor:1\.0;/.test(cssFlat));
check('nav_layer hides the scrollbar (scrollbar-width:none)', lookup(['#nav_layer'], 'scrollbar-width', 'light') === 'none');
check('nav_layer hides the WebKit scrollbar (display:none)', lookup(['#nav_layer::-webkit-scrollbar'], 'display', 'light') === 'none');

// ---- stray hard-coded colours in the CSS (should be palette variables) -------------------------------------------------
const hardCss = [];
for (const r of rules) {
  if (r.media !== null || r.sel === ':root') continue;
  for (const [p, v] of Object.entries(r.decl)) {
    if (/^(color|background(-color)?|border(-color|-bottom|-top)?|fill)$/.test(p) && /#[0-9a-fA-F]{3,6}\b|rgb\(|\bblack\b|\bwhite\b/.test(v.replace(/url\([^)]*\)/g, ''))) hardCss.push(r.sel + '{' + p + ':' + v + '}');
  }
}
// allowed: fixed-colour surfaces that keep their own contrast pair (header bar, logo, loader, red button text, queue bar)
const allowed = /^(#head_layer|#mc_logo|\.loader|#content_inner button\.au-red|\.mcq-cell-wait|\.mcq-util-track|\.mcq-cell-empty|\.rmdet|#spectrum_display|\.symtile|\.symt|\.symov)\b/;   // .symtile/.symt/.symov: APRS symbol tiles keep a white ground and a black overlay letter in every theme (the sprite art is drawn for white)  // .rmdet: literal pinned by webgui_rm_test, overridden by '#content_inner .rmdet'
const stray = hardCss.filter((s) => !allowed.test(s));
check('no stray hard-coded colours in rules (' + stray.length + ')', stray.length === 0, stray.join(' | '));
check('login error colour from palette', !/color:#[0-9a-fA-F]{3,6}/.test(LOGIN));

// ---- nav icon contrast: the setup cog is a mask like the others (was a white <img> with an invert filter), so the nav icon
// checks above (colour on tile background, normal / hover / selected, both themes) cover it; the old <img> checks are gone.

// ---- handler-emitted colours (inline style=, JS colour literals) -------------------------------------------------------
// Everything outside the two <style> blocks and the nav buttons is scanned: a text colour literal must reach 4.5:1 on the
// page background (and on the table background) in BOTH palettes, an inline background must keep the inherited body text at
// 4.5:1, any other colour (stroke, fill, bar) 3:1 against its surface. The Spectrum SVG surface is the #spectrum_display
// background when the CSS pins one. Palette variables (var(--mc*)) are resolved per theme; raw literals are theme-invariant.
function lineOf(src, idx) { return src.slice(0, idx).split('\n').length; }
// The CSS is no longer in the .cpp files (web/mc.css), so nothing there is skipped; the static JS moved to web/mc.js and
// web/mcrm.js and is scanned as plain text (no C string literals).
const skipRanges = { WF: [], RM: [], JS: [] };
const MCJS = fs.readFileSync(path.join(DIR, 'web', 'mc.js'), 'utf8');
const MCRM = fs.readFileSync(path.join(DIR, 'web', 'mcrm.js'), 'utf8');
const specStart = WF.split('\n').findIndex((l) => l.includes('id=\\"spectrum_display\\"')) + 1;
let specEnd = specStart;
WF.split('\n').forEach((l, i) => { if (i + 1 > specStart && specEnd === specStart && l.includes('</svg>')) specEnd = i + 1; });
// the MeshCom logo is a fixed black tile (#mc_logo, same in both themes): its own artwork colours are not page text
const logoStart = WF.split('\n').findIndex((l) => l.includes('id=\\"mc_logo\\"')) + 1;
let logoEnd = logoStart;
WF.split('\n').forEach((l, i) => { if (i + 1 > logoStart && logoEnd === logoStart && l.includes('</svg>')) logoEnd = i + 1; });
if (WF.split('\n')[logoStart - 1].includes('</svg>')) logoEnd = logoStart;   // IMAGE-SLIM-01: the logo art is CSS now, the element is one line
check('logo SVG range found', logoStart > 0 && logoEnd >= logoStart, logoStart + '-' + logoEnd);
// literals that are knowingly outside the contrast scan (none since WEB-DARK-02)
const followUp = [];
// WEB-DARK-02: chart segments sit on the track (--mcempty), not on the page: dark values need 3:1 against the dark track
// (WCAG 1.4.11). The light palette is the unchanged pre-dark look and is not re-judged here.
const chartSeg = /var colors=\[/;
const TOK = /#[0-9a-fA-F]{6}\b|#[0-9a-fA-F]{3}\b|rgba?\([^)]*\)|var\(--[\w-]+\)|(?<=[:=]\s*['"]?)(?:black|white|grey|gray)\b/g;
const surfaceCol = (theme, inSpec) => {
  if (inSpec) { const sb = colour(['#spectrum_display'], 'background-color', theme); if (sb) return sb; }
  return colour(BODY, 'background', theme);
};
let scanned = 0;
for (const [fname, src] of [['web_functions.cpp', WF], ['web_rm_page.cpp', RM], ['web/mc.js', MCJS], ['web/mcrm.js', MCRM]]) {
  const key = fname === 'web_functions.cpp' ? 'WF' : fname === 'web_rm_page.cpp' ? 'RM' : 'JS';
  const lit = key === 'JS' ? (x) => x : literals;
  // JS variables that feed `color:'+NAME` are text colours
  const textVars = new Set([...lit(src).matchAll(/(?<![-\w])color:'\+(\w+)/g)].map((m) => m[1]));
  src.split('\n').forEach((raw, i) => {
    const ln = i + 1;
    if (/^\s*\/\//.test(raw) || skipRanges[key].some(([x, y]) => ln >= x && ln <= y)) return;
    if (key === 'WF' && ln >= logoStart && ln <= logoEnd) return;
    if (raw.includes('class=\\"nav_button') || raw.includes('base64,')) return;
    const t = key === 'JS' ? raw : literals(raw.replace(/\/\/.*$/, (m) => (m.includes('"') ? m : '')));
    if (!t) return;
    const inSpec = key === 'WF' && ln >= specStart && ln <= specEnd;
    const varAssign = (t.match(/var\s+(\w+)\s*=/) || [])[1];
    for (const m of t.matchAll(TOK)) {
      const before = t.slice(0, m.index);
      let role = 'other';
      if (/(?<![-\w])color\s*:\s*['"]?$/.test(before) || /\.style\.color\s*=\s*'?$/.test(before)) role = 'text';
      else if ((/background(?:-color)?\s*:\s*['"]?$/.test(before) || /\.style\.background\s*=\s*$/.test(before)) &&
               /<(?:tr|td|th|table|p)\b[^<>]*$/.test(before)) role = 'bg';  // inline background of a text container (bars are 'other')
      else if (varAssign && textVars.has(varAssign)) role = 'text';
      if (role === 'other' && /^var\(--fs-/.test(m[0])) continue;
      if (followUp.some((re) => re.test(t))) continue;
      scanned++;
      const res = [];
      let ok = true;
      const seg = chartSeg.test(t);
      for (const theme of ['light', 'dark']) {
        if (seg && theme === 'light') continue;
        const c = parseColor(resolve(m[0], theme));
        if (!c) continue;
        const surf = seg ? parseColor(resolve('var(--mcempty)', theme)) : surfaceCol(theme, inSpec);
        const tbl = colour(['#content_inner > table'], 'background', theme);
        let r, min;
        if (role === 'text') { r = Math.min(ratio(c, surf), inSpec ? 99 : ratio(c, tbl)); min = 4.5; }
        else if (role === 'bg') { r = ratio(colour(BODY, 'color', theme), c); min = 4.5; }
        else { r = ratio(c, surf); min = 3; }
        res.push(theme + ' ' + r.toFixed(2));
        if (r < min) ok = false;
      }
      if (!res.length) continue;
      check(fname + ':' + ln + ' ' + role + ' ' + m[0] + ' [' + res.join(', ') + ']', ok,
        t.trim().slice(0, 100));
    }
  });
}
check('handler colour scan found literals (>= 10)', scanned >= 10, scanned);
check('Spectrum SVG sits on a pinned surface', !!colour(['#spectrum_display'], 'background-color', 'light') && !!colour(['#spectrum_display'], 'background-color', 'dark'));

// ---- optional screenshots -----------------------------------------------------------------------------------------
if (process.env.THEME_SHOTS) {
  (async () => {
    let pw; try { pw = require('playwright'); } catch (e) { pw = require('/opt/node-tools/node_modules/playwright'); }
    const { chromium } = pw;
    const dir = process.env.THEME_SHOTS;
    const navBtn = (cls, svg) => '<button class="nav_button ' + cls + '">' + svg + '</button>';
    const svg = '<svg viewBox="0 0 24 24" fill="none" xmlns="http://www.w3.org/2000/svg"><path d="M12 3a9 9 0 100 18 9 9 0 000-18zM12 8v5M12 16v.5" stroke="currentColor" stroke-width="2" stroke-linecap="round"/></svg>';
    const html = '<!doctype html><html><head><style>' + css + '</style></head><body>' +
      '<div id="nav_layer">' + navBtn('nbactive', svg) + navBtn('', svg) + navBtn('', svg) + '</div>' +
      '<div id="head_layer"><p class="font-small">Meshcom 4.40</p><p class="font-bold">DK5EN-1</p></div>' +
      '<div id="content_layer"><div id="content_title"><b>Node Information</b></div><div id="content_inner">' +
      '<table><thead><tr><td>Key</td><td>Value</td></tr></thead><tr><td>Call</td><td>DK5EN-1</td></tr><tr><td>Mode</td><td>LoRa</td></tr>' +
      '<tr class="au-green"><td>Auto update</td><td>up to date</td></tr></table><br>' +
      '<button>Refresh</button> <button class="au-red">Install now</button> <button disabled>Disabled</button> ' +
      '<a href="#">link</a> <input type="text" value="input"> <input type="checkbox" role="switch"> <input type="checkbox" role="switch" checked>' +
      '<div class="message message-received"><div><p>received</p></div></div><div class="message message-send"><div><p>sent</p></div></div>' +
      '<div class="cardlayout"><label class="cardlabel">Card</label><div class="mbx-warn">warning box</div></div>' +
      '</div></div></body></html>';
    const br = await chromium.launch();
    for (const scheme of ['light', 'dark']) {
      const pg = await br.newPage({ colorScheme: scheme, viewport: { width: 900, height: 700 } });
      await pg.setContent(html);
      await pg.screenshot({ path: path.join(dir, 'theme-' + scheme + '.png') });
    }
    await br.close();
    console.log('screenshots written to ' + dir);
  })();
}

console.log(failures ? failures + ' FAILED' : 'all passed');
process.exitCode = failures ? 1 : 0;
