"""Reserve Doorway's software portal textures and identify the portal geometry."""

INVALID = 0xffff
Q = 256


def allocate_portal_tiles(world, banks, tilemap, layouts=None):
    """Build prelit surrounds. Only one aperture is active in a frame."""
    tiles = [bytes(64)]
    banks.append(tiles)
    indices = {tiles[0]: 0}
    holes = []
    # Full C, D, and the reduced C view. Each cut uses the beginning of
    # the same contiguous tile block. The source materials stay transparent.
    views = world["portal_views"]
    if len(views) != 2 or [v["v"] for v in views] != [192, 256]:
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
                src = banks[0][tilemap[(mat["v0"] // 8 + y) * 128 + u0 + x]]
                dest = (view["v"] // 8 + y) * 128 + u0 + x
                if not any(src):
                    if not (y < 6 and width // 4 <= x < 3 * width // 4):
                        raise ValueError("unexpected opening in portal surround")
                    hole.append(dest)
                    continue
                if not all(1 <= (c & 15) <= 15 for c in src) or bank >= 256:
                    raise ValueError("portal surround needs opaque, bankable tiles")
                tile = bytes(bank | (c & 15) for c in src)
                if tile not in indices:
                    indices[tile] = len(tiles)
                    tiles.append(tile)
                tilemap[dest] = indices[tile]
        if len(hole) != 3 * width:
            raise ValueError("portal opening must cover the central six tile rows")
        holes.append(hole)

    # The reduced B wall occupies the free space to the left of the
    # full-size one. Sample the same artwork at half resolution.
    small = []
    for y in range(4):
        for x in range(8):
            dest = (24 + y) * 128 + 16 + x
            if tilemap[dest]:
                raise ValueError("reduced B wall overlaps another material")
            if y < 3 and 2 <= x < 6:
                small.append(dest)
            else:
                pixels = bytearray()
                for j in range(1, 16, 2):
                    for i in range(1, 16, 2):
                        cell = (24 + 2*y + j//8)*128 + 32 + 2*x + i//8
                        pixels.append(tiles[tilemap[cell]][j%8*8+i%8])
                tile = bytes(pixels)
                if tile not in indices:
                    indices[tile] = len(tiles)
                    tiles.append(tile)
                tilemap[dest] = indices[tile]
    holes.append(small)
    # The A/B step faces reuse the bottom 16 pixels of each gate.
    # Keep them on a fixed near bank for independent row darkening
    # when the gate itself is lit with a frame palette.
    for face in world["render_surfaces"]:
        if face["lighting_group"] == 1 and face["texture_v_delta_q8"] < 64 * Q:
            if face["material_u0"] not in (0, 256) or face["texture_v0_q8"] < 48 * Q:
                raise ValueError("riser outside the A/B gate trim")
    for room, start, width in [(0, 0, 8), (1, 32, 16)]:
        for y in (6, 7):
            for x in range(start, start + width):
                src = banks[0][tilemap[y * 128 + x]]
                tint = (15 if room else 1) << 4
                tile = bytes(tint | (c & 15) if c else 0 for c in src)
                if tile not in indices:
                    indices[tile] = len(tiles)
                    tiles.append(tile)
                tilemap[(40 + y) * 128 + x] = indices[tile]
    # Derive clipping rectangles from the actual row-major atlas allocation.
    for name, hole in zip(("full", "terminal", "reduced"), holes):
        x, y = hole[0] % 128, hole[0] // 128
        width = hole[-1] % 128 + 1 - x
        height = hole[-1] // 128 + 1 - y
        if hole != [(y + j) * 128 + x + i for j in range(height) for i in range(width)]:
            raise ValueError(f"non-rectangular {name} aperture")
        if layouts is not None:
            layouts[name] = (8*x, 8*(x+width), 8*y, 8*(y+height))
    if len(set(map(len, holes))) != len(holes):
        raise ValueError("portal views need distinct transfer lengths")
    capacity = max(map(len, holes))
    if len(tiles) + capacity > 256:
        raise ValueError("portal tiles exceed the 256 affine tile limit")
    for hole in holes:
        for i, dest in enumerate(hole, len(tiles)):
            tilemap[dest] = i
    return capacity


def portal_geometry(world):
    """Resolve the two apertures and terminal wall used by the span renderer."""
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

    return dict(surface=entrance["surface"], nearTop=nt, nearBottom=nb,
                farTop=ft, farBottom=fb, exitSurface=exit_view["surface"],
                exitOpening=room["opening"], terminalTop=top, terminalBottom=bottom)
