# Doorway wall experiments

## Software portals

Doorway now stores no camera views or room-shaped OBJ patches. BG2 and BG3 still draw the main surfaces. B's jambs share the continuously updated sidewall strips. If that fits, C retains its full background detail and D fills a 32×48 opening. Otherwise one software texture draws C and D together. Actors and sidewalls still use OBJ.

| Doorway resource | 4c84668 | Without room objects |
|---|---:|---:|
| Multiboot file | 70,624 B | 63,280 B |
| Packed BG, map and OBJ | 3,414 B | 1,972 B |
| BG slots including the writable page | 56 | 56 |
| Static OBJ tiles | 608 | 352 |
| Free OBJ tiles after reserving 192 for sidewalls | 224 | 480 |
| Free EWRAM after link | 70,044 B | 77,372 B |
| Audited IWRAM use of 28,672 B | 28,620 B | 28,588 B |

Removing 256 tiles frees 8,192 bytes of OBJ VRAM. Only 1,442 bytes of the file savings come from packed art. The remainder includes the deleted plane projection, palette and admission code, other code changes and link alignment. The benchmark build uses 28,644 audited IWRAM bytes.

### Timing with two actors

The same five libmgba replays cover 324,138 refreshes. A repeat means the display index stayed unchanged. The p95 values measure cycles to the VBlank wait for completed frames. Each refresh allows 280,896 cycles.

| Vertical FOV | Refreshes | 4c84668 repeats | Current repeats | 4c84668 p95 | Current p95 | Current peak |
|---|---:|---:|---:|---:|---:|---:|
| 30° | 75,990 | 0 | 0 | 204,043 | 204,567 | 275,418 |
| 60° | 126,630 | 4 | 0 | 212,703 | 212,222 | 279,110 |
| 90° | 121,518 | 131 | 65 | 239,497 | 238,743 | 294,087 |

A direct swap to the generic portal renderer repeated 310 refreshes and lost detail through the first doorway. A dedicated D pass and joined jambs at every FOV reduced that count to 156. The D pass projects two staggered joint masks once, then writes four pairs of packed words per row. For A's panels, cache the destination layout on the stack and test whether the projected eight-sample word reaches another texture column before loading the mask. A zero quantized slope can advance directly between words. These changes brought the count to 65. In a separate host comparison 500,000 panel columns matched the old sampler byte for byte.

The 89,472 lateral refreshes had no repeats. The separate 41,960-refresh stress suite fell from 125 to 66 repeats. Misses cluster at 90° while pitching, strafing and moving forward. One run alternated new and repeated frames 11 times, with three visible actor primitives and D in the aperture. Reproduce with these key masks and refresh counts, including the initial six idle refreshes.

```text
0,6 0,30 4,6 0,4 98,20 97,20 82,20 81,20 82,20 81,20 98,20 97,20 64,40
```

The 30° walkthrough presented every refresh. C previously fell back to the composite on 63 of 591 refreshes. It now stays on a background throughout the approach. The D page was active on 415 refreshes, peaking at 188,922 cycles. The 600-refresh 60° walkthrough also had zero repeats. The simpler brick and solid distant lava can still change appearance at the handoff. A pitched, off-center approach can still select the lower-detail C and D composite. The mGBA portals scenario covers the joined jamb, the pitched composite and the approach to D.

In the 30,000-pose coverage probe, 23,068 poses built a page and 21,951 exposed at least one aperture pixel before actor occlusion. The median visible footprint used 20 tiles. Active matrices measured 10 / 18 / 28 at median, p95 and maximum. The combined portal and wall upload on frames with a page measured 4,992 / 6,912 / 7,680 bytes. Independent capacities still total 9,216 bytes. Physical hardware timing and actor occlusion inside the software aperture remain open. Next, measure tile rows hidden by BG2 and compare the savings with the cost of finding and transferring visible runs.

## First software portals at 4c84668

The six fixed BG views are gone. Keep the projected sidewall columns from 36c6617 and the compact affine map from b9f0364. The software page removes the X = ±3 camera switches. It uses the current eye for every new frame. The live OBJ room art remains, including the reference-shaped C slopes and padded D backdrop.

