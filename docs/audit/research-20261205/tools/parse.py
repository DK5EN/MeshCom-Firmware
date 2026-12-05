"""Parse condenser pattern files into structured records (JSON)."""
import json, re, sys, glob, os

FIELD = re.compile(r'^- \*{0,2}([A-Z][A-Za-z/ -]{2,22}?)\*{0,2}\s*:\*{0,2}\s*(.*)$')

def parse(path: str) -> dict:
    text = open(path, encoding='utf-8').read()
    pats, parts, cur, field = [], {'head': []}, None, None
    part = 'head'
    PART = re.compile(r'^#{1,3} (?:Part \d+[:.]?\s*)?(patterns|top patterns|proposed new sections?|unassigned|coverage ledger)\b', re.I)
    for ln in text.split('\n'):
        pm = PART.match(ln)
        if pm:
            part = pm.group(1).lower()
            parts.setdefault(part, [])
            cur = None
            continue
        if part in ('head', 'patterns'):
            m = re.match(r'^#{2,4} ([A-Z][A-Z0-9]?-\d+[a-z]?)[:.]?\s+(.*)$', ln)
            if m:
                cur = {'id': m.group(1), 'name': m.group(2).strip(), 'fields': {}}
                pats.append(cur); field = None
                continue
            if re.match(r'^#{1,3} ', ln):
                cur = None
                continue
            if cur is not None:
                f = FIELD.match(ln)
                if f:
                    field = f.group(1); cur['fields'][field] = [f.group(2)] if f.group(2) else []
                elif field:
                    cur['fields'][field].append(ln)
                continue
        parts[part].append(ln)
    return {'file': os.path.basename(path), 'patterns': pats, 'parts': {k: '\n'.join(v).strip() for k, v in parts.items()}}

if __name__ == '__main__':
    out = [parse(p) for p in sorted(glob.glob('/tmp/audit-research/patterns/*.md'))]
    json.dump(out, open('/tmp/audit-research/merge/patterns.json', 'w'), indent=1)
    for d in out:
        n = len(d['patterns'])
        nodraft = [p['id'] for p in d['patterns'] if not p['fields'].get('Draft') and 'covered' not in ' '.join(p['fields'].get('Status', [])).lower()[:12]]
        dl = sum(len('\n'.join(p['fields'].get('Draft', []))) for p in d['patterns'])
        print(f"{d['file']:28s} patterns={n:3d} draft_chars={dl:6d} no_draft={nodraft[:6]} parts={[k[:22] for k in d['parts']]}")
