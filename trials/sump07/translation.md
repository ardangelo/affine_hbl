# Sump 07 camera translation

This study predates the [pan and bank trial](optics.md). The original half-forward gait CSV is archived at `build/sump07/translation/comparison.csv` so the translation review stays independent of later changes.

The playable Handheld mode uses a quieter walk, a broader, slower sprint sway and **half the fitted forward movement**. Select it at Ready with Select on GBA or the Steady button in the browser. The pitch-tuned release is the baseline. Steady is still the default.

## Review

Keep `Translation.blend` beside `Translation.mp4` in `build/sump07/translation/`. Blender 5.2 can open the study with automatic script execution disabled.

- **01 Translation** opens on the lateral graph. In the Outliner select **X   Lateral**, **Y   Vertical** or **Z   Forward**. Home fits the selected curves. Gold is the recovered reference, coral is the previous trial and cyan is the playable revision. Frames 1–249 are walk and 250–473 are sprint. Edit the curves to drive the three cameras. They all use the same pitch and fixed base framing to isolate translation. The meshes are guides.
- **02 mGBA** has the four camera paths after clearance, including their pitch and lens keys. Select a camera and use Home in the Graph Editor. The Sequencer contains all four emulator captures together. The movie is the reference for sprites, HUD and exact 240 × 160 framing. Frame 696 shows the difference during a sprint. Blender used fallback color management locally.
- **03 KL2 sources** retains the original sparse location and orientation keys. See [recovery notes](curves.md#how-the-keys-were-recovered).

The movie runs through walking to cover, sprinting, a lateral sweep, turning and aiming, then a full clear. The four panels show the prior pitch-tuned build, revised XY at fixed distance, half forward, and full forward. The charts subtract the prior camera position each frame. The tuned versions share X and Y, so those curves coincide. The displayed numbers are for half forward. `mGBA.csv` holds absolute coordinates, pitch and FOV.

## Translating the measurements into motion

One Q8 step is 1/256 map unit. The study retains the earlier **assumed** conversion of 50 PC units per map unit. Each recovered clip starts at zero relative translation. The scales compare authored motion before gameplay blends and conditional gains. They have no verified physical calibration. The game uses original integer curves and no PC animation assets.

| Isolated displacement RMS in Q8 steps | KL2 | Previous | Selected |
|---|---:|---:|---:|
| Walk lateral | 1.54 | 10.03 | 1.47 |
| Walk vertical | 1.23 | 5.36 | 1.21 |
| Walk forward | 0.00 | 0.00 | 0.00 |
| Sprint lateral | 25.91 | 22.26 | 22.75 |
| Sprint vertical | 23.65 | 11.76 | 15.75 |
| Sprint forward | 29.55 | 0.00 | 14.38 |

These are offsets from the base pose at the GBA tic rate. The signed mean contributes to RMS. The revised sprint rides lower. The vertical change between successive samples fell from 15.11 to 3.87 steps RMS. The lateral change fell from 14.65 to 4.25. These differences explain why the new motion is smoother even where it has more travel.

- **Walking** uses small lateral corrections. Vertical movement in the recovered clip closely follows pitch, about 3.31 steps per degree. The integer approximation uses 5/256 step per binary angle unit before gain. Walking forward motion rounds to zero.
- **Sprinting** combines a slower lateral arc with a 1.28 Hz shoulder swing. Vertical motion combines a downward bias, a contribution from pitch and a 2.68 Hz lift. The recovered sprint has 97.6% of lateral and 60.2% of vertical variation below 2 Hz. The tuned curves have 98.0% and 59.1%. The previous values were 6.7% and 0.07%.
- **Forward movement** in the recovered sprint fits approximately 27.12 + 4.46 × pitch in degrees, in Q8 steps. The residual standard deviation is 0.52 step. Since the trial already attenuates pitch by about six, the distance fit uses 27 + 19/128 × the trial sprint pitch in binary angle units. The experiment applies zero, half or full weight before zoom. It follows the gait only. Hits, landing and recoil do not pump the boom.
- **Clearance** runs after applying the offsets to both follow presets. The rear-stop experiment initially changed automatic FOV compensation. The final implementation fades forward motion in over one free unit after allowing for boom distance, lag, margin and retreat. A backpedal test compares the lens with Steady for 16 tics. Rest and full aim still suppress gait motion.

## Forward experiment and performance

With identical X, Y, pitch and lens, the biggest forward shift on the mGBA clear was 30 steps at half strength and 61 at full. The largest single-frame change in that offset was 10 versus 20 steps. Half strength gives visible depth movement with less change in apparent subject size. It also keeps the previous sprint pitch budget. All three settings passed the route checks.

| mGBA 0.10.5 | Previous | Fixed distance | Half | Full |
|---|---:|---:|---:|---:|
| ROM bytes | 125,616 | 125,840 | 125,872 | 125,840 |
| Clear preparation median, cycles | 332,672 | 332,992 | 333,120 | 333,056 |
| Clear preparation peak, cycles | 495,424 | 489,344 | 489,472 | 489,472 |
| Peak over eight routes, cycles | 541,888 | 542,272 | 542,400 | 542,336 |
| Two-refresh intervals | 1,095 | 1,095 | 1,095 | 1,095 |

All four releases matched by refresh, simulation tic and encounter phase. Across 846 paired captures, pitch and FOV agreed throughout. Each clear finished with three health and seven shots. The 299-tic native trace also matched the previous player positions, locks, shot counts and pitch. Performance measurements use separate instrumented builds. The tightest selected preparation left 19,392 cycles of 561,792. This is emulator evidence.

## Rebuilding the experiment

Use the [trial prerequisites](README.md#build-and-verify), [curve study setup](curves.md#inspect-the-full-strength-reference) and arm-none-eabi-gdb. [measure.py](measure.py) reads camera member addresses from the matching ELF. [replay.lua](replay.lua) samples between flips so a fast simulation cannot supply the following tic's camera. It checks pitch and lens against renderer diagnostics.

For each version run `make -C trials/sump07 mgba HANDHELD=1 RECORD=1`. Preserve `Sump07.gba`, `handheld.json` and `handheld-captures/` together under `build/sump07/translation/` in the corresponding directory. The local recordings already exist. Use `before/` for the previous ROM with its matching ELFs and updated replay, and `xy/`, `half/`, `full/` for the historical trial parameter `Handheld::forwardHalves` set to 0, 1, 2. Keep the original pitch-tuned gait bench CSV at `before/comparison.csv`. The [shared mixer](../../game/play/CameraMotion.cpp) now uses the selected half travel directly. To review the archived recordings, run the following from the checkout root.

```sh
make -C trials/sump07 curves
make -C trials/sump07 translation
make -C trials/sump07 study
make -C trials/sump07 play
make -C trials/sump07 verify
node trials/sump07/replay.mjs --study
```
