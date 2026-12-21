"""Offline ULA.01 evidence only. Pass packs in low-to-high priority order."""
import csv, hashlib, re, struct, sys, zipfile
from pathlib import Path

def scan(paths, dest):
    files, packs, shaders = {}, [], {}
    for p in paths:
        z=zipfile.ZipFile(p)
        packs.append([p.name,hashlib.sha256(p.read_bytes()).hexdigest(),len(z.infolist())])
        for f in z.namelist():
            files[f.lower().replace(chr(92),'/')]=(z,f)
    def read(k):
        z,f=files[k]
        return z.read(f)
    def save(name,header,rows):
        with (dest/name).open('w',newline='',encoding='utf8') as out:
            w=csv.writer(out,lineterminator='\n')
            w.writerow(header.split());w.writerows(rows)
    for k in sorted(files):
        if not k.endswith('.shader'):continue
        text=re.sub(r'/\*.*?\*/|//[^\n]*',' ',read(k).decode('latin1').lower(),flags=re.S)
        for name,body in re.findall(r'([^\s{}]+)\s*\{((?:[^{}]|\{[^{}]*\})*)\}',text):
            light=re.search(r'\bq3map_surfacelight\s+([.0-9]+)',body)
            emissive=bool(re.search(r'\b(?:glow|q3map_lightrgb|q3map_lightimage)\b',body))
            additive=bool(re.search(r'blendfunc\s+(?:add|gl_one\s+gl_one)',body))
            shaders.setdefault(name,[]).append((light and light[1],emissive,additive))
    maps=[];candidates=[];models=[]
    for k in sorted(files):
        if not k.endswith('.bsp'):continue
        d=read(k)
        assert d[:4]==b'IBSP'
        def lump(i):
            o,n=struct.unpack_from('<ii',d,8+i*8)
            assert 0<=o<=o+n<=len(d)
            return d[o:o+n]
        entities=[dict(re.findall(r'"([^"]+)"\s*"([^"]*)"',e)) for e in re.findall(r'\{([^{}]*)\}',lump(0).decode('latin1').lower())]
        names=[a.split(b'\0')[0].decode('latin1').lower() for a,b,c in struct.iter_unpack('<64sii',lump(1))]
        faces=list(struct.iter_unpack('<12i12f2i',lump(13)))
        used={names[f[0]] for f in faces}
        lights=[e for e in entities if e.get('classname','').startswith('light')]
        refs={v for e in entities for a,v in e.items() if a in ('model','model2') and v and not v.startswith('*')}
        def resolve(ref):
            if ref in files:return 'exact'
            if ref.endswith('.md3') and ref[:-4]+'.mdc' in files:return 'mdc_candidate'
            return 'unknown'
        for ref in sorted(refs):models.append([k,ref,resolve(ref)])
        unknown=0;signals=0
        for shader in sorted(used):
            defs=shaders.get(shader,[])
            if not defs and not any(shader+ext in files for ext in ('','.jpg','.tga','.png','.dds')):unknown+=1
            positive=any(a and float(a)>0 for a,b,c in defs)
            hint=any(b or c for a,b,c in defs)
            if positive or hint:
                signals+=1
                candidates.append([k,shader,len(defs),'|'.join(a or '-' for a,b,c in defs),int(any(b for a,b,c in defs)),int(any(c for a,b,c in defs))])
        maps.append([k,files[k][0].filename.split('/')[-1],len(entities),len(lights),sum('light' in e or '_light' in e for e in lights),len(lump(14))//49152,len(lump(15)),len(lump(7))//40,len(refs),sum(resolve(r)=='unknown' for r in refs),len(used),unknown,signals])
    save('maps.csv','map pack entities lightPrefix authored lightmaps gridBytes bspModels modelRefs missingModelPaths usedShaders unresolvedShaders candidates',maps)
    save('packs.csv','archive sha256 entries',packs)
    save('signals.csv','map shader definitions surfaceLight emissionHint additive',candidates)
    save('models.csv','map model status',models)
    print(len(maps),len(candidates),len(models),len(shaders))
if __name__=='__main__':
    scan([Path(p) for p in sys.argv[2:]],Path(sys.argv[1]))
