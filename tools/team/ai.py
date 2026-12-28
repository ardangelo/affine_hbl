"""Replay recorded keys in mGBA. Record release cadence separately from the timing build."""
from pathlib import Path
from types import SimpleNamespace
import argparse
import json
import os
import subprocess

from . import ROOT, ROUTES, WAYFINDING
from tools.capture_route import KEYS
from tools.profile_renderer import run, symbols


OUT = ROOT/'build/kane'
SCENARIOS = {p.stem:p for p in sorted(ROUTES.glob('*.json'))}
SCENARIOS['avenue'] = WAYFINDING/'avenue.json'

BASE = ('index frame delta tick bank leg x z kleg kx kz pose marker drops peak entries '
        'bytes lines tiles hp phase shots keys geom1 geom2 district delivered arrived').split()
# These are storage positions, not identities. A bank crossing exchanges the
# live guards with one relief row, and Stock deploys two reserves individually.
GUARDS = {
    **{f'live{i}': f'enemies[{i}]' for i in range(3)},
    **{f'reserve{i}': f'reserve[{i}].guard' for i in range(2)},
    **{f'relief{b}{i}': f'relief[{b}][{i}].guard' for b in range(2) for i in range(3)},
}
COUNTERS = ('fired', 'hits', 'kills', 'covers')
VITALS = ('health', 'hurt', 'danger', 'down')
INCOMING = ('aimedAt', 'injuries', 'retreats', 'aimedLynch')
COLUMNS = BASE + list(GUARDS) + [
    'defeated', 'kfired', 'khits', 'kkills', 'kcovers', 'phits', 'pkills',
    'pfire', 'phit', 'pkill', 'pcover', 'kfire', 'khit', 'kkill', 'kcover',
    'khp', 'khurt', 'danger', 'down', *INCOMING, 'playingKane']


def combat(rows):
    # A hit removes one HP. Measure changes across the entire roster so
    # replacing a dead guard in a live slot never grants a second kill.
    previous = (0,)*6
    start = len(BASE)
    end = start+len(GUARDS)
    initial = sum(rows[0][start:end]) if rows else 0
    for row in rows:
        health = row[start:end]
        fired, hits, kills, covers, attached = row[end:end+5]
        defeated = health.count(0)
        damage = initial-sum(health)
        totals = row[21], damage-hits, defeated-kills, fired, hits, kills
        flags = [int(now > old) for now, old in zip(totals, previous)]
        row[end:end+5] = [defeated, fired, hits, kills, covers, *totals[1:3],
                          *flags[:3], int(bool(attached)), *flags[3:], int(row[11] == 9)]
        previous = totals


