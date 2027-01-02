"""Check Longplay's resident guard art before and after the body/pan route."""
import json
from pathlib import Path
import re
import struct
import sys
from types import SimpleNamespace

sys.path.insert(0, str(Path.cwd()))
from tools.capture_route import KEYS
from tools.profile_renderer import run, symbols


def verify():
    rom = Path('build/gba-silent-longplay/main.gba')
    table = symbols(rom.with_suffix('.elf'))
    spec = json.loads(Path('assets/profiles/multiboot.json').read_text())['guards']
    # Read uncompressed generated arrays. The host selector test compares
    # these against the indexed masters. Here check the actual VRAM bytes.
    header = Path('build/longplay/game/generated/demo_assets.gen.hpp').read_text()

    def array(name):
        text = header.split(' '+name+'[] = {', 1)[1].split('}', 1)[0]
        return [int(i) for i in re.findall(r'\d+', text)]

    bg = bytes(array('tiles'))
    obj = array('objTiles')
    slots = [(name, view) for name, views in spec['poses'].items() for view in views]
    start = 64+33*140
    end = start+len(slots)*140+5*28
    memory = [(table['longplayPatches']+33*140, bg[start:end])]
    for name, offset, size in (('hallInk', 0xc000, 10752), ('caseInk', 0x4bc0, 1536),
                               ('rackInk', 0x51c0, 1536), ('salesInk', 0x57c0, 4096)):
        assert table[name] == 0x06000000+offset
        memory.append((table[name], bg[offset:offset+size]))
    # The zoomed wall sampler must match the packed normal-view source.
    packed = bytes(array("salesPacked"))
    assert len(packed) == 2048
    expected = bytes((v >> shift) & 15 for i in range(0, 2048, 64)
                     for shift in (0, 4) for v in packed[i:i+64])
    assert bg[0x57c0:0x67c0] == expected
    terminal = []
    for index, (name, _) in enumerate(slots):
        tile, = struct.unpack_from('<H', bg, start+140*index)
        assert tile%16 == 0 and (tile < 256 or 384 <= tile < 528)
        pixels = struct.pack('<256H', *obj[tile*16:(tile+16)*16])
        memory.append((0x06010000+32*tile, pixels))
        if name == 'back2':
            terminal.append(tile)

    script = f"""local display={table['frames::displayIndex']}
local body={{ {','.join(f'[{tile}]=true' for tile in terminal)} }}
""" + """
local function check(address,hex)
    for i=1,#hex,2 do
        local a=address+(i-1)//2
        local expected=tonumber(hex:sub(i,i+1),16)
        local found=emu:read8(a)
        if found~=expected then
            print(string.format('PROFILE|ERROR|%08x|%d|%d',a,expected,found))
            error('guard VRAM mismatch')
        end
    end
end
local function verify()
"""
    for address, data in memory:
        script += f"    check({address},'{data.hex()}')\n"
    script += """
end
local function visible()
    for i=0,127 do
        local a=0x07000000+i*8
        if (emu:read16(a)&256)~=0 and body[emu:read16(a+4)&1023] then return 1 end
    end
    return 0
end
emu:setKeys(0)
for i=1,80 do emu:runFrame() end
local before=emu:read8(display)
for i=1,6 do
    emu:runFrame()
    if emu:read8(display)~=before then break end
end
emu:runFrame()
verify()
local frame=0
local function play(keys,duration)
    emu:setKeys(keys)
    for i=1,duration do
        emu:runFrame()
        emu:runFrame()
        print(string.format('PROFILE|BODY|%d|%d',frame,visible()))
        frame=frame+1
    end
end
"""
    route = json.loads(Path('tests/routes/enemies/bodies.json').read_text())
    for chord, duration in route:
        mask = sum(KEYS[key] for key in chord.split('+'))
        script += f'play({mask},{duration})\n'
    script += 'verify()\nprint("PROFILE|END")\n'
    result = run(SimpleNamespace(rom=rom), script)
    assert result and result[-1] == 'PROFILE|END', result[-3:]
    visible = [int(row.split('|')[-1]) for row in result if row.startswith('PROFILE|BODY|')]
    assert len(visible) == sum(t for _, t in route)
    transitions = [i for i, v in enumerate(visible) if i and v != visible[i-1]]
    assert all(visible[256:300]+visible[320:]) and not any(visible[305:315]), transitions
    print(f'Longplay verified {len(slots)} guard cells, masks, 140 selectors and wall banks before and after '
          f'{len(visible)} tics. Back2 OAM transitions {transitions}.')


if __name__ == '__main__':
    verify()
