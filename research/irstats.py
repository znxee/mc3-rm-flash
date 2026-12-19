import sys;sys.path.insert(0,__import__('os').path.join(__import__('os').path.dirname(__import__('os').path.abspath(__file__)),'../convert'));import uic,collections
F=__import__('os').environ['HOSTFS']+'/ASSETS/flash/'
C=collections.Counter();P=collections.Counter()
for n in sys.argv[1:]:
    L=[];st=collections.Counter();uic.compile_pck(open(F+n+'.pck','rb').read(),n,st,L);print(n,dict(st),sum(len(i) for o,i in L))
    for o,i in L:
        a=[x[1] for x in uic.disassemble(i)];C.update(a);P.update(zip(a,a[1:]))
print(C.most_common(50));print(P.most_common(40))
