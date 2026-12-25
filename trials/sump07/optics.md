# Sump 07 camera clearance, pan and bank

**Use lateral pan for walking. Add a small coordinated shift in height, depth, pitch and vertical FOV during sprinting.** Steady remains the default. At Ready on GBA press Select, then Start to play with Handheld. In the browser click Steady. Both modes use the new gate clearance.

## Inspect the captures

Keep `Optics.blend` next to `Optics.mp4` in `build/sump07/optics/`. Blender 5.2 opens on the angle comparison. The local Blender build used fallback color management. Use the original mGBA PNGs for palette inspection.

- **01 Optics** shows the attenuated reference in gold and the trial's virtual angles in cyan. Walk occupies frames 1–249, sprint 250–473. In Modeling select a camera and use Ctrl-Numpad 0. Reference applies true pan and bank to the previous Sump camera. Previous omits both. Lateral uses X alone. Fixed lens adds Y, Z and pitch. Combined also uses FOV. The angle plots are measurements. Edit the camera keys to try different projections.
- **02 mGBA** holds the actual four release camera paths with pitch and vertical lens keys. Open the Video Sequencer and scrub to frame **360** for the reported issue or **696** for the sprint. The movie shows the previous release, clearance alone, clearance with lateral pan, and the selected version. The charts subtract the clearance-only camera each tic. The bottom panels agree while walking.
- **03 KL2 sources** preserves all 28 recovered takes from the local install. See the [recovery notes](curves.md). No PC animation assets are linked into the trial.

## What happened at 12 seconds

All four original translation captures at `sweep0221` have the same 56 × 56 lower-right square, RGB (8, 8, 33). The native software sampler reproduced it with actors removed. Pixel (224,120) sampled front material index 49 on the sluice jamb. The camera sat 64/256 units behind the portal plane and just 32/256 inside its right edge. One dark texel covered a large part of the screen.

[Status::follow](encounter.cpp) shortens the unzoomed boom from six to five units over the first four units past the gate. That brings the resting eye from 0.25 units behind the gate to 0.75 beyond it. Shortening alone left a large patch during the sprint. The trial also slides the shoulder inward on approach, keeps one unit off side walls and limits sideways catch-up to half a unit per tic after crossing. This assumes the flat lateral profiles of these rooms. The jamb remains visible on approach.

| mGBA measurement | Previous | Clearance | Lateral | Selected |
|---|---:|---:|---:|---:|
| Lower-right square at frame 360, side in pixels | 56 | 3 | 3 | 3 |
| Largest solid lower corner over 846 captures | 70 | 27 | 27 | 28 |
| Frames with a solid lower corner at least 32 pixels wide | 83 | 0 | 0 | 0 |
| Largest one-tic X change during lateral walk, Q8 | 780 | 65 | 66 | 66 |
| Clear preparation p95, cycles | 433280 | 434304 | 434816 | 435072 |

The solid-square check measures both corners on the unscaled PNGs. It is a regression indicator for this route. A uniform surface can also be valid scenery.

## How the approximation works

The walk yaw standard deviation is 0.149° and roll is below 0.001° RMS. Sprint yaw and roll standard deviations are 1.68° and 2.71°. I kept walk yaw at source scale, selected one quarter of sprint yaw and one sixth of sprint roll, and removed the mean sprint bank of −3.016°. These are framing choices. The source camera's runtime gain is unknown. The existing sprint pitch stays close to one sixth, measuring 0.693° RMS against 4.037° recovered.

[CameraMotion::drift](../../game/play/CameraMotion.cpp) interpolates original signed integer shapes. One walk cycle takes about 248 tics and one sprint cycle about 224. The clocks run independently of the footfall. Correlations over the isolated takes are 0.944 for walk yaw, 0.957 for sprint yaw and 0.945 for sprint roll. Zoom damps the gait. The rear stop suppresses the extra lens and forward movement. The operator returns to zero at rest.

