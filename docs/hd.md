# HD 3D: Stunts' polygons at the window's resolution

Stunts draws its 3D world (the car, track pieces, scenery and clouds) as flat
filled polygons at 320x200. In HD, `src/hd3d.c` draws the same polygons
again, sharp, at the output resolution. It takes them from the game in the
game's own painter order and colours, with screen positions that were never
rounded. The sky, the horizon hills, the dashboard, the HUD and the menus stay
the game's own 320x200 pixels, scaled.

The game itself runs unchanged: physics, the 3D engine and its 320x200 picture
are all still the lifted 1990 code. `--classic` (or F10) shows only that
picture, and headless runs default to it, so `--shot-at` frames there are
byte-identical to the build before HD.

## The seam

The 3D engine works in four steps. `tools/lift.py` wraps a hook around each
one (`HD3D` and `HD3D_DRAW`; the addresses are for the MCGA build of Stunts
1.1, and each is checked by what it does, so another build lifts with HD off).

| Step | Routine | What the hook takes |
|---|---|---|
| Transform an object | `14D6:013E` (linear `14E9E`) | a new vertex set starts |
| Project a vertex | `1EA2:39B9` (`223D9`) | the view-space `(x, y, z)` and the game's result |
| Add a primitive to the depth-sorted list | `14D6:10C4` (`15E24`) | its points, matched to their exact projections |
| Walk the list back to front and draw it | `14D6:1296` (`15FF6`) | the list, the view's buffer before and after |

**Projection.** `vector_to_point` computes `cx + x*fx/z` and `cy - y*fy/z`
with a 32/16-bit `div` (DGROUP `4C46`/`4C48` for the centre, `4C4A`/`4C4C`
for the scale) and keeps only the truncated quotient. The precision is there
for the taking: the hook reads the same inputs and keeps the quotient as a
float. That is the "before rounding" point: nothing upstream of it is
rounded in screen space.

**The list.** Each entry (far pointers at `5A88`, linked by `next[]` at
`5766` from the head 400, count at `8B76`) holds a depth word, a material,
a point count, a primitive type and the rounded points. When a primitive
joins the list, its points have just been written. Each one is looked up among
the exact projections of the current object (rounded value -> exact value), so
every polygon point in the list has an exact twin.

**Drawing.** The walker hands each primitive to one of the drawing routines
in the hand-written segment. Every one is hooked (`HD3D_DRAW`), so whatever
the walker draws, including what the wheel routine builds out of polygons,
becomes one hi-res primitive, in order:

| Routine | What |
|---|---|
| `1EA2:2D92`, `2DA1`, `2DCE` | solid polygon (points in DGROUP, or on the stack) |
| `1EA2:3E66` | stippled polygon: an 8x2 bit pattern, clear bits see through |
| `1EA2:09BA` | stippled polygon in two colours |
| `1EA2:13BE` | line |
| `1EA2:4652` | sphere (an ellipse 13/16 as tall as wide, for the 1.2:1 pixels) |
| `1EA2:7106` | pixel |

A call made from inside another (a degenerate polygon drawn as a line, a tiny
sphere as a pixel) is part of the outer one and is not taken twice. Polygons
take their exact points from the list entry they were copied from; the rest
use the rounded points, at the middle of their pixel.

The clip rectangle and the buffer the 3D view goes into come from the drawing
code's own variables (`1EA2:5F22` target segment, `5F2A` row table,
`5F30`-`5F3C` the rectangle).

## Composing a frame

