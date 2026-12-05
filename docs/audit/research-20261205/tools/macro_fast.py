import re,os,collections
EX=('src/Fonts','src/GFX_Root','src/Displays','src/t5-epaper/t5-src','src/t-deck-pro/src','src/esp32/idf_override','src/t-deck/fonts')
uses=collections.defaultdict(list); defined=set()
DEF=re.compile(r'#\s*define\s+(\w+)|-D\s*(\w+)|["\'](\w+)["\']|\b(\w+)\s*=')
for base in ('src','variants','include','boards','tools'):
    for r,d,fs in os.walk(base):
        if 'runs' in r.split('/'): continue
        for f in fs:
            if not f.endswith(('.cpp','.h','.c','.ini','.py','.json','.sh','.txt')): continue
            p=os.path.join(r,f)
            try: s=open(p,errors='ignore').read()
            except OSError as e: print('unreadable',p,e); continue
            for m in DEF.finditer(s): defined.update(g for g in m.groups() if g)
            if base=='src' and not r.startswith(EX) and f.endswith(('.cpp','.h','.c')):
                for n,l in enumerate(s.split('\n'),1):
                    m=re.match(r'\s*#\s*(?:ifdef|ifndef)\s+(\w+)',l); ms=[m.group(1)] if m else []
                    if re.match(r'\s*#\s*(if|elif)\b',l): ms+=re.findall(r'defined\s*\(?\s*(\w+)',l)
                    for x in ms: uses[x].append(f'{p}:{n}')
for m in DEF.finditer(open('platformio.ini').read()): defined.update(g for g in m.groups() if g)
out=[(x,len(l),l[0]) for x,l in sorted(uses.items()) if x not in defined and not x.startswith(('_','ARDUINO','ESP','NRF','CONFIG_','LV_','CORE_','SOC_','configUSE','INC_','portNUM')) and not x.endswith(('_H','_H_','_h'))]
print(f'guard macros tested in src (non-vendored): {len(uses)}; never defined in src/variants/include/boards/tools/platformio.ini: {len(out)}')
print('note: a macro may still come from the framework or a library; each hit needs a look before it is called dead')
for o in out: print(*o)
