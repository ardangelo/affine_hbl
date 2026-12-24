"""Cold-boot round trips and direction changes, with one continuous clock."""
import json
from random import Random
import sys
from PIL import Image, ImageChops
from replay import replay, out
from variant import chain_mode, mode, ready_pair

assert chain_mode
from spacing import read
starts,end = read()
trip = [64]*end + [128]*end
entries = starts + [2*end-t-16 for t in reversed(starts)]


def run(keys, name, capture=False):
    samples = replay(keys, name, sequence=capture, starts=starts)
    # Reconstruct all four patrols from spawn, including offscreen time.
    for i,s in enumerate(samples):
        if not i or keys[i-1] & 8:
            x = [-512,768,-768,512]
            v = [16,-20,24,-16]
        else:
            for j in range(4):
                if abs(x[j]+v[j])>1280:
                    v[j] = -v[j]
                x[j] += v[j]
        if not i or keys[i-1] & 8:
            height = 0
        else:
            height += bool(keys[i-1]&256) - bool(keys[i-1]&512)
            height = max(-6,min(6,height))
        assert s[14]==(height+6)*64, (name,i,height,s)
        assert list(s[10:14]) == [a & 65535 for a in x], (name,i,x,s)
    return samples


def check_path(data, start, name):
    for n in range(len(trip)+1):
        step = min(n,2*end-n)
        assert data[start+n][7] == step, (name,n,data[start+n])
    for direction in (0,1):
        part = data[start+end*direction+1:start+end*(direction+1)+1]
        print(name, 'reverse' if direction else 'forward', max((s[1]+s[2])*64 for s in part))


def prepare_pose(keys,wide,pitch,offset):
    keys.extend([8,4 if wide and not keys else 8])
    dx,dy = offset-2*wide,pitch-3*wide
    for j in range(6):
        move = 1
        if j < abs(dx):
            move |= 16 if dx>0 else 32
        if j < abs(dy):
            move |= 64 if dy>0 else 128
        keys.append(move)


def heights(wide, pitch, level):
    keys, cases = [], []
    for offset in range(-2,3):
        prepare_pose(keys,wide,pitch,offset)
        cases.append((len(keys),offset))
        moves = trip.copy()
        for i in range(abs(level)):
            moves[i] |= 256 if level>0 else 512
        # Return to the tested height on the first turn tic. Keep
        # moving vertically through the diagonal, then retrace the input.
        up,down = (256,512) if level<0 else (512,256)
        for n in entries:
            moves[n-1] |= up
            moves[n] |= down
            for i in range(6):
                moves[n+2+i] |= up
                moves[n+8+i] |= down
        keys.extend(moves)
    data = run(keys,f'height-{wide}-{pitch}-{level}')
    for start,offset in cases:
        check_path(data,start,(wide,pitch,level,offset))
        for n in entries:
            group = data[start+n:start+n+16]
            assert group[1][14]==group[-1][14]==(level+6)*64
            assert all(s[3:5]==(128+64*offset,1092+364*pitch) and s[9]==wide
                       and s[5:7]==ready_pair and s[8]==group[0][8] for s in group)


def late(wide, pitch):
    # Exercise all X/pitch destinations while travelling. Perturb one
    # control on the approach, undo it on the first yaw input. Sweep the
    # other axis inside the turn, then restore the starting pose.
    keys, cases = [], []
    for offset in range(-2,3):
        prepare_pose(keys,wide,pitch,offset)
        cases.append((len(keys),offset))
        moves = trip.copy()
        tilt = 16 if pitch < 3 else 32
        shift = 16 if offset < 2 else 32
        for j,n in enumerate(entries):
            a,b = tilt,shift|2
            if j%2:
                a,b = b,a
            for i,key in ((-1,a),(0,a^48),(6,b),(10,b^48)):
                moves[n+i] |= key
        keys.extend(moves)
    samples = run(keys,f'late-{wide}-{pitch}')
    for start,offset in cases:
        check_path(samples,start,(wide,pitch,offset))
        for j,n in enumerate(entries):
            group = samples[start+n:start+n+17]
            pose = (128+offset*64,1092+pitch*364)
            assert group[0][3:5]!=pose and group[1][3:5]==pose
            assert group[7][3:5]!=pose and group[11][3:5]==pose
            assert all(s[5:7]==ready_pair and s[8]==group[0][8] and s[9]==wide
                       for s in group[:16])


