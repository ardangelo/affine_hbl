"""Recreate the common pre-experiment source tree for the three archway trials."""
from pathlib import Path
from subprocess import run
from tempfile import TemporaryFile
import sys

root = Path(__file__).resolve().parents[1]
if len(sys.argv) != 2:
    raise SystemExit("Usage: python3 trials/turn-base.py NEW_DIRECTORY")
destination = Path(sys.argv[1]).resolve()
destination.mkdir(parents=True, exist_ok=False)
with TemporaryFile() as archive:
    run(["git", "archive", "9526f6bfef9f340cbab7f0b48f2b0a0a961e5659",
         "Makefile", "main.cpp", "event.hpp", "register.hpp", "game", "math", "system",
         "tools/*.py", "tools/shop_replay.lua", "tools/play", "tests/renderer_tests.cpp",
         "maps", "gfx/lava-castle", ".omp/skills/mgba-development/project.json"],
        cwd=root, stdout=archive, check=True)
    archive.seek(0)
    run(["tar", "-x"], cwd=destination, stdin=archive, check=True)
with Path(__file__).with_suffix(".patch").open("rb") as delta:
    run(["patch", "-p1"], cwd=destination, stdin=delta, check=True)
(destination / "tools/bsp-viewer/src").mkdir(parents=True, exist_ok=True)
run(["make", "generate"], cwd=destination, check=True)
