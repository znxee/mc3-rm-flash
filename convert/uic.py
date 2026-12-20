"""Compile front-end movies (.pck of the old player) into the native UI format.

    python uic.py build IN.pck OUT.pck          one file
    python uic.py all IN_DIR OUT_DIR            every file, in parallel
    python uic.py dis FILE.pck                  list the compiled scripts

The output keeps the 0x80-byte resource header (the game's loader needs it) and the GS textures.
Everything else is new data for the native runtime (player/src/ui.cpp): triangle meshes, packed timelines
and scripts for a small register-free VM with resolved names. See FORMAT.md.
"""
import sys,struct,collections,os,glob
sys.path.insert(0,os.path.dirname(os.path.abspath(__file__)))
import mc3_swf2pck as baker

BUILTINS=['this','_root','_global','_parent','textColor','_x','_y','_xscale','_yscale','_alpha','_rotation','text','_width','_height','length',
 'gotoAndPlay','gotoAndStop','play','stop','nextFrame','prevFrame','Math','Array','Sound','Color','sin','attachSound','start','setRGB','soundName','_target']
OPS=['END','PUSHS','PUSHI','PUSHL','PUSHF','PUSHB','PUSHO','GETV','GETVD','SETV','SETVD','GETM','GETMD','SETM','SETMD','GETG','GETR','GETT','SETG','SETR','SETT',
 'CALL','CALLD','NEW','ADD2','ADD','SUB','MUL','DIV','MOD','INC','DEC','AND','OR','NOT','BAND','BOR','BXOR','SHL','SHR','USHR','EQ','EQS','LT','LT2','LTS','EQ2','GT2',
 'CAT','LEN','SUBSTR','INT','RANDOM','CHR','ORD','TIME','TYPEOF','DUP','SWAP','POP','JMP','JT','JF','GOTO','NEXT','PREV','PLAY','STOP',
 'EQSC','JEQSC','JNESC','EQ2I','JEQ2I','JNE2I','LT2I','GT2I','JGSNE','JGINE','COUNT']
LIMIT=65535 # the old player silently ends a script after 9999 actions; VIP2CORE.MOD raises that to 65535, and the rim lists need it
EFFECTS={'GETV','GETVD','SETV','SETVD','SETM','SETMD','SETG','SETR','SETT','CALL','CALLD','NEW','RANDOM','GOTO','NEXT','PREV','PLAY','STOP'}
O={n:i for i,n in enumerate(OPS)}
SIMPLE={0x0A:'ADD',0x0B:'SUB',0x0C:'MUL',0x0D:'DIV',0x0E:'EQ',0x0F:'LT',0x10:'AND',0x11:'OR',0x12:'NOT',0x13:'EQS',0x14:'LEN',0x31:'LEN',0x15:'SUBSTR',0x35:'SUBSTR',
 0x18:'INT',0x21:'CAT',0x29:'LTS',0x30:'RANDOM',0x32:'ORD',0x36:'ORD',0x33:'CHR',0x37:'CHR',0x34:'TIME',0x3F:'MOD',0x44:'TYPEOF',0x47:'ADD2',0x48:'LT2',0x49:'EQ2',0x67:'GT2',
 0x50:'INC',0x51:'DEC',0x60:'BAND',0x61:'BOR',0x62:'BXOR',0x63:'SHL',0x64:'SHR',0x65:'USHR',0x4D:'SWAP',4:'NEXT',5:'PREV',6:'PLAY',7:'STOP'}
POPS={'ADD':2,'SUB':2,'MUL':2,'DIV':2,'EQ':2,'LT':2,'AND':2,'OR':2,'NOT':1,'EQS':2,'LEN':1,'SUBSTR':3,'INT':1,'CAT':2,'LTS':2,'RANDOM':1,'ORD':1,'CHR':1,'TIME':0,'MOD':2,
 'TYPEOF':1,'ADD2':2,'LT2':2,'EQ2':2,'GT2':2,'INC':1,'DEC':1,'BAND':2,'BOR':2,'BXOR':2,'SHL':2,'SHR':2,'USHR':2,'SWAP':2}
OBJ={'this':0,'_root':1,'_global':2}
class CompileError(Exception): pass

