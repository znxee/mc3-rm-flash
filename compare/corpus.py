"""Compare every movie, original player against native, in parallel: corpus.py FRAMES SEED [name...]

HOSTFS: folder of the original game, with MC3.ELF and ASSETS/flash. NATIVE: folder of the converted movies (default: build)."""
import sys,os,glob,subprocess,collections
from concurrent.futures import ThreadPoolExecutor
F,seed,pick=sys.argv[1],sys.argv[2],sys.argv[3:]
H=os.environ['HOSTFS'].replace('\\','/');N=os.environ.get('NATIVE','build').replace('\\','/');os.chdir(os.path.dirname(os.path.abspath(__file__))+'/..')
fs=[f for f in sorted(glob.glob(H+'/ASSETS/flash/*.pck')) if os.path.exists(N+'/'+os.path.basename(f)) and (not pick or any(p in os.path.basename(f) for p in pick))]
def one(f):
    n=os.path.basename(f)
    try: r=subprocess.run([os.path.abspath('out/compare.exe'),H+'/MC3.ELF',f,F,seed,N+'/'+n,'out/ui_test.elf','out/ui_test.sym'],capture_output=True,text=True,timeout=600,env=dict(os.environ,NOIMAGE='1'));return n,r.returncode,r.stdout+r.stderr
    except subprocess.TimeoutExpired: return n,99,'timeout'
C=collections.Counter();out=open('out/corpus_%s_%s.txt'%(F,seed),'w');shown=0
with ThreadPoolExecutor(int(os.environ.get('JOBS','40'))) as p:
    for n,rc,t in p.map(one,fs):
        if rc==3 and 'original player: ' in t: rc='original stopped' # invented inputs can crash it; nothing to compare
        C[rc]+=1;out.write(t)
        if rc not in(0,'original stopped') and shown<40: shown+=1;print(n,rc,' | '.join(t.replace(H+'/ASSETS/flash','').strip().split('\n')[:3])[:260])
print(dict(C))
