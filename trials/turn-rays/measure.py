"""Collect independent publication and timer traces for the first arch."""
import json
from pathlib import Path
import statistics
import sys

from tools.shop_replay import replay

mode = sys.argv[1]
samples = []
for handheld in (True, False):
    camera = 'handicam' if handheld else 'steady'
    out = Path(mode, camera).resolve()
    out.mkdir(parents=True, exist_ok=True)
    for name, rom in [('timer', 'build/gba-bench/main.gba'), ('display', 'main.gba')]:
        rows = replay(Path(rom), out, handheld)
        (out / (name + '.json')).write_text(json.dumps(rows))
        for route in ('free', 'crossing'):
            values = rows[route]
            starts = [i for i, row in enumerate(values) if row[-1] == 1]
            if route == 'free':
                assert len(starts) == 4
                starts = [starts[0], starts[-1]]
            else:
                assert len(starts) == 1
            for at in starts:
                if name == 'timer':
                    pick = values[at:at + 10]
                    assert [r[-1] for r in pick] == [*range(1, 10), 0]
                    cycles = [v[1] for v in pick]
                    samples.extend(cycles)
                    print(mode, camera, route, at, cycles, 'peak', max(cycles))
                else:
                    gaps = [b[0] - a[0] for a, b in zip(values[at-1:at+10], values[at:at+11])]
                    print(mode, camera, route, at, 'refreshes', gaps)
                    assert gaps == [2] * 11
assert len(samples) == 60 and max(samples) < 561792
print('mean', statistics.mean(samples), 'peak', max(samples))
