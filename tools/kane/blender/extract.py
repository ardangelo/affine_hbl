"""Rebuild the packed L01 Kane reference from a local PC install, read only."""
import ctypes.util
import json
import os
from pathlib import Path
import struct
import subprocess
from tempfile import TemporaryDirectory
from zipfile import ZipFile
import zlib

import numpy as np
from PIL import Image

HERE = Path(__file__).resolve().parent
OUTPUT = HERE.parents[2] / 'build/kane'
STEAM = Path.home() / '.var/app/com.valvesoftware.Steam/.local/share/Steam/steamapps/common'
INSTALL = Path(os.environ.get('KL2_ROOT', STEAM / 'Kane & Lynch 2 - Dog Days')).expanduser()
LEVEL = 'Scenes/Locations/L01/L01_Main'
# The L01 hero and co-op instances share this group. Select the highest
# detail character pass (0x101), plus the separate strap pass (0x201).
GROUP = 1521
PARTS = {
    1327: 'Head', 1351: 'Eye surface', 1358: 'Eyelashes', 1371: 'Trousers and shirt',
    1391: 'Hands and shoes', 1411: 'Beard', 1435: 'Hair', 1463: 'Jacket', 1489: 'Shoulder strap',
}


def word(data, offset):
    return struct.unpack_from('<I', data, offset)[0]


def string(data, offset):
    return data[offset:data.index(b'\0', offset)].decode('ascii')


def meshes(prm):
    index = np.frombuffer(prm, '<u4', word(prm, 4)*4, word(prm, 0)).reshape(-1, 4)

    def record(i):
        return int(index[i, 0])

    count, table = struct.unpack_from('<II', prm, record(GROUP)+20)
    selected = {}
    arrays = {}
    for part in struct.unpack_from(f'<{count}I', prm, record(table)):
        flag = word(prm, record(part)+12) >> 16
        material = word(prm, record(part)+16) >> 16
        if flag != (0x201 if material == 32 else 0x101):
            continue
        if part not in PARTS or part in selected:
            raise ValueError(f'Unexpected L01 mesh {part}')
        selected[part] = material
        link = record(word(prm, record(part)+40))
        descriptor = record(word(prm, link))
        size, vertex_id = struct.unpack_from('<II', prm, descriptor)
        faces = record(word(prm, descriptor+24))
        if not 0 <= int(index[vertex_id, 1])-52*size < 16:
            raise ValueError(f'Invalid vertex stride for {part}')
        data = np.frombuffer(prm, '<f4', size*13, record(vertex_id)).reshape(-1, 13)
        triangles = np.frombuffer(prm, '<u2', word(prm, faces) >> 16, faces+4).reshape(-1, 3)
        # Y-up centimetres to Z-up metres. UV0 has a top-left origin.
        points = data[:, [0, 2, 1]] * .01
        uv = data[:, 9:11].copy()
        uv[:, 1] = 1 - uv[:, 1]
        normals = data[:, 7:8].copy().view('u1')[:, [2, 0, 1]] / 127.5 - 1
        normals /= np.linalg.norm(normals, axis=1, keepdims=True)
        if triangles.max() >= size or not all(np.isfinite(a).all() for a in (points, normals, uv)):
            raise ValueError(f'Invalid geometry for {part}')
        arrays[f'p{part}'] = points
        arrays[f'n{part}'] = normals.astype('f')
        arrays[f'u{part}'] = uv
        arrays[f'i{part}'] = triangles
    if selected.keys() != PARTS.keys():
        raise ValueError('Incomplete Kane mesh set')
    return arrays, selected


def material(mat, mid):
    record = word(mat, word(mat, 4)+4*mid)
    shader = word(mat, word(mat, record+28)+4)
    start = word(mat, shader+16)
    maps = {}
    bump = .9
    for offset in range(start, start+1024, 12):
        if not word(mat, offset):
            break
        entry = word(mat, offset+4)
        if mat[entry+24:entry+28] not in (b'DIXT', b'ULAV'):
            continue
        key = string(mat, word(mat, entry+4))
        value = word(mat, entry+28)
        if key == 'v4BumpScale':
            bump = round(struct.unpack_from('<f', mat, value)[0], 4)
        if key in ('mapDiffuse', 'mapNormal', 'mapSpecularMask') and value:
            if mat[offset:offset+4] != b'TXET' or not 157 <= value <= 181:
                raise ValueError(f'Unexpected {key} in material {mid}')
            maps[key] = value
    return dict(name=string(mat, word(mat, shader+4)), bump=bump, maps=maps)


