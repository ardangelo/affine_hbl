import binascii
import json
import struct
import unittest
import zlib
from pathlib import Path

from tools.compile_map import compile_map, emit_header
from tools.generate_demo_assets import (
    allocate_grouped_assets, build_residual_effect, channel_errors,
    darken_color, load_source_tiles, material_cells, shade_color,
)

ROOT = Path(__file__).resolve().parents[1]


def decode_indexed_png(path):
    data = path.read_bytes(); assert data[:8] == b"\x89PNG\r\n\x1a\n"
    offset = 8; width = height = None; compressed = bytearray(); palette = None; alpha = None
    while offset < len(data):
        length = struct.unpack(">I", data[offset:offset + 4])[0]
        kind = data[offset + 4:offset + 8]; payload = data[offset + 8:offset + 8 + length]
        assert binascii.crc32(kind + payload) & 0xffffffff == struct.unpack(">I", data[offset + 8 + length:offset + 12 + length])[0]
        offset += 12 + length
        if kind == b"IHDR": width, height, depth, color, _, _, _ = struct.unpack(">IIBBBBB", payload); assert depth == 8 and color == 3
        elif kind == b"PLTE": palette = payload
        elif kind == b"tRNS": alpha = payload
        elif kind == b"IDAT": compressed.extend(payload)
        elif kind == b"IEND": break
    raw = zlib.decompress(compressed); rows = []
    stride = width
    for y in range(height):
        start = y * (stride + 1); assert raw[start] == 0; rows.append(raw[start + 1:start + 1 + stride])
    return width, height, b"".join(rows), palette, alpha


