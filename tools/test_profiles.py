"""Build disposable Tiled profiles, including their indexed artwork and C++ headers."""

import json
import shutil
import subprocess
import sys
import tempfile
import unittest
from pathlib import Path

from PIL import Image

from tools import generate_demo_assets as gen
from tools.compile_map import compile_level, emit_header, MapError
from tools.test_compile_map import objects, prop

CASTLE = gen.ROOT / "tests/fixtures/castle"
ART = CASTLE / "gfx/lava-castle"


def props(**kw):
    return [prop(k, v) for k, v in kw.items()]


def fixture(root, count, joined=False, density=4, long=False):
    widths = (64, 96) if joined else (96, 64)
    if long:
        widths = (24, 24) if count > 8 else (32, 32)
    zones, lines, sides, things, faces = [], [], [], [], []
    sheet = Image.new("P", (256, count * 64), 1)
    sheet.putpalette([v for i in range(256) for v in (i * 93 % 256, i * 51 % 256, i * 37 % 256)])
    lighting = dict(
        backdropRGB555=123,
        nearBoost=3,
        horizontalBoost=1,
        farSixteenths=12,
        fadeDistance=8,
        wallLevels=[2, 4, 8, 12, 24],
        accentIndices=[2],
        accentMinimum=7,
        shadowWeight=7,
    )
    layers = [
        dict(
            name=f"x{i}",
            properties=props(x_offset=-w / (2 * density), x_width=w / density, texels_per_unit=density),
        )
        for i, w in enumerate(widths[:count])
    ]
    depths = [3, 15, 31, 48, 61, 77]
    floors, tops = [-5, -6, -4, -5, -6, -5], [6, 7, 8, 7, 6, 8]

    if long:
        depths = [3 + i * 16 for i in range(count + 1)]
        floors = [-5] + [3 if (i // 3) % 2 else -5 for i in range(count)]
        tops = [f + 10 for f in floors]

    def point(i, heights):
        return dict(x=depths[i], y=-heights[i])

    for i in range(count):
        name = f"vault{i}"
        layer = f"x{i % 2}"
        walls = [name + "east", name + "west"]
        w, y = widths[i % 2], i * 64
        for j, kind in enumerate(("gate", "floor", "ceiling")):
            if long:
                u, v = i * w, 64 * j
            elif not j:
                u, v = (416, 320, 208, 112, 0)[i], 0
            else:
                v = 64 * (1 + i // 3)
                u = sum(widths[k % 2] * 2 for k in range(3 * (i // 3), i)) + (w if j == 1 else 0)
            faces.append(
                dict(
                    id=name + kind,
                    sheet="source.png",
                    kind=kind,
                    rect=[0 if not j else 128, y, w, 64],
                    atlas=[u, v],
                )
            )
        for k, wall in enumerate(walls):
            faces.append(dict(id=wall, sheet="source.png", kind="side", rect=[128 + k * 64, y, 64, 64]))
        sheet.paste(i % 8 + 2, (0, y, w, y + 64))
        sheet.paste(10 - i % 8, (128, y, 256, y + 64))
        # Distinguish both axes and the handedness of the elevation.
        for x in range(128):
            for v in range(64):
                if (x % 64) // 8 in (1, 4) and v // 8 in (2, 3, 6):
                    sheet.putpixel((128 + x, y + v), 12 + x // 64)
        if i + 1 < count:
            gap = 64 if joined and i == 1 else 32
            height = 40 if i == 0 else 32
            if long:
                gap, height = w - 16, 16
            sheet.paste(0, ((w - gap) // 2, y + 64 - height, (w + gap) // 2, y + 64))
        polygon = [point(i, floors), point(i, tops), point(i + 1, tops), point(i + 1, floors)]
        p = props(
            layer0=layer, left_wall=walls[i % 2], right_wall=walls[1 - i % 2], light_level=8 + i * 3
        )
        if long:
            p = props(
                layer0=layer,
                left_wall="vault0east",
                right_wall="vault0west",
                light_level=8 + (i % 2) * 3,
            )
        if count > 1:
            p += props(layer1=f"x{1 - i % 2}")
        zones.append(dict(name=name, x=0, y=0, polygon=polygon, properties=p))

        def edge(label, a, b, kind, **extra):
            lines.append(
                dict(
                    name=label,
                    x=0,
                    y=0,
                    polyline=[polygon[a], polygon[b]],
                    properties=props(front_sector=name, **extra),
                )
            )
            side(label, kind)

        def side(label, kind, back=False, first=0):
            sides.append(
                dict(
                    properties=props(
                        linedef=label,
                        side="back" if back else "front",
                        layer=layer,
                        material=name + kind,
                        texture_v0=first,
                        texture_v1=64,
                    )
                )
            )

        if i:
            side(f"exit{i - 1}", "gate", True)
        else:
            lines.append(
                dict(name="rear", x=0, y=0, polyline=polygon[1::-1], properties=props(front_sector=name))
            )
            side("rear", "gate", first=56)
        edge(name + "base", 0, 3, "floor")
        edge(name + "roof", 2, 1, "ceiling")
        edge(f"exit{i}", 3, 2, "gate", **(dict(back_sector=f"vault{i + 1}") if i + 1 < count else {}))
        things.append(
            dict(
                name=name + "prop",
                x=depths[i + 1] - 2,
                y=-floors[i + 1] - 5 if long else 0,
                properties=props(type="urn", x=0, angle_deg=0),
            )
        )

    sheet.save(root / "source.png", transparency=0)
    probes = [
        dict(
            name=f"probe{i}{j}",
            x=depths[i + 1] + 2 * j - 1,
            y=-floors[i + 1] - 1 if long else 0,
            properties=props(
                x=0,
                expect_sector=f"vault{i + j}",
                connection_linedef=f"exit{i}",
                connection_side=("front", "back")[j],
            ),
        )
        for i in range(count - 1)
        for j in range(2)
    ]
    spawn = dict(x=6, y=0, properties=props(x=0, pitch_deg=0, fov_deg=60))
    doc = dict(
        properties=props(asset_map="assets.json"),
        layers=[
            objects("affine-layers", layers),
            objects("sectors", zones[::-1]),
            objects("linedefs", lines),
            objects("sidedefs", sides),
            objects("spawns", [spawn]),
            objects("things", things),
            objects("camera-probes", probes),
        ],
    )
    return doc, dict(lighting=lighting, faces=faces[::-1])


def camera_fixture(root):
    """Two successive right turns through different openings, with shop actors."""
    doc, spec = fixture(root, 3)
    shop = json.loads((gen.ROOT / "maps/doorway.json").read_text())
    path = {k:v for k,v in shop["camera_paths"][0].items() if k not in ("duration","exposure","side_opening")}
    doc["camera_paths"] = [
        dict(path, direction="right", gate="exit0", anchors=[9, 17], travel=[13, 19], height=[0.25, 1.75]),
        dict(path, direction="right", gate="exit1", anchors=[17, 32], travel=[19, 33], height=[0.25, 1.75])]
    # The fixture shares vertex objects between linedefs and sector polygons.
    for sector in doc["layers"][1]["objects"]:
        for v in sector["polygon"]:
            v["y"] = 3 if v["y"] > 0 else -7
    things = next(layer for layer in shop["layers"] if layer["name"] == "things")
    for actor, z in zip(things["objects"], (11, 42, 45, 7)):
        actor["x"] = z
    doc["layers"][5] = things
    # Retain the encounter's two trigger names on the corresponding floors.
    for i, name in enumerate(("Arcade-bed1", "Gallery-bed1")):
        key = f"vault{i}base"
        next(line for line in doc["layers"][2]["objects"] if line["name"] == key)["name"] = name
        for side in doc["layers"][3]["objects"]:
            for prop in side["properties"]:
                if prop["name"] == "linedef" and prop["value"] == key:
                    prop["value"] = name
    return doc, spec


def dense(root, *, spread=False):
    """Eight vaults with indexed product artwork and a full actor pool."""
    doc, spec = fixture(root, 8, long=True, density=2)
    # A deep entrance hall gives the same crowd both distant and close views.
    doc = json.loads(json.dumps(doc))
    for layer in doc["layers"]:
        for obj in layer["objects"]:
            for point in obj.get("polygon", obj.get("polyline", [obj])):
                if point.get("x", 0) > 6:
                    point["x"] += 32
    faces, _, colors = gen.artwork(json.loads((CASTLE / "maps/surfaces.json").read_text()), ART)
    sheet = Image.new("P", (256, 512))
    sheet.putpalette([channel for color in colors for channel in color])
    for face in spec["faces"]:
        kind = face["kind"]
        if kind in ("floor", "ceiling"):
            face["rect"][0] = 32 if kind == "floor" else 64
    for zone in doc["layers"][1]["objects"]:
        i = int(zone["name"][5:])
        for p in zone["properties"]:
            if p["name"] in ("left_wall", "right_wall"):
                p["value"] = p["value"].replace("vault0", f"vault{i % 4}")
        y = 64 * i
        for x, kind in enumerate(("d-gate", "a-floor", "a-ceiling")):
            sheet.paste(faces[kind].crop((0, 0, 32, 64)), (32 * x, y))
        if i < 7:
            sheet.paste(0, (8, y + 48, 24, y + 64))
        for x, side in enumerate(("left", "right")):
            sheet.paste(faces["abcd"[i % 4] + "-" + side], (128 + x * 64, y))
    sheet.save(root / "source.png", transparency=0)
    things = doc["layers"][5]["objects"]
    things.clear()
    types = ("sentry", "brazier", "wraith", "urn", "beacon")
    for i in range(32):
        room = 0 if i < 16 else 1 + (i - 16) % 7
        x = i - 7.5 if not room else (i % 3 - 1) * 2
        if spread:
            room = i // 4
            x = (i % 4 - 1.5) * 4
        floor = 3 if (room // 3) % 2 else -5
        things.append(
            dict(
                name=f"actor{i}", x=49 + 16 * room, y=-floor - 1,
                properties=props(type=types[i % len(types)], x=x, angle_deg=0),
            )
        )
    return doc, spec


def fork(root):
    """Two vertically stacked arms of equal length and a common exit room."""
    doc, spec = fixture(root, 4, long=True)
    layers, zones, lines, sides, spawn, things, probes = [g["objects"] for g in doc["layers"]]
    zones.clear()
    lines.clear()
    sides.clear()
    things.clear()
    probes.clear()
    sheet = Image.open(root / "source.png")
    for i in range(3):
        sheet.paste(0, (8, 64 * i + 16, 24, 64 * i + 64))
    sheet.paste(11, (128, 64, 256, 128))
    sheet.paste(13, (128, 128, 256, 192))
    sheet.save(root / "source.png", transparency=0)
    extra = next(f for f in spec["faces"] if f["id"] == "vault0gate")
    spec["faces"].append(dict(extra, id="upper", atlas=[128, 0]))

    def point(z, y):
        return dict(x=z, y=-y)

    for i, (z0, z1, low, high, material_layer) in enumerate(
        [(3, 19, -10, 10, 0), (19, 35, -10, 0, 1), (19, 35, 0, 10, 1), (35, 51, -10, 10, 0)]
    ):
        name = f"vault{i}"
        layer = f"x{material_layer}"
        p = props(
            layer0=layer,
            layer1=f"x{1 - material_layer}",
            light_level=12,
            left_wall=name + "east",
            right_wall=name + "west",
        )
        polygon = [point(z0, low)]
        if i == 3:
            polygon.append(point(z0, 0))
        polygon.extend([point(z0, high), point(z1, high)])
        if not i:
            polygon.append(point(z1, 0))
        polygon.append(point(z1, low))
        zones.append(dict(name=name, x=0, y=0, polygon=polygon, properties=p))
        things.append(
            dict(
                name=name + "prop", x=z1 - 6, y=-low - 1, properties=props(type="urn", x=0, angle_deg=0)
            )
        )

        def side(label, material, back=False, first=0):
            sides.append(
                dict(
                    properties=props(
                        linedef=label,
                        side="back" if back else "front",
                        layer=layer,
                        material=material,
                        texture_v0=first,
                        texture_v1=64,
                    )
                )
            )

        def edge(label, a, b, material, child=None, first=0):
            extra = {} if child is None else dict(back_sector=f"vault{child}")
            lines.append(
                dict(name=label, x=0, y=0, polyline=[a, b], properties=props(front_sector=name, **extra))
            )
            side(label, material, first=first)
            if child is not None:
                for j, who in enumerate((i, child)):
                    probes.append(
                        dict(
                            name=f"{label}-{j}",
                            x=z1 + 2 * j - 1,
                            y=a["y"] - 1,
                            properties=props(
                                x=0,
                                expect_sector=f"vault{who}",
                                connection_linedef=label,
                                connection_side=("front", "back")[j],
                            ),
                        )
                    )

        gate = name + "gate"
        edge(name + "floor", point(z0, low), point(z1, low), name + "floor")
        edge(name + "ceil", point(z1, high), point(z0, high), name + "ceiling")
        if not i:
            edge("rear", point(z0, high), point(z0, low), gate, first=56)
            edge("a", point(z1, low), point(z1, 0), gate, 1)
            edge("b", point(z1, 0), point(z1, high), "upper", 2)
        elif i != 3:
            side("ab"[i - 1], gate, True)
            edge("cd"[i - 1], point(z1, low), point(z1, high), gate, 3)
        else:
            side("c", gate, True)
            side("d", gate, True)
            edge("end", point(z1, low), point(z1, high), gate)
    zones.reverse()
    return doc, spec


def camera_fork(root):
    """Two turns per arm feed a common final bend."""
    doc, spec = fork(root)
    shop = json.loads((gen.ROOT / "maps/doorway.json").read_text())
    turn = dict({k:v for k,v in shop["camera_paths"][0].items() if k not in ("duration","exposure","side_opening")}, height=[3, 6], lane=[-2, 2])
    doc["camera_paths"] = [
        dict(turn, gate="a", direction="left", anchors=[6,22], travel=[10,26]),
        dict(turn, gate="b", direction="right", anchors=[6,22], travel=[10,26]),
        dict(turn, gate="c", direction="right", anchors=[22,36], travel=[26,42]),
        dict(turn, gate="d", direction="left", anchors=[22,36], travel=[26,42]),
        dict(turn, room="vault3", direction="right", anchors=[36,43], travel=[42,46])]
    del doc["camera_paths"][-1]["gate"]
    things = next(layer for layer in shop["layers"] if layer["name"] == "things")
    for actor, z, y in zip(things["objects"], (8,31,33,7), (10,10,-0.125,10)):
        actor.update(x=z, y=y)
    doc["layers"][5] = things
    return doc, spec


def fork_stage(root):
    """Create a self-contained Stage Designer example without touching Doorway."""
    root.mkdir(parents=True)
    doc, spec = camera_fork(root)
    actors = json.loads((gen.ROOT / "maps/actors.json").read_text())
    actors["properties"] = props(obj_image="cast.png")
    shutil.copyfile(gen.ROOT / "gfx/lava-castle/actors.png", root / "cast.png")
    for name, data in (("map", doc), ("surfaces", spec), ("actors", actors)):
        (root / (name+".json")).write_text(json.dumps(data, indent=2)+"\n")


def recessed_fork(root):
    # One live chamber before the split forces both arms to be software
    # views and the shared chamber to be the fourth visible depth.
    doc, spec = fork(root)
    _, zones, lines, sides, spawn, _, probes = [g["objects"] for g in doc["layers"]]
    spec["faces"].extend(
        dict(f, id="entry" + f["kind"], atlas=[160, f["atlas"][1]])
        for f in list(spec["faces"])
        if f["id"].startswith("vault0") and "atlas" in f
    )
    polygon = [dict(x=z, y=y) for z, y in ((-13, 10), (-13, -10), (3, -10), (3, 10))]
    zones.append(
        dict(
            name="entry",
            x=0,
            y=0,
            polygon=polygon,
            properties=props(
                layer0="x1", layer1="x0", left_wall="vault0east", right_wall="vault0west", light_level=12
            ),
        )
    )
    shared = next(line for line in lines if line["name"] == "rear")
    shared["polyline"].reverse()
    shared["properties"] = props(front_sector="entry", back_sector="vault0")
    for side in sides:
        if side["properties"][0]["value"] == "rear":
            side["properties"][1]["value"] = "back"
    for i, kind in enumerate(("gate", "ceiling", "gate", "floor")):
        name = "rear" if i == 2 else f"entry{i}"
        if i != 2:
            lines.append(
                dict(
                    name=name,
                    x=0,
                    y=0,
                    polyline=[polygon[(i + 1) % 4], polygon[i]],
                    properties=props(front_sector="entry"),
                )
            )
        sides.append(
            dict(
                properties=props(
                    linedef=name,
                    layer="x1",
                    material="entry" + kind,
                    side="front",
                    texture_v0=56 if i == 0 else 0,
                    texture_v1=64,
                )
            )
        )
    for j, side in enumerate(("front", "back")):
        probes.append(
            dict(
                name="entry-" + side,
                x=2 + 2 * j,
                y=2,
                properties=props(
                    x=0,
                    expect_sector="vault0" if j else "entry",
                    connection_linedef="rear",
                    connection_side=side,
                ),
            )
        )
    spawn[0].update(x=-10, y=2)
    return doc, spec


def wide(root, count):
    doc, spec = fixture(root, count, count == 3)
    img = Image.open(root / "source.png")
    center = 32 if count == 3 else 48
    img.paste(2, (0, 0, center * 2, 64))
    img.paste(0, (center - 8, 24, center + 8, 64))
    if count == 4:
        img.paste(0, (16, 160, 80, 192))
    for side in range(2):
        for y in range(64):
            for x in range(64):
                img.putpixel(
                    (128 + 64 * side + x, 64 * (count - 1) + y), 10 + 2 * side + ((x // 4 + y // 8) % 2)
                )
    img.save(root / "source.png", transparency=0)
    return doc, spec


def rails(root):
    """Two differently marked treads and a ramp, independent of the Sump assets."""
    doc, spec = fixture(root, 1)
    _, rooms, lines, sides, _, things, _ = [g["objects"] for g in doc["layers"]]
    path = [(3, 5), (6, 5), (6, 3), (7, 3), (7, 5), (10, 5), (10, 4), (11, 4),
            (11, 5), (12, 5), (15, 6)]
    points = [dict(x=x, y=y) for x, y in path]
    rooms[0]["polygon"][3:] = points[:0:-1]
    lines[1]["polyline"] = points[:2]
    for i, (a, b) in enumerate(zip(points[1:], points[2:]), 1):
        key = f"bed{i}"
        use = {2: dict(cover="near", vault="both"), 6: dict(cover="far", vault="near")}.get(i, {})
        lines.append(dict(name=key, x=0, y=0, polyline=[a, b],
                          properties=props(front_sector="vault0", **use)))
        kind = "gate" if a["x"] == b["x"] else "floor"
        sides.append(dict(properties=props(linedef=key, side="front", layer="x0",
                                           material="vault0"+kind, texture_v0=0, texture_v1=64)))
    things.insert(0, dict(name="walker", x=5.25, y=5, properties=props(type="urn", x=0)))
    return doc, spec


def riser(root):
    doc = json.loads((CASTLE / "maps/doorway.json").read_text())
    doc["properties"] = props(asset_map="assets.json")
    spec = json.loads((CASTLE / "maps/surfaces.json").read_text())
    for sheet in ("walls.png", "flats.png"):
        shutil.copy(ART / sheet, root / sheet)
    spec["faces"].append(
        dict(id="riser", kind="gate", sheet="walls.png", rect=[128, 0, 64, 64], atlas=[64, 0])
    )
    for group in doc["layers"]:
        if group["name"] == "things":
            group["objects"] = [
                dict(
                    name="outer",
                    x=5,
                    y=0,
                    properties=props(x=6, velocity_x=0.03125, type="sentry", angle_deg=180),
                )
            ]
        if group["name"] == "sidedefs":
            for face in group["objects"]:
                fields = {p["name"]: p for p in face["properties"]}
                if fields["linedef"]["value"] == "a-sill":
                    fields["material"]["value"] = "riser"
                    fields["texture_v0"]["value"] = 0
    return doc, spec


def build(root, doc, manifest, *, actors=CASTLE):
    surfaces, mats, colors = gen.artwork(manifest, root)
    tiles, data = gen.compose(surfaces, mats)
    assets = json.loads((actors / "maps/actors.json").read_text())
    assets["properties"] = props(obj_image=str(actors / "gfx/lava-castle/actors.png"))
    assets["render_profile"] = gen.profile_data(manifest, surfaces)
    assets["layers"][:0] = [
        dict(type="tilelayer", name="affine-map", width=128, height=128, data=data),
        objects("materials", mats),
    ]
    (root / "assets.json").write_text(json.dumps(assets))
    (root / "map.json").write_text(json.dumps(doc))
    world, asset_data = compile_level(root / "map.json")
    banks, table = gen.allocate_banks(tiles, asset_data["tilemap"], world)
    gen.allocate_portal_tiles(world, banks, table, surfaces)
    out = root / "game/generated"
    out.mkdir(parents=True, exist_ok=True)
    gen.write_header(
        banks,
        table,
        colors,
        *gen.load_obj_assets(asset_data),
        surfaces,
        world,
        output=out / "demo_assets.gen.hpp",
    )
    (out / "doorway_map.gen.hpp").write_text(emit_header(world, "doorway"))
    return world


class Profiles(unittest.TestCase):
    def setUp(self):
        temp = tempfile.TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name)

    def test_cover(self):
        doc, spec = rails(self.root)
        uses = build(self.root, doc, spec)["covers"]
        self.assertEqual([(c["cover"], c["vault"]) for c in uses], [(1, 3), (2, 1)])
        tread = next(l for l in doc["layers"][2]["objects"] if l["name"] == "bed2")
        tread["properties"].append(prop("landing", 0.0001))
        with self.assertRaisesRegex(MapError, "cover distance"):
            build(self.root, doc, spec)

    def test_three_room_camera(self):
        route = build(self.root, *camera_fixture(self.root), actors=gen.ROOT)["camera_paths"]
        self.assertEqual([p["rooms"] for p in route], [[0, 1], [1, 2]])
        self.assertEqual([p["image"] for p in route], [0, 1])

    def test_camera_fork(self):
        from .camera_path import compile_route
        doc, spec = camera_fork(self.root)
        world = build(self.root, doc, spec, actors=gen.ROOT)
        self.assertEqual([w["indices"] for w in world["camera_routes"]], [[0,2,4], [1,3,4]])
        self.assertEqual([(p["image"],p["exit_image"]) for p in world["camera_paths"]],
                         [(0,1),(0,2),(1,3),(2,3),(3,4)])
        source = doc["camera_paths"]
        for i, change in [(0,dict(anchors=[5,22])), (1,dict(lane=[3,5])),
                          (2,dict(anchors=[22,37])), (3,dict(direction="right")),
                          (3,dict(travel=[25,41])), (4,dict(height=[7,8]))]:
            modified = source.copy()
            modified[i] = dict(source[i], **change)
            with self.subTest(change=change), self.assertRaises(ValueError):
                compile_route(dict(camera_paths=modified), world)
        with self.assertRaises(ValueError):
            compile_route(dict(camera_paths=source[1:]), world)
        with self.assertRaisesRegex(ValueError, "headings disagree"):
            compile_route(dict(camera_paths=source[:2]), world)

    def test_routes(self):
        for n, joined, density in CASES:
            with self.subTest(rooms=n, joined=joined):
                w = build(self.root, *fixture(self.root, n, joined, density))
                plan = w["render_plan"]
                self.assertEqual([s["id"] for s in w["sectors"]], [f"vault{i}" for i in range(n)])
                self.assertEqual([v["destination"] for v in w["portal_views"]], list(range(2, n)))
                self.assertEqual(len(plan["copies"]), 3 * max(n - 2, 0) + 2 * int(joined))
                if joined:
                    margins = [c for c in plan["copies"] if c["transpose"]]
                    self.assertEqual([c["width"] for c in margins], [16, 16])
                    self.assertEqual(margins[1]["offset"] - margins[0]["offset"], 16 * 64)
                self.assertEqual(plan["joined"], [1, 2] if joined else [])
                self.assertEqual(plan["rooms"][0]["half"], (64 if joined else 96) * 128 // density)
                self.assertEqual(plan["palette"][plan["gateBase"]], 11)
                if n > 1:
                    self.assertEqual(w["openings"][0]["top"], (13 * 5 - 48) * 32)

    def test_overfull_flat_bank(self):
        doc, spec = fixture(self.root, 4)
        sheet = Image.open(self.root / "source.png")
        for i in range(4):
            for tile in range(45):
                x, y = 128 + (tile % 8) * 8, i * 64 + tile // 8 * 8
                sheet.putpixel((x, y), tile % 15 + 1)
                sheet.putpixel((x + 1, y), tile // 15 + 1)
        sheet.save(self.root / "source.png", transparency=0)
        world = build(self.root, doc, spec)
        self.assertTrue(world["analysis"]["repacked_flats"])
        for face, side in zip(world["render_surfaces"], world["sidedefs"]):
            mat = world["materials"][side["material"]]
            self.assertEqual((face["material_u0"], face["material_v0"]), (mat["u0"], mat["v0"]))

    def test_stream_slots(self):
        plan = build(self.root, *fixture(self.root, 16, long=True))["render_plan"]
        self.assertLess(plan["streamSlots"], 14)
        for root in range(16):
            visible = {r["destination"] for r in plan["visibility"]["routes"]
                       if r["root"] == root and len(r["path"]) >= 2}
            self.assertEqual(len(visible), len({plan["rooms"][i]["slot"] for i in visible}))

    def test_patrol(self):
        doc, spec = riser(self.root)
        w = build(self.root, doc, spec)
        self.assertEqual(w["map_things"][0]["patrol_half_q8"], 0)
        things = next(g for g in doc["layers"] if g["name"] == "things")
        things["objects"][0]["properties"] += props(patrol_half_width=4)
        with self.assertRaisesRegex(MapError, "outside lateral"):
            build(self.root, doc, spec)

    def test_visibility_envelope(self):
        from tools.visibility import sightline

        self.assertTrue(sightline([(1, 1, 2), (2, 2, 2), (3, 3, 4)]))
        self.assertFalse(sightline([(1, 1, 2), (2, 6, 7), (3, 3, 4)]))
        with self.assertRaisesRegex(ValueError, "advance"):
            sightline([(1, 1, 2), (1, 2, 3)])

    def test_split_and_merge(self):
        world = build(self.root, *fork(self.root))
        plan = world["render_plan"]
        paths = [
            r["path"] for r in plan["visibility"]["routes"] if r["root"] == 0 and r["destination"] == 3
        ]
        self.assertEqual(len(paths), 2)
        self.assertEqual(plan["pageTiles"], 24)
        self.assertEqual([v["base"] for v in world["portal_views"]], [0, 12])
        doc, manifest = fork(self.root)
        for p in doc["layers"][1]["objects"][1]["properties"]:
            if p["name"] == "light_level":
                p["value"] = 20
        with self.assertRaisesRegex(MapError, "sibling walls"):
            build(self.root, doc, manifest)

    def test_recessed_fork(self):
        w = build(self.root, *recessed_fork(self.root))
        self.assertEqual(w["analysis"]["max_visible_depth"], 4)
        self.assertEqual(w["analysis"]["writable_tiles"], 24)
        self.assertEqual(len(w["portal_views"]), 4)
        self.assertEqual(
            len([r for r in w["render_plan"]["visibility"]["routes"] if len(r["path"]) == 3]), 2
        )

    def test_long_routes(self):
        for count in (5, 8, 16):
            world = build(self.root, *fixture(self.root, count, long=True))
            self.assertEqual(world["analysis"]["max_visible_depth"], 4)
            self.assertGreater(world["analysis"]["blocked_paths"], 0)
            self.assertEqual(world["analysis"]["writable_tiles"], 2 if count == 16 else 4)
            self.assertEqual(len(world["portal_views"]), count - 2)

    def test_16_sector_field(self):
        from tools.render_plan import compile_profile

        doc, spec = fixture(self.root, 16, long=True)
        world = build(self.root, doc, spec)
        world["sectors"].append(world["sectors"][-1])
        with self.assertRaisesRegex(ValueError, "four-bit"):
            compile_profile(world, {"profile": {"kinds": {}}}, [], {})

    def test_joint_aperture_budget(self):
        from tools.graph_plan import specialize_graph

        world = build(self.root, *fork(self.root))
        for edge in (2, 3):
            world["render_plan"]["holes"][edge] = [0, 40, 0, 48]
        world["portal_views"].clear()
        with self.assertRaisesRegex(ValueError, "simultaneous"):
            specialize_graph(world)

    def test_depth_limit(self):
        with self.assertRaisesRegex(MapError, "fifth room"):
            build(self.root, *fixture(self.root, 5))

    def test_unaligned_reduction(self):
        doc, manifest = fixture(self.root, 4)
        gate = next(f for f in manifest["faces"] if f["id"] == "vault1gate")
        gate["atlas"] = [328, 0]
        plan = build(self.root, doc, manifest)["render_plan"]
        self.assertFalse(any(plan["layouts"]["reduced"]))
        self.assertEqual(plan["layouts"]["full"][0], 344)

    def test_repeated_elevations(self):
        doc, manifest = fixture(self.root, 4)
        for zone in doc["layers"][1]["objects"]:
            for field in zone["properties"]:
                if field["name"] in ("left_wall", "right_wall"):
                    field["value"] = "vault0east"
        plan = build(self.root, doc, manifest)["render_plan"]
        self.assertEqual(plan["elevations"], [plan["elevations"][0]] * 4)
        self.assertEqual(plan["sideBytes"], 20480)
        self.assertEqual(min(c["offset"] for c in plan["copies"]), 20480)

    def test_missing_wall(self):
        doc, manifest = fixture(self.root, 2)
        doc["layers"][1]["objects"][0]["properties"][1]["value"] = "unknown"
        with self.assertRaisesRegex(MapError, "missing side elevation"):
            build(self.root, doc, manifest)

    def test_offset_layer(self):
        doc, manifest = fixture(self.root, 2)
        doc["layers"][0]["objects"][0]["properties"][0]["value"] = -10
        with self.assertRaisesRegex(MapError, "centered"):
            build(self.root, doc, manifest)

    def test_oversize_aperture(self):
        doc, manifest = fixture(self.root, 4, True)
        img = Image.open(self.root / "source.png")
        img.paste(0, (16, 72, 80, 128))
        img.save(self.root / "source.png", transparency=0)
        with self.assertRaisesRegex(MapError, "48 writable"):
            build(self.root, doc, manifest)

    def test_too_deep_for_fixed_point(self):
        doc, manifest = fixture(self.root, 3)
        doc = json.loads(json.dumps(doc))  # Break shared polygon and line endpoint references.

        # Compress the live rear room. Its view would magnify a tiny
        # depth interval across the whole terminal chamber.
        def remap(z):
            return 15 + (z - 15) / 8 if 15 < z <= 31 else z

        for group in doc["layers"]:
            for obj in group["objects"]:
                for point in obj.get("polygon", obj.get("polyline", [obj])):
                    if "x" in point:
                        point["x"] = remap(point["x"])
        with self.assertRaisesRegex(MapError, "fixed-point"):
            build(self.root, doc, manifest)

    def test_ramp(self):
        doc, manifest = fixture(self.root, 1)
        manifest["lighting"]["wallLevels"] = [20, 4]
        with self.assertRaisesRegex(ValueError, "wall levels"):
            build(self.root, doc, manifest)

    def test_bad_layout(self):
        doc, manifest = fixture(self.root, 2)
        gates = [f for f in manifest["faces"] if f["kind"] == "gate"]
        gates[0]["atlas"] = gates[1]["atlas"]
        with self.assertRaisesRegex(ValueError, "overlapping"):
            build(self.root, doc, manifest)

    def test_bad_mask(self):
        doc, manifest = fixture(self.root, 2)
        img = Image.open(self.root / "source.png")
        img.putpixel((40, 40), 1)
        img.save(self.root / "source.png", transparency=0)
        with self.assertRaisesRegex(ValueError, "aperture"):
            build(self.root, doc, manifest)


CASES = [(1, False, 4), (2, False, 8), (3, False, 2), (4, False, 4), (4, True, 4)]

if __name__ == "__main__":
    if sys.argv[1:2] == ["--fork-stage"]:
        fork_stage(Path(sys.argv[2]))
    elif "--render" in sys.argv:
        extended = [(8, False, -2), (16, False, 4), (8, False, 4), (4, False, -1), (5, False, -1)]
        cases = CASES + [(1, False, -3), (0, False, 4), (3, False, 0), (4, False, 0)]
        for count, joined, density in ([] if "--graph" in sys.argv else cases) + extended:
            with tempfile.TemporaryDirectory() as folder:
                root = Path(folder)
                if density == -3:
                    source = rails(root)
                elif density == -2:
                    source = dense(root)
                elif density < 0:
                    source = fork(root) if count == 4 else recessed_fork(root)
                elif not count:
                    source = riser(root)
                elif not density:
                    source = wide(root, count)
                else:
                    source = fixture(root, count, joined, density, long=count > 4)
                build(root, *source)
                sources = Path("game/core.sources").read_text().split()
                subprocess.run(
                    [
                        "g++",
                        "-std=c++17",
                        "-O1",
                        "-fno-strict-aliasing",
                        "-DSYS_SDL",
                        "-fsanitize=address,undefined",
                        "-fno-sanitize-recover=all",
                        "-no-pie",
                        "-I" + folder,
                        "-I.",
                        f"-DEXPECTED={count}",
                        f"-DWIDE={int(not density)}",
                        f"-DDENSE={int(density == -2)}",
                        "tests/profile_probe.cpp",
                        "game/render/SoftwareRenderer.cpp",
                        *sources,
                        "-o",
                        folder + "/probe",
                    ],
                    check=True,
                )
                subprocess.run([folder + "/probe"], check=True)
    else:
        unittest.main()
