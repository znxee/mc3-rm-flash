"""disasm.py FILE CHAR [FRAME...]: the scripts and placements of one sprite."""
import sys,struct
sys.path.insert(0,__import__('os').path.join(__import__('os').path.dirname(__import__('os').path.abspath(__file__)),'../convert'))
import mc3_swf2pck as b
from scripts import ops
N={4:'next',5:'prev',6:'play',7:'stop',10:'add',11:'sub',12:'mul',13:'div',14:'==',15:'<',16:'and',17:'or',18:'not',19:'s==',23:'pop',24:'int',28:'get',29:'set',32:'target2',33:'cat',34:'getprop',35:'setprop',38:'trace',48:'random',60:'deflocal',61:'callfn',64:'new',66:'array',71:'ADD',72:'LT',73:'EQ',78:'getmem',79:'setmem',80:'inc',81:'dec',82:'callmethod',0x99:'jump',0x9d:'if',0x9f:'goto2',0x81:'goto',0x8b:'target',0x8c:'label',0x88:'pool',0x96:'push',0x4c:'dup',0x62:'bitor',0x60:'bitand'}
def show(code):
    pool=[]
    for s,p,op,a in ops(code):
        if op==0x88: pool=a[2:].split(b'\0');continue
        t=N.get(op,hex(op))
        if op==0x96:
            o=[];i=0
            while i<len(a):
                k=a[i];i+=1
                if k==0: j=a.index(0,i);o.append(repr(a[i:j].decode('latin1')));i=j+1
                elif k==1: o.append('%g'%struct.unpack_from('<f',a,i));i+=4
                elif k==5: o.append(str(bool(a[i])));i+=1
                elif k==6: o.append('%g'%struct.unpack('<d',a[i+4:i+8]+a[i:i+4]));i+=8
                elif k==7: o.append(str(struct.unpack_from('<i',a,i)[0]));i+=4
                elif k==8: o.append("'%s'"%pool[a[i]].decode('latin1'));i+=1
                elif k==9: o.append("'%s'"%pool[a[i]|a[i+1]<<8].decode('latin1'));i+=2
                elif k==4: o.append('r%d'%a[i]);i+=1
                else: o.append({2:'null',3:'undef'}.get(k,'?'))
            t+=' '+' '.join(o)
        elif op in(0x99,0x9d): t+=' ->%d'%(p+struct.unpack('<h',a)[0])
        elif a: t+=' '+a.hex()
        print('      %d %s'%(s,t))
if __name__=='__main__':
    m=b.FromPck(open(sys.argv[1],'rb').read(),'x').model();o=m if sys.argv[2]=='root' else m.objects[int(sys.argv[2])]
    for n,f in enumerate(o.frames):
        if sys.argv[3:] and str(n) not in sys.argv[3:]: continue
        print('frame',n)
        for c in f.commands:
            v=vars(c);print('  ',c.kind,{k:x for k,x in v.items() if k not in('kind','code','src','vt') and len(repr(x))<200})
            for k,x in v.items():
                for e in x if k=='events' and x else [(None,x)]:
                    y=getattr(e[1],'code',None)
                    if isinstance(y,bytes): print('     ','event' if e[0] else '',e[0] or '');show(y)
