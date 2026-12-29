"""Check teammate behavior, co-op simulation and character art on the native core."""
import json
import os
import subprocess
from PIL import Image

from . import ROOT, ROUTES, WAYFINDING

OUT = ROOT/'build/team'
GFX = ROOT/'gfx/lava-castle'


def main():
    subprocess.run(['make', '-f', 'tests/team/Makefile', '-j', os.getenv('TEAM_JOBS','4')],
                   cwd=ROOT,check=True)
    masks = {key: 1 << i for i, key in enumerate('Left Right Down A B Up L R'.split())}
    masks['-'] = 0
    for path in (WAYFINDING/'avenue.json', ROUTES/'clear.json', ROUTES/'duo.json'):
        route = json.loads(path.read_text())
        start = route.index(['Start', 1])
        assert all(keys == '-' for keys, _ in route[:start])
        commands = ''.join(f"{sum(masks[k] for k in keys.split('+'))} {n}\n"
                           for keys, n in route[start+1:])
        subprocess.run([OUT/'ai', path.stem], cwd=OUT, input=commands, text=True, check=True)
    for name in ('switch','coop','art'):
        subprocess.run([OUT/name], cwd=OUT, check=True)
    data = (OUT / 'decoded.raw').read_bytes()
    assert len(data) == 376*2048
    from tools.runner_team import support_cells, COMPOSED
    cells = (cell for actor in ('kane', '') for cell in support_cells(GFX, actor))
    for n,cell in enumerate(cells):
        left,_,right,_ = cell.getbbox()
        if n%188<80 and right-left<=32:
            shift = min(0,left-16) or max(0,right-48)
            cell = cell.crop((shift,0,shift+64,64))
        for k in range(64):
            tile = data[32*(n*64+k):32*(n*64+k+1)]
            ink = bytes(v for b in tile for v in (b & 15, b >> 4))
            u, v = k%8*8, k//8*8
            assert cell.crop((u, v, u+8, v+8)).tobytes() == ink, (n, k)
    print('376 support cells checked at 2x, both costumes match the sheets')
    data = (OUT / 'aim.raw').read_bytes()
    assert len(data) == 864*2048
    for actor, folder in enumerate(('', 'kane')):
        for gun in range(4):
            with Image.open(COMPOSED/folder/f'kit{gun+1}.png') as sheet:
                for n in range(108):
                    cell=148*13+n
                    for k in range(64):
                        start = ((actor*432+gun*108+n)*64+k)*32
                        ink = bytes(v for b in data[start:start+32] for v in (b & 15, b >> 4))
                        x, y = cell%13*64+k%8*8, cell//13*64+k//8*8
                        assert sheet.crop((x,y,x+8,y+8)).tobytes()==ink, (actor,gun,n,k)
    print('All 864 player aim poses including recoil and rise match the indexed sheets')
    for tic in (0, 1, 16, 26, 36, 46, 60, 70, 90):
        capture = OUT / f'frame-{tic}.raw'
        image = Image.frombytes('RGBA', (240, 160), capture.read_bytes())
        image.save(capture.with_suffix('.png'))


if __name__ == '__main__':
    main()
