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

`make check` runs Python map and asset tests plus AddressSanitizer audio listener, math, register and renderer tests. The browser build type-checks the viewer and compiles the engine to Wasm. For UI changes use the [HTTP viewer](../README.md), inspect both tabs and try movement, pitch, shadows and reset.

`make play-test` checks the embedded Wasm against native snapshots of combat, the Stockroom, the broadside and the return view, plus both complete 356-tic combat sequences. `make shop-mgba` uses arm-none-eabi-gdb to locate the session. It measures release page changes, checks the health and magazine pixels and verifies all three neon colors. A separate timer build measures simulation and rendering in 64-cycle increments. Each mode writes captures and `performance.json` in `build/shop/handicam` or `build/shop/steady`. The clear combines Arcade, crossing and Gallery samples.

### Audio budget checks

Run `make shop-mgba` for changes to RAM placement, update cost or interrupt timing. This includes `check-gba-link` on the release ROM. Look for `iwramAfterReserve` and `afterReserve` in its output. Negative values fail the build. The [memory table](gba.md#audio-reserves) gives the current margins.

The two timing checks serve different purposes.

1. The timer ROM samples simulation and rendering in 64-cycle increments. The check rejects a measured peak above 557,792 cycles on any standard gameplay route. Publication and transfers still have to fit.
2. A separate release configuration in `build/gba-holdout-4000/` uses Timer 3 to wait at least 4,000 elapsed cycles after rendering, before each flip. Both camera replays, both direct combat starts and the 96 inspection stress paths must still publish every two refreshes. The probe passed 3,695 intervals per camera and 20,884 inspection intervals. Its captures are in `build/shop/holdout/`. The public ROM contains no delay.

This checks spare time under the recorded inputs. The fixed delay cannot reproduce audio IRQ alignment or FIFO starvation. Profile the real player separately. The separate weapon replay also checks inspection return and the backward-vault detour.

For [release audio](audio.md#release-checks), use the mGBA 0.10.5 source tree, CMake, GCC, G++, Python 3.10 or newer with NumPy, ARM binutils and ARM GDB. Run from the repository root with the release ELF and ROM in place.

```sh
make main.gba check-gba-link
export MGBA_SRC=../mgba
python3 -m tools.audio.profile
python3 -m tools.audio.probe
```

The [profiler](../tools/audio/profile.py) builds a local mGBA capture utility. It records 31 routes under `build/audio/release/` as stereo WAVs, frame traces and JSON summaries keyed by ROM hash. It checks loop lengths, pause, event counts, clipping, FIFO depth and every adjacent pair of refreshes against the cycle budget. The `stride` route switches from walking to sprinting. Routes `sprint0` through `sprint3` vary the timing of patrol encounters against the music. Pass route names such as `stride duo crossfire` for a quick rerun.

The [probe](../tools/audio/probe.py) rebuilds the bank and compares its arrays with the linked bytes. It uses the target debug symbols to read the rendered camera, live actors and two voices. It checks panning, range, source ownership, aim and simultaneous guard steps against the actual stereo output. All eight footstep variants must play. After editing the hybrid Foley sources, [check the offline render](../audio/README.md#hybrid-foley) as well.

### Courtyard cartridge with manual turns and distance lighting

Run `make panorama-test` to measure all 18 recorded routes. The release ROM took two refreshes per publication across 8,643 intervals in mGBA. The longest route was [Turnwalk](../trials/manual/turnwalk.json) at 2,254 intervals. It also produced the highest separate preparation estimate of 536,128 cycles out of 561,792. The [west rail](../trials/manual/west.json) reached 508,864 cycles. Inspect frames 0065–0068 for a guard above the counter at the end of the turn.

`make shop-mgba` measured a peak of 508,992 cycles with Handicam and 502,144 with Steady on its own combat and movement routes. The extra 4,000-cycle delay held two refreshes across 3,466 intervals in each mode. The independent stress run covered 96 paths and 20,884 intervals. These are emulator measurements on the recorded inputs.

The 670,640-byte cartridge leaves 68 bytes of IWRAM and 90,516 bytes of EWRAM. Audio consumes 1,144 bytes of the 1,152-byte IWRAM allowance. All 256 shared affine tile IDs are occupied. For additional floor art, share or replace an existing variant and regenerate all three filtered banks together.

### Last Copy on mGBA 0.10.5

The integrated [Cover replay](../trials/cover/README.md) runs with a cartridge and manual vaults. Start activates combat with a one-HP floor. The figures below document the earlier build.

The release ROM first displayed the shop at refresh 19. Both modes cleared combat in 356 tics with three health points and seven shots. All 3,695 intervals per mode took two refreshes. These include 3,340 from the regular replay and 355 from a separate combat run that starts directly from boot. The second run checks a different sequence of player tile uploads on the first aim. Free Run waits under aim, sprints through both automatic turns, enters the Stockroom, turns around and returns to the Arcade. Three additional sprints approach the arch from X ±4.75 and the shutter from X −2.5 after the vault. The replay checks the eye sector, a single complete animation per approach, no damage while staging, the queued reversal, pause and reset.

| Mode | Sample | Median cycles | p95 | Peak |
| --- | --- | ---: | ---: | ---: |
| Handicam | Free Run round trip | 436,288 | 462,400 | 533,376 |
| Steady | Free Run round trip | 417,856 | 450,560 | 498,944 |
| Handicam | West approach | 437,824 | 502,656 | 525,568 |
| Steady | West approach | 418,880 | 478,080 | 489,792 |
| Handicam | East approach | 413,440 | 483,456 | 518,528 |
| Steady | East approach | 391,872 | 469,696 | 497,664 |
| Handicam | Shutter offset | 414,848 | 499,264 | 520,128 |
| Steady | Shutter offset | 397,312 | 479,616 | 494,720 |
| Handicam | Doorway and display | 441,856 | 495,808 | 532,800 |
| Steady | Doorway and display | 423,616 | 470,912 | 494,720 |
| Handicam | Low wall from above | 453,504 | 511,232 | 520,128 |
| Steady | Low wall from above | 431,424 | 486,080 | 494,720 |
| Handicam | Early shot through doorway | 439,488 | 489,920 | 518,848 |
| Steady | Early shot through doorway | 426,368 | 461,504 | 498,944 |
| Handicam | First archway in combat | 456,448 | 513,088 | 513,088 |
| Steady | First archway in combat | 441,536 | 481,664 | 481,664 |
| Handicam | All turn interiors | 414,848 | 511,680 | 518,848 |
| Steady | All turn interiors | 397,504 | 493,504 | 500,416 |
| Handicam | Full clear | 437,056 | 481,280 | 513,088 |
| Steady | Full clear | 426,240 | 464,320 | 501,824 |
| Handicam | Combat from boot | 436,992 | 481,088 | 508,288 |
| Steady | Combat from boot | 427,328 | 463,488 | 501,696 |

Compare `stockroom.png`, `broadside.png` and `about-face.png` in each camera directory to see the start, midpoint and landing of the 12-tic orbit. The cover route checks 287 intervals. Inspect `jamb.png`, `hidden.png` and `display.png` in each camera directory for the near wall, the fully hidden player and the oblique display edge. The overhead route checks 105 intervals. Compare `rail-side.png` and `rail-top.png` as the near face disappears. The early-shot route checks 201 intervals, including [lock before exposure](collision.md#reproducing-the-threshold) and both hits. The archway sample includes all 10 tics from the automatic trigger through the first east-facing frame. The combined turn sample counts only intermediate tics, including reverse turns. For individual turn peaks see [the shop report](turns.md#verification).

The standard routes peaked at 533,376 preparation cycles with Handicam and 501,824 with Steady. The two-refresh budget is 561,792 cycles including transfers and interrupts. Peak published OBJ use on those routes was 54 of 128 entries and 1,150 of 1,210 row cycles. Turn and full clear samples overlap individual routes. The timer ROM checks intermediate turn costs. The release ROM measures actual page changes.

The additional [weapon replay](../tools/runner/verify.py) runs automatically under `make shop-mgba`. It checks all four equipment states, both four-phase gaits and the first bend, live and dry fire, shot spacing, three reload poses, magazine retention, cancellation, pause text and reset. Open `build/shop/Armory.html` to compare the 132 release captures across both cameras. The JSON summary and raw images live under `build/shop/armory/`. To repeat just this part after building all three ROMs, run `python3 -m tools.runner.verify`.

| Weapon route | Two-refresh intervals per ROM | Peak preparation | Peak upload bytes | Peak upload cycles | Peak OAM |
| --- | ---: | ---: | ---: | ---: | ---: |
| Handicam | 1,106 | 518,464 | 1,248 | 21,440 | 76 |
| Steady | 1,106 | 495,360 | 1,248 | 21,376 | 77 |

The release and audio holdout produced identical weapon captures. Both passed the inspection return and all 287 measured intervals of the backward-vault detour. To reach the former slowdown in Free Run, sprint through tic 58, hold Right through 108 and Down through 122. The renderer now copies the aligned counter surface four pixels at a time. The replay checks every interval including tics 111 and 112. These results cover mGBA. Hardware timing remains unverified.

The same command builds and link-audits a temporary three-room ROM with two consecutive right turns. Handicam stayed enabled through a sprint across both gates and back. All 179 measured intervals took two refreshes, including 90 inside turns. This fixture uses simple indexed test surfaces and a separate build directory.

The [four-room example](stage-designer.md#preview-a-fork) splits into two stacked passages with opposite turns, then merges into one final bend. The replay checks both joins in both directions with Handicam and verifies the camera sector on the return trip. Both arms held two refreshes for all 192 measured intervals each. Preparation on the lower arm reached 445,440 cycles at p95 and peaked at 452,672. The upper arm reached 447,744 at p95 and peaked at 461,504. This ROM used 225,808 bytes of EWRAM and 26,768 bytes of peak IWRAM. Recheck the link and timing after changing the art, rails or actor placement.

The native replay checks 8,627 frames, including planted about-faces, queued reversals, directional stops and restarts at both speeds, aim transitions, release on each intermediate tic in both directions at both corners, clipping and recovery after vaulting both rails in each direction, the west counter stop, partial and complete occlusion behind a jamb, a strafe along a low display, a rear-wall strafe and eased Stockroom approaches and retreats at both speeds. The vault and doorway replays restore every unmasked player tile in a reference page and compare all pixels inside the visible spans. Separate player-off passes check for leaks into blocked spans. A separate 3,395-frame guard sweep compared the composed view with each guard disabled in turn. No changed pixel fell outside the scenery interval evaluated at that guard’s depth. This checks sprite masking against the raster, while Stage Designer independently checks the projection.

The host sweep checked 39,717 follow views including lanes hidden by walls. A second sweep checked 11,142 two-way views, including the door planes and both sides of the jambs. The separate unrestricted inspection probe recorded a sprite drop in 10 of its 30,000 random poses. No actor drops occurred on the measured gameplay routes.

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

Run the release checks above first. The division trace, division benchmark and self-test binaries include instrumentation that consumes 32, 1,080 and 1,112 bytes of the EWRAM reserve respectively on this revision. The three commands below explicitly omit that reserve only for these diagnostics. The IWRAM reserve and physical memory limits still apply.

Each configuration has a separate directory under `build/`. The public `main.elf`, `main.map` and `main.gba` follow the last selected configuration. Run these commands in sequence. Use the normal build for release comparisons.

```sh
python3 tools/profile_renderer.py --pacing --out build/pacing.json

make UNCAPPED=1 main.gba check-gba-link
python3 tools/profile_renderer.py --pacing --out build/uncapped.json

make BENCHMARK=1 main.gba check-gba-link
python3 tools/profile_renderer.py --out build/benchmark.json

make BENCHMARK=1 DIVISION_TRACE=1 EWRAM_RESERVE=0 main.gba check-gba-link
python3 tools/profile_renderer.py --division-trace --out build/trace.json

make DIVISION_BENCHMARK=1 EWRAM_RESERVE=0 main.gba check-gba-link
python3 tools/profile_renderer.py --division-benchmark --out build/division.json

make SELF_TEST=1 EWRAM_RESERVE=0 main.gba check-gba-link
python3 tools/generate_mgba_scenarios.py --elf main.elf
python3 tools/profile_renderer.py --self-test --out build/self-test.json

make main.gba check-gba-link
python3 tools/generate_mgba_scenarios.py --elf main.elf
```

The renderer benchmark reads a three-entry ring as samples complete. It covers 504 poses and eight paths. Compare two such reports with `python3 tools/profile_renderer.py --compare before.json after.json`. Pose hashes cover geometry and lighting. Use the pixel and mGBA checks for final appearance.

The trace counts divisions. The division benchmark measures 32 cases. The self-test fails on trig or division errors or a timeout. Its ELF updates only the trig and division scenarios. The normal ELF updates Doorway and portals.

## Memory regression checks

For the current shop see [multiboot savings](gba.md#shop-columns). For the historical castle fixture see the [memory and performance report](memory-results.md) for the measured results. Use release Doorway at `ab1d193` as the comparison for memory work. Keep the older acceptance manifest and its images unchanged. The release used 255,344 bytes of EWRAM and peaked at 28,424 bytes of IWRAM. The padded multiboot image was 112,352 bytes. The 504-pose median, p95 and maximum were 252,888, 612,880 and 1,094,869 render cycles. There were 43 renders above 561,792 cycles. The 96-path stress histogram was 19,884 / 626 / 14 / 6 for intervals of two through five refreshes.

`make main.gba check-gba-link` checks the aligned file against the linker's payload extent. Count the unpadded payload and zero-fill once each in EWRAM. Count resident IWRAM, its data, and the larger overlay for the peak. Audit the benchmark and division trace configurations as well since their margin is smaller. Check artwork capacity separately with `python3 tools/renderer_budget.py`.
