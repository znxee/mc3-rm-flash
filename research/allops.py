import sys,collections,glob,os
from concurrent.futures import ProcessPoolExecutor
sys.path.insert(0,__import__('os').path.join(__import__('os').path.dirname(__import__('os').path.abspath(__file__)),'../convert'))
import mc3_swf2pck as baker
from scripts import ops
def one(f):
    H=collections.Counter()
    try: m=baker.FromPck(open(f,'rb').read(),f).model()
    except Exception as e: return f,None,repr(e)[:200]
    L=set()
    for o in [m]+[x for x in m.objects if x]:
        H['type',getattr(o,'kind',0)]+=1
        for fr in getattr(o,'frames',[]):
            for c in fr.commands:
                H['cmd',c.kind]+=1
                if c.kind>=3:L.add(c.action.code)
                if c.kind==1:
                    for e in c.events or []: L.add(e[1].code);H['ev%x'%e[0]]+=1
        for c in getattr(o,'conds',[]): L.add(c[1].code)
        if getattr(o,'kind',0)==6 and any(n not in [(k,s.size) for k,x in enumerate(m.objects) if x and x.kind==5 for s in x.sheets] for n in o.sheet_needs): H['text without sheet']+=1
        if getattr(o,'kind',0)==7 and (o.font,o.height) not in [(k,s.size) for k,x in enumerate(m.objects) if x and x.kind==5 for s in x.sheets]: H['field without sheet']+=1
        for g in getattr(o,'fills',[]): H['fill',g.type&255]+=1
    for c in L:
        for s,p,op,a in ops(c): H[op]+=1
    return f,H,None
if __name__=='__main__':
    T=collections.Counter();n=0
    with ProcessPoolExecutor(40) as p:
        for f,H,e in p.map(one,sorted(glob.glob(sys.argv[1]+'/*.pck')),chunksize=4):
            if e: print(os.path.basename(f),e)
            else: T+=H;n+=1
    print(n,sorted(((('%02X'%k) if isinstance(k,int) else str(k)),v) for k,v in T.items()))
