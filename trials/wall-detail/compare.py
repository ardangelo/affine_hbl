"""Capture the same complete encounter on both ROMs and compare against native."""
import subprocess
import sys
from pathlib import Path
from types import SimpleNamespace
from PIL import Image

sys.path.insert(0, str(Path.cwd()))
from tools.profile_renderer import run, symbols

ROOT = Path('build/wall-detail').resolve()
# Same combat route as shop_replay.lua, raw key mask until absolute tic.
KEYS = []
for key, stop in [(32,12),(0,56),(256,64),(257,75),(1,79),(258,80),(256,89),
                  (16,114),(0,117),(1,127),(0,137),(64,141),(576,170),(0,176),
                  (576,188),(16,201),(0,238),(256,246),(257,257),(32,281),
                  (2,282),(0,327),(256,335),(257,356)]:
    KEYS.extend([key]*(stop-len(KEYS)))


# Approach both gates, stop close to the shelves, then move along them.
FREE = [576]*200 + [0]*12 + [32]*24 + [16]*48 + [32]*24 + [0]*18


def capture(rom, folder, handheld, keys):
    folder.mkdir(parents=True, exist_ok=True)
    elf = rom.with_suffix('.elf')
    table = symbols(elf)
    # Diagnostics describe the latest build, which can change while the
    # previous frame is still displayed. Inspect the published pages instead.
    addrs = subprocess.check_output([
        'arm-none-eabi-gdb', '-nx', '-batch', '-ex',
        'printf "%u,%u\\n", &frames::storage.live.objects[0].fragmentWords, '
        '&frames::storage.live.objects[1].fragmentWords', str(elf)
    ], text=True).splitlines()[-1]
    pages = ','.join(str(int(addr)) for addr in addrs.split(','))
    lua = f"""
local pages = {{{pages}}}
local last = emu:read8({table['frames::displayIndex']})
local frame, flip = 0, nil
local function tic(keys)
    emu:setKeys(keys)
    for j=1,2 do
        emu:runFrame()
        frame=frame+1
        local page=emu:read8({table['frames::displayIndex']})
        if frame>70 and page~=last then
            assert(not flip or frame-flip==2, "missed publication at refresh "..frame)
            flip=frame
        end
        last=page
    end
end
for i=1,40 do tic(0) end
{'' if handheld else 'tic(2) tic(2) tic(0) tic(0)'}
tic({264 if keys is KEYS else 8})
for i,keys in ipairs({{{','.join(map(str, [*keys, 0]))}}}) do
    tic(keys)
    local page = emu:read8({table['frames::displayIndex']})
    print("PROFILE|"..(4*emu:read16(pages[page+1])))
    if i>1 then emu:screenshot("{folder}/"..(i-1)..".png") end
end
"""
    rows = run(SimpleNamespace(rom=rom), lua)
    assert len(rows) == len(keys)+1
    sizes = [int(row.split('|')[1]) for row in rows[:-1]]
    return sizes


def compare(handheld, keys=KEYS):
    mode = ('handicam' if handheld else 'steady') if keys is KEYS else 'free'
    after = ROOT/mode/'after'
    prior_sizes = capture(Path('main.gba'), ROOT/mode/'before', handheld, keys)
    sizes = capture(ROOT/'release/main.gba', after, handheld, keys)
    assert sizes == prior_sizes, 'published actor fragment sizes changed'

    def native(program):
        buf = subprocess.check_output([ROOT/program] + (['combat'] if keys is KEYS else []),
            input=' '.join(map(str, [int(handheld), *keys])).encode())
        assert len(buf) == len(keys)*stride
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

    for t in range(len(keys)):
        # The existing Steady guard at the direction boundary can choose
        # a different facing on ARM. Require the same disagreement mask.
        # A newly visible wall can only replace the uncovered pixel.
        prior = mismatch(ROOT/mode/'before', original, t)
        trial = mismatch(after, data, t)
        assert trial.keys() == prior.keys(), (mode, t+1, len(prior), len(trial))
        assert all(a==trial[k][0] or b==trial[k][1] for k,(a,b) in prior.items())
        if prior:
            assert (mode, t+1, len(prior)) == ('steady', 194, 457)
            print(mode, t+1, len(prior), 'baseline guard pixels')
    print(mode, len(keys), 'frames with matching RGB555 disagreement masks')


if __name__ == '__main__':
    compare(True)
    compare(False)
    compare(True, FREE)
