// Puts the new player (out/image.bin, linked by image.ld) where the old one was, then gives this module's memory back to the game.
// The game has no room to spare in its heap: see uiCarPages.
// Load it as `shim_once`: it must run before the game opens its first movie.
#include "ui.h"
#include "ui_symbols.h" // addresses of the functions in the image, from build.sh
extern "C" const u32 image[],imageStop[];
__asm__(".section .rodata.image,\"a\"\n.align 2\nimage: .incbin \"image.bin\"\nimageStop:\n.globl image,imageStop\n.previous");
enum{PLACE=0x20B6B0,PLACE_END=0x213438};
struct Patch{u32 at,to;};
// The old entry points: the game and other mods go on calling them.
static const Patch ENTRIES[]={
    {0x20A9D8,UI_uiOpen},{0x20ACD0,UI_uiAdvance},{0x20ADA8,UI_uiAdvanceMany},{0x20AF08,UI_uiAdvanceTwo},{0x20AF38,UI_uiDraw},{0x20AF60,UI_uiFind},
    {0x20B018,UI_uiGetItem},{0x20B0C0,UI_uiSetItem},{0x20B198,UI_uiSetInt},{0x20B1D0,UI_uiGetInt},{0x20B218,UI_uiSetFloat},{0x20B258,UI_uiSetBool},
    {0x20B290,UI_uiGetBool},{0x20B2D8,UI_uiSetText},{0x20B310,UI_uiGetText},{0x20B380,UI_uiClose}, {0x20AC40,UI_uiSelect},{0x20AC98,UI_uiUnselect}};
// Calls whose old target is now inside the image, and the places where the game read array objects itself.
static const Patch CALLS[]={
    {0x320690,UI_uiInputOpen},{0x3206CC,UI_uiInputClose},{0x2CADAC,UI_uiCarPages},
    {0x1A2E10,UI_uiAsInt},{0x3209FC,UI_uiAsInt},{0x328A14,UI_uiAsInt},{0x328A28,UI_uiAsInt},{0x328A98,UI_uiAsInt},{0x328AAC,UI_uiAsInt},{0x3332B4,UI_uiAsInt},{0x3332CC,UI_uiAsInt},{0x3375E4,UI_uiAsInt},
    {0x328D4C,UI_uiLength},{0x328D5C,UI_uiLength},{0x328F50,UI_uiLength},{0x3291EC,UI_uiLength},{0x329828,UI_uiLength},{0x329924,UI_uiLength},{0x329A80,UI_uiLength},
    {0x32A194,UI_uiLength},{0x32A9C0,UI_uiLength},{0x32E25C,UI_uiLength},{0x32E494,UI_uiLength},{0x337338,UI_uiLength},{0x337598,UI_uiLength}};
extern "C" void placePlayer(){
    volatile u32 *w=(volatile u32*)PLACE;
    if(*(volatile u32*)0x20B890==0x27BDFFF0){ // not another game version
        for(const u32 *p=image;p<imageStop;)*w++=*p++;
        while((u32)w<PLACE_END)*w++=0;
        for(const Patch &p:ENTRIES){volatile u32 *a=(volatile u32*)p.at;a[0]=0x08000000|p.to>>2;a[1]=0;} // j; nop
        for(const Patch &p:CALLS)*(volatile u32*)p.at=0x0C000000|p.to>>2; // jal
        *(volatile u32*)0x6248E0=UI_uiMember;*(volatile u32*)0x6248E4=UI_uiSetMember; // see uiFind
        GAME(void,0x546C20,int)(0);GAME(void,0x546C20,int)(2);}} // the game's FlushCache: data, then instructions
// The module starts here, so its own address is also the block the loader took from the heap. Freeing it is the last thing it does,
// with a jump: the game's operator delete returns to the loader.
__asm__(".section .text.start,\"ax\"\n.set push\n.set noreorder\n.globl install\ninstall: addiu $sp,$sp,-16\nsd $31,0($sp)\njal placePlayer\nnop\nld $31,0($sp)\n"
    "lui $4,%hi(install)\naddiu $4,$4,%lo(install)\nj 0x3B1588\naddiu $sp,$sp,16\n.set pop\n.previous");
