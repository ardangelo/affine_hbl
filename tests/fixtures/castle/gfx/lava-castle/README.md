# Lava Castle

This is a private four-room test fixture. Last Copy uses different [product artwork](../../../../../gfx/lava-castle/README.md).

[See all 20 surfaces assembled from the tile export](surfaces.png). Each room has a gate or end wall, two distinct sidewall elevations, a floor and a ceiling. Structural details can reuse tiles. Each piece of art spans the whole surface once.

| Room | Gate or end | Left and right | Floor and ceiling |
|---|---|---|---|
| A · Gatehouse | Lit stone arch | Torn standard and tower windows | Drain across the trench, royal seal and ribbed vault |
| B · Chain hoist | Twin locks and a raised portcullis | Hoist wheel and suspended hook | Chained iron stair and recessed winch housing |
| C · Spillway | Twin lava falls | Fractured rock and volcano window | Converging lava streams and cracked basalt |
| D · Throne room | Crowned furnace | Ceremonial sword and fire niche | Fringed carpet and a coffered ceiling |

The Blender proof places these textures on the compiled Doorway profile. It uses nearest sampling and fixed brightness per face for art review. Run `python3 -m tools.castle_fixture` from the repository root to compile these sheets in `build/tests/castle/`. The proof has no actors, runtime lighting or portal simplifications.

## Source layout

[Walls](walls.png) and [flats](flats.png) share 15 opaque colors plus transparent index zero. Each sheet is 256×256. Rooms run A to D from top to bottom in bands of 64 pixels. The gate, floor and ceiling are 64 pixels wide in A and C, 128 in B and D. Ignore unused padding.

- Walls use X = 0 for the gate or end, 128 for the left elevation and 192 for the right. Each side is 64×64. Left U runs toward D and right U toward A. Both elevations span the room's height bounds and are clipped by its profile.
- The first three walls have an opening occupying the middle half of the width from row 16 down. Wall art starts at the top. Reverse V when binding the bottom-first Doorway gate spans. Use the top edge of the corresponding gate for shallow vertical trim and step risers.
- Floors start at X = 0, ceilings at X = 128. The top of the image faces D. Use a single V range along each room's Z extent across every slope and tread.
- The [original motif studies](preview.png) and four reduced sidewall studies are included for comparison. The production-size tile export uses only the composed sheets.

## Actors

[Actors](actors.png) is a separate indexed 4bpp sheet with transparent zero. Read the 32×32 cells left to right. The first ten are two sets of five sentry directions, followed by two flame poses, two sets of five wraith directions, an urn and a beacon. The compiler mirrors the three oblique and side directions to complete each turn. Keep the visor, flame and spectral accents in palette indices 10, 11, 13 and 14.

Edit patch positions and foot pivots in [actors.json](../../maps/actors.json), place instances in the fixture map and run `python3 -m tools.castle_fixture`. The wall proof below only rebuilds the environment. The [sprite notes](../../../../../docs/renderer.md#sprites) cover runtime masks and limits.

## Rebuild and export

Run from the repository root with Python and Pillow. The first command copies the fixture and generates its private level headers. Blender is optional and only builds the art proof. Its four camera markers occupy frames 1 through 4.

```bash
python3 -m tools.castle_fixture
cd build/tests/castle
python3 gfx/lava-castle/draw.py
python3 gfx/lava-castle/walls.py
python3 gfx/lava-castle/flats.py
python3 gfx/lava-castle/pack.py /tmp/castle/tiles
blender -b --factory-startup --python-exit-code 1 -P gfx/lava-castle/proof.py -- /tmp/castle
```

The packer splits all 20 surfaces into 8×8 tiles, shares byte-identical patterns across the set, then decodes every map and checks it against the source. There are 1,664 placements and 938 unique tiles including transparent tile zero. No rotations, flips or lossy substitutions are required.

| File | Bytes | Layout |
|---|---:|---|
| tiles.4bpp | 30,016 | Row-major pixels in each tile, left pixel in low nibble |
| maps.bin | 3,328 | Row-major little-endian uint16 tile IDs per surface |
| palette.bgr555 | 32 | Little-endian, red in bits 0 through 4 |
| surfaces.json | separate metadata | Byte offset, tile columns and rows per surface |

The standalone export totals 33,376 bytes. The runtime importer reads the two indexed sheets directly and repacks for the affine hardware. See [the runtime layout](../../../../../docs/gba.md). Run `make check` from the repository root for the castle regression tests.
