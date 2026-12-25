# Phase 4 · Facing walls

The production shop now uses the 64×64 Runner. This opt-in build also changes the arch, shutter, terminal shelving and cover counters. Both sides of the comparison use the same Runner, map, lighting, camera and input sequence. The wall layer still samples 120×80 points on the 240×160 display. The texture dimensions below describe source art.

![Matched mGBA stockroom, shutter and cover views](comparison.png)

The closest shelves show individual case spines, labels and return slots. Dark slats distinguish the shutter from the shelving on either side. The distant shelves are busier, especially during lateral motion. The 384×128 size is useful close up. I would keep the trial separate until the motion and remaining level budget are acceptable.

## How it fits

[The trial compiler](compile.py) draws indexed panels with the shop palette. It derives both openings from Doorway and shares columns across the three faces. The 384×128 near panels have four times the horizontal density and twice the vertical density of the original 96×64 panels. Each counter period uses 128×32 visible texels, previously 32×8. The unused rows pad the column for clipping at the bottom. Side elevations retain both existing 64-row bands.

Each facing table has 384 near offsets followed by 192 offsets into a 2×2 box-filtered RGB555 mip. Below eight wall samples per world unit the sampler uses the 192×64 mip. A native diagnostic count before sprite composition found 245,654 of 916,921 facing samples used the near artwork in Handicam combat, and 966,009 of 1,427,776 on the longer stockroom strafe route. The close stockroom view used the near level for all 6,120 facing samples. These counts exclude the side elevations and counters.

The compiler found 59 distinct 128-row columns (7,552 bytes). The facing mips add 2,944 bytes, counters 512 and both side bands 18,560. Bit zero of each aligned offset selects the seven-bit row lookup. The ARM loop uses an immediate shift for either size. Both kernels run in the audited turn overlay. There are no new frame uploads, OAM entries or reserved VRAM tiles. Both builds wrote identical player byte counts on every measured tic, totaling 174,176 bytes per camera replay with a 2,048-byte maximum.

I also tested reading the wall columns directly from free BG character memory. It fit but the timer reached about 678,000 cycles in the opening view and frames took three refreshes. The final trial decodes to EWRAM at boot.

## Multiboot budget

The comparison uses the current production and trial builds with the same shared sampler. The sampler refactor reduced the production payload by 192 bytes from the player adoption commit `764c270`. Generated trial assets live under `build/wall-detail/atlas`. The normal build keeps its existing panels.

| Bytes | Production | Trial | Change |
| --- | ---: | ---: | ---: |
| Decoded wall columns | 28,352 | 29,568 | +1,216 |
| Column offsets | 1,792 | 4,736 | +2,944 |
| Turn code | 10,608 | 10,956 | +348 |
| Packed boot graphics | 23,702 | 23,462 | −240 |
| Multiboot payload | 172,628 | 175,920 | +3,292 |
| Padded file | 172,640 | 175,920 | +3,280 |
| Zero-fill | 58,336 | 59,556 | +1,220 |
| Live EWRAM including payload | 230,964 | 235,476 | +4,512 |
| Free EWRAM | 31,180 | 26,668 | −4,512 |
| Free after 24,576 audio bytes | 6,604 | 2,092 | −4,512 |
| Peak IWRAM | 28,592 | 28,592 | 0 |

The boot graphics share 36,412 bytes with live pages. A smaller compressed stream leaves more boot space but does not reduce the transmitted union. The trial timer build leaves 1,276 bytes above the same audio reserve. The audio allowance covers memory only. No mixer ran during these measurements.

## Timing and verification

mGBA 0.10.5 first published at refresh 19. Each camera mode held two refreshes per frame (29.86 FPS) over 2,749 release intervals, counting the full clear once. The 96-path stress suite measured 20,884 more two-refresh intervals. Preparation uses a separate instrumented build. Peak published OBJ use remained 52 entries and 1,150 of 1,210 row cycles.

| Preparation cycles | Production | Trial |
| --- | ---: | ---: |
| Handicam combat median | 458,752 | 459,392 |
| Handicam combat p95 | 489,536 | 489,856 |
| Handicam overall peak | 532,160 | 532,864 |
| Steady overall peak | 530,432 | 531,008 |
| Handicam turn interior peak | 468,608 | 469,824 |
| Steady turn interior peak | 466,816 | 468,096 |

The highest measured preparation cost leaves 28,928 cycles in the two-refresh period for remaining work, including publication. These are emulator results. Physical hardware and cable transfer have not been measured.

Both camera modes passed the native sanitizer replays. Wasm matched 712 native combat frames. The round trip matched 560 mGBA frames at RGB555 precision, including paired scenery and actors in 72 turn interiors. The matched comparison checked 712 combat and 326 Free Run frames on each build. A pre-existing guard facing discrepancy at Steady tic 194 remains confined to the same 457 pixels. The comparison checks each disagreement position and at least one unchanged color there, allowing the exposed wall color to change.

## Reproduce

Use the [production toolchain](../../docs/testing.md) from the repository root. The video step needs FFmpeg with drawtext and Fontconfig.

```sh
make generate
make main.gba check-gba-link
make -f trials/wall-detail/Makefile -j8 profile stress parity compare
make -f trials/wall-detail/Makefile verify
sh trials/wall-detail/review.sh
```

The isolated outputs under `build/wall-detail/` include `release/main.gba`, `build/shop/LastCopy.html`, `comparison.png`, `comparison.mp4` and a performance report for each camera. The 682-frame movie shows a full sprint and strafe followed by the combat clear. The still uses Free Run tics 206 and 124 and combat tic 282.