def check_release(name, rows):
    records = [dict(zip(COLUMNS, row, strict=True)) for row in rows]
    last = records[-1]
    late = [r['index'] for r in records[1:] if r['delta'] != 2]
    drops = [r['index'] for r in records if r['drops']]
    geometry = [r['index'] for r in records if r['geom1'] or r['geom2']]
    peak = max(r['peak'] for r in records)
    shooting = sum(r['pose'] == 6 and r['marker'] for r in records)
    cover = sum(r['kcover'] and r['marker'] for r in records)
    # The title screen can precede teammate initialization. A wound
    # sustained after entering cover is not a retreat into cover.
    playing = [r for r in records if r['tick'] > 0]
    wounded_cover = [r['index'] for before, r in zip(playing, playing[1:])
                     if not before['kcover'] and r['kcover'] and 0 < r['khp'] < 3]
    print(name, len(rows), 'late', len(late), late[:16], 'drops', len(drops), drops[:16],
          'geometry', geometry[:16], 'peak', peak, 'marker', sum(r['marker'] for r in records),
          'end', rows[-1][4:12], 'district and objectives', rows[-1][25:28], flush=True)
    print('HP', last['hp'], 'defeated', last['defeated'], 'remaining',
          {g: last[g] for g in GUARDS if last[g]}, 'shots/hits/kills',
          'Player', last['shots'], last['phits'], last['pkills'],
          'Partner', last['kfired'], last['khits'], last['kkills'], 'covers', last['kcovers'],
          'visible shooting/cover frames', shooting, cover, flush=True)
    if playing:
        print('Minimum HP player/partner', min(r['hp'] for r in playing), min(r['khp'] for r in playing),
              'incoming', {key: last[key] for key in INCOMING},
              'wounded cover entries', wounded_cover, flush=True)
    assert peak <= 1210, f'Published OBJ row over budget at {peak} cycles'
    if name in ('switch','handoff','zoom-swap'):
        changes = [r['index'] for prev,r in zip(playing,playing[1:]) if r['playingKane'] != prev['playingKane']]
        assert len(changes)==2 and not last['playingKane'], 'Expected two successful handoffs'
        assert any(r['playingKane'] and r['pfire'] for r in playing), 'Kane never pulled the trigger'
        if name == 'zoom-swap':
            for actor, start, stop in ((1, changes[0], changes[1]), (0, changes[1], len(records))):
                held = 0
                for r in records[start:stop]:
                    aiming = r['leg']==2 and r['playingKane']==actor and r['keys'] & KEYS['R']
                    held = held+1 if aiming and not r['keys'] & KEYS['Select'] else 0
                    if held >= 8:
                        break
                assert held >= 8, 'Both players must hold aim after the second turn'
    if name == 'handoff':
        assert any(r['playingKane'] and r['pkill'] for r in playing)
        assert any(r['playingKane'] and r['z']>3300 for r in playing), 'Vault incomplete'
    if name in ('avenue', 'showcase', 'hold', 'clear', 'duo', 'switch', 'handoff', 'zoom-swap'):
        assert any(r['marker'] for r in records), 'No green marker'
        assert not geometry and not late and not drops, 'Geometry, cadence or admission failure'
    if name in ('avenue', 'showcase', 'clear', 'duo'):
        assert rows[-1][25:28] == [15, 1, 1], 'Delivery or arrival incomplete'
        assert {r['district'] for r in records} == set(range(16)), 'Skipped a district'
        assert last['kleg'] == 2 and abs(last['kz']-last['z']) <= 4*256, 'Kane left behind'
    if name == 'showcase':
        assert shooting and last['shots'] > 0, 'Missing combat'
    if name in ('clear', 'duo'):
        assert playing and all(0 < r['hp'] <= 3 for r in playing), 'Lynch fell'
        assert all(records[0][g] for g in GUARDS), 'Incomplete starting roster'
        assert all(0 <= r[g] <= 3 for r in records for g in GUARDS), 'Invalid guard health'
        assert last['defeated'] == len(GUARDS), 'Live guards remain'
        assert last['pkills'] > 0 and last['kkills'] > 0, 'Both teammates must defeat a guard'
        assert shooting and cover and last['kcovers'], 'Missing visible Kane fire or cover'
        previous = records[0]
        for r in records:
            for key in ('shots', 'phits', 'pkills', 'kfired', 'khits', 'kkills', 'kcovers'):
                if r[key] < previous[key]:
                    raise AssertionError(f'{key} reset at {r["index"]}')
            if not (0 <= r['pkills'] <= r['phits'] <= r['shots'] and
                    0 <= r['kkills'] <= r['khits'] <= r['kfired']):
                raise AssertionError(f'Invalid combat counters at {r["index"]}')
            previous = r
    if name == 'duo':
        assert last['aimedAt'] and last['aimedLynch'], 'Guards must target both teammates'
        assert any(r['hp'] < 3 for r in playing), 'Lynch never took damage'
        assert last['injuries'] and any(r['khp'] < 3 for r in playing), 'Kane never took damage'
        assert last['retreats'] and wounded_cover, 'Kane never entered cover while wounded'
        assert all(0 <= r['khp'] <= 3 and bool(r['down']) == (r['khp']==0) for r in playing)
        assert any(records[i]['marker'] for i in wounded_cover), 'No visible wounded cover'


