# Portal renderer measurements at `ab1d193`

Historical results for the four-room Doorway fixture. For the current Last Copy targets see [verification](testing.md).

These figures predate the [memory optimization pass](memory-results.md).

Doorway remains the only product map. The comparison uses the generalized engine at `394c85f` and the same art, camera paths and sprite population. All timing below comes from mGBA. Physical hardware remains untested. See [verification](testing.md) for the commands.

## Doorway

The host pixel and sprite hashes, four GBA captures and all 504 benchmark pose outputs matched. The release build published at 29.86 FPS on the level, strafe, narrow and wide routes. Pitch kept its previous 29.03 FPS with ten three-refresh intervals. The [frozen regression checks](../tests/baseline/doorway.json) passed without changing their thresholds or images.

| Measurement | 394c85f | Extended engine | Change |
| --- | ---: | ---: | ---: |
| Median render cycles | 250,479 | 252,888 | +0.96% |
| 95th percentile | 608,625 | 612,880 | +0.70% |
| Maximum | 1,125,333 | 1,094,869 | −2.71% |
| Renders over 561,792 cycles | 41/504 | 43/504 | +2 |
| Late intervals on 96 stress paths | 635 | 646 | +11 |
| Release image in bytes | 111,328 | 112,352 | +1,024 |
| EWRAM used in bytes | 254,320 | 255,344 | +1,024 |
| Peak IWRAM in bytes | 28,416 | 28,424 | +8 |

The stress run recorded 19,884 two-refresh intervals, 626 of three, 14 of four and 6 of five. The longest pause stayed at five refreshes. Release headroom is 6,800 bytes of EWRAM and 248 bytes below the project's 28 KiB IWRAM ceiling. The image already occupies part of EWRAM. Do not add those two costs together.

## Disposable levels

Run `python3 -m tools.profile_graphs` to build and audit each release and instrumented ROM. The script saves screenshots and a JSON report in `build/graphs/`. Each release build sustained 29.86 FPS on the sampled forward, strafe and pitch routes from spawn. After 110 warmup refreshes, the forward replay lasts 300 refreshes and each other replay lasts 288. These short routes exercise play near the entrance. The separate instrumented sweep covers every room.

| Layout | Median cycles | 95th percentile | Maximum | Over budget | Release EWRAM bytes | Peak IWRAM bytes |
| --- | ---: | ---: | ---: | ---: | ---: | ---: |
| 8 rooms in sequence | 300,040 | 386,599 | 414,876 | 0/432 | 204,160 | 28,140 |
| 4 rooms with a fork and merge | 330,496 | 485,325 | 539,489 | 0/216 | 183,488 | 27,720 |
| 5 rooms with a fork behind a gate | 360,069 | 562,756 | 628,472 | 14/270 | 197,664 | 28,292 |
| 16 rooms in sequence | 309,594 | 385,478 | 427,314 | 0/864 | 239,760 | 28,136 |

The sweep takes 54 samples at each chamber's midpoint in Z, combining two eye heights, three lateral positions, three pitches and three fields of view. Moving the eye between samples forces fresh portal rows. Rotating in place can reuse completed rows on each page. No sample reported a wrong sector, rejected hit or composition conflict.

Two refreshes give 561,792 cycles for the whole update. The cycle tables measure rendering alone. Even a render below that threshold can leave too little time for simulation, interrupts and transfers. The recessed fork is the most expensive test because it exposes both arms and a shared room through the same gate. Its worst fresh render exceeds the entire budget by 66,680 cycles.

The 16-room test uses 24-texel faces, 8×16 openings, a shared pair of side textures and repeated lighting. Elevation changes block long sightlines. The fixture demonstrates the sector index limit with economical art and sparse props. Doorway's art and actor costs leave much less room for expansion. Recheck the [map constraints](maps.md), link audit and both timing tests for each new layout.
