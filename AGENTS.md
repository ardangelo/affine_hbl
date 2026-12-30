# Engine maintenance

Maintain the freestanding C++17 GBA engine and its SDL and browser mirrors. Fix behavior in the shared core. Keep target-specific presentation in `system/` behind `SYS_GBA` and `SYS_SDL`. Add shared translation units to `game/core.sources`.

## Choose a target

- `make cartridge` builds Last Copy with Spectrum walls, lossless Armature and audio. `make cartridge LIGHTING=exposure` selects the alternative wall lighting. Restore the default build before checking the Spectrum baseline.
- `make multiboot` (alias `make longplay`) builds the full silent route with Exposure, reduced assets and no free inspection. Keep private headers, linker files and binaries under `build/`. Preserve the cartridge outputs. The older Pocket slice is independent.
- Keep one game simulation and one authored level. Share rendering and asset logic wherever the formats agree. Preserve profile-specific packing, memory lifetimes and hot paths. Use the [build and controls guide](README.md) and [asset workflow](docs/assets.md).

## Invariants

- Keep `main.cpp` in the order `Game::Simulate()`, `Game::Render()`, `Game::FlipAffineBuffer()`. Advance gameplay through `World::Tick` at one tic per two refreshes. Keep the audio listener after rendering and before the flip on audio builds. Start resets Doorway. In play L sprints, R aims and B + Left or Right turns manually. In inspection L/R retain vertical movement.
- Doorway is the sole product map. Keep one BSP-authored YZ profile, shared geometry and ordered logical X layers in `bsp::MapData`. See [architecture](docs/architecture.md).
- `World::Render` produces 160 visible rows. Preserve the POD sizes and offsets in `game/render/Frame.hpp`. BG2 is front, BG3 optional back. Windows select spans. Keep build and display pages coherent. HBlank publishes slot `vcount + 1`.
- Preserve [GBA constraints](docs/gba.md). No heap, exceptions, RTTI, iostreams, floating-point runtime, 64-bit compiler helpers or dynamic project initialization. Use `math/Fp.hpp`, `math/Angle.hpp`, `math/division.hpp` and `math/trig.hpp`.
- Use `register.hpp` and `system/GBA.hpp` for MMIO and 16-bit VRAM stores. Keep scanline-critical symbols in their audited sections with the established IWRAM and EWRAM annotations. Update and pass the link audit when relocating symbols.

## Content

Read the [character sprite guide](docs/sprite-art.md) before designing, rendering or reviewing character animation. Approve each complete silhouette at play size before planning reuse. Edit equipped character masters and contact guides only in `gfx/lava-castle/characters/`. Select reduced beats in `assets/profiles/multiboot.json`. Both packs consume the same derived drawings in `build/characters/`. Run `make character-test` to verify source propagation and decoding.

Author `maps/doorway.json`, `maps/surfaces.json`, `maps/actors.json`, `maps/dressing.json`, `assets/catalog.json` and the indexed sheets under `gfx/lava-castle/`. Keep multiboot reductions in `assets/profiles/multiboot.json`. Preserve transparent index zero, material bounds, texel density and layer widths. Keep Python validation strict and retain the generated `bsp::validateMap` assertion.

Run `make generate` after authoring or generator changes. Never hand-edit `game/generated/`. Commit all regenerated maps, atlas, sheets, palette, analysis, headers and viewer definitions together. Keep derived target outputs out of Git. Compare the packs with `make asset-report` and `make asset-compare`. See [maps](docs/maps.md).

## Verification

The Makefile is authoritative. Validate the narrow path first. Test observable contracts in `tests/renderer_tests.cpp`, `tests/math_tests.cpp` and `tests/register_tests.cpp`. Remove superseded paths. Use [testing](docs/testing.md) for prerequisites, profiling and exact regression commands.

```sh
make check
python3 -m tools.test_profiles --render
make main.gba check-gba-link
make shop-mgba
make main-sdl.exe
make viewer-test viewer
make play-test
make test-cartridge
make test-multiboot
make test-parity
```

- Preserve the [audio reserves](docs/gba.md#audio-reserves) in the silent cartridge control and Longplay. The link audit checks both RAM budgets. `make shop-mgba` checks cycle headroom with a separate timing probe. Keep the full-route release cadence check separate from cycle measurements.
- Keep Wasm on the production core and shared software sampler. Inspect UI changes in a real browser over HTTP using the [viewer instructions](README.md).
- For GBA-visible changes use the mGBA configuration under `.omp/skills/mgba-development/` and scenarios under `.omp/scenarios/`. Regenerate addresses after ELF layout changes with `python3 tools/generate_mgba_scenarios.py --elf main.elf`. Inspect captures before updating golden hashes. Keep the skill's `work/` directory untracked.
- For rendering changes restore the default Spectrum ROM and ELF, then run `python3 tools/regression.py --host` and `python3 tools/regression.py --gba --stress`. Inspect the rendered result.
