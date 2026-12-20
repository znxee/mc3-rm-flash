# Native UI files

`uic.py` turns a Flash `.pck` of the game into a native UI file with the same name. `player/src/` is the player for these
files. A native file works only with `UINATIVE.MOD`, and `UINATIVE.MOD` plays only native files (it counts and
ignores any other). Always install the two together.

## The module

`MC3BOOT.INI`: `mods/UINATIVE.MOD = shim_once`, first in `[mods]`. It copies the player over the old one
(0x20B6B0-0x213438; `layout.py` writes `player/src/image.ld`), puts a jump at each old entry point (`player/src/install.cpp`), and frees itself, so it
takes no heap and no hook slot. The heap has no room to spare: see "Heap overrun" below.

- Other mods that call the old entry points (`mcla_hud`) work unchanged.
- The words at 0x20AD7C, 0x20AED8 and 0x20B6A8 stay as they were. `fps_dt` and `proper_widescreen` patch them, and the
  new player follows the first and the last one.
- `VIP2CORE.MOD` goes deeper: it fills the Wheels, Exhaust and Extras lists by calling eight inner functions of the old player and the
  method table of its array objects (0x6248B8). `uiFind`, `uiMember`, `uiSetMember`, `uiNewObject` and `uiAddGlobal` in `player/src/entry.inc`
  serve those calls. Five of the old addresses fall inside the image, so `AT` in `player/src/ui.cpp` keeps a jump at each. Without this the
  game froze when Wheels was opened.
- A mod that calls any other inner function of the old player needs the same. `run_game.py native` puts a break at those outside the image.
- The space is nearly full: the linker refuses a larger player.
- A screen takes one block when it opens, of the size of the old player's pools plus 24 bytes a name.

## Container

The first 0x80 bytes are the resource header of the game: virtual base, version, 1, size of the body. The body
follows. All offsets below are relative to the body, little endian.

## Header (`File` in `player/src/ui.h`)

| Field | Meaning |
|---|---|
| `magic` | `0x31564955`, "UIV1" |
| `vtable` | filled in when the file is loaded; the game destroys the file through slot 2 |
| `size`, `rate` | body size; frames per second times 256 |
| `nobj`, `objects` | table of object offsets, 0 for an empty one |
| `nsym`, `hashMask`, `symbols`, `buckets`, `chain` | names and their hash table (`h*33^lowercase`, seed 5381) |
| `nstr`, `strings` | string constants of the scripts |
| `ntex`, `nunique`, `textures` | one entry per texture use, then one per distinct texture (`gfxTexture` of the game) |
| `w`, `h`, `root` | screen size in pixels; offset of the main timeline |

The first 31 names are the same in every file (`BUILTINS` in `uic.py`, `S_*` in `player/src/ui.h`). Change both together.

## Objects

The first byte is the type: 1 shape, 2 timeline, 3 button, 5 font, 6 text, 7 text field. Shapes are indexed
triangles; outlines stay polylines (`tex` 0xFFFE) and the player widens them. Text is already laid out: each letter is
a glyph number and a position, and the rectangles are those of the font. Structures are in `player/src/ui.h`.

## Timeline frames

A frame is a list of 16-bit words. The first word has bit 0 for "something changes" and bit 1 for "has scripts".

| Operation | Words |
|---|---|
| 0 | end |
| 1 + flags\*256 | place: depth, then by flag: 1 character; 2 position (4 adds scale, 8 adds rotation); 16 tint; 32 name, events |
| 2 | remove: depth |
| 3 | run script: offset (2 words) |
| 4 | run script once, when the timeline first loads: offset (2 words) |

## Scripts

16-bit words; the low byte is the operation (`OPS` in `uic.py`, the enum in `player/src/script.inc`; same order). The high
byte holds a small operand. `python convert/uic.py dis FILE` lists them.

The original player ends a script after 9,999 actions, without a word. `VIP2CORE.MOD` raises that to 65,535 (0x2117BC): the script of
a car movie with 139 rims has 16,645 actions, and cut at 9,999 it leaves `RimsNames` unfinished, so every rim reads "none". The limit here is 65,535. `COUNT` charges
the original number of actions in scripts that can get there; the converter cuts straight scripts itself.

## Tools

