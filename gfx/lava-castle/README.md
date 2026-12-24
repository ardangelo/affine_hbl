# Lava Castle

[See all 20 surfaces assembled from the tile export](surfaces.png). Each room has a gate or end wall, two distinct sidewall elevations, a floor and a ceiling. Structural details can reuse tiles. Each piece of art spans the whole surface once.

| Room | Gate or end | Left and right | Floor and ceiling |
|---|---|---|---|
| A · Gatehouse | Lit stone arch | Torn standard and tower windows | Drain across the trench, royal seal and ribbed vault |
| B · Chain hoist | Twin locks and a raised portcullis | Hoist wheel and suspended hook | Chained iron stair and recessed winch housing |
| C · Spillway | Twin lava falls | Fractured rock and volcano window | Converging lava streams and cracked basalt |
| D · Throne room | Crowned furnace | Ceremonial sword and fire niche | Fringed carpet and a coffered ceiling |

The Blender proof places these textures on the compiled Doorway profile. It uses nearest sampling and fixed brightness per face for art review. The GBA, SDL and Wasm builds use the new stress geometry with the original runtime materials. The proof has no actors, runtime lighting or portal simplifications.

## Source layout

[Walls](walls.png) and [flats](flats.png) share 15 opaque colors plus transparent index zero. Each sheet is 256×256. Rooms run A to D from top to bottom in bands of 64 pixels. The gate, floor and ceiling are 64 pixels wide in A and C, 128 in B and D. Ignore unused padding.

- Walls use X = 0 for the gate or end, 128 for the left elevation and 192 for the right. Each side is 64×64. Left U runs toward D and right U toward A. Both elevations span the room's height bounds and are clipped by its profile.
- The first three walls have an opening occupying the middle half of the width from row 16 down. Wall art starts at the top. Reverse V when binding the bottom-first Doorway gate spans. Use the top edge of the corresponding gate for shallow vertical trim and step risers.
- Floors start at X = 0, ceilings at X = 128. The top of the image faces D. Use a single V range along each room's Z extent across every slope and tread.
- The [original motif studies](preview.png) and four reduced sidewall studies are included for comparison. The production-size tile export uses only the composed sheets.

## Rebuild and export

Run from the repository root with Python and Pillow. Run the map generator first if the profile changed. Blender is optional and only builds the art proof. Its four camera markers occupy frames 1 through 4.

```bash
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

The binary payload totals 33,376 bytes. Those 16-bit source IDs require remapping to the renderer's 8-bit affine tile indices. The gate/end, floor and ceiling alone need 137 / 146 / 125 / 250 distinct nonblank tiles per room, 657 across the map. Room D alone exceeds the remaining static budget if the shared 48-tile portal page is always reserved. An importer should measure visible tile working sets before choosing residency, and account for lighting and overlap between rooms. Expanded affine tiles take 64 bytes each. The static source byte count does not estimate VRAM occupancy.