def decode(code):
    p=0
    while p<len(code):
        s=p;op=code[p];p+=1;a=b''
        if op&0x80: n=code[p]|code[p+1]<<8;p+=2;a=code[p:p+n];p+=n
        yield s,p,op,a
        if op==0: return

class Node:
    __slots__='op args const dead target at nth'.split()
    now=0 # position of the action being compiled, counted from 1
    def __init__(s,op,*args,const=None,target=None): s.op=op;s.args=list(args);s.const=const;s.dead=False;s.target=target;s.at=0;s.nth=Node.now
    def __repr__(s): return '%s %s%s'%(s.op,s.args,'' if s.target is None else ' ->%s'%s.target)

class Names:
    """Symbols: names of variables and members (any letter case is the same name) and plain strings."""
    def __init__(s): s.syms=[b.encode() for b in BUILTINS];s.ids={b:i for i,b in enumerate(s.syms)};s.fold={b.lower():i for i,b in enumerate(s.syms) if i>=14};s.strs=[];s.sid={}
    def sym(s,n):
        if n in s.ids: return s.ids[n]
        f=n.lower()
        if f in s.fold: i=s.ids[n]=s.fold[f];return i
        if len(n)<=5 and n.isdigit() and str(int(n)).encode()==n and int(n)<0x7000: return 0x8000+int(n)
        i=len(s.syms);s.syms.append(n);s.ids[n]=s.fold[f]=i
        if i>=0x7000: raise CompileError('too many names')
        return i
    def str(s,v):
        if v not in s.sid: s.sid[v]=len(s.strs);s.strs.append(v)
        return s.sid[v]

