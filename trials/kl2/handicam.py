"""Combine the shared handheld gait with the flat and stepped rolling turns."""
import shutil
import sys
from replay import build_trial, replay
from variant import chain_mode, out
from spacing import read


def check():
    assert chain_mode
    swing = '--swing' in sys.argv
    output = out/('swing' if swing else 'handicam')
    profile = output/'profile'
    shutil.copytree(out/'profile', profile, dirs_exist_ok=True)
    with (profile/'turn_config.hpp').open('a') as header:
        header.write('\n#define KL2_HANDICAM 1\n')
    if swing:
        with (profile/'turn_profile.hpp').open('a') as header:
            header.write('\n#define TURN_SWING 288\n')
    build_trial(output)
    starts, end = read()
    for wide in (0, 1):
        for gait in ('walk', 'run', 'mixed'):
            keys = [4 if wide else 8, 8]
            path = [0]
            for n in range(2*end):
                move = 64 if n < end else 128
                if gait == 'run':
                    move |= 2
                if gait == 'mixed':
                    move |= 2 if (n//11)%2 else 0
                    move |= 16 if (n//5)%2 else 32
                    move |= 256 if (n//9)%2 else 512
                    if n%17 == 0:
                        move |= 4
                keys.append(move)
                path.append(min(n+1, 2*end-n-1))
                if gait == 'mixed' and path[-1] == starts[1]+8:
                    keys.extend([0]*10)
                    path.extend([path[-1]]*10)
            keys.extend([0]*10)
            name = f'{gait}{wide}'
            data = replay(keys, name, starts=starts, out=output, sequence=gait=='run' and not wide)[2:]
            assert len(data) == len(path)+10
            for i, (s, pos) in enumerate(zip(data, path)):
                assert s[7] == pos, (i,s)
                assert 0 <= s[3] <= 256 and 0 <= s[4] <= 2184 and 0 <= s[14] <= 768
            # Input edits and gait must survive the switch to the reference
            # camera for actor rendering, without rebuilding either endpoint.
            animated = 0
            for start in starts:
                for i, pos in enumerate(path):
                    if pos not in (start, start+16) or not start < path[i+1] < start+16:
                        continue
                    first = last = i+1
                    while start < path[last+1] < start+16:
                        last += 1
                    during = data[first:last+1]
                    # The wide preset starts at +6 degrees. An outward
                    # excursion can stay on the pitch stop for a whole bend.
                    pitches = {s[4] for s in during}
                    if len(pitches) > 1:
                        animated += 1
                    else:
                        assert pitches in ({0}, {2184}), (name, start, pitches)
                    assert all(s[8] == data[first-1][8] for s in during)
            assert animated > 0 and len({s[4] for s in data}) > 10
            if gait != 'mixed':
                assert data[-1][3:5] == (128+128*wide,1092+1092*wide)
                assert data[-1][14] == 384

        if '--stress' in sys.argv:
            # Reverse at each intermediate angle and cross the previous
            # boundary before the other predictor can finish its work.
            for direction in (64,128):
                for depth in range(1,16):
                    pos = starts[1]+depth if direction == 64 else starts[1]+16-depth
                    approach = [64]*pos if direction == 64 else [64]*end+[128]*(end-pos)
                    moves = approach + [192-direction]*(starts[1]-starts[0]+depth+16)
                    keys = [4 if wide else 8,8]+[move|2 for move in moves]
                    data = replay(keys, f'reverse-{wide}-{direction}-{depth}', starts=starts, out=output)
                    pos = 0
                    for s, move in zip(data[3:], moves):
                        pos += 1 if move == 64 else -1
                        assert s[7] == pos, (pos,s)


if __name__ == '__main__':
    check()
