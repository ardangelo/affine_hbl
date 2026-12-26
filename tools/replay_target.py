"""Keep the standalone multiboot test captures separate from cartridge results."""
import os
from pathlib import Path

longplay = os.environ.get("LONGPLAY") == "1"
suffix = "-longplay" if longplay else "-cart" if os.environ.get("CART") == "1" else ""
root = Path("build/longplay/review" if longplay else "build/shop")
release = Path("build/gba-silent-longplay/main.gba" if longplay else "main.gba")
