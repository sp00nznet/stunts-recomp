# Stunts — Static Recompilation

Static recompilation of **Stunts** (Distinctive Software / Broderbund, 1990;
in Europe *4D Sports Driving*), the DOS version 1.1, from its shipping code to
C, built as a native Windows program. Stunts ships no plain executable:
`LOAD.EXE` assembles the game at run time from `EGA.CMN` (the code every
video mode shares) and a per-mode `*.COD`, both in the game's own
compression, patched for the mode by a `*.DIF` and EXEPACKed. `tools/lift.py`
does the same assembly offline, lifts the resulting Microsoft C 5.1 program to
C (about 780 functions), and lifts the AdLib driver `AD15.DRV`, which the game
reads into its heap and calls through a jump table. `src/` is a small model of
a 1990 PC (DOS, MCGA/VGA, the timer, the keyboard, an OPL2) for it to run on.
No DOSBox, no emulator.

Built on the [pcrecomp](https://github.com/sp00nznet/pcrecomp) toolchain
(branch `stunts`), whose 16-bit decoder and lifter do the work, no IDA. The
runtime comes from the
[Wing Commander recomp](https://github.com/sp00nznet/wingcommander-recomp).

![Driving the default track, recompiled](docs/screenshots/driving.png)

## Getting Started

You need **your own copy** of Stunts 1.1 for DOS (the files `LOAD.EXE`,
`EGA.CMN`, `MCGA.COD`, `MCGA.DIF`, `MCGA.HDR`, `AD15.DRV` and the data
files). Nothing from the game is in this repository or downloaded for you;
everything is built on your machine from your copy.

Prerequisites: Windows 10/11, Python 3.10+ with Pillow (tests only), CMake
3.20+, Git, Visual Studio 2022 (or its Build Tools) with *Desktop development
with C++*.

```
git clone https://github.com/sp00nznet/pcrecomp ..\pcrecomp
cd ..\pcrecomp && git checkout stunts && cd ..\stunts-recomp
rem copy (or unzip) your game files into game\
py tools\lift.py
cmake -B build -A Win32 -DPCRECOMP_HOME=..\pcrecomp
cmake --build build --config Release --target stunts -- -m
build\Release\stunts.exe
```

The lift takes a minute; the build about ten (the lifted C is large). Lifted
code goes to `work\` and is never committed.

**Playing.** Arrow keys drive (Up accelerates, Down brakes, Left/Right
steer), Enter picks a menu item. AdLib music and effects play through an
emulated OPL2. Before the first race the game asks for a word from the
manual (page, line and word); type it from your own *Stunts* manual. That is
the original copy protection, left exactly as it was: a wrong answer still
lets you drive, but the game then wrecks your car early in the race.

Options (the full list is at the top of [`src/main.c`](src/main.c)):
`--scale N` window size, `--fullscreen` (Alt+Enter toggles), `--mute`,
`-- /spc` for the PC speaker driver instead of AdLib. Close the window to quit.

## Status

**v0.1.0, early alpha: it drives.** The intro, the main menu, car and
opponent selection, the track menu and the track editor all work, and a race
on the default track runs with the original 3D renderer and physics, under
the keyboard, in the window.

| Area | State |
|---|---|
| Version | Stunts 1.1 (Broderbund), MCGA build: `EGA.CMN` + `MCGA.COD` + `MCGA.DIF` |
| Lift (`tools/lift.py`) | 900 functions (with the AdLib driver), 0 unresolved; pcrecomp's own decoder |
| Intro, title, menus | Working: Broderbund logo, title, the DSI attract replay, all four menus |
| Driving | Working: start line, the opening straights, jumps, crashes and the results screen |
| A full scripted lap | Not yet: `--route` steers the car between waypoints, but the waypoint list for the whole default track is still to be written |
| Track editor | Opens on the default track; editing not yet exercised |
| Sound | AdLib (OPL2 via ymfm, BSD-3-Clause) |
| Live input | Checked: `tools/livetest.py` drives the real window with posted key messages on a private desktop |

[docs/lifting.md](docs/lifting.md) is the log of each wall and its fix.

### Checking it

```
set MSYS_NO_PATHCONV=1
build\Release\stunts.exe --headless --mute --seconds 92 --keys "13000:ENTER,45000:ENTER+200,50000:P,..." --route "62000;go 10.5,7.75;go 16.5,7.75"
py -3 tools\livetest.py
```

Headless runs are deterministic (no window, no sound device; `--shot-at`
writes frames from the game's framebuffer). `--route` steers the car to
track-tile waypoints with the arrow keys; `STUNTS_TELEMETRY=1` prints its
position. `tools/livetest.py` runs the normal window on a private desktop and
posts real key messages to it: the menus answer, the copy question takes the
typed letters, and the car moves under a held Up arrow.

## Screenshots

All from the recompiled game's own framebuffer.

| | |
|---|---|
| ![Title](docs/screenshots/title.png) | ![Main menu](docs/screenshots/main-menu.png) |
| ![Track selection](docs/screenshots/track-select.png) | ![Track editor](docs/screenshots/track-editor.png) |

## Credits and references

- File formats: the [Stunts Wiki](https://wiki.stunts.hu/) (compression,
  `.TRK`), credited where used. The `.DIF` patch format was read off
  `LOAD.EXE` itself.
- The [Restunts](https://wiki.stunts.hu/wiki/Restunts) project reverse
  engineers Stunts to C; no code or notes from it were used here.
- [ymfm](https://github.com/aaronsgiles/ymfm) by Aaron Giles (BSD-3-Clause)
  for the OPL2.

## License

MIT for the code in this repository ([LICENSE](LICENSE)); ymfm is
BSD-3-Clause. Stunts itself is not included and remains its owners'.
