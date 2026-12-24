"""Textured editing guides. Pixel-accurate visibility and lighting belong to the worker."""

import bpy

from .stage import identity, layer, point, props


def sheet(path):
    image = bpy.data.images.load(str(path), check_existing=False)
    mat = bpy.data.materials.new("Stage · " + path.stem)
    mat.use_nodes = True
    nodes = mat.node_tree.nodes
    shader = nodes.get("Principled BSDF")
    tex = nodes.new("ShaderNodeTexImage")
    tex.image = image
    tex.interpolation = 'Closest'
    nodes.active = tex
    mat.node_tree.links.new(tex.outputs["Color"], shader.inputs["Base Color"])
    mat.node_tree.links.new(tex.outputs["Alpha"], shader.inputs["Alpha"])
    return mat.name, tuple(image.size)


def mesh(obj, faces, sheets):
    """Each face has one sheet rectangle and local UVs measured from its lower left."""
    data = obj.data
    data.clear_geometry()
    data.materials.clear()
    points, indices, coords, slots = [], [], [], []
    for spec, vertices, uv in faces:
        mat, (width, height) = sheets[spec["sheet"]]
        if mat not in data.materials:
            data.materials.append(bpy.data.materials[mat])
        slots.append(data.materials.find(mat))
        x, y, w, h = spec["rect"]
        indices.append(list(range(len(points), len(points) + len(vertices))))
        points.extend(vertices)
        coords.extend(((x + u*w) / width, 1 - (y + (1-v)*h) / height) for u, v in uv)
    data.from_pydata(points, [], indices)
    uv = data.uv_layers.new()
    for loop, xy in zip(uv.data, coords):
        loop.uv = xy
    for poly, slot in zip(data.polygons, slots):
        poly.material_index = slot
    data.update()


class Guides:
    def __init__(self, sources):
        self.faces = {s["id"]: s for s in sources.manifest["faces"]}
        self.sheets = {name: sheet(path) for name, path in sources.sheets.items()}
        self.sheets[None] = sheet(sources.sprite)
        self.types, self.states, self.frames, self.patches = (
            {identity(row): row for row in layer(sources.actors, name)}
            for name in ("thing-types", "sprite-states", "sprite-frames", "sprite-patches"))

    def actor(self, obj):
        kind = props(self.types[obj["type"]])
        state = props(self.states[kind["spawn_state"]])
        frame = props(self.frames[state["frame"]])
        # Reference faces the entrance. The engine chooses the actual camera-relative pose.
        direction = int((180 - obj["angle_deg"] + 22.5) // 45) % 8
        mirror = direction > 4 and "rotation5" not in frame and "rotation4" in frame
        key = f"rotation{8-direction if mirror else direction}"
        patch = self.patches[frame.get(key, frame["rotation0"])]
        rect = [patch.get(k, 0) for k in ("x", "y", "width", "height")]
        w, h = kind["size_x"], kind["size_y"]
        u = props(patch)["pivot_x"] / rect[2]
        left = -w * (1-u if mirror else u)
        top = h * props(patch)["pivot_y"] / rect[3]
        uv = [(0, 0), (1, 0), (1, 1), (0, 1)]
        verts = [(left+x*w, 0, top-h+y*h) for x, y in uv]
        mesh(obj, [({"sheet": None, "rect": rect}, verts,
                    [(1-x, y) for x, y in uv] if mirror else uv)], self.sheets)

    def update(self, doc, handles):
        layers = {identity(r): props(r) for r in layer(doc, "affine-layers")}
        sides = {(p["linedef"], p["layer"]): p for p in map(props, layer(doc, "sidedefs"))
                 if p["side"] == "front"}
        for sector in layer(doc, "sectors"):
            settings = props(sector)
            primary = settings["layer0"]
            left = layers[primary]["x_offset"]
            right = left + layers[primary]["x_width"]
            loop = [point(sector, p) for p in sector["polygon"]]
            z, y = zip(*loop)
            faces = []
            for x, key in ((left, "left_wall"), (right, "right_wall")):
                points = loop[::-1] if x == left else loop
                uv = [((d-min(z) if x == left else max(z)-d) / (max(z)-min(z)),
                       (h-min(y)) / (max(y)-min(y))) for d, h in points]
                faces.append((self.faces[settings[key]], [(x,d,h) for d,h in points], uv))
            for line in layer(doc, "linedefs"):
                if props(line)["front_sector"] != identity(sector):
                    continue
                side = sides[identity(line), primary]
                mat = self.faces[side["material"]]
                a, b = [point(line, p) for p in line["polyline"]]
                v0, v1 = side["texture_v0"]/mat["rect"][3], side["texture_v1"]/mat["rect"][3]
                if mat["kind"] == "ceiling":
                    v0, v1 = 1-v0, 1-v1
                faces.append((mat, [(left,*a), (right,*a), (right,*b), (left,*b)],
                              [(0,v0), (1,v0), (1,v1), (0,v1)]))
            mesh(handles["sector", identity(sector)], faces, self.sheets)
        for row in layer(doc, "things"):
            self.actor(handles["things", identity(row)])
