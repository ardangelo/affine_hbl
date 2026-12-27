# Submarket produce counter

The first shared scenery trial replaces the full-height fruit stand in Hall slot 1. The footprint stays at X −6…0 and Z 64…69. Its metal lip is 2.5 units above the floor. Press A near any of the four faces to tuck down. The first guard steps out to fire and ducks while reloading once both shoulders fit behind the counter. Standing shots can clear the lip. Shots through it stop at the surface.

## Review the release captures

Run the [verification suites](../../docs/testing.md) from the project root. Both replay targets write 240 × 160 PNGs in `build/replays/{cart,longplay}/produce/`. Use the same numbered frame for comparisons.

| Recording | Frames | What to check |
|---|---|---|
| [Sweep](sweep.json) | 0439–0445 | The guard is visible over the stand. The runner crouches at the long face. |
| Sweep | 0450–0468 | The mandarin and melon bays stay aligned as the player leans out. |
| Sweep | 0512–0523 | The view turns west. The end panel appears beneath the same world-space top. |
| Sweep | 0535–0543 | The runner takes cover at the short end and raises the gun. |
| [Lean](lean.json) | 0420–0492 | The runner shoots, takes cover, leans and blind-fires. |

The comparison used release ROMs from `fb769df` as controls and identical input streams. The review clip plays at half speed. The close-up uses frame 0445 with nearest-neighbor enlargement. Its left side uses the same trial counter with the entire top lit from the near edge. On the right each horizontal strip has its own depth. Across X 80–159 and Y 62–67, mean RGB luma fell from 99.2 to 82.5 on cartridge and 80.3 to 72.6 on Longplay. The front sample at Y 80–95 stayed unchanged. These are screenshot values on a 0–255 scale, weighted by 0.2126 R, 0.7152 G and 0.0722 B.

## Rendering and budget

- [Map compilation](../../tools/compile_map.py) validates a single produce box and four sedan bays. The signed face plane carries the partition index in its low three bits. Both projection sweeps, contact traces, cutaways and cover probes use the authored footprints. A ray retains the nearest low surface and an opaque background. A taller low object immediately behind another would require further work.
- [The painter](../../game/render/StreetCover.hpp) handles the sedan cabin and the single-box counter separately. Both use the same lighting, depth and actor mask conventions. The counter top uses the floor's distance attenuation at the lip height. Its lighting cache shares the vault rail storage behind the closed shutter. One 16-bit table entry holds two six-bit rail colors and a four-bit countertop grade.
- The wall pass pairs adjacent rays near the counter. Cartridge also uses the turn renderer's paired floor rows within eight longitudinal units when the counter can be ahead of the camera. This costs some floor detail. With full floor resolution the new lighting missed two publications on Sweep. The paired path restored both.
- [Blender and PhotoCraft](Art.md) produce the indexed faces. Longplay packs adjacent samples into low and high nibbles after its normal reduction. All 3,072 existing sedan samples round-tripped against the control ROM. Before applying the lighting change, the four street replays matched the controls pixel for pixel from frame 0600 onward, 482 frames per target. The final lighting intentionally changes the colors.
- The Longplay sedan takes 1,536 bytes. Counter faces add 384 bytes and the top adds 128. Both fetch directly from packed storage. The new total of 2,048 bytes saves 1,024 bytes against the previous sedan alone.

| Release | Control bytes | Trial bytes | EWRAM free | IWRAM free |
|---|---:|---:|---:|---:|
| Spectrum cartridge with audio | 683,104 | 691,280 | 93,284 | 12 |
| Silent Longplay after reserves | 234,704 | 235,056 | 20 | 64 |

Both link audits pass. Longplay retains the audio reserves of 24,576 EWRAM and 1,152 IWRAM bytes. Recover more space before adding another material.

## Timing and parity

[Route measurements](timing.csv) separate release cadence from instrumented preparation cost in mGBA. The preparation limit is 557,792 cycles. Each release held two refreshes for every one of 12,565 intervals on the 24 standard routes. The monitored encounter state matched on all 12,589 tics.

| Peak preparation cycles | Cartridge | Longplay |
|---|---:|---:|
| Produce lean | 501,632 | 516,544 |
| Produce sweep | 529,408 | 515,648 |
| Standard suite | 535,424 | 533,824 |
| Margin to preparation limit | 22,368 | 23,968 |

The additional [Approach](../streets/approach.json) replay sustained two refreshes on all 759 intervals. Its cross-profile comparison differs on four tics, 624, 625, 698 and 699. The only differing words are the first guard's projected marker coordinates at status offsets 60 and 64. The control ROMs have exactly the same differences at the same tics. Approach remains outside the standard suite. Hardware timing and cable transfer were not measured.

```sh
make generate
make cartridge multiboot
make asset-report asset-compare
make test-cartridge test-multiboot test-parity
python3 tools/check_routes.py streets/approach
python3 tools/check_routes.py --target longplay streets/approach
```

Both targets also passed 96 stress paths with 20,884 two-refresh intervals apiece. The 4,000-cycle holdout passed in both cameras. The Spectrum host and GBA regressions, SDL build, browser viewer and play tests, rendered profile fixtures, and optional Exposure cartridge link audit passed. The native suite checks all four counter faces, the lip boundary, guard reload height, cutaways and lighting in the packed display tiles.

| Release | SHA-256 |
|---|---|
| Cartridge | `8d13f5ce73e2c5f69ee44f95b02f0e44342f48f851bbd2c221fbea5f6be551fd` |
| Longplay | `5544de9f4d341ae3c2162924114c96c2db027f5954355b1d271576741d825139` |
