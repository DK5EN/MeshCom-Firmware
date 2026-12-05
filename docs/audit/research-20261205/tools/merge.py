"""Merge condenser pattern files into the audit checklist.

Always starts from the pristine backup and writes the target, so it is re-runnable.
Inputs: patterns.json (parse.py), spec.py (new sections and overrides),
        highest_yield.md and header.py (hand-written parts, optional).
"""
from __future__ import annotations

import importlib.util
import json
import os
import re
import sys

HERE = os.path.dirname(os.path.abspath(__file__))
ORIG = '/tmp/audit-research/software-audit.orig-20261205.md'
TARGET = sys.argv[1] if len(sys.argv) > 1 else '/tmp/audit-research/merge/out.md'


def load_spec():
    s = importlib.util.spec_from_file_location('spec', os.path.join(HERE, 'spec.py'))
    m = importlib.util.module_from_spec(s)
    s.loader.exec_module(m)
    return m


# ---------------------------------------------------------------- text cleaning
IDLIKE = re.compile(r'^(?:[A-Za-z][A-Za-z0-9]*[-#][A-Za-z0-9#/.-]+|[0-9a-f]{7,10}|up#\d+)')


def _drop_bare_numbers(m: re.Match) -> str:
    """In an id list like (T3, 127, D2-06) drop bare row numbers."""
    parts = re.split(r'(,\s*|;\s*)', m.group(1))
    items = parts[0::2]
    if not any(IDLIKE.match(x.strip()) for x in items) or not any(re.fullmatch(r'\d{1,3}', x.strip()) for x in items):
        return m.group(0)
    keep = [x for x in items if not re.fullmatch(r'\d{1,3}', x.strip())]
    return '(' + ', '.join(k.strip() for k in keep) + ')'


def clean(t: str, strip_l: bool = False) -> str:
    """Remove references that only make sense inside the research scratch files."""
    t = t.replace('()', '\x00')
    if strip_l:
        t = re.sub(r'(?<![\w-])L\d{1,3}\s*(?:to|-|–)\s*L\d{1,3}\b', 'L0', t)
        t = re.sub(r'(?:,\s*|;\s*|\band\s+)?(?<![\w-])L\d{1,3}\b', '', t)
    t = re.sub(r'\(([^()]{3,200})\)', _drop_bare_numbers, t)
    t = re.sub(r'\b[Cc]ensus[- ]?\(\s*[A-Z]{0,2}-?\d+(?:\s*[/,]\s*[A-Z]{0,2}-?\d+)*\s*\)', 'census', t)
    t = re.sub(r'\b[Cc]ensus[- ][A-Z]{1,2}-?\d+[a-z]?(?:\s*/\s*(?:[A-Z]{0,2}-?\d+[a-z]?|[a-z]\b))*', 'census', t)
    t = re.sub(r'\b[Cc]ensus \d+(?:/\d+)+', 'census', t)
    t = re.sub(r'\bCEN-\d+\b', 'census', t)
    t = re.sub(r'\s*\((?:rows?|row-lines?) [\d, and-]+\)', '', t)
    t = re.sub(r',?\s*\brows? \d+(?:\s*(?:,|and|/)\s*\d+)*', '', t)
    t = re.sub(r'\s*\(notes?\)', '', t)
    for _ in range(3):
        t = re.sub(r'census(?:\s*[,;/]\s*census)+', 'census', t)
        t = re.sub(r'\(\s*[;,]\s*', '(', t)
        t = re.sub(r'\s*[;,]\s*\)', ')', t)
        t = re.sub(r'[;,]\s*([;,])', r'\1', t)
        t = re.sub(r' ?\(\s*\)', '', t)
    t = re.sub(r'  +', ' ', t)
    t = re.sub(r' ([.,;:])(\s|$)', r'\1\2', t)
    return t.replace('\x00', '()')


def dedent(lines: list[str]) -> list[str]:
    body = [ln for ln in lines if ln.strip()]
    if not body:
        return []
    ind = min(len(ln) - len(ln.lstrip(' ')) for ln in body)
    return [ln[ind:].rstrip() for ln in lines if ln.strip()]


NONE = re.compile(r'^(none|omit|n/?a|-|—)\b', re.I)


def field(p: dict, name: str) -> list[str]:
    return p['fields'].get(name, [])