| Doorway resource | b9f0364 | Software portals |
|---|---:|---:|
| Multiboot file | 74,896 B | 70,624 B |
| Packed BG characters and map | 7,624 B | 824 B |
| BG slots including transparent tile | 214 | 56 |
| BG character residency | 13,696 B | 3,584 B |
| Free EWRAM after link | 71,916 B | 70,044 B |
| Audited IWRAM use of 28,672 B | 28,548 B | 28,620 B |
| Free OBJ slots after peak wall reservation | 224 | 224 |

The two 3,076-byte pages consume some of the image savings in EWRAM. The tile count is eight static tiles and 48 writable slots shared between all three aperture sizes. This relies on Doorway having one final composite per frame. The palette still uses sector-specific far light. The software material is a simplified brick pattern. C's side strips lack the full sidewall projection, and smaller views use a flat lava tone. The renderer still needs an independent solution for objects inside the composite.

The direct D sampler produced 242 repeated refreshes in the 41,960-refresh stress test. Sharing joint masks and optimizing sector lookup brought the D-only trial to 118. The first full C version produced 3,065 repeats. These were development probes, some above the IWRAM audit limit. The final version passes the audit and produces 125 repeats versus 139 at b9f0364. It also uses a single clipping search in either direction, a compile-time check for the central sector band and cheaper sprite plane setup. The totals compare whole builds.

The larger libmgba replay uses two actors. The table groups the 324,138 measured refreshes by actual FOV, including the settling periods after a switch. A repeat means that the display index did not change. p95 measures cycles to the VBlank wait for completed frames. A refresh allows 280,896 cycles. These are emulator results.

| Vertical FOV | Refreshes | Baseline repeats | New repeats | Baseline p95 | New p95 |
|---|---:|---:|---:|---:|---:|
| 30° | 75,990 | 0 | 0 | 180,723 | 204,043 |
| 60° | 126,630 | 15 | 4 | 211,115 | 212,703 |
| 90° | 121,518 | 138 | 131 | 236,078 | 239,497 |

The lateral suite had zero repeats in 89,472 refreshes. The remaining misses occurred during mixed movement. In a separate 591-refresh 30° replay both builds presented every refresh. Software C appeared on 63 refreshes and D on 108. A narrow view of C cost up to 217,354 cycles on that path, compared with 122,220 for the old composite. This change saves graphics storage and improves parallax. It spends some of the frame budget to do so.

The coverage probe built an aperture in 5,301 of 30,000 poses. In 4,707 poses it was visible before actors. Median and peak portal uploads were 768 and 3,072 bytes. The largest combined portal and OBJ tile transfer observed was 7,424 bytes. The independent capacities sum to 9,216 bytes. Additional timings on hardware would help verify VBlank margin. The next CPU experiment should skip fully obscured pages or clip to visible tile rows. Preserve the previous page only when its projection is unchanged. The next art experiment should improve the angled C side strips without restoring fixed camera images.

Use `.omp/scenarios/portals.json` for the two targeted mGBA captures. The centered Doorway regression continues to exercise live geometry. Its warmup is 131 refreshes to reach game frame 373. Regenerate the scenario addresses from the current ELF.

## Historical physical and packed costs at b9f0364

These figures apply to the demo art. The linker discards the original BG and OBJ arrays on GBA. The generator packs three streams of halfwords. The following table assigns a stream's incremental packed cost in generation order, including the map index changes caused by each new BG view. Compression can cross patch boundaries. Packed subtotals exclude palettes, executable code, shape metadata and alignment.

| Resident graphics | Tile slots | VRAM bytes | Packed bytes |
|---|---:|---:|---:|
| Live BG materials including transparent tile, plus common map | 4 BG | 256 + 4,096 | 168 + 168 |
| B opening looking into C, three stations | 136 BG | 8,704 | 5,602 + 288 |
| C opening looking into D, three stations | 74 BG | 4,736 | 1,196 + 202 |
| Actor patches | 352 OBJ | 11,264 | 1,148 |
| C wall | 64 OBJ | 2,048 | 128 |
| C floor and ceiling | 64 OBJ | 2,048 | 562 + 402 |
| D wide and narrow | 96 OBJ | 3,072 | 144 + 38 |
| Shared B jamb | 32 OBJ | 1,024 | 168 |
| Streamed sidewalls, peak | 192 OBJ | 6,144 | 0 in static graphics |

