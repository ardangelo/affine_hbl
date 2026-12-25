# Phase 4 · Facing walls

The opt-in build keeps the 64×64 player, planted turns, original geometry and 120×80 wall raster on the 240×160 screen. Near art is 384×128 and the visible counter period is 128×32. Production still uses the 96×64 facing panels. Both columns below are **trial** builds at matching Handicam tics 30, 111 and 206.

![Previous and revised shelves in the Arcade, Gallery and Stockroom](comparison.png)

## Art and motion

The [shop elevation](shopfront.py) uses the existing opaque palette. A CRT, grouped cases, horizontal stacks, face-out covers, a return kiosk and a framed sunset replace the repeated cabinet. The three end walls arrange the bays differently. The sunset appears only in the Stockroom. The counter alternates two displays under a continuous cyan edge. The arch and shutter keep their bright jambs and the same openings.

The [compiler](compile.py) filters in RGB555, then selects the nearest opaque palette entry. The distant level is 96×64. A six-by-four weighted footprint averages fine detail before the four-by-two reduction. Sampling switches below eight samples per world unit on the wall layer, or 6.4 on the Stockroom end wall. The new distant art is intentionally softer. A hard distance threshold remains, so some changes in sharpness are still possible while approaching the wall.

The [motion probe](motion.py) compares matched Free Run crops above the player, below the HUD. It samples each wall pixel once and measures mean absolute change in 8-bit luma between consecutive frames. Smaller values mean less activity at fixed screen positions. This includes camera motion and contrast changes. It does not isolate aliasing.

| mGBA crop | Tics | Previous trial | Revised | Reduction |
| --- | ---: | ---: | ---: | ---: |
| Arcade | 18–35 | 28.05 | 10.87 | 61% |
| Gallery | 90–115 | 27.73 | 6.86 | 75% |
| Stockroom | 157–178 | 25.62 | 4.09 | 84% |

An alternate native build kept a 192×64 distance texture with the new layout. The smaller level showed less frame-to-frame change on all three approaches and needed 2,432 fewer decoded bytes plus 960 fewer bytes of offsets.

## Stockroom approach

On the sprint replay the Stockroom wall now sharpens at tic 179 instead of 184. The three distant motion windows above are unchanged from `cb266ad`. The near texture reaches 25% farther at a given focal length on this wall alone.

The runner can walk to within one body radius (0.5 units) of the shelves. The camera still settles 8.25 units from the wall at normal zoom. From 5.25 to 1.25 units of player clearance, a quadratic curve reduces the forward tracking rate from full speed to zero. Backing away traverses that same curve in reverse. The follow spring tracks this eased target, and Handicam gait fades with the tracking rate. Optical framing uses the target while actor projection and collision use the actual feet. Strafing and aim remain available.

B+Down works at contact. The physical eye stays inside the room, while the reversed rendering treats the wall behind the player as a cutaway to preserve a three-unit minimum viewing distance. The trial adds 640 bytes of live EWRAM over `cb266ad`. The production ROM remains byte-identical.

A separate 352-tic Handicam Free Run replay matched native RGB555 output throughout. After the initial sprint, the Stockroom walk peaked at 382,080 cycles, backing away at 380,352, sprinting back to the shelves at 394,048 and turning around and leaving at 381,504. To repeat with [the capture helper](compare.py), pass the following raw input sequence as `keys` to `capture` with Handicam enabled.

```python
keys = ([576]*169 + [64]*44 + [0]*18 + [128]*36 + [0]*10 +
        [576]*28 + [0]*12 + [130] + [0]*12 + [576]*22)
```

## Multiboot

The compiler pairs distinct columns of the same height into opposite four-bit halves of each byte. Offsets are aligned to 64 bytes. The low three bits select 128 rows, the high nibble and inspection storage, respectively. The ARM sampler selects a loop once per visible span, adding one instruction per packed sample. The unpacked counter retains the shorter loop. Both kernels remain in the audited turn overlay.

