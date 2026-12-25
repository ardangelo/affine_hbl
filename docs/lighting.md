# Surface lighting

## Last Copy

The folded shop uses **Moderate**. The Arcade starts at 28, the Gallery at 24 and the Stockroom at 20. Edit the sector levels and the two reaches in [Stage Designer](stage-designer.md#room-lighting). The [compiler](../tools/shop_lighting.py) builds lookup tables and shades the indexed floor and ceiling tiles at generation time.

At the center of an opening the rooms meet halfway (26 or 22). Transfer fades to zero at the solid jambs. The footprint widens with distance while the contribution falls smoothly to zero over 7 units into the Gallery and 5 into the Stockroom. The approach side blends over 2 units. A reach of zero disables both sides. The two apertures are specific to the folded layout.

| Forward depth in units | 4 | 8 | 12 | 18 | 24 | 32 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| Gain before quantization | 100% | 94% | 84% | 71% | 60% | 50% |

* Wall hits and actor feet sample the same room field and half-unit distance table. Walls use ten ink ramps. Actor banks 11–15 change in coarser steps. No animation or per-frame light search is involved.
* Rail faces use their own room level. Their tops sample depth by row and keep opaque ink even at minimum light.
* Floors and ceilings quantize the field to room and midpoint grades. The shared far bank has a 16-texel margin for reverse views. Ceiling slats repeat in pairs to fit 58 common tile IDs. Hardware darkening supplies the remaining depth response by row.
* Grounded actors receive 16×8 or 32×16 contact shadows behind the scenery when OBJ space and row cycles allow. The 10/16 floor contribution includes the current row falloff. Airborne actors skip the contact. A disabled shadow pass leaves the scenery and actor entries intact.
* The folded view swaps OBJ banks 10–15 with the inspection palette at page publication. The ordinary inspection renderer retains its material and palette rules.

## Castle reference profile

Lighting follows a surface's authored sector when the surface changes background slots. The castle fixture uses levels 24, 10, 28 and 14 for A through D. Every sector requires an integer `light_level` from 0 to 31. Generated wall and riser materials use `ambient`. Floors and ceilings use `horizontal`.

## Response

[Lighting.hpp](../game/render/Lighting.hpp) measures forward camera depth continuously through portals. For sector level L and depth d in world units, the castle uses this curve

```text
t      = clamp(d / 16, 0, 1)
peak   = min(31, L + 9)
level  = min(31, round(peak × (1 − t) + L × 10/16 × t) + boost)
```

Horizontal surfaces add three levels. Other receivers add zero. Edit the lighting section of [surfaces.json](../maps/surfaces.json) and run `make generate`. The fade distance is a power of two from 4 through 64. Near and horizontal boosts are 0–31, the far fraction and shadow weight are 0–16 sixteenths. `backdropRGB555` sets the clear color. `accentIndices` and `accentMinimum` protect selected actor colors.

| Wall | Near | 8 units | 16 units and beyond |
| --- | ---: | ---: | ---: |
| A | 31 | 23 | 15 |
| B | 19 | 13 | 6 |
| C | 31 | 24 | 18 |
| D | 23 | 16 | 9 |

## Backgrounds

Transparent texels remain zero. The low nibble of an opaque pixel selects a source color and the high nibble selects a bank.

The compiler identifies gates by the forward boundary. A non-gate riser uses a static bank and row attenuation even when it maps a full texture. Risers in a room share the same peak. A compact chain has a bank per gate and per room's flats, plus distant shades and independent trim copies. Doorway currently uses the following allocation.

| Banks | Use |
| --- | --- |
| 1 and 15 | A and B riser trim |
| 2–4 | Distant B–D walls in the software aperture |
| 5–7 | A–C gates, updated at VBlank |
| 8 | D end wall |
| 9–12 | Near A–D floors and ceilings |
| 13–14 | Distant C and D floors and ceilings |

[Lighting.iwram.cpp](../game/render/Lighting.iwram.cpp) resolves one hardware darkening amount per row. The larger loss wins. The other surface receives that loss only if its own exceeds half the larger amount. Prelit aperture pixels opt out.

Longer chains and forks keep the front on BG2 and use one dynamic bank for its gates. A split has one shared representative shade since both exits occupy the same plane. Static surrounds and distant chambers use generated banks. Equal light levels can share a bank unless adjacent software depths need distinct indices for actor clipping.

Each foreground gate has one palette per frame so changes behind the gate cannot stripe it. At nonzero pitch, the last visible gate row supplies the representative shade. The rear lintel keeps its near palette with row attenuation. Separate trim copies allow steps and gates to shade independently.

## Objects

OBJ bank zero holds a color fit for joined strips. Give `wallLevels` one to fourteen increasing levels. The compiler assigns them consecutive banks and distributes actor shades over the remaining banks.

In the castle ordinary wall strips use midpoint depth to choose one of levels 6, 9, 12, 15, 18, 23 and 29 in OBJ banks 1–7. Bank 0 combines B's surround with C's brighter walls. The compiler merges colors using frequency-weighted squared RGB555 error.

Banks 8–15 carry actor shades with minimum brightness for selected accents. Shadow ellipses use zero OBJ color contribution and BG2 or BG3 as the second blend target. Their background coefficient starts at 10/16 and includes row falloff because alpha replaces brightness on that pixel. The software sampler mirrors the RGB555 arithmetic.
