"""Stage handles are the undoable state. Meshes and compiled frames are derived."""
import copy
import json
import re
from collections import defaultdict

import bpy

from . import camera
from ..compile_map import Q, layer_by_name, object_name, properties as props, world_point

POINTS = ("things", "spawns", "camera-probes")
MOTION = ("velocity_x", "velocity_y", "velocity_z")


def layer(doc, name):
    return layer_by_name(doc, name).get("objects", [])


def identity(record):
    return object_name(record, props(record))


def point(row, pt):
    # Share vertices exactly when the compiler does, even with Tiled offsets.
    y, z = world_point(row, pt)
    return z / Q, y / Q


def markers(doc, group):
    rows = layer(doc, group)
    names = [props(row).get("id", row.get("name")) for row in rows]
    for i, (name, row) in enumerate(zip(names, rows)):
        if not name or names.count(name) > 1:
            name = f"{group} #{i+1}"
            while name in names:
                name += "#"
        yield name, row


def put(record, name, value):
    for field in record.get("properties", []):
        if field["name"] == name:
            if field["value"] != value:
                field["value"] = value
            return
    if value != (60 if name == "fov_deg" else 0):
        record.setdefault("properties", []).append(dict(name=name, value=value))


def corners(doc):
    result = defaultdict(list)
    for group, key in (("sectors", "polygon"), ("linedefs", "polyline")):
        for row in layer(doc, group):
            for pt in row[key]:
                result[point(row, pt)].append((row, pt))
    return result


def encode(source, doc):
    """Keep the author's whitespace on scalar changes. Reflow only resized arrays."""
    original = source.decode()
    decoder = json.JSONDecoder()
    patches = []

    def visit(start, old, new):
        if old == new:
            return
        if (isinstance(old, list) and len(old) == len(new)) or (isinstance(old, dict) and old.keys() == new.keys()):
            pos = start + 1
            for key in old if isinstance(old, dict) else range(len(old)):
                pos = re.compile(r'[\s,]*').match(original, pos).end()
                if isinstance(old, dict):
                    _, pos = decoder.raw_decode(original, pos)
                    pos = re.compile(r'[\s:]*').match(original, pos).end()
                visit(pos, old[key], new[key])
                _, pos = decoder.raw_decode(original, pos)
        else:
            _, end = decoder.raw_decode(original, start)
            replacement = json.dumps(new, allow_nan=False)
            if isinstance(new, list) and new and "properties" in new[0]:
                replacement = "[\n        " + ",\n        ".join(map(json.dumps, new)) + "\n      ]"
            patches.append((start, end, replacement))

    visit(len(original) - len(original.lstrip()), json.loads(source), doc)
    for start, end, value in reversed(patches):
        original = original[:start] + value + original[end:]
    if json.loads(original) != doc:
        raise ValueError("Could not serialize edited map")
    return original.encode()


def create(scene, role, name, location=(0, 0, 0), mesh=False):
    obj = bpy.data.objects.new(f"{role} · {name}", bpy.data.meshes.new(name) if mesh else None)
    scene.collection.objects.link(obj)
    obj["role"], obj["source"] = role, name
    obj.location = location
    obj["origin"] = tuple(obj.location)
    obj.lock_scale = obj.lock_rotation = (True, True, True)
    if not mesh:
        obj.empty_display_type = 'SPHERE'
        obj.empty_display_size = 0.28
        obj.show_in_front = True
    return obj


def add_thing(scene, record, order):
    p = props(record)
    obj = create(scene, "things", identity(record), (p.get("x", 0), record.get("x", 0), -record.get("y", 0)), True)
    obj["record"] = json.dumps(record)
    obj["order"] = order
    obj["type"] = p["type"]
    obj["angle_deg"] = float(p.get("angle_deg", 0))
    obj.id_properties_ui("angle_deg").update(min=0, max=359.999)
    for key in MOTION:
        obj[key] = float(p.get(key, 0))
    if "patrol_half_width" in p:
        obj["patrol_half_width"] = float(p["patrol_half_width"])
    return obj


COVER = {"cover": "none", "vault": "none", "approach": 1.0, "landing": 0.75}


def profile(scene, doc):
    for index, (z, y) in enumerate(corners(doc)):
        obj = create(scene, "corner", str(index), (0, z, y))
        obj.lock_location[0] = True
    owners = {identity(line): props(line) for line in layer(doc, "linedefs")}
    for rec in layer(doc, "sectors"):
        obj = create(scene, "sector", identity(rec), mesh=True)
        obj.lock_location = (True, True, True)
        for key in ("light_level", "left_wall", "right_wall"):
            obj[key] = props(rec)[key]
        obj.id_properties_ui("light_level").update(min=0, max=31)
        for i, line in enumerate(layer(doc, "linedefs")):
            p = props(line)
            a, b = (point(line, v) for v in line["polyline"])
            if p["front_sector"] == identity(rec) and a[0] < b[0] and a[1] == b[1]:
                for key, default in COVER.items():
                    obj[f"{key}_{i}"] = type(default)(p.get(key, default))
        for i, side in enumerate(layer(doc, "sidedefs")):
            p = props(side)
            if owners[p["linedef"]].get(p["side"] + "_sector") == identity(rec):
                obj[f"face_{i}"] = p["material"]


