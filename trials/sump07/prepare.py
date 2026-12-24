"""Bake the playable profile privately, with the same inputs as Stage Designer."""
from pathlib import Path
import shutil
import subprocess
import sys
from bake_player import bake

here = Path(__file__).resolve().parent
root = here.parents[1]
build = root / "build/sump07/profile"
sys.path.insert(0, str(root/"tools/stage_designer"))
from sources import Sources

src = Sources(root, here/"shift.json")
for folder in ("tools/bsp-viewer/src","maps","game/generated"):
    (build/folder).mkdir(exist_ok=True,parents=True)
for script in (root/"tools").glob("*.py"):
    shutil.copyfile(script, build/"tools"/script.name)
paths = src.stage(build, src.inputs[src.map])
subprocess.run([sys.executable,"-c","from generate_demo_assets import generate; from pathlib import Path; "
                "import sys; generate(*map(Path,sys.argv[1:]))", *paths],cwd=build/"tools",check=True)

bake(build)
