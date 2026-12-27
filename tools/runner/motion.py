"""Refine the Stride follow-up renders and register shared waist seams."""
from pathlib import Path
import sys

from PIL import Image

sys.path.insert(0, str(Path(__file__).resolve().parents[2]))
from tools.runner.stride import refine, ART, PALETTE, stabilize
from tools.runner_poses import COVER_NAMES, COVER_STILLS, cover_available


def motion():
    sheet = Image.new('P', (12*64, 4*64))
    sheet.putpalette(PALETTE)
    vault = [f'{k}_{p}' for k in range(4) for p in range(4)]
    steps = [f'{sign}_{name}' for sign in (-1,1) for name in vault]
    source = dict(zip(vault, refine('vault',vault,4)))
    source.update(zip(steps, refine('sidestep',steps,8)))
    for group, sign in enumerate((0, -1, 1)):
        prefix = f'{sign}_' if sign else ''
        frames = {(sign,k,p):source[f'{prefix}{k}_{p}'] for k in range(4) for p in range(4)}
        stabilize(frames, PALETTE)
        for (_,k,p), cell in frames.items():
            # The vault bends at the waist. A side step keeps the hold level.
            lower = frames[sign,0,p].crop((0,32,64,64))
            upper = frames[sign,k,0 if sign else p].crop((0,0,64,32))
            # Reject a changed silhouette before adopting a shared half.
            for top, shared in ((0,upper),(32,lower)):
                original = cell.crop((0,top,64,top+32))
                if any(bool(a)!=bool(b) for a,b in zip(original.tobytes(),shared.tobytes())):
                    raise ValueError(f'Incompatible motion seam {sign}/{k}/{p} row {top}')
            cell.paste(upper)
            cell.paste(lower, (0,32))
            sheet.paste(cell, ((group*4+p)*64,k*64))
    sheet.save(ART/'motion.png', bits=4, transparency=0)


def cover():
    with Image.open(ART/'cover.png') as source:
        sheet = source.copy()
    for name, columns in [('recovery', (0,1,2,3,5,6,7,8,9,10,13,14)),
                          ('crawl', range(len(COVER_STILLS),len(COVER_NAMES)))]:
        keys = [(i,k,0) for k in range(4) for i in columns if cover_available(k,i)]
        frames = dict(zip(keys, refine(name, [f'{k}_{i}' for i,k,_ in keys], 8)))
        stabilize(frames, PALETTE)
        for (i,k,_), cell in frames.items():
            sheet.paste(cell, (i*64,k*64))
    sheet.save(ART/'cover.png', bits=4, transparency=0)


if __name__ == '__main__':
    motion()
    cover()
