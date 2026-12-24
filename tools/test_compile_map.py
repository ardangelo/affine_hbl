import json
import tempfile
import unittest
from pathlib import Path
from PIL import Image

from tools.compile_map import MapError, compile_map, q24, round_away, signed_q8


def prop(name, value):
    return {"name": name, "value": value}


def objects(name, values):
    return {"type": "objectgroup", "name": name, "objects": values}


class CompilerTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.root = Path(self.temp.name)
        image = Image.new("P", (32, 32), 0)
        image.putpalette([0] * 768)
        image.save(self.root / "sprites.png", transparency=0)
        assets = {
            "properties": [prop("obj_image", "sprites.png")],
            "layers": [
                {"type": "tilelayer", "name": "affine-map", "width": 128, "height": 128, "data": [0] * 16384},
                objects("materials", [{"name": "wall", "x": 0, "y": 0, "width": 2, "height": 16,
                                       "properties": [prop("lighting", "ambient")]}]),
                objects("sprite-patches", [{"name": "patch", "x": 0, "y": 0, "width": 32, "height": 32}]),
                objects("sprite-frames", [{"name": "frame", "properties": [prop("mode", "billboard"), prop("rotation0", "patch")]}]),
                objects("sprite-states", [{"name": "state", "properties": [prop("frame", "frame"), prop("tics", 0), prop("next_state", "state")]}]),
                objects("thing-types", [{"name": "thing", "properties": [prop("kind", "billboard"), prop("size_x", 1), prop("size_y", 1), prop("size_z", 0), prop("spawn_state", "state")]}]),
            ],
            "tilesets": [{"firstgid": 1, "source": "demo.tsj"}],
        }
        (self.root / "assets.json").write_text(json.dumps(assets))
        self.map = {
            "properties": [prop("asset_map", "assets.json")],
            "layers": [
                objects("affine-layers", [{"name": "layer0", "properties": [prop("x_offset", -1), prop("x_width", 2), prop("texels_per_unit", 1)]}]),
                objects("sectors", [{"name": "room", "x": 0, "y": 0,
                    "polygon": [{"x": 0, "y": 0}, {"x": 16, "y": 0}, {"x": 16, "y": 16}, {"x": 0, "y": 16}],
                    "properties": [prop("light_level", 17), prop("layer0", "layer0")]}]),
                objects("linedefs", [
                    {"name": "edge", "x": 0, "y": 0,
                     "polyline": [{"x": 0, "y": 0}, {"x": 16, "y": 0}],
                     "properties": [prop("front_sector", "room")]},
                    {"name": "right", "x": 0, "y": 0,
                     "polyline": [{"x": 16, "y": 0}, {"x": 16, "y": 16}],
                     "properties": [prop("front_sector", "room")]},
                    {"name": "bottom", "x": 0, "y": 0,
                     "polyline": [{"x": 16, "y": 16}, {"x": 0, "y": 16}],
                     "properties": [prop("front_sector", "room")]},
                    {"name": "left", "x": 0, "y": 0,
                     "polyline": [{"x": 0, "y": 16}, {"x": 0, "y": 0}],
                     "properties": [prop("front_sector", "room")]},
                ]),
                objects("sidedefs", [{"properties": [prop("linedef", "edge"), prop("side", "front"),
                    prop("layer", "layer0"), prop("material", "wall"), prop("texture_v0", 0), prop("texture_v1", 16)]}]),
                objects("spawns", [{"x": 8, "y": 8, "properties": [prop("x", 0), prop("pitch_deg", 0), prop("fov_deg", 60)]}]),
                objects("camera-probes", []),
                objects("things", []),
            ],
        }
        self.path = self.root / "map.json"
        self.path.write_text(json.dumps(self.map))

    def tearDown(self):
        self.temp.cleanup()

    def test_exact_quantization_and_ties(self):
        self.assertEqual(q24("0.5"), 128)
        self.assertEqual(q24("-0.5"), -128)
        self.assertEqual(round_away(__import__("fractions").Fraction(1, 2)), 1)
        self.assertEqual(round_away(__import__("fractions").Fraction(-1, 2)), -1)
        with self.assertRaises(MapError): q24(1025)

    def test_canonical_output_is_deterministic(self):
        first = compile_map(self.path)
        second = compile_map(self.path)
        self.assertEqual(first, second)
        self.assertEqual(first["schema"], 5)
        self.assertNotIn("subsectors", first)
        self.assertNotEqual(first["root"], 0xffff)
        self.assertEqual(
            sorted(seg["authored_order"] for seg in first["segs"]),
            [0, 1, 2, 3])
        self.assertGreaterEqual(first["analysis"]["max_depth"], 1)
        self.assertEqual(first["analysis"]["splits"], 0)
        self.assertEqual(first["sector_boundary_linedefs"], [0, 1, 2, 3])
        self.assertEqual(first["analysis"]["sector_boundary_edges"], 4)
        self.assertEqual(first["analysis"]["max_sector_boundary_edges"], 4)
        self.assertEqual(first["sidedefs"][0]["texture_v1"], 16 * 256)
        self.assertEqual(first["analysis"]["third_layer_hits"], 0)
        self.assertEqual(len(first["render_surfaces"]), len(first["sidedefs"]))
        self.assertEqual(first["sectors"][0]["light_level"], 17)
        self.assertEqual(first["materials"][0]["lighting_group"], 1)
        self.assertEqual(first["render_surfaces"][0], {
            "layer": 0, "side": 0, "lighting_group": 1,
            "x_left_q8": -256, "x_right_q8": 256,
            "texels_per_unit_q8": 256, "material_u0": 0,
            "material_v0": 0, "material_v1": 16,
            "texture_v0_q8": 0, "texture_v_delta_q8": 4096, "vista_v": 0xffff,
        })

    def test_vista_requires_a_portal(self):
        side = self.map["layers"][3]["objects"][0]
        side["properties"].append(prop("software_portal", True))
        self.path.write_text(json.dumps(self.map))
        with self.assertRaisesRegex(MapError, "vista needs a facing portal"):
            compile_map(self.path)

    def test_sector_light_level_contract(self):
        sector_props = self.map["layers"][1]["objects"][0]["properties"]
        cases = [
            (None, "integer"),
            (True, "integer"),
            (3.5, "integer"),
            (-1, r"\[0, 31\]"),
            (32, r"\[0, 31\]"),
        ]
        for value, message in cases:
            with self.subTest(value=value):
                original = list(sector_props)
                sector_props[:] = [item for item in original if item["name"] != "light_level"]
                if value is not None:
                    sector_props.append(prop("light_level", value))
                self.path.write_text(json.dumps(self.map))
                with self.assertRaisesRegex(MapError, message):
                    compile_map(self.path)
                sector_props[:] = original

    def test_material_lighting_contract(self):
        assets_path = self.root / "assets.json"
        for value, message in ((None, "nonempty string"), ("glow", "exactly ambient or horizontal")):
            with self.subTest(value=value):
                assets = json.loads(assets_path.read_text())
                material = assets["layers"][1]["objects"][0]
                material["properties"] = [] if value is None else [prop("lighting", value)]
                assets_path.write_text(json.dumps(assets))
                with self.assertRaisesRegex(MapError, message):
                    compile_map(self.path)
        assets = json.loads(assets_path.read_text())
        assets["layers"][1]["objects"][0]["properties"] = [prop("lighting", "horizontal")]
        assets_path.write_text(json.dumps(assets))
        compiled = compile_map(self.path)
        self.assertEqual(compiled["materials"][0]["lighting_group"], 0)
        self.assertEqual(compiled["render_surfaces"][0]["lighting_group"], 0)

    def test_duplicate_sidedef_rejected(self):
        duplicate = self.map["layers"][3]["objects"][0].copy()
        self.map["layers"][3]["objects"].append(duplicate)
        self.path.write_text(json.dumps(self.map))
        with self.assertRaisesRegex(MapError, "duplicate sidedef"):
            compile_map(self.path)

    def test_crossing_linedefs_require_authored_splits(self):
        self.map["layers"][2]["objects"].append({
            "name": "crossing", "x": 8, "y": -8,
            "polyline": [{"x": 0, "y": 0}, {"x": 0, "y": 16}],
            "properties": [prop("front_sector", "room")],
        })
        self.map["layers"][3]["objects"].append({
            "properties": [
                prop("linedef", "crossing"), prop("side", "front"),
                prop("layer", "layer0"), prop("material", "wall"),
                prop("texture_v0", 0), prop("texture_v1", 16),
            ],
        })
        self.path.write_text(json.dumps(self.map))
        with self.assertRaisesRegex(MapError, "incident linedef outside polygon"):
            compile_map(self.path)

    def test_render_surface_q8_range_rejected(self):
        layer = self.map["layers"][0]["objects"][0]
        next(item for item in layer["properties"] if item["name"] == "x_offset")["value"] = 128
        self.path.write_text(json.dumps(self.map))
        with self.assertRaisesRegex(MapError, "X endpoints exceed signed 16-bit Q8"):
            compile_map(self.path)

    def test_render_surface_texel_scale_range_rejected(self):
        layer = self.map["layers"][0]["objects"][0]
        next(item for item in layer["properties"] if item["name"] == "texels_per_unit")["value"] = 128
        self.path.write_text(json.dumps(self.map))
        with self.assertRaisesRegex(MapError, "texels_per_unit exceeds signed 16-bit Q8"):
            compile_map(self.path)

    def test_clockwise_world_sector_rejected(self):
        self.map["layers"][1]["objects"][0]["polygon"].reverse()
        self.path.write_text(json.dumps(self.map))
        with self.assertRaisesRegex(MapError, "CCW"):
            compile_map(self.path)

    def test_missing_boundary_linedef_rejected(self):
        self.map["layers"][2]["objects"].pop()
        self.path.write_text(json.dumps(self.map))
        with self.assertRaisesRegex(MapError, "matches 0 incident linedefs"):
            compile_map(self.path)

    def test_self_intersecting_sector_rejected(self):
        self.map["layers"][1]["objects"][0]["polygon"] = [
            {"x": 0, "y": 0}, {"x": 16, "y": 16},
            {"x": 0, "y": 16}, {"x": 16, "y": 0},
        ]
        self.path.write_text(json.dumps(self.map))
        with self.assertRaisesRegex(MapError, "CCW|not simple"):
            compile_map(self.path)

    def test_signed_q8_velocity_endpoints(self):
        self.assertEqual(signed_q8(-128), -32768)
        self.assertEqual(signed_q8("127.99609375"), 32767)
        for value in ("-128.0001", "128"):
            with self.subTest(value=value), self.assertRaisesRegex(
                    MapError, "outside"):
                signed_q8(value)

    def test_sprite_frame_references_are_strict(self):
        assets_path = self.root / "assets.json"
        assets = json.loads(assets_path.read_text())
        frame = next(layer for layer in assets["layers"]
                     if layer["name"] == "sprite-frames")["objects"][0]
        frame["properties"][1]["value"] = "missing"
        assets_path.write_text(json.dumps(assets))
        with self.assertRaisesRegex(MapError, "unknown patch"):
            compile_map(self.path)
        frame["properties"] = [
            prop("mode", "billboard"), prop("rotation0", "patch"),
            prop("rotation1", "patch"),
        ]
        assets_path.write_text(json.dumps(assets))
        with self.assertRaisesRegex(MapError, "rotations 0 through 7"):
            compile_map(self.path)

    def test_map_thing_sector_and_capacity_are_strict(self):
        things = self.map["layers"][6]["objects"]
        things.append({"name": "outside", "x": 30, "y": 8,
                       "properties": [prop("type", "thing")]})
        self.path.write_text(json.dumps(self.map))
        with self.assertRaisesRegex(MapError, "exactly one sector"):
            compile_map(self.path)
        things[:] = [
            {"name": f"thing-{index}", "x": 8, "y": 8,
             "properties": [prop("type", "thing")]}
            for index in range(33)
        ]
        self.path.write_text(json.dumps(self.map))
        with self.assertRaisesRegex(MapError, "capacity 32"):
            compile_map(self.path)

    def test_box_map_thing_rejects_nonzero_angle(self):
        assets_path = self.root / "assets.json"
        assets = json.loads(assets_path.read_text())
        frame = next(layer for layer in assets["layers"]
                     if layer["name"] == "sprite-frames")["objects"][0]
        frame["properties"] = [prop("mode", "box")] + [
            prop(name, "patch") for name in (
                "positive_x", "negative_x", "positive_y",
                "negative_y", "positive_z", "negative_z")
        ]
        thing_type = next(layer for layer in assets["layers"]
                          if layer["name"] == "thing-types")["objects"][0]
        thing_type["properties"] = [
            prop("kind", "box"), prop("size_x", 1), prop("size_y", 1),
            prop("size_z", 1), prop("spawn_state", "state"),
        ]
        assets_path.write_text(json.dumps(assets))
        self.map["layers"][6]["objects"] = [{
            "name": "box", "x": 8, "y": 8,
            "properties": [prop("type", "thing"), prop("angle_deg", 1)],
        }]
        self.path.write_text(json.dumps(self.map))
        with self.assertRaisesRegex(MapError, "angle must be zero"):
            compile_map(self.path)


if __name__ == "__main__":
    unittest.main()