def texture(tex, tid):
    offset = word(tex, word(tex, 0)+4*tid)
    height, width = struct.unpack_from('<HH', tex, offset+16)
    codec = tex[offset+4:offset+8][::-1]
    name = string(tex, offset+36)
    start = offset+37+len(name)
    pixels = tex[start+4:start+4+word(tex, start)]
    if codec == b'I8  ':
        return name, Image.frombytes('L', (width, height), pixels).convert('RGB')
    bcn = {b'DXT1': 1, b'DXT3': 2, b'DXT5': 3}[codec]
    image = Image.frombytes('RGBA', (width, height), pixels, 'bcn', (bcn,))
    if word(tex, offset+24) & 64:
        # DXT5nm stores tangent X in alpha and Y in green. Flip Y with UV0.
        x, y = (np.asarray(image.getchannel(c), np.float32)/127.5-1 for c in 'AG')
        z = np.sqrt(np.maximum(1-x*x-y*y, 0))
        image = Image.fromarray(np.uint8(np.clip(np.stack([x, -y, z], axis=-1)*127.5+127.5, 0, 255)))
    elif tid not in (162, 168, 171):
        image = image.convert('RGB')
    return name, image


def extract(work):
    with ZipFile(INSTALL / f'{LEVEL}.zip') as archive:
        graph = zlib.decompress(archive.read(f'{LEVEL}.gms')[9:], -15)
        labels = archive.read(f'{LEVEL}.buf')
        node = 0xa510  # L01_Main PC, GMS node 681
        if (word(graph, node+48) != 681 or word(graph, node+12) != GROUP
                or string(labels, word(graph, node)) != 'Kane_L01__'):
            raise ValueError('Expected Kane at GMS 681 in the L01 PC archive')
        arrays, parts = meshes(archive.read(f'{LEVEL}.prm'))
        mat = archive.read(f'{LEVEL}.MAT')
        materials = {mid: material(mat, mid) for mid in parts.values()}
        with archive.open(f'{LEVEL}.TEX') as stream:
            # L01 textures are sequential. Stop after the shoulder strap.
            header = stream.read(1024)
            end = word(header, word(header, 0)+4*182)
            tex = header + stream.read(end-len(header))
    textures = {}
    for tid in sorted({tid for m in materials.values() for tid in m['maps'].values()}):
        textures[tid], image = texture(tex, tid)
        image.save(work / f'{tid}.png', compress_level=3)
    np.savez(work / 'mesh.npz', **arrays)
    items = [(part, PARTS[part], mid) for part, mid in parts.items()]
    (work / 'source.json').write_text(json.dumps([items, materials, textures]))


def blender_env():
    env = dict(os.environ, ALSOFT_DRIVERS='null')
    # Same distro mismatch as the Passenger bake. Keep Blender's own LUTs.
    config = Path('/usr/share/blender/5.2/datafiles/colormanagement/config.ocio')
    if ('OCIO' not in env and config.exists() and
            ctypes.util.find_library('OpenColorIO') == 'libOpenColorIO.so.2.4'):
        source = config.read_text().replace('ocio_profile_version: 2.5', 'ocio_profile_version: 2.4')
        paths = ':'.join(str(config.parent / sub) for sub in ('icc', 'luts', 'filmic'))
        source = source.replace('icc:luts:filmic', paths)
        local = OUTPUT / 'native.ocio'
        local.write_text(''.join(line for line in source.splitlines(True)
                                 if not line.strip().startswith(('interop_id:', 'interchange:', 'icc_profile_name:'))))
        env['OCIO'] = str(local)
    return env


if __name__ == '__main__':
    OUTPUT.mkdir(parents=True, exist_ok=True)
    with TemporaryDirectory(dir=OUTPUT) as scratch:
        extract(Path(scratch))
        subprocess.run([os.getenv('BLENDER', 'blender'), '-b', '--factory-startup',
                        '--python-exit-code', '1', '-P', HERE / 'scene.py'],
                       cwd=scratch, env=blender_env(), check=True)
