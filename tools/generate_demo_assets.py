#!/usr/bin/env python3
"""Generate grouped indexed demo tiles, affine tilemap, and lighting tables."""
from __future__ import annotations

import json
from pathlib import Path
from collections import defaultdict

from PIL import Image

try:
    from .compile_map import LIGHTING_GROUPS, compile_assets, compile_map
    from .portal_views import bake_portal_views, build_room_planes
except ImportError:
    from compile_map import LIGHTING_GROUPS, compile_assets, compile_map
    from portal_views import bake_portal_views, build_room_planes

ROOT = Path(__file__).resolve().parents[1]
ASSET_MAP = ROOT / "maps/demo-assets.json"
SOURCE_TEXTURE = ROOT / "gfx/bc1floor.png"
PNG = ROOT / "maps/demo.png"
VIEWER_ATLAS = ROOT / "maps/demo-atlas.png"
HEADER = ROOT / "game/generated/demo_assets.gen.hpp"
MAP_WIDTH = MAP_HEIGHT = 128
TILE_SIZE = 8
MAX_PALETTE_ENTRIES = 256
MAX_TILES = 256
MAX_OBJ_BYTES = 32 * 1024


def load_source_tiles() -> tuple[list[list[int]], list[tuple[int, int, int]]]:
    source = Image.open(SOURCE_TEXTURE)
    if source.mode != "P" or source.size != (1024, 1024):
        raise ValueError("master texture must be a 1024×1024 indexed PNG")
    source_palette = source.getpalette()
    if source_palette is None:
        raise ValueError("master texture has no palette")

    wall = [(160, 128), (168, 128)]
    lava = [(16, 16), (24, 16)]
    coordinates = [wall[index & 1] for index in range(7)]
    coordinates += [lava[index & 1] for index in range(8)]
    tiles = [[0] * 64]
    tiles += [
        list(source.crop((x, y, x + TILE_SIZE, y + TILE_SIZE)).get_flattened_data())
        for x, y in coordinates
    ]
    palette = [
        tuple(source_palette[index * 3:index * 3 + 3])
        for index in range(256)
    ]
    return tiles, palette


def update_asset_map() -> list[int]:
    doc = json.loads(ASSET_MAP.read_text())
    tile_layer = next(layer for layer in doc["layers"] if layer["name"] == "affine-map")
    data = [1] * (MAP_WIDTH * MAP_HEIGHT)
    for tile_y in range(8):
        for tile_x in range(8):
            data[tile_y * MAP_WIDTH + tile_x] = 2 + ((tile_x + tile_y) & 1)
        for tile_x in range(8, 16):
            data[tile_y * MAP_WIDTH + tile_x] = 9 + ((tile_x + tile_y) & 1)
        for tile_x in range(16, 24):
            inside_opening = 18 <= tile_x <= 21 and tile_y <= 5
            if not inside_opening:
                data[tile_y * MAP_WIDTH + tile_x] = 2 + ((tile_x + tile_y) & 1)
    for tile_y in range(8, 16):
        for tile_x in range(16):
            data[tile_y * MAP_WIDTH + tile_x] = 2 + ((tile_x + tile_y) & 1)
        for tile_x in range(16, 32):
            data[tile_y * MAP_WIDTH + tile_x] = 9 + ((tile_x + tile_y) & 1)
        for tile_x in range(32, 48):
            inside_opening = 36 <= tile_x <= 43 and tile_y <= 13
            if not inside_opening:
                data[tile_y * MAP_WIDTH + tile_x] = 2 + ((tile_x + tile_y) & 1)
    tile_layer["data"] = data
    ASSET_MAP.write_text(json.dumps(doc, indent=2) + "\n")
    return data


def material_cells(material: dict[str, object]):
    left = int(material["u0"]) // TILE_SIZE
    top = int(material["v0"]) // TILE_SIZE
    right = int(material["u1"]) // TILE_SIZE
    bottom = int(material["v1"]) // TILE_SIZE
    for tile_y in range(top, bottom):
        for tile_x in range(left, right):
            yield tile_y * MAP_WIDTH + tile_x


