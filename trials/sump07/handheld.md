# A handheld follow camera for Sump 07

Let the camera tilt gradually across several steps, quiet it as the sights come up, and let events interrupt it. At 240 × 160, **four pixels of horizon travel relative to steady** already read clearly against the gate. Keep the follow camera in charge of clearance. Keep combat in world space.

## Review the experiment

- **GBA** — In Sump07.gba press Select at Ready, then Start. To compare mid-run, pause with Start, tap Select and resume. The setting persists across retries. There is no on-screen mode indicator on GBA. Select during play still hides the HUD.
- **Browser** — In Sump07.html click Steady to switch to Handheld. Click again to restore Steady. The next simulation tic uses the new setting.
- **Blender** — Open `build/sump07/study/Handheld.blend` with the adjacent `frames/` directory. Layout displays the native comparison. Press Home over the Image Editor to fit. Scrub 57–75 for aim and recoil, 117–140 for the vault and landing, 141–173 for the sprint, and 174–187 for settling. The chart cursor tracks the current tic. One frame equals two GBA refreshes.
- **Editing** — Use Modeling for the 3D camera and Animation or Graph Editor for curves. Select Handheld. The Follow group contains the base transform. Operator contains delta location X, Y and Z and delta rotation X. The handheld lens has its own FOV keys. Select Steady for the complete base pose. Blender XYZ maps to engine XZY. The rig uses vertical sensor fit, 24 mm sensor height and a lens of 12 mm divided by the tangent of half the vertical FOV. The editing meshes show spawn poses and the runner's foot path. The comparison contains the actual sprites, lighting and visibility. Editing curves only changes the 3D guide. Change the [shared mixer](../../game/play/CameraMotion.cpp) or [trial events](Handheld.hpp) and rebuild to update the pixels.

