"""Idiom statistics of the AVM1 code in movies: python scripts.py FILE..."""
import sys,collections,struct,os
sys.path.insert(0,__import__('os').path.join(__import__('os').path.dirname(__import__('os').path.abspath(__file__)),'../convert'))
import mc3_swf2pck as baker
def ops(code):
    p=0;pool=[]
    while p<len(code):
        s=p;op=code[p];p+=1;a=b''
        if op&0x80: n=code[p]|code[p+1]<<8;p+=2;a=code[p:p+n];p+=n
        yield s,p,op,a
        if op==0:return
if __name__=='__main__':
    for f in sys.argv[1:]:
        m=baker.FromPck(open(f,'rb').read(),f).model()
        lists={}
        def add(a,k):
            c=a if isinstance(a,bytes) else getattr(a,'code',a); lists.setdefault(bytes(c),collections.Counter())[k]+=1
        n=collections.Counter()
        for o in [m]+[x for x in m.objects if x]:
            n[type(o).__name__+str(getattr(o,'kind',''))]+=1
            for fr in getattr(o,'frames',[]):
                n['frames']+=1
                for c in fr.commands:
                    n['cmd',c.kind]+=1
        print(os.path.basename(f),dict(n)); 
        o=[x for x in m.objects if x][0];print(vars(m).keys(),[ (type(x).__name__,list(vars(x))[:14]) for x in m.objects[1:12] if x])
        for o in m.objects[1:]:
            for fr in getattr(o,'frames',[]) if o else []:
                for c in fr.commands:
                    if c.kind not in seen if 'seen' in globals() else True:
                        globals().setdefault('seen',set()).add(c.kind);print(c.kind,{k:(v if len(repr(v))<150 else type(v)) for k,v in vars(c).items()})
