"""Feed two controller streams into mGBA, reading simulation state through ELF symbols."""
import argparse
import json
import os
from pathlib import Path
import subprocess
from types import SimpleNamespace

from . import ROOT
from tools.profile_renderer import run, symbols
from tools.capture_route import KEYS

BUTTONS = dict(zip('Left Right Down A B Up L R'.split(), (1,2,4,8,16,32,64,128)))
BUTTONS.update({'-':0,'Start':0})
OUT = ROOT/'build/coop/stress'
MODES = ('lynch', 'kane', 'switch', 'bench')
METRICS = 'index delta drops peak entries cycles'.split()

# Pin the trace contract independently of the ELF expressions in fields().
# Only the camera selector and measurement columns can vary with focus.
PLAYER = ('ticks health shots ammo hurt recovery eastMask owners bank danger district '
          'delivered arrived active down lock leg x z').split()
GUARD = ('hp timer x z target bursts aimX aimY aimZ reaction collapse stride moving run '
         'fire death facing pressure immunity memory order duck lastX lastZ active').split()
STATE = ([prefix + field for prefix in 'lk' for field in PLAYER] + ['view'] +
         [field + str(i) for i in range(6) for field in GUARD])
COMPARED = [key for key in STATE if key != 'view']


def commands(approach=False,original=False):
    root=ROOT/'tests/routes/shop'
    # Replay the original rear-aisle miss as well as the adjusted
    # bearing that catches the second guard as he leaves cover.
    lynch=json.loads((root/'lynch.json').read_text())
    kane=json.loads(((root if original else ROOT/'tests/routes/enemies')/'kane.json').read_text())
    if approach:
        # Start Kane ten tics later so the partners occupy different
        # landings on each crossing. Both controller streams end together.
        keys=json.loads((root/'approach.json').read_text())
        lynch=[['Start',1],*keys[1:]]
        kane=[['Start',1],['-',12],*keys[2:-1],['-',5]]
    def expand(data, keys):
        return [sum(keys[k] for k in chord.split('+')) for chord,n in data for _ in range(n)]
    a,b=expand(lynch,KEYS),expand(kane,BUTTONS)
    assert a[0]==KEYS['Start']
    a[0]|=KEYS['Left']
    for i in range(max(len(a),len(b))):
        yield a[i] if i<len(a) else 0,b[i] if i<len(b) else 0


def fields():
    for prefix,player,world in [('l','session.status','world'),('k','session.kane','session.second')]:
        for f in ('ticks','health','shots','ammo','hurt','recovery','eastMask','owners','bank','danger','district',
                  'delivered','arrived','teammate.actor.active','cover.down','lock'):
            yield prefix+f.split('.')[-1],player+'.'+f
        yield prefix+'leg',world+'.heading.leg'
        for axis in ('x','z'):
            yield prefix+axis,world+'.mobjs_[3].'+axis
    yield "view","session.showKane"
    for i in range(6):
        for key,field in [('hp','guard.health'),('timer','guard.untilShot'),('x','actor.x'),('z','actor.z'),
                          ('target','tactic.aimKane'),('bursts','tactic.bursts'),
                          ('aimX','tactic.aimX'),('aimY','tactic.aimY'),('aimZ','tactic.aimZ'),
                          ('reaction','tactic.reaction'),('collapse','tactic.collapse'),
                          ('stride','tactic.stride'),('moving','tactic.moving'),('run','tactic.running'),
                          ('fire','tactic.discharge'),('death','tactic.death'),('facing','actor.facing'),
                          ('pressure','tactic.pressure'),('immunity','tactic.immunity'),
                          ('memory','tactic.memory'),('order','tactic.order'),('duck','tactic.duck'),
                          ('lastX','tactic.lastX'),('lastZ','tactic.lastZ'),('active','actor.active')]:
            yield key+str(i),f'session.posts[{i}].{field}'


def probe(elf):
    names,paths=zip(*fields())
    args=['((Game*)gameStorage)->'+p for p in paths]
    query='printf "'+'%u %u '*len(args)+'\\n", '+', '.join(f'&{p},sizeof({p})' for p in args)
    data=subprocess.check_output(['arm-none-eabi-gdb','-nx','-batch','-ex',query,str(elf)],text=True)
    numbers=list(map(int,data.splitlines()[-1].split()))
    assert len(numbers)==2*len(names)
    return list(names),','.join(f'emu:read{8*n}({a})' for a,n in zip(numbers[::2],numbers[1::2]))


