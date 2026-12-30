"""Exercise an edit from an indexed master through both production OBJ decoders."""
from pathlib import Path
import shutil
import subprocess
import tempfile
import unittest

import numpy as np
from PIL import Image

from . import character_art, runner_art, runner_longplay, runner_team
from .compile_map import compile_map


HEADER = Path('game/generated/runner_art.gen.hpp')
PROBE = r'''
#include "game/render/RunnerArt.hpp"
#include <cstdio>
int main() {
    SpritePlan plan{};
    plan.weapon=1;
    plan.gait=4;
#ifdef SHOP_TEAM
    plan.fullBody=true;
#endif
    runner64::Pose pose(runner64::select(0,plan));
    for (unsigned i=0;i<64;++i) {
        uint16_t tile[16];
        runner64::unpack(pose.key(i),tile);
        if (std::fwrite(tile,sizeof tile,1,stdout)!=1) return 1;
    }
}
'''


def decode(folder, exe, reduced):
    flags = ['-DSHOP_LONGPLAY'] if reduced else []
    subprocess.run(['g++', '-std=c++17', '-O2', '-DSYS_SDL', '-DSHOP_GAME', *flags,
                    '-I'+str(folder), '-I.', '-x', 'c++', '-', 'math/division.iwram.cpp',
                    '-o', exe], text=True, input=PROBE, check=True)
    raw = np.frombuffer(subprocess.check_output([exe]), np.uint8)
    pixels = np.stack([raw & 15, raw >> 4], axis=-1)
    return pixels.reshape(8, 8, 8, 8).transpose(0, 2, 1, 3).reshape(64, 64)


class CharacterPipelineTests(unittest.TestCase):
    def test_shared_master(self):
        art = runner_longplay.ART
        patches = compile_map(Path('maps/doorway.json'))['sprite_patches']
        with tempfile.TemporaryDirectory() as tmp:
            root = Path(tmp)
            source = root/'masters'
            composed = root/'composed'
            exe = root/'probe'
            shutil.copytree(character_art.SOURCE, source)
            header = root/HEADER
            header.parent.mkdir(parents=True)
            # Mark the resting pistol torso with the protected flash index.
            # Loading the sheet into memory keeps the real inputs untouched.
            master = source/'kit1.png'
            with Image.open(master) as original:
                sheet = original.copy()
            sheet.paste(6, (30, 4*64+18, 34, 4*64+22))
            sheet.save(master, transparency=0)
            character_art.compile_art(source, composed)
            for reduced in (False, True):
                with self.subTest(multiboot=reduced):
                    default = Path('build/longplay') if reduced else Path('.')
                    before = decode(default, exe, reduced)
                    if reduced:
                        bank = runner_longplay.build(patches=patches, folder=composed)
                    else:
                        bank = runner_team.compile_art(patches, art/'armory.png',
                                                       art/'actors.png', folder=composed)
                    runner_art.emit(bank, header)
                    after = decode(root, exe, reduced)
                    self.assertFalse((before[18:22, 30:34] == 6).all())
                    self.assertTrue((after[18:22, 30:34] == 6).all())
            # Kane has no multiboot slot. The reduced pack must not read it.
            shutil.rmtree(composed/'kane')
            self.assertEqual(bank, runner_longplay.build(patches=patches, folder=composed))
