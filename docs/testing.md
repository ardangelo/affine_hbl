# Verification and profiling

## Normal build

Use the [build prerequisites](../README.md). The mGBA scripts also need `arm-none-eabi-nm` on PATH and the Lua-capable headless mGBA configured in [.omp](../.omp/skills/mgba-development/project.json). The reference captures use mGBA 0.10.5.

```sh
make generate
make check
python3 -m tools.test_profiles --render
make main.gba check-gba-link
make main-sdl.exe
make viewer-test viewer
make play-test
make shop-mgba
python3 tools/generate_mgba_scenarios.py --elf main.elf
python3 tools/regression.py --host
python3 tools/regression.py --gba --stress --captures build/captures
```

`make check` runs Python map and asset tests plus AddressSanitizer math, register and renderer tests. The browser build type-checks the viewer and compiles the engine to Wasm. For UI changes use the [HTTP viewer](../README.md), inspect both tabs and try movement, pitch, shadows and reset.

`make play-test` checks the embedded Wasm against sixteen native views and both 299-tic combat sequences. `make shop-mgba` uses arm-none-eabi-gdb to locate the session. It measures release page changes, checks the health and magazine pixels and verifies all three neon colors. A separate timer build measures simulation and rendering in 64-cycle increments. Each mode writes captures and `performance.json` in `build/shop/handicam` or `build/shop/steady`. The clear combines Arcade, crossing and Gallery samples.

### Last Copy on mGBA 0.10.5

The release ROM first displayed the shop at refresh 58. Both modes cleared combat in 299 tics with three health points and seven shots. All 2,297 intervals per mode took two refreshes. The Stockroom replay includes a long wait under aim, then passes all three live guards. The Mezzanine replay taps Right first. Both reach Returns, backtrack through the chosen aisle and finish in the Arcade. The test requires the correct eye sector, continuous turn pages at each seam, and no dropped actors. It also covers walking, sprinting, stopping, strafing, aiming, shooting during the turn, re-entering, pausing and retrying.

| Mode | Sample | Median cycles | p95 | Peak |
| --- | --- | ---: | ---: | ---: |
| Handicam | Free Run via Stockroom | 319,360 | 456,192 | 531,328 |
| Steady | Free Run via Stockroom | 307,264 | 442,048 | 527,168 |
| Handicam | Free Run via Mezzanine | 413,504 | 468,480 | 536,320 |
| Steady | Free Run via Mezzanine | 403,328 | 466,176 | 522,112 |
| Handicam | Turn | 436,800 | 499,072 | 536,320 |
| Steady | Turn | 430,656 | 493,056 | 528,128 |
| Handicam | Full clear | 363,712 | 450,496 | 509,696 |
| Steady | Full clear | 314,496 | 442,688 | 504,896 |

Across all routes, preparation peaked at 546,304 cycles with Handicam and 544,128 with Steady. The two-refresh budget is 561,792 cycles including transfers and interrupts. Peak published OBJ use was 66 of 128 entries and 1,082 of 1,210 row cycles. The 440 measured in-turn intervals per mode overlap the other routes.

The same command builds and link-audits a temporary three-room ROM with two consecutive right turns. Handicam stayed enabled through a sprint across both gates and back. All 179 measured intervals took two refreshes, including 90 inside turns. This fixture uses simple indexed test surfaces and a separate build directory.

