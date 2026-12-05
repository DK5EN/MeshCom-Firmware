"""Wave 4: do the ids, commits and paths cited in the added text resolve?"""
import re, subprocess, glob, os, sys
REPO = '/Users/martinwerner/WebDev/MeshCom-Firmware-DEV-Main'
orig = set(open('/tmp/audit-research/software-audit.orig-20261205.md').read().split('\n'))
new = [l for l in open(sys.argv[1]).read().split('\n') if l not in orig]
text = '\n'.join(new)
print('added lines', len(new), 'chars', len(text))
rows = '\n'.join(open(p, errors='replace').read() for p in glob.glob('/tmp/audit-research/rows/*.md'))
# 1 commits
hashes = sorted({h for h in re.findall(r'(?<![\w/.#-])([0-9a-f]{8})(?![\w-])', text) if re.search(r'[a-f]', h) and re.search(r'\d', h)})
bad = []
for h in hashes:
    r = subprocess.run(['git', '-C', REPO, 'cat-file', '-e', h + '^{commit}'], capture_output=True)
    if r.returncode: bad.append(h)
print(f'commits: {len(hashes)} cited, {len(bad)} unresolved:', [(h, h in rows) for h in bad][:40])
# 2 paths
paths = sorted(set(re.findall(r'(?<![\w/.-])((?:src|tools|test|docs|variants)/[\w./-]+\.(?:cpp|h|py|sh|md|ini|json|tla|c|js))', text)))
missing = [p for p in paths if not os.path.exists(os.path.join(REPO, p))]
print(f'paths: {len(paths)} cited, {len(missing)} missing:', missing[:60])
# 3 upstream refs
ups = sorted(set(re.findall(r'\bup#(\d+)', text)), key=int)
dump = '\n'.join(open(p, errors='replace').read() for p in glob.glob('/tmp/audit-research/in/issues-*.txt') + glob.glob('/tmp/audit-research/in/prs-*.txt'))
nums = set(re.findall(r'#(\d+)', dump)) | set(re.findall(r'"number":\s*(\d+)', dump))
print(f'up#: {len(ups)} cited, not in issue/PR dumps:', [u for u in ups if u not in nums][:40])
# 4 project ids
ids = sorted(set(re.findall(r'(?<![\w/.`-])([A-Z][A-Z0-9]{1,14}(?:-[A-Za-z0-9]{1,14}){1,4})(?![\w-])', text)))
norows = [i for i in ids if i not in rows]
print(f'ids: {len(ids)} distinct, {len(norows)} not in the research rows')
r = subprocess.run(['git', '-C', REPO, 'grep', '-hoFw', '-f', '-', '--', 'docs', 'test', 'tools/*.py', 'tools/*.sh', 'src', 'platformio.ini', 'CLAUDE.md', 'REVIEW.md', ':!tools/bench/runs', ':!docs/presentation'], input='\n'.join(norows), capture_output=True, text=True, timeout=100)
found = set(r.stdout.split('\n'))
unresolved = [i for i in norows if i not in found]
print(f'   of those, {len(unresolved)} also not found in the repo:')
print('  ', unresolved)
