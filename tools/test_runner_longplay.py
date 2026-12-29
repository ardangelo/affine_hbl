"""Round-trip Longplay art through the production pose and OBJ decoder."""
import subprocess
import tempfile
import unittest
from pathlib import Path

import numpy as np
from PIL import Image

from .runner_poses import ANGLES, COVER_STILLS, WALK_ANGLES

from . import runner_art, runner_longplay
from .compile_map import compile_map
from .character_poses import COMPOSED


class LongplayRunnerTests(unittest.TestCase):
    def test_dense_overlap(self):
        # Two chains can share a prefix. A cycle must leave a head intact.
        tiles = [list(range(i, i+16)) for i in (4, 0, 2, 16)]
        tiles += [tiles[0][:4] + [9]*12, [9]*12 + tiles[1][:4]]
        starts, data = runner_longplay.pack_dense(tiles)
        self.assertLess(len(data), 16*len(tiles))
        for start, tile in zip(starts, tiles):
            self.assertEqual(data[2*start:2*start+16], tile)

    def test_poses(self):
        art = runner_longplay.ART
        patches = compile_map(Path('maps/doorway.json'))['sprite_patches']
        cover, aimed, sockets, eyes, sprint = [], [], [], [], []
        source, ids, legs, actions = runner_art.compile_sheet(
            patches, art/'armory.png', art/'actors.png', cover, sprint)
        from .character_selection import remap, curated
        policy = runner_longplay.reduction.policy()
        source, first=remap(source,ids,legs,actions,cover,aimed,sprint,COMPOSED,eyes,sockets,policy)
        bank = runner_longplay.build()
        self.assertEqual(bank["smallBase"],[182])
        self.assertEqual(first,182)
        self.assertNotIn("incline", bank)
        self.assertFalse(any(k >> 14 == 1 for k in bank['starts']))
        self.assertEqual(bank["footprints"], runner_art.footprints(art))
        for key, expected in dict(cover=cover, aimed=aimed, eyes=eyes, sockets=sockets,
                                  legs=legs, actions=actions, sprint=sprint).items():
            self.assertEqual(bank[key], expected, key)

        with tempfile.TemporaryDirectory() as tmp:
            target = Path(tmp)/'game/generated/runner_art.gen.hpp'
            target.parent.mkdir(parents=True)
            runner_art.emit(bank, target)
            probe = Path(tmp)/'decode'
            subprocess.run(['g++', '-O2', '-std=c++17', '-DSYS_SDL', '-DSHOP_GAME', '-DSHOP_LONGPLAY',
                            '-I'+tmp, '-I.', '-x', 'c++', '-', 'math/division.iwram.cpp', '-o', probe], text=True, check=True, input=r'''
#include "game/render/RunnerArt.hpp"
#include <cstdio>

int main() {
    for (unsigned part=0;part<sizeof(runner64::starts)/sizeof(uint16_t);++part) {
        runner64::Pose pose(part<<16);
        for (unsigned i=0;i<32;++i) {
            uint16_t tile[16];
            runner64::unpack(pose.tile[i],tile);
            if (std::fwrite(tile,sizeof tile,1,stdout)!=1) return 1;
        }
    }
}
''')
            packed = subprocess.check_output([probe])

        def tiles(raw):
            data = np.frombuffer(raw, np.uint8)
            return np.stack([data & 15, data >> 4], axis=1).reshape(-1, 8, 8)

        before = tiles(b''.join(source[i] for i in ids))
        after = tiles(packed)
        self.assertEqual(before.shape, after.shape)
        np.testing.assert_array_equal(before == 6, after == 6)
        np.testing.assert_array_equal(before.any(axis=(1,2)), after.any(axis=(1,2)))
        changes = (before > 0) != (after > 0)
        self.assertLessEqual(changes.sum(axis=(1,2)).max(), 1)
        self.assertLessEqual(changes.sum()*200, np.count_nonzero(before))

        # Compare against the authored camera (independent of compile_sheet).
        # Reflected tile keys must never turn a whole pose around.
        def rows(data):
            return data.reshape(-1,4,8,8,8).transpose(0,1,3,2,4).reshape(-1,32,64)

        halves, decoded = rows(before), rows(after)

        # Compare every authored multiboot cell before clustering. Include
        # the last subgun frame and every lower-half alias.
        for i,cell in enumerate(curated(COMPOSED, policy['character_poses'])):
            start=first+2*(80+i)
            np.testing.assert_array_equal(halves[start:start+2].reshape(64,64),np.asarray(cell))
        self.assertEqual(len(halves),first+2*5*80)

        # Test actual pose pixels at the projected eye and grip including
        # mirrored dictionary keys and recoil, in the shared body bank.
        for i, grip in enumerate(sockets):
            start = 92*(i//91)
            pair = aimed[start+1+i%91]
            for point in (grip, eyes[i]):
                x, y = point & 255, point >> 8
                part = aimed[start]+((pair >> (8*(y//32))) & 255)
                tile = 32*part + 8*((y//8)%4) + x//8
                self.assertEqual(before[tile, y%8, x%8], after[tile, y%8, x%8], (i, x, y))

        def pose(kit,i):
            j=first+2*(kit*80+i)
            return decoded[j:j+2].tobytes()
        for kit in range(5):
            for i in (0,5,10,15,20,24,28,32,36,49):
                self.assertEqual(len({pose(kit,i+k) for k in range(4)}),4)
            self.assertEqual(len({pose(kit,i) for i in range(57,65)}),8)
            if kit:
                self.assertEqual(len({pose(kit,i) for i in (40,41,42)}),3)
                self.assertEqual(len({pose(kit,i) for i in (45,46,47,48)}),4)
        self.assertEqual(len({pose(kit,4) for kit in range(5)}),5)