The [four-room example](stage-designer.md#preview-a-fork) splits into two stacked passages with opposite turns, then merges into one final bend. The replay checks both joins in both directions with Handicam and verifies the camera sector on the return trip. Both arms held two refreshes for all 192 measured intervals each. Preparation on the lower arm reached 448,320 cycles at p95 and peaked at 471,232. The upper arm reached 446,912 at p95 and peaked at 466,880. This ROM used 237,044 bytes of EWRAM and 27,576 bytes of peak IWRAM. Recheck the link and timing after changing the art, rails or actor placement.

The host sweep admitted the player in 29,754 follow views. The separate unrestricted inspection probe recorded a sprite drop in 27 of its 30,000 random poses. No actor drops occurred on the measured gameplay routes.

## Blender Stage Designer

Run `make stage-test` with the [editor prerequisites](stage-designer.md). The test runs Blender in the background on a disposable checkout. It checks engine pixels and guide meshes, camera changes, actor and geometry edits, undo and redo, stale drafts, save conflicts and deterministic regeneration. It also opens a fork and a single room with their own art packs and checks that saving them leaves the product outputs unchanged.

The fork test checks room-specific edits, linked endpoints, and matching Steady pixels on the common bend. A disposable three-room map checks successive right turns through two openings, including the shared frame and the return trip. The shop tests compare the two camera modes at a shared tic, seek in both directions, change gait and impulse, and check that playback and scrubbing leave the draft unchanged. They verify that live edits match the rebuilt frame, invalid yaw blocks saving and the authored rails and ranges survive undo, redo and reopening.

The [art handoff test](../tests/stage_designer.py) replaces indexed actor and surface sheets separately and reopens the map. It covers the file boundary. Use the [manual art review](stage-art.md) for character consistency, palette quality and readability in motion.

## Temporary profiles

`make check` includes [compiler fixtures](../tools/test_profiles.py) and rejection cases. The separate `--render` run uses g++ with AddressSanitizer and UndefinedBehaviorSanitizer. It compiles the shared core and software sampler against each fixture’s own temporary headers. The fixtures vary room count, slopes, depths, widths, gate masks, materials, palette partitions and texel density. Both compact four-room cases exercise the full, reduced and terminal views. One uses equal-sized apertures and one supports a joined strip. The [probe](../tests/profile_probe.cpp) also checks cache contents, sector ownership and writable texels. The extended cases check the direct-mapped cache in forward and reverse sweeps, concurrent fork apertures, a merged actor visible through either arm and a nested fork. The 32-actor fixture checks that a tiny screen tile matches the native sprite pixel for pixel under pitch and verifies rollback when even that tile cannot fit. Temporary headers stay outside the product tree.

Run `python3 -m tools.profile_graphs` in the GBA environment to build and link-audit isolated release and instrumented ROMs. The command writes captures and a JSON report under `build/graphs/`. It measures release display changes on three input routes and fresh instrumented poses in every room. It fails on a wrong sector, rejected hit, composition conflict or incomplete sweep. Timings depend on geometry, art, actors and motion. See [the measured limits](memory-results.md).

## Grounded controller

The profile probe binds a single-pose actor in slot zero, rejects a floating spawn, checks a ramp and two differently marked treads, tests low headroom and traverses fork and merge openings in both directions. The Doorway tests cover step and drop limits, conservative rounding and obstructed segments.

Run the following from the repository root with the same GBA, Blender and Wasm prerequisites plus Node.js.

```sh
make -C trials/sump07 check
make -C trials/sump07 play
make -C trials/sump07 verify
make -C trials/sump07 mgba
```

The native test checks snapped admission, moving player pixels at both jambs, camera recovery, held action, obstruction, damage, loss and a seven-shot clear. Verify compares Stage Designer stills and twelve Wasm frames. The emulator runs release and instrumented builds separately. Inspect `build/sump07/captures` and `performance.json` for publication intervals, peak rows, OAM use and preparation time. See the [trial guide](../trials/sump07/README.md).

## Acceptance checks

The active reference is [Last Copy](../tests/baseline/shop.json). The [castle baseline](../tests/baseline/doorway.json) remains available for historical comparisons. Its manifest records the original ROM digest, host output hashes, timing thresholds and stress histogram. A new linked image has its own digest.

| Check | What it covers |
| --- | --- |
| `--host` | `make pixel-probe` hashes composed views and actor counters at 480 forward and 5,000 seeded poses. `make sprite-probe` covers crowd layouts and 30,000 camera poses with seed 74623. Both outputs must match. |
| `--gba` | Replays Doorway and portal scenarios, checks observed halfwords and hashes five captures. Measures actual display index changes on five routes. |
| `--stress` | Runs 96 input paths after 100 warmup refreshes, skipping the first 16 route refreshes. Tallies publication gaps. The mean extra refreshes per interval may exceed the reference by at most 0.001. The shop reference requires two refreshes for every gap. |

The five pacing routes and the stress paths use inspection controls. Pacing must reach 29.86 FPS for level 60°, narrow 30°, wide 90°, pitch and strafe. Compare [measured results](history/README.md) separately from the hardware budget. These are emulator checks. They do not certify physical hardware.

When a screenshot differs, compare `build/captures` with [the reference images](../tests/baseline/). Check pose, actor state and input timing before changing a golden. Regenerate scenario addresses after linking. The generator measures the first publication in mGBA and aligns the initial idle wait to it. For offline regeneration use `--first-publication N` with the measured refresh of that exact ROM. Keep input durations and capture hashes fixed. Keep screenshot changes intentional and visually reviewed. Leave `.omp/skills/mgba-development/work/` untracked.

## Developer builds

Each configuration has a separate directory under `build/`. The public `main.elf`, `main.map` and `main.gba` follow the last selected configuration. Run these commands in sequence. Use the normal build for release comparisons.

```sh
python3 tools/profile_renderer.py --pacing --out build/pacing.json

make UNCAPPED=1 main.gba check-gba-link
python3 tools/profile_renderer.py --pacing --out build/uncapped.json

make BENCHMARK=1 main.gba check-gba-link
python3 tools/profile_renderer.py --out build/benchmark.json

make BENCHMARK=1 DIVISION_TRACE=1 main.gba check-gba-link
python3 tools/profile_renderer.py --division-trace --out build/trace.json

make DIVISION_BENCHMARK=1 main.gba check-gba-link
python3 tools/profile_renderer.py --division-benchmark --out build/division.json

make SELF_TEST=1 main.gba check-gba-link
python3 tools/generate_mgba_scenarios.py --elf main.elf
python3 tools/profile_renderer.py --self-test --out build/self-test.json

make main.gba check-gba-link
python3 tools/generate_mgba_scenarios.py --elf main.elf
```

The renderer benchmark reads a three-entry ring as samples complete. It covers 504 poses and eight paths. Compare two such reports with `python3 tools/profile_renderer.py --compare before.json after.json`. Pose hashes cover geometry and lighting. Use the pixel and mGBA checks for final appearance.

The trace counts divisions. The division benchmark measures 32 cases. The self-test fails on trig or division errors or a timeout. Its ELF updates only the trig and division scenarios. The normal ELF updates Doorway and portals.

## Memory regression checks

See the [memory and performance report](memory-results.md) for the measured results. Use release Doorway at `ab1d193` as the comparison for memory work. Keep the older acceptance manifest and its images unchanged. The release used 255,344 bytes of EWRAM and peaked at 28,424 bytes of IWRAM. The padded multiboot image was 112,352 bytes. The 504-pose median, p95 and maximum were 252,888, 612,880 and 1,094,869 render cycles. There were 43 renders above 561,792 cycles. The 96-path stress histogram was 19,884 / 626 / 14 / 6 for intervals of two through five refreshes.

`make main.gba check-gba-link` checks the aligned file against the linker's payload extent. Count the unpadded payload and zero-fill once each in EWRAM. Count resident IWRAM, its data, and the larger overlay for the peak. Audit the benchmark and division trace configurations as well since their margin is smaller. Check artwork capacity separately with `python3 tools/renderer_budget.py`.
