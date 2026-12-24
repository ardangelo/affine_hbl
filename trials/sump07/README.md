# Sump 07 · Night Shift

Open **Sump07.gba** in mGBA. The standalone browser version is **Sump07.html**.
The player is a third-person foreground sprite at two fixed firing posts. Both builds run
the same encounter logic and share the engine and indexed artwork.

## Play

| GBA | Browser | Action |
|---|---|---|
| Start | Enter or tap the game | Start, pause, resume or retry after a win or loss |
| Left / Right | Left / Right or A / D | Strafe. Aim locks within 1⅛ world units of a guard's lane. |
| A | Z or Space | Fire. Hold to repeat every 10 tics. |
| Down | Down or S | Duck. Allow 5 tics before impact. Release to stand. |
| B | X or R | Reload three rounds over 36 tics, including in cover. |
| Up | Up or W | Advance after clearing the first post. |
| Select | H | Hide or restore the HUD during play. |

Strafe left until the brackets turn cyan. Two hits clear the first guard.
Reload before pushing through the sluice. The two guards ahead fire at different
times. Duck as the red bar counts down. Cyan pips mark the opening after a shot.
Try to finish with seven shots and all three health points.

## Build and measure the GBA game

From the repo root, use the [engine prerequisites](../../README.md) including
devkitARM, libgba, gbafix and Python with Pillow. The indexed sheets are included.
Blender and PhotoCraft are only needed for art changes.

```sh
make -C trials/sump07 gba
make -C trials/sump07 mgba
```

The first command produces **build/sump07/Sump07.gba**. The second also builds
a separate timing ROM and runs both headlessly using the Lua-capable mGBA
in [project.json](../../.omp/skills/mgba-development/project.json). Each build
uses the root Makefile's architecture flags, overlays, startup code, source
list and link audit. Private build directories keep the trial's generated
headers, objects and symbols separate from Doorway. The GBA entry point uses
the engine's publication clock, World::Tick, Game::Render and Game::FlipAffineBuffer.
The game advances one tic every two display refreshes.

The [keypad replay](replay.lua) reads symbols from each linked ELF through
[measure.py](measure.py). It checks pause, HUD visibility, damage, defeat, retry,
lock, blocking, reloading, crossing, a full-health win and a second run with
both guards kept alive. Inspect `build/sump07/captures/` for native 240 × 160
screenshots and sample logs. `build/sump07/performance.json` records the
release ROM hash, display intervals, scene OBJ counters and cycle distributions.

Set `RECORD=1 make -C trials/sump07 mgba` to save one frame per publication
of the successful run under `captures/movie/`. Play at 16,777,216 / 561,792 fps.
The replay also verifies the headband position when aiming, recoiling, moving
right, blocking and reloading in cover. Select hides the HUD and keeps the player.

### Player art and visibility

[Runner.hpp](Runner.hpp) composes up to eight ordinary hardware sprites in
front of the world. The player is anchored to the camera. This preserves the
existing shooting lanes, hit tests and two-post camera path. The same pose
code drives the browser. Stage Designer keeps its unobstructed world preview.

[runner.txt](art/runner.txt) is the editable pixel art. Each block starts with
a part name and its OBJ dimensions. A dot is transparent. Short rows pad to
the right. [bake_player.py](bake_player.py) defines the palette symbols and
packs the parts into 184 tiles (5,888 bytes of OBJ VRAM) at build time.
Bank zero shares the first seven colors with the HUD. The player needs no
per-frame tile upload. The other art masters remain independent.

Raising the gun takes four tics and never postpones a valid shot. The four-tic
kick includes a muzzle flash and recovery. The support hand drops and reseats
a magazine over the existing 36-tic reload. The six-step duck lowers the head
and brings the pistol upright. Reloading can continue behind the rail.

The first framing obscured up to 150 guard and shadow pixels when strafing
right. The foreground now drops by up to 12 pixels as the camera moves right.
The host check sweeps 37 standing positions per post with live guards. It
compares the opaque player pixels against a render difference with and without
the guards. No player pixels covered any of the 37,494 Intake or 65,898
Turbines guard and shadow pixels sampled. This check covers standing lateral
movement. It does not measure how quickly people recognize a pose.

### Measurements on mGBA 0.10.5

The same input replay cleared the encounter with seven shots and full health
on both the original commit `cca6d59` and the third-person build. The separate
two-guard sweep kept both enemies alive. All 886 measured release intervals
spanned two refreshes (29.864 FPS) in each build. Peak OBJ costs below use
published OAM including HUD and player, with conservative full sprite widths.

| Complete clear | Original | Third person |
|---|---:|---:|
| Median frame preparation cycles | 108,032 | 109,760 |
| p95 preparation cycles | 306,496 | 308,160 |
| Peak preparation cycles | 334,848 | 336,576 |
| Peak OBJ cycles on one row | 576 | 616 |
| Peak active OAM entries | 46 | 51 |
| ROM bytes | 111,792 | 119,408 |
| EWRAM bytes | 139,504 | 147,128 |
| IWRAM peak bytes | 24,920 | 24,920 |

| Third-person route | Intervals | Median prep | p95 prep | Peak prep |
|---|---:|---:|---:|---:|
| Intake | 125 | 79,040 | 327,808 | 336,576 |
| Crossing | 67 | 277,056 | 312,640 | 315,392 |
| Turbines | 131 | 57,856 | 240,768 | 242,176 |
| Two-guard movement sweep | 305 | 253,824 | 266,112 | 285,440 |
| Exposed until defeat | 256 | 110,656 | 113,920 | 116,480 |

