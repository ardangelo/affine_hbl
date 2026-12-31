"""Reuse resident code's multiboot source after CRT relocation to IWRAM."""
from pathlib import Path
import sys
if __package__:
    from .cartridge import cover_overlays
else:
    from cartridge import cover_overlays


def adapt(script):
    # Neither DMA overlays nor initialized data may be overwritten. No CRT
    # clear is needed: video populates every color, raster writes its own rays.
    anchor = '__iwram_lma = .;'
    if script.count(anchor) != 1:
        raise ValueError('unsupported devkitARM gba_mb.ld')
    return cover_overlays(script).replace(anchor, anchor + '''
    longplayPatches = 0x06000040;
    longplayScale = 0x0600a140;
    railDetail = longplayScale + 3076;
    zones = railDetail + 128;
    deliveryTop = 0x0600f980;
    coverInk = 0x0600edc0;
    counterTop = coverInk + 1920;
    .reused __iwram_lma (NOLOAD) : {
        *(.reused)
    } >ewram
    ASSERT(SIZEOF(.reused) <= SIZEOF(.iwram), "resident load area too small")
    ''')


if __name__ == '__main__':
    source, output = map(Path, sys.argv[1:])
    output.mkdir(parents=True, exist_ok=True)
    (output/'longplay.ld').write_text(adapt((source/'gba_mb.ld').read_text()))
    specs = (source/'gba_mb.specs').read_text()
    if specs.count('gba_mb.ld%s') != 1:
        raise ValueError('unsupported devkitARM gba_mb.specs')
    (output/'longplay.specs').write_text(specs.replace('gba_mb.ld%s', str(output/'longplay.ld')))
