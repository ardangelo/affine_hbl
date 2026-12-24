# Sump 07 · Night Shift

Open **Sump07.gba** in mGBA. The standalone browser version is **Sump07.html**.
This is a first-person encounter with two fixed firing posts. Both versions run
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

### Measurements on mGBA 0.10.5

| Route | Release intervals | FPS | Median prep | p95 prep | Peak prep |
|---|---:|---:|---:|---:|---:|
| Intake | 125 | 29.864 | 76,224 | 326,144 | 334,848 |
| Crossing | 67 | 29.864 | 275,328 | 310,848 | 313,600 |
| Turbines | 131 | 29.864 | 55,296 | 238,656 | 240,448 |
| Complete clear, including transitions | 325 | 29.864 | 108,032 | 306,496 | 334,848 |
| Two-guard movement sweep | 305 | 29.864 | 251,968 | 264,192 | 283,712 |
| Exposed until defeat | 256 | 29.864 | 108,800 | 112,128 | 114,432 |

All 886 release intervals spanned two refreshes. These measure changes of
the displayed page index with the HUD enabled. The timing build uses timer 2
at CPU/64 to measure cycles from input through simulation, rendering and HUD
composition. It stops before the VBlank wait and publication transfers. Those
costs are reflected in release pacing. HUD work including target projection
peaked at 11,456 cycles during the clear and 12,928 across all runs. The
two-refresh budget is 561,792 cycles. These are emulator results for the
scripted routes. Physical hardware remains untested.

The audited release multiboot image was 111,792 bytes. EWRAM used 139,504
of 262,144 bytes. The IWRAM peak was 24,920 bytes against the 28 KiB project
limit. There were no rejected hits, composition conflicts or dropped actors.

### HUD layout

[Hud.cpp](system/Hud.cpp) stores 8 × 8 glyphs and icons beyond the two OBJ tile
streams and uses bank zero. This profile has no joined wall strips. A compile
check enforces that condition. The HUD prepends ordinary sprites to the build
page, preserving the interleaved affine matrices and reusable wall suffix.
The engine uploads that page at publication. Project targets immediately
after rendering while the actor overlay is resident. The replay budgets all
64 HUD slots on one row as a conservative bound. The scene peaked at 576 OBJ
cycles per row and 29 entries, leaving room under the 1,210-cycle and 128-entry
limits even with that bound. The browser uses its own canvas overlay.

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
seven-round win and lateral sweeps. All 771 rendered frames had zero dropped
objects, rejected hits and composition conflicts. Blender reproduced the
spawn, aligned, gate and second-post frames exactly and restored the original
preview after moving Lookout back. The embedded Wasm matched six native
captures including cover and reload. Comparisons exclude the browser HUD.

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