def populate(scene, doc):
    profile(scene, doc)
    camera.populate(scene, doc)
    for i, rec in enumerate(layer(doc, "things")):
        add_thing(scene, rec, i)
    spawn = None
    for group in ("spawns", "camera-probes"):
        for name, rec in markers(doc, group):
            p = props(rec)
            obj = create(scene, group, name, (p.get("x", 0), rec.get("x", 0), -rec.get("y", 0)))
            obj.empty_display_type = 'CUBE'
            if group == "spawns":
                obj["pitch_deg"] = float(p.get("pitch_deg", 0))
                obj["fov_deg"] = float(p.get("fov_deg", 60))
                if spawn is None:
                    spawn = obj
    if spawn is None:
        raise ValueError("Map requires a spawn")
    eye = create(scene, "eye", "Preview", spawn.location)
    eye.empty_display_type = 'ARROWS'
    eye["pitch_deg"], eye["fov_deg"], eye["shadows"] = spawn["pitch_deg"], spawn["fov_deg"], True
    eye.id_properties_ui("pitch_deg").update(min=-30, max=30)
    eye.id_properties_ui("fov_deg").update(min=30, max=90)
    return eye


def objects(scene):
    result = {}
    for obj in scene.objects:
        if "role" in obj:
            key = obj["role"], obj["source"]
            if key in result:
                raise ValueError(f"Duplicate {key}. Use Add Actor with a unique ID")
            result[key] = obj
    return result


def export_profile(doc, handles):
    doc = copy.deepcopy(doc)
    for i, refs in enumerate(corners(doc).values()):
        ob = handles["corner", str(i)]
        _, z, y = ob.location
        for row, pt in refs:
            if z != ob["origin"][1]:
                pt["x"] = z - row.get("x", 0)
            if y != ob["origin"][2]:
                pt["y"] = -y - row.get("y", 0)
    for row in layer(doc, "sectors"):
        ob = handles["sector", identity(row)]
        for key in ("light_level", "left_wall", "right_wall"):
            put(row, key, ob[key])
        for i, line in enumerate(layer(doc, "linedefs")):
            if f"cover_{i}" not in ob:
                continue
            enabled = any(ob[f"{k}_{i}"] != "none" for k in ("cover", "vault"))
            if not enabled:
                line["properties"] = [p for p in line["properties"] if p["name"] not in COVER]
                continue
            for key, default in COVER.items():
                value = ob[f"{key}_{i}"]
                if value != default or key in props(line):
                    put(line, key, value)
        for key in ob.keys():
            if key.startswith("face_"):
                put(layer(doc, "sidedefs")[int(key[5:])], "material", ob[key])
    return doc


def export(doc, handles):
    doc = export_profile(doc, handles)
    if "camera_paths" in doc:
        doc["camera_paths"] = camera.export(handles)
    elif "camera_path" in doc:
        doc["camera_path"] = camera.export(handles)[0]
    actors = sorted((v for (role, _), v in handles.items() if role == "things"),
                    key=lambda obj: obj["order"])
    things = layer_by_name(doc, "things")
    if actors or "objects" in things:
        things["objects"] = [json.loads(ob["record"]) for ob in actors]
    for group in POINTS:
        for name, row in markers(doc, group):
            ob = handles[group, name]
            x, z, y = ob.location
            ox, oz, oy = ob["origin"]
            if x != ox:
                put(row, "x", x)
            if z != oz:
                row["x"] = z
            if y != oy:
                row["y"] = -y
            for key in ("type", *MOTION, "angle_deg", "patrol_half_width", "pitch_deg", "fov_deg"):
                if key in ob:
                    put(row, key, ob[key])
    return doc


def split_edge(scene, template, name):
    """Bisect a flat, including the sector loop and the material's V interval."""
    doc = export_profile(template, objects(scene))
    lines = layer(doc, "linedefs")
    line = next((r for r in lines if identity(r) == name), None)
    if not line or "back_sector" in props(line):
        raise ValueError("Choose a floor or ceiling linedef")
    if any(props(line).get(k, "none") != "none" for k in ("cover", "vault")):
        raise ValueError("Clear cover and vault before splitting a tread")
    owner = props(line)["front_sector"]
    sector = next(r for r in layer(doc, "sectors") if identity(r) == owner)
    a, b = line["polyline"]
    ends = {point(line, a), point(line, b)}
    if a["x"] == b["x"]:
        raise ValueError("Choose a floor or ceiling linedef")
    mid = {k: (a[k] + b[k]) / 2 for k in ("x", "y")}
    z, y = point(line, mid)
    if (z, y) in corners(doc):
        raise ValueError("The midpoint is already a profile corner")
    loop = sector["polygon"]
    for i, p in enumerate(loop):
        q = loop[(i+1) % len(loop)]
        if {point(sector, p), point(sector, q)} == ends:
            loop.insert(i+1, dict(x=z-sector.get("x", 0), y=-y-sector.get("y", 0)))
            break
    else:
        raise ValueError("Linedef must match one sector edge")
    ids = {identity(r) for r in lines}
    suffix = 2
    while f"{name}-{suffix}" in ids:
        suffix += 1
    new = f"{name}-{suffix}"
    other = copy.deepcopy(line)
    other["name"] = new
    if "id" in props(other):
        put(other, "id", new)
    line["polyline"], other["polyline"] = [a, mid], [mid, b]
    lines.append(other)
    sides = layer(doc, "sidedefs")
    for side in list(sides):
        p = props(side)
        if p["linedef"] == name:
            second = copy.deepcopy(side)
            put(second, "linedef", new)
            v = (p["texture_v0"] + p["texture_v1"]) / 2
            put(side, "texture_v1", v)
            put(second, "texture_v0", v)
            sides.append(second)

    # Blender restores this template and the corresponding handles together on undo.
    scene["profile"] = json.dumps(doc)
    for obj in list(scene.objects):
        if obj.get("role") in ("corner", "sector"):
            scene.collection.objects.unlink(obj)
    profile(scene, doc)
    return objects(scene)["corner", str(list(corners(doc)).index((z, y)))]
