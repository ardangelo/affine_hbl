"""Compare the cartridge stream and Longplay boot decoder with the indexed masters."""
from copy import deepcopy
from pathlib import Path
import struct
import subprocess
import tempfile
import unittest

from PIL import Image

from . import guard_art, reduction


PROBE = r'''
#include <cassert>
#include <cstdio>
#include <cstring>
#include <iterator>
#include "game/assets/TileStream.hpp"
#include "game/render/Sprites.hpp"
#include "game/shop/Encounter.hpp"

#ifdef SHOP_LONGPLAY
#include "build/longplay/guard_art.hpp"

// Host equivalent of longplay.ld's longplayPatches = BG0 + 64.
extern "C" { alignas(4) uint16_t background[8192]; }
#else
#include "build/guard_art.hpp"
#endif

int main() {
    using namespace generated::assets;
    constexpr shop::GuardBeat beats[] = {BEAT_NAMES};
#ifdef SHOP_LONGPLAY
    uint16_t obj[sizeof(objTiles)/2];
    unpackTiles(background, boot.packedBG0);
    unpackTiles(obj, boot.packedObj);
    assert(!std::memcmp(background, tiles, sizeof(background)));
    assert(!std::memcmp(obj, objTiles, sizeof(obj)));
#endif
    for (unsigned row=0; row<10; ++row) {
        for (auto beat:beats) {
            const auto a=enemyArt::drawing(row>=5,row%5,unsigned(beat),false);
            const auto b=enemyArt::drawing(row>=5,row%5,unsigned(beat),true);
            assert(!a.mirror && b.mirror && a.patch==b.patch);
            assert(!std::memcmp(&a.support,&b.support,sizeof(a.support)));
            assert(a.support.rx>=8 && a.support.rx<=17 && a.support.ry>=3 && a.support.ry<=8);
#ifdef SHOP_LONGPLAY
            assert(a.patch==enemyArt::drawing(false,row%5,unsigned(beat),false).patch);
            const auto tile=a.patch->tileIndex;
            assert(!(tile%16) && (tile<256 || (tile>=384 && tile<shadowTile)));
            const auto* pixels=obj+16*tile;
#else
            const auto* pixels=a.pixels;
            assert(pixels==b.pixels && !(reinterpret_cast<uintptr_t>(pixels)&3));
            assert(pixels>=enemyArt::images && pixels<=std::end(enemyArt::images)-256);
#endif
            std::fwrite(a.patch, sizeof(*a.patch), 1, stdout);
            std::fwrite(&a.support, sizeof(a.support), 1, stdout);
            std::fwrite(pixels, 512, 1, stdout);
        }
    }
}
'''


def decode(resident):
    flags = ['-DSHOP_LONGPLAY', '-Ibuild/longplay',
             '-Wl,--defsym,longplayPatches=background+64'] if resident else []
    # Exercise the actual gameplay enum values even if their order changes.
    beats = ','.join('shop::GuardBeat::'+beat.capitalize() for beat in guard_art.BEATS)
    with tempfile.TemporaryDirectory() as folder:
        exe = Path(folder)/'probe'
        subprocess.run(['g++', '-std=c++17', '-O2', '-DSYS_SDL', '-DSHOP_GAME', *flags,
                        '-I.', '-x', 'c++', '-', '-o', exe], text=True,
                       input=PROBE.replace('BEAT_NAMES', beats), check=True)
        return subprocess.check_output([exe])


class GuardArtTests(unittest.TestCase):
    def test_cartridge(self):
        self.check_drawings()

    def test_resident(self):
        self.check_drawings(reduction.policy()['guards'])

    def check_drawings(self, selection=None):
        raw = decode(selection is not None)
        layout = struct.Struct('<H7B3x32IbBB512s')
        self.assertEqual(len(raw), 10*28*layout.size)
        slots = set()
        for i, record in enumerate(layout.iter_unpack(raw)):
            bearing, beat = divmod(i, 28)
            model, view = divmod(bearing, 5)
            key = pose = guard_art.BEATS[beat]
            angle = view
            if selection:
                model = guard_art.MODELS.index(selection['model'])
                pose = selection['aliases'].get(key, key)
                angles = [guard_art.VIEWS.index(v) for v in selection['poses'][pose]]
                angle = min(angles, key=lambda a: abs(view-a))
            if pose in guard_art.REACTIONS:
                name, actions = 'guards', guard_art.REACTIONS
            else:
                name, actions = 'combat', guard_art.COMBAT
            x, y = actions.index(pose)*32, (model*5+angle)*32
            with Image.open(guard_art.ART/f'characters/{name}.png') as sheet:
                art = sheet.crop((x, y, x+32, y+32))
            with self.subTest(beat=key, row=bearing):
                slots.add(record[0])
                self.assertEqual(record[1:8], (32, 16, 30, *art.getbbox()))
                self.assertEqual(record[-4:-1], guard_art.support(guard_art.pack(art)))
                for row in range(32):
                    ink = 0
                    for col in range(32):
                        addr = (row//8*4+col//8)*32 + row%8*4 + col%8//2
                        color = (record[-1][addr] >> (4*(col%2))) & 15
                        self.assertEqual(color, art.getpixel((col, row)))
                        ink |= bool(color) << col
                    self.assertEqual(ink, record[8+row])
        if selection:
            self.assertEqual(len(slots), sum(map(len, selection['poses'].values())))
        else:
            self.assertEqual(slots, {0})

    def test_bad_selections(self):
        spec = reduction.policy()['guards']
        for change in (lambda s: s.update(model='unknown'),
                       lambda s: s['aliases'].update(run1='fire'),
                       lambda s: s['poses']['aim'].append('front'),
                       lambda s: s['poses']['aim'].append('rear'),
                       lambda s: s['poses'].pop('fall')):
            invalid = deepcopy(spec)
            change(invalid)
            with self.assertRaises(ValueError):
                guard_art.validate_selection(invalid)
