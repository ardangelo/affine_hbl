"""Measure the page actually displayed in mGBA and read its timer stamps."""
from collections import Counter
from pathlib import Path
from statistics import median
from types import SimpleNamespace
import csv
import json
import subprocess
import sys

from PIL import Image

sys.path.insert(0, str(Path.cwd()))
from tools.profile_renderer import run, symbols, percentile

trial = Path(__file__).resolve().parent
out = Path('build/mode1') / sys.argv[1]
elf = out/'main.elf'
table = symbols(elf)
status = int(subprocess.check_output([
    'arm-none-eabi-gdb', '-nx', '-batch', '-ex',
    'printf "%u\\n", &((Game*)gameStorage)->session.status', str(elf)
], text=True).splitlines()[-1])
script = f"""
local compare={json.dumps(out.name.startswith('parity-'))}
local display={table['frames::displayIndex']}
local status={status}
local sprites={table['spriteDiagnostics']}
local diag={table['rendererDiagnostics']}
local sample={table['published']}
local out={json.dumps(str(out.resolve()))}
"""
# Reuse the production hardware OAM accounting and status readers.
script += Path('tools/shop_replay.lua').read_text().split('local frame, last')[0]
script += (trial/'replay.lua').read_text()
(out/'replay.lua').write_text(script)
lines = run(SimpleNamespace(rom=out/'main.gba'), script)
assert lines and lines[-1] == 'PROFILE|OK', lines[-2:]


def decode(line):
    _, route, *fields = line.split('|')
    values = list(map(int, fields))
    row = dict(zip('frame page id tick sector turn peakObjLine objects'.split(), values[:8]))
    stamps = values[8:]

    def elapsed(start, stop):
        return ((stamps[stop]-stamps[start]) % 65536)*64

    row.update(sim=elapsed(0, 1), setup=elapsed(2, 3), planes=elapsed(3, 4),
               walls=elapsed(4, 5), actors=elapsed(6, 7), palette=elapsed(7, 8),
               hud=elapsed(8, 9), transfer=elapsed(10, 11))
    row['scene'] = elapsed(2, 5)
    row['post'] = elapsed(6, 9) + row['transfer']
    return route, row


def pairs(rows):
    # Physical second slot includes input/simulation for the NEXT page.
    result = []
    for a, b in zip(rows, rows[1:]):
        interval = b['frame']-a['frame']
        assert interval >= 2 and b['page'] != a['page'] and b['id'] == a['id']+1
        other = a['post'] + b['sim']
        result.append(dict(a, nextSim=b['sim'], other=other,
                           total=a['scene']+other, interval=interval))
    return result


def stats(rows):
    print(len(rows), 'paired samples, peak OBJ row', max(r['peakObjLine'] for r in rows),
          'peak OAM', max(r['objects'] for r in rows))
    print('pass median p95 peak over')
    for k in ('nextSim', 'setup', 'planes', 'walls', 'actors', 'palette', 'hud',
              'transfer', 'scene', 'other', 'total'):
        v = [r[k] for r in rows]
        budget = 561792 if k == 'total' else 280896
        print(k, int(median(v)), percentile(v, 95, 100), max(v), sum(i > budget for i in v))
    durations = [r['interval'] for r in rows]
    fps = 16777216 * len(rows) / (280896 * sum(durations))
    print('intervals', Counter(durations), 'fps', round(fps, 2))
    worst = max(rows, key=lambda r: r['scene'])
    print('peak scene at', worst['id'], 'tic', worst['tick'])


routes = {'walk': [], 'aim': []}
for line in lines[:-1]:
    route, row = decode(line)
    routes[route].append(row)
for route, frames in routes.items():
    print(route)
    rows = pairs(frames)
    if not out.name.startswith("parity-"):
        stats(rows)
    with (out/(route+'.csv')).open('w') as f:
        writer = csv.DictWriter(f, fieldnames=rows[0])
        writer.writeheader()
        writer.writerows(rows)

walk = routes['walk']
turns = []
for i, r in enumerate(walk):
    if r['turn'] and not walk[i-1]['turn']:
        turns.append([])
    if r['turn']:
        turns[-1].append(r)
assert len(turns) == 4
assert all(a['turn'] < b['turn'] for t in turns for a, b in zip(t, t[1:]))
print('turns', list(map(len, turns)))
if not out.name.startswith("parity-"):
    stats([row for t in turns for row in pairs(t)])

montage = Image.new('RGB', (4*240, 4*160))
for i, turn in enumerate(turns):
    middle = walk.index(turn[len(turn)//2])
    end = walk.index(turn[-1])
    for j, at in enumerate([walk.index(turn[0])-5, middle, end+1, end+9]):
        with Image.open(out/(str(walk[at]['id'])+'.png')) as im:
            assert im.size == (240, 160)
            montage.paste(im, (j*240, i*160))
montage.save(out/'review.png')
