"""Check streamed OBJ contents in a release ROM using the cartridge route fixtures."""
import json
import subprocess
from pathlib import Path
from types import SimpleNamespace

from tools.capture_route import KEYS
from tools.profile_renderer import run, symbols


def verify(name):
    rom = Path('main.gba')
    table = symbols(rom.with_suffix('.elf'))
    resident, = [addr for name, addr in table.items() if name.endswith('::residentGuards')]
    route = json.loads(Path(f'tests/routes/{name}.json').read_text())
    paths=['tactics[0].'+f for f in ('pressure','memory','order','duck','collapse')]+['enemies[0].health','enemies[0].untilShot']
    args=['((Game*)gameStorage)->session.status.'+p for p in paths]
    query='printf "'+'%u %u '*len(args)+'\\n", '+', '.join(f'&{p},sizeof({p})' for p in args)
    data=subprocess.check_output(['arm-none-eabi-gdb','-nx','-batch','-ex',query,'main.elf'],text=True)
    values=list(map(int,data.splitlines()[-1].split()))
    reads=','.join(f'emu:read{8*n}({a})' for a,n in zip(values[::2],values[1::2]))
    script = f"""
local function guard() return {reads} end
local display={table['frames::displayIndex']}
local resident={resident}
local images={table['enemyArt::images']}
local offsets={table['enemyArt::offsets']}
""" + """
local ids={}
for i=0,279 do
    local ptr=images+4*emu:read16(offsets+2*i)
    assert(ids[ptr]==nil)
    ids[ptr]=i
end
local n,changes,peak=0,0,0
local last={}
local function step(keys)
    emu:setKeys(keys)
    emu:runFrame()
end
for i=1,80 do step(0) end
local before=emu:read8(display)
for i=1,6 do
    step(0)
    if emu:read8(display)~=before then break end
end
step(0)
local function play(keys,count)
    for j=1,count do
        local old=emu:read8(display)
        step(keys)
        step(keys)
        assert(emu:read8(display)~=old, 'stalled at '..n)
        local changed=0
        for i=0,2 do
            local src=emu:read32(resident+4*i)
            if src~=last[i] then
                assert(src>=0x08000000 and src<0x0a000000)
                for k=0,510,2 do
                    assert(emu:read16(src+k)==emu:read16(0x06010000+i*512+k), 'stale guard '..i..' at '..n)
                end
                if last[i] then changed=changed+1 end
                last[i]=src
                if ids[src] then
                    local beat=ids[src]%28
                    local model=ids[src]//140
                    print(string.format('PROFILE|ART|%d|%d|%d|%d',n,i,model,beat))
                end
            end
        end
        -- 458 cast tiles + 496 stream tiles precede the HUD bank.
        local pose=-1
        for i=0,127 do
            local a=0x07000000+8*i
            if (emu:read16(a)&256)~=0 and (emu:read16(a+4)&1023)==0 then
                pose=ids[emu:read32(resident)]%28
            end
            if (emu:read16(a)&0xc300)==0 and (emu:read16(a+2)&0xc000)==0 then
                local id=(emu:read16(a+4)&0xf3ff)-954
                if id==42 or id==43 or id==51 then
                    print(string.format('PROFILE|FX|%d|%d|%d|%d',n,id,emu:read16(a+2)&511,emu:read16(a)&255))
                end
            end
        end
        print(string.format('PROFILE|POST|%d|%d|%d|%d|%d|%d|%d|%d|%d',n,pose,guard()))
        changes=changes+changed
        peak=math.max(peak,changed)
        n=n+1
    end
end
"""
    for chord, duration in route:
        mask = sum(KEYS[key] for key in chord.split('+'))
        script += f'play({mask},{duration})\n'
    script += """
print(string.format('PROFILE|END|%d|%d|%d',n,changes,peak))
"""
    lines = run(SimpleNamespace(rom=rom), script)
    if not lines or not lines[-1].startswith('PROFILE|END|'):
        raise AssertionError(lines)
    frames, uploads, peak = map(int, lines[-1].split('|')[2:])
    assert frames == sum(n for _, n in route)
    def records(kind, keys):
        return [dict(zip(keys, map(int, line.split('|')[2:])))
                for line in lines[:-1] if line.startswith('PROFILE|'+kind+'|')]
    beats = records('ART', ('frame','slot','model','beat'))
    hits = records('FX', ('frame','tile','x','y'))
    print(name, frames, 'frames,', uploads, 'uploads, peak', peak*512, 'bytes,',
          sorted({b['beat'] for b in beats}), len(hits), 'impact sprites')
    post = records('POST', ('frame','pose','pressure','memory','order','duck','collapse','hp','timer'))
    return dict(post=post,frames=frames, uploads=uploads, peakBytes=peak*512, events=beats, impacts=hits)


def main():
    report = {name: verify('shop/'+name) for name in ('clear','early','cover','ai','flank')}
    for name in ('impact','bodies','wound','suppress','pursuit'):
        report[name] = verify('enemies/'+name)
    body = report['bodies']['post']
    assert body[237]['collapse'] == 18
    assert all(not row['hp'] and not row['collapse'] for row in body[255:])
    # OBJ tile zero leaves the display during the pan and returns after it.
    assert all(row['pose']==25 for row in body[256:300]+body[320:])
    assert all(row['pose']==-1 for row in body[305:315])
    for name, duration, hp in [('suppress',14,2), ('wound',22,1)]:
        before = report[name]['post'][225]
        rows = report[name]['post'][226:]
        assert before['hp']==2 and before['timer']==15 and rows[0]['memory']==60
        assert [row['pressure'] for row in rows[:duration+1]]==list(range(duration,-1,-1))
        assert all(row['hp']==hp and row['timer']==27 for row in rows[:duration])
        assert rows[1]['order']==(5 if hp==1 else 1)
        withdraw = next(i for i,r in enumerate(rows) if r['order']==1 and r['duck']==6)
        assert rows[withdraw+1]['order']==2 and rows[withdraw+1]['duck']==5
        assert any(r['timer']==12 and not r['duck'] for r in rows[withdraw+1:])
    for model in (0,1):
        beats = [e['beat'] for e in report['clear']['events'] if e['model']==model]
        assert beats[-3:] == [0,24,25], (model, beats)
    active = {e['beat'] for run in report.values() for e in run['events']}
    # Actual ROM changes include two defeat paths, firing, reload and both gaits.
    assert set(range(28)) - active <= {1,11,12,26,27}, active
    assert [e['beat'] for e in report['pursuit']['events'] if e['slot']==0][-3:]==[22,23,2]
    # The early shot now clips the screen edge. The stationary cover
    # recording shows all three phases of the impact at this aim spread.
    assert report['early']['impacts']==[dict(frame=754,tile=42,x=0,y=42)]
    assert {e['tile'] for e in report['cover']['impacts']} == {42,43,51}
    assert [e['tile'] for e in report['impact']['impacts']] == [42,42,43,43,51,51]*2
    for run in report.values():
        rows = run.pop('post')
        run['orders'] = sorted({row['order'] for row in rows})
        run['peakPressure'] = max(row['pressure'] for row in rows)
    Path('build/guard_uploads.json').write_text(json.dumps(report,indent=2)+'\n')


if __name__ == '__main__':
    main()
