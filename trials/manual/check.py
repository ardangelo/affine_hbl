"""Build and run the controller checks from the trial checkout root."""
import json
from pathlib import Path
import subprocess
import sys

here = Path(__file__).parent
masks = {k: 1 << i for i,k in enumerate('A B Select Start Right Left Up Down R L'.split())}
masks['-'] = 0
sources = Path('game/core.sources').read_text().split()
Path('build').mkdir(exist_ok=True)
subprocess.run(['g++','-std=c++17','-O2','-I.','-DSYS_SDL','-DSHOP_GAME',
                here/'check.cpp',*sources,'game/render/SoftwareRenderer.cpp','system/Hud.cpp',
                '-o','build/manual-check'],check=True)
for path in list(map(Path,sys.argv[1:])) or sorted(here.glob('*.json')):
    steps = json.loads(path.read_text())
    keys = ['%d %d' % (sum(masks[k] for k in b.split('+')),n) for b,n in steps]
    subprocess.run(['build/manual-check',path.stem],input='\n'.join(keys),text=True,check=True)