[fit_projection](curves_blend.py) fits first-order image motion at seven representative points. The two runner points carry weight seven, the lane center four and the four peripheral points one each. The nominal view is pitched down 15° with 60° vertical FOV. Each point has normalized horizontal and vertical coordinates u and v, positive right and up. The desired screen motion per radian of yaw is (−1−u², −uv) and per radian of roll is (v, −u). Least squares gives two columns for the five available controls. The fit converts camera up and forward back to map Y and Z. The runtime uses integer multiply-adds and division by 256.

| Offset | Pan weight | Bank weight |
|---|---:|---:|
| X | 52 | 4 |
| Y | 15 | −23 |
| Z | −18 | 0 |
| Pitch | −29 | 68 |
| Vertical FOV | −32 | −11 |

The full five-control experiment gave 0.223 px walking error. X alone gave 0.220 px, so the other four adjustments fade in with sprint. Roll cannot rotate the horizon on this renderer. It can move the off-center runner vertically while compensating near the middle distance. Lateral motion introduces depth-dependent parallax. The selected fit slightly favors the runner over distant edges.

## Blender projection error

The bench resets seven camera-relative points on each tic, then reprojects them through the evaluated Blender cameras at 240 × 160. All cameras start with the same previous gait. The reference adds scaled recovered rotation. The trial includes integer rounding and its ordinary start ramp. These are weighted RMS distances in pixels against that reference, independent of scene collision and pixel sampling. They measure the incremental pan and bank, excluding any error in the existing pitch and translation approximation.

| Region | Previous | Lateral | Fixed lens | Selected |
|---|---:|---:|---:|---:|
| Walk, all | 0.428 | 0.220 | 0.220 | 0.220 |
| Sprint, all | 1.271 | 0.743 | 0.699 | 0.693 |
| Sprint, runner | 1.298 | 0.617 | 0.477 | 0.465 |
| Sprint, lane center | 0.998 | 0.546 | 0.549 | 0.549 |
| Sprint, periphery | 1.456 | 1.052 | 1.064 | 1.059 |

FOV provides a small final correction. The largest extra lens change against clearance alone on mGBA was 0.148°. The selected ROM held two refreshes per update across all nine test routes. Its worst instrumented preparation was 543,552 of 561,792 cycles. This leaves 18,240 cycles before publication on these emulator routes. The 299-tic clear retained player positions, health, shots and target choices. Both native modes matched the Wasm pixels. See [handheld measurements](handheld.md).

The [subsequent mount study](rigs.md) tested the shoulder and distance assumptions and moved the mixer into shared play code. The gate geometry rule remains in Sump 07. The timings above are for the original trial release.

## Reproduce

Run the [trial setup](README.md#build-and-verify) and [local curve setup](curves.md). The comparison expects the archived pre-change gait CSV at `build/sump07/optics/before/comparison.csv` and four sets of recordings in `before/`, `fixed/`, `pan/` and `tuned/`. Each set holds its matching `Sump07.gba`, `handheld.json` and `handheld-captures/`. The first set is the previous half-forward release. For clearance alone omit the virtual-angle additions with lens zero. For lateral alone apply only 52 times virtual yaw divided by 256 to X. The selected set uses this checkout. Record each build with its own ELF. Preserve the reference folders before refreshing the selected recording.

```sh
make -C trials/sump07 mgba HANDHELD=1 RECORD=1
cp -a build/sump07/{Sump07.gba,handheld.json,handheld-captures} build/sump07/optics/tuned/
make -C trials/sump07 curves
make -C trials/sump07 optics
make -C trials/sump07 study
make -C trials/sump07 play
make -C trials/sump07 verify
node trials/sump07/replay.mjs --study
```

The review checks ROM hashes, capture names, refreshes, encounter phases, timing and corner sizes. The Blender script recomputes the coefficient fit, checks the evaluated camera transforms and exports `projection.csv` and `errors.csv`. The movie and `mGBA.csv` use the recorded poses after follow and clearance.
