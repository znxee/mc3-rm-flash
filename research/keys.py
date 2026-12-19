"""Print the pad tables of the game ELF, the contents of player/src/keys.inc: keys.py MC3.ELF"""
import struct,sys
d=open(sys.argv[1],'rb').read()
ph=struct.unpack_from('<I',d,28)[0];n=struct.unpack_from('<H',d,44)[0];S=[struct.unpack_from('<8I',d,ph+32*i) for i in range(n)]
def rd(va,k):
    for s in S:
        if s[0]==1 and s[2]<=va<s[2]+s[4]: return d[va-s[2]+s[1]:va-s[2]+s[1]+k]
def table(va,stop):
    r=[]
    while 1:
        t=struct.unpack('<3i',rd(va,12));va+=12;r.append(t)
        if t[stop]==-1: return r
f=lambda r:'{'+','.join('{%d,%d,%d}'%t for t in r)+'}'
a=table(0x63f328,2);b=table(0x63f410,1);print(len(a),len(b),b[-2:])
open('player/src/keys.inc','w').write('// Pad layout, from the game: which controls fill each pad value, then which value answers for each key code.\nstatic const KeyMap VALUES[]=%s;\nstatic const KeyMap KEYS[]=%s;\n'%(f(a),f(b)))
