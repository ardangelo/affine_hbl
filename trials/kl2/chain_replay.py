"""Cold-boot round trips and direction changes, with one continuous clock."""
import json
from random import Random
import sys
from PIL import Image, ImageChops
from replay import replay, out, mode

assert mode == 'chain'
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
        assert list(s[10:]) == [a & 65535 for a in x], (name,i,x,s)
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
            assert all(s[5:7]==(113,113) and s[8]==group[0][8] and s[9]==wide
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


def continuous(phase):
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
            keys.append(key)
    data = run(keys,f'continuous-{phase}')
    for n,s in enumerate(data):
        q = n%len(trip)
        assert s[7]==min(q,2*end-q), (n,s)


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
            assert s[5:7]==(113,113)
        assert samples[n][5:7]==(113,113)
        assert all(s[8]==samples[n][8] for s in samples[n:n+16])
        # Same target camera, same patrol tic, different input history.
        name = 'chainwide' if wide else 'chain'
        for i in range(n+3,n+18):
            with Image.open(out/f'snap{i:02}.png') as shot, Image.open(out/f'{name}{i:02}.png') as early:
                assert shot.tobytes()==early.tobytes(), (n,i)
    (out/'snap.json').write_text(json.dumps(samples))


if __name__=='__main__':
    if '--stress' in sys.argv or '--moving' in sys.argv:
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
        edits()
        scrub()
