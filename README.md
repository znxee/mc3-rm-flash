# mc3-rm-flash

Midnight Club 3: DUB Edition Remix (PS2, SLUS-21355) draws its menus, garage and race displays with a Flash player. This project replaces it:

- **a converter** turns every Flash `.pck` of `ASSETS/flash` into a native file: triangles, packed timelines and small compiled scripts. No SWF data or ActionScript bytecode is left in it;
- **a player** for those files, written for the PS2, takes the memory of the old player. It needs no extra heap.

On the 1,224 movies of the test installation: 992 MB became 664 MB. Instructions run, counted in the PC comparison: 7.2 times fewer to update and 2.7 times
fewer to draw.

## State

| Checked | Result |
|---|---|
| PC comparison of all 1,224 movies: picture, sounds and variables, with invented inputs | 1,220 identical; in 4 the original player itself crashed |
| PCSX2, side by side with the original player | garage, rims, body and parts shops, race, career, race editor, Tokyo, split screen |
| PCSX2 with 128 MB of RAM | this player: garage, buying rims, four races in a row, no crash |
| Other Flash files in the test installation | none outside `ASSETS/flash`; the player refused no file in any test |
| LAN and online sessions, a real console | **not tested** |

The player only fits SLUS-21355. It checks one instruction of the game and does nothing on another version.

## Folders

| Folder | Content |
|---|---|
| `convert/` | `uic.py`, Flash `.pck` to native. `mc3_swf.py`, `.pck` to `.swf`. `mc3_swf2pck.py`, `.swf` to `.pck`. `rims.py`, a 350Z rim list from JSON |
| `player/` | the player (`src/`), its build script and `mkmod.py`, which makes the `.MOD` |
| `compare/` | runs the original code of the game and the new player on the PC, and compares them |
| `research/` | statistics and listings of the original movies |
| `emulator/` | the PCSX2 test scripts, for reference (see below) |
| `garage_slot/` | a fix for the 32 MB single-slot garage of `VIP2CORE.MOD`, found during these tests |
| `audio_fix/` | a fix for `SYSTEM/AUDVAG.IRX`, which closed finished music files twice and broke other reads (`python audio_fix/fix_audvag.py IN OUT`) |
| `FORMAT.md` | file format, script operations, module, known crashes |

## What you need

- your own copy of the game, extracted to a HostFS folder. No game file is included here;
- a module loader that accepts `shim_once` modules in `MC3BOOT.INI` (mc3boot);
- Python 3.12 (the version used) with NumPy for `mc3_swf2pck.py`; Pillow is optional, for the picture tools;
- the ps2dev EE compiler (`mips64r5900el-ps2-elf`, GCC 15.2 was used) to build the player, and a PC `g++` for the comparison;
- JPEXS FFDec only for `rims.py` and `mc3_swf.py verify`. Set `FFDEC` when it is not in its default folder.

Run all commands from this folder, in a POSIX shell (MSYS2 or Git Bash on Windows). Paths below are examples.

## Convert and install

```sh
python convert/uic.py all hostfs/ASSETS/flash native     # about 660 MB for the whole game
sh player/build.sh mod                                   # makes out/UINATIVE.MOD
```

1. Keep a copy of the original `ASSETS/flash`.
2. Put the converted files in `ASSETS/flash`, with the same names. The folder must stay: the game looks for its screens there.
3. Copy `out/UINATIVE.MOD` to `mods/` and add `mods/UINATIVE.MOD = shim_once` as the **first** line of `[mods]` in `MC3BOOT.INI`.

Install the files and the module together. The module cannot play Flash files, and the original player cannot play native ones. Modules that patch the
code of the original player, as `RIMSGS.MOD` does, cannot be used with it. `FORMAT.md` says what other modules may call.

To go back, restore the original folder and remove the line.

## Edit a screen

```sh
python convert/mc3_swf.py swf hostfs/ASSETS/flash/pause.pck --out swf      # open swf/pause.swf in FFDec or a Flash editor
python convert/mc3_swf2pck.py pck swf/pause.swf --out flash
python convert/uic.py build flash/pause.pck native/pause.pck
```

Without an edit this path gives back the same native file (checked with the 350Z movie). `python convert/uic.py dis FILE.pck` lists the compiled scripts of a Flash file.

Rim list of the 350Z: `python convert/rims.py RIMS.json NEW_FOLDER SOURCE.swf`. `rims_example.json` has 139 rims. The source movie must already hold every rim you list.

## Check a change

```sh
sh player/build.sh test
HOSTFS=hostfs NATIVE=native python compare/corpus.py 60 3           # frames, seed; add names to pick movies
```

`{0: N}` means that N movies are identical. `HOSTFS` is the folder with `MC3.ELF` and the original `ASSETS/flash`. `JOBS` sets how many run at once (40 by default).
This does not cover pad reading, texture loading or speed. Those need the emulator or a console.

## Compilers

`build.sh` uses `mips64r5900el-ps2-elf-g++` from `PATH`, or `EE=/path/to/bin/mips64r5900el-ps2-elf`. `CXX` names the PC compiler. In MSYS2, put `mingw64/bin` before `usr/bin` in `PATH`.

## The emulator scripts

`emulator/` shows how the two players were compared in PCSX2. It does not run as it is: it needs a prepared profile with a save, a driver that presses the buttons
and a memory probe, which are not included (`PCSX2_PROFILE`, `PCSX2_DRIVER`, `PROBE_DIR`, `GARAGE_STEPS`, `GAME_PROFILE`). It replaces files in the `HOSTFS` folder while it runs,
so use a copy.

## Known limits

- The player space is nearly full (about 96 bytes free).
- Changing cars quickly in the garage can crash the game with either player. See `FORMAT.md`.
- `Heap overrun` on Next Race with large added cars also happens with either player. See `FORMAT.md`.

## License

GNU General Public License, version 3. See `LICENSE`. It covers the code in this folder, not the game or files converted from it.
