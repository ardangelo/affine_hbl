# Native wall trial on GBA Mode 1

**The 240×160 renderer misses the 30 FPS target.** In mGBA 0.10.5 the shop walk averaged **19.74 displayed FPS** with a dedicated refresh for scenery followed by a refresh for the remaining work. All 271 measured scenery passes exceeded 280,896 cycles. The second pass fit every time. Letting the two passes share both refreshes improved playback to **23.75 FPS**, with 168 of 326 intervals still late.

## Reproduce

Run the commands below from the repository root with this trial checked out. The patch targets the shop code from `7570bc7`. Use the [GBA test environment](../../docs/testing.md), GNU patch, Python with Pillow, and the headless emulator configured in `.omp/skills/mgba-development/project.json`. Put devkitARM and devkitPro tools on PATH.

```sh
set -e
for v in split pooled baseline floor
do
    python3 trials/mode1/build.py "$v"
    python3 trials/mode1/measure.py "$v"
done
python3 trials/mode1/compare.py
```

Each build copies the shop to `build/mode1/<variant>`, applies [shop.patch](shop.patch), then runs the production Makefile and link audit. The directory contains `main.gba`, ELF, generated Lua, per-publication PNGs, `review.png` showing approach, turn and exit, and the paired timings in `walk.csv` and `aim.csv`. The split build used 216,404 bytes EWRAM and peaked at 28,272 bytes IWRAM. This GBA-only experiment reclaims the inspector atlas after boot, so Start+Select resets the shop too.

## Measurements

[The replay](replay.lua) starts free run, holds L+Up through both automatic turns into the stockroom, turns around with B+Down, and sprints back to the arcade. A separate reset tests aimed lateral movement and approach. The script reads addresses from the ELF, checks Mode 1 and both BG0 selections on every refresh, matches each flip to a completed sample, checks actor drops and charges hardware OAM widths. Peak walk usage was 552 OBJ cycles per row and 25 entries.

| Split walk, 271 pairs | Median cycles | p95 | Peak | Over budget |
| --- | ---: | ---: | ---: | ---: |
| View and overlay setup | 10,432 | 14,720 | 14,848 | 0 |
| BG2 planes | 19,008 | 19,200 | 19,264 | 0 |
| Rays, counters, walls and direct BG0 stores | 424,640 | 524,224 | 562,176 | 271 |
| **Scenery** | **455,936** | **553,920** | **591,872** | **271** |
| Actor projection, clipping, OBJ and overlay load | 71,360 | 116,096 | 131,328 | 0 |
| Palette and diagnostics | 4,416 | 4,480 | 4,480 | 0 |
| HUD and targeting | 17,600 | 19,968 | 20,096 | 0 |
| Publication and transfers | 5,760 | 7,296 | 7,936 | 0 |
| Next input and simulation | 31,872 | 64,384 | 73,792 | 0 |
| **Everything else** | **134,144** | **182,208** | **231,040** | **0** |
| **Combined active work** | **595,520** | **706,496** | **735,552** | **184** |

Timer 2 counts in units of 64 cycles, including DMA and IRQ stalls during each measured span. The split waits for line zero between phases. The second phase includes actors, HUD and VBlank transfer for page N plus simulation for N+1. The combined budget is 561,792 cycles. Totals are computed per sample before taking percentiles. Waits and bookkeeping between spans are excluded from active work. Actual display intervals include them and the cost of waiting for a legal publication. Each row also records the interval from page N to N+1.

| Walk variant | Median scenery | Peak scenery | Misses, scenery / combined | Display intervals by refresh count | FPS |
| --- | ---: | ---: | ---: | --- | ---: |
| Simple C++ baseline | 700,480 | 942,656 | 204 / 204 | 12×3, 173×4, 19×5 | 14.80 |
| Optimized split | 455,936 | 591,872 | 271 / 184 | 264×3, 7×4 | 19.74 |
| Optimized pooled | 442,112 | 590,208 | 326 / 163 | 158×2, 168×3 | 23.75 |
| Timing control with stripe kernel disabled | 232,960 | 335,360 | 45 / 0 | 343×2, 45×3 | 28.23 |

The `floor` control omits textured stripe sampling and retains ray traversal, counter tops, packing and VRAM writes. It deliberately produces incomplete pictures. Its remaining misses suggest that sampling alone cannot close the gap in this design. The split walk peaked on return at gameplay tic 299. All 36 intervals wholly within a turn took three refreshes, as did the 75 aimed intervals. Each turn displayed ten poses. The normal clock catches up one simulation tic per two refreshes, so builds can skip intermediate poses and variants sample different tics. Display FPS uses 16,777,216 cycles per second and measured flip intervals. These are emulator observations.

An independent replay held the inputs for the same 824 hardware refreshes in all three builds. After 64 idle refreshes and six with Start, it held L+Up for 388, B+Down for 12, released for four, then held L+Up for 420. Production held 29.86 FPS (411 two-refresh intervals). The split averaged 19.72 FPS (263 three-refresh and eight four-refresh intervals), and pooling averaged 23.76 FPS (159 two-refresh and 168 three-refresh intervals). The main table uses gameplay tic thresholds for input changes, which accounts for the small timing differences.

## Implementation and checks

BG0 uses 600 regular 4bpp tiles per page in column-major order. Characters occupy bytes 0–19,199 and 19,200–38,399 of BG VRAM. The second page starts at tile 88 of character block 1. Screen blocks 19 and 20 switch with the OBJ page in VBlank. The original floor and roof tile subsets fit together in character block 3, with the affine map at screen block 30. Transparent BG0 samples reveal the affine planes. The optimized build initializes constant lighting once and only streams affine registers in HBlank.

The rasterizer walks all 240 rays and samples visible spans at native vertical resolution. Eight rays share 1,280 bytes of stack scratch. The optimized ARM loops clear that scratch, sample columns and pack every four texels into one 16-bit VRAM store. [compare.py](compare.py) separately synchronizes both renderers at one tic per page for a visual test. All 403 corresponding walk captures matched byte for byte. Those fixed-tic builds are excluded from the timing results.
