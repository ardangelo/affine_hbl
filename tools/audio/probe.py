"""Check the final rendered eye, source positions and stereo waveform in main.gba."""
from collections import Counter
from concurrent.futures import ThreadPoolExecutor
from hashlib import sha256
from pathlib import Path
from types import SimpleNamespace
import os
import re
import shutil
import struct
import subprocess
import tempfile

from . import bank, profile
from .routes import SCENARIOS

HERE = Path(__file__).resolve().parent
ROM = Path('main.gba')
ELF = Path('main.elf')
PAN = (0x81,0x83,0x84,0x75,0x66,0x57,0x48,0x38,0x18)


def compile_probe(target):
    src = Path(os.getenv('MGBA_SRC', '../mgba'))
    lib = profile.BUILD/'radio/mgba'
    if not (lib/'libmgba.so').exists():
        lib = profile.OUT/'mgba'
    subprocess.run(['g++', '-std=c++17', '-O2', '-Wall', '-Wextra', '-DSHOP_GAME',
                    '-DUSE_DEBUGGERS', '-DM_CORE_GBA', '-I.', f'-I{src}/include',
                    f'-I{lib}/include', HERE/'probe.cpp', f'-L{lib}',
                    f'-Wl,-rpath,{lib.resolve()}', '-lmgba', '-o', target], check=True)


def bank_offset(address):
    # Cartridge ROM is mapped at 0x08000000. The multiboot payload
    # plays the same bank from its 0x02000000 EWRAM load address.
    base = 0x08000000 if address >= 0x08000000 else 0x02000000
    return address - base


