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
(main, from pcrecomp#209), whose 16-bit decoder and lifter do the work, no IDA. The
runtime comes from the
[Wing Commander recomp](https://github.com/sp00nznet/wingcommander-recomp).

![Driving the default track, recompiled](docs/screenshots/driving.png)

## Getting Started

You need **your own copy** of Stunts 1.1 for DOS (the files `LOAD.EXE`,
`EGA.CMN`, `MCGA.COD`, `MCGA.DIF`, `MCGA.HDR`, `AD15.DRV` and the data
files). Nothing from the game is in this repository or downloaded for you;
everything is built on your machine from your copy.

### The installer

1. Download `Stunts-Recomp-Installer-windows-x64.exe` from the
   [latest release](https://github.com/sp00nznet/stunts-recomp/releases). It isn't
   signed: if Windows SmartScreen asks, click **More info**, **Run anyway**.
2. Choose the folder holding your copy (`LOAD.EXE` and the rest), then
   **Build**. It downloads this repository and pcrecomp, installs Python, CMake,
   Git and the Visual Studio Build Tools if they are missing, and runs the
   setup script below with a progress bar.
3. Click **Play**.

It is [recomp-launcher](https://github.com/sp00nznet/recomp-launcher) with
this repository's `launcher/launcher.json`; nothing of the game is in it.

### The setup script

1. Download this repository (the green **Code** button, then **Download ZIP**)
   and unzip it somewhere with 1 GB free.
2. Windows: double-click **`Setup.cmd`**. (`setup.sh` only says there is no
   Linux or macOS build yet.)
3. Play with the **`Stunts`** shortcut in that folder.

The script checks for Python 3, CMake, git and the Visual Studio 2022 C++
compiler and asks before installing any of them (`-Yes` answers yes to every
install), fetches the pcrecomp toolkit (`main`) beside this folder, asks where
your copy is (`Setup.cmd -GameDir D:\STUNTS` skips the question), copies it
into `game\`, lifts, builds and runs the self-test. A rerun skips finished
steps; if it stops, it says why, and the details are in `setup.log`.

### By hand

Prerequisites: Windows 10/11, Python 3.10+ with Pillow (tests only), CMake
3.20+, Git, Visual Studio 2022 (or its Build Tools) with *Desktop development
with C++*.

```
git clone https://github.com/sp00nznet/pcrecomp ..\pcrecomp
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
`--classic` the original 320x200 picture, `--hires N` the 3D view at N x
320x200, `--widescreen 16:9` a wider 3D view, `-- /spc` for the PC speaker
driver instead of AdLib. F10 cycles widescreen, HD and the original; F11 the
display mode; F12 saves a screenshot. Close the window to quit.

## What the remaster adds

**The 3D world at your window's resolution.** Stunts draws its car, track,
scenery and clouds as flat polygons at 320x200. In a window, every one of
those polygons is drawn again, sharp, at the window's size. They come from
the game's own 3D engine, in its painter order and its colours, with the
screen positions taken from the projection *before* the game rounds them to
whole pixels. The sky, the hills, the dashboard and every menu stay the
game's own pixel art, scaled. Physics and gameplay are untouched: the game
still renders its 320x200 frame, and `--classic` (or F10) shows exactly that.
How it works: [docs/hd.md](docs/hd.md).

The same frame, original (scaled) on the left and HD on the right, from
headless runs (`--hires 4`, and `--hires 6` for the close-ups):

![The opening straight: original left, HD right](docs/screenshots/race-sbs.png)

![The windmill and the start ramp, close up](docs/screenshots/hd-closeup.png)

![The attract replay's TV camera: original left, HD right](docs/screenshots/replay-sbs.png)

![The car on the rooftop, close up](docs/screenshots/replay-closeup.png)

The game's stippled surfaces (the bridge deck, the windmill's sails) keep
their 8x2 dither at the game's pixel size. Thin shapes look as thin as the
geometry says: the game's fill always adds a pixel to every span, so its
windmill sails and wheels are fatter than in HD.

Composing a 1920x1200 frame takes 3.9 ms (5.6 ms at 16:9) on one core of the
test VM, and a frame is only composed when the game has drawn a new one, so
HD runs at the game's own frame rate. Checked against the game's own frames
over the opening straights and a minute of the attract replay
([docs/hd.md](docs/hd.md#checking-it)), no polygon is missing or out of
order.

**Widescreen, opt-in.** `--widescreen 16:9` widens the camera's field of view
(Hor+) before the game decides what to draw, so the track carries on past
the old edges while the dashboard stays in the middle. The horizon hills are a
320-pixel bitmap, so beyond the old edges they flatten into the plain horizon.

![Widescreen 16:9](docs/screenshots/race-wide.png)

**A Nintendo 3DS port?** Plausible, but on the New 3DS only. A headless race
runs about 3.7 times faster than real time on one core of a modern x86 VM,
so the lifted game needs roughly a quarter of such a core. The original 3DS
(268 MHz ARM11) is several times short of that; the New 3DS (804 MHz) is
about at the line, without HD. HD wouldn't matter there anyway: the top
screen is 400x240, which is barely more than 320x200 (S = 1), so the 3DS
would draw the classic picture.

## Status

**v0.1.0, early alpha: it drives, in HD.** The intro, the main menu, car and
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
