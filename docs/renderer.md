# Shared-BSP renderer

## Runtime contract

The renderer treats the map as one BSP-authored YZ profile extruded through logical X layers. Generated sector boundary chains are the production visibility topology; `Seg`, `BspNode`, and `MapData::root` remain authoring and structural-viewer data rather than a second runtime renderer.

`World::Render()` produces one 160-row `RenderFrame` and `LightingFrame`:

- BG2 publishes the nearest visible surface.
- BG3 publishes the optional surface behind one portal.
- Window masks bound each layer's horizontal span.
- Each visible run keeps its projected edge steppers synchronized, including when a nearer edge is outside the current X layer's projected window.
- Surface, affine, and lighting setup that does not vary by row is resolved once per run.
- HBlank publishes row `vcount + 1`; the frame POD layout in `game/World.hpp` is part of the IRQ ABI.

SDL, Wasm, and GBA execute this shared renderer. GBA-only assembly implements fixed-point primitives, not a target-specific visibility algorithm.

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

## Current acceptance snapshot

The shared-BSP optimization was accepted with these observed results on the Doorway matrix:

- render cycles: 174,562 p50, 229,563 p95, and 254,730 maximum;
- over-budget fixed poses and movement samples: zero;
- restoring fallback entries across 20,932 fixed-ratio, 78,534 normalized-ratio, and 76,248 span-division calls: zero;
- production IWRAM use: 26,200 bytes, leaving 2,472 bytes below the 28 KiB limit;
- GBA assembly oracle: one completed run with zero failures;
- baseline pose outputs and screenshot: identical.

Treat these values as regression evidence for the current Doorway map, not as a guarantee for future maps. Re-run the matrix after changes to geometry, projection, fixed-point math, publication, lighting, or frame timing.
