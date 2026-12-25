"""Run the standard shop replays and summarize actual Runner VRAM writes."""
import json
from pathlib import Path
import sys
sys.path.insert(0, str(Path.cwd()))
from tools.shop_replay import measure, percentile

root = Path('build/runner64')
for handheld, mode in ((True, 'handicam'), (False, 'steady')):
    measure(handheld, root=root, release=root/'release/main.gba', timer=root/'timer/main.gba')
    rows = json.loads((root/mode/'uploads.json').read_text())
    assert {r[4] for r in rows} == set(range(19)), 'unmeasured pose or zoom crop'
    for prior, current in zip(rows, rows[1:]):
        if prior[1]+1 == current[1] and prior[4] == current[4]:
            assert current[2] == 0, 'repeated pose upload'
    for route in ('all', 'combat', 'free', 'sprint'):
        selected = [r for r in rows if route == 'all' or route == r[0] or
                    (route == 'combat' and r[0] in ('arcade', 'crossing', 'gallery'))]
        sizes = [r[2] for r in selected]
        assert all(0 <= n <= 2048 and n%32==0 for n in sizes)
        costs = [r[3] for r in selected if r[2]]
        print(mode, route, 'samples', len(sizes), 'writes', len(costs), 'bytes', sum(sizes),
              'mean', round(sum(sizes)/len(sizes), 1), 'max', max(sizes),
              'write cycles median/p95/max', percentile(costs,1,2),percentile(costs,95,100),max(costs))
