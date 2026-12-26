# Longplay

Longplay sends the full Doorway route in one GBA multiboot transfer. It keeps the eleven guards, weapons, damage, cover, sprint, corner turns, laser and HUD. Start resets the run. Hold B while pressing Start for patrol. The build is silent and skips the inspection view.

## Build

Use GNU Make 4.3 or newer, devkitARM with libgba, Python 3, Pillow and NumPy. Run these commands at the repository root.

```sh
make longplay
sha256sum build/longplay.gba
```

The target builds private headers in `build/longplay/game/generated/`, links the silent image and audits the multiboot addresses and memory reserves. It leaves the normal cartridge output `main.gba` intact. If Python dependencies live outside your toolchain container, run `make longplay-assets` on the host first and share the working directory with the container. After editing authored maps or art, run `make generate` before rebuilding.

The reference image weighs 232,192 bytes padded. Its SHA-256 is `5aec996bb3503b0849777e52d261269bce1041cdd55c6fe773b3092198e08fab`. The link audit charges 235,872 bytes of EWRAM and a peak of 27,396 bytes of IWRAM. The remaining margins after the silent audio reserves are 1,696 and 124 bytes respectively.

## Fit and fidelity

The folded view draws 160 rows using BG2. The packer fills unused background character slots with wall columns, scale factors and sprite masks. It reuses storefronts and side panels across the route, with dedicated space for arrows and the exit. The display pages reuse the boot graphics buffer after upload. Scratch data occupies the resident code's original load area once that code has moved to IWRAM.

The 69,195-byte runner bank keeps all 994 pose parts. Quantization changes some shading and outline pixels. In two carry views the rifle and shotgun torsos share the same pixels. The decoder test checks eye and grip positions, muzzle flashes, tile occupancy and bounds on silhouette changes.

## Verify

Use the project's [mGBA test setup](../../docs/testing.md) and a host C++17 compiler. The route suite records the release image and a separate cycle probe for all 18 cartridge routes. Inspect frame captures and `timing.json` under `build/replays/longplay/`.

```sh
python3 -m unittest tools.test_runner_longplay
make longplay-test
```

Exercise the return vault with an extra 4,000 cycles of work per frame.

```sh
make LONGPLAY=1 CART=0 AUDIO=0 AUDIO_HOLDOUT=4000 build/gba-holdout-4000-longplay/main.gba
PYTHONPATH=. python3 -c 'from pathlib import Path; from tools.runner.verify import transitions; transitions(Path("build/gba-holdout-4000-longplay/main.gba"))'
```
