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
make play-test
make shop-mgba
make team-mgba
make test-cartridge
make test-multiboot
make test-parity
make main.gba check-gba-link
python3 tools/generate_mgba_scenarios.py --elf main.elf
python3 tools/regression.py --host
python3 tools/regression.py --gba --stress --captures build/captures
```

`make check` runs Python map and asset tests plus AddressSanitizer audio listener, math, register and renderer tests. The browser build type-checks the viewer and compiles the engine to Wasm. For UI changes use the [HTTP viewer](../README.md), inspect both tabs and try movement, pitch, shadows and reset.

`make play-test` checks the embedded Wasm against native snapshots of combat, the Stockroom, the broadside and the return view, plus both complete 356-tic combat sequences. `make shop-mgba` uses arm-none-eabi-gdb to locate the session. It measures release page changes, checks the health and magazine pixels and verifies all three neon colors. A separate timer build measures simulation and rendering in 64-cycle increments. Each mode writes captures and `performance.json` in `build/shop/handicam` or `build/shop/steady`. The clear combines Arcade, crossing and Gallery samples.

`make team-test` runs the native team tests included in `make check`. Use `make team-mgba` for the cartridge. It checks mode selection, AI combat, switching, zoom, the eleven-guard clear and independent players entering different banks. The independent replay repeats the same commands with different camera choices and compares gameplay state on each tic. Release runs check frame cadence separately from the timer build. Inspect `build/kane/replay/` and `build/coop/stress/summary.json` for results.

### Compare the two targets

| Goal | Command |
| --- | --- |
| Check asset costs after `make generate` | `make asset-report` and `make asset-compare` |
| Build Spectrum or Exposure on cartridge | `make cartridge` or `make cartridge LIGHTING=exposure` |
| Prepare private Longplay assets separately | `make longplay-assets` |
| Build and audit full multiboot | `make multiboot` or `make longplay` |
| Check each target | `make test-cartridge` and `make test-multiboot` |
| Compare recorded encounter state | `make test-parity` |

See the [asset workflow](assets.md) for input files and target packs. Check that generating Longplay leaves the canonical headers, `main.gba`, `main.elf` and `main.map` intact. Run `make character-test` on the host for the shared master edit, reduced bank and production OBJ decoders. `make check` also compares each of the 11,664 cartridge drawings against its composed sheet using the native selector.

Use `make panorama-test` and `make longplay-test` for the matching 30 routes. Each suite covers 13,857 recorded frames and 13,827 adjacent intervals. Stride covers [crouch and sprint](../trials/stride/poses.json), [sideways turns, walking and vaults](../trials/stride2/poses.json), [ground recovery](../trials/stride2/recovery.json) and [arm reach during vaulting and blind fire](../trials/stride2/arms.json). The [produce routes](../trials/produce/README.md) include the long face, a manual turn to the short end, aiming and blind fire. The [route driver](../tools/check_routes.py) expects two refreshes per publication on the release ROM. It measures preparation in a **separate instrumented ROM**. Inspect captures and `timing.json` under `build/replays/cart/` and `build/replays/longplay/`.

For the [laser](../trials/laser/README.md), `make check` runs `python3 trials/laser/verify.py`. It reads the emitted OBJ fragments with both camera modes, all loadouts and the HUD on and off. In the [sky replay](../trials/laser/sky.json), the wall dot disappears at cartridge frame 111 and returns at frame 124. During the gap the beam should reach the projected wall distance. In [sweep](../trials/laser/sweep.json), check the guard at 43, the direct hit at 49 and the foreground wall at 104.

For a short contact check, run `make preview ROUTE=stride2/shadows` and repeat with `PROFILE=multiboot`. In the [98-tic replay](../trials/stride2/shadows.json), compare the launch floor at frame 7, the rail top at 12 and the occluded landing at 19. The shadow should reach the lead boot on opposite sprints at 42 and 57. Check the kitchen tread and landing on `stairs/climb` at 275–311 and the downhill view on `stairs/back` at 475. The native tests also switch contacts off at the same pose to check that the wall face and the stair cheek retain their ink.

`make test-multiboot` also runs the 96 stress inputs, combat and weapon checks, and the 4,000-cycle holdout. Start + Select enters inspection on cartridge and resets into normal play on Longplay. These stress results check pacing within each target. Run `make test-parity` to compare gameplay state across the same 30 routes. It compares world contacts, zoom and common gameplay state. Check the profile-specific shoulder flag during the crop transition and review guard marker occlusion separately. At tic 1759 of `manual/turnwalk` the cartridge wall hides guard slot 2 for one tic. The [baseline](../tests/baseline/shop.json) records which profile suppresses the marker. Extra or missing differences fail the test.

For stair and camera work, also check the [Kitchen replays](../trials/stairs/README.md) after both suites have built their benchmark ROMs. At frames 296 and 356 of `stairs/climb`, cartridge should show a higher uphill knee and a longer downhill reach. Multiboot keeps the ordinary gait. On both builds the contact follows the displayed legs. Check the release intervals around frames 229–231 of `geometry/kiosk`, where a downhill sprint coincides with a busy view.

```sh
stairs="stairs/climb stairs/exit stairs/dash stairs/steady stairs/back stairs/change stairs/turn stairs/close stairs/sprint stairs/look stairs/landing stairs/combat"
python3 tools/check_routes.py $stairs
python3 tools/check_routes.py --target longplay $stairs
python3 tools/verify_status.py main.gba build/gba-silent-longplay/main.gba $stairs
```

For a visual comparison, capture the same release route twice with headless mGBA.

```sh
make preview PROFILE=cartridge ROUTE=wayfinding/avenue
make preview PROFILE=multiboot ROUTE=wayfinding/avenue
```

Look under `build/preview/<profile>/wayfinding/avenue/`. Compare guard silhouettes, directional signs and the approach to the tram. Use `ROUTE=laser/gallery` for rapid shoulder changes. The parity check covers only monitored fields and sampled inputs. Lighting, art and audio can differ. Keep the Spectrum inspection screenshots and stress paths on the default cartridge. Longplay omits free inspection. Emulator results cannot certify hardware timing or a physical cable transfer.

### Audio budget checks

Run `make shop-mgba` for changes to RAM placement, update cost or interrupt timing. This includes `check-gba-link` on the release ROM. Look for `iwramAfterReserve` and `afterReserve` in its output. Negative values fail the build. The [memory guide](gba.md#audio-reserves) explains the limits.

The two timing checks serve different purposes.

1. The timer ROM samples simulation and rendering in 64-cycle increments. The check rejects a measured peak above 557,792 cycles on any standard gameplay route. Publication and transfers still have to fit.
2. A separate release configuration in `build/gba-holdout-4000-cart/` uses Timer 3 to wait at least 4,000 elapsed cycles after rendering, before each flip. Both camera replays, both direct combat starts and the 96 inspection stress paths must still publish every two refreshes. Its captures are in `build/shop/holdout/`. The public ROM contains no delay.

This checks spare time under the recorded inputs. The fixed delay cannot reproduce audio IRQ alignment or FIFO starvation. Profile the real player separately. The weapon replay covers inspection return and the backward-vault detour.

For [release audio](audio.md#release-checks), use the mGBA 0.10.5 source tree, CMake, GCC, G++, Python 3.10 or newer with NumPy, ARM binutils and ARM GDB. Run from the repository root with the release ELF and ROM in place.

```sh
make main.gba check-gba-link
export MGBA_SRC=../mgba
python3 -m tools.audio.profile
python3 -m tools.audio.probe
```

The [profiler](../tools/audio/profile.py) builds a local mGBA capture utility. It records the configured routes under `build/audio/release/` as stereo WAVs, frame traces and JSON summaries keyed by ROM hash. It checks loop lengths, pause, event counts, clipping, FIFO depth and every adjacent pair of refreshes against the cycle budget. The `stride` route switches from walking to sprinting. Routes `sprint0` through `sprint3` vary the timing of patrol encounters against the music. Pass route names such as `stride duo crossfire` for a quick rerun. The [release routes](../tools/audio/routes.py) use manual turns and vaults. The walk and four sprint routes must bring the shelf radio into range and back out. The walk also checks both pan directions and the uninterrupted station clock.

The [probe](../tools/audio/probe.py) rebuilds the bank and compares its arrays with the linked bytes. It uses the target debug symbols to read the rendered camera, live actors and two voices. It checks panning, range, source ownership, aim and simultaneous guard steps against the actual stereo output. It checks that the Gallery and Stockroom recordings reach their intended rooms and uses the terminal floor height to locate the radio. All eight footstep variants must play. After editing the hybrid Foley sources, [check the offline render](../audio/README.md#hybrid-foley) as well.

### Last Copy on mGBA 0.10.5

Run `make shop-mgba` with the default cartridge. [The replay](../tools/shop_replay.lua) uses manual quarter-turns, cover and vaults with both camera presets. Check the [shots near the exposure line](collision.md#reproducing-the-threshold), the reversal, the jamb hiding the runner and the rail top as its near edge drops out of view.

The [weapon replay](../tools/runner/verify.py) checks all four firearms and unarmed play, both gaits, shot spacing, dry fire, magazine retention, reload poses, cancellation, pause text and reset. It also checks inspection return and the backward-vault detour. Compare release captures in `build/shop/Armory.html`. The summary and raw images live under `build/shop/armory/`. To repeat the weapon checks after building all three ROMs, run `CART=1 python3 -m tools.runner.verify`.

The suite builds private fixtures with consecutive right turns and a [fork](stage-designer.md#preview-a-fork) that rejoins before the final bend. Verify both directions on each branch. The native renderer tests separately compare masked sprites with fully restored art and the scenery at each actor depth. Stage Designer checks the projection independently.

Earlier timing tables for automatic turns are available with `git show 76e9670:docs/testing.md`.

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

The active reference is [Last Copy](../tests/baseline/shop.json). The [castle baseline](../tests/baseline/doorway.json) remains available for historical comparisons. Its manifest records the original ROM digest, host output hashes, timing thresholds and stress histogram. A new linked image has its own digest.

| Check | What it covers |
| --- | --- |
| `--host` | `make pixel-probe` hashes composed views and actor counters at 480 forward and 5,000 seeded poses. `make sprite-probe` covers crowd layouts and 30,000 camera poses with seed 74623. Both outputs must match. |
| `--gba` | Replays Doorway and portal scenarios, checks observed halfwords and hashes five captures. Measures actual display index changes on five routes. |
| `--stress` | Runs 96 input paths after 100 warmup refreshes, skipping the first 16 route refreshes. Tallies publication gaps. The mean extra refreshes per interval may exceed the reference by at most 0.001. The shop reference requires two refreshes for every gap. |

The five pacing routes and the stress paths use inspection controls. Pacing must reach 29.86 FPS for level 60°, narrow 30°, wide 90°, pitch and strafe. Compare [measured results](history/README.md) separately from the hardware budget. These are emulator checks. They do not certify physical hardware.

When a screenshot differs, compare `build/captures` with [the reference images](../tests/baseline/). Check pose, actor state and input timing before changing a golden. Regenerate scenario addresses after linking. The generator measures the first publication in mGBA and aligns the initial idle wait to it. For offline regeneration use `--first-publication N` with the measured refresh of that exact ROM. Keep input durations and capture hashes fixed. Keep screenshot changes intentional and visually reviewed. Leave `.omp/skills/mgba-development/work/` untracked.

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
