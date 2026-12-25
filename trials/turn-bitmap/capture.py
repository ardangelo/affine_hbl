"""Capture both directions, check VRAM restoration and measure timing at publication."""
from collections import Counter
from pathlib import Path
from types import SimpleNamespace

from PIL import Image
from tools.profile_renderer import run, symbols


for hand in ('hand','steady'):
    for path in ['main', 'build/gba-bench/main']:
        rom=Path(path+'.gba')
        table=symbols(rom.with_suffix('.elf'))
        folder=Path(hand).resolve()
        folder.mkdir(exist_ok=True)
        script=f"""
local cost={table.get('frameCost','nil')}
local published={table.get("publishedAt","nil")}
local display={table['frames::displayIndex']}
local diag={table['rendererDiagnostics']}
local sprites={table['spriteDiagnostics']}
local tick,prev,frame,seq,last=0,nil,0,0,0
local orig={{}}
for i=1,80 do emu:runFrame() end
for i=0,7199 do orig[i]=emu:read32(0x6000000+4*i) end
local function step(k)
  emu:setKeys(k)
  emu:runFrame()
  frame=frame+1
  local mode=emu:read16(0x4000000)&7
  local d=emu:read8(display)
  local t=emu:read16(diag+20)
  if cost and seq~=emu:read16(cost+2) then
    seq=emu:read16(cost+2)
    print("PROFILE|COST|"..seq.."|"..t.."|"..(emu:read16(cost)*64))
  end
  if cost and d~=prev then
    print("PROFILE|PUB|"..frame.."|"..mode.."|"..emu:read16(published))
    prev=d
  end
  if not cost and d~=prev then
    tick=tick+1
    print("PROFILE|FLIP|"..tick.."|"..mode.."|"..(frame-last).."|"..t.."|"..emu:read16(sprites+6))
    if mode==4 or (tick<60 and tick>30) then emu:screenshot("{folder}/"..tick..".png") end
    if mode==2 and (tick==60 or tick==390) then
        for i=0,7199 do assert(orig[i]==emu:read32(0x6000000+4*i),"VRAM mismatch") end
    end
    last=frame
    prev=d
  end
end
if "{hand}"=="steady" then for i=1,8 do step(i<=4 and 2 or 0) end end
for i=1,4 do step(8) end
for i=1,420 do step(576) end
for i=1,6 do step(130) end
for i=1,420 do step(576) end
print("PROFILE|DONE")
"""
        lines=run(SimpleNamespace(rom=rom),script)
        Path(hand,'bench.txt' if 'bench' in path else 'flips.txt').write_text('\n'.join(lines)+'\n')
        assert lines[-1]=='PROFILE|DONE',lines[-2:]
        rows=[list(map(int,line.split('|')[2:])) for line in lines[:-1] if "PUB" not in line]
        if 'bench' in path:
            starts = [i for i, row in enumerate(rows) if row[1] == 1]
            assert len(starts) == 4
            for i in starts[0], starts[-1]:
                section = rows[i:i + 10]
                assert [r[1] for r in section] == [*range(1, 10), 0]
                print(hand, 'cycles including exit', [r[2] for r in section])
            pubs = [[int(x) for x in line.split('|')[2:]] for line in lines if 'PUB' in line]
            print(hand, 'bitmap VCOUNT', Counter(row[2] for row in pubs if row[1] == 4))
            print(hand, 'exit VCOUNT', [pubs[i+1][2] for i, row in enumerate(pubs)
                                        if row[1] == 4 and pubs[i+1][1] == 2])
        else:
            turns = [i for i, row in enumerate(rows) if row[1] == 4]
            assert len(turns) == 18 and not any(row[4] for row in rows)
            gaps = Counter(rows[i][2] for i in set(turns + [i+1 for i in turns]))
            print(hand, 'bitmap and exit intervals', gaps)
            assert gaps == {2: 20}
            print(hand, 'next two intervals', [[rows[i+2][2], rows[i+3][2]] for i in turns
                                               if rows[i+1][1] == 2])
            for i in turns:
                image = Image.open(folder / f'{rows[i][0]}.png').convert('RGB')
                assert all(image.getpixel((x,y)) == image.getpixel((x & ~1,y & ~1))
                           for y in range(18,140) for x in range(240)), rows[i]
