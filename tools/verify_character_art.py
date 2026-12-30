"""Compare the public cartridge selector's decoded pixel stream with each composed cell."""
from pathlib import Path

from .character_poses import COMPOSED, HAND, SCENES, SPRINT_END, WEAPONS, Poses, cell


def verify():
    # The native test emits complete drawings in logical order. A sprint
    # uses only carry, so skip the duplicated hand columns in those rows.
    count = 0
    with Path('build/shop/decoded.bin').open('rb') as pixels:
        for folder in (COMPOSED, COMPOSED/'kane'):
            for environment in (False, True):
                layouts = SCENES if environment else (('kit', len(HAND), 2041),)
                for weapon in WEAPONS:
                    pose = Poses(folder, weapon)
                    for name, _, size in layouts:
                        for index in range(size):
                            if name == 'kit' and 72*len(HAND) <= index < SPRINT_END and index % len(HAND):
                                continue
                            expected = cell(pose.sheets[name], index).tobytes()
                            if pixels.read(len(expected)) != expected:
                                raise ValueError(f'Decoded pixels differ for {folder}/{weapon} {name} {index}')
                            count += 1
        if pixels.read(1):
            raise ValueError('Unexpected extra cartridge drawings')
    print(f'{count:,} cartridge drawings matched their composed sheets')


if __name__ == '__main__':
    verify()
