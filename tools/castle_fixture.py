"""Generate a private four-room profile for renderer and authoring regression tests."""
import shutil
import subprocess
import sys
from pathlib import Path

ROOT = Path(__file__).resolve().parents[1]
CASTLE = ROOT / "tests/fixtures/castle"


def prepare(root):
    shutil.copytree(CASTLE, root, dirs_exist_ok=True)
    (root / "game/generated").mkdir(parents=True, exist_ok=True)
    (root / "tools/bsp-viewer/src").mkdir(parents=True, exist_ok=True)
    for script in (ROOT / "tools").glob("*.py"):
        shutil.copyfile(script, root / "tools" / script.name)
    subprocess.run([sys.executable, "tools/generate_demo_assets.py"], cwd=root, check=True)


if __name__ == "__main__":
    prepare(ROOT / "build/tests/castle")
