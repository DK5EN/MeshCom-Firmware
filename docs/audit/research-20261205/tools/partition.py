import re,glob,os,collections,sys
R='/tmp/audit-research/rows/'; W='/tmp/audit-research/w2/'
EXPECT="archive-defects-1 archive-defects-2 archive-other-1 archive-other-2 backlog-1 backlog-2 backlog-journal-1 backlog-journal-2 backlog-journal-3 campaigns-1 campaigns-2 catalogue census-bus-init census-heap census-numeric census-silent census-structure census-tautology changelog formal-gaps formal-libs formal-repo gate-build gitlog-1 gitlog-2 issues-1 issues-2 plans prs-1 prs-2 quality rca-1 rca-2 release rest-1 rest-2 review-dir-1 review-dir-2 suites-1 suites-2 suites-3 suites-4 tools-tests workflow-notes workflow-rules".split()
TOPIC={}
def t(name,tags):
    for x in tags.split(): TOPIC[x]=name
t('A1-memory-safety','MEM-OOB MEM-LIFETIME MEM-UNINIT STACK')
t('A2-heap','MEM-HEAP')
t('B1-concurrency','CONC-RACE CONC-LOCK CONC-ISR CONC-CTX')
t('B2-timing','TIME-DELAY TIME-WDT TIME-CLOCK PERF')
t('C1-types-language','TYPE-NARROW TYPE-SIGN TYPE-FLOAT TYPE-ENUM-BOOL CXX-LANG')
t('C2-silent-failure','SILENT-FAIL')
t('C3-input-validation','INPUT-VALID')
t('D1-mesh-protocol','PROTO-MESH')
t('D2-wire-security','PROTO-WIRE SEC')
t('S-state-config','STATE-MACHINE CONFIG-PERSIST')
t('E1-structure-dry','DRY-DRIFT STRUCT-SIZE STRUCT-TESTABILITY STRUCT-FLOW STRUCT-GLOBAL')
t('E2-build','BUILD-FLAGS BUILD-IFDEF BUILD-DEP')
t('F1-hardware-platform','PLATFORM HW-BUS POWER')
t('F2-net-ble-ota','NET BLE OTA-BOOT')
t('U-ui','UI-DISPLAY')
t('G1-test-suite','TEST-SUITE')
t('G2-gate-release','GATE-RELEASE')
t('W-workflow','WORKFLOW OTHER')
PRIO=set('SILENT-FAIL TYPE-FLOAT TYPE-NARROW TYPE-SIGN CXX-LANG MEM-UNINIT MEM-HEAP MEM-OOB MEM-LIFETIME STACK CONC-RACE CONC-LOCK CONC-ISR CONC-CTX TIME-DELAY DRY-DRIFT STRUCT-SIZE STRUCT-TESTABILITY STRUCT-FLOW STRUCT-GLOBAL BUILD-FLAGS BUILD-IFDEF TEST-SUITE HW-BUS'.split())
out=collections.defaultdict(list); sec=collections.defaultdict(list); notes=[]; missing=[]; tagcnt=collections.Counter(); unknown=collections.Counter(); per={}
for n in EXPECT:
    p=R+n+'.md'
    if not os.path.exists(p): missing.append(n); continue
    s=open(p,errors='replace').read(); k=0
    for l in s.split('\n'):
        m=re.match(r'\s*[-*] \\?\[([A-Z0-9, \-/]+)\\?\]\s*(.*)',l)
        if not m: continue
        tags=[x.strip() for x in re.split(r'[,/ ]+',m.group(1)) if x.strip()]
        tags=[x for x in tags if x in TOPIC] or ['OTHER']
        if not any(x in TOPIC for x in re.split(r'[,/ ]+',m.group(1))): unknown[m.group(1)]+=1
        k+=1; row=f"- [{','.join(tags)}] {m.group(2).strip()} || from: {n}"
        tagcnt[tags[0]]+=1
        out[TOPIC[tags[0]]].append(row)
        done={TOPIC[tags[0]]}
        for x in tags[1:]:
            if x in PRIO and TOPIC[x] not in done:
                sec[TOPIC[x]].append(row+' (2nd)'); done.add(TOPIC[x])
    per[n]=k
    i=s.find('## Pattern notes')
    if i>=0:
        j=s.find('\n## ',i+5); notes.append(f"\n# from: {n}\n"+s[i:(j if j>0 else len(s))])
for k in sorted(set(out)|set(sec)):
    open(W+k+'.rows.md','w').write(f"# Topic {k}: rows by first tag ({len(out[k])}) then rows where a tag of this topic is secondary ({len(sec[k])})\n\n## Primary rows\n\n"+'\n'.join(out[k])+"\n\n## Secondary rows\n\n"+'\n'.join(sec[k])+'\n')
    print(k,len(out[k]),len(sec[k]),os.path.getsize(W+k+'.rows.md')//1024,'KB')
open(W+'notes-all.md','w').write('\n'.join(notes)); print('notes KB',os.path.getsize(W+'notes-all.md')//1024,'files with notes',len(notes))
print('total rows',sum(per.values()),'missing',missing)
print('unknown tag strings',unknown.most_common(8))