class AssetTests(unittest.TestCase):
    def test_indexed_png_and_transparent_tile(self):
        width, height, pixels, palette, alpha = decode_indexed_png(ROOT / "maps/demo.png")
        self.assertEqual((width, height), (128, 8))
        self.assertEqual({pixels[y * width + x] for y in range(8) for x in range(8)}, {0})
        self.assertEqual(palette[:3], b"\0\0\0")
        self.assertEqual(alpha[0], 0)

    def test_viewer_atlas_contains_authored_materials(self):
        width, height, pixels, _, alpha = decode_indexed_png(
            ROOT / "maps/demo-atlas.png")
        self.assertEqual((width, height), (1024, 1024))
        pixel = lambda x, y: pixels[y * width + x]
        for x, y in ((4, 4), (68, 4), (132, 68), (260, 68)):
            self.assertNotEqual(pixel(x, y), 0)
        self.assertEqual(pixel(148, 4), 0)
        self.assertEqual(pixel(292, 68), 0)
        self.assertEqual(alpha[0], 0)
        assets = json.loads((ROOT / "maps/demo-assets.json").read_text())
        properties = {
            item["name"]: item["value"]
            for item in assets["properties"]
        }
        self.assertEqual(properties["viewer_atlas"], "demo-atlas.png")

    def test_doorway_assets_and_stacks(self):
        door = compile_map(ROOT / "maps/doorway.json")
        self.assertEqual(door["layer_stacks"], [0, 1, 1, 0, 0, 1, 1, 0])
        self.assertEqual(len(door["sectors"]), 4)
        self.assertEqual(len(door["probes"]), 6)
        self.assertEqual({p["connection_side"] for p in door["probes"]}, {0, 1})
        portals = [line for line in door["linedefs"] if line["back_sector"] != 0xffff]
        self.assertEqual([line["id"] for line in portals],
                         ["door-a-b", "door-b-c", "door-c-d"])
        for line in portals:
            sides = door["sidedefs"][
                line["sidedef_offset"]:line["sidedef_offset"] + line["sidedef_count"]
            ]
            self.assertEqual({side["side"] for side in sides}, {0, 1})
            front = door["sectors"][line["front_sector"]]
            back = door["sectors"][line["back_sector"]]
            self.assertEqual(sides[0]["layer"],
                             door["layer_stacks"][front["stack_offset"]])
            self.assertEqual(sides[1]["layer"],
                             door["layer_stacks"][back["stack_offset"]])
        slopes = [
            line for line in door["linedefs"]
            if "slope" in line["id"]
        ]
        self.assertGreaterEqual(len(slopes), 4)
        steps = [line for line in door["linedefs"] if line["id"].startswith("b-step-")]
        self.assertEqual(len(steps), 7)
        material_sizes = {
            material["id"]: (material["u1"] - material["u0"],
                             material["v1"] - material["v0"])
            for material in door["materials"]
        }
        self.assertEqual(material_sizes["doorway"], (64, 64))
        self.assertEqual(material_sizes["doorway-wide"], (128, 64))
        assets = json.loads((ROOT / "maps/demo-assets.json").read_text())
        tilemap = next(layer["data"] for layer in assets["layers"]
                       if layer["name"] == "affine-map")
        opening = {
            tilemap[y * 128 + x]
            for y in range(6) for x in range(18, 22)
        }
        frame = {
            tilemap[y * 128 + x]
            for y in range(8) for x in range(16, 24)
            if not (y < 6 and 18 <= x < 22)
        }
        self.assertEqual(opening, {1})
        self.assertEqual(frame, {2, 3})
        wide_opening = {
            tilemap[y * 128 + x]
            for y in range(8, 14) for x in range(36, 44)
        }
        wide_frame = {
            tilemap[y * 128 + x]
            for y in range(8, 16) for x in range(32, 48)
            if not (y < 14 and 36 <= x < 44)
        }
        self.assertEqual(wide_opening, {1})
        self.assertEqual(wide_frame, {2, 3})
        self.assertEqual(door["analysis"]["sector_transitions"], 3)
        self.assertEqual(door["analysis"]["third_layer_hits"], 0)
        self.assertEqual(door["analysis"]["containment_violations"], 0)
        self.assertEqual(door["schema"], 4)
        self.assertEqual(door["analysis"]["max_depth"], 6)
        self.assertEqual(door["analysis"]["splits"], 0)
        self.assertEqual(len(door["render_surfaces"]), len(door["sidedefs"]))
        self.assertEqual(
            {(surface["x_left_q8"], surface["x_right_q8"],
              surface["texels_per_unit_q8"]) for surface in door["render_surfaces"]},
            {(-2048, 2048, 1024), (-4096, 4096, 1024)},
        )

        self.assertEqual([sector["light_level"] for sector in door["sectors"]],
                         [24, 10, 28, 14])
        self.assertEqual(
            [material["lighting_group"] for material in door["materials"]],
            [1, 0, 1, 1, 0, 1],
        )

    def test_grouped_palette_tiles_and_lighting_tables(self):
        compiled = compile_map(ROOT / "maps/doorway.json")
        assets = json.loads((ROOT / "maps/demo-assets.json").read_text())
        tilemap = next(layer["data"] for layer in assets["layers"]
                       if layer["name"] == "affine-map")
        source_tiles, source_palette = load_source_tiles()
        tiles, palette, output_map, offsets, counts = allocate_grouped_assets(
            source_tiles, source_palette, tilemap, compiled["materials"])
        self.assertEqual(offsets, [1, 5])
        self.assertEqual(counts, [4, 7])
        self.assertEqual(len(palette), 12)
        self.assertLessEqual(len(tiles), 256)
        self.assertEqual(tiles[0], [0] * 64)
        for material in compiled["materials"]:
            group = material["lighting_group"]
            allowed = set(range(offsets[group], offsets[group] + counts[group]))
            for cell in material_cells(material):
                tile = tiles[output_map[cell]]
                self.assertTrue(set(tile) - {0} <= allowed)
        original_patterns = {bytes(tile) for tile in source_tiles}
        variants = {
            (material["lighting_group"],
             bytes(source_tiles[tilemap[cell] - 1]))
            for material in compiled["materials"]
            for cell in material_cells(material)
            if any(source_tiles[tilemap[cell] - 1])
        }
        self.assertEqual(len(tiles), 1 + len(variants))
        self.assertTrue(all(bytes(tile) in original_patterns or tile == [0] * 64
                            for tile in source_tiles))

        base = [0] + [shade_color(
            (index & 31) | ((index & 31) << 5) | ((index & 31) << 10), 31)
            for index in range(1, 12)]
        residual = build_residual_effect(base, offsets, counts)
        self.assertEqual(len(residual), 2 * 32 * 32)
        for color in base:
            self.assertEqual(shade_color(color, 0), 0)
            self.assertEqual(shade_color(color, 31), color)
        for group, (offset, count) in enumerate(zip(offsets, counts)):
            for bright in range(32):
                for dark in range(bright + 1):
                    coefficient = residual[group * 1024 + bright * 32 + dark]
                    for color in base[offset:offset + count]:
                        errors = channel_errors(
                            darken_color(shade_color(color, bright), coefficient),
                            shade_color(color, dark))
                        self.assertLessEqual(max(errors), 1)

    def test_shared_source_tile_gets_group_variants(self):
        source_tiles = [[1] * 64]
        source_palette = [(0, 0, 0), (248, 0, 0)]
        tilemap = [1] * (128 * 128)
        materials = [
            {"u0": 0, "v0": 0, "u1": 8, "v1": 8, "lighting_group": 0},
            {"u0": 8, "v0": 0, "u1": 16, "v1": 8, "lighting_group": 1},
        ]
        tiles, palette, output_map, offsets, counts = allocate_grouped_assets(
            source_tiles, source_palette, tilemap, materials)
        self.assertEqual((offsets, counts), ([1, 2], [1, 1]))
        self.assertEqual(len(palette), 3)
        self.assertEqual(len(tiles), 3)
        self.assertNotEqual(output_map[0], output_map[1])
    def test_checked_in_generation_is_deterministic(self):
        compiled = compile_map(ROOT / "maps/doorway.json")
        expected_json = json.loads((ROOT / "game/generated/doorway.json").read_text())
        self.assertEqual(compiled, expected_json)
        expected_header = (ROOT / "game/generated/doorway_map.gen.hpp").read_text()
        self.assertEqual(emit_header(compiled, "doorway"), expected_header)


if __name__ == "__main__":
    unittest.main()