def compile_script(code,names,stats=None):
    insn=list(decode(code));starts={s for s,p,op,a in insn};ends=len(code)
    targets=set()
    for s,p,op,a in insn:
        if op in(0x99,0x9D): targets.add(p+struct.unpack('<h',a[:2])[0])
    if not targets: insn=insn[:LIMIT]
    counted=len(insn)>LIMIT or any(op in(0x99,0x9D) and struct.unpack('<h',a[:2])[0]<0 for s,p,op,a in insn) # can this script reach the limit?
    nth={s:i+1 for i,(s,p,op,a) in enumerate(insn)}
    for t in targets:
        if t not in starts and t!=ends: raise CompileError('jump into the middle of an action')
    nodes=[];label={};pool=[];stack=[]
    def push(n): nodes.append(n);stack.append(n if n.const else None)
    def pop(): return stack.pop() if stack else None
    def kill(n): n.dead=True;return n.const[1]
    def isname(n): return n is not None and n.const[0]=='s'
    def isint(n): return n is not None and n.const[0]=='i' and -32768<=n.const[1]<32768
    def isobj(n): return n is not None and n.const[0]=='o'
    def emit(op,*args,**k): n=Node(op,*args,**k);nodes.append(n);return n
    def last(): # last live node of this block, if nothing can jump between
        i=len(nodes)-1
        while i>=block and nodes[i].dead: i-=1
        return nodes[i] if i>=block else None
    block=0
    for s,p,op,a in insn:
        Node.now=nth[s]
        if s in targets: block=len(nodes);stack=[]
        label[s]=len(nodes)
        if op==0x88:
            n=a[0]|a[1]<<8;pool=a[2:].split(b'\0')[:n]
        elif op==0x96:
            q=0
            while q<len(a):
                t=a[q];q+=1
                if t==0: e=a.index(0,q);v=a[q:e];q=e+1;push(Node('PUSHS',v,const=('s',v)))
                elif t in(8,9):
                    if t==8:v=pool[a[q]];q+=1
                    else:v=pool[a[q]|a[q+1]<<8];q+=2
                    push(Node('PUSHS',v,const=('s',v)))
                elif t==1: raise CompileError('float push')
                elif t in(2,3): push(Node('PUSHI',0,const=('i',0)))
                elif t==5: push(Node('PUSHB',int(a[q]!=0),const=('b',a[q]!=0)));q+=1
                elif t==6:
                    hi,lo=struct.unpack_from('<II',a,q);q+=8
                    if hi|lo:
                        v=(hi&0x80000000)|((((hi>>20)&0x7ff)-896)<<23)&0xffffffff|((hi&0xfffff)<<3|lo>>29);push(Node('PUSHF',v&0xffffffff,const=('f',v)))
                    else: push(Node('PUSHI',0,const=('i',0)))
                elif t==7:
                    v=struct.unpack_from('<i',a,q)[0];q+=4;push(Node('PUSHI' if -32768<=v<32768 else 'PUSHL',v,const=('i',v)))
                else: raise CompileError('push type %d'%t)
        elif op==0x1C:
            n=pop()
            if isname(n):
                v=kill(n).decode('latin1')
                if v in OBJ: push(Node('PUSHO',OBJ[v],const=('o',OBJ[v])))
                else: emit('GETV',names.sym(v.encode('latin1')));stack.append(None)
            else: emit('GETVD');stack.append(None);stats is not None and stats.update(['dynamic variable read'])
        elif op in(0x1D,0x3C):
            v=pop();n=pop()
            if isname(n): emit('SETV',names.sym(kill(n)))
            else: emit('SETVD');stats is not None and stats.update(['dynamic variable write'])
        elif op==0x4E:
            n=pop();o=pop()
            if isname(n):
                k=names.sym(kill(n))
                if isobj(o): emit(('GETT','GETR','GETG')[kill(o)],k)
                else: emit('GETM',k)
            else: emit('GETMD')
            stack.append(None)
        elif op==0x4F:
            v=pop();n=pop();o=pop()
            if isname(n):
                k=names.sym(kill(n))
                if isobj(o): emit(('SETT','SETR','SETG')[kill(o)],k)
                else: emit('SETM',k)
            else: emit('SETMD')
        elif op==0x52:
            n=pop();o=pop();c=pop()
            if isname(n) and isint(c) and c.const[1]<32:
                k=names.sym(kill(n));na=kill(c);m=0
                if isobj(o): m=1+kill(o)
                emit('CALL',na|m<<6,k)
                for _ in range(na): pop()
            else:
                emit('CALLD');stats is not None and stats.update(['dynamic call']);stack=[]
            stack.append(None)
        elif op==0x40:
            n=pop();c=pop()
            if isname(c) and c.const[1].isdigit(): c.const=('i',int(c.const[1]))
            if not(isname(n) and isint(c) and c.const[1]<200): raise CompileError('dynamic new %r %r'%(n,c))
            k=names.sym(kill(n));na=kill(c);emit('NEW',na,k)
            for _ in range(na): pop()
            stack.append(None)
        elif op in(0x17,0x26):
            n=pop()
            if n is not None: kill(n)
            else: emit('POP')
        elif op==0x4C:
            n=pop()
            if n is not None: stack.append(n);push(Node(n.op,*n.args,const=n.const))
            else: emit('DUP');stack+=[None,None]
        elif op in(0x13,0x49):
            b=pop();x=pop()
            if isname(b): emit('EQSC',kill(b))
            elif isname(x): emit('EQSC',kill(x))
            elif op==0x49 and isint(b): emit('EQ2I',kill(b))
            elif op==0x49 and isint(x): emit('EQ2I',kill(x))
            else: emit(SIMPLE[op])
            stack.append(None)
        elif op in(0x48,0x67) and stack and isint(stack[-1]):
            b=pop();pop();emit('LT2I' if op==0x48 else 'GT2I',kill(b));stack.append(None)
        elif op==0x81: emit('GOTO',a[0]|a[1]<<8)
        elif op==0x99: emit('JMP',target=p+struct.unpack('<h',a[:2])[0]);block=len(nodes);stack=[]
        elif op==0x9D:
            pop();neg=False
            while True:
                l=last()
                if l is None or l.op!='NOT': break
                l.dead=True;neg=not neg
            t=p+struct.unpack('<h',a[:2])[0];l=last()
            if l is not None and l.op in('EQSC','EQ2I'):
                l.dead=True;g=last();nm={('EQSC',0):'JEQSC',('EQSC',1):'JNESC',('EQ2I',0):'JEQ2I',('EQ2I',1):'JNE2I'}[l.op,int(neg)]
                if neg and g is not None and g.op=='GETG': g.dead=True;emit('JGSNE' if l.op=='EQSC' else 'JGINE',g.args[0],l.args[0],target=t)
                else: emit(nm,l.args[0],target=t)
            else: emit('JF' if neg else 'JT',target=t)
            block=len(nodes);stack=[]
        elif op==0: emit('END')
        elif op in SIMPLE:
            m=SIMPLE[op];r=POPS.get(m,0)
            for _ in range(r): pop()
            emit(m)
            if m in POPS: stack.append(None)
            if m=='SWAP': stack.append(None)
        elif op in(0x01,0x9F): pass # ignored by the original player
        else: raise CompileError('opcode %02X'%op)
    label[ends]=len(nodes);emit('END')
    # keep only code that can run
    live=set();work=[0]
    while work:
        i=work.pop()
        while i<len(nodes) and i not in live:
            live.add(i);n=nodes[i]
            if n.dead: i+=1;continue
            if n.target is not None: work.append(label[n.target])
            if n.op in('JMP','END'): break
            i+=1
    out=[];at={};heads={label[t]:nth.get(t,len(insn)) for t in targets};done=0
    def count(k): # charge the actions up to the k-th
        if k>done: out.extend([O['COUNT'],k-done])
        return max(k,done)
    for i,n in enumerate(nodes):
        if counted and i in heads:
            if i and nodes[i-1].op!='JMP': done=count(heads[i]-1)
            done=heads[i]-1
        at[i]=len(out)
        if n.dead or i not in live: continue
        if counted and (n.target is not None or n.op in EFFECTS): done=count(n.nth)
        if n.op=='JMP' and not counted: # jump to the next live instruction
            j=i+1
            while j<len(nodes) and (nodes[j].dead or j not in live) and j!=label[n.target]: j+=1
            if j==label[n.target]: continue
        o=O[n.op];a=n.args;n.at=len(out)
        if n.op=='PUSHS': out+=[o,names.str(a[0])]
        elif n.op=='PUSHI': out+=[o,a[0]&0xffff]
        elif n.op in('PUSHL','PUSHF'): out+=[o,a[0]&0xffff,a[0]>>16&0xffff]
        elif n.op in('PUSHB','PUSHO'): out+=[o|a[0]<<8]
        elif n.op in('CALL','NEW'): out+=[o|a[0]<<8,a[1]]
        elif n.op=='EQSC': out+=[o,names.str(a[0])]
        elif n.op in('JEQSC','JNESC'): out+=[o,names.str(a[0]),n]
        elif n.op=='JGSNE': out+=[o,a[0],names.str(a[1]),n]
        elif n.op=='JGINE': out+=[o,a[0],a[1]&0xffff,n]
        elif n.target is not None: out+=[o]+[x&0xffff for x in a]+[n]
        else: out+=[o]+[x&0xffff for x in a]
    for i,w in enumerate(out):
        if isinstance(w,Node):
            d=at[label[w.target]]-(i+1)
            if not -32768<=d<32768: raise CompileError('script too long')
            out[i]=d&0xffff
    return struct.pack('<%dH'%len(out),*out)

