# Surface lighting

## Last Copy

The folded shop uses a shared distance curve. The Arcade starts at 28, the Gallery at 24 and the Stockroom at 20. Edit the sector levels and the two reaches in [Stage Designer](stage-designer.md#room-lighting). The [compiler](../tools/shop_lighting.py) builds the distance, wall ink and doorway tables at generation time.

At the center of an opening the rooms meet halfway (26 or 22). Transfer fades to zero at the solid jambs. The footprint widens with distance while the contribution falls smoothly to zero over 7 units into the Gallery and 5 into the Stockroom. The approach side blends over 2 units. A reach of zero disables both sides. The two apertures are specific to the folded layout.

The [lighting compiler](../tools/shop_lighting.py) samples the following curve every half unit and rounds gain to multiples of 1/128. Gain stays at 100% through 4 units, interpolates linearly between these points and stays at 38% beyond 32. The gentle first drop keeps the runner in a stable palette during camera bob.

| Forward depth in units | 4 | 5.5 | 8 | 12 | 18 | 24 | 32 |
| --- | ---: | ---: | ---: | ---: | ---: | ---: | ---: |
| Gain before quantization | 100% | 95% | 79% | 61% | 50% | 43% | 38% |

* Wall hits and actor feet sample the same [local light and forward depth](../game/render/RoomLighting.hpp). Market lighting starts at 22.5, 26, 29 or 27 depending on the stretch of aisle. Overhead strips lower it by up to 3 between lamps. The glass arcade, street and courtyard start at 31, 26.5 and 29.5, with shadows of up to 12 between lights. The Stockroom shortcut precomputes the same distance response outside the shutter spill.
* Walls use ten ink ramps and retain distinct cyan and warm highlights. Actor banks 11–15 use source shades 8, 9, 10, 12 and 14 to keep distant guards visible.
* Rail faces use their own room level. Their tops sample depth by row and keep opaque ink even at minimum light.
* Floor pools and ceiling lamps are painted into the [filtered plane tiles](../tools/shop_planes_art.py). Each [plane row](../game/render/ElbowRaster.hpp) takes the distance gain, rounded to a level out of 31. Hardware darkening is relative to the Gallery horizontal peak of 29. On flat ground the half-unit table visits every darkening step from 0 to 9 sixteenths. Slopes, risers and step edges have separate offsets. The skyline stays at full brightness.
* [Player contacts](../game/render/Contacts.cpp) follow the projected lower pose. The [art compiler](../tools/runner_art.py) measures stance and stride from the indexed sheets before either pack reduces the tiles. Both packs share 149 four-byte records. Cartridge adds 72 records for climbing and descending. The same view, direction and phase select the leg art and its footprint. Each stores a signed horizontal offset, a vertical inset and two radii in 64×64 source texels. Weapon changes share the lower pose. Cover reflections are baked once. Sprint length foreshortens as the runner turns toward the aisle.
* The renderer projects the support before weapon sway. Clearance shrinks the footprint in flight. The rail and the service ramp can use the same animation with different ground heights. A shoulder crop has no visible feet. Full-body aiming still casts a shadow when the contact intersects the screen.
* Floors and grades use the existing translucent 32×16 OBJ behind the scenery. Affine bounds can expand to 64×32. The 10/16 floor contribution includes the current row falloff. Actor edges and the HUD reserve their space first, followed by the player and then guards. Under pressure the player can use a smaller box or an ordinary resident mask. If no box fits, omit that contact.
* Rail tops and kitchen stairs are opaque OBJ scenery. Only the winning OBJ participates in alpha blending, so the renderer darkens the visible top samples on the build page after actor admission. This approximates translucency using the local palette. Cached stripes and vertical faces retain their original ink. Disabling contacts skips both drawing paths. The shadow diagnostic counts OBJ entries only.

### Wall and actor palettes

* **Spectrum** uses 8bpp wall samples. OBJ banks 2–10 provide three groups of 48 colors for front, cool and warm surfaces. Each group reserves 25 steel shades, two 11-step neon ramps and a spare entry. Orientation changes the steel tones while preserving the sign colors. Each pixel selects its own group, so a wall can change direction inside one OBJ.
* **Exposure** uses 4bpp wall samples. Position selects the light along a wall or partition. Opposite sides, front faces and returns have independent grades. The cartridge tables sample every quarter unit. Longplay averages four adjacent lighting values for each whole unit. Distance attenuation still applies.
* **Both** use [actor reflections](../game/render/ReflectedLight.hpp) on inks 4, 5, 13 and 14. These adjust the jacket and weapon highlights before the damage wash. The vendor uses the stall’s light and depth. [VistaPalette.hpp](../game/render/VistaPalette.hpp) supplies palette calculations shared by GBA video and the software sampler. Returning to free inspection restores the inspection palette.

Check both sides of the café corner, the guard against the market wall and the return past the tram. Use the [asset workflow](assets.md) to compare targets.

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

The compiler identifies gates by the forward boundary. A non-gate riser uses a static bank and row attenuation even when it maps a full texture. Risers in a room share the same peak. A compact chain has a bank per gate and per room's flats, plus distant shades and independent trim copies. The castle fixture uses the following allocation.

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
