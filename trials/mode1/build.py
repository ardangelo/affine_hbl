"""Build a disposable Mode 1 shop with the production Makefile and link audit."""
import argparse
from pathlib import Path
import shutil
import subprocess

trial = Path(__file__).resolve().parent
parser = argparse.ArgumentParser()
parser.add_argument('variant', choices=('baseline', 'split', 'pooled', 'floor'))
parser.add_argument('--compare', action='store_true', help='visual check only, fixed one tic per page')
args = parser.parse_args()
dest = Path('build/mode1') / (('parity-' if args.compare else '') + args.variant)

# Only these sources enter the copy. No symlinks, host build products,
# generator invocation, or changes to tracked production files.
sources = [Path(p) for p in ('main.cpp', 'register.hpp', 'event.hpp', 'Makefile',
                             'tools/check_gba_link.py', 'tools/audio_budget.py')]
for directory in ('game', 'system', 'math'):
    sources.extend(p for p in Path(directory).rglob('*')
                   if p.is_file() and p.suffix in {'.cpp', '.hpp', '.h', '.s', '.sources', '.inc'})
for p in sources:
    (dest/p).parent.mkdir(parents=True, exist_ok=True)
    shutil.copyfile(p, dest/p)
for p in (*trial.glob('*.hpp'), trial/'Profile.cpp'):
    shutil.copyfile(p, dest/p.name)
subprocess.run(['patch', '-p1', '--batch', '--fuzz=0', '-i', str(trial/'shop.patch')],
               cwd=dest, check=True)
if args.compare:
    # Keep camera tics identical despite the rendering time difference.
    game = dest/'game/Game.iwram.cpp'
    advance = 'clock_.advance(video::waitForPublication(period));'
    source = game.read_text()
    assert source.count(advance) == 1
    game.write_text(source.replace(advance, 'video::waitForPublication(period);\n    clock_.advance(2);'))
subprocess.run(['make', '-j8', 'VARIANT='+args.variant.upper(), 'check-gba-link'],
               cwd=dest, check=True)