def bullets_of(p: dict) -> list[str]:
    """Draft bullets as markdown lines; Flags/tools appended to the last bullet."""
    lines = dedent(field(p, 'Draft'))
    out: list[str] = []
    for ln in lines:
        ln = clean(ln, p['id'].startswith('W-'))
        if ln.startswith('- '):
            out.append(ln)
        elif out:
            out[-1] += ' ' + ln.strip()
        else:
            out.append('- ' + ln.strip())
    tools = [re.sub(r'^\s*-\s+', '', x).strip() for x in field(p, 'Flags/tools') if x.strip()]
    tools = [clean(x, p['id'].startswith('W-')) for x in tools if not NONE.match(x)]
    if tools and out:
        txt = '; '.join(tools).rstrip('.')
        if not NONE.match(txt):
            out[-1] = out[-1].rstrip() + ' *Tools:* ' + txt + '.'
    if not out:
        ev = [clean(re.sub(r'^\s*-\s+', '', x).strip()) for x in field(p, 'Evidence') if x.strip()]
        ev = [e for e in ev if e and not NONE.match(e)]
        if ev:
            out.append('- **Further MeshCom evidence, ' + p['name'].rstrip('.') + ':** ' + '; '.join(ev) + '.')
    return out


def greps_of(p: dict) -> list[str]:
    out = []
    for ln in field(p, 'Grep'):
        ln = re.sub(r'^\s*-\s+', '', ln).strip()
        if not ln or NONE.match(ln) or ln.startswith('```'):
            continue
        ln = clean(ln, p['id'].startswith('W-'))
        m = re.match(r'^`([^`]+)`\s*(.*)$', ln)
        if m and '`' not in m.group(2):
            rest = m.group(2).strip().lstrip(';,').strip()
            ln = m.group(1) + (('   # ' + rest.strip('()')) if rest else '')
        out.append(ln)
    return out


def yield_of(p: dict) -> str:
    m = re.search(r'Yield:\s*(high|medium|low)', ' '.join(field(p, 'Rows')), re.I)
    return m.group(1).lower() if m else 'medium'


XREF: dict[str, tuple[str, str]] = {}   # pattern id -> (target key, lead-in)
PID = re.compile(r'\b((?:A1|A2|B1|B2|C1|C2|C3|D1|D2|E1|E2|F1|F2|G1|G2|S|U|W|X)-\d{2})\b(?![\w-])')


def label(key: str) -> str:
    return ('Appendix ' + key) if key[0] in 'ABC' else '§' + key


def xref(text: str, own: dict, own_key: str) -> str:
    """Replace condenser pattern ids (same topic prefix only) by section references."""
    prefix = own['id'].rsplit('-', 1)[0]

    def rep(m: re.Match) -> str:
        pid = m.group(1)
        if pid.rsplit('-', 1)[0] != prefix and prefix != 'X':
            return pid                      # a MeshCom defect id that looks alike
        if pid not in XREF:
            return pid
        key, lead = XREF[pid]
        if key == own_key:
            return f'"{lead}" in this subsection' if lead and pid != own['id'] else 'this item'
        return label(key)
    t = PID.sub(rep, text)
    for _ in range(3):
        t = re.sub(r'((?:§|Appendix )[\w.]+)(?:,| and| or|/)\s*\1\b', r'\1', t)
    return t


# ---------------------------------------------------------------- audit file index
def index(lines: list[str]) -> list[tuple[int, int, str]]:
    """(line, level, key) for every real heading (outside code fences)."""
    out, fence = [], False
    for i, ln in enumerate(lines):
        if ln.startswith('```'):
            fence = not fence
            continue
        if fence:
            continue
        m = re.match(r'^(#{2,3}) (.*)$', ln)
        if not m:
            continue
        level, title = len(m.group(1)), m.group(2)
        key = None
        k = re.match(r'^(\d+)\. ', title)
        if level == 2 and k:
            key = k.group(1)
        k = re.match(r'^(\d+\.\d+) ', title)
        if level == 3 and k:
            key = k.group(1)
        k = re.match(r'^(B\.\d+) ', title)
        if level == 3 and k:
            key = k.group(1)
        k = re.match(r'^Appendix ([AB])', title)
        if level == 2 and k:
            key = k.group(1)
        if title.startswith('Highest-Yield'):
            key = 'HY'
        out.append((i, level, key or ('?' + title[:20])))
    return out


def span(idx, key: str, nlines: int) -> tuple[int, int]:
    for n, (i, level, k) in enumerate(idx):
        if k == key:
            for j, lv, _ in idx[n + 1:]:
                if lv <= level:
                    return i, j
            return i, nlines
    raise KeyError(key)


def trim_end(lines: list[str], start: int, end: int) -> int:
    """Last content line + 1 inside [start, end): skips trailing blanks and '---'."""
    e = end
    while e > start and (not lines[e - 1].strip() or lines[e - 1].strip() == '---'):
        e -= 1
    return e


