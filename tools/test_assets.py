import binascii
import json
import struct
import tempfile
import unittest
from unittest.mock import patch
import zlib
from pathlib import Path
from PIL import Image

from tools.camera_path import compile_path, compile_route
from tools.compile_map import MapError, compile_assets, compile_grades, compile_map, compile_partitions, emit_header
from tools.portal_views import allocate_portal_tiles
from tools.shop_walls import column_ids, shop_columns, shopfront, facades, cartridge_sides, receding, partition_mip, distant, counter, filter_side
from tools.generate_demo_assets import (
    profile_data, allocate_banks, artwork as read_artwork, compact_affine_map, compose, load_obj_assets,
    gba_color, joined_palette, material_cells, obj_budget, shop_page_layout, shop_planes, software_textures,
)

from tools.castle_fixture import ROOT as PRODUCT, CASTLE, prepare


BAYS = PRODUCT / "assets/library/bays.json"


def library_world():
    world = compile_map(PRODUCT / "maps/doorway.json")
    for name, rows in json.loads(BAYS.read_text()).items():
        world[name] = compile_partitions(rows, world, name)
    return world


def artwork():
    return read_artwork(json.loads((CASTLE / "maps/surfaces.json").read_text()),
                        CASTLE / "gfx/lava-castle")


def setUpModule():
    global ROOT
    temp = tempfile.TemporaryDirectory()
    unittest.addModuleCleanup(temp.cleanup)
    ROOT = Path(temp.name)
    prepare(ROOT)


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
    def test_asset_map_preserves_authored_actors(self):
        source = json.loads((ROOT / "maps/actors.json").read_text())
        packed = json.loads((ROOT / "maps/demo-assets.json").read_text())
        self.assertEqual([layer["name"] for layer in packed["layers"][:2]],
                         ["affine-map", "materials"])
        self.assertEqual(packed["layers"][2:], source["layers"])
        self.assertEqual(packed["properties"], source["properties"])

    def test_affine_map_crops_only_transparent_cells(self):
        source = [0] * (128 * 128)
        source[63 * 128 + 63] = 7
        size, cropped = compact_affine_map(source)
        self.assertEqual((size, len(cropped), cropped[-1]), (64, 4096, 7))
        for outside in [64, 64 * 128]:
            full = source.copy()
            full[outside] = 3
            self.assertEqual(compact_affine_map(full), (128, full))

    def test_indexed_png_and_transparent_tile(self):
        width, height, pixels, palette, alpha = decode_indexed_png(ROOT / "maps/demo.png")
        self.assertEqual((width, height), (256, 168))
        self.assertEqual((ROOT / 'maps/demo.pal').read_bytes(), palette)
        self.assertEqual({pixels[y * width + x] for y in range(8) for x in range(8)}, {0})
        self.assertEqual(palette[:48], bytes(Image.open(ROOT / "gfx/lava-castle/walls.png").getpalette()[:48]))
        self.assertEqual(alpha[0], 0)

    def test_viewer_atlas_contains_authored_materials(self):
        width, height, pixels, _, alpha = decode_indexed_png(
            ROOT / "maps/demo-atlas.png")
        self.assertEqual((width, height), (1024, 1024))
        pixel = lambda x, y: pixels[y * width + x]
        for x, y in ((4, 4), (68, 68), (132, 68), (260, 68)):
            self.assertNotEqual(pixel(x, y), 0)
        self.assertEqual(pixel(148, 4), 0)
        self.assertEqual(pixel(292, 4), 0)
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
        self.assertEqual(material_sizes["a-gate"], (64, 64))
        self.assertEqual(material_sizes["b-gate"], (128, 64))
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
        self.assertGreater(len(frame), 12)
        wide_opening = {
            tilemap[y * 128 + x]
            for y in range(6) for x in range(36, 44)
        }
        wide_frame = {
            tilemap[y * 128 + x]
            for y in range(8) for x in range(32, 48)
            if not (y < 6 and 36 <= x < 44)
        }
        self.assertEqual(wide_opening, {1})
        self.assertGreater(len(wide_frame), 12)
        self.assertEqual(door["analysis"]["sector_transitions"], 3)
        self.assertEqual(door["analysis"]["max_visible_depth"], 4)
        self.assertEqual(door["analysis"]["writable_tiles"], 48)
        self.assertEqual(door["schema"], 6)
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
            [1, 0, 0] * 4,
        )
        self.assertEqual(len(door["sprite_patches"]), 24)
        self.assertEqual(len(door["sprite_frames"]), 8)
        self.assertEqual(len(door["sprite_states"]), 8)
        self.assertEqual(len(door["thing_types"]), 5)
        self.assertEqual(len(door["map_things"]), 8)

    def test_visibility_chains_and_openings(self):
        world = compile_map(ROOT / "maps/doorway.json")
        for i, room in enumerate(world["sectors"]):
            start = room["polygon_offset"]
            end = start + room["polygon_count"]
            edges = world["visibility_chains"][start:end]
            self.assertCountEqual([e["linedef"] for e in edges],
                                  world["sector_boundary_linedefs"][start:end])
            self.assertEqual(edges, sorted(edges, key=lambda e: -e["far_z"]))
            for edge in edges:
                side = world["sidedefs"][edge["surface"]]
                line = world["linedefs"][edge["linedef"]]
                self.assertEqual(side["linedef"], edge["linedef"])
                self.assertEqual(side["layer"], world["layer_stacks"][room["stack_offset"]])
                self.assertEqual(edge["destination"], line["back_sector"]
                                 if line["front_sector"] == i else line["front_sector"])
        self.assertEqual([(g["next"], g["start"], g["z"]) for g in world["openings"]],
                         [(1, 14 * 256, 4096), (2, 7936, 8704), (3, 8704, 12800)])

    def test_distant_portals_only_fill_transparent_texels(self):
        world = compile_map(ROOT / "maps/doorway.json")
        assets, _ = compile_assets(ROOT / "maps/demo-assets.json")
        src, data = compose(*artwork()[:2])
        self.assertEqual(data, assets["tilemap"])
        banks, table = allocate_banks(src, data, world)
        original = table.copy()
        allocate_portal_tiles(world, banks, table, artwork()[0])
        tiles = banks[3]
        self.assertLessEqual(len(tiles) + 48, 192)
        self.assertEqual(table[:24 * 128], original[:24 * 128])
        for start, width, bank in [(0, 8, 1), (32, 16, 15)]:
            for y in (6, 7):
                for x in range(start, start + width):
                    gate = banks[0][table[y * 128 + x]]
                    trim = tiles[table[(40 + y) * 128 + x]]
                    self.assertEqual(trim, bytes((bank << 4) | (c & 15) for c in gate))
        self.assertEqual(len(world["portal_views"]), 2)

        for view in world["portal_views"]:
            side = world["sidedefs"][view["surface"]]
            mat = world["materials"][side["material"]]
            bank = world["linedefs"][side["linedef"]]["front_sector"] + 1
            dynamic = []
            for y in range(8):
                for x in range(mat["u0"] // 8, mat["u1"] // 8):
                    src = banks[0][table[(mat["v0"] // 8 + y) * 128 + x]]
                    tile = table[(view["v"] // 8 + y) * 128 + x]
                    if any(src):
                        self.assertEqual(tiles[tile], bytes((bank << 4) | (c & 15) for c in src))
                    else:
                        dynamic.append(tile)
            count = 48 if view["destination"] == 2 else 24
            self.assertEqual(dynamic, list(range(len(tiles), len(tiles) + count)))
        small = [table[(24 + y) * 128 + 18 + x] for y in range(3) for x in range(4)]
        self.assertEqual(small, list(range(len(tiles), len(tiles) + 12)))
        self.assertLess(max(table), 256)

    def test_castle_surfaces_match_doorway(self):
        world = compile_map(ROOT / "maps/doorway.json")
        with Image.open(ROOT / "gfx/lava-castle/walls.png") as walls, \
             Image.open(ROOT / "gfx/lava-castle/flats.png") as flats:
            self.assertEqual(walls.getpalette(), flats.getpalette())
            for img in (walls, flats):
                self.assertEqual(img.info["transparency"], 0)
                self.assertEqual(img.size, (256, 256))
                self.assertLessEqual(img.getextrema()[1], 15)
            for row, room in enumerate(world["sectors"]):
                layer = world["layers"][world["layer_stacks"][room["stack_offset"]]]
                width = layer["x_width"] * layer["texels_per_unit"] // 65536
                top = row * 64
                for sheet, x, w in ((walls, 128, 64), (walls, 192, 64),
                                    (flats, 0, width), (flats, 128, width)):
                    self.assertGreater(sheet.crop((x, top, x+w, top+64)).getextrema()[0], 0)
                # The game stores wall V bottom-first. The art is top-first.
                expected = bytearray([1]) * (width * 64)
                if room["opening"] != 0xffff:
                    gate = world["openings"][room["opening"]]
                    edge = world["linedefs"][gate["linedef"]]
                    bottom = world["vertices"][edge["v0"]]["y"]
                    height = world["vertices"][edge["v1"]]["y"] - bottom
                    left, right = [(gate[key] - layer["x_offset"]) * width // layer["x_width"]
                                   for key in ("left", "right")]
                    self.assertEqual(gate["bottom"], bottom)
                    for y in range(64 - (gate["top"] - bottom) * 64 // height, 64):
                        expected[y*width+left:y*width+right] = bytes(right-left)
                actual = walls.crop((0, top, width, top+64)).tobytes()
                self.assertEqual(bytes(bool(c) for c in actual), expected)

    def test_portal_geometry(self):
        world = compile_map(ROOT / "maps/doorway.json")
        params = world["render_plan"]["portal"]
        entrance, exit_view = world["portal_views"]
        room = world["sectors"][entrance["destination"]]
        self.assertEqual(params["surface"], entrance["surface"])
        self.assertEqual(params["exitSurface"], exit_view["surface"])
        self.assertEqual(params["exitOpening"], room["opening"])
        for prefix, z in (("near", 34), ("far", 50), ("terminal", 68)):
            bottom = world["vertices"][params[prefix + "Bottom"]]
            top = world["vertices"][params[prefix + "Top"]]
            self.assertEqual(top["z"], z * 256)
            self.assertEqual(bottom["z"], top["z"])
            self.assertLess(bottom["y"], top["y"])

    def test_obj_sheet_tiles_and_lit_palette(self):
        width, height, pixels, palette, alpha = decode_indexed_png(
            ROOT / "gfx/lava-castle/actors.png")
        self.assertEqual((width, height), (256, 96))
        self.assertEqual(alpha[0], 0)
        self.assertLessEqual(max(pixels), 15)
        asset_data, _ = compile_assets(ROOT / "maps/demo-assets.json")
        words, obj_palette = load_obj_assets(asset_data)
        self.assertEqual(len(words) * 2, 24 * 32 * 32 // 2)
        self.assertEqual(len(obj_palette), 256)
        self.assertTrue(all(obj_palette[bank * 16] == 0
                            for bank in range(16)))
        self.assertTrue(all(obj_palette[index] == 0 for index in range(16)))
        self.assertNotEqual(obj_palette[15 * 16 + 3], 0)
        for patch in asset_data["sprite_patches"]:
            for v, mask in enumerate(patch["rows"]):
                base = (patch["y"] + v) * width + patch["x"]
                self.assertEqual(mask, sum(1 << u for u in range(32)
                                           if pixels[base + u]))
        for frame in asset_data["sprite_frames"]:
            if len(frame["patches"]) > 1:
                self.assertEqual(frame["mirror_mask"], 0xe0)
                self.assertEqual(frame["patches"][5:], frame["patches"][3:0:-1])

    def test_obj_sheet_rejects_non_4bpp_indices(self):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            image = Image.open(ROOT / "gfx/lava-castle/actors.png").copy()
            image.putpixel((0, 0), 16)
            image.save(root / "sprites.png", transparency=0)
            assets = json.loads((ROOT / "maps/demo-assets.json").read_text())
            for item in assets["properties"]:
                if item["name"] == "obj_image":
                    item["value"] = "sprites.png"
            (root / "assets.json").write_text(json.dumps(assets))
            asset_data, _ = compile_assets(root / "assets.json")
            with self.assertRaisesRegex(ValueError, "indices 0 through 15"):
                load_obj_assets(asset_data)

    def test_castle_banks_reconstruct_every_material(self):
        world = compile_map(ROOT / "maps/doorway.json")
        faces, specs, colors = artwork()
        tiles, data = compose(faces, specs)
        banks, table = allocate_banks(tiles, data, world)
        self.assertEqual(len(banks), 3)
        for bank in banks:
            self.assertLessEqual(len(bank), 256)
            self.assertEqual(bank[0], bytes(64))
        for mat in world["materials"]:
            bank = banks[mat["v0"] // 64]
            img = faces[mat["id"]]
            for cell in material_cells(mat):
                x = cell % 128 * 8 - mat["u0"]
                y = cell // 128 * 8 - mat["v0"]
                original = img.crop((x, y, x+8, y+8)).tobytes()
                actual = bank[table[cell]]
                self.assertEqual(bytes(c & 15 for c in actual), original)
                self.assertEqual(bytes(bool(c) for c in actual), bytes(bool(c) for c in original))
        bank, remap, _ = joined_palette([gba_color(c) for c in colors], faces, world)
        self.assertEqual((bank[0], remap[0], remap[16]), (0, 0, 0))
        for c in faces["b-gate"].tobytes():
            self.assertEqual(bool(remap[c]), bool(c))
        pixels, _ = software_textures(faces, world, remap)
        for i, room in enumerate("abcd"):
            for side, name in enumerate(("left", "right")):
                slot = world["render_plan"]["elevations"][i][side]
                offset = (slot // 2) * 4096
                for x in range(64):
                    col = 63-x if side else x
                    expected = faces[room+"-"+name].crop((col, 0, col+1, 64)).tobytes()
                    actual = pixels[offset+x*64:offset+(x+1)*64]
                    self.assertEqual(bytes((c >> (4 * (slot % 2))) & 15 for c in actual), expected)
                    if room in ("b", "c"):
                        base = 16 if room == "c" else 0
                        self.assertEqual([c >> 4 for c in actual], [remap[base+c] for c in expected])
                        self.assertTrue(all(c >> 4 for c in actual))

    def test_whole_flat_has_continuous_v_across_edges(self):
        world = compile_map(ROOT / "maps/doorway.json")
        for mat in world["materials"]:
            if mat["lighting"] != "horizontal":
                continue
            intervals = sorted((s["texture_v0"], s["texture_v1"]) for s in world["sidedefs"]
                               if world["materials"][s["material"]] == mat)
            self.assertEqual(intervals[0][0], 0)
            self.assertEqual(intervals[-1][1], 64*256)
            for prev, cur in zip(intervals, intervals[1:]):
                self.assertEqual(prev[1], cur[0])

    def test_shop_grades(self):
        world = compile_map(PRODUCT / "maps/doorway.json")
        grades = world["grades"]
        self.assertEqual([(g["z0"], g["z1"], g["y0"], g["y1"], g["steps"]) for g in grades], [
            (46*256, 50*256, -768, -1152, 0),
            (55*256, 60*256, -1152, -1536, 0),
            (90*256, 100*256, -1536, -2176, 10)])
        for g in grades:
            length, drop = g["z1"] - g["z0"], g["y0"] - g["y1"]
            for t in range(length+1):
                self.assertEqual(t * g["drop_q16"] >> 16, t * drop // length)
        lines = {line["id"]: line for line in world["linedefs"]}
        lines["Market-stairs"]["steps"] = 9
        with self.assertRaisesRegex(MapError, "treads"):
            compile_grades(world)
        lines["Market-stairs"]["steps"] = 10
        for name in ("Cafe-ramp", "Court-floor", "Market-stairs", "DVD-floor"):
            world["vertices"][lines[name]["v1"]]["y"] -= 192
        with self.assertRaisesRegex(MapError, "six-unit"):
            compile_grades(world)
        for name in ("Cafe-ramp", "Court-floor", "Market-stairs", "DVD-floor"):
            world["vertices"][lines[name]["v1"]]["y"] += 192
        landing = world["vertices"][lines["Service-ramp"]["v1"]]
        for y in (-512, -1408):
            landing["y"] = y
            with self.subTest(y=y), self.assertRaisesRegex(MapError, "descent"):
                compile_grades(world)
        landing["y"] = -1152
        world["vertices"][lines["Service-ramp"]["v0"]]["z"] = 43*256
        with self.assertRaisesRegex(MapError, "landings"):
            compile_grades(world)

    def test_shop_partitions(self):
        source = BAYS
        world = library_world()
        boxes = world["partitions"]
        room = world["render_plan"]["rooms"][-1]
        self.assertEqual(room["end"], 122*256)
        # Both lateral approaches are necessary. Each free-standing
        # kiosk also has two independent routes around it.
        half = room["half"]
        self.assertTrue(any(p["x0"] == -half and p["x1"] > 0 for p in boxes))
        self.assertTrue(any(p["x1"] == half and p["x0"] < 0 for p in boxes))
        self.assertGreaterEqual(sum(-half < p["x0"] < p["x1"] < half for p in boxes), 2)
        self.assertEqual(compile_partitions([dict(id="Rack", x=[-2.5, 0.5], z=[55, 61])], world),
                         [dict(id="Rack", x0=-640, x1=128, z0=14080, z1=15616)])

        first, second = json.loads(source.read_text())["partitions"][:2]
        for bad in (None, [], [None], [first]*9, [first, first], [second, first], [dict(first, y=[0, 1])],
                    [dict(first, id="")], [dict(first, x=[1])], [dict(first, z=[False, 55])],
                    [dict(first, x=[-1, 0.75])], [dict(first, x=[-13, 0])], [dict(first, x=[-12, 12])], [dict(first, x=[-11, 3])],
                    [dict(first, z=[54, 54])], [dict(first, z=[41, 43])], [dict(first, z=[120, 123])],
                    [first, dict(second, z=[54, 58])], [first, dict(second, z=[56.5, 59])]):
            with self.subTest(bad=bad), self.assertRaises(MapError):
                compile_partitions(bad, world)
        with self.assertRaisesRegex(MapError, "folded"):
            compile_partitions([first], dict(world, camera_paths=[]))
        with self.assertRaisesRegex(MapError, "probe inside"):
            compile_partitions([first], dict(world, probes=[dict(x=0, z=52*256)]))
        with self.assertRaisesRegex(MapError, "map thing"):
            actor = dict(id="Guard", x_q8=0, z_q8=52*256)
            compile_partitions([first], dict(world, map_things=[actor]))

    def test_low_cover_slots(self):
        source = BAYS
        doc = json.loads(source.read_text())
        world = library_world()
        self.assertEqual(world["market"][1]["cover"], "produce")
        self.assertEqual(world["market"][3]["cover"], "delivery")
        self.assertEqual(world["market"][6]["cover"], "ice")
        self.assertEqual(world["market"][6]["height"], 576)
        for bank, slot in (("market", 3), ("market", 6), ("street", 0)):
            entries = doc[bank].copy()
            entries[slot] = entries[slot] | {"height": 2.125}
            modified = compile_partitions(entries, world, bank)
            self.assertEqual(modified[slot]["height"], 544)
            self.assertEqual(modified[1]["height"], 640)
            for bad in (None, True, "2", 0, 2.001, 5):
                entries[slot]["height"] = bad
                with self.assertRaisesRegex(MapError, "cover height"):
                    compile_partitions(entries, world, bank)
            del entries[slot]["height"]
            with self.assertRaises(MapError):
                compile_partitions(entries, world, bank)
        with self.assertRaises(MapError):
            compile_partitions([doc["market"][0] | {"height": 2}], world)
        with self.assertRaisesRegex(MapError, "invalid delivery footprint"):
            compile_partitions([doc["market"][1], doc["market"][3] | {"x": [-12, -4]}], world, "market")
        self.assertEqual([b.get("cover") for b in world["street"][:4]], ["sedan"]*4)
        for fields in ({"cover": "sedan"}, {"cover": None}, {"x": [-6, 1]},
                       {"x": [-5.99, 0.01]}, {"z": [89, 94]}):
            box = doc["market"][1] | fields
            with self.subTest(fields=fields), self.assertRaises(MapError):
                compile_partitions([box], world, "market")
        with self.assertRaisesRegex(MapError, "one produce"):
            compile_partitions(doc["market"][2:], world, "market")
        with self.assertRaisesRegex(MapError, "one delivery"):
            compile_partitions(doc["market"][:3], world, "market")
        with self.assertRaisesRegex(MapError, "four initial"):
            compile_partitions(doc["street"][:3], world, "street")

    def test_shop_camera_path(self):
        source = PRODUCT / "maps/doorway.json"
        world = compile_map(source)
        path, second = json.loads(source.read_text())["camera_paths"][:2]
        baked, other = world["camera_paths"][:2]
        self.assertEqual([r["indices"] for r in world["camera_routes"]], [[0,1]])
        self.assertEqual(compile_route({"camera_paths":[path,second]},world),[baked,other])
        self.assertEqual([baked["duration"],other["duration"]],[10,10])
        for bad in (dict(duration=16),dict(side_opening={"south_pocket":6,"east_pocket":7}),
                    dict(side_opening={"south_pocket":11,"east_pocket":5}),
                    dict(side_opening={"extra":1})):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                compile_route({"camera_paths":[path,{**second,**bad}]},world)
        with self.assertRaisesRegex(ValueError, "both shop turns"):
            compile_route({"camera_paths":[path,{k:v for k,v in second.items() if k!="side_opening"}]},world)
        with self.assertRaisesRegex(ValueError, "both shop turns"):
            compile_route({"camera_paths":[{k:v for k,v in p.items() if k!="side_opening"}
                                           for p in (path,second)]},world)
        self.assertEqual(baked["side_opening"]["end_wall"],27*256)
        with self.assertRaisesRegex(ValueError, "Arcade-bed1.*0.578125"):
            compile_path(dict(path,anchors=[7,17],travel=[11,15],exposure=18),world)
        for wall in [18, 21, 30, True]:
            with self.assertRaises(ValueError):
                compile_path(dict(path,side_opening=dict(path["side_opening"],end_wall=wall)),world)
        for bad in [dict(counter_x=-7), dict(counter_z=8), dict(counter_z=16), dict(extra=1)]:
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                compile_path(dict(path,side_opening={**path["side_opening"],**bad}),world)
        self.assertLess(baked["end"],baked["exposure"])
        self.assertEqual(other["image"],baked["image"]+2)
        for bad in (dict(duration=7),dict(duration=True),dict(duration=14),dict(travel=[11,13]),
                    dict(direction="left"),dict(exposure=12),
                    dict(anchors=[6,21]),dict(travel=[7,11]),dict(gate="shutter")):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                compile_route({"camera_paths":[{**path,**bad}, second]}, world)
        for bad in (dict(direction="right"),dict(travel=[35,39]),dict(travel=[34,38.375])):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                compile_route({"camera_paths":[path, {**second,**bad}]}, world)
        for bad in ({"camera_paths":[path]}, {"camera_paths":[]},
                    {"camera_path":path, "camera_paths":[second]}):
            with self.assertRaises(ValueError):
                compile_route(bad, world)
        with self.assertRaisesRegex(ValueError,"keep actors outside"):
            compile_route({"camera_paths":[path,second]},dict(world,map_things=[dict(z_q8=14*256)]))
        self.assertFalse(baked["mirror"])
        self.assertEqual(baked["left"][0], [0, -620, 4096, 0])
        self.assertEqual(baked["right"][-1], [620, 0, 0, 4096])
        self.assertEqual(len(baked["left"]), (baked["end"]-baked["start"])//32+1)
        plain = {k:v for k,v in path.items() if k!="side_opening"}
        mirrored = compile_path(dict(plain, direction="left", right=path["left"][::2]), world)
        self.assertTrue(mirrored["mirror"])
        self.assertEqual(len(mirrored["left"]), len(mirrored["right"]))
        for bad in (dict(direction="up"), dict(extra=True), dict(gate="missing"),
                    dict(anchors=[12, 17]), dict(travel=[17, 20.1]), dict(lane=[2, 1]),
                    dict(height=[True, 2]), dict(pitch=[-20, 0]), dict(fov=[40, 90]),
                    dict(left=[]), dict(right=path["right"][1:]),
                    dict(left=[path["left"][i] for i in (0, 3, 2, 4)])):
            with self.subTest(bad=bad), self.assertRaises(ValueError):
                compile_path({**path, **bad}, world)

    def test_shop_elbows_block_distant_aisles(self):
        world = compile_map(PRODUCT / "maps/doorway.json")
        self.assertEqual(world["render_plan"]["visibility"]["maxDepth"], 2)
        self.assertEqual(world["portal_views"], [])
        self.assertTrue(all(g["bottom"]==-768 for g in world["openings"]))
        faces, specs, _ = read_artwork()
        tiles, data = compose(faces, specs)
        banks, table = allocate_banks(tiles, data, world)
        self.assertEqual(allocate_portal_tiles(world,banks,table,faces),0)

    def test_shop_portal_storage(self):
        plan = compile_map(PRODUCT / "maps/doorway.json")["render_plan"]
        self.assertEqual(shop_page_layout(plan), (True, 37436))
        self.assertEqual(shop_page_layout(plan, paving=True), (True, 37444))
        streamed = dict(plan, pageTiles=1)
        self.assertEqual(shop_page_layout(streamed), (False, 43580))
        # A compact page can upload a full or reduced view with no graph tiles.
        self.assertEqual(shop_page_layout(dict(plan, compact=True)), (False, 43516))
        # Another opening adds a row mask and an aligned entrance on each page.
        self.assertEqual(shop_page_layout(dict(plan, holes=[None]*3)), (True, 37460))

    def test_obj_budget_includes_shop_hud(self):
        self.assertEqual(obj_budget(458*32, True), 2)
        self.assertEqual(obj_budget(460*32, True), 0)
        self.assertEqual(obj_budget(572*32, False), 68)
        with self.assertRaisesRegex(ValueError, "overflow by 32 bytes"):
            obj_budget(461*32, True)

    def test_shop_column_id_limits(self):
        for bank in (1, 4, 8192):
            height = 64 << (bank & 1)
            self.assertEqual(column_ids([bank, bank+2, bank+127*height+2], bank), [0, 1, 255])
            for bad in (bank-height, bank+1, bank+4, bank+128*height):
                with self.assertRaisesRegex(ValueError, "cannot pack"):
                    column_ids([bad], bank)

    def test_shop_column_pool(self):
        world = library_world()
        palette = list(map(gba_color, read_artwork()[2]))
        ids, data, bases, panels, ink = shop_columns(palette, world)

        def decode(index, bank):
            self.assertIn(index, range(256))
            i = bank + index//2*(64 << (bank & 1)) + 2*(index & 1)
            source = data
            base, height = i & ~7, 64 << (i & 1)
            self.assertEqual(base % 64, 0)
            self.assertLessEqual(base + height, len(source))
            return bytes((v >> (4 if i & 2 else 0)) & 15 for v in source[base:base+height])

        # Check every address in the order consumed by the two stripe loops.
        rgb = [tuple((c >> shift) & 31 for shift in (0, 5, 10)) for c in palette[:16]]
        for name, near in shopfront(world["openings"]).items():
            self.assertEqual([decode(i, 1) for i in ids[name][:384]], near)
            self.assertEqual([decode(i, bases["mipBase"]) for i in ids[name][384:]], list(distant(near, rgb)))
        for name in ("arch", "door"):
            self.assertEqual(len(ids[name]), 480)
            for x, i in enumerate(ids[name]):
                self.assertEqual(len(decode(i, 1 if x < 384 else bases["mipBase"])), 128 if x < 384 else 64)
        self.assertEqual(len(ids["railDetail"]), 128)
        for x, index in enumerate(ids["railDetail"]):
            i = bases["railBase"] + index*64
            self.assertEqual(data[i:i+64], counter(x))

        def facade(code):
            self.assertEqual(code & 12, 8)
            base, height = (code >> 4) * 64, 64 << (code & 1)
            self.assertLessEqual(base + height, len(ink))
            return bytes((v >> (4 if code & 2 else 0)) & 15 for v in ink[base:base+height])

        fronts, returns = facades(world["partitions"])
        sides = cartridge_sides("shop")
        for i, p in enumerate(world["partitions"]):
            self.assertEqual(ids["zone"][p["z0"]>>8], i)
            self.assertEqual(ids["zone"][p["z1"]>>8], i)
            for group, source in (("fronts", fronts[i]), ("returns", returns[i])):
                self.assertEqual([facade(c) for c in panels[group][i]], source + list(partition_mip(source, rgb)))
        for i, pair in enumerate(sides):
            for j, source in enumerate(pair):
                self.assertEqual([facade(c) for c in panels["sides"][i][0][j]], source)
                self.assertEqual([facade(c) for c in panels["sides"][i][1][j]],
                                 receding(source))
        fronts[0][0] = bytes(128)
        with patch("tools.shop_walls.facades", return_value=(fronts, returns)):
            with self.assertRaisesRegex(ValueError, "opaque"):
                shop_columns(palette, world)

    def test_market_column_pool(self):
        from tools import market_art, street_art
        for section, art in (("market", market_art), ("street", street_art)):
            with self.subTest(section=section):
                self.check_column_pool(section, art)

    def check_column_pool(self, section, art):
        world = library_world()
        palette = list(map(gba_color, read_artwork()[2]))
        rgb = [tuple((c >> shift) & 31 for shift in (0, 5, 10)) for c in palette[:16]]
        tables, _, _, panels, ink = shop_columns(palette, world, art, section)

        def unpack(code):
            self.assertLess(code, 65536)
            self.assertEqual(code & 12, 8)
            start, height = (code >> 4)*64, 64 << (code & 1)
            self.assertLessEqual(start+height, len(ink))
            return bytes((v >> (4 if code & 2 else 0)) & 15 for v in ink[start:start+height])

        fronts, backs = facades(world[section], section)
        sides = cartridge_sides(section)
        self.assertEqual(len(world[section]), 7)
        self.assertNotEqual(world[section], world["partitions"])
        for i, box in enumerate(world[section]):
            for z in range(box["z0"] >> 8, (box["z1"] >> 8)+1):
                self.assertEqual(tables["zone"][z], i)
            for name, source in (("fronts", fronts[i]), ("returns", backs[i])):
                self.assertEqual(list(map(unpack, panels[name][i])), source + list(partition_mip(source, rgb)))
            for j, source in enumerate(sides[i]):
                self.assertEqual(list(map(unpack, panels["sides"][i][0][j])), source)
                self.assertEqual(list(map(unpack, panels["sides"][i][1][j])),
                                 receding(source))
        exit_wall = art.terminal()
        self.assertEqual(list(map(unpack, panels["terminal"])), exit_wall + list(distant(exit_wall, rgb)))

    def test_partition_cues(self):
        world = library_world()
        palette = read_artwork()[2]
        for area in ("partitions", "market", "street"):
            boxes = world[area]
            fronts, backs = facades(boxes, "shop" if area=="partitions" else area)
            for panel, back, box in zip(fronts, backs, boxes):
                self.assertEqual(back, panel[::-1])
                mip = list(partition_mip(panel, palette))
                lit = [i for i, col in enumerate(mip) if 11 in col]
                self.assertEqual(bool(lit), box["x0"] == -3072 or box["x1"] == 3072)
                if lit:
                    edge = 48 + (box["x1"] if box["x0"] == -3072 else box["x0"])//64
                    self.assertLessEqual(max(abs(i-edge) for i in lit), 13)

    def test_receding_seam(self):
        stripe = [bytes([2]*128)]*64
        stripe[0] = bytes([6]*128)
        low = receding(stripe)
        self.assertEqual([c[0] for c in low[:3]], [4, 3, 2])
        self.assertEqual(low[-1], bytes([3]*64))
        self.assertEqual(low[::-1], receding(stripe[::-1]))

    def test_shop_filters(self):
        rgb = [(r, 0, 0) for r in range(16)]
        self.assertEqual(filter_side(bytes([3, 6, 9, 6]), rgb), bytes([4, 6, 7, 7]))
        # At the corner the 6x4 kernel clamps four of its 32 taps to (0,0).
        panel = [bytes([1]*128)]*384
        panel[0] = bytes([15]+[1]*127)
        first = next(distant(panel, rgb))
        self.assertEqual(first, bytes([3]+[1]*63))

    def test_shop_guard_pivots_and_rotations(self):
        world = compile_map(PRODUCT / 'maps/doorway.json')
        patches = world['sprite_patches']
        with Image.open(PRODUCT / 'gfx/lava-castle/actors.png') as sheet:
            for patch in patches[:16]:
                x, y = patch['x'], patch['y']
                pose = sheet.crop((x, y, x+32, y+32))
                self.assertEqual(pose.getbbox()[3], patch['pivot_y'], patch['id'])
        for slot, model in enumerate(('roof', 'electro', 'roof')):
            actor = world['map_things'][slot]
            ready = world['thing_types'][actor['type']]['spawn_state']
            state = world['sprite_states'][ready]
            for action, index in [('Watch', ready), ('Reload', state['next'])]:
                frame = world['sprite_frames'][world['sprite_states'][index]['frame']]
                expected = [model + (action if i < 3 else 'Watch') + str(i)
                            for i in (0, 1, 2, 3, 4, 3, 2, 1)]
                self.assertEqual([patches[i]['id'] for i in frame['patches']], expected)
                self.assertEqual(frame['mirror_mask'], 0xe0)

    def test_runner_footprints(self):
        from tools.runner_art import footprints, VIEWS
        data = footprints(PRODUCT/'gfx/lava-castle')
        cartridge = footprints(PRODUCT/'gfx/lava-castle', grades=True)
        self.assertEqual(cartridge[:len(data)], data)
        self.assertEqual(len(cartridge)-len(data), 4*72)
        cells = [tuple(data[i:i+4]) for i in range(0, len(data), 4)]
        self.assertEqual(len(cells), 45+2+36+4+62)
        for i, angle in enumerate(VIEWS):
            for _, _, rx, ry in cells[47+4*i:51+4*i]:
                if 60 <= abs(angle) <= 115:
                    self.assertGreaterEqual(rx, 11)
                    self.assertEqual(ry, 3)
                if not angle:
                    self.assertLessEqual(rx, ry)
        cover = cells[-62:]
        for start, count in ((0, 12), (24, 3)):
            for i in range(start, start+count):
                x, y, rx, ry = cover[i]
                self.assertEqual(cover[i+count], (-x & 255, y, rx, ry))

    def test_runner_atlas(self):
        from tools.runner_art import compile_art, compile_sheet
        art = PRODUCT / 'gfx/lava-castle'
        sheet = art/'armory.png'
        patches = compile_map(PRODUCT/'maps/doorway.json')['sprite_patches']
        from tools.runner_poses import ANGLES, CLOSE, WALK_ANGLES, cover_available, cover_layout
        cover, sprint = [], []
        incline = []
        tiles, ids, legs, actions = compile_sheet(
            patches, sheet, art/'actors.png', cover, sprint, incline=incline)
        self.assertEqual(len(incline), 32+160)
        self.assertEqual(len(ids)%32, 0)
        self.assertEqual((len(legs), len(actions), len(sprint)), (45, 72, 153))
        # Local references stay 16 bit. VRAM caches use the global ROM key.
        data = compile_art(patches, sheet, art/'actors.png')
        entries, starts = data['entries'], data['starts']
        direct = [struct.pack('<16H', *data['direct'][i:i+16])
                  for i in range(0, len(data['direct']), 16)]
        self.assertEqual(direct[0], bytes(32))
        first, split, partner, other = data['bodyBase']
        for start, middle, end in ((first,split,partner),(partner,other,len(starts))):
            self.assertEqual(middle-start, 2*1129*2)
            self.assertEqual(end-middle, 2*1129*2 + (4*329)*2)
        for key in ("sceneEye", "sceneMuzzle", "sceneEmitter"):
            self.assertEqual(len(data[key]),4*329)
        for key in ("sceneSupport","partnerSupport"):
            self.assertEqual(len(data[key]),4*329*4)
        self.assertEqual(len(entries) % 32, 0)
        self.assertEqual(set(starts[:first]),set(range(len(entries)//32)))
        maps, keys = data['bodyMaps'],data['bodyKeys']
        self.assertEqual(set(starts[first:]),set(range(len(maps)//2)))
        from tools.character_pack import decode, retained
        active=decode(data)
        self.assertEqual(len(set(direct+active)),len(direct)+len(active))
        self.assertLess(len(direct)+len(active),65536)
        self.assertEqual(set(entries+keys),set(range(len(direct)+len(active))))
        cursor=0
        for index in range(0,len(maps),2):
            offset,mask=maps[index:index+2]
            self.assertEqual(cursor,offset)
            cursor+=mask.bit_count()
        self.assertEqual(cursor,len(keys))
        self.assertNotIn(0,keys)
        live=retained(data,data['supportLayout'][1],first)
        self.assertEqual(data['partnerBase'], [len(ids)//32])

        def check_bank(first, source, indices):
            self.assertEqual(set(indices), set(range(len(source))))
            for index, expected in enumerate(indices):
                key = entries[32*starts[first+index//32]+index%32]
                self.assertEqual(direct[key], source[expected] if first+index//32 in live else bytes(32))

        check_bank(0, tiles, ids)
        other = art/'kane'/'armory.png'
        tables = {key: [] for key in ('cover', 'sprint', 'incline')}
        alt, parts, tables['legs'], tables['actions'] = compile_sheet(
            patches, other, art/'actors.png', manifests=art, **tables)
        check_bank(data['partnerBase'][0], alt, parts)
        for name, values in tables.items():
            key = 'partner'+name.capitalize()
            self.assertEqual(data[key], values)
        self.assertEqual(data['supportLayout'][1], (len(ids)+len(parts))//32)
        self.assertEqual(len(data['supportSplit']), 2*188)
        self.assertEqual(len(data['kaneBounds']), 4*2*188)
        for j,v in enumerate(data['zoomPairs']):
            self.assertEqual(v,17*(j&15)+4352*(j>>4))

        layout = json.loads(sheet.with_suffix('.json').read_text())
        with Image.open(sheet) as atlas:
            def cell(angle, kit, t):
                i = layout.index([angle, kit, t])
                x, y = i%8*64, i//8*64
                return atlas.crop((x,y,x+64,y+64))

            def compare(part, source, top):
                for j in range(32):
                    tile = tiles[ids[part*32+j]]
                    u, v = j%8*8, top+j//8*8
                    raw = bytes(n for b in tile for n in (b&15, b>>4))
                    self.assertEqual(raw, source.crop((u,v,u+8,v+8)).tobytes())

            # Compare the actual packed legs to the sheet independently
            # of the compiler's view order. Sprint bank zero is unarmed.
            with Image.open(art/'incline.png') as slopes:
                for index, (view, row) in enumerate(((0,0), (1,1), (5,3), (6,4), (3,2))):
                    for phase in range(8):
                        x, y = 64*phase, 64*row
                        if view!=3:
                            compare(incline[8*index+phase], slopes.crop((x,y,x+64,y+64)), 32)
                        x += 8*64
                        part = sprint[17*view]+incline[32+32*index+phase]
                        compare(part, slopes.crop((x,y,x+64,y+64)), 32)

            for kit in (1, 2, 3):
                for ready, fire, reloads in ((16, 17, (18, 22, 23)), (15, 32, (33, 34, 35))):
                    # A bright finish can already contain index 6 before firing.
                    burst = cell(22, kit, fire)
                    self.assertGreater(burst.histogram()[6], cell(22, kit, ready).histogram()[6])
                    _, top, right, _ = burst.getbbox()
                    self.assertGreater(top, 0)
                    self.assertLess(right, 64)
                    # The belt reach, lift and insertion must survive quantization
                    # as distinct silhouettes, even without color or shading.
                    masks = {cell(22, kit, t).point([0]+[255]*255, 'L').tobytes()
                             for t in reloads}
                    self.assertEqual(len(masks), 3)

            for view, angle in enumerate((22,-26,62,0,112,157,-158,-113,-68)):
                for kit in range(4):
                    compare(view*4+kit, cell(angle,kit,0), 0)
                order = range(5) if angle==22 else (0,1,6,3,8)
                for step, pose in enumerate(order if angle else (0,0,1,2,3)):
                    compare(legs[view*5+step], cell(angle,2,pose), 32)
                with Image.open(art/'sprint.png') as running:
                    y = 64*ANGLES.index(angle)
                    first = sprint[17*view]
                    for i in range(16):
                        pose = running.crop((64*i, y, 64*i+64, y+64))
                        pair = sprint[17*view+1+i]
                        compare(first+(pair&255), pose, 0)
                        compare(first+(pair>>8), pose, 32)
                        if angle==22:
                            self.assertGreater(pose.getbbox()[1], cell(angle,i//4,0).getbbox()[1])
            for kit in range(4):
                with Image.open(art/'motion.png') as motion:
                    for i in range(4):
                        pose = motion.crop((64*i,64*kit,64*i+64,64*kit+64))
                        pair = actions[18*kit+i]
                        compare(pair&255,pose,0)
                        compare(pair>>8,pose,32)
                for i,t in enumerate((11,12,19,16,17,18,20,21,22,23,32,33,34,35)):
                    if not kit and t>=15:
                        continue
                    pair = actions[18*kit+4+i]
                    if t in (19,20,21):
                        y = -4*(t-19)
                        pose = cell(22,kit,15).crop((6,y,70,y+64))
                    else:
                        pose = cell(22,kit,t)
                    compare(pair&255, pose, 0)
                    compare(pair>>8, pose if t<32 else cell(22,2,0), 32)
            # Reconstruct both halves of every cover pose, including the
            # left shoulder/standing actions taken from the original atlas.
            self.assertEqual(len(cover), 4*71)
            self.assertEqual(WALK_ANGLES, (22, -26, 62, 112, 157, -158, -113, -68))
            with Image.open(art/'cover.png') as source:
                for kit in range(4):
                    bank = cover[71*kit:71*kit+71]

                    def compare_pose(index, ref):
                        pair = bank[index]
                        compare(bank[0]+(pair&255), ref, 0)
                        compare(bank[0]+(pair>>8), ref, 32)

                    for index, (i, mirror) in enumerate(cover_layout(), 1):
                        if not cover_available(kit, i):
                            self.assertEqual(bank[index], 0)
                            continue
                        ref = source.crop((64*i, 64*kit, 64*i+64, 64*kit+64))
                        compare_pose(index, ref.transpose(Image.Transpose.FLIP_LEFT_RIGHT) if mirror else ref)
                    self.assertEqual(len(set(bank[31:63])), 32)
                    if kit:
                        for index, t in enumerate(CLOSE+(33, 34, 35), 63):
                            compare_pose(index, cell(22, kit, t).transpose(Image.Transpose.FLIP_LEFT_RIGHT))
        from tools.aim_art import all_poses
        from tools.character_poses import COMPOSED
        for kit in (1, 2, 3):
            bank = list(all_poses(COMPOSED, kit))
            self.assertEqual(len(bank), 91)
            for i, (pose, socket, eye) in enumerate(bank):
                for point in (socket, eye):
                    self.assertTrue(pose.getpixel((point & 255, point >> 8)))
                if i < 18:
                    self.assertEqual(eye, 32 | 26 << 8)
        with tempfile.TemporaryDirectory() as tmp:
            bad = Path(tmp)/sheet.name
            bad.write_bytes(sheet.read_bytes())
            bad.with_suffix('.json').write_text(json.dumps(layout))
            with Image.open(sheet) as source:
                damaged = source.copy()
            row, col = divmod(layout.index([22, 1, 0]), 8)
            damaged.putpixel((64*col, 64*row+63), 15)
            damaged.save(bad, bits=4, transparency=0)
            with self.assertRaisesRegex(ValueError, 'carry seam'):
                compile_sheet(patches, bad, art/'actors.png')
            bad.write_bytes(sheet.read_bytes())
            layout[0] = layout[-1]
            bad.with_suffix('.json').write_text(json.dumps(layout))
            with self.assertRaisesRegex(ValueError, 'duplicate'):
                compile_sheet(patches,bad,art/'actors.png')
        with self.assertRaisesRegex(ValueError, 'patches'):
            compile_sheet(patches[:-1], sheet, art/'actors.png')

    def test_street_elevations(self):
        from tools import street_props as props
        from tools.shopfront import Panel
        sprites = props.load()
        self.assertEqual(sprites["vendor"].size, (22,44))
        self.assertEqual(sprites["hiding"].size, (22,28))
        self.assertEqual(set(props.placements().faces), {"shop", "street", "market"})
        for room in props.placements().faces.values():
            for index,items in room.items():
                self.assertIn(index, range(7))
                panel=Panel()
                props.place(panel, *items)
                self.assertGreaterEqual(panel.image.getextrema()[0], 1)
                self.assertGreater(panel.image.getextrema()[1], 2)
        with self.assertRaisesRegex(ValueError, "outside elevation"):
            props.place(Panel(), ("boxes",180,120,32,36))

    def test_shop_planes(self):
        world = compile_map(PRODUCT / "maps/doorway.json")
        faces, specs, palette = read_artwork()
        banks, table = allocate_banks(*compose(faces, specs), world)
        _, table = compact_affine_map(table)
        first = max(map(len, banks[:3]))
        full = [bank + [bytes(64)]*(256-len(bank)) for bank in banks]
        with self.assertRaisesRegex(ValueError, "common tile slots"):
            shop_planes(full, table.copy(), palette, world)
        shop_planes(banks, table, palette, world)
        self.assertTrue(all(len(bank)<=256 for bank in banks))
        plan = world["render_plan"]
        dynamic = range(plan["gateBase"], plan["gateBase"]+plan["dynamicBanks"])
        for col in range(2):
            start = 40*64 + 32*col
            seen = set()
            for y in range(24):
                for x in range(32):
                    tile = table[start+y*64+x]
                    self.assertGreaterEqual(tile,first)
                    seen.add(tile)
                    for b in range(3):
                        self.assertTrue(all(i%16 and i//16 not in dynamic for i in banks[b][tile]))
            self.assertGreaterEqual(len(seen),2)
            self.assertTrue(any(banks[1][i]!=banks[2][i] for i in seen))

    def test_cover_profiles_share_silhouettes(self):
        from tools.side_art import cover_columns, cover_ink, counter_top
        for compact, size in ((False, 32), (True, 16)):
            top = counter_top(compact)
            if compact:
                self.assertEqual(len(top), size*size//2)
                top = bytes(ink for pair in top for ink in (pair & 15, pair >> 4))
                original = counter_top(False)
                self.assertEqual(top, bytes(original[y*32+x] for y in range(1,32,2)
                                            for x in range(1,32,2)))
            self.assertEqual(len(top), size*size)
            self.assertTrue(all(1 <= ink <= 15 for ink in top))
            for lo, ramp in ((0, range(12, 16)), (size//2, range(8, 12))):
                count = sum(top[y*size+x] in ramp for y in range(size)
                            for x in range(lo, lo+size//2))
                self.assertGreater(count, size*size//4)
        from tools.side_art import box_ink
        for material in ("delivery", "ice"):
            full, reduced = (box_ink(mode, material) for mode in (False, True))
            self.assertEqual((len(full), len(reduced)), (192*64, 384))
            self.assertEqual(bytes((reduced[x//2*32+y] >> (4*(x%2))) & 15
                                   for x in range(24) for y in range(32)),
                             bytes(full[x*64+y] for x in range(4, 192, 8) for y in range(1, 64, 2)))
            lid = counter_top(False, material+"-top")
            packed_lid = counter_top(True, material+"-top")
            self.assertEqual(bytes(v for pair in packed_lid for v in (pair & 15, pair >> 4)),
                             bytes(lid[y*32+x] for y in range(1,32,2) for x in range(1,32,2)))
        paint = cover_ink(False)
        packed = cover_ink(True)
        self.assertEqual(len(paint), (384+64+32)*64)
        self.assertEqual(len(packed), (96+16+8)*32//2)
        small = bytes((packed[(x//2)*32+y] >> (4*(x%2))) & 15
                      for x in range(120) for y in range(32))
        self.assertEqual(small, b"".join(cover_columns(4, 32)))
        # An unbroken roof and two level decks, shared by both targets.
        side = [40]*10 + [0]*24 + [40]*14
        end = [40]*3 + [0]*18 + [40]*3
        edge = side + end + end
        for data, height, scale in ((paint,64,4), (small,32,1)):
            for x in range(96*scale):
                self.assertEqual(data[x*height], 9 if edge[x//scale] else 10)
        self.assertTrue(all(1<=ink<=15 for ink in paint+small))
        # Both opaque counter faces follow the sedan. Check the center samples
        # independently of the packer's resize and column traversal.
        expected = bytes(paint[x*64+y] for x in range(384+2, 480, 4) for y in range(1, 64, 2))
        self.assertEqual(small[96*32:], expected)
        # The lip, kick plate and two broad produce ramps survive the reduction.
        for data, width, height in ((paint[384*64:], 64, 64), (small[96*32:], 16, 32)):
            self.assertTrue(all(ink in (6, 7) for ink in data[::height]))
            self.assertTrue(all(ink <= 3 for ink in data[height-1::height]))
            for start, ramp in ((0, range(12, 16)), (width//2, range(8, 12))):
                bay = [data[x*height+y] for x in range(start, start+width//2)
                       for y in range(height//8, height//3)]
                self.assertGreater(sum(ink in ramp for ink in bay), len(bay)//2)

    def test_near_floor_regions(self):
        world = compile_map(PRODUCT / "maps/doorway.json")
        faces, specs, palette = read_artwork()
        banks, table = allocate_banks(*compose(faces, specs), world)
        _, table = compact_affine_map(table)
        first = max(map(len, banks[:3]))
        pages, detail, graphics = shop_planes(banks, table, palette, world, detail=True)
        self.assertEqual(len(pages), 20*448)
        self.assertEqual(len(detail), 34*112)
        self.assertEqual(len(graphics),34*512)
        self.assertNotIn(0,graphics)
        from tools import shop_materials
        for page in range(34):
            for k in range(112):
                if page<24:
                    x,y = 64+4*(page%3)+k%8, 170+4*(page//3)+k//8
                else:
                    x,y = 64+k//8, 172+4*(page-24)+k%8
                tile = shop_materials.detail_tile(x,y)
                index = detail[page*112+k]-(first-8)
                self.assertEqual(index>=0,tile is not None)
                if tile:
                    offset=page*512+index*64
                    for i,value in enumerate(tile):
                        pos=i if page<24 else 8*(i%8)+i//8
                        self.assertEqual(value,graphics[offset+pos])
        self.assertTrue(set(pages).isdisjoint(detail))
        for tile in set(pages+detail):
            self.assertTrue(0 < tile < first)
            self.assertNotIn(0, banks[1][tile])
        for y in range(8, 24):
            for x in range(36, 64):
                tile = table[y*64+x]
                self.assertTrue(0 < tile < first)
                self.assertNotIn(0, banks[1][tile])
        # Check the map origin, every close quadrant and its regular footprint.
        for y in range(8):
            for x in range(14):
                k = shop_materials.pattern(12+x,44+y)
                base = table[(44+y)*64+12+x]
                self.assertEqual(bytes(banks[1][base]), shop_materials.base(k))
                for j in range(16):
                    for i in range(16):
                        tile = table[(8+2*y+j//8)*64+36+2*x+i//8]
                        self.assertEqual(banks[1][tile][8*(j%8)+i%8], shop_materials.ceramic(k)[16*j+i])
        self.assertIn(113, shop_materials.ceramic(shop_materials.pattern(18,45)))
        self.assertNotEqual(shop_materials.base(6), shop_materials.base(7))

    def test_roof_panorama(self):
        from tools.shop_sky import panorama
        world = compile_map(PRODUCT / "maps/doorway.json")
        faces, specs, palette = read_artwork()
        banks, table = allocate_banks(*compose(faces, specs), world)
        _, table = compact_affine_map(table)
        first = max(map(len, banks[:3]))
        shop_planes(banks, table, palette, world)
        sky = panorama()
        for half in range(2):
            for y in range(7):
                for x in range(56):
                    cell = (24+half*7+y)*64+x
                    tile = table[cell]
                    self.assertLess(tile, first)
                    ink = banks[1 if y<4 else 2][tile]
                    self.assertGreaterEqual(min(ink),32)
                    self.assertLess(max(ink),192)
                    u = (x*8+half*256-32)%512
                    self.assertEqual(ink, sky.crop((u,8*y,u+8,8*y+8)).tobytes())

    def test_shop_distance_shading(self):
        from tools import shop_lighting as light
        # The camera samples half-unit bins. Keep the near shoulder steady
        # and the distant end bounded even beyond the final wall.
        gain = [round(128 * light.gain(i / 2)) for i in range(65)]
        self.assertEqual(gain[:9], [128] * 9)
        self.assertEqual([gain[i] for i in (11, 16, 24, 36, 48, 64)],
                         [122, 101, 78, 64, 55, 49])
        self.assertTrue(all(a >= b for a, b in zip(gain, gain[1:])))
        self.assertEqual(light.gain(64), light.gain(32))
        # Bright cyan and warm inks mark signs and overhead lights.
        for source, ink in ((11, 67), (15, 78)):
            self.assertEqual(light.chromatic(source, 17), ink)
            self.assertEqual(light.chromatic(source, 8), ink - 5)

    def test_doorway_lighting(self):
        from tools import shop_lighting
        world = compile_map(PRODUCT / "maps/doorway.json")
        field = shop_lighting.Field(world)
        for i,width in enumerate(field.widths):
            self.assertEqual(field.transfer(i,0,width),0)
            self.assertEqual(field.transfer(i,8,0),0)
            if field.reach[i]:
                a,b=field.levels[i:i+2]
                self.assertEqual(a-field.transfer(i,0,0),b+field.transfer(i,0,0))
        for source in range(16):
            ramp = [shop_lighting.chromatic(source, s) for s in shop_lighting.STOPS]
            self.assertEqual(ramp, sorted(ramp))
            if not source:
                self.assertFalse(any(ramp))
            else:
                lo, hi = (32,56) if source < 8 else (57,67) if source < 12 else (68,78)
                self.assertTrue(lo <= min(ramp) <= max(ramp) <= hi)

        world["render_plan"]["lighting"]["doorwayReach"] = [0, 0]
        disabled = shop_lighting.Field(world)
        for i in range(2):
            self.assertEqual(disabled.transfer(i, 0, 0), 0)
            self.assertEqual(disabled.transfer(i, -1, 0), 0)
        manifest = json.loads((PRODUCT / "maps/surfaces.json").read_text())
        for invalid in ([True, 2], [7, 8], [1, -1], [5], "75"):
            manifest["lighting"]["doorwayReach"] = invalid
            with self.assertRaisesRegex(ValueError, "doorwayReach"):
                profile_data(manifest, [])

    def test_shop_sign_is_confined_to_the_lintel(self):
        world = compile_map(PRODUCT / "maps/doorway.json")
        self.assertEqual([t["id"] for t in world["map_things"]],
                         ["Lookout", "Mechanic", "Chief", "Runner"])
        self.assertEqual(len(world["sprite_patches"]), 33)
        tiles, data = compose(*read_artwork()[:2])
        banks, table = allocate_banks(tiles, data, world)
        cycle = world["render_plan"]["lighting"]["cycle"]
        self.assertEqual(cycle["tics"], [5, 7, 12])
        self.assertEqual(cycle["rect"], [30, 42, 36, 15])
        marked = set()
        for cell, tile in enumerate(table[:128*8]):
            for i, color in enumerate(banks[0][tile]):
                if color == cycle["index"]:
                    marked.add((cell%128*8+i%8, cell//128*8+i//8))
        self.assertTrue(marked)
        self.assertTrue(all(30 <= x < 66 and 42 <= y < 57 for x, y in marked))
        for field, invalid in [("index", 48), ("index", 0), ("rect", [30, 64, 36, 15]),
                               ("marker", 0), ("material", "missing"), ("tics", [1, 1, 254]),
                               ("colors", [0, 1, 32768])]:
            old = cycle[field]
            cycle[field] = invalid
            with self.subTest(field=field), self.assertRaises(ValueError):
                allocate_banks(tiles, data, world)
            cycle[field] = old

    def test_checked_in_generation_is_deterministic(self):
        compiled = compile_map(PRODUCT / "maps/doorway.json")
        expected_json = json.loads((PRODUCT / "game/generated/doorway.json").read_text())
        self.assertEqual(compiled, expected_json)
        expected_header = (PRODUCT / "game/generated/doorway_map.gen.hpp").read_text()
        self.assertEqual(emit_header(compiled, "doorway"), expected_header)


if __name__ == "__main__":
    unittest.main()
