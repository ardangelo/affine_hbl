"""Verify the AI cartridge mode and published sprites on a short mGBA run."""
import os
from pathlib import Path
from types import SimpleNamespace

from tools.profile_renderer import run, symbols
from . import ROOT


def main():
    os.chdir(ROOT)
    (ROOT/'build/kane').mkdir(parents=True,exist_ok=True)
    table = symbols(Path('main.elf'))
    script = ('local display, sprites, marker = '
              f'{table["frames::displayIndex"]}, {table["spriteDiagnostics"]}, 990\n'
              + Path(__file__).with_suffix('.lua').read_text())
    lines = run(SimpleNamespace(rom=Path('main.gba')), script)
    if not lines or not lines[-1].startswith('PROFILE|KANE|'):
        raise RuntimeError('Incomplete mGBA run')
    for report in lines[:-1]:
        print(report)
    frames, late, cycles, drops, markers = map(int, lines[-1].split('|')[2:])
    print(f'{frames} flips, {late} late, peak {cycles} OBJ cycles, {drops} drops, {markers} markers')
    # Each sequence can start halfway through the two-refresh cadence.
    assert frames >= 219//2 + 83//2 and not late and not drops and markers and cycles <= 1210


if __name__ == '__main__':
    main()
