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

Each material in `maps/demo-assets.json` selects `ambient` for the walls and risers or `horizontal` for floors and ceilings. The compiler rejects an unknown or missing group.

## Distance response

The shared parameters in `game/Lighting.hpp` give the following target, where d is forward camera depth and L is sector light.

    t = min(d / 16, 1)
    target = min(31, round((L + 5) * (1 - t) + 0.875 * L * t) + boost)

The horizontal group adds three levels to both floors and ceilings. All other receivers use zero boost. At distance the four rooms have wall levels 21, 9, 25 and 12. A portal never resets the depth used by the ray projection.

## BG palette and publication

The 15 nonzero source indices occupy the low nibble. The upper nibble selects a resident bank. `game/VistaPalette.hpp` shades each RGB555 channel at the selected level.

| Banks | Usage |
| --- | --- |
| 1–4 | Distant A–D wall shades for software portals |
| 5–8 | A–D near wall shades |
| 9–12 | A–D near floor and ceiling shades |
| 13–14 | Distant C and D floors and ceilings |

Transparent texels remain zero. For live surfaces the row builder converts the target into the nearest sixteenth of attenuation relative to that bank's near level. BLDCNT can select either layer or both, but BLDY is shared. The larger loss wins and both layers receive it when the smaller loss exceeds half the larger one. Otherwise only the darker target receives attenuation. This can make a live surface shift slightly when the other layer changes. Prelit software views always opt out.

At VBlank the publisher programs row zero. HBlank DMA0 carries the affine registers, DMA1 the two background control words, DMA2 the blend registers and DMA3 the window registers. Dirty-row comparison includes the sector and character block. The software compositor selects the same block, resolves transparency and priorities, then applies the effect to the sampled BG.

## Objects

OBJ banks 0–7 store the castle colors at levels 8, 11, 14, 17, 20, 23, 26 and 30. The wall renderer estimates depth at the horizontal midpoint of each strip using the same reciprocal table as the projection. An entire strip uses one bank. The joined B/C strip inherits B's lighting, so C's side can appear darker than its gate. Banks 8–15 hold eight actor shades. Actors use center depth with a face offset for the box.

## Checks

`make check` checks indexed transparency, source reconstruction, block selection, row invalidation and the composed output. The Doorway and portal mGBA scenarios exercise layer handoffs and the actual HBlank register streams.
