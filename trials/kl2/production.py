"""Full-height portals with handheld walk, sprint and manual camera changes."""
import argparse
from pathlib import Path
import subprocess
from tempfile import TemporaryDirectory
from replay import replay
from scale import prepare, root
from variant import chain_mode


# All three arrangements use the same sixteen actors in the first room.
ENEMIES = sum(1 << i for i in (0, 2, 5, 7, 10, 12, 15))


def check_crowd(name, data, stop, staggered):
    # The first 16 slots are the packed room. Read only this room since
    # the ROM exports the low half of each admission mask.
    room = [s for s in data if s[7] < stop]
    for s in room:
        count, admitted, denied = s[11:14]
        assert count == admitted.bit_count() and not admitted & denied, (name, s)
        if s[7] < (14 if staggered else 50):
            assert admitted & ENEMIES == ENEMIES, (name, 'distant enemies', s)
    peak = max(s[11] for s in room)
    assert 7 <= peak <= 8, (name, peak)
    print(f'  First room peaked at {peak} actors including '
          f'{max((s[12] & ENEMIES).bit_count() for s in room)} enemies.')


def combat(output, starts, lens, capture):
    # Three steps in, two out while strafing and changing height under Handicam.
    # Cross the same size and admission thresholds with different gait phases.
    keys = [4 if lens else 8, 8]
    path = [0]
    for i in range((starts[0] - 4) * 5):
        forward = i % 5 < 3
        keys.append((66 if forward else 130) | (16 | 256 if (i//4)%2 else 32 | 512))
        path.append(path[-1] + (1 if forward else -1))
    name = f'{output.name}-combat{lens}'
    data = replay(keys, name, starts=starts, out=output, sequence=capture)[2:]
    assert [s[7] for s in data] == path, name
    assert all(not s[10] and s[11] == s[12].bit_count() and not s[13] & s[12] for s in data)
    # Count either polarity of an A-B-A visibility change. This includes
    # real frustum crossings as well as changes in the admission budget.
    flips = sum(((a[12] ^ b[12]) & (b[12] ^ c[12])).bit_count()
                for a, b, c in zip(data, data[1:], data[2:]))
    shown = sum((s[12] & ENEMIES).bit_count() for s in data)
    assert flips < len(data) // 12, (name, flips)
    assert shown >= 4 * len(data), (name, shown)
    print(f'{name} had {flips} one-frame reversals. '
          f'Mean enemies drawn {shown / len(data):.2f}.')


def traverse(output, starts, end, lens, gait, *, capture=False, cluster=False, staggered=False):
    keys = [4 if lens else 8, 8]
    for i in range(2*end):
        key = 64 if i < end else 128
        if gait == 'run':
            key |= 2
        if gait == 'mixed':
            # Alternate walking with sprinting. Move the eye half a unit
            # each way within the one-unit headroom on the sloped route.
            key |= 2 if (i//13)%2 else 0
            key |= 16 if (i//4)%2 else 32
            key |= 256 if i%8 in (0, 1, 6, 7) else 512
            if i%23 == 0:
                key |= 4
        keys.append(key)
    name = f'{output.name}-{gait}{lens}'
    data = replay(keys, name, starts=starts, out=output, sequence=capture)[2:]
    for i, s in enumerate(data):
        pos = min(i, 2*end-i)
        assert s[7] == pos, (name, i, pos, s)
        assert s[10] == 0, (name, i, 'actor dropped', s)
        if any(t < pos < t+16 for t in starts):
            assert s[8] == data[i-1][8], (name, i, 'rebuilt active pair', s)
    assert len({s[4] for s in data}) > 10
    if cluster:
        check_crowd(name, data, starts[0], staggered)
    print(f'{name} finished at spawn. Peak admitted actors {max(s[11] for s in data)}.')


def reverse(output, starts, lens):
    # Reverse on the first, middle and final interior angles, then cross
    # the previous bend before heading forward again.
    keys = [4 if lens else 8, 8]
    path = [0]
    for t, depth in enumerate((1, 8, 15), 1):
        while path[-1] < starts[t]+depth:
            keys.append(66)
            path.append(path[-1]+1)
        while path[-1] > starts[t-1]-3:
            keys.append(130)
            path.append(path[-1]-1)
    data = replay(keys, f'{output.name}-reverse{lens}', starts=starts, out=output)[2:]
    assert len(data) == len(path)
    for i, s in enumerate(data):
        assert s[7] == path[i] and not s[10], (output.name, i, path[i], s)


def compare_native(output, starts):
    # Keep the same movement, lens and sprite policy in the control build.
    # Disable staging, repeated texel reuse and the fast billboard sampler together.
    profile = output/'profile'
    core = (root/'game/core.sources').read_text().split()
    with TemporaryDirectory() as directory:
        control = Path(directory)
        config = (profile/'turn_profile.hpp').read_text()
        (control/'turn_profile.hpp').write_text(config.replace('#define TURN_STAGED 1', ''))

        def render(includes):
            binary = control/'check'
            subprocess.run(['g++', '-std=c++17', '-O2', '-fno-strict-aliasing',
                            '-fno-exceptions', '-fno-rtti', '-fno-threadsafe-statics',
                            f'-I{includes}', f'-I{profile}', '-I.', 'trials/kl2/graph_check.cpp',
                            *core, '-o', binary], cwd=root, check=True)
            return subprocess.check_output([binary])

        staged = render(profile)
        frames = len(starts)*15*2*2
        assert len(staged) == frames*1536*4
        assert staged == render(control), output.name
        print(f'{output.name} matched all {frames} native turn images.')


def check(case, swing, capture, native):
    count = 16 if case == 'wide16' else 8
    name = case + ('-swing' if swing else '-rail')
    staggered = case == 'crossing'
    cluster = staggered or case in ('packed', 'patrol')
    output, starts, end = prepare(
        count, name, wide=True, crowd=cluster or case in ('dense', 'moving', 'tight'),
        moving=staggered or case in ('moving', 'patrol'), swing=swing, tight=case == 'tight',
        cluster=cluster, staggered=staggered)
    if native:
        compare_native(output, starts)
    for lens in (0, 1):
        if cluster:
            combat(output, starts, lens, capture and not lens)
        for gait in ('walk', 'run', 'mixed'):
            traverse(output, starts, end, lens, gait, cluster=cluster, staggered=staggered,
                     capture=capture and not lens and gait == 'run')
        reverse(output, starts, lens)


if __name__ == '__main__':
    assert chain_mode, 'Use KL2_MODE=chain'
    parser = argparse.ArgumentParser(description=__doc__)
    cases = ['dense', 'moving', 'wide8', 'wide16', 'packed', 'patrol', 'crossing']
    parser.add_argument('cases', nargs='*', default=cases)
    parser.add_argument('--native', action='store_true')
    parser.add_argument('--rail', action='store_true')
    parser.add_argument('--capture', action='store_true')
    args = parser.parse_args()
    for case in args.cases:
        if case not in cases + ['tight']:
            parser.error('unknown scale fixture '+case)
        check(case, not args.rail, args.capture, args.native)
