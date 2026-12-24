# Surface lighting

## Invariant

Lighting follows the authored sector and surface through hardware layer changes.

The renderer still uses BG2 as the front BSP depth and BG3 as the back BSP depth. Those are publication slots: a surface may move between them as the camera crosses a portal without changing its authored lighting. Window masks and transparent palette index 0 decide which sampled depth is visible at each pixel.

## Authoring reference

Every sector in `maps/doorway.json` requires an integer `light_level` from 0 through 31.

- `0`: zero ambient light at distance, with the same near boost as other sectors.
- `31`: the source palette color.
- Larger values are brighter.
- There is no default. Missing values, booleans, fractions, and values outside `[0, 31]` fail map compilation.

Doorway uses four sector levels.

| Sector | Canonical ID | `light_level` |
| --- | ---: | ---: |
| A | 0 | 24 |
| B | 1 | 10 |
| C | 2 | 28 |
| D | 3 | 14 |

Each material in `maps/demo-assets.json` selects `ambient` for the walls and risers or `horizontal` for floors and ceilings. The compiler rejects an unknown or missing group.

## Distance response

Set `NEAR_BOOST`, `FAR_SIXTEENTHS` and the seven wall shades in `tools/generate_demo_assets.py`, then run `make generate`. The generated constants feed both the shared lighting code and the offline fit for joined OBJ strips. Forward camera depth d continues across portals.

    t = min(d / 16, 1)
    peak = min(31, L + 9)
    target = min(31, round(peak * (1 - t) + L * 10/16 * t) + boost)

Floors and ceilings add three levels. Other receivers add zero. Clamping the peak before interpolation prevents a long plateau in bright rooms.

| Wall | Near | 8 units | 16 units and beyond |
| --- | ---: | ---: | ---: |
| A | 31 | 23 | 15 |
| B | 19 | 13 | 6 |
| C | 31 | 24 | 18 |
| D | 23 | 16 | 9 |

## BG palette and publication

The 15 nonzero source indices occupy the low nibble. The upper nibble selects a bank. Transparent texels remain zero.

| Banks | Use |
| --- | --- |
| 1 and 15 | A and B riser trim, starting at near brightness |
| 2–4 | Distant B–D walls for software portals |
| 5–7 | A–C gate palettes updated during VBlank |
| 8 | D end wall |
| 9–12 | A–D near floor and ceiling shades |
| 13–14 | Distant C and D floors and ceilings |

BG2 and BG3 share one hardware darkening amount per row. A stronger falloff made the previous compromise visible as horizontal stripes across the gate whenever the background behind it changed. Each foreground gate now selects a 16-color palette once per frame. At level pitch the whole gate has the same depth. At nonzero pitch the last visible gate row supplies a representative shade. A rear lintel retains its near palette with row attenuation.

The lower 16 texels of A and B gates also appear on steps. A 20-tile copy at V 368–383 uses fixed banks so those steps can shade independently. This leaves BLDY available for the surfaces behind the gate. For two ordinary surfaces, the larger loss wins and the smaller loss is applied only if it exceeds half that amount. Software portal pixels always opt out.

VBlank updates 48 palette halfwords from the published gate levels and programs row zero. The palette frame uses three formerly reserved bytes. The HBlank streams and POD sizes are unchanged. SDL and Wasm use the same RGB555 table.

## Objects

Ordinary wall strips choose the nearest of levels 6, 9, 12, 15, 18, 23 and 29 in OBJ banks 1–7 using midpoint depth. Bank 0 fits both B's dim surround at level 6 and C's brighter sidewalls at level 18 into 15 opaque colors. The asset compiler merges colors by the smallest increase in frequency-weighted squared RGB555 error. The low nibble retains the ordinary index and the high nibble selects the joined palette. Banks 8–15 hold eight actor shades.

Actors select banks 8–15 using sector light and projected depth. The compiler puts a lower bound on brightness for the ember, visor and spectral accent colors. Optional floor shadows use a semi-transparent ellipse scaled to the projected opaque sprite width, with zero OBJ contribution and BG2 and BG3 as second targets. The background coefficient starts at 10/16 and includes row falloff because the hardware alpha operation replaces brightness on that pixel. The shared software sampler uses the same RGB555 arithmetic.

## Checks

`make check` checks indexed transparency, source reconstruction, block selection, row invalidation and the composed output. The Doorway and portal mGBA scenarios exercise layer handoffs and the actual HBlank register streams.
