"""Prepare the compact character sheets from the indexed PhotoCraft masters."""
import json
from pathlib import Path
import shutil
import subprocess
import tempfile

import numpy as np
from PIL import Image


ROOT = Path(__file__).resolve().parents[1]
SOURCE = ROOT / 'gfx/lava-castle/characters'
DEST = ROOT / 'build/characters'

# Logical order matches the native player banks. Each sprint row has one
# drawing repeated across all hand beats in the master.
WALK_ROWS, BEATS, SPRINT_ROWS = 72, 13, 76
WALK = WALK_ROWS * BEATS
AIM = WALK + SPRINT_ROWS
SPRINT_END = WALK + SPRINT_ROWS * BEATS
KIT_SLOTS = [*range(WALK), *range(WALK, SPRINT_END, BEATS), *range(SPRINT_END, SPRINT_END + 117)]
KIT = len(KIT_SLOTS)
SHELTER, TRAVERSE = 246, 83
SCENES = SHELTER + TRAVERSE
ACTOR = 4 * (KIT + SCENES)


def _layouts():
    for actor in (Path(), Path('kane')):
        for kit in range(1, 5):
            yield actor / f'kit{kit}.png', BEATS, KIT_SLOTS
        for kit in range(1, 5):
            yield actor / f'shelter{kit}.png', 6, range(SHELTER)
            yield actor / f'traverse{kit}.png', 9, range(TRAVERSE)


def _read_sheets(folder):
    palette = None
    frames = []
    for path, cols, slots in _layouts():
        rows = slots[-1] // cols + 1
        with Image.open(folder / path) as image:
            if (image.mode != 'P' or image.size != (cols * 64, rows * 64)
                    or image.info.get('transparency') != 0 or image.getextrema()[1] > 15):
                raise ValueError(f'Expected indexed 4bpp sheet with transparent zero in {path}')
            if palette is None:
                palette = image.getpalette()[:48]
            if len(palette) != 48 or image.getpalette()[:48] != palette:
                raise ValueError(f'Character palette mismatch in {path}')
            page = np.array(image).reshape(rows, 64, cols, 64).transpose(0, 2, 1, 3).reshape(-1, 64, 64)
        if page[slots[-1]+1:].any():
            raise ValueError(f'Unexpected sheet padding in {path}')
        if slots is KIT_SLOTS:
            sprint = page[WALK:SPRINT_END].reshape(SPRINT_ROWS, BEATS, 64, 64)
            if not (sprint == sprint[:, :1]).all():
                raise ValueError(f'Unexpected sprint action in {path}')
        cells = page[slots]
        full = cells[:AIM+54] if slots is KIT_SLOTS else cells
        if (not cells.any((1, 2)).all() or cells[:, 0].any()
                or cells[:, :, [0, -1]].any() or full[:, -1].any()):
            raise ValueError(f'Clipped or empty figure in {path}')
        frames.append(cells)
    return np.concatenate(frames), palette


def read_art(folder: Path):
    """Read both actors' logical poses in the order used by the decoder."""
    return _read_sheets(folder)[0]


def _save_sheets(folder, frames, palette):
    offset = 0
    for path, cols, slots in _layouts():
        rows = slots[-1] // cols + 1
        page = np.zeros((rows * cols, 64, 64), np.uint8)
        page[slots] = frames[offset:offset+len(slots)]
        offset += len(slots)
        if slots is KIT_SLOTS:
            page[WALK:SPRINT_END] = np.repeat(page[WALK:SPRINT_END:BEATS], BEATS, axis=0)
        pixels = page.reshape(rows, cols, 64, 64).transpose(0, 2, 1, 3)
        image = Image.frombytes('P', (cols * 64, rows * 64), pixels.tobytes())
        image.putpalette(palette)
        (folder / path).parent.mkdir(parents=True, exist_ok=True)
        image.save(folder / path, bits=4, transparency=0)
    restored, colors = _read_sheets(folder)
    if colors != palette or not np.array_equal(restored, frames):
        raise ValueError('Character sheets failed to round-trip')