def sweep(wide, pitch, moving=False):
    keys, cases = [], []
    for offset in range(-2,3):
        prepare_pose(keys,wide,pitch,offset)
        cases.append((len(keys),offset))
        if not moving:
            keys.extend(trip)
            continue
        # Edit both axes while the next pair is still being unpacked.
        x = 1 if offset < 2 else -1
        y = 1 if pitch < 3 else -1
        for n,key in enumerate(trip):
            pos = min(n,2*end-n)
            if (key==64 and pos in [a+18 for a in starts[:-1]] or
                key==128 and pos in [b-2 for b in starts[1:]]):
                keys.append(1 | (16 if x>0 else 32) | (64 if y>0 else 128))
                x,y = -x,-y
            keys.append(key)
    label = 'moving' if moving else 'sweep'
    data = run(keys,f'{label}-{wide}-{pitch}')
    for index,offset in cases:
        if moving:
            pos, x, y = 0, offset, pitch
            actual = data[index+1:index+len(trip)+1+2*(len(starts)-1)]
            for key,s in zip(keys[index:],actual):
                pos += (key==64)-(key==128)
                assert s[7]==pos, (wide,pitch,offset,pos,s)
                if key & 1:
                    x += 1 if key & 16 else -1
                    y += 1 if key & 64 else -1
                assert s[3:5]==(128+64*x,1092+364*y) and s[9]==wide
            assert pos==0 and actual[-1][3:5]==(128+64*offset,1092+364*pitch)
            continue
        check_path(data,index,(wide,pitch,offset))
        assert all(s[3:5] == (128+64*offset,1092+364*pitch) and s[9]==wide
                   for s in data[index:index+len(trip)+1])



def compare_turns(name, data):
    count = 0
    for n,s in enumerate(data):
        if not any(start < s[7] < start+16 for start in starts):
            continue
        stem = out/f'{name}{n:02}'
        with Image.open(stem.with_suffix('.png')) as shot:
            ref = Image.frombytes('RGBA',shot.size,stem.with_suffix('.rgba').read_bytes())
            diff = ImageChops.difference(shot.convert('RGB'),ref.convert('RGB'))
            assert max(b for a,b in diff.getextrema()) <= 7, (name,n)
        count += 1
    assert count == 90


