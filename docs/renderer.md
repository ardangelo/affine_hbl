# Shared-BSP renderer

## Runtime contract

Doorway has one BSP-authored YZ profile extruded through logical X layers. The compiler preserves polygon order for point location and the BSP for the structural viewer. It emits a separate, flat list of visibility edges for each sector. SDL, Wasm and GBA share the same visibility, projection and material code.

Each refresh, `Game::Simulate()` processes input, moves the camera, runs any pending 30 Hz object ticks and builds sprites. `Game::Render()` draws the map, resolves OBJ priorities using the live depth rows and prepares lighting. `Game::FlipAffineBuffer()` publishes the completed buffers at VBlank. The 160-row POD layout in `game/World.hpp` is part of the IRQ ABI. HBlank publishes row `vcount + 1`.

## Compiled portal spans

- The compiler resolves each primary edge's sidedef, neighbor, direction and farthest Z. The current camera's pitch and FOV keep all rays moving toward increasing Z. Descending far Z lets the runtime stop at the first edge behind the camera. It still compares overlapping depth ranges at runtime. Changing the allowed camera range requires revisiting this condition.
- The renderer projects candidate edges, finds runs with a common nearest hit and emits BG2 with its X window. It queues only the row intervals of portals with nonempty windows. BG3 draws the corresponding neighbor, clipped to the parent's window. Children reuse the root's scratch storage. There is no per-layer BSP.
- Anchor pairs share a normalized reciprocal. The compiler also detects a common texture scale and whether all texture V deltas fit unsigned 16 bits. The emitter keeps the general arithmetic for maps that fail these checks.
- The compiler recognizes a rectangular opening made from the demo tileset's blank GID 1 in a unique far wall. It insets the rectangle by half a world unit for sampling error. In the sector's last convex section, the renderer checks the extreme rays against the rectangle. If the whole viewport fits, it advances the render root once, skips the entry face and spends both backgrounds in the next rooms. Gameplay sector membership stays unchanged.

### Looking through two doorways

When the foreground frame is visible, two independently transformed door frames can use both backgrounds on the same line. The second door can still show static scenery. An optional `vista_eye_z` on its sidedef reserves three copies of the door in the affine atlas. `tools/portal_views.py` casts rays through the original tiles at build time, filling only transparent texels and deduplicating the resulting 8×8 tiles. The source door retains its transparency when drawn on BG2. On BG3 the renderer changes only the texture V base.

Doorway uses eye Z of 8 for B→C and 25 for C→D. The three samples use Y = 0 and X = −6, 0, +6, switching at ±3. These are art choices. The distant image can step during strafing or when live rendering takes over. It inherits the second slot's lighting and depth, with no independent moving objects or occlusion in the baked area. The build uses 184 of 256 affine tiles, up from 5, with unchanged DMA and OBJ requirements. Run `make generate` after changing either the map or the materials.

### Measured tradeoffs

Cycle counts below are mGBA measurements to the VBlank wait on six scripted camera paths, with 1,535 measured samples per build. Each row adds one change. The fixed pair includes the actor and crate without game ticks.

| Build | Map median | Map p95 | Map peak | Fixed pair median | Fixed pair peak |
| --- | ---: | ---: | ---: | ---: | ---: |
| Portal spans with paired reciprocals | 146,816 | 177,793 | 206,194 | 166,625 | 241,592 |
| Compiled chains | 144,850 | 176,881 | 204,900 | 164,475 | 240,298 |
| Compiler-proven texture bounds | 142,297 | 174,319 | 202,683 | 161,910 | 238,081 |
| Baked distant views | 142,355 | 174,474 | 202,869 | 161,975 | 238,267 |
| Full-screen handoff | 141,915 | 174,608 | 203,003 | 161,435 | 238,383 |

A separate interactive replay covered 108 input sequences with simulation and both objects. Over 70,560 post-warmup refreshes the final ROM used 167,031 cycles at median, 209,101 at p95 and 243,488 at peak. The previous span ROM used 170,919 / 212,649 / 246,988. Neither missed a refresh. The final peak leaves 37,408 cycles out of 280,896, or 16,512 before the project's 260,000 target. Production IWRAM usage is 28,376 of 28,672 audited bytes. These measurements cover Doorway in the emulator. Sidewalls, audio and larger actor counts need separate budgets.

### Where a live third room would help

A host pass sampled all 1,536 scripted poses with the final windows and indexed tiles before OBJ composition. It counted a distant pixel only when the front sample and original back door were transparent and the baked sample was opaque. Of 29,375 rows with distant pixels, 22,169 also showed opaque parts of both frames. A continuous floor can share a transform across aligned rooms on free rows. A fixed floor assignment would still leave only one wall transform on those three-contributor rows.

The next experiment should compare a small rear OBJ behind both transparent frames against the current bake. In 402 of 494 poses with three contributors, the distant pixels on those rows fit a 64×64 screen rectangle. This is a coverage bound only. A live implementation still needs clipping, tile production, transfer time and an OBJ budget. Keep the static view for large openings until the live handoff. A second option is to precompute more eye stations and stream only changed tiles on station changes, trading upload time for reduced parallax steps.

