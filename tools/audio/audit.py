"""Compare release and silent links with the original reserves."""
from pathlib import Path
import re
import subprocess
import sys

from tools import audio_budget


def usage(folder, silent=False):
    cmd = [sys.executable, '-m', 'tools.check_gba_link', '--turn-overlay']
    if silent:
        cmd.append('--audio')
    for ext in ('gba','elf','map'):
        cmd.extend(['--rom' if ext=='gba' else '--'+ext, folder/('main.'+ext)])
    text = subprocess.check_output(cmd, text=True)
    print(folder, text)
    return {key:int(value) for key,value in re.findall(r'(\w+)=(\d+)',text)}


def check(release, silent):
    base = usage(silent, True)
    current = usage(release)
    symbols = subprocess.check_output(['arm-none-eabi-objdump','-tC',release/'main.elf'],text=True)
    # The release stepper times the full tick. Keep the hot path in IWRAM.
    placements = {
        '.iwram': ('pearl::tick','pearl::refill','pearl::play'),
        '.ewram.slow': ('pearl::stop','pearl::activate','pearl::fade','pearl::room')
    }
    code = '.text' if re.search(r'^0*8000000\s+.*\s_start$', symbols, re.M) else '.ewram.slow'
    placements[code] = (*placements.get(code, ()), 'audio::listen', 'pearl::phrase', 'pearl::prime', 'pearl::effects')
    for section, names in placements.items():
        for name in names:
            if not re.search(rf'\s{re.escape(section)}\s+[0-9a-fA-F]+ {re.escape(name)}\(', symbols):
                raise SystemExit(f'Expected {name} in {section}')
    for field, limit in [('ewramBytes',audio_budget.EWRAM_BYTES),
                         ('iwramPeakBytes',audio_budget.IWRAM_BYTES)]:
        delta = current[field]-base[field]
        print('Audio',field,delta,'remaining',limit-delta)
        if not 0 < delta <= limit:
            raise SystemExit(f'{field} increased by {delta}, allowed 1 to {limit}')


if __name__ == '__main__':
    check(*map(Path,sys.argv[1:]))
