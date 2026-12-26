# Sump 07 · Night Shift

Open **build/sump07/Sump07.gba** in mGBA or **build/sump07/Sump07.html**
in a browser. The page contains the Wasm and artwork and works offline.
This trial has its own controls. See [Last Copy](../../README.md#controls) for the product controls.

## Play

| GBA | Browser | Action |
|---|---|---|
| Start | Enter or tap the view | Start, pause, resume or retry |
| D-pad | Arrows or WASD | Move, strafe, backpedal or move diagonally |
| Hold L | Shift | Sprint with a movement direction |
| Hold R | C | Rise, zoom over the shoulder and move at half walking speed |
| R + A | C + Z or C + Space | Fire while aiming. Hold to repeat every 10 tics |
| A | Z or Space | Vault a nearby rail in either direction |
| B | X or R | Reload three rounds over 36 tics |
| Select during play | H | Hide or restore the HUD |
| Select at Ready or while paused | Click Steady or Handheld | Toggle handheld camera motion |

The [handheld camera study](handheld.md) covers the PC disassembly, trial controls,
measured costs and Blender workflow. Steady is the default. Run
`make -C trials/sump07 study` for matched camera tracks and the comparison movie.
With the local KL2 install, `make -C trials/sump07 curves` builds the
[recovered camera library and pitch comparison](curves.md) in Blender.
See the [shoulder and distance tests](rigs.md) for the shared mixer, alternate mounts and mGBA limits.
The [pan, bank and gate study](optics.md) compares the previous build, gate
clearance, lateral pan and the selected sprint settings in Blender and mGBA.
See [translation tuning](translation.md) for the four-way forward experiment
and [pitch tuning](curves.md#pitch-tuning) for the before and after Blender scenes,
mGBA captures and measured changes in walk and sprint.

Start in cover. Strafe left, hold aim and fire when the brackets turn cyan.
Two hits clear Lookout. Release aim to duck automatically at the rail.
Allow a few tics to get low before the red timer expires. If you hold fire
as you release aim, lift your finger and press again to vault.

Reload and vault, then sprint through the center of the sluice. The next
two guards start firing during the crossing. Get to the second rail before
the first shot. The right guard takes two hits, the left takes three. You
can move while reloading. Try for seven shots with all three health points.

## How the player works

The [engine controller](../../docs/gameplay.md#grounded-player) owns Runner,
the fourth map actor. The [trial adapter](player.cpp) maps buttons, restricts
the arena and binds named poses. The character faces downrange. Backpedaling
reverses the gait. Movement uses a half-unit footprint radius, quarter-unit
step limit and 4.25 units of standing clearance. Axis sweeps use substeps of
at most an eighth of a unit.

The two raised treads in [shift.json](shift.json) allow automatic cover
from the near side and vaulting from either side. The [engine](../../docs/collision.md)
checks the landing and the swept volume of the 20-tic arc. Only encounter
triggers depend on the named rails and sluice in [station.hpp](station.hpp).
The fixed forward view stops movement 3.25 units short of a live guard
and keeps the passage narrow for three units beyond the gate so the
trailing camera can see the player.

The [shared camera](../../docs/camera.md) follows the feet with bounded lag and absorbs most of the
vault height. Holding aim blends the lens and boom over eight tics.

| View | Behind | Right | Eye above floor | Pitch | Vertical FOV |
|---|---:|---:|---:|---:|---:|
| Follow | 6 | 2.375 | 4.5 | −15° | 60° |
| Aim | 3.25 | 1.5625 | 4.65625 | −8° | 52° |

Past the sluice, the follow distance eases down to five units in both modes.
The shoulder slides inward near the jamb and catches up after crossing.
Near the rear wall the camera shortens its boom, rises and widens the
lens. At rest it settles on exact coordinates for geometry reuse.
[Combat](encounter.cpp) uses player and weapon coordinates, a widening
aim cone and a small lock tolerance. Both incoming and outgoing paths
test the rails and gate. A new shot waits for the muzzle to clear cover.
The HUD projects the selected chest position after rendering.

## Player art and sprite budgets

Run `make -C trials/sump07 player` to rebuild the 17 poses in
[crew.png](art/crew.png) from the [Blender master script](player_model.py).
The [baker](bake_player.py) maps them to the guards' indexed palette with
transparent zero. The first two rows remain the Warden views. The next
rows contain movement, cover, vault and weapon poses. The final three
poses use a more detailed 2.5-unit crop, lifted two units from the same
foot pivot. Enter and exit distances differ to prevent flicker. Both
representations use normal scene lighting, occlusion and contact shadows.

The OBJ allocation uses 570 baked tiles, 384 streaming tiles and 68 HUD
tiles. Two tiles remain. The renderer budgets the player and locked target
first, restores depth order and draws optional shadows last. During Intake,
the two sleeping guards are previewed only inside the gate approach.
The [hardware HUD](system/Hud.cpp) reserves 64 entries and at most 16
eight-pixel objects per row. It prepends attributes without disturbing
affine matrices or the reusable wall suffix. Hiding the HUD leaves Runner
in the world on both platforms.

## Build and verify

Use the [engine prerequisites](../../README.md). The trial stages private
generated assets under `build/sump07/profile` and shares the engine's
source list, GBA startup, frame clock, publication path and link audit.
The committed sheet is enough to build the game.

```sh
make -C trials/sump07 check
make -C trials/sump07 play
make -C trials/sump07 verify
make -C trials/sump07 mgba
```

The [native test](check.cpp) sweeps 29,754 camera positions and zoom
combinations, measures visible player pixels during 160 moving views at
both jambs, then checks input, recovery, blocked shots, vaults, portal
crossings, defeat and a full-health clear. The [Wasm replay](replay.mjs)
compares 12 complete world frames byte for byte against native output.
The separate Stage Designer checks use the map's static cameras.

[measure.py](measure.py) reads symbols from release and timing ELFs
and runs [keypad routes](replay.lua) with the configured mGBA 0.10.5.
See `build/sump07/performance.json` and `build/sump07/captures/`.
Set `RECORD=1` to capture every publication of the clear and movement
routes. Play the numbered frames at 16,777,216 / 561,792 fps.

| Measured on the clear route | Trial controller (5dab0cd) | Shared controller |
|---|---:|---:|
| Median preparation cycles | 299,136 | 287,168 |
| p95 preparation cycles | 430,912 | 429,056 |
| Peak preparation cycles | 501,504 | 487,104 |
| Peak published OBJ cycles per row | 1,082 | 1,082 |
| Peak published OAM entries | 66 | 66 |
| ROM bytes | 117,312 | 124,176 |
| EWRAM bytes | 145,272 | 152,128 |
| Peak IWRAM bytes | 25,256 | 25,256 |

Across all eight routes the release build maintained two refreshes per
publication for 1,095 measured intervals. Peak preparation in the
instrumented build was 539,200 of 561,792 cycles. Timing excludes the
VBlank wait and publication transfers. Physical hardware has not been tested.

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
   it for the supplied replay. The encounter depends on Lookout, Mechanic, Chief and
   Runner in that order and the named triggers in `station.hpp`. Layout changes can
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