## Fixed-point hot path

The public division operations live in `math/division.hpp`:

- `divideSpan16()` computes exact unsigned division for renderer spans from 1 through 16.
- `fixedRatioQ16()` computes a signed Q16 ratio with truncation toward zero and saturation.
- `normalizedRatioQ16()` preserves the renderer's 64-bit normalization semantics before entering the Q16 ratio core.
- `compareScaled64()` compares a signed 64-bit value with a signed-factor/unsigned-divisor product without pulling 64-bit runtime helpers into the GBA image.

The GBA definitions are in `math/division.gba.s` and remain in IWRAM. Portable C++ definitions in `math/division.iwram.cpp` provide the same observable contracts to SDL, Wasm, and host tests. The reciprocal implementation retains an exact restoring fallback, but the production pose and movement matrix must not enter it.

`locateSector()` classifies ray crossings with `compareScaled64()` instead of forming an intersection through a Q16 division. This preserves the integer crossing decision while avoiding expensive large-quotient reciprocal cases.

## Frame-budget instrumentation

Benchmark-only state is defined in `game/Benchmark.hpp` and enabled with `BENCHMARK=1`. It records total render cycles, raster cycles, camera state, selected sector, layer publication counts, rejected hits, composition conflicts, stack transitions, and frame hashes. Production builds contain none of this state.

`tools/profile_renderer.py` drives the configured headless mGBA instance and supports four modes:

- Default: fixed pose matrix, movement paths, cadence counters, screenshot, and frame hashes.
- `--division-trace`: fixed-ratio call and restoring-fallback counts across the full pose and movement matrix.
- `--division-benchmark`: primitive microbenchmark results.
- `--self-test`: the independent GBA assembly correctness oracle.

Compiler flags are not Makefile dependencies. Run `make clean` whenever switching between production, benchmark, trace, and self-test builds.

### Renderer matrix

```bash
make clean
make BENCHMARK=1 main.gba
make BENCHMARK=1 check-gba-link
python3 tools/generate_mgba_scenarios.py --elf main.elf
python3 tools/profile_renderer.py \
  --elf main.elf --rom main.gba \
  --out /tmp/renderer.json
```

Acceptance requires:

- every fixed pose and movement sample at or below 260,000 render cycles;
- zero over-budget samples on every movement path;
- unchanged frame and lighting hashes for equivalent baseline poses;
- an unchanged inspected screenshot when the optimization is not intended to alter rendering;
- at least 119 newly rendered frames during a 120-display-frame cadence run.

Compare two reports with:

```bash
python3 tools/profile_renderer.py --compare \
  /tmp/renderer-baseline.json /tmp/renderer.json
```

The comparison fails when a pose is missing or its frame, lighting, sector, or renderer diagnostic output differs.

### Division fallback trace

```bash
make clean
make BENCHMARK=1 DIVISION_TRACE=1 main.gba
make BENCHMARK=1 DIVISION_TRACE=1 check-gba-link
python3 tools/profile_renderer.py \
  --elf main.elf --rom main.gba \
  --division-trace --out /tmp/division-trace.json
```

`restoringFallbacks` must be zero for the production pose and movement matrix. A nonzero value is a performance failure, not permission to remove the exact fallback.

### Assembly correctness oracle

```bash
make clean
make SELF_TEST=1 main.gba
make SELF_TEST=1 check-gba-link
python3 tools/generate_mgba_scenarios.py --elf main.elf
python3 tools/profile_renderer.py \
  --elf main.elf --rom main.gba \
  --self-test --out /tmp/division-self-test.json
```

Acceptance is `completed = 1` and `failures = 0`. This check executes the linked ARM implementation in mGBA rather than validating only the portable host implementation.

## Production verification

After benchmark work, rebuild without instrumentation and run every shared-target gate:

```bash
make clean
make check
make main.gba
make check-gba-link
make viewer-test
make viewer
```

`check-gba-link` enforces the 28 KiB IWRAM limit, required IWRAM symbols, freestanding references, and IRQ overhead. Renderer output changes additionally require browser or hardware inspection; passing compilation alone is insufficient.

## Historical shared-BSP acceptance snapshot

The shared-BSP optimization was accepted with these observed results on the Doorway matrix:

- render cycles: 174,562 p50, 229,563 p95, and 254,730 maximum;
- over-budget fixed poses and movement samples: zero;
- restoring fallback entries across 20,932 fixed-ratio, 78,534 normalized-ratio, and 76,248 span-division calls: zero;
- production IWRAM use: 26,200 bytes, leaving 2,472 bytes below the 28 KiB limit;
- GBA assembly oracle: one completed run with zero failures;
- baseline pose outputs and screenshot: identical.

These older render-only measurements use a different timing interval from the portal-span replay above. Re-run the matrix after changes to geometry, projection, fixed-point math, publication, lighting, or frame timing.
