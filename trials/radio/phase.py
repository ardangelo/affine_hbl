"""Vary the alignment of the previously late inspection path with the song."""
from concurrent.futures import ThreadPoolExecutor
from pathlib import Path
import os
from types import SimpleNamespace
from tools.profile_renderer import measure_route, symbols

variant = {"1":"vox","2":"speech","3":"sunny"}.get(os.environ.get("VOX"),"radio")
rom = Path(f'build/audio/{variant}/main.gba').resolve()
table = symbols(rom.with_suffix(".elf"))
line = Path("tools/wall_stress_inputs.txt").read_text().splitlines()[55]
route = [tuple(map(int, pair.split(","))) for pair in line.split()]


def test(delay):
    keys = [(0,96+delay),(12,2),(0,2)]+route
    result = measure_route(SimpleNamespace(rom=rom), table, keys, 116+delay)
    assert set(result["refreshIntervals"])=={2}, (delay,result)


if __name__=="__main__":
    with ThreadPoolExecutor(4) as pool:
        list(pool.map(test,range(0,128,2)))
    print("Path 56 held cadence at 64 offsets")
