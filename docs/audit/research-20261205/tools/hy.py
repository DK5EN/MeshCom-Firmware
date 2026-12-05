"""Build the third Highest-Yield block from the condensers' top-pattern paragraphs."""
import json, re, importlib.util, os
HERE = os.path.dirname(os.path.abspath(__file__))
s = importlib.util.spec_from_file_location('merge', os.path.join(HERE, 'merge.py')); mg = importlib.util.module_from_spec(s); s.loader.exec_module(mg)
d = json.load(open(os.path.join(HERE, 'patterns.json')))
SEL = [  # (file prefix, paragraph index, home)
 ('C2', 0, '§27.3'), ('C2', 2, '§27.5'), ('C2', 4, '§27.2'), ('C2', 5, '§27.6'),
 ('C1', 0, '§19.1, §4.4'), ('A1', 4, '§2.6'), ('C1', 2, '§19.6'), ('C3', 2, '§4.5, §19.6'),
 ('X-', 0, '§4.4, §19.9'), ('X-', 2, '§19.9'), ('X-', 4, '§17.9'),
 ('A2', 0, '§2.7'), ('B1', 0, '§17.1'), ('B1', 1, '§3.8'), ('B1', 2, '§3.1, §3.9'),
 ('B2', 0, '§3.7'), ('B2', 3, '§13.1'), ('F1', 0, '§6.2'),
 ('E1', 0, '§17.6'), ('E1', 1, '§26.5, §28.1'), ('E1', 4, '§17.7'), ('E1', 5, '§28.3, §20.5'),
 ('E2', 0, '§20.5'), ('E2', 2, '§18.3'), ('C3', 0, '§4.5'),
 ('D1', 0, '§14.4, §15.7'), ('D2', 1, '§14.6'), ('S-', 1, '§20.1'),
 ('G1', 0, '§18.4'), ('G1', 4, '§18.4'), ('G2', 0, '§29.1'), ('F2', 3, '§22.7'), ('W-', 4, 'Appendix C.2'),
]
out = ['### MeshCom defect-history checks (N-series, 2026-12)', '',
       'Distilled from the MeshCom fork\'s whole recorded history: test suites, defect catalogue, formal reviews, root-cause analyses, campaigns, commit history, upstream issues and a census of the live source. Each entry names the strongest instance; the section it points to holds the full pattern list.', '']
for n, (pre, i, home) in enumerate(SEL, 1):
    f = next(f for f in d if f['file'].startswith(pre))
    t = f['parts']['top patterns']
    paras = [p.strip() for p in re.split(r'\n\s*\n|\n(?=(?:\d+\.|-)\s+\*\*)', t) if p.strip()]
    p = ' '.join(paras[i].split())
    p = re.sub(r'^(?:\d+\.\s*)?\*\*(?:\d+\.\s*|H-G1-[A-H]\.\s*)?', '**', p)
    own = pre.rstrip('-')
    p = re.sub(r'\s*\((?:(?:%s-\d{2})|,|\s|with|and|to)+\)' % own, '', p)       # pattern-id-only parentheses
    p = re.sub(r'\s*(?:→|->)\s*(?:§|S-|Appendix|new|NEW)[^→]*$', '', p).rstrip()
    p = re.sub(r'\s*\(?see §[^)]*\)?\.?$', '', p)
    p = mg.clean(p, pre == 'W-')
    p = p.replace('287 delay sites exist', 'About 280 delay sites exist')
    p = re.sub(r'^\*\*', f'**N{n} · ', p)
    out.append(p.rstrip() + f' → {home}')
    out.append('')
open(os.path.join(HERE, 'highest_yield.md'), 'w').write('\n'.join(out).rstrip() + '\n')
print(len(out) // 2, 'entries', sum(map(len, out)), 'chars')
