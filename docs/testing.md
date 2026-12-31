# Verification and profiling

## Normal build

Use the [build prerequisites](../README.md#run-it), C++17 with sanitizers and SDL2 development files. For viewer and Play, put Bun and Emscripten on PATH and run `(cd tools/bsp-viewer && bun install)`. The emulator scripts use ARM binutils, `arm-none-eabi-gdb` and the Lua-capable headless mGBA configured in [.omp](../.omp/skills/mgba-development/project.json). Reference captures use mGBA 0.10.5.

Start with the narrowest relevant test. Run these broader checks in sequence from the root. Restore the default cartridge before generating scenarios and comparing Spectrum captures.

```sh
make generate
make check
python3 -m tools.test_profiles --render
make main.gba check-gba-link
make main-sdl.exe
make viewer-test viewer
make marquee-test
make asset-report asset-compare

make main.gba check-gba-link
python3 tools/generate_mgba_scenarios.py --elf main.elf
python3 tools/regression.py --host
python3 tools/regression.py --gba --stress --captures build/captures
```

`make check` runs Python map and asset tests plus AddressSanitizer audio listener, math, register and renderer tests. The browser build type-checks the viewer and compiles the engine to Wasm. For UI changes use the [HTTP viewer](../README.md), inspect both tabs and try movement, pitch, shadows and reset.

### Marquee on mGBA 0.10.5

`make marquee-test` runs the following checks and compares the results with [approved frames](../tests/marquee/views/) and [recorded measurements](../tests/marquee/verification.json). The cartridge and multiboot ROMs come from the same map. The parity run writes `build/parity.json` after checking every published tic. The final check requires the complete shared route set, the reviewed field and tic counts, and all reference filenames. It recomputes the co-op summaries from the four traces per tape. To review new captures, compare the same publication on each target before changing the reference images or the manifest. Regenerate the scenario addresses after building the default Spectrum ELF. Playback uses the [Marquee inputs](../trials/marquee/early.json).

| Check | Coverage |
| --- | --- |
| `make test-cartridge` | 23 shared routes plus six partner and camera routes, streamed OBJ readback |
| `make test-multiboot` | The same 23 solo routes, resident guard and wall data before and after a camera pan |
| `make test-parity` | 443 named gameplay fields per tic over 13,031 tics |
| `make team-mgba` | Independent Lynch and Kane streams, fixed and switching camera focus, 188 gameplay fields on the stress, original and landing tapes |
| `make play-test` | 29 embedded Wasm routes including both counter passes and the solo controller tape |
| `python3 tests/marquee/verify_threshold.py` | 90 exact floor coordinates per ROM and the eastward and westward P08 window boundaries |
| `python3 tests/marquee/check.py` | Timings and all 124 release and co-op reference images after the runs above |

`make shop-mgba` runs the cartridge and co-op checks. The release check requires a page flip every two refreshes and at most 1,210 OBJ cycles per row. A separate probe measures preparation against the two-refresh budget of 561,792 cycles. The link audit enforces [audio reserves](gba.md#audio-reserves) on the silent control and multiboot. The independent simulation uses injected input streams. Physical cable transport is still pending.

`make character-test` checks both encoders. It includes `make guard-test`, which compares streamed and resident guard selectors with the indexed source. Run `make visibility-sweep` for the six recorded routes and 178 camera and movement variations. The native selector also compares all 11,664 cartridge drawings with their composed sheets during `make check`. See [the earlier game](../assets/library/README.md) for the street and car checks.

## Audio budget checks

Run `make cartridge` to audit the default build against the silent control. Set `MGBA_SRC` to the mGBA 0.10.5 source directory (default `../mgba`) and run `python3 -m tools.audio.profile`. Each trace under `build/audio/release/` has a JSON report containing the tested ROM hash and the busiest adjacent refreshes. Use `python3 -m tools.audio.profile crossfire shopback caught l01` for a focused rerun. Keep `make shop-mgba` separate for display cadence. See [release checks](audio.md#release-checks) for the measured limits.

## Blender Stage Designer

Run `make stage-test` with the [editor prerequisites](stage-designer.md). The test runs Blender in the background on a disposable checkout. It checks engine pixels and guide meshes, camera changes, actor and geometry edits, undo and redo, stale drafts, save conflicts and deterministic regeneration. It also opens a fork and a single room with their own art packs and checks that saving them leaves the product outputs unchanged.

The shop traversal test compares 18,654 gameplay tics over 34 round trips with an independent surface and projection check. The disposable fault test breaks counter coverage, terminal selection, projection depth, texture band selection, sprite alignment and movement. It must reject the draft and show the marked samples in Review.

The fork test checks room-specific edits, linked endpoints, and matching Steady pixels on the common bend. A disposable three-room map checks successive right turns through two openings, including the shared frame and the return trip. The shop tests edit the side opening and compare the two camera modes at a shared tic, seek in both directions, change gait and impulse, and check that playback and scrubbing leave the draft unchanged. They verify that live edits match the rebuilt frame, invalid yaw blocks saving and the authored rails and ranges survive undo, redo and reopening.

The [art handoff test](../tests/stage_designer.py) replaces indexed actor and surface sheets separately and reopens the map. It covers the file boundary. Use the [manual art review](stage-art.md) for character consistency, palette quality and readability in motion.

## Temporary profiles

`make check` includes [compiler fixtures](../tools/test_profiles.py) and rejection cases. The separate `--render` run uses g++ with AddressSanitizer and UndefinedBehaviorSanitizer. It compiles the shared core and software sampler against each fixture’s own temporary headers. The fixtures vary room count, slopes, depths, widths, gate masks, materials, palette partitions and texel density. Both compact four-room cases exercise the full, reduced and terminal views. One uses equal-sized apertures and one supports a joined strip. The [probe](../tests/profile_probe.cpp) also checks cache contents, sector ownership and writable texels. The extended cases check the direct-mapped cache in forward and reverse sweeps, concurrent fork apertures, a merged actor visible through either arm and a nested fork. The 32-actor fixture checks that a tiny screen tile matches the native sprite pixel for pixel under pitch and verifies rollback when even that tile cannot fit. Temporary headers stay outside the product tree.

Run `python3 -m tools.profile_graphs` in the GBA environment to build and link-audit isolated release and instrumented ROMs. The command writes captures and a JSON report under `build/graphs/`. It measures release display changes on three input routes and fresh instrumented poses in every room. It fails on a wrong sector, rejected hit, composition conflict or incomplete sweep. Timings depend on geometry, art, actors and motion. See [the measured limits](memory-results.md).

After the shop memory changes, the chain, fork, nested, spread and sixteen-room fixtures sustained 29.86 FPS on all three input routes. The separate forced-pose sweep exceeded two refreshes in 114 spread poses and 17 nested poses. The synthetic 32-actor dense fixture exceeded the budget in 47 of 432 poses both at `50e8ef2` and after the changes. Its forward, strafe and pitch rates went from 26.57, 29.24 and 19.91 FPS to 26.77, 29.24 and 19.91 FPS. Its capture was pixel-identical. Profile individual rooms at their intended actor density before adopting a level.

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

The active reference is [Marquee](../tests/baseline/shop.json). The [castle baseline](../tests/baseline/doorway.json) remains available for historical comparisons. Its manifest records the original ROM digest, host output hashes, timing thresholds and stress histogram. A new linked image has its own digest.

| Check | What it covers |
| --- | --- |
| `--host` | `make pixel-probe` hashes composed views and actor counters at 480 forward and 5,000 seeded poses. `make sprite-probe` covers crowd layouts and 30,000 camera poses with seed 74623. Both outputs must match. |
| `--gba` | Replays Doorway and portal scenarios, checks observed halfwords and hashes eight captures. Measures actual display index changes on five routes. |
| `--stress` | Runs 96 input paths after 100 warmup refreshes, skipping the first 16 route refreshes. Tallies publication gaps. The mean extra refreshes per interval may exceed the reference by at most 0.001. The shop reference requires two refreshes for every gap. |

The five pacing routes and the stress paths use inspection controls. Pacing must reach 29.86 FPS for level 60°, narrow 30°, wide 90°, pitch and strafe. Compare [measured results](history/README.md) separately from the hardware budget. These are emulator checks. They do not certify physical hardware.

When a screenshot differs, compare `build/captures` with [the reference images](../tests/marquee/views/). Check pose, actor state and input timing before changing a golden. Regenerate scenario addresses after linking. The generator measures the first publication in mGBA and aligns the initial idle wait to it. For offline regeneration use `--first-publication N` with the measured refresh of that exact ROM. Keep input durations and capture hashes fixed. Keep screenshot changes intentional and visually reviewed. Leave `.omp/skills/mgba-development/work/` untracked.

## Developer builds

Run the release checks above first. Use `CART=1` explicitly for division and self-test builds so the full pose bank stays in ROM. Keep the release reserves enabled for acceptance runs.

Each configuration has a separate directory under `build/`. The public `main.elf`, `main.map` and `main.gba` follow the last selected configuration. Run these commands in sequence. Use the normal build for release comparisons.

```sh
python3 tools/profile_renderer.py --pacing --out build/pacing.json

make UNCAPPED=1 main.gba check-gba-link
python3 tools/profile_renderer.py --pacing --out build/uncapped.json

make BENCHMARK=1 main.gba check-gba-link
python3 tools/profile_renderer.py --out build/benchmark.json

make CART=1 BENCHMARK=1 DIVISION_TRACE=1 main.gba check-gba-link
python3 tools/profile_renderer.py --division-trace --out build/trace.json

make CART=1 DIVISION_BENCHMARK=1 main.gba check-gba-link
python3 tools/profile_renderer.py --division-benchmark --out build/division.json

make CART=1 SELF_TEST=1 main.gba check-gba-link
python3 tools/generate_mgba_scenarios.py --elf main.elf
python3 tools/profile_renderer.py --self-test --out build/self-test.json

make main.gba check-gba-link
python3 tools/generate_mgba_scenarios.py --elf main.elf
```

The renderer benchmark reads a three-entry ring as samples complete. It covers 504 poses and eight paths. Compare two such reports with `python3 tools/profile_renderer.py --compare before.json after.json`. Pose hashes cover geometry and lighting. Use the pixel and mGBA checks for final appearance.

The trace counts divisions. The division benchmark measures 32 cases. The self-test fails on trig or division errors or a timeout. Its ELF updates only the trig and division scenarios. The normal ELF updates Doorway and portals.

## Memory regression checks

Follow [GBA memory and publication](gba.md). Check the aligned file against the linker’s payload extent, the silent reserves and the occupied IWRAM address range. Compare a release with its own previous release. For changes to the image layout, audit both GBA targets and the timer builds. Use the [historical measurements](memory-results.md) only for the castle fixture. Keep the older acceptance manifest and images unchanged.
