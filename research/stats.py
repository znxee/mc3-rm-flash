"""Opcode, idiom and size statistics: python stats.py FILE..."""
import sys,collections,struct
sys.path.insert(0,__import__('os').path.join(__import__('os').path.dirname(__import__('os').path.abspath(__file__)),'../convert'))
import mc3_swf2pck as baker
from scripts import ops
H=collections.Counter();G=collections.Counter();names=collections.Counter();pt=collections.Counter();fold=collections.defaultdict(set);ev=collections.Counter();btn=collections.Counter();sz=collections.Counter()
for f in sys.argv[1:]:
    d=open(f,'rb').read();m=baker.FromPck(d,f).model();L=set()
    def cmds(o):
        for fr in o.frames:
            for c in fr.commands:
                if c.kind>=3: L.add(bytes(c.action.code));ev[c.kind]+=1
                if c.kind==1:
                    for e in c.events or []: L.add(bytes(e[1].code));ev['e%x'%e[0]]+=1
    cmds(m)
    for o in m.objects[1:]:
        if not o: continue
        if o.kind==2: cmds(o)
        if o.kind==3:
            for c in o.conds: L.add(bytes(c[1].code));btn[c[0]&511,c[0]>>9]+=1
    strs=set()
    for code in L:
        pool=[];prev='';seq=[]
        for s,p,op,a in ops(code):
            H[op]+=1
            if op==0x88:
                n=a[0]|a[1]<<8;pool=a[2:].split(b'\0')[:n];strs|=set(pool)
            if op==0x96:
                q=0
                while q<len(a):
                    t=a[q];q+=1;pt[t]+=1
                    if t==0: e=a.index(0,q);v=a[q:e];strs.add(v);q=e+1;k='S:'+v.decode('latin1')
                    elif t==8:v=pool[a[q]];q+=1;k='S:'+v.decode('latin1')
                    elif t==9:v=pool[a[q]|a[q+1]<<8];q+=2;k='S:'+v.decode('latin1')
                    else: q+={1:4,4:1,5:1,6:8,7:4}.get(t,0);k='num'
                    seq.append(k if k in('S:this','S:_root','S:_parent','S:_global') else k[:2])
            elif op!=0x88: seq.append('%02X'%op)
        for i in range(len(seq)):
            for n in(2,3,4): G[' '.join(seq[i:i+n])]+=1
    for s in strs: fold[s.lower()].add(s)
    sz['lists']+=len(L);sz['bytes']+=sum(map(len,L));sz['strings',len(strs)]+=1
print('ops',{('%02X'%k):v for k,v in sorted(H.items())});print('push',pt);print(ev);print(btn.most_common(30));print(sz)
for g,n in sorted(G.items(),key=lambda x:-x[1]*(len(x[0].split())-1))[:70]: print(n,g)
print([v for k,v in fold.items() if len(v)>1][:60])
