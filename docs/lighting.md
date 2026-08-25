# Surface lighting

## Invariant

Intended light belongs to an authored sector and the surface being rendered. It does not belong to a hardware background.

The renderer still uses BG2 as the front BSP depth and BG3 as the back BSP depth. Those are publication slots: a surface may move between them as the camera crosses a portal without changing its authored lighting. Window masks and transparent palette index 0 decide which sampled depth is visible at each pixel.

## Authoring reference

Every sector in `maps/doorway.json` requires a `light_level` property. It must be a JSON integer from 0 through 31:

- `0`: darkest; every RGB555 channel shades to zero.
- `31`: the source palette color.
- Larger values are brighter.
- There is no default. Missing values, booleans, fractions, and values outside `[0, 31]` fail map compilation.

The fixture uses:

| Sector | Canonical ID | `light_level` |
| --- | ---: | ---: |
| A | 0 | 24 |
| B | 1 | 10 |
| C | 2 | 28 |
| D | 3 | 14 |

Every material rectangle in `maps/demo-assets.json` requires a `lighting` property. The closed set is:

- `ambient`: publish the sector level unchanged. Used by `wall` and `doorway`.
- `horizontal`: apply the scanline-distance response below. Used by `floor`, including ceiling and floor surfaces.

There is no material default. Unknown or missing response names fail compilation. `tools/compile_map.py` owns the stable mapping `horizontal = 0`, `ambient = 1`; generated C++ constants are statically checked against `bsp::LightingGroup`.

## Horizontal response

The projection basis determines a pitch-adjusted horizon:

```text
horizonRow = clamp(80 + round(baseY / upY), 0, 159)
distanceBoost = min(8, abs(row - horizonRow) / 10)
```

Integer division in `distanceBoost` creates deterministic 10-row brightness bands. Horizontal surfaces publish:

```text
min(31, sector.light_level + distanceBoost)
```

Ambient surfaces publish `sector.light_level` without adjustment. Rows above and below the horizon use the same absolute-distance rule, so floors and ceilings brighten symmetrically away from the pitched horizon. The renderer performs no temporal, spatial, or ordered dithering.

At the B-to-C doorway, an ambient scanline can publish B at level 10 on BG2 and C at level 28 on BG3. The shared ambient palette range is loaded at level 28. The row effect targets BG2 with `BLDCNT = 0x00c4` and uses the generated residual `BLDY` coefficient to approximate level 10. Crossing into C can move C from BG3 to BG2, but its intended level remains 28.

## Build-time palette and tile allocation

`tools/generate_demo_assets.py` derives ownership from each validated material rectangle in the 128×128 affine tilemap:

1. Collect the source tiles and nonzero source palette indices referenced by each material.
2. Allocate colors by `(source palette index, lighting group)`. Palette index 0 remains globally transparent. Groups are contiguous in enum order; source indices are ascending within each group.
3. Remap each tile for the group using it. A source tile used by two groups gets two variants when the palette remaps differ. Identical remapped 64-byte tiles are deduplicated.
4. Rewrite tilemap entries to the remapped tile IDs.

The checked-in fixture allocates horizontal colors at indices 1–4 and ambient colors at indices 5–11. Generation fails above 255 nontransparent colors, 256 affine tiles, or the existing 128×128 tilemap.

For each nontransparent RGB555 color, generation builds 32 shade levels. Each five-bit channel uses:

```text
round(channel * lightLevel / 31)
```

Level 0 is black; level 31 is the source color. Index 0 stays transparent at every level.

The generator also builds `residualEffect[group][brightLevel][darkLevel]`. For `brightLevel >= darkLevel`, it searches `BLDY` coefficients 0 through 16 using the GBA's truncating brightness-decrease formula. Selection minimizes, in order:

1. maximum RGB5 channel error;
2. total channel error over the group;
3. coefficient value.

Equal levels select zero. Generation rejects the current assets if any selected result exceeds one RGB5 channel step from the direct dark-level shade.

## Runtime path

1. `rasterizeView()` projects the current sector's generated, ordered boundary and follows contiguous nearest-surface runs, publishing at most two depths per scanline.
2. A successful surface publication captures the pre-portal sector, then writes the surface group and computed light level into the matching `LightingLine.front` or `.back` entry.
3. `World::Render()` resolves window overlap. If composition hides BG3, it also invalidates the back lighting entry.
4. `buildLightingOutput()` initializes all palette groups to level 31, then emits one `PaletteLine` and one `EffectLine` per row:
   - one visible depth: load its group at its requested level, no effect;
   - different groups: load each disjoint range at its own level, no effect;
   - same group and level: load the range once, no effect;
   - same group at different levels: load the brighter range and target the darker depth with the generated residual coefficient.
5. Frame start writes row 0 directly. HBlank DMA streams rows 1–160:
   - DMA0: 16 affine halfwords;
   - DMA1: 11 palette halfwords;
   - DMA2: 3 effect halfwords beginning at `BLDCNT`;
   - DMA3: 5 window halfwords.
6. SDL and the Wasm viewer use the same palette row and `EffectLine`. After window and transparency resolution, `applyLightingEffect()` darkens only a sampled layer selected by that row's `BLDCNT` target bit.

The four streams transfer 35 EWRAM halfwords per HBlank: 140 nominal transfer cycles against the 272-cycle HBlank budget. `make check-gba-link` remains the shipping audit for placement and IRQ overhead.

## Limits and tuning

- One intended light level is published per BSP depth per scanline.
- Two visible levels from one lighting group require one bright palette range plus one hardware residual effect.
- Residual matching is bounded to one RGB555 channel step for the current groups.
- Lighting varies by scanline, not from left to right within a scanline.
- There is no dithering.
- DMA2 is consumed by the effect stream. GBA Direct Sound FIFO use would conflict and requires a renderer/audio DMA redesign.
- New responses such as emissive or fullbright require an explicit authored, generated, and runtime contract. Do not encode them as undocumented group values.

## Verification

Run:

```bash
make generate
make check
make main.gba
make check-gba-link
make viewer-test
make viewer
python3 tools/generate_mgba_scenarios.py --elf main.elf
python3 tools/bsp-viewer/serve.py --map maps/doorway.json --assets maps/demo-assets.json
```

Visual acceptance requires all of the following:

- B looking toward C: the current room is darker, C through the doorway is brighter, and BG2 receives the residual effect where both ambient depths share a row.
- A looking toward B and C looking toward D: the far room is darker and BG3 receives the residual effect.
- Crossing B-to-C: the same C surface keeps the same intended RGB555 result when it moves from BG3 to BG2, allowing only the documented one-channel-step residual error.
- Doorway palette index 0 continues to reveal the back depth without applying the front depth's effect.
- Pitch moves the center of the horizontal bands with the projected horizon; levels remain monotonic away from it and stable across repeated renders.
- mGBA reports DMA2 HBlank transfers of three halfwords to `0x04000050`, with no scanline or window tearing.

Inspect generated screenshots before changing a scenario hash. Regenerate scenario addresses from `main.elf`; do not hand-edit stale diagnostic addresses or accept a new golden hash without reviewing the frame.
