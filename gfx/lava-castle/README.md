# Last Copy artwork

The directory name is the engine’s product art path. `shop.png` and `neon.png` contain the original indexed shop and lamp poses from the KL2 study. `actors.png` supplies the Sump 07 guard and runner poses. The production build reads only local sheets.

Run `python3 gfx/lava-castle/pack.py` after editing the shop or sign, then `make generate` at the repository root. The packer also cuts the two Gallery doors and the aisle gates into `branches.png` using the station palette. Check in `station.png` and `branches.png` together with the sources and generated map artifacts.

The visible sign occupies 32 × 14 pixels in each source pose. Its placement on the lintel uses 36 × 15 texels, nine world units wide. The gate spans ten vertical units across 64 texels. The animation changes the lettering for 5, 7 and 12 tics in sequence. The generator maps marker 15 inside the flipped gate rectangle to a reserved background color. See `lighting.cycle` in [surfaces.json](../../maps/surfaces.json). The sign costs no OBJ entries and leaves the actor poses and HUD intact.

## Source layout

The [surface manifest](../../maps/surfaces.json) gives each crop in source pixel order. The generator flips the gate and floor vertically and the right wall horizontally. Keep index zero transparent and put foreground accents inside the reserved sign rectangle.