def replay(route, dest, pictures=False, bench=False):
    rom = Path('build/gba-bench-cart/main.gba' if bench else 'main.gba')
    elf = rom.with_suffix('.elf')
    table = symbols(elf)
    fields = ('session.status','world.mobjs_[3]','session.status.teammate',
              'session.status.teammate.action','session.status.teammate.bank',
              'session.status.district','session.status.delivered','session.status.arrived')
    guard_start = len(fields)
    counter_start = guard_start+len(GUARDS)
    byte_start = counter_start+len(COUNTERS)
    incoming_start = byte_start+1+len(VITALS)
    if not bench:
        fields += tuple(f'session.status.{g}.health' for g in GUARDS.values())
        fields += tuple(f'session.status.teammate.{k}' for k in COUNTERS)
        fields += ('session.status.cover.attached',)
        fields += tuple(f'session.status.teammate.{k}' for k in VITALS+INCOMING)
        fields += ('session.status.playingKane',)
    addresses = subprocess.check_output(['arm-none-eabi-gdb','-nx','-batch','-ex',
        'printf "'+'%u '*len(fields)+'\\n", '+', '.join('&((Game*)gameStorage)->'+f for f in fields),
        str(elf)],text=True).splitlines()[-1].split()
    if len(addresses) != len(fields) or not all(a.isdigit() for a in addresses):
        raise ValueError(f'Could not resolve replay fields in {elf}')
    dest.mkdir(parents=True,exist_ok=True)
    inputs = json.loads(route.read_text())
    pairs = [(KEYS['Start']|KEYS['Right'] if buttons=='Start' else
              sum(KEYS[b] for b in buttons.split('+')),n) for buttons,n in inputs]
    # Defer the shared OBJ budget assertion until stats.txt is written.
    prelude = (ROOT/'tools/shop_replay.lua').read_text().split('local colors')[0]
    prelude = '\n'.join(line for line in prelude.splitlines() if 'assert(peak<=' not in line)
    script = f"""
local status,player,kane,action,bank,district,delivered,arrived={','.join(addresses[:guard_start])}
local health={{{','.join(addresses[guard_start:counter_start])}}}
local counters={{{','.join(addresses[counter_start:byte_start])}}}
local states={{{','.join(addresses[byte_start:incoming_start])}}}
local incoming={{{','.join(addresses[incoming_start:-1])}}}
local role={addresses[-1]}
local display,sprites,diag={table['frames::displayIndex']},{table['spriteDiagnostics']},{table['rendererDiagnostics']}
local cost={table.get('frameCost','nil')}
local pictures={json.dumps(pictures)}
local out={json.dumps(str(dest))}
""" + prelude + """
local function signed(addr) return ((emu:read32(addr)+32768)&65535)-32768 end
local function step(keys)
    emu:setKeys(keys)
    emu:runFrame()
    frame=frame+1
end
for i=1,80 do step(0) end
local prev=emu:read8(display)
repeat step(0) until prev~=emu:read8(display)
step(0)
local log=assert(io.open(out.."/route.txt","w"))
log:write("0 "..frame.."\\n")
local number,stalled=0,false
route="Kane"
local function play(keys,n)
    if stalled then return end
    local first=frame
    for i=1,n do
        local start=frame
        local previous=emu:read8(display)
        local seq=cost and emu:read16(cost+2)
        repeat step(keys) until (cost and emu:read16(cost+2)~=seq) or
            (not cost and emu:read8(display)~=previous) or frame-start>=10
        if frame-start>=10 then stalled=true; break end
        if cost then
            print("PROFILE|"..number.." "..emu:read16(cost)*64)
        else
            local peak,entries=objects()
            local marker=0
            for j=0,127 do
                local addr=0x07000000+8*j
                if (emu:read16(addr)&0x300)~=0x200 and (emu:read16(addr+4)&1023)==990 then marker=1 end
            end
            local row={number,frame,frame-start,ticks(),emu:read8(bank),emu:read16(player+28),
              signed(player),signed(player+8),emu:read16(kane+28),signed(kane),signed(kane+8),
              emu:read8(action),marker,emu:read16(sprites+6),peak,entries,emu:read16(sprites+12),
              emu:read16(sprites+16),emu:read16(sprites+18),word(1),phase(),word(9),keys,
              emu:read16(diag+10),emu:read16(diag+12),emu:read8(district),
              emu:read8(delivered),emu:read8(arrived)}
            for _,addr in ipairs(health) do row[#row+1]=emu:read32(addr) end
            for _,addr in ipairs(counters) do row[#row+1]=emu:read16(addr) end
            for _,addr in ipairs(states) do row[#row+1]=emu:read8(addr) end
            for _,addr in ipairs(incoming) do row[#row+1]=emu:read16(addr) end
            row[#row+1]=emu:read8(role)
            print("PROFILE|"..table.concat(row," "))
            if pictures then shot(string.format("%04d",number)) end
        end
        number=number+1
    end
    log:write(keys.." "..(frame-first).."\\n")
end
""" + ''.join(f'play({keys},{n})\n' for keys,n in pairs) + 'log:close()\n'
    lines=run(SimpleNamespace(rom=rom),script)
    rows=[list(map(int,line.split('|')[1].split())) for line in lines]
    if not bench:
        combat(rows)
    header='index cycles' if bench else ' '.join(COLUMNS)
    log=dest/'stats.txt'
    log.write_text(header+'\n'+''.join(' '.join(map(str,r))+'\n' for r in rows))
    expected = sum(n for _, n in pairs)
    print(f'{log} ({len(rows)}/{expected} samples)', flush=True)
    if not rows or len(rows) != expected:
        raise AssertionError(f'Stalled after {len(rows)} samples, expected {expected}')
    if bench:
        print(route.stem, 'peak',max(rows,key=lambda r:r[1]))
    else:
        check_release(route.stem, rows)
    return rows



def main():
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('routes',nargs='*',help='AI route name or JSON file. Default is all AI routes.')
    parser.add_argument('--pictures',action='store_true')
    parser.add_argument('--bench',action='store_true')
    args=parser.parse_args()
    routes=[SCENARIOS.get(name, Path(name).resolve()) for name in args.routes]
    os.chdir(ROOT)
    for route in routes or SCENARIOS.values():
        replay(route, OUT/('measure' if args.bench else 'replay')/route.parent.name/route.stem,
               args.pictures,args.bench)


if __name__=='__main__':
    main()
