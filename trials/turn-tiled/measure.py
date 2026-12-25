"""Time the planted arch turn separately from the existing shop replay."""
from collections import Counter
import json
from pathlib import Path
import sys

sys.path.insert(0, str(Path.cwd()))
from tools.shop_replay import replay
from tools.profile_renderer import percentile


def measure(handheld):
    mode = 'handheld' if handheld else 'steady'
    out = Path('build', 'turn-tiled', mode).resolve()
    out.mkdir(parents=True, exist_ok=True)
    frames = replay(Path('main.gba'), out, handheld)
    timing = replay(Path('build/gba-bench/main.gba'), out, handheld)
    (out/'profile.json').write_text(json.dumps(dict(frames=frames, timing=timing)))
    duration = json.loads(Path('game/generated/doorway.json').read_text())['camera_paths'][0]['duration']
    for name in ('crossing', 'free'):
        samples = timing[name]
        indices = [i for i, row in enumerate(samples) if row[-1] == 1]
        assert len(indices) == (1 if name == 'crossing' else 4)
        costs = []
        for i in (indices if len(indices) == 1 else [indices[0],indices[-1]]):
            arch = samples[i:i+duration]
            assert [row[-1] for row in arch] == [*range(1,duration), 0]
            costs.extend(row[1] for row in arch)
        print(mode, name, len(costs), 'median', percentile(costs,1,2),
              'p95', percentile(costs,95,100), 'peak', max(costs))
        assert max(costs) < 561792
    # Count adjacent interior samples within each contiguous route.
    gaps, missed = Counter(), Counter()
    for name, rows in frames.items():
        if name in ('clear', 'turn'):
            continue
        for a,b in zip(rows,rows[1:]):
            delta = b[0]-a[0]
            if a[-1] and b[-1]:
                gaps[delta] += 1
            if delta != 2:
                missed[(name, bool(a[-1] or b[-1]))] += 1
    print(mode, 'turn intervals', gaps, 'misses by route and turn status', missed)
    assert set(gaps) == {2} and not any(turn for _,turn in missed)


for handheld in (True,False):
    measure(handheld)
