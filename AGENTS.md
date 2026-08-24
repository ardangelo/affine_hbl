# AGENTS.md

## Scope

Build and maintain the freestanding C++17 Game Boy Advance renderer and its SDL/browser mirrors. Preserve behavior across all three targets; do not create target-specific rendering algorithms.

## Architecture

- Treat the world as one BSP-authored YZ profile extruded through logical X layers. `bsp::MapData` stores shared geometry, subsectors, and ordered layer stacks; do not introduce one BSP per layer.
- Keep the frame loop in `main.cpp`: `Game::Simulate()`, `Game::Render()`, then `Game::FlipAffineBuffer()`.
- `World::Render()` produces one 160-row `RenderFrame`. HBlank publishes row `vcount + 1`; preserve the POD sizes and offsets asserted in `game/World.hpp`.
- BG2 is the front layer and BG3 is the optional back layer. Window masks define their visible spans. Preserve coherent per-row publication through `frames::build` and `frames::published`.
- Doorway is the sole runtime and generated product map. Start resets its spawn; L/R retain vertical movement.

## Hard GBA constraints

- Keep GBA code freestanding: no heap allocation, exceptions, RTTI, iostreams, floating-point runtime, 64-bit compiler helpers, or dynamic project initialization. `tools/check_gba_link.py` enforces the linked-image contract.
- Use the fixed-point and BAM angle types in `math/Fp.hpp` and `math/Angle.hpp`. Use `math/division.hpp` and `math/trig.hpp`; do not add `<cmath>` calls to runtime paths.
- Access MMIO through the typed register facade in `register.hpp` and `system/GBA.hpp`.
- Write GBA VRAM with 16-bit stores. Byte stores corrupt adjacent bytes on hardware.
- Keep scanline-critical code and data marked with `IWRAM_CODE`, `IWRAM_DATA`, or `EWRAM_DATA` as established. Do not move required symbols without updating and satisfying the link audit.
- Preserve the `SYS_GBA` / `SYS_SDL` platform boundary in `system/` rather than scattering target behavior through renderer code.

## Maps and assets

- Author source data under `maps/` and `gfx/`. Never hand-edit `game/generated/`.
- Run `make generate` after changing maps, materials, texture extraction, or the map compiler. Commit the regenerated JSON, analysis, headers, and `maps/demo.png` together.
- Keep map compilation strict. `tools/compile_map.py` validates canonical arrays and emits a compile-time `bsp::validateMap()` assertion.
- `tools/generate_demo_assets.py` extracts indexed brick and lava tiles from `gfx/bc1floor.png`; preserve palette index 0 as transparent.
- Material dimensions, `texels_per_unit`, and layer X widths must agree. Prevent affine coordinates from escaping their material region.

## Build and checks

The Makefile is authoritative. `DEVKITPRO` defaults to `/opt/devkitpro`; `DEVKITARM` defaults to `$DEVKITPRO/devkitARM`.

```bash
make generate
make check
make main.gba
make check-gba-link
```

- `make check` runs map/asset Python tests plus ASan-enabled math, register, and renderer C++ tests.
- `make main.gba` produces `main.gba`, `main.elf`, and `main.map` with devkitARM and libgba.
- `make check-gba-link` audits freestanding references, memory placement, IWRAM use, and IRQ overhead.
- If `sdl2-config` is available, `make` also builds `main-sdl.exe`.
- Add tests only for observable contracts. Renderer changes belong in `tests/renderer_tests.cpp`; fixed-point/trig changes in `tests/math_tests.cpp`; register layout/access changes in `tests/register_tests.cpp`.

## Browser viewer

The viewer compiles the production renderer core to Wasm; it is not a separate renderer implementation.

```bash
make viewer-test
make viewer
python3 tools/bsp-viewer/serve.py --map maps/doorway.json --assets maps/demo-assets.json
```

- `make viewer` requires Bun plus Emscripten (`EMCC` may override `emcc`).
- Keep `tools/bsp-viewer/viewer_core.cpp` aligned with SDL/GBA layer priority and transparency semantics.
- Verify UI or visual changes in a real browser. Direct `file://` loading is unsupported; use the server above.

## mGBA diagnostics

- Project configuration lives in `.omp/skills/mgba-development/project.json`; reusable scenarios live in `.omp/scenarios/`.
- Regenerate scenario addresses after ELF layout changes with `python3 tools/generate_mgba_scenarios.py --elf main.elf`.
- Use the mGBA scenarios when they materially reduce uncertainty for GBA-visible behavior, especially renderer, MMIO, IRQ, input, and asset changes. Update golden screenshot hashes only after inspecting the new frame and confirming the change is intentional.
- Do not commit `.omp/skills/mgba-development/work/`; it contains transient builds, captures, and debugger state.

## Change discipline

- Fix shared behavior at the source; do not patch only SDL, Wasm, or GBA output.
- Preserve generated-data determinism and the fixed-size POD ABI.
- Remove obsolete paths rather than leaving shims or parallel implementations.
- Validate the narrow changed path first, then run the relevant repository checks above. For visual changes, inspect the rendered result rather than relying only on compilation.