The column pool contains 184 near stripes (11,776 bytes), 114 filtered facing stripes (3,648), 145 filtered side stripes (4,672 including one unused half) and 512 counter bytes. The existing 8,192 bytes of packed inspection art supply the original unfiltered side elevations directly. All 1,364 native replay frames were identical in a packing-only test before the artwork changed.

| Bytes | Previous trial ed4660c | Revised | Change |
| --- | ---: | ---: | ---: |
| Wall pool | 29,568 | 20,608 | −8,960 |
| Column offsets | 4,736 | 6,080 | +1,344 |
| Turn code | 10,956 | 11,456 | +500 |
| Packed boot graphics | 23,462 | 24,876 | +1,414 |
| Payload before padding | 175,920 | 178,336 | +2,416 |
| Multiboot file | 175,920 | 178,336 | +2,416 |
| Zero-fill | 59,556 | 50,596 | −8,960 |
| Total EWRAM | 235,476 | 228,932 | −6,544 |
| EWRAM free | 26,668 | 33,212 | +6,544 |
| Free after 24,576 audio bytes | 2,092 | 8,636 | +6,544 |
| Peak IWRAM | 28,592 | 28,592 | 0 |

Boot graphics fit the existing 36,412-byte shared storage. More room-specific offsets increase the transmitted file while less decoded data reduces live memory. The instrumented build has 7,820 bytes above the same reserve. Production has 6,604. Neither the VRAM reservation nor the per-frame wall upload size increased. Player uploads totaled 174,240 bytes in 162 writes per camera replay with a 2,048-byte maximum.

## Timing and verification

mGBA 0.10.5 showed two refreshes per game frame (29.86 FPS). The release replay recorded 2,749 intervals per camera mode, counting the full clear once. The 96-path stress suite measured another 20,884 two-refresh intervals. Peak published OBJ use was 52 entries and 1,150 of 1,210 row cycles. The first publication probe returned refresh 18.

| Timer cycles | Previous | Revised |
| --- | ---: | ---: |
| Handicam combat median | 459,392 | 465,408 |
| Handicam combat p95 | 489,856 | 497,024 |
| Handicam shop replay peak | 532,864 | 538,112 |
| Steady shop replay peak | 531,008 | 536,256 |
| Handicam turn interior peak | 469,824 | 477,504 |
| Steady turn interior peak | 468,096 | 475,648 |
| Handicam direct combat start peak | 535,040 | 540,416 |
| Steady direct combat start peak | 533,248 | 538,496 |

The direct combat route starts after 80 idle refreshes. An intermediate version using byte indices missed a flip during the first aiming transition on this route. Precomputed 16-bit offsets restored cadence. The [comparison replay](compare.py) checks every page change after warmup and reads fragment counts from the displayed page. The highest measured preparation cost leaves 21,376 cycles of the 561,792-cycle period for other work including publication. The audio reserve covers memory only. No mixer, hardware timing or physical cable transfer was tested.

Both 6,070-frame sanitizer runs passed. Wasm matched 712 native combat frames. The round trip matched 560 mGBA frames at RGB555 precision including the paired grid on 72 turn interiors. The comparison checked both ROMs against native on 712 combat and 326 Free Run frames. The pre-existing guard facing discrepancy on Steady tic 194 remains confined to the same 457 pixels. The test checks every disagreement position and at least one unchanged color there, allowing the exposed wall color to change.

## Reproduce

Run from the repository root with the [production toolchain](../../docs/testing.md). The review step uses FFmpeg with drawtext and Fontconfig.

```sh
make generate
make main.gba check-gba-link
make -f trials/wall-detail/Makefile -j8 profile stress parity compare
make -f trials/wall-detail/Makefile verify
sh trials/wall-detail/review.sh
```

Under `build/wall-detail/`, use `release/main.gba`, `build/shop/LastCopy.html`, the two camera performance reports and `comparison.mp4` for the production comparison. To reproduce the previous-trial comparison, run the compare target in a separate checkout at `ed4660c` and pass its output directory to the current review script.

```sh
sh trials/wall-detail/review.sh /path/to/previous/build/wall-detail
```

This prints the motion measurements and builds `shelves.png` and `shelves.mp4`. The 682-frame video includes both turns, a close strafe and the combat clear.
