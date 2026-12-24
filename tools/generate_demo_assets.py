#!/usr/bin/env python3
"""Compile whole Lava Castle surfaces into banked affine and software textures."""
from __future__ import annotations

import json
from pathlib import Path
from collections import Counter, defaultdict

from PIL import Image

try:
    from .compile_map import compile_level, write_outputs
    from .diagnostics import write_diagnostics
    from .portal_views import allocate_portal_tiles, portal_geometry
except ImportError:
    from compile_map import compile_level, write_outputs
    from diagnostics import write_diagnostics
    from portal_views import allocate_portal_tiles, portal_geometry

ROOT = Path(__file__).resolve().parents[1]
ASSET_MAP = ROOT / "maps/demo-assets.json"
ART = ROOT / "gfx/lava-castle"
PNG = ROOT / "maps/demo.png"
VIEWER_ATLAS = ROOT / "maps/demo-atlas.png"
HEADER = ROOT / "game/generated/demo_assets.gen.hpp"
MAP_WIDTH = MAP_HEIGHT = 128
TILE_SIZE = 8
MAX_TILES = 256
MAX_OBJ_BYTES = 32 * 1024

# The same light curve drives the live renderer and offline OBJ palette fit.
NEAR_BOOST = 9
FAR_SIXTEENTHS = 10
WALL_LEVELS = (6, 9, 12, 15, 18, 23, 29)


