"""Compile Doorway's gameplay atlas into unused BG characters for multiboot."""
from struct import pack


def walls(palette, world, tiles, tilemap, first):
    """Keep the original affine floor, ceiling, skyline and zero tile."""
    if first != 195:
        raise ValueError("plane slots changed")
    # The inspector was the only user of the first 24 atlas rows.
    tilemap[:24*64] = [0] * (24*64)
    tilemap[38*64:40*64] = [0] * (2*64)
    for y in range(24, 38):
        tilemap[y*64+56:y*64+64] = [0] * 8
    # Reclaim BG3's portal characters too. The last 4 KiB is the map.
    tiles[49152:] = bytes(12288)
    # Relocate the lower sky to the first nonzero characters. Neither
    # sky layer shares tiles with the floor across this map boundary.
    for bank, start, finish, unused in ((1, 24, 28, 13), (2, 28, 31, 18)):
        for row in range(start, finish):
            for half in (0, 7):
                for x in range(56):
                    cell = (row+half)*64+x
                    if not unused < tilemap[cell] < first:
                        raise ValueError('sky slot out of range')
                    tilemap[cell] -= unused
        origin = bank*16384
        tiles[origin+64:origin+64*(first-unused)] = tiles[origin+64*(1+unused):origin+64*first]
    gaps = ((0, 1, 195), (1, 47, 195), (2, 133, 195))
    for bank, low, high in gaps:
        top = (24 if bank == 1 else 28) * 64
        end = top + (4 if bank == 1 else 3)*64
        sky = tilemap[top:end] + tilemap[top+448:end+448] if bank else []
        if any(low <= index < high for index in sky + tilemap[40*64:]):
            raise ValueError("stripe pool overlaps visible characters")
        tiles[bank*16384+64*low:bank*16384+64*high] = bytes(64*(high-low))
    # Duplicate the exact validated SpritePatch layout for the CPU reader.
    # The linked runtime span and scale table refer to these VRAM slots.
    patches = b''.join(pack('<H7B3x32I', p['tile_index'], p['width'], p['pivot_x'],
                            p['pivot_y'], *p['bounds'], *p['rows']) for p in world['sprite_patches'])
    if len(patches) != 4620:
        raise ValueError('Longplay SpritePatch pool changed')
    tiles[64:64+len(patches)] = patches
    scale = 32768+133*64
    tiles[scale:scale+3074] = pack('<1537H', *(0 if i < 4 else (131072+i//2)//i for i in range(1537)))
    # Last Copy reads the wall, sign and cabinet sheets directly. No
    # inspector, sedan or abandoned facade tables belong in these gaps.
    return []