The walker draws into an off-screen buffer that the game later copies to the
screen, around the dashboard. At the walker's start the hook copies the view
out of that buffer (sky, horizon and ground, already drawn), and at its end
again (the game's whole 3D view).

When the host shows a frame (`hd_compose`):

1. The newest captured view that the screen agrees with is chosen (more than
   half of its pixels match); the game finishes a frame before it shows it,
   so this is the one on screen or the one before.
2. The backdrop is scaled up, and the primitives are filled over it at S x,
   back to front, sampled at pixel centres (even-odd, so any simple polygon
   works). Stipples keep their 8x2 pattern at the game's pixel size, so a
   stippled surface looks as it did.
3. Every screen pixel that still shows the view as the walker left it takes
   the hi-res render; every other one (the dashboard, the HUD, the mirror, a
   menu over the view) keeps the game's pixel, scaled.

S is `--hires N` (1-8), or in a window enough to cover the window's picture
height (1080 lines: S = 6, 1920x1200 before fitting).

## Checking it

`STUNTS_HD_CHECK=1` redraws every captured frame at 1x with the game's own
rounded points and compares it with what the game drew. Edges can differ by a
fill-rule pixel; a pixel inside a surface (all eight neighbours the same
colour in the game's picture) must match, or a primitive is missing or out of
order. `STUNTS_HD_BENCH=1` composes at 70 Hz in a headless run, as a window
does, and the exit report gives the time per frame. `STUNTS_HD_DEBUG=1`
prints the view's target, clip and primitive counts every 50 frames.

What it found (headless, deterministic, on the test VM):

| Run | Frames checked | 3x3 blocks that differ |
|---|---|---|
| The opening straights in the car (`--route`, 60-75 s) | 2,373 | 1 frame, 5 px (the windmill's sails) |
| The attract replay's TV cameras (100-163 s) | 15,825 | worst frame 10 px (around the car's wheels) |
| The night-time DSI intro | | up to 27 px: ground polygons seen almost edge-on |

Every difference left is the fill rule on a hairline or a tiny shape. The
game's spans include both ends and step their edges from the top of each row,
so on a near-horizontal edge the two rules can part by several pixels. No
surface is missing and none is drawn out of order. In HD, polygon points are
exact (`polygon points exact` in the exit report): 100% of them in the race.

The compose (`STUNTS_HD_BENCH`, 795 frames composed at 70 Hz):

| Output | Per frame |
|---|---|
| 1920x1200 (S = 6), 4:3 | 3.9 ms |
| 2556x1200 (S = 6), 16:9 | 5.6 ms |

A frame is only composed again when the game has drawn a new one (or the
palette changed), so a window costs one compose per game frame.

A full scripted lap of the default track is still to be written (ROADMAP);
the attract replay covers the car from outside, the bridge, the buildings and
the TV cameras. In headless runs the replay stops advancing at about 165 s.
That is in the lift, not in HD: the build before HD stops at the same point.

## Widescreen

`--widescreen 16:9` (or `21:9`) is opt-in. The camera routine (`14D6:00A6`,
linear `14E06`) copies the view's clip rectangle into DGROUP `5740`-`5746`,
and the object routine culls each primitive by its points' outcodes against
that rectangle (`14D6:1182`). The `cam` hook widens the rectangle by the extra
columns each side, but only for a full-width view (the race; the 3D windows
in the menus keep theirs), right after the camera sets it. Everything past the
old edges then survives culling and lands in the list, already projected with
the same centre and scale: that is Hor+. The game's own drawing clips to its
buffer separately (`1EA2:5F3A`), so its 320x200 frame is unchanged, and only
the hi-res render shows the extra columns. The dashboard and the HUD stay in
the middle, and the strips beside them are black.

What limits it:

- **The track tiles** are picked by heading. The heading's octant indexes a
  table at DGROUP `0914`, and clouds are only drawn within about 47 degrees of
  it. At 16:9 the road, the terrain and the scenery reached the edges in every
  checked frame. At 21:9 and on sharp turns, expect pieces to appear late at
  the far edges.
- **The backdrop:** the hills are a 320-column bitmap. Past it, each row
  repeats its edge pixel, so the sky and the ground carry on but the hills
  flatten out.
- **Gameplay:** more primitives pass culling, so a widescreen frame costs the
  game a little more work, and headless timing differs slightly from 4:3
  (over 75 s: 4898 captured frames against 4900). The physics are untouched.
