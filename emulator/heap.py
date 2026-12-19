"""heap.py RUN: watch the main heap of a running test from outside the emulator, until it closes.

Writes runs/RUN/heap.txt: one line a second with the highest top of the heap, and the blocks at every peak above the last
ones (runs/RUN/heap_N.txt: address, size, used, caller). Reads memory only.
"""
import ctypes,subprocess,json,re,sys,time,struct,collections
from ctypes import wintypes as w
from pathlib import Path
name=sys.argv[1];run=Path(__file__).resolve().parents[1]/'runs'/name;HEAP=0x677740
WATCH={0x6144bc:'loader',0x6160ec:'lateblock',0x619b00:'mode',0x6144c0:'small heap',0x61442c:'f17452',0x715864:'depth'}
k=ctypes.WinDLL('kernel32',use_last_error=True);k.OpenProcess.restype=w.HANDLE
k.ReadProcessMemory.argtypes=[w.HANDLE,ctypes.c_void_p,ctypes.c_void_p,ctypes.c_size_t,ctypes.POINTER(ctypes.c_size_t)]
def find():
    out=subprocess.run(['powershell','-NoProfile','-Command',"Get-CimInstance Win32_Process | ?{$_.Name -like '*pcsx2*'} | select ProcessId,CommandLine | ConvertTo-Json"],capture_output=True,text=True,errors='replace').stdout
    d=json.loads(out or '[]')
    return [p['ProcessId'] for p in (d if isinstance(d,list) else [d]) if '\\runs\\'+name+'\\' in (p['CommandLine'] or '')]
def get(h,a,n):
    b=ctypes.create_string_buffer(n);g=ctypes.c_size_t();return b.raw if k.ReadProcessMemory(h,a,b,n,ctypes.byref(g)) else None
def walk(d):
    u=lambda a:struct.unpack_from('<I',d,a)[0]
    base,limit,top=u(HEAP+4),u(HEAP+8),u(HEAP+12);a=base;out=[];prev=0
    while a<base+top:
        f,n,_,who=struct.unpack_from('<4I',d,a)
        if a!=base and f&~7!=prev: return None # the game was changing the list
        out.append((a,n,f&1,who));prev=a;a+=(n+15&~15)+16
        if a>0x1fffff0: return None
    return out
def main():
    pid=[]
    for _ in range(120):
        pid=find()
        if pid: break
        time.sleep(1)
    h=k.OpenProcess(0x410,False,pid[0]);base=None
    while not base:
        for a in sorted({int(x,16) for x in re.findall(r'@ 0x([0-9A-Fa-f]{12,16})',(run/'pcsx2.log').read_text(errors='replace'))}):
            if (get(h,a+0x61d050,4) or b'')==b'S3CM': base=a
        time.sleep(1)
    log=open(run/'heap.txt','w');t0=time.time();peak=0;best=0;dump=None;n=0;sec=0;old=0;low=0;was={};late=0;over=0;temp=0;tmax=0
    while True:
        r=get(h,base+HEAP+4,12)
        if r is None: break
        _,limit,top=struct.unpack('<3I',r)
        if limit!=old: print('     %.3f limit %d to %d, top %d, highest under the old limit %d'%(time.time()-t0,old,limit,top,low),file=log);old=limit;low=0
        low=max(low,top)
        t=struct.unpack('<I',get(h,base+0x6144c0,4) or b'\0'*4)[0] # the loader's temporary heap
        if t:
            a,size,use=struct.unpack('<3I',get(h,base+t+4,12) or b'\0'*12);temp=size
            if use<=size: tmax=max(tmax,use)
        elif temp: print('     %.3f temporary heap closed: %d of %d used'%(time.time()-t0,tmax,temp),file=log);temp=tmax=0
        for a,label in WATCH.items():
            v=struct.unpack('<I',get(h,base+a,4) or b'\0'*4)[0]
            if was.get(a)!=v:
                print('     %.3f %s %x, limit %d top %d'%(time.time()-t0,label,v,limit,top),file=log);was[a]=v
                if label=='lateblock' and v or label=='mode': # the tightest moment of a race load
                    d=get(h,base,0x2000000);b=walk(d);t=struct.unpack_from('<I',d,0x6144c0)[0]
                    if b and v: late+=1;(run/('late_%d.txt'%late)).write_text('limit %d top %d, temporary heap %s\n'%(*struct.unpack_from('<2I',d,HEAP+8),struct.unpack_from('<3I',d,t+4) if t else 0)+''.join('%08x %8d %d %08x\n'%x for x in b))
        if top>limit and limit==old and not over: # what the game stopped with
            d=get(h,base,0x2000000);b=walk(d);over=1;print('     %.3f OVER limit %d top %d'%(time.time()-t0,limit,top),file=log,flush=True);(run/'over.bin').write_bytes(d)
        if top>peak:
            peak=top
            if limit and top>limit-0x80000 and top>best+1024: dump=get(h,base,0x2000000);best=top
        if time.time()-t0>=sec+1:
            sec+=1
            if limit: print('%4d top %8d left %8d'%(sec,peak,limit-peak),end='',file=log)
            if dump:
                b=walk(dump);u=lambda a:struct.unpack_from('<I',dump,a)[0]
                if b:
                    n+=1;(run/('heap_%d.txt'%n)).write_text('limit %d top %d\n'%(u(HEAP+8),u(HEAP+12))+''.join('%08x %8d %d %08x\n'%x for x in b))
                    print('  heap_%d used %d free %d largest %d'%(n,sum(x[1] for x in b if x[2]),sum(x[1] for x in b if not x[2]),max([x[1] for x in b if not x[2]] or [0])),end='',file=log)
                dump=None
            print(file=log,flush=True);peak=0
            if sec%20==0: best=0
        time.sleep(.0005)
main()
