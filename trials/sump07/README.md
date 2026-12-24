# Sump 07 · Night Shift

Open **Sump07.gba** in mGBA. The standalone browser version is **Sump07.html**.
Vault the first rail and steer to a second firing post. Both builds run
the same encounter logic and share the engine and indexed artwork.

## Play

| GBA | Browser | Action |
|---|---|---|
| Start | Enter or tap the game | Start, pause, resume or retry after a win or loss |
| Left / Right | Left / Right or A / D | Strafe. Aim locks within 1⅛ world units of a guard's lane. |
| A | Z or Space | Fire. Hold to repeat every 10 tics. |
| Down | Down or S | Duck. Allow 5 tics before impact. Release to stand. |
| B | X or R | Reload three rounds over 36 tics, including in cover. |
| Up | Up or W | Vault after clearing the first post. Hold to walk. |
| R shoulder | Shift | Vault and sprint. Hold this button alone to run. |
| Select | H | Hide or restore the HUD during play. |

Strafe left until the brackets turn cyan. Two hits clear the first guard.
Reload before pushing through the sluice. Holding either movement button
starts the vault once reloading finishes. The vault recenters you and takes
20 tics (0.67 seconds) even if you release the button. After landing, switch
pace or release both buttons to stop. Steer with Left and Right to line up a
shot before reaching the next rail. Hold Down on arrival to duck.

This trial has one crossing. The guards wait until you arrive, and you cannot
fire or reload in transit. The two guards ahead fire at different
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
of the successful run under `captures/movie/`, plus separate `walk` and
`sprint` sequences. Play at 16,777,216 / 561,792 fps. A separate replay tests
stopping, steering, changing pace and taking cover at the destination.
The replay also verifies the headband position when aiming, recoiling, moving
right, blocking and reloading in cover. Select hides the HUD and keeps the player.

### Player art and visibility

[Runner.hpp](Runner.hpp) composes the shoulder view from hardware sprites.
[Travel.hpp](Travel.hpp) switches to a full body during the crossing. The
hand plant, tucked knees and landing follow the vault timer. The walk keeps
one foot grounded. The run leans forward and lifts both boots. Changing pace
keeps the stride phase. [encounter.cpp](encounter.cpp) advances the camera
one step per walking tic or two when running, clamping to the rail. Both
builds use the same poses. Stage Designer shows the unobstructed world.

[runner.txt](art/runner.txt) is the editable pixel art. Each block starts with
a part name and its OBJ dimensions. A dot is transparent. Short rows pad to
the right. [bake_player.py](bake_player.py) defines the palette symbols and
packs the parts into 272 tiles (8,704 bytes of OBJ VRAM) at build time.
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
Turbines guard and shadow pixels sampled. An early right approach hid up to 18 pixels. The
runner now settles lower near the second rail. Both outer walking approaches
passed the same check at all 48 samples per side. These checks measure
occlusion. Recognition speed still needs playtesting.

### Measurements on mGBA 0.10.5

The mixed route cleared the encounter in seven shots at full health. The
release ROM kept two refreshes per frame (29.864 FPS) over 1,057 intervals
across the clear, defeat, two-guard sweep and three traversal tests. Each
crossing below includes the vault. Times use simulation tics.

| Crossing | Tics | Seconds | Median prep cycles | p95 | Peak |
|---|---:|---:|---:|---:|---:|
| Automatic at `7f07807` | 68 | 2.28 | 277,056 | 312,640 | 315,392 |
| Walk | 68 | 2.28 | 281,728 | 316,928 | 320,320 |
| Walk then sprint | 54 | 1.81 | 284,032 | 317,568 | 320,320 |
| Sprint | 44 | 1.47 | 280,192 | 314,496 | 320,064 |
| Stop, steer and arrive in cover | 76 | 2.54 | 270,144 | 300,800 | 320,768 |

| Full clear | Shoulder view at `7f07807` | With movement |
|---|---:|---:|
| Median preparation cycles | 109,760 | 110,080 |
| p95 preparation cycles | 308,160 | 311,872 |
| Peak preparation cycles | 336,576 | 336,704 |
| Peak OBJ cycles on one row | 616 | 632 |
| Peak active OAM entries | 51 | 53 |
| ROM bytes | 119,408 | 126,448 |
| EWRAM bytes | 147,128 | 154,184 |
| IWRAM peak bytes | 24,920 | 24,920 |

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
measured routes the maximum was 632 of 1,210 OBJ cycles per row and 63 of
128 OAM entries. The browser uses its own canvas HUD.

The trial reserves 298 baked OBJ tiles, 384 streaming tiles, 68 HUD tiles
and 272 player tiles. This leaves **two 32-byte tiles** free. Before adding
more poses, repack the parts or stream the shoulder and travel sets into
the same space. A compile-time assertion checks the 1,024-tile limit.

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
seven-round win and lateral sweeps. All 1,274 checked frames had zero dropped
objects, rejected hits and composition conflicts. Blender reproduced the
spawn, aligned, gate and second-post frames exactly and restored the original
preview after moving Lookout back. The embedded Wasm matched eight native
captures both with and without the player, including cover, guard reload,
vault and run. Comparisons exclude the browser HUD.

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
