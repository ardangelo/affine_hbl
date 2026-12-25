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


def finish_copies(plan, copies, offset, software, materials):
    # Gate, then a pair of flat faces sharing the low and high nibbles.
    for i in software:
        room = plan["rooms"][i]
        room["cache"] = offset
        width = room["half"] * 2 >> plan["texelShift"]
        for name in ("gate", "floor", "ceiling"):
            mat = materials[room[name]]
            copies.append(dict(offset=offset + (0 if name == "gate" else width * 64),
                               u=mat["u0"], v=mat["v0"], width=width, transpose=False,
                               reverse=name == "ceiling", block=mat["v0"] // 64))
        offset += width * 128
    plan.update(copies=sorted(copies, key=lambda c: c["block"]), textureBytes=offset,
                packedFlats=True)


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

    if plan["compact"]:
        params.update(jambOffset=offset, jambWidth=0, jambMargin=0)
        if joined:
            # Only the margins can be sampled by the joined strip.
            mat = mats[rooms[joined[0]]["gate"]]
            margin = plan["holes"][joined[0]][0] - mat["u0"]
            for start in (mat["u0"], mat["u1"] - margin):
                copies.append(dict(offset=offset, u=start, v=0, width=margin,
                                   transpose=True, reverse=True, block=0))
                offset += margin * 64
            params.update(jambWidth=2 * margin, jambMargin=margin)
        finish_copies(plan, copies, offset, [v["destination"] for v in views], mats)
    else:
        params.update(jambOffset=0, jambWidth=0, jambMargin=0)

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


def baked_pixel(world, faces, view, u, v):
    """Sample a distant static aisle from the center of its approach."""
    plan = world["render_plan"]
    gate = world["openings"][view["edge"]]
    z = plan["rooms"][view["source"]]["start"]
    y = gate["bottom"] + 1152  # Q8 reference eye, 4.5 units above the sill
    left, right, top, bottom = view["layout"]
    dx = ((u + .5 - (left+right)/2) * (1 << plan["texelShift"])) / (gate["z"]-z)
    dy = (gate["bottom"] + (v+.5)*(gate["top"]-gate["bottom"])/(bottom-top) - y)/(gate["z"]-z)
    room_id = gate["next"]
    while True:
        room = plan["rooms"][room_id]
        half, lo, hi = room["half"], room["low"], room["high"]
        end = room["end"]-z
        wall = half/abs(dx) if dx else end
        flat = ((hi if dy > 0 else lo)-y)/dy if dy else end
        d = min(end, wall, flat)
        at = (z+d-room["start"])/(room["end"]-room["start"])
        if d == wall and wall < end:
            side = int(dx > 0)
            image = faces[room["walls"][side]]
            a, b = (1-at if side else at), (hi-y-dy*d)/(hi-lo)
            tint = room["wallTint"]
        else:
            kind = "gate" if d == end else "floor" if dy < 0 else "ceiling"
            image = faces[world["materials"][room[kind]]["id"]]
            a = .5 + dx*d/(2*half)
            b = (y+dy*d-lo)/(hi-lo) if d == end else at if dy < 0 else 1-at
            tint = room["wallTint" if d == end else "flatTint"]
        color = image.getpixel((max(0, min(int(a*image.width), image.width-1)),
                                max(0, min(int(b*64), 63))))
        if color:
            return tint | color
        room_id = world["openings"][world["sectors"][room_id]["opening"]]["next"]


def allocate_portal_tiles(world, banks, tilemap, faces):
    """Pack static surrounds and far views before assigning any writable pages."""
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
                    if plan.get("bakedVistas"):
                        store(cell, bytes(baked_pixel(world, faces, view, x+i, y+j)
                                          for j in range(8) for i in range(8)))
                    else:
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
        if hole:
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
