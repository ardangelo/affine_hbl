"""Compare matched mGBA Free Run crops, sampled once per 2×2 wall pixel."""
import argparse
from pathlib import Path
from statistics import mean

from PIL import Image


# Keep the windows above the runner and below the HUD on these approaches.
# Inclusive tic ranges, half-open screen bounds on the 240×160 display.
WINDOWS = (
    ('Arcade', 18, 35, (94, 16, 124, 38)),
    ('Gallery', 90, 115, (96, 16, 162, 42)),
    ('Stockroom', 157, 178, (84, 16, 154, 42)),
)


def change(root, start, end, bounds):
    left, top, right, bottom = bounds
    previous = None
    changes = []
    for tic in range(start, end+1):
        with Image.open(root/'free'/'after'/f'{tic}.png') as im:
            if im.size != (240, 160):
                raise ValueError('use unscaled mGBA captures')
            pixels = im.convert('RGB').load()
            luma = [0.2126*r + 0.7152*g + 0.0722*b
                    for y in range(top, bottom, 2) for x in range(left, right, 2)
                    for r,g,b in (pixels[x,y],)]
        if previous is not None:
            changes.extend(abs(a-b) for a,b in zip(previous,luma))
        previous = luma
    return mean(changes)


if __name__ == '__main__':
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument('previous', type=Path)
    parser.add_argument('current', type=Path, nargs='?', default=Path('build/wall-detail'))
    args = parser.parse_args()
    for room, start, end, box in WINDOWS:
        before, after = (change(p,start,end,box) for p in (args.previous,args.current))
        print(f'{room} mean absolute luma change {before:.2f} -> {after:.2f}, {(after/before-1):+.1%}')
