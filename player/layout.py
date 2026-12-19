"""layout.py OBJECT: write player/src/image.ld, the memory map of the player, for the functions in OBJECT.

Old functions the game and other mods still call have addresses inside the image. A jump must stay at each (see AT in ui.cpp), which cuts the
space into pieces; this decides which functions go before each jump. The linker's own option for that crashes on this target."""
import os,re,subprocess,sys
FIRST,END=0x20B6B0,0x213438
JUMPS=[0x20B720,0x20B890,0x20BE78,0x20C2F8,0x20C668,0x20E0B0,0x20E750]
out=subprocess.run([os.environ.get('EE','mips64r5900el-ps2-elf')+'-objdump','-h',sys.argv[1]],capture_output=True,text=True,check=True).stdout
size={m[1]:(int(m[2],16)+7)&~7 for m in re.finditer(r'^\s*\d+ (\.text\.\S+)\s+([0-9a-f]+)',out,re.M)}
left=sorted(size,key=size.get,reverse=True);sections='';at=FIRST;waste=0
for j in JUMPS:
    room=j-at;names=[]
    for n in left[:]:
        if size[n]<=room:names.append(n);room-=size[n];left.remove(n)
    waste+=room;lines=''.join('    *(%s)\n'%n for n in names)
    sections+='  .t%X 0x%X : SUBALIGN(8) {\n%s  }\n  .a%X 0x%X : { KEEP(*(.at_%X)) }\n'%(j,at,lines,j,j,j);at=j+8
print('layout: %d bytes lost before the jumps, %d functions after them'%(waste,len(left)))
open('player/src/image.ld','w',newline='\n').write('''/* Written by layout.py. The player lives where the old one was. The first part, 0x20A9D8-0x20B6B0, keeps the old entry points, which jump
   here, and the few instructions other mods look at or patch (0x20AD7C, 0x20AED8, 0x20B6A8); two buffers fill the largest gaps between them. */
MEMORY
{
  gap1 (w) : ORIGIN = 0x20A9E0, LENGTH = 0x20AC40 - 0x20A9E0
  gap2 (w) : ORIGIN = 0x20B388, LENGTH = 0x20B6A8 - 0x20B388
  old (wx) : ORIGIN = 0x%X, LENGTH = 0x%X - 0x%X
}
SECTIONS
{
  .gap1 (NOLOAD) : { *(.gap1) } > gap1
  .gap2 (NOLOAD) : { *(.gap2) } > gap2
%s  .text 0x%X : SUBALIGN(8) { *(.text .text.*) } > old
  .rodata : { *(.rodata .rodata.*) } > old
  .data   : { *(.data .data.*) } > old
  .bss    : { *(.bss .bss.*) *(COMMON) } > old
  imageEnd = .;
  /DISCARD/ : { *(.comment) *(.pdr) *(.reginfo) *(.MIPS.abiflags) *(.gnu.attributes) }
}
'''%(FIRST,END,FIRST,re.sub(r'(?m)^(  \}|  \.a.*\})$',r'\1 > old',sections),at))
