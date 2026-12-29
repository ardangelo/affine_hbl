"""Feed two controller streams into mGBA, reading simulation state through ELF symbols."""
import argparse
import json
import os
from pathlib import Path
import subprocess
from types import SimpleNamespace

from . import ROOT, WAYFINDING
from tools.profile_renderer import run, symbols
from tools.capture_route import KEYS

BUTTONS = dict(zip('Left Right Down A B Up L R'.split(), (1,2,4,8,16,32,64,128)))
BUTTONS.update({'-':0,'Start':0})
OUT = ROOT/'build/coop/stress'


def commands(scenario):
    route=json.loads((WAYFINDING/'avenue.json').read_text())
    lean=json.loads((WAYFINDING/'lean.json').read_text())
    # Stop at the Street ticket booth, fire, then rejoin the through route.
    assert route[38]==['Up+L',59] and lean[38]==['Up+L',36]
    # The semiautomatic pistol needs the second press in the Lean route.
    assert lean[43]==['R+A',3]
    lynch=lean[:44]+[['Right+L',2],['Up+L',23]]+route[39:]+[['Right',10]]
    # Hold the opening rail while Lynch crosses into the Hall. Slide left to
    # engage the pursuing guard and reload before starting the same route.
    kane=[['-',1],['Left',12],['A',1],['-',375],['Left',19],['-',1],['R+A',13],
          ['-',17],['B',1],['-',248],['Right',19],['-',24]] + route[3:]
    if scenario=='return':
        lynch=lean+[['-',80]]
        kane=[['-',1],['Left',12],['-',55]]+route[1:]
    if scenario=='pad':
        lynch=[['Start',1],['-',6],['R+Select',1],['-',8],['Left',12],['A',1],['-',1]]+route[3:]
        lynch+=[['R+Select',1],['-',15],['R+Select',1],['-',12]]
        kane=[]
    def expand(data, keys):
        return [sum(keys[k] for k in chord.split('+')) for chord,n in data for _ in range(n)]
    a,b=expand(lynch,KEYS),expand(kane,BUTTONS)
    assert a[0]==KEYS['Start']
    a[0]|=KEYS['Left']
    for i in range(max(len(a),len(b))):
        yield a[i] if i<len(a) else 0,b[i] if i<len(b) else 0


def fields():
    for prefix,player,world in [('l','session.status','world'),('k','session.kane','session.second')]:
        for f in ('ticks','health','shots','ammo','hurt','recovery','owners','bank','danger','district',
                  'delivered','arrived','teammate.actor.active','cover.down','lock'):
            yield prefix+f.split('.')[-1],player+'.'+f
        yield prefix+'leg',world+'.heading.leg'
        for axis in ('x','z'):
            yield prefix+axis,world+'.mobjs_[3].'+axis
    yield "view","session.showKane"
    for i in range(11):
        for key,field in [('hp','guard.health'),('timer','guard.untilShot'),('x','actor.x'),('z','actor.z'),
                          ('target','tactic.aimKane'),('bursts','tactic.bursts')]:
            yield key+str(i),f'session.posts[{i}].{field}'


def probe(elf):
    names,paths=zip(*fields())
    args=['((Game*)gameStorage)->'+p for p in paths]
    query='printf "'+'%u %u '*len(args)+'\\n", '+', '.join(f'&{p},sizeof({p})' for p in args)
    data=subprocess.check_output(['arm-none-eabi-gdb','-nx','-batch','-ex',query,str(elf)],text=True)
    numbers=list(map(int,data.splitlines()[-1].split()))
    assert len(numbers)==2*len(names)
    return list(names),','.join(f'emu:read{8*n}({a})' for a,n in zip(numbers[::2],numbers[1::2]))