| Command | Use |
|---|---|
| `python convert/uic.py all IN_DIR OUT_DIR` | convert every movie |
| `sh player/build.sh test` | build the player for the PC comparison |
| `sh player/build.sh mod` | build `out/UINATIVE.MOD` |
| `python compare/corpus.py FRAMES SEED [name...]` | play the original and the native version side by side on the PC; compare picture, sounds and variables |
| `python emulator/run_game.py NAME original\|native ROUTE` | drive the private PCSX2 clone; routes `boot garage cars hasty back lancer body parts shops rims ring race next hud career net editor two`; `UI_MOVIE=FILE` uses another 350Z movie. `UI_BOOT=hud=1` adds a boot option, `UI_WITHOUT=FLOG.MOD` leaves mods out, `UI_EXTRA=FILE` adds one, `UI_128MB=1` gives the console 128 MB, `UI_SPEED=0.5` slows the emulator so that both players keep the same pace. Do not run the comparison meanwhile: the clone's movies are replaced |

The comparison runs the game's own code in an R5900 interpreter. It does not cover pad reading, texture loading or
speed; those need the emulator.

`run_game.py` turns the network adapter off in the profile of each run: the clone's adapter is real and its save holds a login.

The garage list repeats while a key is held for 8 movie frames or more, in both players. The driver holds keys for 0.15 s of real
time, and the emulator runs faster with this player (55 frames a second against 45), so one press may count as two there.

In the comparison, "original stopped" means that the invented inputs crashed the original player. `WIDE=FILE` applies the code of a
widescreen patch to both sides (file not included); other switches are in `compare/main.cpp` and `compare/native_side.h`.

## Rims from the JSON

`python convert/rims.py convert/rims_example.json OUT_DIR SOURCE.swf` builds the native 350Z movie from the list. A list of 13 rims matched
the original player in the comparison. With all 139 rims in one array literal the original player crashes, so that movie has no
reference. In the emulator it opens, and a rim was looked at, refused and bought (run f2). `RIMSGS.MOD` patches the old player and cannot be used with `UINATIVE.MOD`.

## "Heap overrun" on Next Race

Not caused by this player: the original one stops in the same way (run q6, 18th Next Race in a row). It depends on the opponents drawn.
Both captured cases (q6, w1) had several Toyota MR-S, an added car, with different bodies. The opponent model (`*_o.pck`) of
`vp_d_mrs_00` has 835,552 bytes. The game's own cars have at most 307,232; the added ones reach 1,699,568.

`uiCarPages` lowers the risk but does not remove it. While a race loads, the game takes five 67 KB pages from the main heap; they
now go to the heap of the loading screen when they fit. With it, run w2 made 40 loads, and w1 still stopped on its fifth Next Race,
before those pages were requested. The cure is in the cars: smaller opponent models, or a limit on the opponents drawn.
No limit was written here, since it would change who the player races. Where it would go: 0x4CD110 draws the opponents (called at 0x33E958 for
Arcade, 0x358A54, 0x35A0E4 and 0x363A44) and 0x4CD2B8 copies the result from spec+52+3*i (vehicle, preset, colour; count at +38).

`python emulator/heap.py RUN`, started next to `run_game.py`, records the heap of a run and the memory at the moment of an overrun.

## Crashes while changing cars in the garage

Neither needs this player: the original one has both. They show when the car is changed again before the last change ends.

1. `TLB Miss pc=0x333908 addr=0x4`: fixed by `garage_slot/empty_slot.patch`, for the sources of `VIP2CORE.MOD` (`vip2_runtime.S`, `build_vip2_image.py`).
   Its single-slot garage, used with 32 MB, frees the old car before the new one is loaded, but the slot keeps the old car's name. The game compares
   that name with the chosen car's; when they match, it shows the slot again without loading (0x333598, 0x33388C), and the slot is empty. Two cars of the same
   model in the garage are enough. With the patch, an empty slot is loaded. Both players crashed without it and passed the same steps with it. The patch
   leaves the two-slot garage (128 MB) on its old path; the same steps ran there without a crash.
2. The tail of a car file did not arrive. The game ignores the result of the read and uses what is there: `TLB Miss` at 0x2A82A8, 0x2A9CC8, 0x2AD148 or
   0x42E760. The reads return -9 (bad file number). Cause: the music module, `SYSTEM/AUDVAG.IRX`, closes a file twice. At the end of a music file it closes
   it (0x4AE4) but keeps the number, and closes that number again when the slot is released (0x3180). By then the number can belong to a game file.
   Only music in loose files (HostFS) does this. `audio_fix/fix_audvag.py` changes two instructions: the slot keeps 0x7FFF, a number no file has.
   In 2 measured runs of the original module, 43 of 180 game files shared a number with the music; in 3 runs of the fixed one, 0 of 358, and no crash.
