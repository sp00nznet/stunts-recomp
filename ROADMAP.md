# Roadmap

## Done

- **v0.1.0:** the lift, the DOS machine, the intro, the menus, the track
  editor, a race on the default track, AdLib, live input.
- **HD 3D** ([docs/hd.md](docs/hd.md)): the game's own polygons, in its own
  order and colours, redrawn at the window's resolution from unrounded
  projections. `--classic` keeps the original picture.
- **Widescreen (Hor+), opt-in:** `--widescreen 16:9` widens the 3D view; the
  dashboard stays centred.

## Next

- **A scripted lap of every track:** `--route` waypoints for the whole default
  track, and then the others, so the HD check (`STUNTS_HD_CHECK`) covers
  every piece of scenery and every camera. Today it covers the opening
  straights in the car and the attract replay's TV cameras.
- **Widescreen's backdrop:** the horizon hills are a bitmap the game draws
  only 320 columns wide. Beyond them the side strips repeat the edge column, so
  the hills flatten out there. A panorama built up from the columns the game
  does draw, by heading, would fill them properly.
- **Edge smoothing:** supersample (draw at 2S, average down) for anti-aliased
  polygon edges; the cost is about 4x the fill.
- **The attract replay stops advancing at about 165 s in headless runs** (in the lift;
  the build before HD does it too).
- **The pad and a hands-on drive** in the HD window on real hardware.
- **Linux and macOS:** the SDL host builds the same HD path; not run yet.

## Ports

- **Nintendo 3DS:** plausible. See the README's note.