Release pacing measures changes of the displayed page index with the HUD
enabled. A separate timing build uses timer 2 at CPU/64 to measure preparation
from input through simulation, rendering, target projection, player and HUD
composition. The VBlank wait and publication transfers affect release pacing
but fall outside the preparation measurement. The two-refresh budget is
561,792 cycles. Physical hardware remains untested.

### HUD layout

[Hud.cpp](system/Hud.cpp) stores the 8 × 8 glyphs, icons and player beyond
the two OBJ tile streams. This profile has no joined wall strips. A compile
check enforces that condition. The HUD and player prepend their attributes
to the build page, preserving the interleaved affine matrices and reusable
wall suffix. The engine uploads that page at publication. Project targets
immediately after rendering while the actor overlay is resident. The replay
found no dropped guards, rejected hits or composition conflicts. Across all
measured routes the maximum was 616 of 1,210 OBJ cycles per row and 63 of
128 OAM entries. The browser uses its own canvas HUD.

## Edit and rebuild

Run these commands at the engine checkout root. The art kit includes
**Review.png** for comparison at 100% zoom, **Warden.png** for the model
close-up and **reference.png** for the unprocessed Blender sheet.

1. **Adjust the art.** Open the documents in `masters/` in PhotoCraft. In
   `Warden-ink.pcraft` keep the two rows of eight views registered. The raised
   gun and loose magazine distinguish Reload from Watch. Keep the bright
   cyan visor and orange shoulders on both rows. `Substation.pcraft` holds
   the architecture and `Barrier.pcraft` the concrete cover.
2. **Export.** Run `make -f trials/sump07/Makefile export`. PhotoCraft resizes
   the documents. `art.py` encodes separate 16-entry palettes with transparent
   zero, cuts the gate aperture and writes `art/crew.png` and `art/station.png`.
   The two JSON files beside them describe the actors and surfaces.
3. **Compose.** Run `make stage-designer STAGE_MAP=trials/sump07/shift.json`.
   Inspect the five camera probes and the spawn with the engine preview.
   Move Lookout sideways and compare the silhouette against the gate. Restore
   it for the supplied replay. The encounter depends on the three actors in
   order and the post coordinates in `encounter.cpp`. Layout changes can
   require corresponding changes to the driver and recorded inputs.
4. **Play and inspect.** Run the following commands in order. Outputs live
   in `build/sump07/`. The trial compiles its own generated headers in
   `profile/` using Stage Designer's source staging and the production generator.

```sh
make -f trials/sump07/Makefile play
make -f trials/sump07/Makefile verify sheet
```

Use Python 3 with Pillow, GNU Make, g++, Emscripten for `play`, Blender for
`review`, Node for the embedded Wasm replay and PhotoCraft CLI plus
`rsvg-convert` for the sheet. Run `make -f trials/sump07/Makefile check` for
just the native test. Set the PHOTOCRAFT environment variable to the CLI path
if it isn't on PATH or installed through Flatpak.

### Change the model or the texture linework

Edit `masters/Warden.blend` in **Workshop / Watch** or **Workshop / Reload**.
Both scenes share the suit geometry and have separate arm poses. These are
static poses. The **Turntable sheet** scene instances the collections every
45 degrees. Run `make -f trials/sump07/Makefile reference` to render the
2048 × 512 transparent sheet. The separate `model` target reconstructs the
original model from Python under the build directory.

To start a fresh paint pass, run `make -f trials/sump07/Makefile art`. This
renders the saved Blender file, rasterizes `station.svg` and `cover.svg`,
and builds new PhotoCraft documents in the build directory. The character
uses median and Poster Edges with brightness and posterization adjustments.
The station uses sharpening, vibrance, contrast and posterization. This target
replaces the indexed PNGs. Review the new documents before copying approved
masters into `masters/`. Existing paint edits stay in the saved masters.
Run `export` to return to those masters.

Blender 5.2.4 used fallback color management here because the installed OCIO
library supported config 2.4 and the bundled config required 2.5. The saved
model reproduced the reference pixels locally. PhotoCraft 0.22.0 completed
the initial recipes, then refused the median filter under low available memory
on a later rebuild. Re-exporting the saved documents still reproduced both
indexed sheets byte for byte.

## What the trial showed

The first barricade used large sprites and dropped five of nine objects at
spawn. Building the rails as raised floor geometry freed the sprite budget.
The final native replay covered misses, defeat, restart, blocked shots, a
seven-round win and lateral sweeps. All 972 checked frames had zero dropped
objects, rejected hits and composition conflicts. Blender reproduced the
spawn, aligned, gate and second-post frames exactly and restored the original
preview after moving Lookout back. The embedded Wasm matched six native
captures both with and without the player, including cover and guard reload. Comparisons exclude the browser HUD.

The test renders the same view with and without one actor, including its
shadow. The last column counts pixels with an absolute luma change of at
least 32 on a 0–255 scale.

| View | Pixels changed | Higher contrast pixels |
|---|---:|---:|
| Near guard at spawn | 836 | 513 |
| Far guard through gate | 91 | 45 |
| Aligned | 835 | 470 |
| Reload | 873 | 467 |
| Second post | 1,100 | 572 |

The far figure works as advance warning. Avoid asking players to read a
reload through the gate. Even nearby, test whether someone can distinguish
the poses with the HUD hidden before relying on the arm movement alone.
Pixel counts measure contrast and footprint. They cannot establish player
recognition or reaction time.
