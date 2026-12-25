"""Build an offline art proof using the compiled profile and the two full sheets."""

import json
import math
import sys
from pathlib import Path

import bpy

if not bpy.app.background or "--" not in sys.argv:
    raise SystemExit("Run Blender in background mode and pass -- OUTPUT_DIRECTORY")
root = Path(__file__).resolve().parents[2]
out = Path(sys.argv[sys.argv.index("--") + 1]).resolve()
out.mkdir(parents=True, exist_ok=True)
data = json.loads((root / "game/generated/doorway.json").read_text())
bpy.ops.wm.read_factory_settings(use_empty=True)
sc = bpy.context.scene
sc.render.engine = "CYCLES"
sc.cycles.samples = 2
sc.cycles.use_denoising = False
sc.cycles.pixel_filter_type = "GAUSSIAN"
sc.cycles.filter_width = 0.01
sc.render.resolution_x = 240
sc.render.resolution_y = 160
sc.render.resolution_percentage = 100
sc.render.image_settings.file_format = "PNG"
sc.render.image_settings.color_mode = "RGB"
sc.render.dither_intensity = 0
sc.render.use_persistent_data = True
sc.view_settings.view_transform = "Standard"
sc.world = bpy.data.worlds.new("Abyss")
sc.world.color = (0.01, 0.008, 0.02)
images = [
    bpy.data.images.load(str(root / "gfx/lava-castle" / file))
    for file in ["walls.png", "flats.png"]
]
for im in images:
    im.pack()
names = ["Gatehouse", "Chain Hoist", "Spillway", "Crowned Furnace"]
mats = {}
for rid, name in enumerate(names):
    for mid, desc in enumerate(["Gate", "Left", "Floor", "Ceiling", "Right"]):
        mat = bpy.data.materials.new(name + " | " + desc)
        mat.use_nodes = True
        n = mat.node_tree.nodes
        n.clear()

        def connect(a, b, idx=0):
            mat.node_tree.links.new(a.outputs[0], b.inputs[idx])

        def node(t, x):
            a = n.new(t)
            a.location = (x, 0)
            return a

        uv = node("ShaderNodeUVMap", -1040)
        cell = node("ShaderNodeVectorMath", -630)
        cell.operation = "MULTIPLY_ADD"
        width = 64 if mid in (1, 4) or rid in (0, 2) else 128
        left = [0, 128, 0, 128, 192][mid]
        cell.inputs[1].default_value = ((width - 0.02) / 256, 63.98 / 256, 1)
        cell.inputs[2].default_value = ((left + 0.01) / 256, ((3 - rid) * 64 + 0.01) / 256, 0)
        connect(uv, cell)
        tex = node("ShaderNodeTexImage", -430)
        tex.image = images[int(mid in (2, 3))]
        tex.interpolation = "Closest"
        connect(cell, tex)
        emit = node("ShaderNodeEmission", -80)
        emit.inputs[1].default_value = [1.0, 0.77, 0.90, 0.57, 0.77][mid] * [1.0, 0.82, 1.0, 0.95][
            rid
        ]
        connect(tex, emit)
        output = node("ShaderNodeOutputMaterial", 150)
        connect(emit, output)
        mats[rid, mid] = mat


def face(name, verts, uv, midx):
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata(verts, [], [list(range(len(verts)))])
    mesh.materials.append(mats[rid, midx])
    coords = mesh.uv_layers.new()
    for idx, p in enumerate(uv):
        coords.data[idx].uv = p
    mesh.update()
    ob = bpy.data.objects.new(name, mesh)
    collection.objects.link(ob)


def vertex(i):
    r = data["vertices"][i]
    return (r["z"] / 256, r["y"] / 256)


for rid, room in enumerate(data["sectors"]):
    collection = bpy.data.collections.new(room["id"] + "  " + names[rid])
    sc.collection.children.link(collection)
    layer = data["layers"][data["layer_stacks"][room["stack_offset"]]]
    w = layer["x_width"] / 512
    a = room["polygon_offset"]
    loop = [vertex(i) for i in data["sector_polygon_vertices"][a : a + room["polygon_count"]]]
    z0 = min(z for z, y in loop)
    z1 = max(z for z, y in loop)
    base_y = min(y for z, y in loop)
    cap_y = max(y for z, y in loop)
    # Each side uses one continuous elevation, clipped by the actual profile.
    for sign, desc in [(-1, "Left"), (1, "Right")]:
        coords = [(sign * w, z, y) for z, y in loop]
        uvs = [
            (((z - z0) if sign < 0 else (z1 - z)) / (z1 - z0), (y - base_y) / (cap_y - base_y))
            for z, y in loop
        ]
        face(desc, coords, uvs, 1 if sign < 0 else 4)
    for line in data["linedefs"]:
        if line["front_sector"] != rid:
            continue
        z, y = vertex(line["v0"])
        zz, yy = vertex(line["v1"])
        label = line["id"]
        # Increasing depth is a floor face. All treads share one UV
        # range, so changes in slope never restart the artwork.
        if z != zz:
            coords = [(-w, z, y), (w, z, y), (w, zz, yy), (-w, zz, yy)]
            face(
                label,
                coords,
                [((x + w) / (2 * w), (d - z0) / (z1 - z0)) for x, d, h in coords],
                2 if zz > z else 3,
            )
            continue
        hi = max(y, yy)
        low = min(y, yy)

        def rect(left, right, base, cap):
            coords = [(left, z, base), (right, z, base), (right, z, cap), (left, z, cap)]
            # Use the gate's top trim on the shallow vertical steps.
            span = hi - low if hi - low > 5 else 16
            face(label, coords, [((x + w) / (2 * w), 1 + (h - hi) / span) for x, d, h in coords], 0)

        if line["back_sector"] != 65535:
            op = data["openings"][room["opening"]]
            xl, xr, head = (op[k] / 256 for k in ("left", "right", "top"))
            rect(-w, xl, low, hi)
            rect(xr, w, low, hi)
            rect(xl, xr, head, hi)
        else:
            rect(-w, w, low, hi)

shots = [(0, 3, 0, 0, 78), (-1, 16.4, -1, -5, 82), (0, 35.5, 1, -7, 70), (0, 50.4, 0.4, -6, 71)]
cams = []
for i, (x, z, h, pitch, fov) in enumerate(shots):
    cd = bpy.data.cameras.new(names[i])
    cd.sensor_fit = "VERTICAL"
    cd.lens = cd.sensor_height / (2 * math.tan(math.radians(fov) / 2))
    cam = bpy.data.objects.new("View " + names[i], cd)
    cam.location = (x, z, h)
    cam.rotation_euler = (math.radians(90 + pitch), 0, 0)
    sc.collection.objects.link(cam)
    cams.append(cam)
    sc.timeline_markers.new(names[i], frame=i + 1).camera = cam
sc.frame_end = 4
sc.camera = cams[0]
bpy.ops.wm.save_as_mainfile(filepath=str(out / "Lava Castle.blend"), compress=True)
for i, cam in enumerate(cams):
    sc.frame_set(i + 1)
    sc.camera = cam
    sc.render.filepath = str(out / ("room-" + str(i) + ".png"))
    bpy.ops.render.render(write_still=True)
print("Proof complete", flush=True)
