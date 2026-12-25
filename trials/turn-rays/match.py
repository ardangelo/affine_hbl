"""Profile both first-corner directions and verify mGBA against the shared core."""
from pathlib import Path
from types import SimpleNamespace
import subprocess
import statistics
from PIL import Image
from tools.profile_renderer import run, symbols

def capture(rom, mode, out):
    elf = rom.with_suffix('.elf')
    table = symbols(elf)
    status = int(subprocess.check_output([
        "arm-none-eabi-gdb", "-nx", "-batch", "-ex",
        'printf "%u\\n", &((Game*)gameStorage)->session.status', str(elf)
    ], text=True).splitlines()[-1])
    lua = f"""
local diag = {table['rendererDiagnostics']}
local display = {table['frames::displayIndex']}
local cost = {table.get('frameCost','nil')}
local function hold(keys,n)
    emu:setKeys(keys)
    for i=1,n do emu:runFrame() end
end
hold(0,96)
if {str(mode=='steady').lower()} then hold(2,4); hold(0,4) end
hold(8,2)
local last,seq = -1,-1
for f=1,760 do
    local tick = emu:read32({status}+40)
    emu:setKeys(tick==172 and 130 or 576)
    emu:runFrame()
    local idx = emu:read8(display)
    local t = emu:read16(diag+20)
    if cost and emu:read16(cost+2)~=seq then
        seq=emu:read16(cost+2)
        print("PROFILE|"..f.."|"..t.."|"..(emu:read16(cost)*64))
    elseif not cost and idx~=last then
        print("PROFILE|"..f.."|"..t.."|"..tick)
    end
    if not cost and ((tick>=30 and tick<=46) or (tick>=300 and tick<=317)) then
        emu:screenshot("{out}/shot"..f..".png")
    end
    last=idx
end
"""
    return [tuple(map(int,v.split('|')[1:])) for v in run(SimpleNamespace(rom=rom),lua)]

def colors(im):
    return bytes(x>>3 for x in im.convert('RGB').crop((0,16,240,160)).tobytes())

for mode in ['steady','handicam']:
    out = Path('results',mode).resolve()
    out.mkdir(parents=True,exist_ok=True)
    timer = capture(Path('build/gba-bench/main.gba'),mode,out)
    display = capture(Path('main.gba'),mode,out)
    for direction,n in [('out',0),('back',-1)]:
        start = [i for i,(_,t,_) in enumerate(timer) if t==1][n]
        rows = timer[start:start+10]
        assert [r[1] for r in rows] == [*range(1,10),0]
        cycles = [r[2] for r in rows]
        at = [i for i,(_,t,_) in enumerate(display) if t==1][n]
        intervals = [b[0]-a[0] for a,b in zip(display[at-1:at+10],display[at:at+11])]
        print(mode,direction,cycles,'avg',round(statistics.mean(cycles)),'peak',max(cycles),'refreshes',intervals)
        assert max(cycles)<561792 and intervals==[2]*11
    raw = Path('raw' if mode=='steady' else 'hand.raw').read_bytes()
    frames = {colors(Image.open(p)):p.name for p in out.glob('shot*.png')}
    for start in (33,302):
        for i in range(start,start+10):
            im = Image.frombytes('RGBA',(240,160),raw[153600*i:153600*(i+1)])
            assert colors(im) in frames,(mode,i)
    print(mode,'20 matches')
