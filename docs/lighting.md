# Surface lighting

Lighting follows a surface's authored sector when the surface changes background slots. Doorway uses levels 24, 10, 28 and 14 for A through D. Every sector requires an integer `light_level` from 0 to 31. Generated wall and riser materials use `ambient`. Floors and ceilings use `horizontal`.

## Response

[Lighting.hpp](../game/render/Lighting.hpp) measures forward camera depth continuously through portals. For sector level L and depth d in world units, the current curve is

```text
t      = clamp(d / 16, 0, 1)
peak   = min(31, L + 9)
level  = min(31, round(peak × (1 − t) + L × 10/16 × t) + boost)
```

Horizontal surfaces add three levels. Other receivers add zero. To change the near boost, far fraction or seven wall shades, edit [the generator](../tools/generate_demo_assets.py) and run `make generate`. It also fits the joined wall palette.

| Wall | Near | 8 units | 16 units and beyond |
| --- | ---: | ---: | ---: |
| A | 31 | 23 | 15 |
| B | 19 | 13 | 6 |
| C | 31 | 24 | 18 |
| D | 23 | 16 | 9 |

## Backgrounds

Transparent texels remain zero. The low nibble of an opaque pixel selects a source color and the high nibble selects a bank.

| Banks | Use |
| --- | --- |
| 1 and 15 | A and B riser trim |
| 2–4 | Distant B–D walls in the software aperture |
| 5–7 | A–C gates, updated at VBlank |
| 8 | D end wall |
| 9–12 | Near A–D floors and ceilings |
| 13–14 | Distant C and D floors and ceilings |

[Lighting.iwram.cpp](../game/render/Lighting.iwram.cpp) resolves one hardware darkening amount per row. The larger loss wins. The other surface receives that loss only if its own exceeds half the larger amount. Prelit aperture pixels opt out.

Each foreground gate has one palette per frame so changes behind the gate cannot stripe it. At nonzero pitch, the last visible gate row supplies the representative shade. The rear lintel keeps its near palette with row attenuation. Separate trim copies allow steps and gates to shade independently.

## Objects

Ordinary wall strips use midpoint depth to choose one of levels 6, 9, 12, 15, 18, 23 and 29 in OBJ banks 1–7. Bank 0 combines B's surround with C's brighter walls. The compiler merges colors using frequency-weighted squared RGB555 error.

Banks 8–15 carry actor shades with minimum brightness for selected accents. Shadow ellipses use zero OBJ color contribution and BG2 or BG3 as the second blend target. Their background coefficient starts at 10/16 and includes row falloff because alpha replaces brightness on that pixel. The software sampler mirrors the RGB555 arithmetic.
