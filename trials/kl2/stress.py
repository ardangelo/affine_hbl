"""Check every controllable pose with an approach and both turn directions."""
from PIL import Image
from replay import rail_edges, replay
from variant import mode, out, join_limit

cases = []
keys = []
for wide in (0, 1):
    for tilt in range(-3, 4):
        for offset in range(-2, 3):
            # Finish the previous turn, reset, then choose the second lens.
            keys.extend([8, 4 if wide and len(cases) == 35 else 8])
            dx = offset - (2 if wide else 0)
            dy = tilt - (3 if wide else 0)
            for i in range(6):
                move = 1
                if i < abs(dx):
                    move |= 16 if dx > 0 else 32
                if i < abs(dy):
                    move |= 64 if dy > 0 else 128
                keys.append(move)
            cases.append((len(keys), offset*64, tilt*364, wide))
            keys.extend([64]*41 + [128]*35)


def sweep(left):
    tag = 'left' if left else 'right'
    run_keys = keys.copy()
    if left:
        for index, *_ in cases:
            run_keys[index+12] |= 2
    samples = replay(run_keys, f'{tag} 70 poses', midpoints=tag)
    delays = []
    for index, x, pitch, wide in cases:
        run = samples[index:index+77]
        assert all(s[3:5] == (x+128, pitch+1092) and s[9] == wide for s in run)
        path = [s[7] for s in run]
        assert path[:13] == list(range(13))
        first = path.index(13)
        assert path[first:first+16] == list(range(13,29)), path
        last = len(path) - 1 - path[::-1].index(27)
        assert path[last:last+16] == list(range(27,11,-1)), path
        assert first == 13
        delays.append(first-13)
    print(f'{delays.count(0)}/70 immediate turns, maximum extra tics {max(delays)}.')

    # The sign and patrol advance between passes. The near floor or
    # counter in the middle stays static. It must retrace in reverse.
    patches = []
    # Check the two captures per pose, one per direction. The pitch control
    # moves the horizon by about four pixels per step at these two lenses.
    gaps = []
    for i,s in enumerate(samples):
        if s[7] != 20:
            continue
        with Image.open(out/f'{tag}-{i:04}.png') as image:
            rgb = image.convert('RGB')
            patches.append(rgb.crop((64,144,176,160)).tobytes())
            if join_limit is not None:
                a,b = rail_edges(rgb,80+4*(s[4]//364-3))
                gaps.append(abs(a-b))
    assert len(patches) == 140 and patches[::2] == patches[1::2], tag
    if join_limit is None:
        return patches
    print(f'{gaps.count(0)}/140 exact counter joins. Largest difference {max(gaps)} pixels.')
    assert max(gaps) <= join_limit
    return patches


right = sweep(False)
if mode != 'dual':
    left = sweep(True)
    assert all(a != b for a,b in zip(right,left)), 'hand selection ignored'
    print('All 140 static foregrounds differ by hand and retrace in reverse.')
(out/'sweep.txt').write_text((out/'study.txt').read_text())
