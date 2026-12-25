# Recovered handheld camera animation

See the [translation experiment](translation.md) for subsequent XYZ tuning and the [pan and bank study](optics.md) for the current approximation.

**The revised handheld mode keeps walk amplitude and slows the nod.** Both versions move the walking horizon through three pixels. The full recovered sprint clip sweeps through 54 rows of the 160-row screen. The previous trial used seven and the tuned trial uses eight.

## Pitch tuning

Open `build/sump07/pitch/Pitch.blend` beside `mGBA.mp4`. In **01 Pitch tuning**, select **Pitch comparison**. Gold is the target, coral the previous trial and cyan the tuned trial. The graph drives three cameras. Walk spans frames 1–249. Sprint spans 250–473. The target uses the original walking pitch and one sixth of sprint pitch. Only the target's pitch is scaled. The curves illustrate independently timed performances, so compare their ranges and rhythms across a take.

| Isolated gait at the GBA tic rate | Recovered KL2 | Previous | Tuned |
|---|---:|---:|---:|
| Walk pitch RMS | 0.340° | 0.332° | 0.337° |
| Walk pitch power below 2 Hz | 98.9% | 6.8% | 98.5% |
| Sprint pitch RMS | 4.037° | 0.679° | 0.671° |
| Sprint pitch power below 2 Hz | 89.5% | 7.3% | 90.4% |

The recovered sprint gives a target of 0.673° RMS after division by six. [CameraMotion](../../game/play/CameraMotion.cpp) uses two original signed 16-point curves with linear interpolation. Walking advances four phase units per tic and sprinting advances five, wrapping at 1,024. The walking arc has a long rise and fall. Sprint includes more frequent corrections. Both clocks continue across turns and speed changes. A single gain fades from rest to walking, then blends toward sprint. Footfall pitch contributes 1/8 of the stride sample while walking and 5/8 at full sprint. Idle still returns to exact rest. The 16,384-tic test in [check.cpp](check.cpp) bounds RMS and successive changes independently.

**02 mGBA** contains the release captures as a movie strip and the logged camera elevations on **Measured pitch**. Press Home in the graph after switching scenes. The movie and graph share frame numbers. **03 KL2 sources** retains the sparse reference takes. Blender used fallback color management on this machine. Use the MP4 directly for color review.

| mGBA 0.10.5 segment | Movie frames | Previous RMS change per frame | Tuned RMS change per frame |
|---|---:|---:|---:|
| Walk to cover | 1–82 | 0.265° | 0.165° |
| Sprint to cover | 83–138 | 0.610° | 0.249° |
| Lateral walk | 139–426 | 0.253° | 0.112° |
| Turn and aim | 427–548 | 0.487° | 0.372° |
| Full clear | 549–846 | 0.478° | 0.395° |

These numbers measure changes between consecutive camera elevations within each segment, including vaults, aim and other events. The isolated gait table measures offsets from the base pose. [The replay](replay.lua) now caches the resolved camera between flips and checks its pitch against renderer diagnostics +18. [The comparison](pitch_review.py) checks the ROM hashes, matches publication refreshes, simulation tics and encounter phases, then pairs screenshots by capture name and refresh. Both handheld releases published every two refreshes across 1,095 intervals. Worst preparation rose from 541,376 to 541,888 cycles. Both clears ended at full health with seven shots.

### Repeating a before and after review

For each version run `make -C trials/sump07 curves` and `make -C trials/sump07 mgba HANDHELD=1 RECORD=1`. The comparison needs the screenshot pitch logging from this revision in both runs. Before changing versions, keep the first run's `Sump07.gba`, `handheld.json`, `handheld-captures/` and `curves/comparison.csv` together in `build/sump07/pitch/before/` with the CSV at the top level. The local baseline already holds the previous trial. After the second run, `make -C trials/sump07 pitch` makes the movie, log and Blender file. This command requires both sets of recordings.

## Inspect the full-strength reference

