import binascii
import json
import struct
import unittest
import zlib
from pathlib import Path

from tools.compile_map import compile_map, emit_header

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

    def test_doorway_assets_and_stacks(self):
        door = compile_map(ROOT / "maps/doorway.json")
        self.assertEqual(door["layer_stacks"], [0, 1, 1, 0])
        self.assertEqual({p["connection_side"] for p in door["probes"]}, {0, 1})
        shared = next(line for line in door["linedefs"] if line["id"] == "door-a-b")
        sides = door["sidedefs"][shared["sidedef_offset"]:shared["sidedef_offset"] + shared["sidedef_count"]]
        self.assertEqual({side["layer"] for side in sides}, {0})
        self.assertEqual(door["analysis"]["third_layer_hits"], 0)
        self.assertEqual(door["analysis"]["containment_violations"], 0)
        self.assertEqual(door["schema"], 2)
        self.assertEqual(door["analysis"]["max_depth"], 4)
        self.assertEqual(door["analysis"]["splits"], 0)
        self.assertEqual(len(door["render_surfaces"]), len(door["sidedefs"]))
        self.assertEqual(
            {(surface["x_left_q8"], surface["x_right_q8"],
              surface["texels_per_unit_q8"]) for surface in door["render_surfaces"]},
            {(-2048, 2048, 1024)},
        )

    def test_checked_in_generation_is_deterministic(self):
        compiled = compile_map(ROOT / "maps/doorway.json")
        expected_json = json.loads((ROOT / "game/generated/doorway.json").read_text())
        self.assertEqual(compiled, expected_json)
        expected_header = (ROOT / "game/generated/doorway_map.gen.hpp").read_text()
        self.assertEqual(emit_header(compiled, "doorway"), expected_header)


if __name__ == "__main__":
    unittest.main()
