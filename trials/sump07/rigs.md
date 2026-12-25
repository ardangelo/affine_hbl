# Shoulder and distance comparison

Sump 07 keeps the right shoulder at 2.375 units and the six-unit boom. The shared [camera motion mixer](../../game/play/CameraMotion.hpp) also has centered and left-shoulder weights. Choose them explicitly when setting up a view. The [encounter](encounter.cpp) owns the sluice clearance. The [trial adapter](Handheld.hpp) owns landing, recoil, damage and reload.

## Review

Open `Rigs.blend` next to `Rigs.mp4`. Blender 5.2 used fallback color management on the test host. The emulator PNGs are the palette reference.

- **01 Projection error** contains five pairs of walk and sprint takes. Markers identify each mount and gait. Gold shows the original weights, cyan the independent fit and violet the selected shared preset. Coincident curves overlap. Modeling has the reference, original, refitted and shared cameras. Each mount spans 249 walking tics and 224 sprinting tics.
- **02 mGBA** contains three camera tracks after collision and zoom. Play the Sequencer or open the movie. The left panel uses the default mount. The middle and right panels use the same alternate mount with original and refitted weights. The plots subtract the middle panel from the right. Compare the gate approach at frames 94, 287, 480 and 673. The four segments cover left, center, five units and 7.5 units. The movie shows the raw fits, including the candidates that were rejected.
- **Playable ROMs** in the review package use the shared presets. Select at Ready switches on Handheld. Press Start to play. The normal follow mount varies while all three use the same original aiming preset. The centered ROM keeps the better walking weight.

## Blender results

The [projection study](optics.md) defines the reference rotation, scales, seven sample points and weights. Here the two runner points retain their map position as the eye moves. The four peripheral points and lane center measure image coverage, with the lower rail following the shoulder side. Moving the eye changes the runner's projected depth and vertical position. The gait probe executes the shared fixed-point code for each candidate. Blender evaluates the resulting cameras against the scaled recovered yaw and roll. Errors measure incremental rotation in the isolated gait study. They exclude map collision and sprite quantization.

| Normal mount | Walk original → fit | Sprint original → fit | Sprint runner original → fit |
|---|---:|---:|---:|
| Right, 6 | 0.220 → 0.220 | 0.693 → 0.693 | 0.465 → 0.465 |
| Center, 6 | 0.216 → 0.224 | 0.686 → 0.670 | 0.482 → 0.365 |
| Left, 6 | 0.220 → 0.220 | 0.814 → 0.692 | 0.796 → 0.461 |
| Right, 5 | 0.227 → 0.228 | 0.708 → 0.713 | 0.512 → 0.515 |
| Right, 7.5 | 0.222 → 0.217 | 0.692 → 0.674 | 0.462 → 0.421 |

All values are weighted RMS pixels at 240 × 160. `weights.csv` lists the integer coefficients. `errors.csv` includes the shared presets and the separate runner and frame measurements.

The left fit preserves lateral movement and reverses the other angular corrections. Centering makes the fitted bank response almost entirely horizontal. The shared center preset blends the walking X weight of 52 toward 44 in sprint and adds a small bank contribution of 6. It measures 0.216 px walking and 0.670 px sprinting. Five units gained nothing from its own fit, so the right preset covers that case. The longer boom failed the timing test and has no separate shared preset.

## mGBA results

Each alternate mount ran twice through the same eight input routes. There were 846 matched captures per release, including the vault, gate, rail sweep and aiming. The frame checks compare ROM hashes, refreshes, phase and tic. Alternate shoulders used a full-width band check for the runner's red headband because it moves out of the original left crop. Release cadence and instrumented preparation cost are separate measurements.

| Mount | Original peak cycles | Refit peak cycles | Intervals longer than two refreshes per release |
|---|---:|---:|---:|
| Left, 6 | 540,096 | 540,096 | 0 |
| Center, 6 | 526,976 | 526,656 | 0 |
| Right, 5 | 522,624 | 522,624 | 0 |
| Right, 7.5 | 618,752 | 618,752 | 2 |

Both 7.5-unit runs took three refreshes twice during the exposed route. Their peak exceeded the 561,792-cycle budget. The reel uses the synchronized movement clips. The separate exposed run is included in the timings. The five-unit view showed one 32-pixel uniform corner while passing the jamb at clear frame 162. The default six-unit camera keeps the prior gate fix and the smaller 28-pixel peak.

After integration all three shared mounts held 1,095 of 1,095 two-refresh intervals in mGBA. Peak preparation was 542,208 cycles on the right, 527,424 at center and 538,752 on the left. The right and left releases each reproduced all 846 corresponding pre-integration PNGs exactly. The centered release changed 300 frames from the raw center fit through the walking coefficient and transition. The main ROM grew by 208 bytes to 126,848 bytes. Peak release IWRAM remained 25,256 bytes. These results cover emulator timing.

## Rebuild

Use the [trial prerequisites](README.md#build-and-verify) and the [curve setup](curves.md). Run `make -C trials/sump07 curves` for the current isolated gait CSV. The local comparison recordings live in `build/sump07/rigs/` under `default/`, `center/`, `left/`, `near/` and `far/`. The four nondefault mounts have matching folders ending in `-fit`. Each contains its own ROM, `handheld.json` and `handheld-captures/`. Keep the recordings together.

For new recordings use separate trial builds. Set the normal shoulder and distance in `viewConfig` from the Q8 columns in `weights.csv`. Keep the original aim preset. Pass the original projection to `advance` for the control. For each raw fit, pass a `MotionProjection` with walk X equal to the yaw X entry and the two five-entry columns from that row. Check runner visibility across the actual shoulder position. Record via `make -C trials/sump07 mgba HANDHELD=1 RECORD=1` with each build's own ELF. Preserve the recording before changing mounts.

Run `make -C trials/sump07 rigs` to build the native probe, check the recordings, encode the review and recompute the Blender fits. The study depends on the archived release recordings. Its analysis does not change the playable camera configuration.
