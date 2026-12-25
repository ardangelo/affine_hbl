# Tiled archway trial

Reuse the Mode 2 scenery and actor pages. During the nine interior tics of the ten-tic planted turn, align each actor piece to an even screen origin and enable OBJ mosaic. The existing doubled wall samples already occupy the same 2×2 grid. Evaluate the affine planes once per pair of rows, publish both HBlank slots, and enable horizontal BG2 mosaic through the lighting cache key. The HUD is added afterward and keeps native samples. The entry and exit pages and the second turn retain their ordinary sampling. No extra VRAM allocation or display mode changes are needed.

## Choosing the grid

The measured variant uses 2×2 actors and walls and **4×2** floor and ceiling samples. In the project mGBA configuration, the 2× horizontal affine BG setting yielded exactly the same pixels as disabling horizontal BG mosaic in all 22 captures of the handheld sprint. The 3× setting grouped pixels by threes. The 4× setting kept every boundary on an even column and matched the software sampler. Some additional horizontal detail is lost on the floor. Physical hardware remains untested.

For a hardware comparison on a separate copy, change `0x1103` to `0x1101` in `system/Video.cpp` and `screenX &= ~3` to `screenX &= ~1` in `game/render/SoftwareRenderer.cpp`. This requests exactly 2×2 for all world layers. The mGBA parity check exposes the difference.

## Reproduce

Run from the repository root in the project's GBA environment with a fresh destination for the experiment. The patch targets the common pre-trial snapshot. On a tree that already includes the tiled changes, run the build and verification commands directly and use `trials/turn-tiled/` for the scripts.

```sh
python3 trials/turn-base.py build/pivot/base
cp -a build/pivot/base build/pivot/tiled
cd build/pivot/tiled
patch -p1 < ../../../trials/turn-tiled/tiled.patch
make -j6 main.gba check-gba-link
make -j6 BENCHMARK=1 build/gba-bench/main.gba
python3 ../../../trials/turn-tiled/parity.py
python3 ../../../trials/turn-tiled/measure.py
```

The parity test sends identical raw button masks to the software session and ROM, comparing the published frames after RGB555 normalization. It checks full-screen pixels including the HUD and separately verifies all 2×2 groups below the HUD during the turn. The timing test includes the first straight endpoint in each ten-tic total and saves captures and counters under `build/turn-tiled/`.

## Common snapshot results

| Camera and route | Tics | Median cycles | P95 | Peak |
| --- | ---: | ---: | ---: | ---: |
| Steady combat | 10 | 449,856 | 483,904 | 483,904 |
| Handheld combat | 10 | 454,976 | 487,936 | 487,936 |
| Steady free sprint out and back | 20 | 414,272 | 495,040 | 507,968 |
| Handheld free sprint out and back | 20 | 419,200 | 496,832 | 509,696 |

All 70 compared frames matched. All 36 interior first-turn frames passed the grid check. Each camera mode delivered 88 adjacent interior turn intervals of two refreshes across the full replay. Four three-refresh intervals persisted on straights in the handheld baseline, two on crossing and two on sprint. No turn boundaries missed. The trial link audit left 144 bytes IWRAM and 45,700 bytes EWRAM. These figures describe the common trial snapshot, before subsequent mainline tuning.