def line_fan(x0,y0,x1,y1,w):
    """The 6-vertex fan the player draws for one wide segment, in twips."""
    dy=abs(y1-y0);dx=abs(x1-x0);h=w>>1;r=w-h
    if dy>=dx: return [(x0-h,y0),(x0,y0+h if y0>=y1 else y0-h),(x0+r,y0),(x1+r,y1),(x1,y1+r if y0<y1 else y1-r),(x1-h,y1)]
    return [(x0,y0-h),(x1,y1-h),(x1+r if x0<x1 else x1-r,y1),(x1,y1+r),(x0,y0+r),(x0-h if x0<x1 else x0+h,y0)]

def gradient(g,x,y):
    a,b,c,d,tx,ty=struct.unpack('<6f',g.mat);u=a*x+c*y+tx
    if g.radial: v=b*x+d*y+ty;t=(u*u+v*v)**.5/64.250984
    else: t=(u+16384.0)*0.0077819824
    t=int(min(255.0,max(0.0,t)))
    for i in range(g.count-1):
        r0,r1=g.ratios[i],g.ratios[i+1]
        if r0<=t<=r1:
            if r0==r1: return g.colours[i]
            q=lambda s:(g.colours[i]>>s&255)+int(((g.colours[i+1]>>s&255)-(g.colours[i]>>s&255))*(t-r0)/(r1-r0))
            return q(0)|q(8)<<8|q(16)<<16|q(24)<<24
    return g.colours[0]