One BG tile is 64 bytes. One OBJ tile is 32 bytes. **The six fixed views cost 7,288 packed bytes and 210 BG indices.** C and D's live affine OBJ planes and B's jamb cost 1,442 packed bytes and 256 OBJ slots. The C slopes and D's padded wall embed projection assumptions. The wall and jamb patches are mostly repeated surface art. Counting all the static room art together gives 8,730 packed bytes and 21,632 resident tile bytes. The full three compressed streams take 10,214 bytes.

The two backgrounds share one 256-entry tile set. There are 42 free indices. The OBJ bank has 224 slots free after reserving the worst-case wall upload. The narrow D crop duplicates existing art because the 1D mapping uses a different tile stride. Removing that copy could save 32 OBJ slots but only 38 packed bytes. Similarly the 352 actor slots hold only 67 unique tile patterns. A sprite animation cache should work in contiguous patches, since an OBJ has no per-tile indirection.

The template for the industrial panel occupies 272 image bytes. The two masonry profiles use 256. At boot, the panel expands into 45,056 bytes of runs and 3,328 bytes of masks, and masonry uses 15,872 bytes. These 64,256 bytes are EWRAM scratch and lookup storage. The two CPU wall buffers add 12,288 bytes. No camera angles are stored for the streamed walls.

The product map automatically uses a 64×64 hardware map if every nonzero tile lies in its upper left 512×512 pixels. The authored atlas retains its 128×128 layout. Adding content outside the crop restores the full map automatically. This frees 12,288 BG VRAM bytes and reduces the packed map from 960 to 658 bytes. It leaves the character index limit unchanged. The image shrank from 75,184 to 74,896 bytes after linking and alignment. The link audit reports 71,916 bytes free in EWRAM and 28,548 of 28,672 audited IWRAM bytes in use. All 360 matched host frames and 423 mGBA walkthrough frames were byte-identical to 36c6617.

## Sidewall trials

The table counts unchanged display indices across 41,960 mGBA refreshes. Each line in `tools/wall_stress_inputs.txt` is a fresh run of decimal key mask and refresh count pairs. Prepend 60 idle refreshes, discard the first 76 including this warmup, and compare the display index after each refresh with its previous value. This is a stress set with frequent pitching and strafing. It differs from the larger historical suite in renderer.md. Physical hardware remains untested.

| Build | Repeated refreshes | Main limitation |
|---|---:|---|
| 36c6617 and the smaller map | 139 | Slow during mixed movement |
| dd848a6, deduplicated lookup | 193 | Extra dependent read per run |
| ba2ac4d, two-axis OBJ | 1 | Broken lines, stepped phase and light at patch boundaries |
| b93f8cd, sheared hybrid | 2,509 | CPU setup and extra addressing per word |

The compact lookup stores the 19 distinct row selections used by 176 slope/phase combinations. It raised free EWRAM from 71,628 to 110,972 bytes and matched all 360 host images. The unoptimized hybrid sampled each texel in EWRAM code and missed over a quarter of the stress run. The optimized build used packed runs in IWRAM and moved the jamb overlay to slower memory. These are whole-build comparisons.

The direct test shifts copies of the material into the middle of the source texture, then uses one local derivative and one light bias per 64×64 screen region. Only wide, unclipped A strips qualify. Smaller strips, portal intersections and later rooms retain their prior paths. The hybrid projects every pair of screen columns, shears the source Y direction along a wall course, and uses four screen rows per source sample. It retains the regular path for small or clipped strips. Both experiments still use the wall upload.

A separate least-squares fit gives each patch perfect visibility and a free fractional origin, quantizing only its two slopes per axis to 8.8. The real OBJ center is fixed. The fit is a geometric estimate, not a hardware capture. In 125 poses at 90° the wrong-shade rates were 16.33%, 8.14%, 4.43% and 1.49% for 64×64, 32×64, 16×64 and 8×32 bounds. The respective median counts were 9, 17, 31 and 86 independently fitted patches for A alone. The renderer assigns one matrix per patch and has 32 total. The 16×64 test reached 36 at p95. Matrix sharing would require compatible transforms across the patches.

## Original experiment proposals at b9f0364

