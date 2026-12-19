"""The shared probe of the Rims tests, plus the counters of the native UI, found through the redirected draw call."""
import os,sys,struct
sys.path.insert(0,os.environ['PROBE_DIR'])
import probe6
SYM={l.split()[2]:int(l.split()[0],16) for l in open(os.path.join(os.path.dirname(os.path.abspath(__file__)),'../out/image.sym')) if len(l.split())==3}
seen=[]
reads=[0,0] # emulator/readlog.cpp: where its record is, how many failed reads were shown
def badReads(mem):
    if not reads[0]:
        if len(seen)<2: return
        ram=b''.join(mem.read(a,0x4000) for a in range(0x700000,0x800000,0x4000));at=ram.find(struct.pack('<4I',0x474C4452,0x474C4452,0x31323335,0x474C4452))
        if at<0: sys.exit('no read recorder')
        reads[0]=0x700000+at;print('recorder at %x'%reads[0])
    n,bad,events=struct.unpack('<3I',mem.read(reads[0]+16,12))
    if bad==reads[1]: return
    for i in range(max(reads[1],bad-16),bad): print('BAD READ',[hex(x) for x in struct.unpack('<6I',mem.read(reads[0]+28+24*(i&15),24))])
    for i in range(max(0,events-60),events):
        raw=mem.read(reads[0]+28+384+64*(i&127),64);k,fd,t,ra=struct.unpack('<4I',raw[:16])
        print(i,'open ' if k==1 else 'close',fd,'thread',t,'from %x'%ra,raw[16:60].split(b'\0')[0].decode('latin1') if k==1 else ' '.join('%x'%x for x in struct.unpack('<12I',raw[16:]) if 0x100000<=x<0x800000))
    reads[1]=bad
def dump(mem,path): open(path,'wb').write(b'\0'*0x80000+b''.join(mem.read(a,0x4000) for a in range(0x80000,0x2000000,0x4000)))
def read(pine):
    mem=probe6.stock.native.Memory(pine=pine)
    if os.environ.get('UI_RAM') and ('UI_RAM_AT' not in os.environ or (probe6.read(pine).get('shop') or {}).get('choice_depth')==int(os.environ['UI_RAM_AT'])): # whole memory to a file, for a game that stopped
        dump(mem,os.environ['UI_RAM'])
    result=probe6.read(pine)
    g=int(result.get('garage_pointer') or '0',16)
    if result.get('garage_active') and g: print('slots',['%x'%mem.u32(g+o) for o in (1804,1808,1812,1816)],'index',mem.u32(g+1836),'state',mem.u32(g+1844),(result.get('garage_config') or {}).get('vehicle'))
    if os.environ.get('UI_RAM_STUCK'): # the same: for a walk through the car list that stopped moving
        seen.append((result.get('garage_config') or {}).get('vehicle'))
        if len(seen)>=4 and seen[-1] and len(set(seen[-4:]))==1: dump(mem,os.environ['UI_RAM_STUCK']);sys.exit('the car list stopped at '+seen[-1])
    if os.environ.get('UI_EXTRA','').endswith('READLOG.MOD'): badReads(mem)
    word=mem.u32(0x20af38)
    if word>>26!=2: return result # still the old player
    raw=mem.read(SYM['_ZL5stats'],40)
    if raw[:4]==b'UIST': result['ui']=dict(zip('placed refused open frames draws frame_ticks draw_ticks peak spilled'.split(),struct.unpack('<9I',raw[4:])))
    return result