From the checkout root, use the [trial prerequisites](README.md#build-and-verify) plus FFmpeg with libx264, Fontconfig and Noto Sans for the study. The PC install is optional.

```sh
make -C trials/sump07 study
make -C trials/sump07 play
node trials/sump07/replay.mjs --study
make -C trials/sump07 mgba
make -C trials/sump07 mgba HANDHELD=1
```

The study writes the silent side-by-side movie, Blender file, lossless frames and two CSV and RGBA traces under `build/sump07/study/`. Each CSV row describes the resolved camera after one input. Position fields are Q8, angles are 65536 units per turn, horizon and lockY are screen rows. Prefix p identifies the player's feet. The browser test compares all 598 rendered frames with the native sampler. Emulator results go to `performance.json` and `handheld.json` under `build/sump07/`. Set RECORD=1 to capture the two replay sets separately.

## Evidence from the installed PC game

I used GNU objdump and targeted Ghidra disassembly and decompilation on the local 32-bit Steam executable. Addresses below are preferred virtual addresses at image base 0x400000. SHA-256 is `25a1efaa27a5be73ebc380bb64116ba98b09d7b9c318d3f89478983da8032dbd`. The install stayed read-only. Set KL2_ROOT for a different library. [docucam.py](docucam.py) checks the binary identity before reading the enum table or showing selected functions.

```sh
python3 trials/sump07/docucam.py
python3 trials/sump07/docucam.py --disassemble update
python3 trials/sump07/docucam.py --disassemble pose
```

| Evidence | Observation | Implication |
|---|---|---|
| 0x692e66, 0x641410, 0x641444 | A 0x158-byte instance is stored at owner +0x2c8c. Construction references docucamshaker.cpp and msgExplicitShakeCamera, initializes three IDs to 41 and 41 scalar weights to one. | Maintain state per view. |
| 0xcf6680, 0x6df6f0, 0x5754a0 | The name table has 41 slots plus None. Registration uses profile +0x44 as the index into owner +0x2c90. Lookup returns null for 41. | Resolve a named profile and allow a neutral result. |
| 0x80103f, 0x8010ed, 0x80c7ef, 0x4c6b4f | GameSteadyCam is option (0x68 − 8) / 4 = 24. The update queries slot 24 for this player and exits on a nonzero result. | Offer a steady bypass. This proves a gate on this updater only. |
| 0x565210 | A pending override wins. The common path tests a vector's squared length against 1 and checks player flags, choosing 0–3 or 5–8. The names identify standing, walking, running and sprinting and their sneak variants. Other branches include OnAiming and human shield states. | Drive movement from the simulated player. A held direction can push against a wall. |
| 0x7952c0, 0x58afb1, 0x5b5c72, 0x50ba10 | Explicit calls supply an index and weight. Reload uses 20 with weight one, explosion uses 23. The override clears once both tracked references are gone. | Treat an event as a finite response. |
| 0x8cce40, 0x5eb980, 0x4b9200 | Two optional object references at +0x30 and +0x34 are resolved. The code looks up MatPosAnim, caches initial transforms, and activates and unregisters referenced objects on changes. | Author correlated channels. There is no evidence here for independent white noise on each axis. |
| 0x59c1d0, 0x80c8e6, 0x713a30 | A switch checks elapsed clock counts against duration × 1024. The duration defaults to 0.5. The blend advances by delta time divided by duration, capped at one. The vector helper linearly interpolates old and new samples. | Smooth changes in intensity. A literal half-second transition would consume most of a short Sump action. |
| 0x867e30, 0x59c600, 0x510500, 0x5dfce0 | One path derives signed rotations from displacement using a 100-unit reference. The other processes relative translation and orientation. Both send the registered message to the camera recipient. | Keep pitch. Approximate lateral framing with shoulder displacement. Translation gives stronger parallax at close range. |
| 0x6d1890, 0x80c839, 0x510612 | A separate path snapshots prior values. Two saved vectors decay by 0.95 per eligible update. A separate blend advances by delta time divided by a default 5.0 when unlatched. | Separate recovery from the gait. The 0.95 factor is specific to the saved vectors. |

### What the level actually supplies

In `Scenes/Locations/L01/L01_Main.zip`, the IOPacked v0.1 property file has a string pool at byte 31. The file contains **61 DocuCamProfile records**, 35 pointing into Cam_Handheld_1 and 26 into Cam_Handheld_2. They cover 33 distinct state names. Several states share an animation reference. Both groups reuse Walk_Cam for SneakRunning and Run_Cam for SneakSprinting. They have separate hit directions, cover changes and reload. The first object field names a camera and the second is empty in every matched record. The optional second path in the executable therefore cannot be assumed active for these records.

| L01 state | Example camera | Three serialized floats |
|---|---|---|
| Standing / Walking / Running / Sprinting | Default_Cam / Walk_Cam / Run_Cam / Sprint_Cam | 1, 1, 0.03 |
| OnHitFromLeft / OnHitFromRight | OnHitFromLeft_Cam / OnHitFromRight_Cam | 0.3, 0.3, 0.03 |
| OnReload | OnReload_Cam | 1, 1, 0.03 |
| OnAiming / OnExplosion | OnAiming_Cam / OnExplosion_Cam | 1, 1, 1 |

The field order is consistent with the +0x38 and +0x3c gains and a conditional +0x40 multiplier in the two sampling functions. The exact condition at 0x651000 remains unresolved. **0.03 is not a measured aim ratio.** The separate [camera curve study](curves.md) recovers animation keys from the level buffer and compares them with the trial in Blender. The playable trial uses original curves and no KL2 assets.

## Adaptation and results

[CameraMotion](../../game/play/CameraMotion.cpp) samples elapsed-time curves for lateral motion, vertical movement and pitch. Sprint distance follows gait pitch at half the fitted travel. See [translation tuning](translation.md) for the emulator comparison. The stride contributes a small residual nod. See the [pitch comparison](curves.md#pitch-tuning) for the previous version and emulator captures. Walk and sprint ramp to 15/32 and full gain in four and eight tics. Stopping freezes stride and decays gain to zero. Zoom scales the gait to 8/256 at full aim. A landing dip, a reload nod, directional damage and a brief shot kick use separate timers. Sump's vault and weapon responses are design choices. No PC profile is claimed for these particular cues.

The [pan and bank study](optics.md) adds lateral pan and blends in height, distance, pitch and FOV corrections during sprint. The adapter offsets both follow presets equally before the existing clearance test. Sump also limits the shoulder near the sluice in both modes. It never feeds the resolved pose back into the anchor. Boom clearance, zoom lens, target selection, sprite priority, HUD projection and renderer remain under their existing owners. There is no yaw, roll, scanline displacement, frame shake or extra render pass. This preserves the relationship between sprites and the static world.

| Same ROM in mGBA 0.10.5 | Steady | Handheld |
|---|---:|---:|
| Clear route preparation median, cycles | 277,440 | 332,864 |
| Clear route p95 | 430,400 | 434,496 |
| Clear route peak | 488,256 | 490,432 |
| Peak across eight routes | 540,352 | 542,208 |
| Two-refresh intervals | 1,095 / 1,095 | 1,095 / 1,095 |
| Peak published OBJ cycles per row | 1,082 | 1,082 |

The release ROM grew from 126,640 to 126,848 bytes and audited peak IWRAM stayed at 25,256 bytes. The worst instrumented preparation left 19,584 cycles out of 561,792 before publication. This is emulator evidence for the tested routes. The median increase includes rendering different views. It does not measure the cost of curve evaluation alone.

On the 299-tic clear, peak absolute differences were 46/256 units laterally, 34/256 vertically, 35/256 forward, 1.42° pitch, 0.044° vertical FOV, four horizon pixels and two locked-target rows. Player positions, health, locks and shot counts matched every tic. Both replays finished with seven shots and full health. The jamb test also checks visibility while varying stride and zoom.

**Recommendation.** Keep the effect opt-in while tuning. Review the gate and aim transitions at actual size. The [mount comparison](rigs.md) covers the shared mixer and its three presets. Leave event meanings and cue strength with the game. For Blender authoring, bake timed motion by tic and the residual footfall by stride phase, quantize them to signed samples, then validate with the same paired native replay. Recheck sprite admission, rest frames and the slowest mGBA route after each change. Continuous idle shake would sacrifice the exact rest pose that lets the renderer reuse geometry.
