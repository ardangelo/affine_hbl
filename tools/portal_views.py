"""Bake distant static geometry into the cutout of a second-slot portal.

A pixel center on the portal determines a ray from the chosen eye. One YZ
intersection sequence suffices for a whole horizontal texture row. Trace
against the original transparent materials, never against another bake.
"""
from fractions import Fraction

if __package__:
    from . import side_walls
else:
    import side_walls

INVALID = 0xffff
Q = 256


def _ray_hits(world, sector, eye_z, dy, dz):
    vertices = world["vertices"]
    previous = Fraction(1)
    while sector != INVALID:
        room = world["sectors"][sector]
        start = room["polygon_offset"]
        best = None
        for edge in world["visibility_chains"][start:start + room["polygon_count"]]:
            line = world["linedefs"][edge["linedef"]]
            a = vertices[line["v0"]]
            sy, sz = edge["dy"], edge["dz"]
            cy, cz = a["y"], a["z"] - eye_z
            denom = dy * sz - dz * sy
            if not denom:
                continue
            distance = (cy * sz - cz * sy) / denom
            along = (cy * dz - cz * dy) / denom
            if distance <= previous or not 0 <= along <= 1:
                continue
            key = distance, edge["linedef"]
            if best is None or key < best[0]:
                best = key, edge, along
        if best is None:
            break
        (previous, _), edge, along = best
        if edge["surface"] != INVALID:
            surface = world["render_surfaces"][edge["surface"]]
            local = surface["texture_v0_q8"] + along * surface["texture_v_delta_q8"]
            v = min(surface["material_v1"] - 1, surface["material_v0"] + local // Q)
            yield previous, surface, v, sector
        sector = edge["destination"]


def bake_portal_views(world, tiles, tilemap):
    """Append deduplicated 8bpp tiles and populate reserved atlas rows."""
    indices = {bytes(tile): i for i, tile in enumerate(tiles)}

    # A BG3 vista contains independent sectors. Encode them in the static
    # palette so the foreground wall's blend coefficient cannot relight it.
    def lit(sector, color):
        if sector >= 15 or not 1 <= color <= 15:
            raise ValueError("portal palette requires 15 sectors and 15 material colors or fewer")
        return ((sector + 1) << 4) | color

    def sample(u, v):
        number = tilemap[(v // 8) * 128 + u // 8]
        return tiles[number][(v % 8) * 8 + u % 8]

    for view in world["portal_views"]:
        side = world["sidedefs"][view["surface"]]
        mat = world["materials"][side["material"]]
        line = world["linedefs"][side["linedef"]]
        a, b = (world["vertices"][line[v]] for v in ("v0", "v1"))
        layer = world["layers"][side["layer"]]
        width, height = mat["u1"] - mat["u0"], mat["v1"] - mat["v0"]
        dz = a["z"] - view["eye_z"]
        columns = [layer["x_offset"] + Fraction((2 * u + 1) * layer["x_width"], 2 * width)
                   for u in range(width)]
        rows = []
        for v in range(height):
            dy = a["y"] + Fraction((2 * v + 1) * (b["y"] - a["y"]), 2 * height)
            rows.append((dy, list(_ray_hits(world, view["destination"], view["eye_z"], dy, dz))))

        def pixel(x, y, eye_x):
            original = sample(mat["u0"] + x, mat["v0"] + y)
            if original:
                return lit(line["front_sector"], original)
            dy, hits = rows[y]
            for distance, surface, v, sector in hits:
                hit = eye_x + distance * (columns[x] - eye_x)
                if not surface["x_left_q8"] <= hit < surface["x_right_q8"]:
                    # Intersect the side plane first. Use the live stone
                    # profiles at 32 phases per unit, mapped to BG brick.
                    edge = (surface["x_left_q8"] if hit < surface["x_left_q8"]
                            else surface["x_right_q8"])
                    t = (edge - eye_x) / (columns[x] - eye_x)
                    course = side_walls.color(round(-t * dy * 32 / Q))
                    joint = side_walls.joint(round((view["eye_z"] + t * dz) * 32 / Q))
                    pattern = course & joint
                    return lit(sector, (5, 7, 8, 10)[(pattern ^ (pattern >> 2)) & 3])
                u = (hit - surface["x_left_q8"]) * surface["texels_per_unit_q8"] // (Q * Q)
                color = sample(surface["material_u0"] + u, v)
                if color:
                    return lit(sector, color)
            return 0

        for station, eye_x in enumerate((-6 * Q, 0, 6 * Q)):
            base = view["v"] + station * height
            for y in range(0, height, 8):
                for x in range(0, width, 8):
                    tile = bytes(pixel(x + i, y + j, eye_x) for j in range(8) for i in range(8))
                    if tile not in indices:
                        if len(tiles) >= 256:
                            raise ValueError("portal views exceed the 256 affine tile limit")
                        indices[tile] = len(tiles)
                        tiles.append(list(tile))
                    tilemap[((base + y) // 8) * 128 + (mat["u0"] + x) // 8] = indices[tile]


def build_room_planes(world, tiles, tilemap, palette, obj_tiles):
    """Append two adjoining rooms in GBA 1D OBJ tile order.

    A four-edge room bounded by two compiled portal views can be drawn with
    three independently projected patches. The last room shares one transform.
    """
    by_surface = {v["surface"]: v for v in world["portal_views"]}
    for entrance in world["portal_views"]:
        room = world["sectors"][entrance["destination"]]
        if room["polygon_count"] != 4 or room["opening"] == INVALID:
            continue
        first = room["polygon_offset"]
        edges = world["visibility_chains"][first:first + 4]
        exits = [e for e in edges if e["surface"] in by_surface]
        if len(exits) != 1:
            continue
        exit_view = by_surface[exits[0]["surface"]]
        break
    else:
        return None

    def endpoints(view):
        line = world["linedefs"][world["sidedefs"][view["surface"]]["linedef"]]
        return line["v0"], line["v1"]

    nb, nt = endpoints(entrance)
    fb, ft = endpoints(exit_view)
    verts = world["vertices"]
    if not (verts[nb]["y"] < verts[nt]["y"] and verts[fb]["y"] < verts[ft]["y"]
            and verts[nb]["z"] < verts[fb]["z"]):
        return None

    def surface(edges, start, end):
        for edge in edges:
            line = world["linedefs"][edge["linedef"]]
            if (line["v0"], line["v1"]) == (start, end) and edge["surface"] != INVALID:
                return world["render_surfaces"][edge["surface"]]
        return None

    wall, floor, ceiling = surface(edges, fb, ft), surface(edges, nb, fb), surface(edges, ft, nt)
    last = world["sectors"][exit_view["destination"]]
    gate = world["openings"][room["opening"]]
    if (last["polygon_count"] != 4 or last["opening"] != INVALID
            or gate["left"] != -4 * Q or gate["right"] != 4 * Q):
        return None
    first = last["polygon_offset"]
    edges = world["visibility_chains"][first:first + 4]
    end = max(edges, key=lambda e: (e["far_z"], abs(e["dy"])))
    line = world["linedefs"][end["linedef"]]
    bottom, top = line["v0"], line["v1"]
    if (verts[bottom]["z"] != verts[top]["z"] or verts[top]["z"] <= verts[ft]["z"]
            or verts[bottom]["y"] >= verts[top]["y"]):
        return None
    rear = surface(edges, bottom, top)
    low, high = surface(edges, fb, bottom), surface(edges, top, ft)
    for face, half in ((wall, 8), (floor, 8), (ceiling, 8),
                       (rear, 16), (low, 16), (high, 16)):
        if (not face or face["x_left_q8"] != -half * Q or face["x_right_q8"] != half * Q
                or face["texels_per_unit_q8"] != 4 * Q or face["texture_v0_q8"]
                or face["texture_v_delta_q8"] != 64 * Q
                or face["material_v1"] - face["material_v0"] != 64):
            return None

    # Both walls share one bank. Preserve all seven local
    # brick tones, four distant brick tones and four distant lava tones.
    # Each value addresses the same prelit BG color as the full view.
    if any((word >> shift) & 15 > 8 for word in obj_tiles for shift in (0, 4, 8, 12)):
        raise ValueError("slope planes require sprite palette entries 9 through 12")
    if len(palette) != 12:
        raise ValueError("room planes require Doorway's four lava and seven brick shades")
    local = (entrance["destination"] + 1) << 4
    distant = (exit_view["destination"] + 1) << 4
    colors = ([local + i for i in range(5, 12)] +
              [distant + i for i in (5, 7, 9, 11, 1, 2, 3, 4)] +
              [local + i for i in range(1, 5)])

    def patch(height, pixel, width=64):
        for ty in range(0, height, 8):
            for tx in range(0, width, 8):
                for y in range(ty, ty + 8):
                    for x in range(tx, tx + 8, 4):
                        obj_tiles.append(sum(pixel(x + j, y) << (j * 4) for j in range(4)))

    def raw(face, x, y):
        u, v = face["material_u0"] + x, face["material_v0"] + y
        return tiles[tilemap[v // 8 * 128 + u // 8]][(v % 8) * 8 + u % 8]

    base = len(obj_tiles) // 16
    # Keep the unfilled opening. Its transparent texels reveal D.
    patch(64, lambda x, y: max(0, raw(wall, x, 63 - y) - 4))

    # Project a continuous trapezoid at the handoff to BG3. The same
    # texture remains attached to the slope at all camera positions.
    # At the centered handoff (Z=12) the two edges are 22 and 38
    # units away. Use this reference eye for both slopes.
    near = verts[nb]["z"] - 12 * Q
    far = verts[fb]["z"] - 12 * Q
    if not 0 < near < far:
        raise ValueError("room plane requires a forward reference view")
    for face in (floor, ceiling):
        def plane(x, y):
            t = 2 * y + 1
            width = 64 * far - t * (far - near)
            u = 32 + (2 * x - 63) * (32 * far) // width
            if not 0 <= u < 64:
                return 0
            v = t * near * 64 // width
            if face is ceiling:
                v = 63 - v
            return 8 + raw(face, u, v)
        patch(32, plane)

    # Center the rear wall on the OBJ origin. Pad both ends with slope
    # material so a single transform can fill the view through the jambs.
    rows = 24
    margin = (64 - rows) // 2

    def terminal(x, y):
        if y < margin:
            return 11 + raw(high, 2 * x, (margin - 1 - y) * 3)
        if y >= margin + rows:
            return 11 + raw(low, 2 * x, 63 - (y - margin - rows) * 3)
        # Resolve each eight-row course into three rows. Retain the
        # light and dark mortar edges and average pairs horizontally
        # before quantizing the seven gray levels to four.
        v = 63 - (y - margin) // 3 * 8
        samples = ((0, 0, 1), (2, 3, 4, 5), (6, 7, 7))[(y - margin) % 3]
        total = sum(raw(rear, 2 * x + u, v - t) - 5 for t in samples for u in range(2))
        return 8 + (total + 2 * len(samples)) // (4 * len(samples))

    patch(64, terminal)
    # A 32-wide OBJ has a different 1D tile stride. Repack the very
    # same texels so changing size never changes their screen phase.
    patch(64, lambda x, y: terminal(x + 16, y), 32)
    # The two B jambs share one mirrored patch. Keep the opaque edge
    # one texel past column 22 to cover independent BG/OBJ rounding.
    jamb_tile = len(obj_tiles) // 16
    entrance_wall = world["render_surfaces"][entrance["surface"]]
    line = world["sidedefs"][entrance["surface"]]["linedef"]
    parent = world["linedefs"][line]["front_sector"]

    def jamb(x, y):
        if x >= 23:
            return 0
        return 4 + raw(entrance_wall, (x + 10) % 16, (55 - y) % 64)

    patch(64, jamb, 32)
    if len(obj_tiles) > 16384:
        raise ValueError("room planes exceed 32 KiB OBJ storage")
    return colors, dict(surface=entrance["surface"], tile=base, light=room["light_level"],
                        nearTop=nt, nearBottom=nb, farTop=ft, farBottom=fb,
                        exitSurface=exit_view["surface"], exitOpening=room["opening"],
                        terminalTop=top, terminalBottom=bottom, terminalRows=rows,
                        jambTile=jamb_tile, jambPalette=(parent + 1) << 4)
