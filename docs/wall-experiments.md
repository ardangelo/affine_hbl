# Doorway wall experiments

## Recommendation

Keep the projected columns of 36c6617 and the smaller affine tilemap. The hardware affine tests improved throughput on wide walls but split continuous lines at the object edges. For the next experiment, give BG3 a small writable texture inside its visible doorway and draw the distant scene there in software.

## Physical and packed costs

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

## Next experiments in priority order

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
    game/World.iwram.cpp game/Sprites.cpp game/SideWalls.cpp \
    math/division.iwram.cpp -o /tmp/doorway-coverage
/tmp/doorway-coverage
```

The coverage probe samples eye X within ±6, eye Y within ±5, pitch within ±30°, and vertical FOV of 30°, 60° or 90°. Its median, p95 and maximum OBJ upload sizes were 3,456 / 5,376 / 6,144 bytes. Total active matrices were 11 / 19 / 31. The probe uses Doorway's existing station offsets and its two demo actors.
