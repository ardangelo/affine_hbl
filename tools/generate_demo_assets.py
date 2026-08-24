#!/usr/bin/env python3
"""Generate the indexed demo tiles, affine tilemap, and C++ asset header."""
from __future__ import annotations

import json
from pathlib import Path

from PIL import Image

ROOT = Path(__file__).resolve().parents[1]
ASSET_MAP = ROOT / "maps/demo-assets.json"
SOURCE_TEXTURE = ROOT / "gfx/bc1floor.png"
PNG = ROOT / "maps/demo.png"
HEADER = ROOT / "game/generated/demo_assets.gen.hpp"


def load_tiles() -> tuple[list[list[int]], list[tuple[int, int, int]]]:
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
    source_tiles = [
        list(source.crop((x, y, x + 8, y + 8)).get_flattened_data())
        for x, y in coordinates
    ]
    used_indices = sorted({pixel for tile in source_tiles for pixel in tile})
    remap = {source_index: output_index + 1 for output_index, source_index in enumerate(used_indices)}
    tiles = [[0] * 64]
    tiles += [[remap[pixel] for pixel in tile] for tile in source_tiles]
    palette = [(0, 0, 0)]
    palette += [
        tuple(source_palette[source_index * 3:source_index * 3 + 3])
        for source_index in used_indices
    ]
    return tiles, palette


def write_png(tiles: list[list[int]], palette: list[tuple[int, int, int]]) -> None:
    image = Image.new("P", (128, 8))
    image.putpalette([component for color in palette for component in color] +
                     [0] * ((256 - len(palette)) * 3))
    image.putdata([
        tiles[tile_x][y * 8 + x]
        for y in range(8)
        for tile_x in range(16)
        for x in range(8)
    ])
    image.info["transparency"] = 0
    image.save(PNG, optimize=False, compress_level=9)


def update_asset_map() -> list[int]:
    doc = json.loads(ASSET_MAP.read_text())
    tile_layer = next(layer for layer in doc["layers"] if layer["name"] == "affine-map")
    data = [1] * (128 * 128)
    for tile_y in range(8):
        for tile_x in range(8):
            data[tile_y * 128 + tile_x] = 2 + ((tile_x + tile_y) & 1)
        for tile_x in range(8, 16):
            data[tile_y * 128 + tile_x] = 9 + ((tile_x + tile_y) & 1)
        for tile_x in range(16, 24):
            inside_opening = 18 <= tile_x <= 21 and tile_y <= 5
            if not inside_opening:
                data[tile_y * 128 + tile_x] = 2 + ((tile_x + tile_y) & 1)
    tile_layer["data"] = data
    materials = next(layer for layer in doc["layers"] if layer["name"] == "materials")["objects"]
    for material in materials:
        if material["name"] == "doorway":
            material["width"] = 64
            material["height"] = 64
    ASSET_MAP.write_text(json.dumps(doc, indent=2) + "\n")
    return data


def emit_array(name: str, ctype: str, values: list[int]) -> list[str]:
    lines = [f"inline constexpr {ctype} {name}[] = {{"]
    for offset in range(0, len(values), 32):
        lines.append("    " + ", ".join(str(value) for value in values[offset:offset + 32]) + ",")
    lines.append("};")
    return lines


def gba_color(rgb: tuple[int, int, int]) -> int:
    r, g, b = (component >> 3 for component in rgb)
    return r | (g << 5) | (b << 10)
def darken_color(color: int, darkness: int) -> int:
    channels = [(color >> shift) & 31 for shift in (0, 5, 10)]
    shaded = [channel - channel * darkness // 16 for channel in channels]
    return shaded[0] | (shaded[1] << 5) | (shaded[2] << 10)




def write_header(tiles: list[list[int]], tilemap: list[int],
                 colors: list[tuple[int, int, int]]) -> None:
    tile_bytes = [pixel for tile in tiles for pixel in tile]
    gba_colors = [gba_color(rgb) for rgb in colors]
    palette = gba_colors + [0] * (256 - len(colors))
    lighting_palette = [
        darken_color(color, darkness)
        for darkness in range(16)
        for color in gba_colors[1:]
    ]
    lines = ["#pragma once", "#include <cstdint>", "namespace generated::assets {",
             f"inline constexpr uint8_t paletteColorCount = {len(colors) - 1};"]
    lines += emit_array("tiles", "uint8_t", tile_bytes)
    lines += emit_array("tilemap", "uint8_t", [gid - 1 for gid in tilemap])
    lines += emit_array("palette", "uint16_t", palette)
    lines += emit_array("lightingPalette", "uint16_t", lighting_palette)
    lines.append("}")
    HEADER.write_text("\n".join(lines) + "\n")


def main() -> None:
    tiles, palette = load_tiles()
    write_png(tiles, palette)
    tilemap = update_asset_map()
    write_header(tiles, tilemap, palette)


if __name__ == "__main__":
    main()