def fields(elf):
    nm = subprocess.check_output(['arm-none-eabi-nm', '-C', elf], text=True)
    addresses = {name:int(addr,16) for addr,name in re.findall(r'^(\w+) \w (.*)$', nm, re.M)}
    eye = addresses['shop::displayed']
    out = {'cmd':(addresses['radioCommand'],4)}
    for i,key in enumerate(('x','z','cos','sin','y')):
        out[key] = (eye+4*i,4)

    # Read member layout from target DWARF. Host pointer sizes and the
    # compiler's short enums would give incorrect offsets for these fields.
    members = {'leg':'world.heading.leg', 'mode':'session.mode', 'feet':'world.mobjs_[3].y'}
    for key in ('ticks','recoil','block','hurt','reload',
                'runner.motion','runner.stride','runner.aiming'):
        members[key.split('.')[-1]] = 'session.status.'+key
    for j in range(3):
        members[f'count{j+1}'] = f'session.status.enemies[{j}].untilShot'
    for owner, slot in enumerate((3,0,1,2)):
        for member in ('x','z','active','sector'):
            members[f'{member}{owner}'] = f'world.mobjs_[{slot}].{member}'
    members = {key: f'((Game*){addresses["gameStorage"]})->{name}' for key,name in members.items()}
    members['guard'] = 'activeOwner'
    for i,lane in enumerate('AB'):
        for key in ('end','priority','owner','left','right','pos'):
            members[lane+key] = f'pearl::voice[{i}].{key}'
    gdb = shutil.which('arm-none-eabi-gdb') or 'gdb-multiarch'
    query = [gdb, '-nx', '-q', '-batch', elf]
    for key,expr in members.items():
        query += ['-ex', f'printf "VAR {key} %u %u\\n", (unsigned)&{expr}, sizeof({expr})']
    log = subprocess.check_output(query, text=True)
    for name,addr,size in re.findall(r'^VAR (\w+) (\d+) (\d+)$', log, re.M):
        out[name] = int(addr), int(size)
    assert not members.keys() - out.keys(), members.keys() - out.keys()
    # Identify the selected PCM even if playback is already partway
    # through it. Each hit occupies a unique interval in the linked bank.
    data = ROM.read_bytes()
    # Rebuild independently of Make's cache so stale inputs or a mismatched
    # ROM and ELF fail before any of the gameplay checks.
    with tempfile.TemporaryDirectory() as tmp:
        bank.build(Path(tmp))
        header = (Path(tmp)/'bank.hpp').read_text()
    checked = set()
    for width, name, body in re.findall(r'uint(16|32)_t (\w+)\[\] = \{([^}]+)', header):
        start = bank_offset(addresses['bank::'+name])
        expected = b''.join(int(n, 0).to_bytes(int(width)//8, 'little')
                            for n in body.split(',') if n.strip())
        assert data[start:start+len(expected)] == expected, f'Bank mismatch for {name}'
        checked.add(name)
    assert checked == {*bank.LENGTH,'commands','waves','pcm','offset','size'}
    names = re.search(r'enum Hit\s*\{([^}]+)', header)[1].replace(' ', '').split(',')
    def array(name):
        start = bank_offset(addresses['bank::'+name])
        return struct.unpack_from(f'<{len(names)}H',data,start)
    ends = {addresses['bank::pcm']+4*(ofs+n):name
            for name,ofs,n in zip(names,array('offset'),array('size'))}
    return out,ends


def run(probe, symbols, script):
    args = [probe, ROM, *(f'{v:x}:{s}' for v,s in symbols.values())]
    out = subprocess.check_output(args, text=True, input=script)
    rows = []
    keys = ['frame','keys','sound',*symbols,'left','right']
    for line in out.splitlines():
        if line.startswith('MAP '):
            pivot,center,shelf,shift,*layout = map(int,line.split()[1:])
        if line.startswith('POSE '):
            row = SimpleNamespace(**dict(zip(keys,map(int,line.split()[1:]),strict=True)))
            row.layout = (shelf,*layout)
            row.cmd &= 0xffffffff
            row.points = []
            for i in range(4):
                leg = getattr(row,f'sector{i}') if i else row.leg
                x,z = getattr(row,f'x{i}'), getattr(row,f'z{i}')
                if leg==1:
                    x,z = z-pivot, center-x
                elif leg==2:
                    x,z = shelf+x, shift+z
                row.points.append((x,z))
            rows.append(row)
    assert len(rows) == sum(int(s.split()[1]) for s in script.splitlines())
    return rows


def distance(p,q):
    short,long = sorted((abs(p[0]-q[0]),abs(p[1]-q[1])))
    return long+short//2


def pan(row, point):
    return (row.cos*(point[0]-row.x) - row.sin*(point[1]-row.z)) // 4096


def radio(row, boom, view):
    door,north,end,shelf_top,head = row.layout
    player, camera = row.points[0], (boom.x,boom.z)
    # Artwork center at 5.5 units right of the shutter center, row 78.
    speaker = door+1408,end
    height = shelf_top - (78*2048+51)//102

    def path(p,h):
        if p[1]<north:
            return distance(p,(door,north)) + end-north + 512
        return distance(p,speaker) + abs(h-height)//4

    weighted = 7*path(player,row.feet+head) + 3*path(camera,boom.y)
    gain = sum(weighted < threshold*2560 for threshold in (9,14,20,36,42))
    outside = view.z<north
    side = pan(view, (door,north) if outside else speaker)
    reduce = (gain>1 and abs(side)>768) if outside else (
        (gain>2 and abs(side)>384) + (gain>3 and abs(side)>672))
    return 17*gain - reduce*(16 if side>=0 else 1)


def trigger(prev, row):
    # Check observed commands against independent game state changes.
    owner, event = row.cmd>>18&3, row.cmd>>8&15
    if event == 1:
        if owner:
            assert getattr(row,f'active{owner}') and row.leg == getattr(row,f'sector{owner}')
            assert row.points[owner] != prev.points[owner]
        else:
            assert row.motion >= 2 and (row.stride^prev.stride)&512
        take = row.cmd >> 28
        assert take in (range(5,8) if owner else range(2,5) if row.motion==3 else range(3))
        return bank.STEPS[take]
    if event in (5,6):
        assert owner and getattr(row,f'count{owner}') == 108
        assert getattr(prev,f'count{owner}') == 1
        assert (row.hurt==10 if event==5 else row.block==9)
        return 'rifle' if event==5 else 'flyby'
    if event in (7,8):
        assert owner == event-6
        assert (row.ticks==9 if event==7 else row.count2==62)
        return 'halt' if event==7 else 'hurry'
    assert not owner
    if event == 2:
        assert prev.motion==1 and row.motion!=1
        return 'rail'
    if event == 4:
        assert row.reload in (12,36)
        return 'rim'
    assert row.aiming and row.recoil==4 and prev.recoil!=4
    return {3:'shot',9:'rifle',10:'scatter'}[event]


def read_game(scratch):
    binary = scratch/'probe'
    compile_probe(binary)
    symbols,ends = fields(ELF)
    with ThreadPoolExecutor(3) as pool:
        jobs = {key:pool.submit(run,binary,symbols,script) for key,script in SCENARIOS.items()}
        return {key:job.result() for key,job in jobs.items()},ends


def gains(row,owner):
    point = row.points[owner]
    dp = distance(point,row.points[0])
    dc = distance(point,(row.x,row.z))
    side = max(-4,min(4,(pan(row,point)+128)//256))
    weighted = 7*dp+3*dc
    tier = 1+sum(weighted>=n*8192 for n in range(2,7))
    def scale(v):
        return (v*(7-tier)+3)//6
    near = PAN[side+4]
    return (scale(near>>4),scale(near&15)),side,tier


def voices(row,ends):
    active = {}
    for slot in 'AB':
        if not getattr(row,slot+'priority'):
            continue
        owner = getattr(row,slot+'owner')
        if owner in (4,5):  # percussion or room texture
            continue
        assert owner not in active
        gain = getattr(row,slot+'left'),getattr(row,slot+'right')
        active[owner] = (ends[getattr(row,slot+'end')],gain)
    return active


def verify(name,rows,ends,pans,tiers,cues):
    counts = Counter()
    poses,station = [],[]
    target = 0
    for row,hw in zip(rows,rows[1:]):
        if row.mode!=1 or row.cmd&192:
            continue
        active = voices(hw,ends)
        if active:
            # A feeds only the left speaker, B only the right.
            # Room refills halve both FIFOs together and double the actor
            # gains. A source transition takes effect at the next refill.
            room = any(r.Aowner==5 and r.Apriority or r.Bowner==5 and r.Bpriority
                       for r in (row,hw))
            assert hw.sound&0x330c in ((0x1200,0x120c) if room else (0x120c,)), (
                name,hw.frame,hex(hw.sound))
            assert hw.guard==sum(1<<i for i in active), (name,hw.frame,active,hw.guard)
            counts['overlap'] += len(active)==2
            counts['two guards'] += set(active)=={2,3}

        # The game moves before rendering. The published command follows
        # rendering and is consumed at the next VBlank.
        if row.ticks&3!=row.cmd>>16&3 or (poses and row.ticks==poses[-1].ticks):
            continue
        assert row.ticks==len(poses), (name,row.frame,row.ticks,len(poses))
        poses.append(row)
        counts['aiming'] += bool(row.aiming)
        counts['turning'] += bool(row.cos and row.sin)
        event,owner = row.cmd>>8&15,row.cmd>>18&3
        selected = owner if event==1 else row.cmd>>28
        sent = row.cmd>>24&15,row.cmd>>20&15
        if not row.leg:
            target=0
            station.clear()
        elif sent==(0,0):
            station.append(row)
            if len(station)==3:
                target=radio(*station)
                station.clear()
        assert ((row.cmd>>8&240)|(row.cmd&15))==target, (name,row.frame,hex(row.cmd),hex(target))

        if event or sent!=(0,0):
            # A final IRQ can retire an actor after post-render
            # publication but before the next VBlank sample.
            previous_mask = rows[row.frame-1].guard
            assert (selected==owner if event else (previous_mask|row.guard)&(1<<selected)), (
                name,row.frame,hex(row.cmd),previous_mask,row.guard)
            expected,pan,tier = gains(row,selected)
            assert sent==expected, (name,row.frame,selected,sent,expected)
            counts['targets'] += 1
            # A lower-priority footstep can be masked by the same
            # guard's call. Its proposed gain never reaches the mixer.
            masked = event==1 and selected in active and active[selected][0] not in bank.STEPS
            if masked:
                assert voices(row,ends)[selected]==active[selected], (name,row.frame,active)
            elif selected in active:
                assert active[selected][1]==expected, (name,row.frame,active,expected)
                if selected:
                    pans[pan] += 1
                    tiers[tier] += 1
                    point = row.points[selected]
                    for label, source in (('player only', row.points[0]),('camera only',(row.x,row.z))):
                        solo = 10*distance(point,source)
                        counts[label] += tier!=max(1,min(6,solo//8192))
        if not event:
            continue
        if event in (5,6) and poses[-2].recoil==4 and (poses[-2].hurt==10 or poses[-2].block==9):
            # A same-tic guard shot follows the player's shot by one tic.
            assert getattr(poses[-2],f'count{owner}')==108
            clip = 'rifle' if event==5 else 'flyby'
            counts['queued shots'] += 1
        else:
            clip = trigger(poses[-2],row)
        if owner not in active or active[owner][0]!=clip:
            assert event==1 and row.guard, (name,row.frame,owner,event,active)
            counts['masked steps'] += 1
            continue
        if event==1:
            counts[clip] += 1
        cues[owner,event] += 1
        counts['effects'] += 1
    if name in ('gallery', 'duo', 'patrol', 'combat'):
        assert any(r.leg==1 for r in poses), (name, 'missed Gallery')
    if name=='shelf' or name.startswith(('steady', 'tracking')):
        assert any(r.leg==2 and r.cmd&0xf000 and r.cmd&15 for r in poses), (name, 'missed radio')
    counts['poses'] = len(poses)
    print(name, len(poses), 'poses,',counts['effects'],'effects,',
          counts['overlap'],'overlapping refreshes')
    return counts,poses


def strike(name, ends):
    import numpy as np
    # The mixer stores four signed digits per 32-bit word. Carry back
    # the borrow from each negative digit before reading the next one.
    end, = [bank_offset(ptr) for ptr,label in ends.items() if label==name]
    start = max(bank_offset(k) for k in ends if bank_offset(k)<end)
    words = np.frombuffer(ROM.read_bytes()[start:end],dtype='<u4').astype(np.int64)
    data = np.empty((len(words),4))
    for i in range(4):
        data[:,i] = (words+128)%256 - 128
        words = (words-data[:,i].astype(np.int64))//256
    return data.ravel()


def publication(trace,tic):
    # Asset loading can shift the first display refresh between builds.
    return next(r.frame for r in trace if r.ticks==tic and r.cmd>>16&3==tic&3)


def audible_overlap(scratch,rows,ends):
    import numpy as np
    info,cmd = profile.addresses(ELF)[:2]
    # Each contact spans three display refreshes. The linked size
    # supplies the actual sample count even while testing other rates.
    rate = len(strike('guard1',ends))//3
    block = rate//2
    period = profile.CYCLES/(512*rate)
    assert rate%8==0 and profile.CYCLES%rate==0
    for name, tic in (('gallery',88),('duo',104)):
        raw = scratch/'duo.raw'
        subprocess.run([profile.OUT/'capture',ROM,info,cmd,raw,'/dev/null'],
                       input=SCENARIOS[name],text=True,stdout=subprocess.DEVNULL,check=True)
        stereo = np.fromfile(raw,dtype='<i2').reshape(-1,2).astype(float)
        trace = rows[name]
        frame = publication(trace,tic)
        pair = trace[frame],trace[frame+2]
        assert [r.cmd>>18&3 for r in pair]==[2,3]
        assert all(r.cmd>>8&15==1 for r in pair)
        playing = voices(trace[frame+3],ends)
        assert set(playing)=={2,3}
        expected = np.array([gains(r,owner)[0] for owner,r in enumerate(pair,2)])
        assert (expected[0,0]>expected[0,1])==(name=='duo')
        assert (expected[1,0]>expected[1,1])==(name=='gallery')
        first,second = (strike(playing[owner][0],ends) for owner in (2,3))

        assert len(first)==len(second)==3*rate
        # Align once from the first guard's solo attack. The FIFO prime
        # and mGBA resampler give a small fixed latency.
        audio = stereo[profile.sample_index(frame+1):profile.sample_index(frame+7)]
        reference = first[(np.arange(2.5*block*period)/period).astype(int)]
        cross = np.correlate(audio.sum(axis=1),reference,'valid')
        start = int((block-4)*period)
        edge = start + np.argmax(cross[start:int((block+12)*period)])
        # Read the first guard's sample cursor immediately before the
        # second guard joins. Only test the jointly audible samples.
        pending = pair[1]
        assert pending.Aowner==2 and pending.Apriority
        offset = len(first) - (pending.Aend-pending.Apos)
        assert offset in (3*block,4*block), (frame,offset)
        index = np.rint(edge+(np.arange(offset,len(first))+.5)*period).astype(int)
        measured = np.diff(audio[index],axis=0)
        hits = np.diff(np.column_stack((first[offset:],second[:len(index)])),axis=0)
        predicted = hits@expected
        norm = np.linalg.norm
        correlation = np.vdot(predicted,measured)/(norm(predicted)*norm(measured))
        # A one-source fit can choose any pair of gains. Even the better
        # of the two isolated samples must leave substantial error.
        error = min(norm(measured-np.outer(p,p@measured/(p@p))) for p in hits.T)/norm(measured)
        fitted = np.linalg.lstsq(hits,measured,rcond=None)[0]
        scale = np.vdot(predicted,measured)/norm(predicted)**2
        assert correlation>.95 and error>.30 and abs(fitted/scale-expected).max()<.65, (
            name,correlation,error,fitted/scale,expected)
        print(f'{name} {frame}, {len(index)} shared samples, gains {expected.tolist()}, correlation {correlation:.3f}, '
              f'best single-source residual {error:.1%}')


def aim_control(rows,ends):
    for a,b in zip(rows['aim'],rows['idle'],strict=True):
        assert a.points==b.points
    frame = publication(rows['aim'],84)
    aim,idle = rows['aim'][frame],rows['idle'][frame]
    assert aim.aiming and not idle.aiming and aim.x!=idle.x
    assert gains(aim,1)[1]!=gains(idle,1)[1]
    # Same guard, same foot, same position. Compare after FIFO priming.
    aim,idle = rows['aim'][frame+2],rows['idle'][frame+2]
    assert voices(aim,ends)[1][0]==voices(idle,ends)[1][0] in bank.STEPS[5:]
    assert abs(aim.left-aim.right)<aim.left*.05 and idle.left>idle.right*1.5


def main():
    digest = sha256(ROM.read_bytes()).hexdigest()
    stats,pans,tiers,cues = Counter(),Counter(),Counter(),Counter()
    with tempfile.TemporaryDirectory() as tmp:
        scratch = Path(tmp)
        rows,ends = read_game(scratch)
        for name,trace in rows.items():
            counts,_ = verify(name,trace,ends,pans,tiers,cues)
            stats.update(counts)
        assert all(cues[o,1] for o in range(4)) and all(cues[0,e] for e in (2,3,4,9,10))
        assert cues[1,7] and cues[2,8] and cues[1,5] and all(cues[o,6] for o in (1,2,3))
        assert all(stats[k] for k in bank.STEPS), stats
        assert stats['queued shots'] and stats['two guards']
        assert stats['player only'] and stats['camera only']
        assert set(pans)==set(range(-4,5)) and set(tiers)==set(range(1,7))
        aim_control(rows,ends)
        audible_overlap(scratch,rows,ends)
    assert digest==sha256(ROM.read_bytes()).hexdigest(), 'ROM changed during probe'
    print('Guard updates by pan',dict(sorted(pans.items())))
    print('Guard updates by range band',dict(sorted(tiers.items())))
    print('Totals',dict(stats))
    print('ROM',digest)


if __name__=='__main__':
    main()
