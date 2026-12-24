"""Pack hand-pixeled parts in GBA 1D tile order for both renderers."""
from pathlib import Path

# The first seven colors are shared with the HUD. Dots punch through the scene.
SYMBOLS = ".#wCrgsdmbtcvah"
COLORS = (0, 0x0c41, 0x6fbf, 0x77ef, 0x313f, 0x2eff, 0x3548,
          0x2064, 0x34e7, 0x3d03, 0x4e46, 0x5f29, 0x250f, 0x319a, 0x4e7f)


def bake(build):
    tiles, parts = [], []
    assert len(SYMBOLS) == len(COLORS) <= 16
    for block in Path(__file__).with_name('art').joinpath('runner.txt').read_text().strip().split('\n\n'):
        header, *rows = block.splitlines()
        name, *dims = header.split()
        w, h = int(dims[0]), int(dims[-1])
        if (w, h) not in ((16,16),(16,32),(32,32),(32,64)) or len(rows)>h or max(map(len,rows))>w:
            raise ValueError(f"Invalid dimensions for {name}")
        rows += [''] * (h - len(rows))
        parts.append(f"inline constexpr Part {name}{{{len(tiles)//16},{w},{h}}};")
        for y in range(0,h,8):
            for x in range(0,w,8):
                for row in rows[y:y+8]:
                    for i in (x,x+4):
                        tiles.append(sum(SYMBOLS.index(ch) << (4*j)
                                         for j,ch in enumerate(row.ljust(w,'.')[i:i+4])))
    with (build/'runner.hpp').open('w') as f:
        print('#pragma once\n#include <cstdint>\nnamespace runner {', file=f)
        print('struct Part { unsigned short tile, w, h; bool mirror = false; };', *parts, sep='\n', file=f)
        for name, data in [('palette',COLORS),('tiles',tiles)]:
            print('inline constexpr uint16_t '+name+'[] = {', file=f)
            for i in range(0,len(data),16):
                print('    '+','.join(map(str,data[i:i+16]))+',', file=f)
            print('};',file=f)
        print('}', file=f)
