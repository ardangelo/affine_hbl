"""Compare both corners in both directions with mGBA at native RGB555 precision."""
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
from types import SimpleNamespace

from PIL import Image

sys.path.insert(0, str(Path.cwd()))
from tools.profile_renderer import run

# Free Run. Sprint until planted, exit, turn about, then retrace.
SPRINT = 64 + 512
# Match the production cover replay before continuing the round trip.
KEYS = ([SPRINT]*58 + [16]*50 + [128]*14 + [32]*46 +
        [SPRINT]*37 + [16]*40 + [0]*8 + [32]*36 +
        [SPRINT]*90 + [128+2] + [0]*13 + [SPRINT]*160)
ROM = Path('main.gba')
if sys.argv[1:]:
    raise SystemExit('usage: parity.py')
START = 1  # Include takeoff, landing and recovery at both rails.
SIZE = 240 * 160 * 4


def check(folder, handheld):
    values = ' '.join(map(str, [int(handheld), *KEYS]))
    stream = subprocess.check_output([folder / 'host'], input=values.encode())
    assert len(stream) == len(KEYS) * (SIZE + 1)
    # At screenshot time mGBA has finished the previous published page.
    lua = f"""
local function tic(keys)
    emu:setKeys(keys)
    emu:runFrame()
    emu:runFrame()
end
for i=1,40 do tic(0) end
{'' if handheld else 'tic(2) tic(2) tic(0) tic(0)'}
tic(8)
for i, keys in ipairs({{{','.join(map(str, [*KEYS, 0]))}}}) do
    tic(keys)
    if i>{START} then emu:screenshot("{folder}/"..(i-1)..".png") end
end
print("PROFILE|done")
"""
    assert run(SimpleNamespace(rom=ROM), lua) == ["PROFILE|done"]
    turns = []
    for tic in range(START, len(KEYS)+1):
        offset = (tic-1)*(SIZE+1)
        elapsed = stream[offset]
        native = Image.frombytes('RGBA', (240,160), stream[offset+1:offset+1+SIZE]).convert('RGB')
        with Image.open(folder / f"{tic}.png") as image:
            gba = image.convert('RGB')
        rgb555 = [level >> 3 for level in range(256)] * 3
        assert gba.point(rgb555).tobytes() == native.point(rgb555).tobytes(), (handheld, tic, elapsed)
        if elapsed:
            turns.append(elapsed)
            # HUD labels occupy the top strip. All other pixels must pair
            # vertically and horizontally on even screen coordinates.
            p = gba.load()
            for y in range(16,160,2):
                for x in range(0,240,2):
                    assert p[x,y] == p[x+1,y] == p[x,y+1] == p[x+1,y+1], (handheld,tic,x,y)
    assert turns == list(range(1,10)) * 4, turns
    print("Handicam" if handheld else "Steady", len(KEYS)-START+1, "matched,", len(turns), "turn frames paired")


with TemporaryDirectory() as tmp:
    folder = Path(tmp)
    subprocess.run(['g++','-std=c++17','-O2','-DSHOP_GAME','-DMGBA_SCREENSHOT','-I.',
                    str(Path(__file__).with_name('capture.cpp')),
                    *Path('game/core.sources').read_text().split(),
                    'game/render/SoftwareRenderer.cpp','system/Hud.cpp','-o', folder / 'host'], check=True)
    for handheld in (True, False):
        check(folder, handheld)
