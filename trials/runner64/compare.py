"""Capture the same complete encounter on both ROMs and compare against native."""
import subprocess
import sys
from pathlib import Path
from types import SimpleNamespace
from PIL import Image

sys.path.insert(0, str(Path.cwd()))
from tools.profile_renderer import run, symbols

ROOT = Path('build/runner64').resolve()
# Same combat route as shop_replay.lua, raw key mask until absolute tic.
KEYS = []
for key, stop in [(32,12),(0,56),(256,64),(257,75),(1,79),(258,80),(256,89),
                  (16,114),(0,117),(1,127),(0,137),(64,141),(576,170),(0,176),
                  (576,188),(16,201),(0,238),(256,246),(257,257),(32,281),
                  (2,282),(0,327),(256,335),(257,356)]:
    KEYS.extend([key]*(stop-len(KEYS)))


def capture(rom, folder, handheld):
    folder.mkdir(parents=True, exist_ok=True)
    table = symbols(rom.with_suffix('.elf'))
    lua = f"""
local function tic(keys)
    emu:setKeys(keys)
    emu:runFrame()
    emu:runFrame()
end
for i=1,40 do tic(0) end
{'' if handheld else 'tic(2) tic(2) tic(0) tic(0)'}
tic(264)
for i,keys in ipairs({{{','.join(map(str, [*KEYS, 0]))}}}) do
    tic(keys)
    print("PROFILE|"..emu:read16({table['spriteDiagnostics']+12}))
    if i>1 then emu:screenshot("{folder}/"..(i-1)..".png") end
end
"""
    rows = run(SimpleNamespace(rom=rom), lua)
    assert len(rows) == len(KEYS)+1
    sizes = [int(row.split('|')[1]) for row in rows[:-1]]
    print(folder.name, 'actor fragments', sum(sizes), 'mean', sum(sizes)//len(sizes), 'max', max(sizes))


def compare(handheld):
    mode = 'handicam' if handheld else 'steady'
    after = ROOT/mode/'after'
    capture(Path('main.gba'), ROOT/mode/'before', handheld)
    capture(ROOT/'release/main.gba', after, handheld)
    def native(program):
        buf = subprocess.check_output([ROOT/program, 'combat'],
            input=' '.join(map(str, [int(handheld), *KEYS])).encode())
        assert len(buf) == len(KEYS)*stride
        return buf

    stride = 240*160*4+1
    data = native('capture')
    original = native('baseline')
    rgb555 = [v >> 3 for v in range(256)]*3

    def mismatch(folder, buf, t):
        host = Image.frombytes('RGBA', (240,160), buf[t*stride+1:(t+1)*stride]).convert('RGB')
        with Image.open(folder/f'{t+1}.png') as pic:
            gba = pic.convert('RGB').point(rgb555).tobytes()
        ref = host.point(rgb555).tobytes()
        if ref == gba:
            return {}
        return {i//3: (ref[i:i+3], gba[i:i+3]) for i in range(0,len(ref),3)
                if ref[i:i+3] != gba[i:i+3]}

    for t in range(len(KEYS)):
        # The existing Steady guard at the direction boundary can choose
        # a different facing on ARM. Require identical pixel positions AND
        # both original colors, so no new difference is accepted.
        prior = mismatch(ROOT/mode/'before', original, t)
        trial = mismatch(after, data, t)
        assert trial == prior, (mode, t+1, len(prior), len(trial))
        if prior:
            assert (mode, t+1, len(prior)) == ('steady', 194, 457)
            print(mode, t+1, len(prior), 'unchanged baseline pixel differences')
    print(mode, len(KEYS), 'combat frames with identical RGB555 changes')


if __name__ == '__main__':
    compare(True)
    compare(False)