def replay(mode,bench=False,capture=False,approach=False,original=False):
    rom=Path('build/gba-bench-cart/main.gba' if bench else 'main.gba')
    elf=rom.with_suffix('.elf')
    table=symbols(elf)
    names,values=probe(elf)
    dest=(OUT.with_name('approach') if approach else OUT.with_name('original') if original else OUT)/('bench' if bench else mode)
    dest.mkdir(exist_ok=True,parents=True)
    inputs=list(commands(approach,original))
    tape=[]
    for i,(left,right) in enumerate(inputs):
        focus=int(mode=='kane' or mode=='switch' and ((i//53)%2))
        key=(left,32768+focus*16384+right)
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
    path = dest/'trace.txt'
    path.write_text(' '.join(METRICS + names) + '\n' +
                    ''.join(line.split('|', 1)[1].strip() + '\n' for line in lines))
    data = read_trace(path)
    assert len(inputs)==len(data),(len(inputs),len(data))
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
        assert row['lactive']==row['kactive']==1,(mode,i,'peer')
        if i and mode in ('lynch','kane','switch'):
            assert row['view']==(mode=='kane' or mode=='switch' and (i//53)%2),(mode,i,'focus')
        for field in ('delivered','arrived'):
            assert row['l'+field]==row['k'+field],(mode,i,field)
        for j in range(6):
            field=f'hp{j}'
            assert row[f'active{j}']==bool(row[field]),(mode,i,'activity',j)
            if i:
                prior=data[i-1]
                assert row[field]<=prior[field],(mode,i,'resurrection',j)
                if not row[field]:
                    expected=18 if prior[field] else max(0,prior[f'collapse{j}']-1)
                    assert row[f'collapse{j}']==expected,(mode,i,'collapse',j)
                    if not prior[field]:
                        for key in ('x','z','facing','death'):
                            assert row[key+str(j)]==prior[key+str(j)],(mode,i,'moved body',j)
    if approach:
        for player in 'lk':
            assert {r[player+'district'] for r in data}=={2,6}
            assert data[-1][player+'district']==2
        assert any(r['ldistrict']!=r['kdistrict'] for r in data)
        return data
    assert data[-1]['lshots'] and data[-1]['kshots']
    assert data[-1]['hp0']==data[-1]['hp2']==0
    assert data[-1]['hp1']==(2 if original else 0)
    assert {1,2,3} <= {r['order1'] for r in data}
    assert any(r['duck1']==6 for r in data)
    assert any(r['order4']==4 for r in data) and any(r['order5']==3 for r in data)
    assert min(data[-1]['lz'],data[-1]['kz'])>=117*256+128
    for player in 'lk':
        assert (data[-1][player+'x']+32768)%65536-32768<=-122*256-128
        assert data[-1][player+'district']==12 and data[-1][player+'arrived']
    assert any(r['ldistrict']==7 for r in data)
    assert any(r['kdistrict']==7 for r in data)
    assert any(r['lx']>32768 and 8*256<r['kx']<16*256 and
               abs((r['lz']+32768)%65536-32768)<22*256 and abs((r['kz']+32768)%65536-32768)<22*256 for r in data)
    assert all((r['lowners']^r['kowners'])==(7^r['leastMask']^r['keastMask']) and
               (r['lowners']&r['kowners'])==(r['leastMask']^r['keastMask'])
               for r in data[1:])
    assert any(9*256<r['lx']<13*256 and 75*256<r['lz']<79*256 for r in data)
    assert any(25*256<r['kx']<32*256 and 75*256<r['kz']<79*256 for r in data)
    return data


def read_trace(path):
    with path.open() as source:
        header = source.readline().split()
        assert header == METRICS + STATE, (path, 'unexpected co-op fields', header)
        data = []
        for index, line in enumerate(source):
            row = dict(zip(header, map(int, line.split()), strict=True))
            assert row['index'] == index, (path, index, 'out of sequence')
            data.append(row)
    assert data, (path, 'empty trace')
    return data


def summarize(runs):
    assert len(COMPARED) == len(set(COMPARED)) == 188
    split = runs['lynch']
    for mode in MODES[1:]:
        for a, b in zip(split, runs[mode], strict=True):
            for key in COMPARED:
                assert a[key] == b[key], (mode, key, a['index'], a[key], b[key])
    release = [r for mode in MODES if mode != 'bench' for r in runs[mode]]
    return dict(release_samples=len(release),
                late=sum(r['delta'] != 2 for r in release if r['index']),
                drops=sum(r['drops'] for r in release),
                peak_obj=max(r['peak'] for r in release),
                peak_build_cycles=max(r['cycles'] for r in runs['bench']),
                samples_per_focus=len(split), fields_compared=len(COMPARED), differences=0,
                defeated=sum(split[-1]['hp'+str(i)] == 0 for i in range(6)),
                samples={k: len(v) for k, v in runs.items()})


def check_summary(folder, expected):
    summary = json.loads((folder/'summary.json').read_text())
    actual = summarize({mode: read_trace(folder/mode/'trace.txt') for mode in MODES})
    assert actual == summary, (folder, 'summary does not match traces', actual, summary)
    for key in ('release_samples', 'samples_per_focus', 'samples', 'fields_compared', 'defeated'):
        assert summary[key] == expected[key], (folder, key, summary[key], expected[key])
    assert summary['late'] == summary['drops'] == summary['differences'] == 0, folder
    assert summary['peak_build_cycles'] <= 561792 and summary['peak_obj'] <= 1210, folder


def main():
    parser=argparse.ArgumentParser()
    parser.add_argument('mode',choices=['all','lynch','kane','switch','bench'])
    parser.add_argument("--capture",action="store_true")
    route=parser.add_mutually_exclusive_group()
    route.add_argument("--approach",action="store_true")
    route.add_argument("--original",action="store_true")
    args=parser.parse_args()
    os.chdir(ROOT)
    if args.mode!='all':
        replay(args.mode if args.mode!='bench' else 'switch',args.mode=='bench',args.capture,args.approach,args.original)
    else:
        def simulate(mode):
            return mode,replay('switch' if mode=='bench' else mode,mode=='bench',args.capture,args.approach,args.original)
        from concurrent.futures import ThreadPoolExecutor
        with ThreadPoolExecutor(max_workers=3) as pool:
            runs=dict(pool.map(simulate, MODES))
        report = summarize(runs)
        output=OUT.with_name('approach') if args.approach else OUT.with_name('original') if args.original else OUT
        (output/'summary.json').write_text(json.dumps(report,indent=2)+'\n')
        print(json.dumps(report,indent=2))


if __name__=='__main__':
    main()
