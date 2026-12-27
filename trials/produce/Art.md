# Submarket produce counter

The game reads three indexed textures for the [front](../../gfx/lava-castle/scenery/counter-front.png), [end](../../gfx/lava-castle/scenery/counter-end.png) and [top](../../gfx/lava-castle/scenery/counter-top.png). Blender and PhotoCraft are only needed to revise them. The [Blender model](counter.py) measures 6 × 5 × 2.5 in game X, Z, Y order. The orthographic front faces the low-Z approach. Mandarins occupy the low-X bay and melons the high-X bay. Both ends use the same enamel fruit sign.

## Rebuild the artwork

From the repository root with Blender 5.2, PhotoCraft and Python with Pillow installed, run

```sh
blender -b --factory-startup -t 6 --python-exit-code 1 -P trials/produce/counter.py
python3 trials/produce/bake.py
make generate
```

The reference bake used Blender 5.2.4, CPU Cycles with 16 samples and Standard color management. On the local OpenColorIO 2.4 setup, run `export OCIO="$PWD/build/kl2/L01/native.ocio"` before Blender to use the [runner configuration](../../gfx/lava-castle/README.md). PhotoCraft 0.24.6 ran on CPU. The [finish script](bake.py) accepts `PHOTOCRAFT` as the executable path, then checks for `photocraft-cli` on PATH and in the installed Flatpak.

[Submarket.blend](../../build/produce/art/Submarket.blend) opens on the [model preview](../../build/produce/art/counter.png). The script rebuilds the scene in a separate process. Keep geometry changes in the script and save any manual edits elsewhere before rebuilding.

## Revise the finish

The PhotoCraft documents [front.pcraft](../../build/produce/art/front.pcraft), [end.pcraft](../../build/produce/art/end.pcraft) and [top.pcraft](../../build/produce/art/top.pcraft) preserve the sharpened renders and separate steel and fruit adjustments. After manual edits, run `python3 trials/produce/bake.py --edited` followed by `make generate`. Omitting `--edited` recreates all three documents from the renders.

The script resamples each view to the required rectangle and maps it to the sedan palette. Neutral inks 1–7 separate the bright rolled rim, steel and dark foot. Inks 8–11 and 12–15 carry the two produce colors. Index zero stays unused. The front is 64 × 64, the end is 32 × 64 and the top is 32 × 32.

The [top preview](../../build/produce/art/top-preview.png) restores the 6 × 5 proportions. Its top edge faces Z 69 and its bottom edge faces Z 64. Keep the mandarins on the left so the fruit lines up with the front and rear textures. The overhead shot uses a smaller brightness lift to preserve individual highlights.

Check the [contact sheet](../../build/produce/art/contact.png) for the two bays, the lip and the foot. The upper pair uses cartridge art, the lower pair follows the [multiboot profile](../../assets/profiles/multiboot.json). Each small view approximates paired sampling. Review the actual lighting, perspective and clipping in game.