def replay(mode,bench=False,capture=False):
    rom=Path('build/gba-bench-cart/main.gba' if bench else 'main.gba')
    elf=rom.with_suffix('.elf')
    table=symbols(elf)
    names,values=probe(elf)
    dest=OUT/('bench' if bench else mode)
    dest.mkdir(exist_ok=True,parents=True)
    inputs=list(commands(mode))
    tape=[]
    for i,(left,right) in enumerate(inputs):
        focus=int(mode=='kane' or mode=='switch' and ((i//53)%2))
        key=(left,0 if mode=="pad" else 32768+focus*16384+right)
        if tape and key==tape[-1][:2]:
            tape[-1]=(*key,tape[-1][-1]+1)
        else:
            tape.append((*key,1))
    script=f"""
local display,sprites,input={table['frames::displayIndex']},{table['spriteDiagnostics']},{table['coopInput']}
local cost={table.get('frameCost','nil')}
local out={json.dumps(str(dest))}
local capture={str(capture and mode in ('kane','lynch')).lower()}
""" + (ROOT/'tools/shop_replay.lua').read_text().split('local colors')[0].replace('..ticks()..','..frame..')+"""
local function step(keys)
    emu:setKeys(keys)
    emu:runFrame()
    frame=frame+1
end
for i=1,80 do step(0) end
local prev=emu:read8(display)
repeat step(0) until prev~=emu:read8(display)
step(0)
local n=0
local function play(keys,remote,count)
    for i=1,count do
        local start=frame
        local address=cost and cost+2 or display
        local function sequence() return cost and emu:read16(address) or emu:read8(address) end
        local previous=sequence()
        emu:write16(input,remote)
        repeat step(keys) until sequence()~=previous or frame-start>=10
        assert(frame-start<10,'stalled')
        local peak,entries=objects()
        local row={n,frame-start,emu:read16(sprites+6),peak,entries,cost and emu:read16(cost)*64 or 0,
""" + values + """
        }
        print('PROFILE|'..table.concat(row,' '))
        if capture or n%53==10 or n%53==52 then shot(string.format('%04d',n)) end
        n=n+1
    end
end
""" + ''.join('play(%d,%d,%d)\n'%k for k in tape)
    lines=run(SimpleNamespace(rom=rom),script)
    header=['index','delta','drops','peak','entries','cycles']+names
    rows=[list(map(int,line.split('|')[1].split())) for line in lines]
    (dest/'trace.txt').write_text(' '.join(header)+'\n'+''.join(' '.join(map(str,r))+'\n' for r in rows))
    assert len(inputs)==len(rows),(len(inputs),len(rows))
    data=[dict(zip(header,r)) for r in rows]
    print(mode,len(data),'samples',sum(r['delta']!=2 for r in data[1:]),'late',
          sum(r['drops'] for r in data),'drops',max(r['peak'] for r in data),'OBJ',
          max(r['cycles'] for r in data),'cycles')
    for prefix in 'lk':
        print(prefix,[(k, max(r[prefix+k] for r in data)) for k in ('ticks','bank','district','shots','hurt','delivered','arrived')])
    for i,row in enumerate(data):
        assert row['lticks']==row['kticks']==i,(mode,i,'lost tic')
        assert row['drops']==0 and row['peak']<=1210,(mode,i,'OBJ')
        if i and not bench:
            assert row['delta']==2,(mode,i,'pacing',row['delta'])
        if bench:
            assert row['cycles']<=2*280896,(mode,i,'time',row['cycles'])
        together=row['lbank']==row['kbank']
        assert row['lactive']==row['kactive']==int(together),(mode,i,'peer')
        if not together:
            assert row['lowners']==row['kowners']==7,(mode,i,'bank skipped')
        if i and mode in ('lynch','kane','switch'):
            assert row['view']==(mode=='kane' or mode=='switch' and (i//53)%2),(mode,i,'focus')
        for field in ('delivered','arrived'):
            assert row['l'+field]==row['k'+field],(mode,i,field)
        for j in range(11):
            field=f'hp{j}'
            if i:
                assert row[field]<=data[i-1][field],(mode,i,'resurrection',j)
    assert data[-1]['larrived']==data[-1]['ldelivered']==1
    if mode=='pad':
        assert all(r['lbank']==0 for r in data)
        assert [r['view'] for i,r in enumerate(data) if i and r['view']!=data[i-1]['view']]==[1,0,1]
        assert data[-1]['kdistrict']==15 and min(r['lhealth'] for r in data)==1
    elif mode=='return':
        assert [r['lbank'] for i,r in enumerate(data) if i and r['lbank']!=data[i-1]['lbank']]==[1,2,1,2]
        assert any(r['hp8']==0 and r['lbank']==1 and r['kbank']==2 for r in data)
        assert data[-1]['hp8']==0 and data[-1]['kdistrict']==15
    else:
        for actor in 'lk':
            assert {r[actor+'district'] for r in data}==set(range(16))
            assert data[-1][actor+'shots']>=2
        assert sum(r['lbank']==2 and r['kbank']==0 for r in data)>=500
        kill=next(r for r in data if r['hp0']==0)
        assert kill['kbank']==0 and kill['lbank']==1 and kill['lshots']==0 and kill['kshots']>=2
        street=next(r for r in data if r['hp8']==0)
        assert street['kbank']==0 and street['lbank']==2 and street['lshots']==2
        assert any(r['khealth']<3 and r['lbank']!=r['kbank'] for r in data)
    return data


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('mode',choices=['all','lynch','kane','switch','bench','return','pad'])
    parser.add_argument("--capture",action="store_true")
    args=parser.parse_args()
    os.chdir(ROOT)
    if args.mode!='all':
        replay(args.mode if args.mode!='bench' else 'switch',args.mode=='bench',args.capture)
    else:
        def simulate(mode):
            return mode,replay('switch' if mode=='bench' else mode,mode=='bench',args.capture)
        from concurrent.futures import ThreadPoolExecutor
        with ThreadPoolExecutor(max_workers=3) as pool:
            runs=dict(pool.map(simulate,['lynch','kane','switch','return','pad','bench']))
        compared=[key for key,_ in fields() if key!='view']
        for mode in ('kane','switch','bench'):
            for a,b in zip(runs['lynch'],runs[mode]):
                for key in compared:
                    assert a[key]==b[key],(mode,key,a['index'],a[key],b[key])
        release=[r for mode,rows in runs.items() if mode!='bench' for r in rows]
        split=runs['lynch']
        report=dict(release_samples=len(release),late=0,drops=0,peak_obj=max(r['peak'] for r in release),
                    peak_build_cycles=max(r['cycles'] for r in runs['bench']),
                    samples_per_focus=len(split),fields_compared=len(compared),differences=0,
                    different_banks=sum(r['lbank']!=r['kbank'] for r in split),
                    stock_and_street=sum(r['lbank']==2 and r['kbank']==0 for r in split),
                    offscreen_kill=next(r['index'] for r in split if not r['hp0']),
                    street_kill=next(r['index'] for r in split if not r['hp8']),
                    samples={k:len(v) for k,v in runs.items()})
        (OUT/'summary.json').write_text(json.dumps(report,indent=2)+'\n')
        print(json.dumps(report,indent=2))


if __name__=='__main__':
    main()
