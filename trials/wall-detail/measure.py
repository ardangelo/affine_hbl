"""Check regular shop replays and the more expensive direct aiming transition."""
from pathlib import Path
import sys
from types import SimpleNamespace

from compare import KEYS
from tools.profile_renderer import run, symbols
from tools.shop_replay import measure


def direct_combat(timer, handheld):
    # Starting combat after the Free Run and pause routes has a different
    # upload history. Also time the exact cold-start comparison input.
    cost = symbols(timer.with_suffix('.elf'))['frameCost']
    lua = f"""
local function tic(keys)
    emu:setKeys(keys)
    emu:runFrame()
    emu:runFrame()
end
for i=1,40 do tic(0) end
{'' if handheld else 'tic(2) tic(2) tic(0) tic(0)'}
tic(264)
for i,k in ipairs({{{','.join(map(str, [*KEYS, 0]))}}}) do
    emu:setKeys(k)
    for j=1,2 do
        emu:runFrame()
        print("PROFILE|"..(emu:read16({cost})*64).."|"..i)
    end
end
"""
    rows = run(SimpleNamespace(rom=timer), lua)
    assert len(rows) == 2*(len(KEYS)+1)
    peak, sample = max(tuple(map(int,r.split('|')[1:])) for r in rows)
    print('Handicam' if handheld else 'Steady', 'direct combat peak', peak, 'at sample', sample)
    assert 0 < peak < 561792


if __name__ == '__main__':
    root = Path('build/wall-detail')
    timer = root/'timer/main.gba'
    for handheld in (True, False):
        measure(handheld, root=root, release=root/'release/main.gba', timer=timer)
        direct_combat(timer, handheld)
