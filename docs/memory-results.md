# Doorway memory and performance

Historical results for the four-room Doorway fixture. For the current Last Copy targets see [verification](testing.md).

The comparison starts at `ab1d193` on the same product map, artwork, sprites and camera routes. Measurements use devkitARM builds and mGBA. Physical hardware and a cable transfer remain untested. See [verification](testing.md) for commands and [GBA memory](gba.md) for buffer lifetimes.

## Release footprint

| Bytes | Before | After | Saved |
| --- | ---: | ---: | ---: |
| EWRAM occupied | 255,344 | 184,000 | 71,344 |
| IWRAM peak | 28,424 | 27,044 | 1,380 |
| Padded multiboot file | 112,352 | 110,576 | 1,776 |

The release has 78,144 bytes free in EWRAM and 1,628 bytes below the 28 KiB IWRAM ceiling. The payload occupies 110,564 bytes and zero-fill takes 73,436. The 12 file-padding bytes are included in the transfer size. The resident IWRAM code uses 14,468 bytes, with geometry and sprite overlays of 12,396 and 12,188 respectively. The peak includes resident data and alignment. The division-trace build peaks at 27,224 bytes.

The largest saving came from reusing startup graphics storage for live frame pages. This step alone reduced release EWRAM by 35,520 bytes. Packing sidewalls, trimming jambs and sharing flat storage reduced the CPU texture allocation from 77,824 to 53,248 bytes. Sharing fragment staging removed another 6,144 bytes from the live page requirement. These allocation changes overlap. Use the linked totals above for planning.

The remaining changes remove unused authoring tables, size projection storage from compiled boundaries, keep palette history inside each page, use stateless register access and rebalance the code overlays. The GBA still has 128 OAM entries, 32 matrices, 1,210 OBJ cycles per row and 32 KiB of OBJ tiles. The current art and stream reservations leave 6,848 OBJ tile bytes. BG blocks 0 through 3 have 80, 20, 7 and 67 free tiles respectively. Those are separate budgets. Additional EWRAM cannot buy more scanline time or more tiles in a full character block.

## Doorway validation

The host pixel and sprite probes matched. The actor mask test checked 82,863 expected samples without loss or leakage. All four release captures, the benchmark image and all 504 geometry and lighting pose hashes matched. Regenerating the assets and building from a separate clean source tree reproduced the same release image. Three walk and Start reset cycles returned to the spawn sector.

| Measurement | Before | After |
| --- | ---: | ---: |
| Level, narrow, wide and strafe FPS | 29.86 | 29.86 |
| Pitch FPS | 29.03 | 29.03 |
| Median render cycles | 252,888 | 255,314 |
| 95th percentile | 612,880 | 616,858 |
| Maximum | 1,094,869 | 1,073,680 |
| Renders over 561,792 cycles | 43/504 | 47/504 |
| Late intervals on 96 stress paths | 646 | 667 |

Pitch retained ten three-refresh intervals. The stress histogram changed from 19,884 / 626 / 14 / 6 to 19,854 / 649 / 13 / 5 for gaps of two through five refreshes. Median and p95 rose 0.96% and 0.65%. The maximum fell 1.94%. The original acceptance thresholds and images were unchanged. The 30 FPS target is a two-refresh cadence. Some views still miss that deadline.

## Temporary maps

Run `python3 -m tools.profile_graphs` for six disposable builds. The release routes measure motion near spawn. The separate instrumented sweep changes the eye position and samples 54 poses per room. See the [earlier graph results](graph-results.md) for the original fixtures.

| Layout | EWRAM before → after | Padded bytes before → after | Peak IWRAM after | p95 cycles after | Over budget before → after |
| --- | ---: | ---: | ---: | ---: | ---: |
| 8 rooms | 204,160 → 142,704 | 81,456 → 107,184 | 26,952 | 377,043 | 0 → 0 of 432 |
| Fork and merge | 183,488 → 150,480 | 79,296 → 106,736 | 26,464 | 485,016 | 0 → 0 of 216 |
| Nested fork | 197,664 → 160,392 | 81,168 → 108,448 | 27,056 | 565,483 | 14 → 18 of 270 |
| 16 rooms | 239,760 → 144,560 | 89,200 → 112,064 | 26,984 | 378,785 | 0 → 0 of 864 |

All four layouts kept 29.86 FPS on the forward, strafe and pitch routes. The 16-room profile saved 95,200 EWRAM bytes using a bounded row cache and shared artwork. A cache miss reads the requested source row from BG tiles. Cold costs depend on camera motion and artwork. The nested fork's maximum rose from 628,472 to 641,530 cycles. The simple fork's maximum rose from 539,489 to 548,730. For these small-art fixtures, placing live pages in the initialized graphics union increases the transmitted file by 22,864 to 27,440 bytes. All fit multiboot.

## Sprite density

Two more temporary eight-room builds use indexed Doorway artwork and the same 32-slot pool. Both occupy 155,808 EWRAM bytes, peak at 26,984 IWRAM bytes and transfer 108,000 bytes. The spread case places four actors per room. The crowd puts sixteen across the deep entrance hall and distributes the rest among the other seven rooms.

| Layout | Forward FPS | Strafe FPS | Pitch FPS | Over budget across all rooms |
| --- | ---: | ---: | ---: | ---: |
| Spread | 29.86 | 29.86 | 29.86 | 117/432 |
| Crowd | 25.77 | 25.48 | 19.91 | 50/432 |

The spread entrance is inexpensive, but its later rooms put more large actors near the camera. Its full sweep peaked at 1,265,160 cycles. The crowd peaked at 974,640. The entrance routes alone cannot establish a safe population for every room.

| Spawn FOV | Spread admitted / dropped | Crowd admitted / dropped | Crowd peak OBJ cycles |
| --- | ---: | ---: | ---: |
| 30° | 8 / 0 | 7 / 12 | 1,206 |
| 60° | 8 / 0 | 13 / 6 | 1,208 |
| 90° | 7 / 0 | 15 / 4 | 1,200 |

Hidden objects do not count as drops. All drops in these three crowd views came from scanline pressure. The same crowd before the last sprite changes measured 19.98 FPS forward and admitted 7, 13 and 14 respectively. Intersecting the active portal rows earlier and allowing an exact single-tile retry improved the result. A larger retry could recover another actor at 90° but dropped one at 60° and cost more CPU time. The shipped retry is limited to 8×8.

Keep Doorway as the only product map. For larger levels, reuse oriented elevations, check tinted tile counts and measure views where several actor silhouettes overlap. Test approaches to doors and pitched views as well as the spawn. The existing limit of 16 rooms and two live plus two software depths remains in effect.