1. **Software portal texture.** Of 30,000 deterministic A/B poses, 4,297 exposed a baked opening before actor occlusion. Among them the median, p95 and maximum coverage was 1,656 / 9,562 / 28,476 screen pixels, 1,102 / 2,802 / 3,072 distinct source texels and 30 / 48 / 48 source tiles. Allocate separate 64×48 and 32×48 writable holes in the atlas. These need 48 + 24 BG tiles, plus four prelit surround tiles and four base tiles. Reuse BG3's existing perspective transform. Compile each sector's YZ intersections and material spans, then compute the horizontal origin, increment and edge clipping for each active texture row from the eye. Shade using the existing sector and palette encoding. Stage a coherent update with the matching frame and measure the worst transfer alongside 6 KiB of OBJ data. Start with D's 1,536 texels. No timing claim is implied. If the worst cost is excessive, try a lower-resolution interior with exact aperture edges or cache spans whose quantized mapping has not changed.
2. **Stream the existing stations as a control.** Key each atlas cell by its three tile IDs. Sharing identical triples needs only 80 resident tiles including the base. Changing stations swaps 72 slots or 4,608 bytes if both destinations update. This keeps the current images, their abrupt station changes and most of the image cost. Test prefetch and synchronized VBlank publication at the station boundaries. Keeping all three sets in separate character blocks is another control that trades physical space for a register switch.
3. **Offline tile sharing.** The diagnostic restricts replacements to tiles with the same sector and stone/lava classification at every texel. Jamb artwork is locked. A weighted farthest-first dictionary gives 160 total indices at 6,658 packed BG and map bytes, changing 898 of 13,824 aperture indices. At 96 total indices it takes 5,072 bytes and changes 3,625 indices. These are pre-lighting index changes. Test motion before adopting the lossy option. It could bound the cost of distant fallback art.
4. **Cache actors by frame.** Count simultaneously visible patches and profile animation churn before changing sprite allocation. This targets the large static OBJ footprint directly. Free BG bytes cannot be assigned to the OBJ tile bank.

## Reproduce the offline probes

```bash
python3 tools/renderer_budget.py
python3 tools/probe_wall_strips.py  # NumPy
g++ -std=c++17 -O3 -I. -DSYS_SDL -DRENDER_BENCHMARK \
    tools/probe_portal_coverage.cpp game/BSP.iwram.cpp game/World.cpp \
    game/World.iwram.cpp game/Sprites.cpp game/SideWalls.cpp game/Portal.cpp \
    math/division.iwram.cpp -o /tmp/doorway-coverage
/tmp/doorway-coverage
```

The coverage probe samples eye X within ±6, eye Y within ±5, pitch within ±30°, and vertical FOV of 30°, 60° or 90°. Its median, p95 and maximum OBJ upload sizes were 3,456 / 5,376 / 6,144 bytes. Total active matrices were 11 / 19 / 31. Those original measurements used three station offsets and two demo actors. The current probe follows dynamic tile IDs and validates the sampled page.

## Lava Castle geometry stress test

The [castle art](../gfx/lava-castle/README.md) is a separate material workload. These timings isolate the revised Doorway profile with the existing demo textures and two actors. Relative to 380a7b5, the first room gains a recessed channel, sloping vault and projecting beam. The second gains an overhead hoist shaft and lower crossbeam above the stairs. The map now has 39 boundary edges, up from 22. A uses 15 and B reaches the 16-edge limit. The three portal rectangles and the C and D profiles are unchanged.

The beam exposed a shared endpoint at row 22 with the camera at X = −16, Y = 0, Z = 4, zero pitch and 90° vertical FOV. The frontmost edge on the preceding rows could lose a depth tie at that row. The overlap check now isolates ties at the ends of spans, preserving the authored linedef priority. The central-band lookup derives the far boundary from the compiled visibility chain because the vault changes vertex numbering.

| FOV | Measured refreshes | Repeats | p95 cycles to wait |
|---|---:|---:|---:|
| 30° | 75,990 | 36 | 214,020 |
| 60° | 127,062 | 172 | 233,775 |
| 90° | 121,086 | 8,389 | 288,851 |

Across the five mGBA replays, 8,597 of 324,138 refreshes repeated, compared with 65 on 380a7b5. Counts by actual FOV change slightly when a missed input shifts a switch. The separate 41,960-refresh stress set repeated 2,152 times. The 600-refresh 60° forward and strafe path had no repeats. The ROM is 65,952 bytes. These results identify a geometry bottleneck before the new material work and do not measure performance with the castle art.