def _contact_mask(source):
    keep = np.zeros((ACTOR, 64, 64), np.uint8)

    def protect(i, point):
        if (not isinstance(point, list) or len(point) != 2
                or not all(type(v) is int and 0 <= v < 64 for v in point)):
            raise ValueError(f'Invalid contact at pose {i}')
        x, y = point
        keep[i, max(0, y-2):y+3, max(0, x-2):x+3] = 1

    def mark(group, count, start, stride, grip):
        if not isinstance(group, list) or len(group) != 4:
            raise ValueError(f'Expected four sets of contacts at pose {start}')
        for kit, keys in enumerate(group):
            if not isinstance(keys, list) or len(keys) != count:
                raise ValueError(f'Incomplete contacts for kit {kit+1} at pose {start}')
            for i, key in enumerate(keys, start + kit * stride):
                if not isinstance(key, dict) or set(key) != {'eye', 'muzzle', 'emitter', grip}:
                    raise ValueError(f'Invalid contacts at pose {i}')
                for point in key.values():
                    protect(i, point)

    aim = json.loads((source / 'contacts.json').read_text())
    scenes = json.loads((source / 'environment.json').read_text())
    if not isinstance(scenes, dict) or set(scenes) != {'shelter', 'traverse'}:
        raise ValueError('Expected shelter and traverse contacts')
    mark(aim, 108, AIM, KIT, 'Grip')
    mark(scenes['shelter'], SHELTER, 4 * KIT, SCENES, 'grip')
    mark(scenes['traverse'], TRAVERSE, 4 * KIT + SHELTER, SCENES, 'grip')
    for kit in range(4):
        # Supporting palm through the first three vault poses.
        start = 4 * KIT + kit * SCENES + SHELTER
        for i, palm in enumerate(([15, 41], [19, 49], [17, 53]), start):
            protect(i, palm)
    return np.tile(keep, (2, 1, 1))


def _waist(upper, lower):
    """Pick one join and planted leg pair for the entire hand sequence."""
    best = None
    for cut in range(32, 39):
        band = slice(cut-1, cut+2)
        top = upper[:, band]
        for i, bottom in enumerate(lower):
            seam = bottom[band]
            # Penalize broken silhouettes, then avoid cutting through the
            # sleeve, magazine or gun and leaving bright fragments below.
            error = 3 * ((top > 0) != (seam > 0)).sum() + (top != seam).sum()
            error += 5 * ((seam >= 5) & (seam != top)).sum()
            score = error / len(upper) + (bottom[cut:] > 4).sum() * 3 + (cut - 32) * 1.4
            if best is None or score < best[0]:
                best = score, cut, i
    return best[1:]


def _compose_walk(body):
    gait = body[:WALK].reshape(WALK_ROWS, BEATS, 64, 64)
    for row, step in enumerate(gait):
        # Eight flat views have four steps and a rest. Each incline has
        # four views with four steps. Borrow hands from the same facing.
        view = row // 5 if row < 40 else (0, 1, 4, 5)[(row-40) // 4 % 4]
        rest = 5 * view + 4
        if row == rest:
            continue
        for beats in (slice(1, 10), slice(10, 13)):
            upper = gait[rest, beats]
            lower = step[beats]
            cut, index = _waist(upper, lower)
            lower[:, :cut] = upper[:, :cut]
            lower[:, cut:] = lower[index, cut:].copy()


def _compose_cover(cover):
    for height in range(2):
        # The selector reflects the forward blind and lean keys.
        views = cover[87*height:87*height+63].reshape(3, 21, 64, 64)
        views[1:, 15:] = views[0, 15:]
        start = 174 + 36 * height
        motion = cover[start:start+36].reshape(4, 9, 64, 64)
        cut = 48 if height else 40
        # Repeat one sliding reload over the four planted steps.
        motion[:, :, :cut] = motion[:1, :, :cut].copy()
        motion[:, :, cut:] = motion[:, 4:5, cut:].copy()