def allocate_grouped_assets(
    source_tiles: list[list[int]], source_palette: list[tuple[int, int, int]],
    tilemap: list[int], materials: list[dict[str, object]],
) -> tuple[list[list[int]], list[tuple[int, int, int]], list[int], list[int], list[int]]:
    if len(tilemap) != MAP_WIDTH * MAP_HEIGHT:
        raise ValueError("affine tilemap must be 128×128")

    cell_groups: dict[int, int] = {}
    group_source_indices = [set() for _ in range(len(LIGHTING_GROUPS))]
    for material in materials:
        group = int(material["lighting_group"])
        for cell in material_cells(material):
            previous = cell_groups.setdefault(cell, group)
            if previous != group:
                raise ValueError("material rectangles with different lighting overlap")
            gid = tilemap[cell]
            if gid < 1 or gid > len(source_tiles):
                raise ValueError(f"tile GID {gid} has no extracted source tile")
            group_source_indices[group].update(pixel for pixel in source_tiles[gid - 1] if pixel)

    palette = [(0, 0, 0)]
    group_offsets: list[int] = []
    group_counts: list[int] = []
    remaps: list[dict[int, int]] = []
    for group in range(len(LIGHTING_GROUPS)):
        group_offsets.append(len(palette))
        indices = sorted(group_source_indices[group])
        group_counts.append(len(indices))
        remaps.append({source: len(palette) + offset for offset, source in enumerate(indices)})
        palette.extend(source_palette[source] for source in indices)
    if len(palette) > MAX_PALETTE_ENTRIES:
        raise ValueError("grouped palette exceeds 255 nontransparent entries")

    tiles = [[0] * 64]
    tile_ids = {bytes(tiles[0]): 0}
    variants: dict[tuple[int, int], int] = {}
    output_tilemap = [0] * len(tilemap)
    for cell, group in cell_groups.items():
        gid = tilemap[cell]
        key = (gid, group)
        tile_id = variants.get(key)
        if tile_id is None:
            remap = remaps[group]
            tile = [0 if pixel == 0 else remap[pixel] for pixel in source_tiles[gid - 1]]
            encoded = bytes(tile)
            tile_id = tile_ids.get(encoded)
            if tile_id is None:
                tile_id = len(tiles)
                tile_ids[encoded] = tile_id
                tiles.append(tile)
            variants[key] = tile_id
        output_tilemap[cell] = tile_id
    if len(tiles) > MAX_TILES:
        raise ValueError("grouped affine tiles exceed 256 entries")
    return tiles, palette, output_tilemap, group_offsets, group_counts


def write_png(tiles: list[list[int]], palette: list[tuple[int, int, int]]) -> None:
    width_tiles = max(16, len(tiles))
    image = Image.new("P", (width_tiles * TILE_SIZE, TILE_SIZE))
    image.putpalette([component for color in palette for component in color] +
                     [0] * ((MAX_PALETTE_ENTRIES - len(palette)) * 3))
    image.putdata([
        tiles[tile_x][y * TILE_SIZE + x] if tile_x < len(tiles) else 0
        for y in range(TILE_SIZE)
        for tile_x in range(width_tiles)
        for x in range(TILE_SIZE)
    ])
    image.info["transparency"] = 0
    image.save(PNG, optimize=False, compress_level=9)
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
    ])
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


