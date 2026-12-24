"""Compile the software horizon, aperture masks and boot-time texture copies."""


def portal_geometry(world):
    plan = world["render_plan"]
    rooms = plan["rooms"]
    # Views are already ordered by forward chain depth.
    views = world["portal_views"] if plan["compact"] else []
    # Unused roles alias the terminal wall, so every emitted constexpr
    # vertex reference is valid even in a single closed room.
    tail = rooms[-1]
    middle = rooms[views[-1]["destination"] - 1] if views else tail
    entry = rooms[views[0]["destination"] - 1] if views else tail
    return dict(
        surface=entry["surface"],
        nearTop=entry["top"],
        nearBottom=entry["bottom"],
        farTop=middle["top"],
        farBottom=middle["bottom"],
        exitSurface=middle["surface"],
        exitOpening=max(0, len(rooms) - 2),
        terminalTop=tail["top"],
        terminalBottom=tail["bottom"],
    )


def elevation_store(plan, scratch):
    # Each 4 KiB block holds two independent nibble planes. Joined
    # elevations need both planes for the regular and remapped colors.
    # Allocate from the far end to keep compact portal hits in low nibbles.
    ordinary, joined = {}, {}
    for i in reversed(range(len(plan["rooms"]))):
        for key in plan["rooms"][i]["sideKeys"]:
            if i in plan["joined"]:
                joined.setdefault((i, key), len(joined))
            else:
                ordinary.setdefault(key, len(ordinary))
    blocks = (len(ordinary) + 1) // 2
    if scratch and plan["compact"]:
        # Up to two software rooms. The unshifted sampler can use one
        # low nibble per distinct side, including repeated artwork.
        low = {k for i, room in enumerate(plan["rooms"]) if i >= 2 and i not in plan["joined"]
               for k in room["sideKeys"]}
        blocks = max(blocks, len(low))
    slots = []
    for i, room in enumerate(plan["rooms"]):
        pair = []
        for key in room.pop("sideKeys"):
            if i in plan["joined"]:
                slot = 2 * (blocks + joined[i, key])
            else:
                index = ordinary[key]
                slot = 2 * (index % blocks) + index // blocks
            pair.append(slot)
        slots.append(pair)
    plan["elevations"] = slots
    plan["sideBytes"] = max((blocks + len(joined)) * 4096, 20480 if scratch else 0)
    return plan["sideBytes"]


def finish_copies(plan, copies, offset):
    # A floor and its ceiling share one byte per texel. Either face can
    # arrive first since extraction is sorted by source character block.
    packed = True
    savings = 0
    for room in plan["rooms"]:
        if "cache" not in room:
            continue
        base = room["cache"]
        room["cache"] -= savings
        width = room["half"] * 2 >> plan["texelShift"]
        faces = [c for c in copies if base <= c["offset"] < base + width * 192]
        if len(faces) != 3:
            raise ValueError("invalid software cache extent")
        for c in faces:
            c["offset"] -= savings
        if packed:
            savings += width * 64
            faces[2]["offset"] = faces[1]["offset"]
    plan.update(copies=sorted(copies, key=lambda c: c["block"]), textureBytes=offset - savings,
                packedFlats=packed)


