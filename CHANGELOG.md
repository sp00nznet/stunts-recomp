# Changelog

## [Unreleased]

### Fixed
- AdLib music dropped notes: a note the driver ended and began again in one timer
  interrupt reached the emulated chip as one held note, which died away. In the intro,
  the menus and a race, 690 of 1,628 notes were lost; now none are.

## [0.1.0] - 2026-12-04

### Added

- Stunts 1.1 (DOS) lifted on pcrecomp's 16-bit path with its AdLib driver: the intro, the
  menus, car and track selection, the track editor and a race on the default track, AdLib
  music and effects through ymfm's OPL2, live keyboard input (`tools/livetest.py`).
- `Setup.cmd` / `tools/setup.ps1`: checks and installs the tools (Python, CMake, Git, pcrecomp,
  the Visual Studio 2022 C++ compiler), copies your Stunts into `game\`, lifts, builds, runs
  the self-test and leaves a `Stunts` shortcut. `setup.sh` (Windows only for now),
  `launcher/launcher.json` and the installer workflow (an installer on every push to `main`,
  a release file on a `v*` tag).
- **HD 3D** ([docs/hd.md](docs/hd.md)). The game's own polygons, lines,
  spheres and stipples are captured from its 3D engine in painter order and
  redrawn at the window's resolution (`--hires N`, 1-8; by default enough to
  fill the window). Screen positions come from the projection before it is
  rounded. The sky, the hills, the dashboard, the HUD and the menus stay the
  game's 320x200 pixels, scaled. F10 switches HD on and off.
- **Widescreen (Hor+), opt-in:** `--widescreen 16:9` (or `21:9`) widens the
  camera's clip rectangle before the game culls, so the 3D view extends to the
  sides while the dashboard stays centred.
- `--classic`: the original 320x200 picture only (as headless runs default to).
- `STUNTS_HD_CHECK`, `STUNTS_HD_BENCH`, `STUNTS_HD_DEBUG`: the HD check
  against the game's own frame, a compose benchmark, and capture logging.
- `BSTONE_COUNT=1` (trace builds): count each lifted function's calls in the
  `BSTONE_CALLS` window, which is how the 3D engine's routines were found.

### Removed

- `src/hires.c` and its hooks in `tools/lift.py`, `src/vga.c` and
  `src/host.c`. It was the Blake Stone raycaster's hi-res renderer (wall
  columns, doors, pushwalls), carried over with the runtime. Its finder never
  matched Stunts' code, and its compositor needed unchained VGA, which Stunts'
  MCGA mode never uses. It drew nothing, and F10 only resized the window.

### Fixed

- The window is titled "Stunts" (it said "Wing Commander").
