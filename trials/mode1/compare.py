"""One tic per page only for visual checks. No performance numbers from these ROMs."""
import csv
from pathlib import Path
import subprocess
import sys

trial = Path(__file__).resolve().parent


def capture(variant):
    name = 'parity-'+variant
    dest = Path('build/mode1')/name
    subprocess.run([sys.executable, trial/'build.py', variant, '--compare'], check=True)
    subprocess.run([sys.executable, trial/'measure.py', name], check=True)
    with (dest/'walk.csv').open() as f:
        return {int(row['tick']): (dest/(row['id']+'.png')).read_bytes()
                for row in csv.DictReader(f)}


plain = capture('baseline')
optimized = capture('split')
assert len(plain) == 403 and plain.keys() == optimized.keys()
for tick in plain:
    assert plain[tick] == optimized[tick], f'pixel mismatch at tic {tick}'
print('All', len(plain), 'paired walk captures match.')