def _align_steps(bodies):
    # Compare only like views, grades and steps. Choose an actual drawing
    # with the smallest total difference over both costumes and all kits.
    for i in [*range(0, WALK, BEATS), *range(WALK, AIM)]:
        indices = [i, i+5, i+11] if i < WALK else [i]
        candidates = bodies[:, :, indices, 40:].reshape(-1, 24, 64)
        for cut in (48, 40):
            blocks = candidates[:, cut-40:]
            solid = blocks != 0
            cost = (solid[:, None] != solid[None, :]).sum((2, 3)) * 3
            cost += (blocks[:, None] != blocks[None, :]).sum((2, 3))
            ref = blocks[np.argmin(cost.sum(1))]
            for j in range(i, i + (BEATS if i < WALK else 1)):
                legs = bodies[:, :, j, cut:]
                alpha = (legs != 0) != (ref != 0)
                delta = legs != ref
                # Limit silhouette changes at the seam and preserve warm detail.
                ok = alpha.sum((2, 3)) <= 20
                ok &= alpha[:, :, :2].sum((2, 3)) <= 2
                ok &= delta.sum((2, 3)) <= 56
                warm = ((legs >= 6) & (legs <= 12)) | ((ref >= 6) & (ref <= 12))
                ok &= ~(delta & warm).any((2, 3))
                legs[ok] = ref


def _tiles(array):
    # Exchange tile column and pixel row. This is its own inverse.
    return array.reshape(-1, 8, 8, 8, 8).transpose(0, 1, 3, 2, 4).reshape(-1, 64, 64)


def _reduce(exe, name, original, keep):
    with tempfile.TemporaryFile(dir=exe.parent) as data:
        _tiles(original).tofile(data)
        np.packbits(_tiles(keep), axis=2, bitorder='little').tofile(data)
        data.seek(0)
        raw = subprocess.check_output([exe, name], stdin=data)
    result = _tiles(np.frombuffer(raw, np.uint8))
    if result.shape != original.shape:
        raise ValueError(f'Incomplete {name} reduction')
    changed = result != original
    if (np.any(changed & ((original == 0) | (result == 0) | (original > 4) | (result > 4) | (keep != 0)))
            or np.any(np.abs(result[changed].astype('i2') - original[changed]) > 1)):
        raise ValueError(f'{name} changed protected pixels or skipped a shade')
    return result


def _check_unique(frames):
    offset = 0
    for path, _, slots in _layouts():
        block = frames[offset:offset+len(slots)]
        if len(set(map(bytes, block))) != len(slots):
            raise ValueError(f'Duplicate pose in {path}')
        offset += len(slots)


def compile_art(source: Path, dest: Path):
    """Build both costumes together. Do not reuse intermediates across runs."""
    if source.resolve() == dest.resolve():
        raise ValueError('Keep generated sheets separate from their masters')
    keep = _contact_mask(source)
    frames, palette = _read_sheets(source)
    _check_unique(frames)
    dest.mkdir(parents=True, exist_ok=True)
    with tempfile.TemporaryDirectory(dir=dest) as temp:
        work = Path(temp)
        exe = work / 'reduce'
        subprocess.run(['g++', '-std=c++17', '-Wall', '-Wextra', '-O3',
                        Path(__file__).with_name('character_reduce.cpp'), '-o', exe], check=True)
        frames = _reduce(exe, 'stride', frames, keep)
        _check_unique(frames)
        bodies = frames.reshape(2, ACTOR, 64, 64)[:, :4*KIT].reshape(2, 4, KIT, 64, 64)
        for actor in range(2):
            for kit in range(4):
                _compose_walk(bodies[actor, kit])
                scene = actor * ACTOR + 4 * KIT + kit * SCENES
                _compose_cover(frames[scene:scene+SHELTER])
                # Keep all Stride aim, recoil, close reload and vault contacts.
                base = actor * ACTOR + kit * KIT
                keep[base+AIM:base+KIT] = 1
                keep[scene+SHELTER:scene+SHELTER+4] = 1
        _align_steps(bodies)
        compact = _reduce(exe, 'compact', frames, keep)
        _save_sheets(work, compact, palette)
        for name in ('contacts.json', 'environment.json'):
            shutil.copyfile(source / name, work / name)
        (dest / 'kane').mkdir(exist_ok=True)
        for path, _, _ in _layouts():
            (work / path).replace(dest / path)
        for name in ('contacts.json', 'environment.json'):
            (work / name).replace(dest / name)


if __name__ == '__main__':
    compile_art(SOURCE, DEST)