def reverse(wide):
    moves = []
    path = [0]
    def go(pos):
        while path[-1]!=pos:
            direction = 1 if path[-1]<pos else -1
            moves.append(64 if direction>0 else 128)
            path.append(path[-1]+direction)

    # Scrub every angle and make repeated reversals on both straights.
    for i,t in enumerate(starts):
        go(t)
        for j in range(16):
            go(t+j+1)
            moves.append(0)
            path.append(t+j+1)
            go(t+j)
            go(t+j+1)
        if i<2:
            mid = (t+16+starts[i+1])//2
            go(mid+1)
            go(t)
            go(mid+2)
            go(mid)
        go(starts[i+1] if i<2 else end)
    for i in reversed(range(3)):
        t = starts[i]
        go(t+16)
        for j in reversed(range(16)):
            go(t+j)
            moves.append(0)
            path.append(t+j)
            go(t+j+1)
            go(t+j)
        if i:
            go((t+starts[i-1]+16)//2)
            go(t+16)
    go(0)
    data = run([4 if wide else 8,8]+moves,f'reverse-{wide}')[2:]
    for n,(s,p) in enumerate(zip(data,path)):
        assert s[7] == p, (n,p,s)
    assert len(data)==len(path)


def rollback(wide):
    # A real about-face can evict the previous elbow while forecasting
    # the next one. Keep travelling until clear of the previous bend.
    a,b,d = starts
    for key in (64,128):
        for depth in range(1,16):
            entry = [64]*(b+depth) if key==64 else [64]*end+[128]*(end-b-16+depth)
            moves = entry + [192-key]*((b-a if key==64 else d-b)+depth+16)
            data = run([4 if wide else 8,8]+moves,f'rollback-{wide}-{key}-{depth}')[2:]
            pos = 0
            for move,s in zip(moves,data[1:]):
                pos += 1 if move==64 else -1
                assert s[7]==pos, (wide,key,depth,pos,s)


def continuous(phase, lift=False):
    # Four consecutive round trips from one boot. First alternate Select
    # presses, then sweep pitch, strafe and finally mix the controls.
    rng = Random(101+phase)
    keys = []
    for i in range(4):
        for j,key in enumerate(trip):
            x = (j+phase)%12
            if i==0:
                key |= 4 if j%2==0 else 0
            elif i==1:
                key |= 16 if x<6 else 32
            elif i==2:
                key |= 18 if x%8<4 else 34
            else:
                key |= rng.choice([16,32,18,34,4,16,32])
            if lift:
                key |= 256 if (j+phase)%24<12 else 512
            keys.append(key)
    name = 'climb' if lift else 'continuous'
    data = run(keys,f'{name}-{phase}')
    for n,s in enumerate(data):
        q = n%len(trip)
        assert s[7]==min(q,2*end-q), (n,s)


def lift_capture(high):
    name = 'highwide' if high else 'lowwide'
    keys = trip.copy()
    raise_eye,lower_eye = (256,512) if high else (512,256)
    for i in range(6):
        keys[i] |= raise_eye
        keys[-1-i] |= lower_eye
    for i in range(starts[1]+2,starts[1]+14):
        keys[i] |= lower_eye
        keys[-1-i] |= raise_eye
    data = run([4,8]+keys,name,True)
    check_path(data,2,name)
    compare_turns(name,data)
    (out/(name+'.json')).write_text(json.dumps(data[2:]))


def lift_scrub():
    # At 45 degrees exercise both clamps, opposed shoulders and all
    # four camera controls. Keep the clock running through the reversal.
    pos = starts[1]+8
    hold = [256|32]*8 + [768,768] + [512|34]*14 + [256|4] + [256]*5
    moves = [64]*pos + hold + [128 | (256 if i%2 else 512) for i in range(pos)]
    samples = run(moves+[256]*7+[8],'lift-scrub')
    group = samples[pos:pos+len(hold)+1]
    assert all(s[7]==pos and s[5:7]==ready_pair and s[8]==group[0][8] for s in group)
    assert group[10][14]==768 and group[24][14]==0 and group[-1][14]==384
    assert group[10][4]==0 and group[24][3]==0 and group[-1][9]==1
    assert [s[7] for s in samples[len(hold)+pos:len(moves)+1]]==list(range(pos,-1,-1))
    assert samples[-1][14]==384


def terrain_reset():
    # Cold resets after cache eviction may hold at spawn while actors
    # keep ticking. Once travel resumes there must be no further hold.
    for wide in (0,1):
        for pos in (starts[1]+8,end):
            keys = [4 if wide else 8,8]+[64]*pos+[8]+[64]*(end+32)
            data = run(keys,f'reset-{wide}-{pos}')[pos+3:]
            first = next(i for i,s in enumerate(data) if s[7])
            assert first<=33 and data[first-1][5:7]==ready_pair
            assert [s[7] for s in data[first:first+end]]==list(range(1,end+1))
            print('Reset at',pos,'held',first-1,'tics at spawn')


def terrain_walk():
    # Follow the 0.5, 0.5 and 0.25 risers with shoulder input, duck
    # during the first bend and cross the threshold in both directions.
    keys = trip.copy()
    a,b,c = starts
    for n in (a-22,a-21,a-14,a-13,a-5):
        if n>=0:
            keys[n] |= 256
    for n in range(a+4,a+14):
        keys[n] |= 512
    for n in range(b,b+5):
        keys[n] |= 256
    for n in range(end):
        keys[-1-n] |= (keys[n]&256)*2 | (keys[n]&512)//2
    samples = run(keys,'terrain-walk')
    check_path(samples,0,'terrain-walk')
    assert [s[14] for s in samples]==[s[14] for s in reversed(samples)]
    print('First displayed frame', samples[0][0])


def scrub():
    # Hold position at 45 degrees while both control axes, lens and actor
    # pages change. Then back out immediately, still changing pitch.
    pos = starts[1]+8
    keys = [64]*pos + [16]*3 + [32]*6 + [18]*2 + [34]*4 + [4]
    samples = run(keys+[160]*6+[128]*(pos-6),'scrub')
    hold = samples[pos:len(keys)+1]
    assert all(s[7]==pos and s[8]==hold[0][8] for s in hold)
    assert [s[4] for s in hold[:4]]==[1092,1456,1820,2184]
    assert hold[9][4]==0 and hold[11][3]==256 and hold[15][3]==0
    assert hold[-1][9]==1 and samples[len(keys)+6][4]==0
    assert [s[7] for s in samples[len(keys):]]==list(range(pos,-1,-1))


def edits():
    # Select changes X, pitch and FOV together on the first yaw input.
    # Alternate presets through all six turns without releasing travel.
    keys = trip.copy()
    for n in entries:
        keys[n] |= 4
    samples = run([8,8]+keys,'snap',True)[2:]
    check_path(samples,0,'snap')
    for j,n in enumerate(entries):
        wide = int(j%2==0)
        assert samples[n][9] != wide
        for s in samples[n+1:n+17]:
            assert s[9]==wide and s[3:5]==(128+128*wide,1092+1092*wide)
            assert s[5:7]==ready_pair
        assert samples[n][5:7]==ready_pair
        assert all(s[8]==samples[n][8] for s in samples[n:n+16])
        # Same target camera, same patrol tic, different input history.
        name = 'chainwide' if wide else 'chain'
        for i in range(n+3,n+18):
            with Image.open(out/f'snap{i:02}.png') as shot, Image.open(out/f'{name}{i:02}.png') as early:
                assert shot.tobytes()==early.tobytes(), (n,i)
    (out/'snap.json').write_text(json.dumps(samples))


if __name__=='__main__':
    if '--heights' in sys.argv:
        for phase in range(6):
            continuous(phase,True)
        for level in range(-6,7):
            for wide in range(2):
                for pitch in range(-3,4):
                    heights(wide,pitch,level)
    elif '--stress' in sys.argv or '--moving' in sys.argv:
        if '--moving' in sys.argv:
            for phase in range(6):
                continuous(phase)
        for wide in range(2):
            if '--stress' in sys.argv:
                rollback(wide)
            for pitch in range(-3,4):
                sweep(wide,pitch,'--moving' in sys.argv)
                if '--stress' in sys.argv:
                    late(wide,pitch)
    else:
        for wide in range(2):
            name = 'chainwide' if wide else 'chain'
            data = run([4 if wide else 8,8]+trip,name,True)
            check_path(data,2,name)
            compare_turns(name,data)
            reverse(wide)
            (out/(name+'.json')).write_text(json.dumps(data[2:]))
        if mode=='terrain':
            terrain_walk()
            terrain_reset()
        edits()
        scrub()
        lift_scrub()
        lift_capture(False)
        lift_capture(True)
