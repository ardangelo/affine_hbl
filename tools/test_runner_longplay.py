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
            patches, art/'armory.png', art/'actors.png', cover, aimed, sockets, eyes, sprint,
            aim_kit=runner_longplay.reduction.policy()['runner_aim_kit'])
        bank = runner_longplay.build()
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

        def check_view(sheet, index, pair, x, y):
            src = sheet[y:y+64,x:x+64]
            high, low = index+(pair&255), index+(pair>>8)
            np.testing.assert_array_equal(np.concatenate((halves[high], halves[low])), src)
            result = np.concatenate((decoded[high], decoded[low]))
            self.assertLess(np.count_nonzero(result != src), np.count_nonzero(result != src[:, ::-1]))

        with Image.open(art/'sprint.png') as image:
            running = np.array(image)
        with Image.open(art/'cover.png') as image:
            crawling = np.array(image)
        with Image.open(art/'motion.png') as image:
            motion = np.array(image)
        for k in range(4):
            for i in range(4):
                check_view(motion, 0, actions[18*k+i], 64*i, 64*k)
        for view, angle in enumerate((22,-26,62,0,112,157,-158,-113,-68)):
            for k in range(4):
                for phase in range(4):
                    i = 4*k+phase
                    check_view(running, sprint[17*view], sprint[17*view+1+i],64*i,64*ANGLES.index(angle))
                    if angle:
                        j = WALK_ANGLES.index(angle)*4+phase
                        check_view(crawling,cover[71*k],cover[71*k+31+j],64*(len(COVER_STILLS)+j),64*k)

        self.assertEqual((len(aimed),len(sockets)), (92,91))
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

        # Sharing must leave the equipment states and every motion distinct.
        parts = [part.tobytes() for part in after.reshape(-1,32,8,8)]
        self.assertEqual(len({tuple(parts[kit:36:4]) for kit in range(4)}), 4)
        for view in range(9):
            # Two foreshortened rifle and shotgun holds differ by just
            # one or three source bytes. Only these pairs can coalesce.
            count = len(set(parts[4*view:4*view+4]))
            if count != 4:
                self.assertIn(view, (1,3))
                self.assertEqual(count, 3)
                self.assertEqual(parts[4*view+2], parts[4*view+3])
            start = 5*view+1
            self.assertEqual(len({parts[i] for i in legs[start:start+4]}), 4)
            origin = sprint[17*view]
            for kit in range(4):
                start = 17*view+1+4*kit
                poses = sprint[start:start+4]
                self.assertGreaterEqual(len({parts[origin+(i&255)] for i in poses}), 3)
                self.assertEqual(len({parts[origin+(i>>8)] for i in poses}), 4)
        for kit in range(4):
            first = kit*71
            frames = {(parts[cover[first]+(pair&255)], parts[cover[first]+(pair>>8)])
                      for pair in cover[first+31:first+63]}
            self.assertEqual(len(frames), 32)
