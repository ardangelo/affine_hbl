"""Reserve Doorway's software portal textures and build live OBJ planes."""

INVALID = 0xffff
Q = 256


def allocate_portal_tiles(world, tiles, tilemap):
    """Build prelit surrounds. Only one aperture is active in a frame."""
    indices = {bytes(tile): i for i, tile in enumerate(tiles)}
    holes = []
    # Full C, D, and the reduced C view. Each cut uses the beginning of
    # the same contiguous tile block. The source materials stay transparent.
    views = world["portal_views"]
    if len(views) != 2 or [v["v"] for v in views] != [128, 192]:
        raise ValueError("expected the two Doorway atlas bands")
    for view, width, u0 in zip(views, (16, 8), (32, 16)):
        side = world["sidedefs"][view["surface"]]
        mat = world["materials"][side["material"]]
        bank = (world["linedefs"][side["linedef"]]["front_sector"] + 1) << 4
        if (mat["u0"] != 8 * u0 or mat["u1"] != 8 * (u0 + width)
                or mat["v1"] - mat["v0"] != 64):
            raise ValueError("unexpected Doorway portal dimensions")
        hole = []
        for y in range(8):
            for x in range(width):
                src = tiles[tilemap[(mat["v0"] // 8 + y) * 128 + u0 + x]]
                dest = (view["v"] // 8 + y) * 128 + u0 + x
                if not any(src):
                    if not (y < 6 and width // 4 <= x < 3 * width // 4):
                        raise ValueError("unexpected opening in portal surround")
                    hole.append(dest)
                    continue
                if not all(1 <= c <= 15 for c in src) or bank >= 256:
                    raise ValueError("portal surround needs opaque, bankable tiles")
                tile = bytes(bank | c for c in src)
                if tile not in indices:
                    indices[tile] = len(tiles)
                    tiles.append(list(tile))
                tilemap[dest] = indices[tile]
        if len(hole) != 3 * width:
            raise ValueError("portal opening must cover the central six tile rows")
        holes.append(hole)

    # The reduced B wall occupies the free space to the left of the
    # full-size one. Its surround repeats the same two masonry tiles.
    small = []
    for y in range(4):
        for x in range(8):
            dest = (16 + y) * 128 + 16 + x
            if tilemap[dest]:
                raise ValueError("reduced B wall overlaps another material")
            if y < 3 and 2 <= x < 6:
                small.append(dest)
            else:
                tilemap[dest] = tilemap[(16 + y) * 128 + 32 + (x & 1)]
    holes.append(small)
    capacity = max(map(len, holes))
    if len(tiles) + capacity > 256:
        raise ValueError("portal tiles exceed the 256 affine tile limit")
    for hole in holes:
        for i, dest in enumerate(hole, len(tiles)):
            tilemap[dest] = i
    return capacity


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
