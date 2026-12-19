"""Make the fixed AUDVAG.IRX: after a stream closes its file at the end, its slot keeps 0x7FFF, a number no file has.
The slot still counts as used (only -1 means free), and the later close of 0x7FFF does nothing."""
import struct,hashlib,sys
src,dst=sys.argv[1:3];d=bytearray(open(src,'rb').read());assert hashlib.md5(d).hexdigest()=='ed96f7d888a069a108e919ddc8a51ad3','not the known AUDVAG.IRX'
for at,old,new in ((0x4ae0,0,0x24027FFF),   # addiu v0,zero,0x7FFF  (branch delay slot; v0 is loaded again at 0x4AF4)
                   (0x4ae8,0,0xAE420000)):  # sw v0,0(s2)           (delay slot of the close)
    assert struct.unpack_from('<I',d,0xa0+at)[0]==old;struct.pack_into('<I',d,0xa0+at,new)
open(dst,'wb').write(d);print(dst,hashlib.md5(d).hexdigest())