def artwork():
    walls, flats = (Image.open(ART / f"{name}.png") for name in ("walls", "flats"))
    for sheet in walls, flats:
        if (sheet.mode != "P" or sheet.size != (256, 256) or sheet.info.get("transparency") != 0
                or sheet.getextrema()[1] > 15 or sheet.getpalette() != walls.getpalette()):
            raise ValueError("castle sheets need a shared 4bpp palette and transparent zero")
    rgb = walls.getpalette()
    palette = [tuple(rgb[i:i+3]) for i in range(0, 48, 3)]
    surfaces = {}
    materials = []
    for i, room in enumerate("abcd"):
        width = 64 if i % 2 == 0 else 128
        for kind, src, x, w in (("gate", walls, 0, width), ("floor", flats, 0, width),
                                ("ceiling", flats, 128, width), ("left", walls, 128, 64),
                                ("right", walls, 192, 64)):
            name = room + "-" + kind
            face = src.crop((x, i * 64, x + w, (i + 1) * 64))
            if kind in ("gate", "floor"):
                face = face.transpose(Image.Transpose.FLIP_TOP_BOTTOM)
            for j, pixel in enumerate(face.tobytes()):
                opening = (kind == "gate" and i < 3 and j // w < 48
                           and w // 4 <= j % w < 3 * w // 4)
                if (pixel == 0) != opening:
                    raise ValueError(f"{name} unexpected transparency at {j % w},{j // w}")
            surfaces[name] = face
            if kind in ("left", "right"):
                continue
            gate = kind == "gate"
            # Each band is a separate 8-bit tile namespace. Leave room
            # beside B for its half-scale portal surround.
            u = (0, 256, 128, 384)[i] if gate else (128 * (i % 2) + (kind == "ceiling") * w)
            v = 0 if gate else 64 * (1 + i // 2)
            materials.append(dict(name=name, x=u, y=v, width=w, height=64, properties=[
                dict(name="lighting", value="ambient" if gate else "horizontal")]))
    return surfaces, materials, palette


def compose(surfaces, materials):
    ids = {bytes(64): 1}
    data = [1] * (MAP_WIDTH * MAP_HEIGHT)
    for mat in materials:
        img = surfaces[mat["name"]]
        for y in range(0, 64, 8):
            for x in range(0, img.width, 8):
                tile = img.crop((x, y, x + 8, y + 8)).tobytes()
                cell = ((mat["y"] + y) // 8) * MAP_WIDTH + (mat["x"] + x) // 8
                data[cell] = ids.setdefault(tile, len(ids) + 1)
    return list(ids), data


def update_asset_map(materials, data):
    doc = json.loads((ROOT / "maps/actors.json").read_text())
    if any(layer["name"] in ("affine-map", "materials") for layer in doc["layers"]):
        raise ValueError("actors.json must only contain authored layers")
    doc["layers"][:0] = [
        {"type": "tilelayer", "name": "affine-map", "width": MAP_WIDTH,
         "height": MAP_HEIGHT, "data": data},
        {"type": "objectgroup", "name": "materials", "objects": materials},
    ]
    ASSET_MAP.write_text(json.dumps(doc, indent=2) + "\n")


def material_cells(material: dict[str, object]):
    left = int(material["u0"]) // TILE_SIZE
    top = int(material["v0"]) // TILE_SIZE
    right = int(material["u1"]) // TILE_SIZE
    bottom = int(material["v1"]) // TILE_SIZE
    for tile_y in range(top, bottom):
        for tile_x in range(left, right):
            yield tile_y * MAP_WIDTH + tile_x


def allocate_banks(tiles, tilemap, materials):
    banks = [{bytes(64): 0} for _ in range(3)]
    table = [0] * len(tilemap)
    for mat in materials:
        bank = banks[mat["v0"] // 64]
        # Palette banks 5..8 are walls, 9..12 are horizontal surfaces.
        tint = (5 + "abcd".index(mat["id"][0]) + 4 * (mat["lighting"] == "horizontal")) << 4
        for cell in material_cells(mat):
            encoded = bytes(tint | c if c else 0 for c in tiles[tilemap[cell] - 1])
            table[cell] = bank.setdefault(encoded, len(bank))
        if len(bank) > MAX_TILES:
            raise ValueError(f"{mat['id']} overflows its affine character block")
    return [list(bank) for bank in banks], table


def write_png(tiles, palette):
    columns = 32
    rows = (len(tiles) + columns - 1) // columns
    image = Image.new("P", (columns * 8, rows * 8))
    image.putpalette(bytes(c for rgb in palette for c in rgb) + bytes(720))
    for i, tile in enumerate(tiles):
        image.paste(Image.frombytes("P", (8, 8), tile), (i % columns * 8, i // columns * 8))
    image.save(PNG, transparency=0, compress_level=9)
    PNG.with_suffix('.pal').write_bytes(bytes(image.getpalette()))
    path = PNG.with_suffix(".tsj")
    doc = dict(type="tileset", version="1.10", tiledversion="1.11.2", name=PNG.stem,
               tilewidth=TILE_SIZE, tileheight=TILE_SIZE, tilecount=columns * rows,
               columns=columns, image=PNG.name, imagewidth=image.width, imageheight=image.height)
    path.write_text(json.dumps(doc, indent=2) + "\n")


def write_viewer_atlas(
    tilemap: list[int],
    source_tiles: list[list[int]],
    palette: list[tuple[int, int, int]],
) -> None:
    width = MAP_WIDTH * TILE_SIZE
    pixels = [0] * (width * MAP_HEIGHT * TILE_SIZE)
    for cell, gid in enumerate(tilemap):
        tile = source_tiles[gid - 1]
        tile_x = cell % MAP_WIDTH * TILE_SIZE
        tile_y = cell // MAP_WIDTH * TILE_SIZE
        for row in range(TILE_SIZE):
            destination = (tile_y + row) * width + tile_x
            source = row * TILE_SIZE
            pixels[destination:destination + TILE_SIZE] = \
                tile[source:source + TILE_SIZE]
    image = Image.new("P", (width, MAP_HEIGHT * TILE_SIZE))
    image.putpalette([
        component
        for color in palette
        for component in color
    ] + [0] * (768 - len(palette)*3))
    image.putdata(pixels)
    image.info["transparency"] = 0
    image.save(VIEWER_ATLAS, optimize=False, compress_level=9)



def emit_array(name: str, ctype: str, values: list[int]) -> list[str]:
    lines = [f"inline constexpr {ctype} {name}[] = {{"]
    for offset in range(0, len(values), 32):
        lines.append("    " + ", ".join(str(value) for value in values[offset:offset + 32]) + ",")
    lines.append("};")
    return lines


def gba_color(rgb: tuple[int, int, int]) -> int:
    r, g, b = (component >> 3 for component in rgb)
    return r | (g << 5) | (b << 10)


def shade_color(color: int, light_level: int) -> int:
    channels = [(color >> shift) & 31 for shift in (0, 5, 10)]
    shaded = [(channel * light_level + 15) // 31 for channel in channels]
    return shaded[0] | (shaded[1] << 5) | (shaded[2] << 10)


def load_obj_assets(
    asset_data: dict[str, object],
) -> tuple[list[int], list[int]]:
    source = Image.open(Path(asset_data["obj_image_path"]))
    if source.mode != "P":
        raise ValueError("OBJ source must be an indexed PNG")
    if source.info.get("transparency") != 0:
        raise ValueError("OBJ palette index 0 must be transparent")
    pixels = list(source.get_flattened_data())
    if pixels and max(pixels) > 15:
        raise ValueError("OBJ source may use only palette indices 0 through 15")
    source_palette = source.getpalette()
    if source_palette is None:
        raise ValueError("OBJ source has no palette")

    packed: list[int] = []
    for patch in asset_data["sprite_patches"]:
        expected_offset = int(patch["tile_index"]) * 32
        if len(packed) != expected_offset:
            raise ValueError("OBJ patch tile indices are not contiguous")
        left, top = int(patch["x"]), int(patch["y"])
        width, height = int(patch["width"]), int(patch["height"])
        for tile_y in range(0, height, TILE_SIZE):
            for tile_x in range(0, width, TILE_SIZE):
                for row in range(TILE_SIZE):
                    y = top + tile_y + row
                    for column in range(0, TILE_SIZE, 2):
                        x = left + tile_x + column
                        low = source.getpixel((x, y))
                        high = source.getpixel((x + 1, y))
                        packed.append(low | (high << 4))
    if len(packed) > MAX_OBJ_BYTES:
        raise ValueError("OBJ patches exceed 32 KiB")
    if len(packed) & 1:
        raise ValueError("OBJ tile data must contain whole halfwords")
    words = [packed[i] | (packed[i + 1] << 8)
             for i in range(0, len(packed), 2)]

    source_colors = [
        gba_color(tuple(source_palette[index * 3:index * 3 + 3]))
        for index in range(16)
    ]
    obj_palette = [
        0 if index == 0 else shade_color(source_colors[index], (bank * 31 + 7) // 15)
        for bank in range(16)
        for index in range(16)
    ]
    return words, obj_palette


def pack_vram(words: list[int]) -> list[int]:
    """Halfword commands. A repeat, a short backwards copy or a literal span."""
    seen = defaultdict(list)
    stream = []
    literals = []

    def flush():
        if literals:
            stream.append(len(literals))
            stream.extend(literals)
            literals.clear()

    i = 0
    while i < len(words):
        n = 1
        while i + n < len(words) and words[i + n] == words[i] and n < 16383:
            n += 1
        length = 1
        if n >= 3:
            length = n
            flush()
            stream.extend((0x4000 | n, words[i]))
        else:
            key = tuple(words[i:i + 3])
            for j in reversed(seen[key]):
                if i - j > 1024:
                    break
                m = 3
                while m < 34 and i + m < len(words) and words[j + m] == words[i + m]:
                    m += 1
                if m > length:
                    length, distance = m, i - j
                if length == 34:
                    break
            if length > 1:
                flush()
                stream.append(0x8000 | ((length - 3) << 10) | (distance - 1))
            else:
                literals.append(words[i])
                if len(literals) == 16383:
                    flush()
        for j in range(i, min(i + length, len(words) - 2)):
            seen[tuple(words[j:j + 3])].append(j)
        i += length
    flush()
    return stream


def halfwords(data: list[int]) -> list[int]:
    assert len(data) % 2 == 0
    return [a | b << 8 for a, b in zip(data[::2], data[1::2])]


def compact_affine_map(tilemap: list[int]) -> tuple[int, list[int]]:
    """Keep UV coordinates fixed. Crop only transparent outer atlas cells."""
    if len(tilemap) != MAP_WIDTH * MAP_HEIGHT:
        raise ValueError("expected the full authored atlas")
    for i, tile in enumerate(tilemap):
        if tile and (i % MAP_WIDTH >= 64 or i // MAP_WIDTH >= 64):
            return MAP_WIDTH, tilemap
    return 64, [tilemap[y * MAP_WIDTH + x] for y in range(64) for x in range(64)]


def software_textures(surfaces, world, remap):
    # The OBJ rasterizer traverses an elevation vertically. Store columns
    # consecutively, with the right-hand U axis reversed at build time.
    if [r["id"] for r in world["sectors"]] != list("ABCD"):
        raise ValueError("castle texture banks require rooms A through D in order")
    pixels, bounds = [], []
    for i, room in enumerate("abcd"):
        sector = world["sectors"][i]
        start = sector["polygon_offset"]
        verts = [world["vertices"][j] for j in
                 world["sector_polygon_vertices"][start:start+sector["polygon_count"]]]
        z = [v["z"] for v in verts]
        y = [v["y"] for v in verts]
        # Q8 authored coordinates become Q12. Normalize the full
        # extent to one unsigned 32-bit turn for the 64x64 sampler.
        dz, dy = max(z) - min(z), max(y) - min(y)
        bounds += [min(z) * 16, max(y) * 16, (2**28 + dz//2) // dz,
                   (2**28 + dy//2) // dy, dy * 16]
        for side in ("left", "right"):
            face = surfaces[room+"-"+side]
            if side == "right":
                face = face.transpose(Image.Transpose.FLIP_LEFT_RIGHT)
            column_data = face.transpose(Image.Transpose.TRANSPOSE).tobytes()
            if room in ("b", "c"):
                # The high nibble selects the joined palette. Preserve
                # the source index for ordinary strips and the portal.
                base = 16 if room == "c" else 0
                pixels.extend(c | (remap[base + c] << 4) for c in column_data)
            else:
                pixels.extend(column_data)
    return pixels, bounds


def joined_palette(palette, surfaces, world):
    """Quantize both sides of the B/C opening into one 4bpp OBJ bank.

    Weight actual texel frequencies. The B surround should match the
    live gate palette at handoff, C the distant live wall. Keep zero
    exclusively for transparency even when two dark colors merge.
    """
    weights = Counter()
    for i, room in enumerate(("b", "c")):
        for kind in (("gate", "left", "right") if not i else ("left", "right")):
            weights.update((i, c) for c in surfaces[f"{room}-{kind}"].tobytes() if c)

    # SideWalls checks these levels against the runtime light curve.
    b, c = (s["light_level"] for s in world["sectors"][1:3])
    peak = min(31, b + NEAR_BOOST)
    far, spill = ((light * FAR_SIXTEENTHS + 8) // 16 for light in (b, c))

    def target(room, index):
        color = shade_color(palette[index], spill if room else far)
        return tuple((color >> shift) & 31 for shift in (0, 5, 10))

    colors = {key: target(*key) for key in weights}

    def fit(group):
        total = sum(weights[k] for k in group)
        center = tuple((sum(colors[k][j] * weights[k] for k in group) + total // 2) // total
                       for j in range(3))
        error = sum(weights[k] * sum((a - b)**2 for a, b in zip(colors[k], center))
                    for k in group)
        return error, center

    groups = [[k] for k in sorted(weights)]
    while len(groups) > 15:
        errors = [fit(group)[0] for group in groups]
        _, i, j = min((fit(a + b)[0] - errors[i] - errors[j], i, j)
                      for i, a in enumerate(groups) for j, b in enumerate(groups) if i < j)
        groups[i].extend(groups.pop(j))
    bank, remap = [0] * 16, [0] * 32
    for slot, group in enumerate(groups, 1):
        _, (r, g, b) = fit(group)
        bank[slot] = r | (g << 5) | (b << 10)
        for room, index in group:
            remap[16 * room + index] = slot
    return bank, remap, (peak, far, spill)


def append_shadow(obj_tiles):
    # Center the ellipse between samples. A hardware OBJ can stretch
    # each diameter up to twice its native size without cutting it off.
    for width in (16, 32, 64):
        height = width // 2
        for ty in range(0, height, 8):
            for tx in range(0, width, 8):
                for y in range(ty, ty + 8):
                    for x in (tx, tx + 4):
                        obj_tiles.append(sum(1 << (4 * k) for k in range(4)
                            if (2 * (x + k) + 1 - width)**2 +
                               4 * (2 * y + 1 - height)**2 <= width**2))


def write_header(banks, tilemap, colors, obj_tiles, obj_palette, geometry, surfaces, world, layouts):
    map_size, tilemap = compact_affine_map(tilemap)
    if map_size != 64 or len(banks[-1]) + 48 > 192:
        raise ValueError("castle tiles overlap screen blocks 30 and 31")
    tiles = [t for bank in banks[:3] for t in bank + [bytes(64)]*(256-len(bank))] + banks[-1]
    tile_bytes = list(b"".join(tiles))
    palette = [gba_color(rgb) for rgb in colors]
    joined, remap, levels = joined_palette(palette, surfaces, world)
    software, bounds = software_textures(surfaces, world, remap)
    lines = [
        "#pragma once", "#include <cstdint>", "namespace generated::assets {",
        f"inline constexpr unsigned affineMapSize = {map_size};",
        f"inline constexpr unsigned nearBoost = {NEAR_BOOST};",
        f"inline constexpr unsigned farSixteenths = {FAR_SIXTEENTHS};",
        f"inline constexpr unsigned softwareBytes = {len(software)};",
    ]
    lines += emit_array("wallBounds", "int32_t", bounds)
    lines += emit_array("tiles", "uint8_t", tile_bytes)
    lines += emit_array("tilemap", "uint8_t", tilemap)
    lines += emit_array("palette", "uint16_t", palette)
    lines.append("namespace portalGeometry {")
    lines.extend(["struct Layout {", "    int left, right, top, bottom;",
                  "    constexpr int width() const { return right - left; }",
                  "    constexpr int height() const { return bottom - top; }",
                  "    constexpr int tiles() const { return width() * height() / 64; }", "};"])
    for name, bounds in layouts.items():
        lines.append(f"inline constexpr Layout {name}{{{', '.join(map(str, bounds))}}};")
    for key, value in geometry.items():
        lines.append(f"inline constexpr uint16_t {key} = {value};")
    lines.append("}")
    lines.append(f"inline constexpr unsigned shadowTile = {len(obj_tiles) // 16};")
    append_shadow(obj_tiles)
    lines += emit_array("objTiles", "uint16_t", obj_tiles)
    # Walls use the lower eight banks, actors the upper eight.
    actors = obj_palette.copy()
    for i in range(8):
        obj_palette[(8+i)*16:(9+i)*16] = actors[(2*i+1)*16:(2*i+2)*16]
        # Keep the hot coals, visor slit and spectral highlights legible
        # even at the darkest end of the sector falloff.
        for index in (10, 11, 13, 14):
            obj_palette[(8+i)*16+index] = actors[max(11, 2*i+1)*16+index]
    wall_banks = [min(range(1, 8), key=lambda i: abs(WALL_LEVELS[i-1] - level))
                  for level in range(32)]
    lines += emit_array("wallBanks", "uint8_t", wall_banks)
    for i, level in enumerate(WALL_LEVELS, 1):
        obj_palette[i*16:i*16+16] = [shade_color(c, level) if j else 0
                                      for j, c in enumerate(palette)]
    # Reserve bank zero for strips spanning both B and C. Regular
    # distant C uses the same far shade as the software portal.
    obj_palette[:16] = joined
    lines += emit_array("joinedLevels", "uint8_t", levels)
    lines += emit_array("jambIndices", "uint8_t", remap[:16])
    # Store complete character blocks independently. The first and third
    # double as the source for the software aperture and jamb at boot.
    for i in range(4):
        block = tile_bytes[16384*i:16384*(i+1)]
        lines += emit_array(f"packedBG{i}", "uint16_t", pack_vram(halfwords(block)))
    for name, data in (("packedMap", halfwords(tilemap)), ("packedObj", obj_tiles),
                       ("packedSoftware", halfwords(software))):
        lines += emit_array(name, "uint16_t", pack_vram(data))
    lines += emit_array("objPalette", "uint16_t", obj_palette)
    lines.append("static_assert(sizeof(objTiles) <= 32 * 1024);")
    lines.append("static_assert(sizeof(objPalette) == 256 * sizeof(uint16_t));")
    lines.append("}")
    HEADER.write_text("\n".join(lines) + "\n")


def main():
    surfaces, materials, palette = artwork()
    tiles, data = compose(surfaces, materials)
    update_asset_map(materials, data)
    write_viewer_atlas(data, tiles, palette)
    write_png(tiles, palette)
    world, assets = compile_level(ROOT / "maps/doorway.json", ASSET_MAP)
    banks, table = allocate_banks(tiles, data, assets["materials"])
    layouts = {}
    allocate_portal_tiles(world, banks, table, layouts)
    geometry = portal_geometry(world)
    if not geometry:
        raise ValueError("unsupported Doorway portal chain")
    write_header(banks, table, palette, *load_obj_assets(assets), geometry, surfaces, world, layouts)
    out = HEADER.parent
    write_outputs(world, "doorway", out / "doorway.json", out / "doorway_map.gen.hpp",
                  out / "doorway.analysis.json")
    write_diagnostics(ROOT)


if __name__ == "__main__":
    main()