def specialize(world):
    """Resolve all depth roles before emitting JSON and C++ from the same plan."""
    plan = world["render_plan"]
    rooms = plan["rooms"]
    views = world["portal_views"] if plan["compact"] else []
    mats, verts = world["materials"], world["vertices"]
    n = len(rooms)
    params = portal_geometry(world)
    nested = len(views) == 2
    layouts = {name: [0] * 4 for name in ("full", "terminal", "reduced")}
    for view in views:
        rank = view["destination"] - 1
        x0, x1, top, bottom = plan["holes"][rank]
        # At the closest possible eye, the live rear room still separates
        # the camera from the software plane. Bound Q12 intermediates at
        # both vertical extremes before specializing Portal::project.
        origin = rooms[rank]
        distance = origin["end"] - origin["start"]
        entry = verts[origin["bottom"]]["y"]
        height = verts[origin["top"]]["y"] - entry
        for target in rooms[rank + 1 :]:
            wall = verts[target["bottom"]]["y"]
            wall_height = verts[target["top"]]["y"] - wall
            ratio = (64 << 16) // wall_height
            scale = ((target["end"] - origin["start"]) * 4096 + distance - 1) // distance
            dv = height * scale // 64
            if height * scale >= 2**31 or dv * ratio >= 2**31:
                raise ValueError("software depth exceeds fixed-point step range")
            for eye in (min(r["low"] for r in rooms[:rank]), max(r["high"] for r in rooms[:rank])):
                for t in (4096, scale):
                    v = (eye - wall) * 4096 + (entry - eye) * t
                    if max(abs(v), abs(v + dv // 2), abs(((v + dv // 2) >> 6) * ratio)) >= 2**31:
                        raise ValueError("software depth exceeds fixed-point projection range")
        y = view["v"]
        key = "terminal" if rank == n - 2 else "full"
        layouts[key] = [x0, x1, y, y + bottom - top]
        if x1 - x0 > 64 or (x1 - x0) * (bottom - top) > 3072:
            raise ValueError("software opening exceeds 64 columns or 48 writable tiles")
        if key == "full":
            mat = mats[rooms[rank]["gate"]]
            # The cheap half-resolution projection divides U about atlas
            # zero. Fall back to full size if the two surrounds would alias.
            if mat["u1"] // 2 <= mat["u0"] and not any(
                k % 16 for k in (mat["u0"], mat["u1"], x0, x1, bottom, top)
            ):
                layouts["reduced"] = [x0 // 2, x1 // 2, y, y + (bottom - top) // 2]
    plan["layouts"] = layouts
    # A continuous joined strip requires the next side plane to be the inner jamb.
    joined = []
    if nested:
        rank = views[0]["destination"] - 1
        if world["openings"][rank]["right"] == rooms[rank + 1]["half"]:
            joined = [rank, rank + 1]
    plan["joined"] = joined
    root = rooms[0]
    inset = world["openings"][0]["right"] if world["openings"] else 0
    params.update(
        hasTerminal=int(bool(views)),
        nested=int(nested),
        joined=int(bool(joined)),
        maxLateral=(root["half"] + inset) // 2,
        pitchLimit=root["end"] - inset,
    )
    plan["portal"] = params

    # Boot copies use the already allocated sidewall store as unpacking scratch.
    offset = elevation_store(plan, views) if plan["compact"] else 0
    copies = []

    def add(mid, transpose=False, reverse=False, *, start=0, span=None):
        nonlocal offset
        mat = mats[mid]
        width = span if span is not None else mat["u1"] - mat["u0"]
        copies.append(
            dict(
                offset=offset,
                u=mat["u0"] + start,
                v=mat["v0"],
                width=width,
                transpose=transpose,
                reverse=reverse,
                block=mat["v0"] // 64,
            )
        )
        offset += width * 64

    params.update(jambOffset=offset, jambWidth=0, jambMargin=0)
    if joined:
        room = rooms[joined[0]]
        mid = room["gate"]
        # The joined OBJ strip never reads the aperture or its lintel.
        # Keep the two margins adjacent in the transposed column store.
        margin = plan["holes"][joined[0]][0] - mats[mid]["u0"]
        add(mid, True, True, span=margin)
        add(mid, True, True, start=mats[mid]["u1"] - mats[mid]["u0"] - margin, span=margin)
        params.update(jambWidth=2 * margin, jambMargin=margin)
    for view in views:
        room = rooms[view["destination"]]
        room["cache"] = offset
        for face in ("gate", "floor", "ceiling"):
            add(room[face], reverse=face == "ceiling")
    if plan["compact"]:
        finish_copies(plan, copies, offset)

    for role, room in (("middle", rooms[-2] if nested else rooms[-1]), ("last", rooms[-1])):
        params.update(
            {
                role + "Width": 2 * room["half"] >> plan["texelShift"],
                role + "Offset": room.get("cache", 0),
                role + "Wall": room.get("wallTint", 0),
                role + "Flat": room.get("flatTint", 0),
            }
        )
    tail = rooms[-1]
    params.update(
        lastTop=tail["high"],
        lastExtent=tail["high"] - tail["low"],
    )
    if nested:
        mid = rooms[-2]
        a = verts[params["nearTop"]]["y"] - verts[params["nearBottom"]]["y"]
        b = verts[params["farTop"]]["y"] - verts[params["farBottom"]]["y"]
        extent = mid["high"] - mid["low"]
        if any(d % 64 for d in (a, b, extent)) or extent // 64 > 128:
            raise ValueError("nested wall projection needs quarter-unit heights up to 32 units")
        params.update(sideHeight=extent // 64, sideTop=mid["high"])
    else:
        params.update(sideHeight=1, sideTop=0)


def allocate_portal_tiles(world, banks, tilemap):
    """Pack static surrounds first. Each hole aliases one row-major writable page."""
    plan = world["render_plan"]
    tiles = [bytes(64)]
    banks.append(tiles)
    indices = {tiles[0]: 0}
    holes = []
    occupied = set()

    def reserve(cell):
        if cell in occupied or tilemap[cell]:
            raise ValueError("portal or trim atlas overlap")
        occupied.add(cell)

    def store(cell, tile):
        if tile not in indices:
            indices[tile] = len(tiles)
            tiles.append(tile)
        tilemap[cell] = indices[tile]

    def surround(view, reduced):
        rank = view.get("source", view["destination"] - 1)
        room = plan["rooms"][rank]
        mat = world["materials"][world["sidedefs"][view["surface"]]["material"]]
        layout = plan["layouts"][
            "reduced" if reduced else "terminal" if view == world["portal_views"][-1] else "full"
        ]
        layout = view.get("layout", layout)
        scale = 2 if reduced else 1
        tint = room["wallTint"]
        hole = []
        for y in range(0, 64 // scale, 8):
            for x in range(mat["u0"] // scale, mat["u1"] // scale, 8):
                cell = (view["v"] + y) // 8 * 128 + x // 8
                reserve(cell)
                if layout[0] <= x < layout[1] and y < layout[3] - layout[2]:
                    hole.append(cell)
                    continue

                def sample(i, j):
                    u, v = (x + i) * scale + scale - 1, (y + j) * scale + scale - 1
                    tile = banks[0][tilemap[v // 8 * 128 + u // 8]]
                    return tile[v % 8 * 8 + u % 8] & 15

                values = [sample(i, j) for j in range(8) for i in range(8)]
                if not all(values):
                    raise ValueError("unexpected transparency outside aperture")
                store(cell, bytes(tint | value for value in values))
        holes.append((view.get("base", 0), hole))

    for view in world["portal_views"]:
        surround(view, False)
    if any(plan["layouts"]["reduced"]):
        surround(world["portal_views"][0], True)
    for trim in plan["trims"]:
        mat = world["materials"][trim["material"]]
        for y in range(trim["first"], 8):
            for x in range(mat["u0"] // 8, mat["u1"] // 8):
                src = banks[0][tilemap[y * 128 + x]]
                dst = (plan["trimV"] // 8 + y) * 128 + x
                reserve(dst)
                store(dst, bytes(trim["tint"] | (c & 15) if c else 0 for c in src))
    capacity = max((base + len(hole) for base, hole in holes), default=0)
    if len(tiles) + capacity > 192:
        raise ValueError("portal page overlaps screen blocks 30 and 31")
    for base, hole in holes:
        for i, cell in enumerate(hole, len(tiles) + base):
            tilemap[cell] = i
    return capacity