class Out:
    def __init__(s): s.b=bytearray()
    def at(s,n=4):
        s.b+=bytes(-len(s.b)%n);return len(s.b)
    def add(s,d,n=4): o=s.at(n);s.b+=d;return o

LINES=0xfffe
def mesh(sh,bitmaps):
    """Display list to indexed triangles. Neighbouring fans of the same paint become one batch."""
    d=struct.unpack('<%dh'%(len(sh.dlist)//2),sh.dlist);p=0;fill=None;line=(20,0,0xffffffff);tris=[]
    def fan(v,key,cols):
        for i in range(1,len(v)-1): tris.append((key,[(v[k],cols[k]) for k in(0,i,i+1)]))
    while True:
        op=d[p];p+=1
        if op==0: break
        if op==4:
            if d[p]: fill=sh.fills[d[p]-1]
            p+=1
        elif op==5:
            if d[p]: line=sh.lines[d[p]-1]
            p+=1
        elif op==3: p+=2
        else:
            n=d[p];p+=1;v=[(d[p+2*i],d[p+2*i+1]) for i in range(n)];p+=2*n
            if op==1:
                tris.append(((LINES,line[0],line[2]),v)) # the player widens lines when it draws them
            else:
                key=(0xffff,None)
                if fill is not None and fill.bitmap: key=(bitmaps[fill.bitmap],fill.mat)
                if fill is not None and fill.gradient: cols=[gradient(fill.gradient,*q) for q in v]
                else: cols=[fill.colour if fill is not None else 0xffffffff]*n
                fan(v,key,cols)
    batches=[]
    for key,t in tris:
        if key[0]==LINES:
            for i in range(0,len(t)-1,254): batches.append([key,t[i:i+255],[]])
            continue
        a,b,c=(q[0] for q in t)
        if (b[0]-a[0])*(c[1]-a[1])==(c[0]-a[0])*(b[1]-a[1]): continue
        cur=batches[-1] if batches else None
        if cur is None or cur[0]!=key or len(cur[1])+sum(q not in cur[1] for q in set(t))>255: cur=[key,{},[]];batches.append(cur)
        for q in t: cur[2].append(cur[1].setdefault(q,len(cur[1])))
    pts=[q[0] for b in batches if b[0][0]!=LINES for q in b[1]]+[z for b in batches if b[0][0]==LINES for q,r in zip(b[1],b[1][1:]) for z in line_fan(*q,*r,b[0][1])]
    xs=[q[0] for q in pts];ys=[q[1] for q in pts]
    s16=lambda v:max(-32768,min(32767,v))
    o=struct.pack('<BBH4h',1,0,len(batches),*( [s16(min(xs)),s16(min(ys)),s16(max(xs)),s16(max(ys))] if xs else [0]*4))
    for key,V,I in batches:
        if key[0]==LINES:
            o+=struct.pack('<HBBHHI',LINES,len(V),0,key[1],3+len(V),key[2])+b''.join(struct.pack('<2h',s16(x),s16(y)) for x,y in V);continue
        tex,mat=key
        cols={q[1] for q in V};vc=len(cols)>1;body=b''.join(struct.pack('<2h',s16(q[0][0]),s16(q[0][1])) for q in V)
        if tex!=0xffff:
            a,b,c,e,tx,ty=struct.unpack('<6f',mat)
            for (x,y),_ in V: x*=0.05;y*=0.05;body+=struct.pack('<2f',a*x+c*y+tx,b*x+e*y+ty)
        if vc: body+=b''.join(struct.pack('<I',q[1]) for q in V)
        body+=bytes(I);body+=bytes(-len(body)%4)
        o+=struct.pack('<HBBHHI',tex,len(V),vc,len(I)//3,(12+len(body))//4,next(iter(cols)))+body
    return o

def compile_pck(data,name='?',stats=None,listing=None):
    data=data[:12]+struct.pack('<I',len(data)-0x80+16)+data[16:]+bytes(16) # legal.pck ends inside its last text
    m=baker.FromPck(data,name).model();names=Names();w=Out();base=m.base
    R=struct.Struct('<I');w.b+=bytes(64);objs=[0]*len(m.objects)
    texs=[];texid={}
    def tex(t):
        k=id(t)
        if k not in texid: texid[k]=len(texs);texs.append(t)
        return texid[k]
    # what the root can reach
    used=set();work=[]
    def need(i):
        if i and i not in used and i<len(m.objects) and m.objects[i] is not None: used.add(i);work.append(i)
    def scan(fr):
        for f in fr:
            for c in f.commands:
                if c.kind<2 and c.char!=0xffff: need(c.char)
    scan(m.frames)
    while work:
        ob=m.objects[work.pop()]
        if ob.kind==2: scan(ob.frames)
        elif ob.kind==1:
            for f in ob.fills: pass
        elif ob.kind==3:
            for r in ob.records: need(r.char)
        elif ob.kind==6:
            for f,h in ob.sheet_needs: need(f)
        elif ob.kind==7: need(ob.font)
    scripts={}
    def script(a):
        if a is None: return 0
        c=bytes(a.code)
        if c not in scripts:
            ir=compile_script(c,names,stats)
            if ir not in scripts: scripts[ir]=w.add(ir,2);listing is not None and listing.append((scripts[ir],ir))
            scripts[c]=scripts[ir]
        return scripts[c]
    streams={}
    def frames(fr):
        out=[]
        for f in fr:
            s=[];rem=scr=0
            for c in f.commands:
                if c.kind==2: s+=[2,c.depth];rem=1
                elif c.kind in(3,4):
                    o=script(c.action)
                    if o: s+=[c.kind,o&0xffff,o>>16];scr=1
                else:
                    fl=0;e=[]
                    if c.char!=0xffff: fl|=1;e+=[c.char]
                    if c.mat is not None: fl|=2|(c.flags&1)<<2|(c.flags&2)<<2;e+=[v&0xffff for v in c.mat]
                    if c.cx is not None: fl|=16;e+=list(struct.unpack('<4H',c.cx))
                    if c.kind==1:
                        ev=[x for x in c.events or [] if x[0]&3];nm=names.sym(c.name) if c.name is not None and c.char!=0xffff else 0xffff
                        if c.name is not None and c.name and nm>=0x8000 and nm!=0xffff: pass
                        if ev or nm!=0xffff:
                            fl|=32;e+=[nm,c.event_flags&3|len(ev)<<8]
                            if ev: scr=1
                            for x in ev: o=script(x[1]);e+=[x[0]&3,o&0xffff,o>>16]
                    s+=[1|fl<<8,c.depth]+e
            s=struct.pack('<%dH'%(len(s)+2),rem|scr<<1,*s,0)
            if s not in streams: streams[s]=w.add(s,2)
            out.append(streams[s])
        return out
    bitmaps={i:tex(o.tex) for i,o in enumerate(m.objects) if o is not None and o.kind==4 and any(m.objects[u].kind==1 and any(f.bitmap==i for f in m.objects[u].fills) for u in used)}
    focus={}
    def wants(i): # can a pad move onto something inside this object?
        if i in focus: return focus[i]
        focus[i]=0;ob=m.objects[i];r=0
        if ob.kind==3: r=int(not any(c[0]>>9 for c in ob.conds))
        elif ob.kind==2: r=int(any(c.kind<2 and c.char!=0xffff and m.objects[c.char] is not None and wants(c.char) for f in ob.frames for c in f.commands))
        focus[i]=r;return r
    sheets={};rects={}
    def rect(s): # the glyph rectangles of one size of a font
        if id(s) not in rects: rects[id(s)]=w.add(s.rects,2)
        return rects[id(s)]
    for i in sorted(used):
        ob=m.objects[i]
        if ob.kind==5:
            for j,s in enumerate(ob.sheets): sheets[i,s.size]=(j,s)
    meshes={}
    for i in sorted(used):
        ob=m.objects[i];k=ob.kind
        if k==1:
            b=mesh(ob,bitmaps)
            if b not in meshes: meshes[b]=w.add(b)
            objs[i]=meshes[b]
        elif k==2:
            f=frames(ob.frames);objs[i]=w.add(struct.pack('<BBH%dI'%len(f),2,wants(i),len(f),*f))
        elif k==3:
            c=[(x[0],script(x[1])) for x in ob.conds]
            b=struct.pack('<4B',3,wants(i),len(ob.records),len(c))+b''.join(struct.pack('<BBH',r.states,0,r.char)+r.mat+r.cx for r in ob.records)
            objs[i]=w.add(b+b''.join(struct.pack('<II',*x) for x in c))
        elif k==5:
            sh=[]
            for s in ob.sheets:
                t=w.add(struct.pack('<%dH'%len(s.textures),*[tex(x) for x in s.textures]),2);r=rect(s)
                sh.append(struct.pack('<hHIII',s.size,len(s.textures),r,w.add(s.texindex,1) if s.texindex else 0,t))
            n=ob.count;cd=w.add(struct.pack('<%dH'%n,*ob.codes),2) if ob.codes else 0;ad=w.add(struct.pack('<%dH'%n,*ob.advances),2) if ob.advances else 0
            objs[i]=w.add(struct.pack('<BBhIIhhhh',5,0,n,cd,ad,ob.ascent,ob.descent,ob.leading,len(sh))+ob.ascii+b''.join(sh))
        elif k==7:
            s=sheets.get((ob.font,ob.height));t=w.add((ob.text or b'')+b'\0',1)
            objs[i]=w.add(struct.pack('<BBhIHHIHh4i',7,ob.align,ob.leading,t,names.sym(ob.var) if ob.var else 0xffff,ob.font,ob.colour,ob.height,s[0] if s else -1,ob.bw,ob.bh,ob.xmin,ob.ymin))
        elif k==6:
            runs=[];r=struct.unpack('<%dH'%(len(ob.records)//2),ob.records) if ob.records else (0,);p=0;font=None;h=1024;x=y=0;col=0xffffffff
            q=lambda v:int(((v^0x8000)-0x8000)*1024/h)
            while r[p]:
                op=r[p];p+=1
                if op==1: font,h=r[p],r[p+1];p+=2
                elif op==2: col=r[p]|r[p+1]<<16;p+=2
                elif op==3: y=q(r[p]);p+=1
                elif op==4: x=q(r[p]);p+=1
                elif op==5:
                    n=r[p];p+=1;s=sheets.get((font,h))
                    for _ in range(n):
                        g,adv=r[p],r[p+1];p+=2
                        if s:
                            sh=s[1];t=tex(sh.textures[sh.texindex[g] if sh.texindex else 0]);key=(col,h,t,rect(sh))
                            if not runs or runs[-1][0]!=key or abs(x-runs[-1][1])>20000 or y!=runs[-1][2]: runs.append([key,x,y,b''])
                            u,v,gw,gh,x0,y0,x1,y1=struct.unpack_from('<4B4h',sh.rects,12*g)
                            if gw and gh: runs[-1][3]+=struct.pack('<Hh',g,x-runs[-1][1])
                        x+=q(adv)
            runs=[x for x in runs if x[3]]
            objs[i]=w.add(struct.pack('<BBH',6,0,len(runs))+ob.mat+b''.join(struct.pack('<IfiiHHI',c,h*0.000048828126,x,y,t,len(g)//4,rc)+g for (c,h,t,rc),x,y,g in runs))
    f=frames(m.frames);root=w.add(struct.pack('<BBH%dI'%len(f),2,1,len(f),*f))
    # lookup tables
    strs=[w.add(x+b'\0',1) for x in names.strs];symo=[names.sid[x] if x in names.sid else None for x in names.syms]
    symo=[strs[j] if j is not None else w.add(x+b'\0',1) for j,x in zip(symo,names.syms)]
    strtab=w.add(struct.pack('<%dI'%len(strs),*strs));symtab=w.add(struct.pack('<%dI'%len(symo),*symo))
    size=16
    while size<len(symo): size*=2
    bucket=[0xffff]*size;nxt=[0xffff]*len(symo)
    for i in reversed(range(len(symo))):
        h=5381
        for c in names.syms[i].lower(): h=(h*33^c)&0xffffffff
        h&=size-1;nxt[i]=bucket[h];bucket[h]=i
    ho=w.add(struct.pack('<%dH'%size,*bucket),2);hn=w.add(struct.pack('<%dH'%len(nxt),*nxt),2);ot=w.add(struct.pack('<%dI'%len(objs),*objs))
    code_end=w.at(64)
    # GS textures: the game's own gfxTexture records, pointers relative to the resource base
    seen={};to=[]
    for t in texs:
        s=t.src;raw=data[s['tex']:s['tex']+160];mip=bytearray(data[s['mip']:s['mip']+96]);ncol=len(t.palette)//4
        pal=bytes(data[s['pal']:s['pal']+16])+t.palette;key=(raw[:0x84]+raw[0x98:],bytes(mip[:4]+mip[12:]),pal,t.pixels)
        if key not in seen:
            px=w.add(t.pixels,64);pl=w.add(pal,16);R.pack_into(mip,8,base+px);mo=w.add(bytes(mip),16)
            x=bytearray(raw);R.pack_into(x,0x90,base+pl);R.pack_into(x,0x94,base+mo);seen[key]=w.add(bytes(x),64)
        to.append(seen[key])
    uniq=sorted(set(to));remap={o:i for i,o in enumerate(uniq)}
    ttab=w.add(struct.pack('<%dI'%(len(to)+len(uniq)),*to,*uniq));w.at(16)
    rect=struct.unpack('<4f',m.rect)
    hdr=struct.pack('<IIIHHIHHIIIIHHIffII',0x31564955,0,len(w.b),m.rate,len(objs),ot,len(symo),size-1,symtab,ho,hn,strtab,len(strs),len(to),ttab,rect[1]-rect[0],rect[3]-rect[2],root,len(uniq))
    assert len(hdr)<=64,len(hdr);w.b[:len(hdr)]=hdr
    if stats is not None: stats.update({'code':code_end,'total':len(w.b),'old':len(data),'scripts':len([1 for k in scripts if k]),'symbols':len(symo)})
    return struct.pack('<4I',base,m.version,1,len(w.b))+bytes(data[16:128])+bytes(w.b)

def disassemble(ir):
    W=struct.unpack('<%dH'%(len(ir)//2),ir);p=0
    ext={'PUSHS':1,'PUSHI':1,'PUSHL':2,'PUSHF':2,'GETV':1,'SETV':1,'GETM':1,'SETM':1,'GETG':1,'GETR':1,'GETT':1,'SETG':1,'SETR':1,'SETT':1,'CALL':1,'NEW':1,'JMP':1,'JT':1,'JF':1,'GOTO':1,'EQSC':1,'JEQSC':2,'JNESC':2,'EQ2I':1,'JEQ2I':2,'JNE2I':2,'LT2I':1,'GT2I':1,'JGSNE':3,'JGINE':3,'COUNT':1}
    while p<len(W): n=OPS[W[p]&255];e=ext.get(n,0);yield p,n,W[p]>>8,W[p+1:p+1+e];p+=1+e

def _one(a):
    f,o=a
    try:
        st=collections.Counter();d=compile_pck(open(f,'rb').read(),os.path.basename(f),st)
        with open(o,'wb') as h: h.write(d)
        return f,st,None
    except Exception as e: return f,None,'%s: %s'%(type(e).__name__,e)

def main(v):
    if v[:1]==['build'] and len(v)==3:
        f,st,e=_one(v[1:]);print(e or dict(st));return bool(e)
    if v[:1]==['all'] and len(v)>=3:
        from concurrent.futures import ProcessPoolExecutor
        os.makedirs(v[2],exist_ok=True);fs=[f for f in sorted(glob.glob(v[1]+'/*.pck')) if len(v)==3 or any(x in os.path.basename(f) for x in v[3:])];T=collections.Counter();bad=0
        with ProcessPoolExecutor(min(44,os.cpu_count() or 4)) as p:
            for f,st,e in p.map(_one,[(f,v[2]+'/'+os.path.basename(f)) for f in fs],chunksize=2):
                if e: bad+=1;print(os.path.basename(f),e)
                else: T+=st
        print(len(fs)-bad,'built,',bad,'failed',dict(T));return bool(bad)
    if v[:1]==['dis'] and len(v)==2:
        L=[];compile_pck(open(v[1],'rb').read(),v[1],listing=L)
        for o,ir in L:
            print('script %#x'%o)
            for p,n,a,e in disassemble(ir): print('  %4d %-6s %d %s'%(p,n,a,e))
        return 0
    print(__doc__);return 2
if __name__=='__main__': sys.exit(main(sys.argv[1:]))
