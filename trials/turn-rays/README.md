# Precomputed rays for the first arch

Keep the live ray calculation. In mGBA the table cost 8,872 extra bytes of EWRAM and increased average frame preparation by 540 cycles. The same low-resolution image was available from the dynamic control.

## Experiment

The nine interior poses in each direction use a shared centreline yaw. The camera still follows the actual planted feet. At focal distances within six pixels of 135, use 135 for the camera, billboards, affine floor and wall rays. More substantial lens changes such as aim keep dynamic rays. The fixed fan contains 18 × 120 packed Q8 direction pairs, computed by the C++17 compiler from the authored keys. Occlusion, distance and texture selection remain live.

Both builds use 2×2 actor and wall samples, 4×2 floor and ceiling samples and native HUD. In the tested emulator 2× horizontal BG mosaic left mismatched pixel pairs. Four-wide groups restored agreement with the software sampler. The native presentation resumes on the tenth tic. The control defines `TURN_DYNAMIC_RAYS`, changing only the direction lookup. The table cannot accommodate arbitrary yaw edits or lens values without new data.

## Measurements

The shared phase 3 snapshot, with no later product optimizations, provided identical game inputs. The six passes cover forward and return Free Run plus forward combat, each steady and handheld. Costs include the exit frame. The publication check includes the intervals into and out of the turn.

| mGBA measure | Dynamic control | Packed rays |
| --- | ---: | ---: |
| Mean cycles across 60 frames | 438,845 | 439,385 |
| Peak cycles | 509,184 | 511,872 |
| Two-refresh intervals | 66/66 | 66/66 |
| Padded payload in bytes | 151,840 | 160,720 |
| Free EWRAM in bytes | 45,364 | 36,492 |
| Free IWRAM in bytes | 140 | 140 |

The host comparison matched all 720 frames byte for byte. All 36 interior views in the two Free Run round trips used the precomputed lens. The GBA capture comparison matched the shared software renderer in 40 of 40 turn frames, including the exits, at RGB555 below the HUD. These measurements cover the first turn only. The shared baseline had missed deadlines on some straights. No physical GBA was tested.

## Reproduction

Use a fresh copy of the shared trial input and the project GBA build environment. From the repository root, after preparing `build/pivot/base`, run the following.

```sh
python3 trials/turn-base.py build/pivot/base
trial="$PWD/trials/turn-rays"
cp -R build/pivot/base build/pivot/rays-run
cd build/pivot/rays-run
patch -p1 < "$trial/precomputed.patch"
cp "$trial"/{measure.py,probe.cpp,probe.sh,match.py} .
bash probe.sh
make -j6 main.gba check-gba-link
make -j6 BENCHMARK=1 build/gba-bench/main.gba
python3 measure.py fixed
python3 match.py
sed -i '1i#define TURN_DYNAMIC_RAYS 1' game/render/ElbowRaster.hpp
make -j6 main.gba check-gba-link
make -j6 BENCHMARK=1 build/gba-bench/main.gba
python3 measure.py dynamic
```

The probe writes two 360-frame RGBA streams. The replay writes JSON traces and PNGs in each named output directory. The independent match check compares frames captured during the same sprint and about-face as the host probe.
