#!/bin/sh
# Compile the player. "test" builds it for the PC comparison; "mod" makes the game module. Both link it at its final address.
set -e
# Needs the ps2dev EE compiler in PATH, or EE=/path/to/bin/mips64r5900el-ps2-elf; "test" also needs a PC g++ (CXX).
cd "$(dirname "$0")/.."; export EE=${EE:-mips64r5900el-ps2-elf}; mkdir -p out
F="-Os -G0 -mno-abicalls -nostdlib -ffreestanding -fno-exceptions -fno-rtti -mno-explicit-relocs -fno-builtin -fno-tree-loop-distribute-patterns -Wall -Wno-unused-function -Wno-misleading-indentation -DREAD_PAD=${READ_PAD:-0x234D58}"
image(){ $EE-g++ $F -ffunction-sections $2 -c player/src/ui.cpp -o out/$1.o; python -B player/layout.py out/$1.o; $EE-ld -z max-page-size=16 -T player/src/image.ld --entry=uiOpen -o out/$1.elf out/$1.o; $EE-nm out/$1.elf > out/$1.sym; $EE-size out/$1.elf; }
case "$1" in
mod) image image -DMODULE; $EE-objcopy -O binary out/image.elf out/image.bin
  sed -n 's/^\([0-9a-f]*\) T \(ui[A-Za-z]*\)$/#define UI_\2 0x\1/p' out/image.sym > out/ui_symbols.h
  $EE-g++ $F -Iout -Wa,-Iout -c player/src/install.cpp -o out/mod.o; $EE-ld -q --entry=install -T player/src/mod.ld out/mod.o -o out/mod.elf
  python -B player/mkmod.py out/mod.elf out/UINATIVE.MOD; exit;;
test) image ui_test;;
esac
${CXX:-g++} -O2 -std=gnu++17 -static -w -DWITH_NATIVE -o out/compare.exe compare/main.cpp
