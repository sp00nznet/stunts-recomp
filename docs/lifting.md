# Lifting Stunts: what it took

In the order it turned up. Everything generic went into pcrecomp (on main
since pcrecomp#209).

## 1. There is no game executable

The distribution has `STUNTS.COM` (reads `SETUP.DAT` and runs its second
line, e.g. `load.exe /u MCGA /ssb`), `LOAD.EXE`, and per video mode a
`.HDR` (a 30-byte MZ header), a `.COD` and a `.DIF`, plus `EGA.CMN`. Repacks
often add `ST.COM`, a small TSR that patches the protection check; it is not
used, run or needed here.

`LOAD.EXE` (MSC 5.1, EXEPACKed) builds the game in memory:

1. `EGA.CMN` and `<mode>.COD`, each in the game's resource compression
   (type 2, a canonical Huffman code; `tools/unpack.py`, written from the
   Stunts Wiki's format notes), are placed one after the other;
2. `<mode>.DIF` patches the shared part for that mode's layout. Its format,
   read off `LOAD.EXE` at `0000:0BF0`: a stream of `u16 w`; 0 ends it; the
   position (starting at -1) advances by `w & 7FFF`, then 2 bytes, or 4 when
   bit 15 is set, are copied there. EGA needs no `.DIF`;
3. the result, under `<mode>.HDR`, is an EXEPACKed MZ, unpacked by
   pcrecomp's `tools/drm/unexepack.py`.

Without step 2 the MCGA image runs with the EGA build's data offsets: DGROUP
comes out as 3065h instead of 2B77h and the first file name it opens is
garbage. `tools/lift.py` `build_exe()` does all three.

## 2. Microsoft C 5.1, and `repnz movsw`

The game is MSC 5.1 medium model with the floating-point emulator (INT
34h-3Dh). Its `strcpy` is `repnz movsw` / `repnz movsb`; F2 on a string move
repeats exactly like F3, but lift16 emitted one move, so the driver name
`pc15` became `pc1`. Fixed in pcrecomp lift16 (and the recomp16 CPU gained
the `ret_ip` field its `iret` already wrote): pcrecomp#209.

## 3. Jump tables without a bound

Many `switch`es in the hand-written segment (1EA2h) index `jmp cs:[bx+T]`
after an `and bx,3` or with no check at all, so lift16 finds no table.
`tools/find_tables.py` takes the words at `T` while they point near `T`. Its result
is committed as addresses only in `tools/stunts_seeds.txt`, with the timer
(INT 8, `1FB2:1909`), keyboard (INT 9, `1FB2:1EA6`) and INT 16h
(`1FB2:1F85`) handlers the game installs by writing the vector table.

## 4. The sound driver

`/s<xx>` picks `<xx>15.DRV` (`/ssb` means AdLib). The game reads the file
whole into its heap, at `3C88:0000` on this machine model, and far-calls a
table of `jmp`s at its start. `tools/lift.py` lifts `AD15.DRV` from the file
as a pcrecomp code blob at that segment, so no capture run is needed. The
default arguments are `/sad`.

(Git Bash rewrites `/sad` into a Windows path; run with
`MSYS_NO_PATHCONV=1`, or from `cmd`.)

## 5. Keyboard

Stunts hooks INT 9 (its own key table and a one-key buffer) and INT 16h
(read from that buffer). lift16 turns `int 16h` into a direct call of the
runtime's BIOS, which never saw the game's buffer, so the menus ignored every
key. `bios_int16` now calls through the vector table when the game has hooked
it.

## 6. The copy question

After *Let's Drive* the game asks for a word from the manual (page, line,
word; the question set is in `MISC.PRE`). It is left as shipped: the player
answers from the manual. A wrong answer does not stop the race; the game
wrecks the car early in it instead. Scripted tests answer from the game's own
table (headless time is deterministic, so the question is too: page 3, line
13, word 4).

## 7. Driving

`--route "MS;go COL,ROW;..."` steers the car to track-tile waypoints by
holding the arrow keys, reading the car's position (16.16 tiles at DGROUP
8E76/8E7E) and heading (8E8E, 1/1024 turns); `STUNTS_TELEMETRY=1` prints them
every half second. The default track's opening straight has a narrow obstacle
in the middle at column 13; driving either lane passes it.

## 8. Finding the 3D engine

The routines the HD renderer hooks were found by counting calls: a trace
build (`-DBSTONE_TRACE=ON`) with `BSTONE_CALLS=66000-70000 BSTONE_COUNT=1`
counts every lifted function entered in four seconds of driving. Per-frame
routines are called 80 times, the projection about 15,000 times, and the
polygon fill once per polygon drawn. Reading those few functions' assembly in
the lifted C's comments gave the rest. [hd.md](hd.md) has the seam.
