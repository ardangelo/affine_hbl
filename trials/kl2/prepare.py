"""Bake the playable profile privately, with the same inputs as Stage Designer."""
from pathlib import Path
import json
import shutil
import subprocess
import sys
from variant import mode, out, layout

here = Path(__file__).resolve().parent
root = here.parents[1]
build = out/"profile"
sys.path.insert(0, str(root/"tools/stage_designer"))
from sources import Sources

src = Sources(root, here/"shop.json")
for folder in ("tools/bsp-viewer/src","maps","game/generated"):
    (build/folder).mkdir(exist_ok=True,parents=True)
for script in (root/"tools").glob("*.py"):
    shutil.copyfile(script, build/"tools"/script.name)
draft = src.inputs[src.map]
if mode not in ('dual','single'):
    if mode == 'chain':
        from spacing import configure
        configure()
        from chain import build_chain
        build_chain(src)
    else:
        layout(src.doc)
    # The map compiler requires every material in the staged pack to be bound.
    if mode in ('open', 'offset'):
        unused = {'Arcade-rail', 'Gallery-rail'} if mode == 'open' else {'Arcade-rail'}
        src.manifest['faces'] = [f for f in src.manifest['faces'] if f['id'] not in unused]
        src.inputs[src.assets.parent/'surfaces.json'] = json.dumps(src.manifest).encode()
    draft = json.dumps(src.doc).encode()
paths = src.stage(build, draft)
(build/'turn_config.hpp').write_text(f'#define KL2_SINGLE {int(mode != "dual")}\n#define KL2_CHAIN {int(mode == "chain")}\n')
subprocess.run([sys.executable,"-c","from generate_demo_assets import generate; from pathlib import Path; "
                "import sys; generate(*map(Path,sys.argv[1:]))", *paths],cwd=build/"tools",check=True)