Run `make -C trials/sump07 curves` from the checkout with the [study prerequisites](handheld.md#review-the-experiment), Blender 5.2 and the local PC install. Set `KL2_ROOT` to the directory containing `kl2.exe` for another Steam library. The target uses about 400 MB of scratch space. It writes local study files under `build/sump07/curves/`. No extracted data enters the ROM, browser build or generated maps.

- **CameraComparison.mp4** shows the same stationary Sump 07 scene twice with a synchronized pitch graph. The left view uses recovered XYZ and pitch. The right view runs [Handheld::apply](Handheld.hpp). The graph rescales between takes. Both traces share the same scale within each take.
- **CameraCurves.blend** opens at frame 400 in **01 Comparison**. The graph on **Pitch comparison** drives both cameras in degrees, gold for KL2 and cyan for Sump 07. Use Home to fit, then zoom into a marker range. Select either camera to edit its position. In Modeling, make the selected camera active with Ctrl-Numpad 0. The packed stage meshes are guides. Editing Blender curves leaves the native movie unchanged.
- Switch scenes to **02 KL2 sources** to inspect the sparse original takes, beginning with Sprint. Markers switch the active camera. Select its name in the Outliner and press Home in the graph. **Position** and **Orientation** hold the editable transforms. **Source angles** gives pitch, yaw and roll measured at the source samples. Those measurements remain fixed when editing the transforms. A 60 fps timeline preserves the 25 fps clips with fractional key times. Run has its own take here. The trial has only two moving gaits.
- **inventory.csv** lists all 28 key blocks, durations and angular ranges at the source rates. **comparison.csv** includes every sampled tic, even the rest of the 24-second idle. X, Y, Z mean right, up and forward in Q8. Pitch uses 65,536 units per turn. Yaw and roll are diagnostic degrees. **metrics.csv** summarizes both views, including the range of horizon rows and translation spans.

## Measurements

Each pair below is **KL2 / Sump 07**. Pitch RMS is measured about the fixed base view. The horizon span is maximum minus minimum from the engine projection. The last column is the fraction of mean-subtracted pitch power below 2 Hz, measured with a discrete Fourier transform over each full gait. It describes these particular clips and includes slow trends.

| Take | Movie frames | Pitch RMS (degrees) | Horizon span (px) | Below 2 Hz |
|---|---:|---:|---:|---:|
| Default | 1–90 | 1.363 / 0 | 15 / 0 | |
| Walk | 91–339 | 0.340 / 0.337 | 3 / 3 | 98.9% / 98.5% |
| Sprint | 340–563 | 4.037 / 0.671 | 54 / 8 | 89.5% / 90.4% |
| OnAiming | 564–575 | 0.343 / 0 | 2 / 0 | |
| OnReload | 576–605 | 0.492 / 0.183 | 3 / 1 | |
| OnHitFromLeft | 606–651 | 2.678 / 0.180 | 32 / 3 | |

[The native probe](curve_probe.cpp) holds the Ready pose, actors, approximately −15° base pitch and 60° vertical FOV fixed. It exercises World::SetView and the shared software renderer at 240 × 160. Each take starts with fresh operator state. Scripted forward stride advances 64 or 112 of 1,024 units per tic. Aim starts at rest, so the existing suppression of gait adds no nod. The probe isolates camera offsets from changes to the boom, clearance, lens and gameplay. It asserts that pitch survives clamping and checks for rejected hits, composition conflicts and dropped sprites.

[The comparison](compare_curves.py) samples at 16,777,216 / 561,792 Hz, from time zero up to the final key time, excluding the endpoint. The movie and first Blender scene truncate idle to three seconds. Metrics use all 1,278 paired tics. The updated trial adds a pitch-linked forward offset while sprinting. The GBA projection supports pitch directly. The source scene retains true yaw and roll. The trial approximates their screen motion with the available controls.

**Calibration limits.** These are authored clips before profile weights, crossfades, conditional attenuation and any further gameplay camera processing. For instance the hit profile includes 0.3 gains. The movie shows the full source response. No live PC trajectory was recorded. Translation is relative to the first position, at an assumed 50 PC units per map unit. The mapping is a viewing choice. Pitch keeps its initial angle and has no amplitude scaling. Sump's fixed base tilt is added only in the comparison. This separates the angular findings from the uncertain distance scale.

## How the keys were recovered

[The decoder](camera_tracks.py) reads L01_Main.buf and L01_Main.prp inside Scenes/Locations/L01/L01_Main.zip. Run it directly to print a take inventory. See [the profile analysis](handheld.md#evidence-from-the-installed-pc-game) for the executable fingerprint. Inspect the corresponding instructions with `python3 trials/sump07/docucam.py --disassemble keys` and the other region names below.

| Region | Evidence on this build |
|---|---|
| keys, sample | 0x7e95e0 requests 0x4b455953 and passes the rate at +0xcc through 0x572300. At 0x422c50 elapsed time uses 1,024 clock counts per second. I interpret the 25 or 60 float at MatPosAnim tag +56 as the nominal rate. Runtime speed and start phase remain unverified. |
| indices | 0x81e6f0 returns zero for index zero. Each other entry is packed most significant bit first, with width in the first byte. |
| position | 0x7afb00 reads XYZ float triples and calls 0x713a30 for linear interpolation. |
| quaternion | 0x4f85f0 and 0x56d180 unpack four signed shorts in XYZW order divided by 32,512. The importer uses normalized linear interpolation for the small inter-key rotations. The game's 0x8441f0 blend may differ between keys. |
| matrix, basis | 0x869040 writes quaternion matrix columns 2, 1, 0. The Y correction at 0x5dfd4b through 0x7d2f60 and 0x803060 gives column 0 as forward. For unit q the signed elevation is asin(2(xy + wz)), positive up. 0x5dfd7f subtracts a reference position. |

Between Cam_Handheld_2 and DocuCam_1 are 28 little-endian KEYS headers marked SYEK. One is a static group transform. The other 27 take names come from nearby strings. The 48-byte headers contain sample count, first, last and step, then two offset triples at +24 and +36. Each triple locates a frame-to-key index, key-to-frame index and value stream. Sprint at 0x77350 contains 447 rotation and 439 position keys across 451 samples. Pitch spans −11.17° to +9.15° over 7.5 seconds.

Checks cover both directions of the packed indices, endpoints, quaternion lengths and continuity. The first 31 MatPosAnim records occur 181 bytes apart. The initial matrix and position of each matched block agree with the separately stored floats at tag −88 and −37 to within 0.0001. OnExplosion and the next three event records have the same initial pose and only one nearby block. Their individual bindings are unresolved. All 28 decoded pairs of time and value arrays also matched the corresponding group in Scenes/kaneandlynch.zip on this install.

[The importer](curves_blend.py) maps PC XYZ to Blender XZY and converts the corrected basis to Blender camera right, up and back. Each source camera stores its original translation, rate and buffer offset. Reopening the packed file with automatic script execution disabled verified camera switching, positions and pitch at 10,594 source samples and both views on all 651 comparison frames.
