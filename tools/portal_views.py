"""Bake distant static geometry into the cutout of a second-slot portal.

A pixel center on the portal determines a ray from the chosen eye. One YZ
intersection sequence suffices for a whole horizontal texture row. Trace
against the original transparent materials, never against another bake.
"""
from fractions import Fraction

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
            yield previous, surface, v
        sector = edge["destination"]


def bake_portal_views(world, tiles, tilemap):
    """Append deduplicated 8bpp tiles and populate reserved atlas rows."""
    indices = {bytes(tile): i for i, tile in enumerate(tiles)}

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
            rows.append(list(_ray_hits(world, view["destination"], view["eye_z"], dy, dz)))

        def pixel(x, y, eye_x):
            original = sample(mat["u0"] + x, mat["v0"] + y)
            if original:
                return original
            for distance, surface, v in rows[y]:
                hit = eye_x + distance * (columns[x] - eye_x)
                if not surface["x_left_q8"] <= hit < surface["x_right_q8"]:
                    return 0
                u = (hit - surface["x_left_q8"]) * surface["texels_per_unit_q8"] // (Q * Q)
                color = sample(surface["material_u0"] + u, v)
                if color:
                    return color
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