def darken_color(color: int, coefficient: int) -> int:
    channels = [(color >> shift) & 31 for shift in (0, 5, 10)]
    shaded = [channel - channel * coefficient // 16 for channel in channels]
    return shaded[0] | (shaded[1] << 5) | (shaded[2] << 10)


def channel_errors(actual: int, expected: int) -> list[int]:
    return [abs(((actual >> shift) & 31) - ((expected >> shift) & 31))
            for shift in (0, 5, 10)]


def build_residual_effect(
    base_colors: list[int], group_offsets: list[int], group_counts: list[int],
) -> list[int]:
    residual: list[int] = []
    worst_error = 0
    for offset, count in zip(group_offsets, group_counts):
        group_colors = base_colors[offset:offset + count]
        for bright in range(32):
            for dark in range(32):
                if bright < dark or bright == dark:
                    residual.append(0)
                    continue
                candidates: list[tuple[int, int, int]] = []
                for coefficient in range(17):
                    errors = [
                        error
                        for color in group_colors
                        for error in channel_errors(
                            darken_color(shade_color(color, bright), coefficient),
                            shade_color(color, dark),
                        )
                    ]
                    candidates.append((max(errors, default=0), sum(errors), coefficient))
                error, _, coefficient = min(candidates)
                worst_error = max(worst_error, error)
                residual.append(coefficient)
    if worst_error > 1:
        raise ValueError(f"lighting residual exceeds one RGB5 step: {worst_error}")
    return residual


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


def write_header(
    tiles: list[list[int]], tilemap: list[int], colors: list[tuple[int, int, int]],
    group_offsets: list[int], group_counts: list[int],
    materials: list[dict[str, object]], obj_tiles: list[int],
    obj_palette: list[int], room_planes,
) -> None:
    map_size, tilemap = compact_affine_map(tilemap)
    tile_bytes = [pixel for tile in tiles for pixel in tile]
    gba_colors = [gba_color(rgb) for rgb in colors]
    palette = gba_colors + [0] * (MAX_PALETTE_ENTRIES - len(colors))
    shade_palette = [
        shade_color(color, level)
        for level in range(32)
        for color in gba_colors[1:]
    ]
    residual = build_residual_effect(gba_colors, group_offsets, group_counts)
    material_groups = [int(material["lighting_group"]) for material in materials]
    lines = [
        "#pragma once", "#include <cstdint>", "#include \"game/BSP.hpp\"",
        "namespace generated::assets {",
        f"inline constexpr unsigned affineMapSize = {map_size};",
        f"inline constexpr uint8_t paletteColorCount = {len(colors) - 1};",
        f"inline constexpr uint8_t lightingGroupCount = {len(LIGHTING_GROUPS)};",
        f"inline constexpr uint8_t lightingGroupHorizontal = {LIGHTING_GROUPS['horizontal']};",
        f"inline constexpr uint8_t lightingGroupAmbient = {LIGHTING_GROUPS['ambient']};",
        "static_assert(lightingGroupCount == bsp::LightingGroupCount);",
        "static_assert(lightingGroupHorizontal == uint8_t(bsp::LightingGroup::Horizontal));",
        "static_assert(lightingGroupAmbient == uint8_t(bsp::LightingGroup::Ambient));",
    ]
    lines += emit_array("lightingGroupOffsets", "uint8_t", group_offsets)
    lines += emit_array("lightingGroupCounts", "uint8_t", group_counts)
    lines += emit_array("materialLightingGroups", "uint8_t", material_groups)
    lines += emit_array("tiles", "uint8_t", tile_bytes)
    lines += emit_array("tilemap", "uint8_t", tilemap)
    lines += emit_array("palette", "uint16_t", palette)
    lines += emit_array("shadePalette", "uint16_t", shade_palette)
    lines += emit_array("residualEffect", "uint8_t", residual)
    if room_planes:
        # Resolve these BG references with the shared lighting function.
        colors, params = room_planes
    else:
        colors = [0] * 19
        params = dict(surface=0xffff, tile=0, light=0, nearTop=0, nearBottom=0,
                      farTop=0, farBottom=0, exitSurface=0xffff, exitOpening=0,
                      terminalTop=0, terminalBottom=0, terminalRows=0,
                      jambTile=0, jambPalette=0)
    lines.append("namespace roomPlanes {")
    lines += emit_array("paletteSources", "uint8_t", colors)
    for key, value in params.items():
        lines.append(f"inline constexpr uint16_t {key} = {value};")
    lines.append("}")
    lines += emit_array("objTiles", "uint16_t", obj_tiles)
    # Reserve bank zero for a neutral ramp, with transparent index zero.
    shades = (1, 1, 2, 2, 3, 4, 5, 6, 7, 8, 10, 12, 14, 16, 19)
    obj_palette[1:16] = [i | i << 5 | i << 10 for i in shades]
    # Host mirrors reference the canonical arrays. The GBA only references
    # these streams, so the linker discards the original pixels there.
    for name, data in (("packedBG", halfwords(tile_bytes)),
                       ("packedMap", halfwords(tilemap)),
                       ("packedObj", obj_tiles)):
        lines += emit_array(name, "uint16_t", pack_vram(data))
    lines += emit_array("objPalette", "uint16_t", obj_palette)
    lines.append("static_assert(sizeof(objTiles) <= 32 * 1024);")
    lines.append("static_assert(sizeof(objPalette) == 256 * sizeof(uint16_t));")
    lines.append("}")
    HEADER.write_text("\n".join(lines) + "\n")


def main() -> None:
    update_asset_map()
    asset_data, _ = compile_assets(ASSET_MAP)
    tilemap = asset_data["tilemap"]
    materials = asset_data["materials"]
    source_tiles, source_palette = load_source_tiles()
    write_viewer_atlas(tilemap, source_tiles, source_palette)
    tiles, palette, remapped_tilemap, offsets, counts = allocate_grouped_assets(
        source_tiles, source_palette, tilemap, materials,
    )
    obj_tiles, obj_palette = load_obj_assets(asset_data)
    write_png(tiles, palette)
    # Keep the authored tileset unchanged. Only the hardware atlas contains
    # precomposed distant views, which are also sampled by SDL and Wasm.
    world = compile_map(ROOT / "maps/doorway.json", ASSET_MAP)
    bake_portal_views(world, tiles, remapped_tilemap)
    planes = build_room_planes(world, tiles, remapped_tilemap, palette, obj_tiles)
    write_header(tiles, remapped_tilemap, palette, offsets, counts, materials,
                 obj_tiles, obj_palette, planes)


if __name__ == "__main__":
    main()
