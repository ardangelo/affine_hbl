# Temporary Mode 4 archway trial

Mode 4 provides a uniform 120×80 world grid and preserves the native HUD. The price is extra RAM and a heavier display handoff. **Keep this as a trial.** The two builds following the handheld outbound sprint exit each took three refreshes. The same two frames in the control took two.

## Reproduce

Use fresh destinations in the project's GBA environment. The common timing script is shared with the tiled trial and writes under the isolated copy's `build/turn-tiled/` directory.

```sh
python3 trials/turn-base.py build/pivot/base
cp -a build/pivot/base build/pivot/bitmap
cd build/pivot/bitmap
patch -p1 < ../../../trials/turn-bitmap/mode4.patch
make -j6 main.gba check-gba-link
make -j6 BENCHMARK=1 build/gba-bench/main.gba
PYTHONPATH=. python3 ../../../trials/turn-bitmap/capture.py
python3 ../../../trials/turn-tiled/measure.py
```

The capture script writes PNGs and raw display and timing logs under `hand/` and `steady/`. It runs the whole free sprint out and back, compares the first 28,800 BG VRAM bytes with the boot image after each traversal, and checks the uniform 2×2 grid on rows 18–139 outside the HUD. It reports the first two intervals following each exit separately.

## Implementation

* On the first bend's nine interior tics, rasterize the walls in their usual column order. Sample the two repeating plane textures at the upper left of each pair of pixels. Pack the output as 120 contiguous strips of 80 indexed bytes. Bank 4 of this map matches the wall palette. Skip the ordinary display lists and lighting upload while the bitmap is shown.
* Transfer the strips into the first 80 bytes of 120 rows of Mode 4 page zero at VBlank. A transposed BG2 transform doubles the samples. This touches 9,600 immutable character bytes. Cache them once during startup and restore them in the first Mode 2 VBlank. Disable the four HBlank streams during bitmap display. Repeated VBlanks never read the pending bitmap.
* Use the existing actor projection and clipping, snap actor pieces to even coordinates and apply 2×2 OBJ mosaic. Copy static actor tiles below slot 512 into the former backdrop allocation for Mode 4. Keep streamed fragments at their usual address. The HUD is appended without mosaic.
* The experiment enables bitmap presentation only on GBA. SDL and Wasm retain the pre-trial presentation. The trial has no software parity guarantee. It assumes the current shop's flat textures, palette, actor layout and nine interior tics. Hardware was not tested.

## Common replay in mGBA

Each ten-tic measurement includes the endpoint in ordinary Mode 2. The timer covers simulation and rendering. Production frame intervals also capture any extra time spent publishing the page.

| Camera and route | Tics | Median cycles | P95 | Peak |
| --- | ---: | ---: | ---: | ---: |
| Steady combat | 10 | 446,528 | 472,896 | 472,896 |
| Handheld combat | 10 | 451,200 | 477,568 | 477,568 |
| Steady free round trip | 20 | 417,344 | 493,952 | 495,296 |
| Handheld free round trip | 20 | 418,944 | 496,896 | 496,896 |

The dedicated free sprint published all 36 bitmap images and four endpoints at two refreshes each with no actor drops or grid errors. The outbound entry and exit PNGs matched the control byte for byte in both camera modes. The benchmark recorded publication ending at VCOUNT 183–185 for Mode 4 and 195 for restoration, versus 174–175 on nearby straight frames. All were inside VBlank. The full shared replay recorded 11 late intervals handheld and four steady, all outside the turn. The control also misses some straight deadlines.

The production link audit reports 239,616 bytes used in EWRAM, 22,528 free, and a peak of 28,648 IWRAM bytes with just 24 bytes of headroom. The two 9,600-byte buffers and 2,048-byte plane cache explain most of the increase. These results leave little room for integration and show why measuring the surrounding straight frames matters.
