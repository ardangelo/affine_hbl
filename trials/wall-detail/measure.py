"""Check wall-detail presentation and cycle budgets against both shop replays."""
from pathlib import Path
import sys

sys.path.insert(0, str(Path.cwd()))
from tools.shop_replay import measure

root = Path('build/wall-detail')
for handheld in (True, False):
    measure(handheld, root=root, release=root/'release/main.gba', timer=root/'timer/main.gba')