def render_grep_block(greps: list[str]) -> list[str]:
    seen, uniq = set(), []
    for g in greps:
        if g not in seen:
            seen.add(g)
            uniq.append(g)
    return ['**Grep patterns:**', '```'] + uniq + ['```']


SEV = {'high': 'HIGH', 'medium': 'MEDIUM', 'low': 'LOW'}


def main() -> None:
    spec = load_spec()
    data = json.load(open(os.path.join(HERE, 'patterns.json')))
    pats = {p['id']: p for f in data for p in f['patterns']}
    lines = open(ORIG, encoding='utf-8').read().split('\n')
    idx = index(lines)
    keys = {k for _, _, k in idx}

    # ---- resolve targets
    target: dict[str, str] = {}
    newsubs: dict[str, dict] = {}
    for sec in spec.NEW_SUBSECTIONS:
        newsubs[sec['key']] = sec
        for pid in sec['pids']:
            if pid in target:
                print('DUPLICATE in spec:', pid, target[pid], sec['key'])
            target[pid] = sec['key']
    for pid, k in spec.OVERRIDES.items():
        target[pid] = k
    unresolved = []
    for pid, p in pats.items():
        if pid in target:
            continue
        home = ' '.join(field(p, 'Home'))
        head = home.split('NEW SECTION')[0] if not home.strip().startswith('NEW SECTION') else ''
        m = re.search(r'§\s?(\d+\.\d+)', head) or re.search(r'(?:Appendix |§)(B\.\d+)', head)
        if m and m.group(1) in keys:
            target[pid] = m.group(1)
        else:
            unresolved.append((pid, p['name'][:60], home[:90]))
    bad = [(pid, k) for pid, k in target.items() if k not in keys and k not in newsubs]
    missing = [pid for sec in spec.NEW_SUBSECTIONS for pid in sec['pids'] if pid not in pats]
    if unresolved or bad or missing:
        for u in unresolved:
            print('UNRESOLVED', *u, sep=' | ')
        print('BAD TARGET', bad)
        print('SPEC PID NOT FOUND', missing)
        if '--force' not in sys.argv:
            sys.exit(1)

    for pid, k in target.items():
        if pid in pats:
            first = next((b for b in bullets_of(pats[pid])), '')
            m = re.match(r'- \*\*(.+?)\*\*', first)
            XREF[pid] = (k, m.group(1).rstrip(':.') if m else '')

    by_key: dict[str, list[dict]] = {}
    for pid in sorted(target, key=lambda x: (re.sub(r'\d+$', '', x), int(re.search(r'(\d+)$', x).group(1)))):
        if pid in pats:
            by_key.setdefault(target[pid], []).append(pats[pid])

    ops: list[tuple[int, list[str]]] = []   # (insert before line i, lines)
    log: list[str] = []

    # ---- existing subsections
    for key, plist in by_key.items():
        if key in newsubs:
            continue
        s, e = span(idx, key, len(lines))
        bl = [xref(b, p, key) for p in plist for b in bullets_of(p)]
        gr = [xref(g, p, key) for p in plist for g in greps_of(p)]
        log.append(f'{key}: +{len(bl)} bullets, +{len(gr)} greps from {[p["id"] for p in plist]}')
        # bullet list end
        w = [i for i in range(s, e) if lines[i].startswith('**What to look for')]
        if w:
            j = w[-1] + 1
            last = j
            while j < e:
                ln = lines[j]
                if ln.startswith('- ') or (ln.startswith(' ') and ln.strip()):
                    last = j + 1
                elif ln.strip() == '':
                    nxt = next((lines[q] for q in range(j + 1, e) if lines[q].strip()), '')
                    if not (nxt.startswith('- ') or nxt.startswith('  ')):
                        break
                else:
                    break
                j += 1
            ops.append((last, bl))
            bl = []
        # grep block
        g0 = [i for i in range(s, e) if lines[i].startswith('**Grep patterns')]
        if g0 and gr:
            f1 = next((i for i in range(g0[-1], e) if lines[i].startswith('```')), None)
            f2 = next((i for i in range(f1 + 1, e) if lines[i].startswith('```')), None) if f1 is not None else None
            if f2 is not None:
                have = set(lines[f1 + 1:f2])
                ops.append((f2, [g for g in dict.fromkeys(gr) if g not in have]))
                gr = []
        tail: list[str] = []
        if bl:
            tail += ['', '**Added from the MeshCom defect history (2026-12):**'] + bl
        if gr:
            tail += [''] + render_grep_block(gr)
        if tail:
            ops.append((trim_end(lines, s, e), tail))

    for key, txt in getattr(spec, 'SEE_ALSO', {}).items():
        s_, e_ = span(idx, key, len(lines))
        ops.append((trim_end(lines, s_, e_), ['', '**See also:** ' + txt]))

    # ---- new subsections under existing sections, new sections, appendix
    def render_sub(sec: dict, level: str = '###') -> list[str]:
        plist = by_key.get(sec['key'], [])
        bl = [xref(b, p, sec['key']) for p in plist for b in bullets_of(p)]
        gr = [xref(g, p, sec['key']) for p in plist for g in greps_of(p)]
        ys = [yield_of(p) for p in plist]
        sev = SEV['high' if 'high' in ys else 'medium' if 'medium' in ys else 'low']
        out = ['', f'{level} {sec["key"]} {sec["title"]}', '']
        if sec.get('text'):
            out += sec['text'].strip('\n').split('\n') + ['']
        if bl:
            out += ['**What to look for:**'] + bl + ['']
        if sec.get('why'):
            out += ['**Why it matters:** ' + sec['why'], '']
        if gr:
            out += render_grep_block(gr) + ['']
        if bl:
            out += [f'**Severity:** {sec.get("severity", sev)}']
        log.append(f'{sec["key"]} (new): {len(bl)} bullets, {len(gr)} greps from {[p["id"] for p in plist]}')
        return out

    by_parent: dict[str, list[dict]] = {}
    for sec in spec.NEW_SUBSECTIONS:
        by_parent.setdefault(sec['parent'], []).append(sec)

    toc_new: list[str] = []
    for parent, secs in by_parent.items():
        if parent in keys:                       # existing top-level section or Appendix
            s, e = span(idx, parent, len(lines))
            block: list[str] = []
            for sec in secs:
                block += render_sub(sec)
            ops.append((trim_end(lines, s, e), block))
    # new top-level sections go before Appendix A, new appendices at the end of the file
    a_start, _ = span(idx, 'A', len(lines))
    top_block: list[str] = []
    end_block: list[str] = []
    for top in spec.NEW_TOP:
        blk = [f'## {top["heading"]}', '']
        if top.get('intro'):
            blk += ['> ' + top['intro'], '']
        for sec in by_parent.get(top['key'], []):
            blk += render_sub(sec)[1:] + ['']
        blk += ['---', '']
        if top.get('appendix'):
            end_block += ['', '---', ''] + blk[:-2]
        else:
            top_block += blk
            anchor = re.sub(r'[^a-z0-9 -]', '', top['heading'].lower()).replace(' ', '-')
            toc_new.append(f'{top["heading"].split(".")[0]}. [{top["heading"].split(". ", 1)[1]}](#{anchor})')
    ops.append((a_start, top_block))
    ops.append((trim_end(lines, 0, len(lines)), end_block))

    # ---- TOC
    toc_last = max(i for i, ln in enumerate(lines[:70]) if re.match(r'^\d+\. \[', ln))
    ops.append((toc_last + 1, toc_new + getattr(spec, 'TOC_EXTRA', [])))

    # ---- highest-yield block
    hy_path = os.path.join(HERE, 'highest_yield.md')
    if os.path.exists(hy_path):
        s, e = span(idx, 'HY', len(lines))
        ops.append((trim_end(lines, s, e), [''] + open(hy_path, encoding='utf-8').read().rstrip('\n').split('\n')))

    # ---- apply bottom-up (stable for equal indices: later ops after earlier ones)
    for n, (i, new) in sorted(enumerate(ops), key=lambda t: (t[1][0], t[0]), reverse=True):
        lines[i:i] = new
    text = '\n'.join(lines)
    for pat, rep in getattr(spec, 'POST', []):
        text, n = re.subn(pat, rep, text)
        if n == 0:
            print('POST no match', pat[:50])
    for old, new in getattr(spec, 'REPLACE', []):
        if text.count(old) != 1:
            print('REPLACE anchor count', text.count(old), repr(old[:60]))
        text = text.replace(old, new, 1)
    open(TARGET, 'w', encoding='utf-8').write(text)
    open(os.path.join(HERE, 'merge.log'), 'w').write('\n'.join(log) + '\n')
    placed = sum(len(v) for v in by_key.values())
    print(f'patterns {len(pats)} placed {placed}; target keys {len(by_key)}; out {len(text)} bytes, {text.count(chr(10)) + 1} lines -> {TARGET}')


if __name__ == '__main__':
    main()
