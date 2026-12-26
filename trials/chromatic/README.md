# Spectrum

Spectrum combines Chromatic lighting, the Streetlife level and Armature sprite compression. The folded view draws opaque walls, lintels, rails and counter tops as 8bpp OBJ tiles. Start the game and walk into the laundry corner, then turn towards the market. Opposite side walls pick up cool skylight and warm spill. The tint follows each surface through strafes and reversals. The original lamp transitions still change the whole scene. Cyan and warm signs retain their ink families on every orientation.

Each pixel selects a palette entry independently. This avoids a fixed boundary between neighboring 64-pixel screen rectangles. The source art, ten light grades, mip filters, ray grid, 120 × 80 output samples, guard clipping, runner repair and BG floor resolution are unchanged. Free inspection retains its original 4bpp wall strips.

The [Groundwork palette](../../tools/shop_lighting.py) supplies the muted steel and lamp colors. Side walls use RGB gains of (14, 16, 19) or (20, 16, 14) in sixteenths. The fish seller uses the front-facing light grade at the stall and writes only visible sample bytes into the wall tiles. Both poses use the same aperture test. Actor inks 4, 5, 13 and 14 pick up [local reflections](../../game/render/ReflectedLight.hpp) before the damage wash.

## Hardware layout

All sizes below count 32-byte OBJ units. An 8bpp tile consumes two units, starting on an even index.

| Units | Use |
| --- | --- |
| 0–255 | Guards |
| 256–383 | Two 64-tile runner banks |
| 384–415 | Legacy poses including inspection cover at 400 |
| 416–457 | All three shadow sizes |
| 458–761 | 304 units for walls |
| 762–953 | 192 units for fragments with a full wall page |
| 954–1021 | HUD |
| 1022–1023 | Free |

A direct conversion of the old twelve 32 × 32 source squares needs 384 units. Together with the old 570 boot units, fragments and HUD that would require 1,214 of the available 1,024 units. The compiler retains all state selectors while dropping seven unused 32 × 32 legacy images after cover from the boot stream. Gameplay obtains those poses from the complete runner atlas. Generation checks that the inspection states can only access resident art.

The [wall writer](../../system/TurnTiles.hpp) transposes each ray into a row of each tile. In the two full bands just three of the rightmost square's four tile rows reach the display, saving eight units per band. In the bottom band only the first two tile columns of each square can be seen. Two adjacent squares share one 4 × 4 tile array with origins two tiles apart. The three bands use 120 + 120 + 64 units, including four units of unused padding. Packing retains the same 12 OAM entries, one affine matrix and four doubled sprites per scanline, or 552 of 1,210 cycles. A full wall upload is 9,728 bytes per publication, up from 6,144. The two live pages add 7,168 bytes of EWRAM.

OBJ palette bank 0 holds the HUD and laser, bank 1 supplies contacts and banks 11–15 hold the actor grades. Banks 2–10 provide three groups of 48 entries. Each group has 25 steel shades, two 11-step neon ramps and a spare slot. Index zero reveals the plane. [ShopLamps](../../game/render/VistaPalette.hpp) bakes all lamp and damage states. Video publication updates the nine banks on a change and restores the inspector colors on exit. The software sampler reads the same table. A 320-byte stack copy during the wall pass keeps side lookups in fast memory without adding resident IWRAM.

The Armature dictionary keeps unreflected close-up shoulder tiles in native 4bpp. This costs 8,976 cartridge bytes over the version that compressed sparse shoulder tiles. It prevents missed publications during the rapid aim change in `laser/gallery`. The GBA wall writer loops over five groups of sixteen samples to keep the turn overlay within the IWRAM budget.

## Reproduction

Run from the repository root.

```sh
make generate
make main.gba check-gba-link
make BENCHMARK=1 build/gba-bench-cart/main.gba
python3 tools/check_routes.py wayfinding/avenue manual/turnwalk laser/gallery sight/rifle
make shop-mgba
```

The audio cartridge measures 865,488 bytes with 207,060 bytes live EWRAM and 28,636 bytes peak IWRAM. The silent control leaves 31,428 EWRAM bytes and 36 IWRAM bytes after the audio reserve. These are link measurements. The cycle measurements below use mGBA.

| Route | Audio release intervals at two refreshes | Peak cycles in separate timing ROM | Peak OBJ row | Peak entries |
| --- | ---: | ---: | ---: | ---: |
| wayfinding/avenue | 838 | 527,104 | 1,142 | 53 |
| manual/turnwalk | 2,254 | 532,672 | 1,166 | 70 |
| laser/gallery | 395 | 533,696 | 1,182 | 81 |
| sight/rifle | 183 | 517,632 | 1,068 | 77 |

The renderer test writes a known pattern across all twelve squares and samples every output pixel at four lamp settings and three damage levels. It also checks the final tread row, shadow tile origins, actor admission and the footprint of the fish seller when ducking. Release captures appear under `build/replays/cart/`.
