# Last Copy artwork

The directory name is the engine’s product art path. `shop.png` and `neon.png` contain the original indexed shop and lamp poses from the KL2 study. `actors.png` supplies the Sump 07 guard and runner poses. Gameplay uses the local sheets and the indexed panels below.

Run `python3 gfx/lava-castle/pack.py` after editing the shop or sign, then `make generate` at the repository root. The packer also cuts the two Gallery doors and the aisle gates into `branches.png` using the station palette. Check in `station.png` and `branches.png` together with the sources and generated map artifacts.

In free inspection the visible sign occupies 32 × 14 pixels in each source pose. Its placement on the lintel uses 36 × 15 texels, nine world units wide. The gate spans ten vertical units across 64 texels. The animation changes the lettering for 5, 7 and 12 tics in sequence. The generator maps marker 15 inside the flipped gate rectangle to a reserved background color. See `lighting.cycle` in [surfaces.json](../../maps/surfaces.json). The sign costs no OBJ entries and leaves the actor poses and HUD intact.

## Source layout

The [surface manifest](../../maps/surfaces.json) gives each crop in source pixel order. The generator flips the gate and floor vertically and the right wall horizontally. Keep index zero transparent and put foreground accents inside the reserved sign rectangle.

## Gameplay walls

Edit the three facing bays in [shopfront.py](../../tools/shopfront.py) and the jambs, lintels and counter in [shop_walls.py](../../tools/shop_walls.py). Coordinates run from the top of the panel downward. Use opaque indices 1–15 from the shop palette. The compiler derives the opening edges from the map and builds the 96×64 filtered level from each 384×128 panel. The side walls reuse the packed inspection elevations.

Run `make generate` and check `make main.gba check-gba-link` after editing. Repeated vertical strips share storage. A new pair of distinct full-height columns costs 128 bytes before boot compression.

## Gameplay Runner

The 17 poses in `runner64.png` follow the Runner patch order in `maps/actors.json`. They use 64×64 cells, eight across, transparent zero and the first 16 colors of `actors.png`. The 32×32 poses remain the projection and inspection bindings. Inspection must spawn in cover, outside OBJ tiles 256–383 used by the two gameplay banks.

The indexed atlas is the build input. To rebake from the original Blender master, run `blender -b --factory-startup --python trials/sump07/player_model.py`, then `python3 gfx/lava-castle/bake_runner.py` and `make generate`. The compiler centers the raised gun and generates two additional crops for close zoom.
