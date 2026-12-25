# Runner 64×64 trial

The trial replaces all 17 player poses during shop gameplay. It preserves the authored palette, pivots, motion, camera and planted-turn mosaic. The standard ROM and free inspection retain the original 32×32 art. The comparison uses identical Handicam inputs on two mGBA 0.10.5 release ROMs, at combat tics 64 and 176.

![Matched close and full-body views](comparison.png)

## Reproduce

Run from the repository root with the [project toolchain](../../docs/testing.md). The compiled dictionary, ROMs, captures and portable HTML stay under `build/runner64`.

```sh
make -f trials/runner64/Makefile -j8 profile
make -f trials/runner64/Makefile verify
make -f trials/runner64/Makefile compare
python3 trials/turn-tiled/parity.py --runner64
python3 tools/generate_mgba_scenarios.py --elf build/runner64/release/main.elf --out build/runner64/scenarios
python3 tools/regression.py --stress --elf build/runner64/release/main.elf --rom build/runner64/release/main.gba
sh trials/runner64/review.sh
```

Open `release/main.gba` in mGBA or `build/shop/LastCopy.html` inside the trial directory. The review script uses FFmpeg with drawtext, libx264 and fontconfig to produce `combat.mp4` and `comparison.png` from matched captures. It magnifies pixels with nearest-neighbor sampling.

The [indexed atlas](../../gfx/lava-castle/runner64.png) is sufficient to build. To recreate it, render the [Blender master](../sump07/player_model.py) with `blender -b --factory-startup --python trials/sump07/player_model.py`, then run `python3 trials/runner64/bake.py` and `make generate`. The bake samples the original 160×160 renders and uses the existing guard palette and alpha cutoff.

## Memory and presentation

| Release metric | 32×32 at bcac11a | 64×64 trial |
| --- | ---: | ---: |
| Padded multiboot bytes | 155,952 | 172,832 |
| EWRAM including zero-fill | 214,276 | 231,156 |
| EWRAM free | 47,868 | 30,988 |
| Free after 24 KiB audio allowance | 23,292 | 6,412 |
| Peak IWRAM | 28,528 | 28,592 |
| Free within 28 KiB project limit | 144 | 80 |
| Free OBJ tiles after HUD | 2 | 2 |

The 34,816 bytes of raw poses compile to 423 distinct 4bpp tiles (13,536 bytes) and 19 maps of 64 halfword IDs (2,432 bytes). Two extra maps shift the aim pose up inside the OBJ during zoom. The normal aim pose is centered horizontally on the barrel and shoulders. The screen origin compensates for these shifts. The linked increase is 16,880 bytes including code, alignment and state.

The trial uses one doubled 64×64 affine OBJ. A 128-pixel hardware box costs 266 row cycles. The preceding implementation could use two adjacent 64-pixel boxes costing 276 combined, or just one where the silhouette was narrow. The larger box can therefore raise the peak charge on individual rows.

The dedicated banks reuse tiles 256–319 and 320–383 of the shop's existing player allocation. The guards end at 255 and the inspection Runner spawns in cover at 400. Changing these bindings requires revisiting bank ownership. During each build the writer compares the requested tile IDs to those in the inactive bank, writes changed tiles with halfword stores, then selects the finished bank via the usual OAM publication. Repeated poses leave both banks untouched. This assumes one game build per publication. GBA needs no new pose staging buffer. Desktop and Wasm retain a page-local 2 KiB copy in the otherwise idle portal page for this camera.

## Measurements

| Per camera mode | Handicam | Steady |
| --- | ---: | ---: |
| Release intervals, all two refreshes | 2,749 | 2,749 |
| Peak preparation cycles before | 534,400 | 532,288 |
| Peak preparation cycles after | 530,368 | 528,512 |
| Median full-clear preparation cycles after | 456,896 | 452,864 |
| Peak published OBJ row cycles | 1,150 | 1,150 |
| Peak published OAM entries | 52 | 52 |

All 20,884 stress intervals across 96 paths also took two refreshes. The first publication was at refresh 19. The timer measures preparation including pose writes in 64-cycle units. The release replay measures actual display changes. The highest preparation sample leaves 31,424 of 561,792 cycles before the two-refresh deadline. Interrupts and publication also need time. The reserve protects space for future audio. No mixer ran and no physical hardware timings were taken.

In each mode, the timer recorded 2,759 samples across the routes, including all 19 tile maps. Of these, 162 wrote tiles and 2,597 wrote none. Total writes were 174,176 bytes per mode, averaging 63.1 bytes per sample. The full-bank worst case was 2,048 bytes. On writing frames, the median comparison and upload cost was 16,320 cycles, p95 was 21,952 Handicam or 21,888 Steady, and the peak was 24,768. The measured combat subset had 27 writes in 355 samples, totaling 35,520 bytes. Timer samples and frame intervals count different events.

The new path also removes the player's old fragment copies. In a separate matched 356-tic combat replay the Handicam actor fragment counter fell from 455,040 to 67,328 bytes. Steady fell from 455,552 to 67,840. These counts exclude the direct tile writes above and the unchanged wall stream.

Both native sweeps and both 5,505-frame sanitizer runs passed. Wasm matched all 712 native combat frames. Native and mGBA matched all 560 round-trip frames, including the paired grid in 72 turn interiors. The combat comparison matched the exact RGB555 changes on all 712 frames. One pre-existing cross-platform difference remains on Steady tic 194, where 457 guard pixels differ. The same positions and color pairs differed on the unmodified ROM. No comparison hashes were replaced.

The limiting resource for additional wall art is now persistent EWRAM. Keep the 24 KiB audio allowance and measure net unique column growth before expanding a complete wall set. The new art uses the old palette and still inherits the existing camera framing and pose count.
