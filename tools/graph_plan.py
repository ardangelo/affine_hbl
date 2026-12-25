"""Allocate the extended profile from the proven, bounded forward routes."""

try:
    from .portal_views import elevation_store, finish_copies
except ImportError:
    from portal_views import elevation_store, finish_copies


def compile_graph(world, profile, rooms, owners, trims, trim_faces, holes, shift, graph):
    cfg = profile["lighting"]
    materials = world["materials"]
    # The foreground is always a single sector. Every live rear exit
    # uses its static surround, so only the front can write bank one.
    palette = [0] * 16
    banks = {}
    cycle = cfg.get("cycle", {})
    if not isinstance(cycle, dict) or type(cycle.get("index", 256)) is not int:
        raise ValueError("invalid surface palette cycle")
    reserved = cycle.get("index", 256) // 16

    def static(level, tag=0):
        key = level, tag
        index = 2 + len(banks)
        if index >= reserved:
            index += 1
        bank = banks.setdefault(key, index)
        if bank >= 16:
            raise ValueError("graph exceeds 15 opaque palette banks")
        palette[bank] = level
        return 16 * bank

    # Adjacent software depths need disjoint tint indices for sprite
    # clipping even when both chambers have identical light levels.
    conflict = set()
    for r in graph["routes"]:
        if len(r["path"]) == 3:
            conflict.add((world["openings"][r["path"][1]]["next"], r["destination"]))
    tags = []
    slots = []
    for i, room in enumerate(rooms):
        light = world["sectors"][i]["light_level"]
        peak = min(31, light + cfg["nearBoost"])
        far = (light * cfg["farSixteenths"] + 8) // 16
        boost = cfg["horizontalBoost"]
        room["peak"] = peak
        slots.append(0 if graph["exits"][i] else 255)
        used = {tags[parent] for parent, child in conflict if child == i}
        tag = next(v for v in range(16) if v not in used)
        tags.append(tag)
        room["wallTint"] = static(far, tag)
        room["flatTint"] = static(min(31, far + boost), tag)
        room["nearFlat"] = static(min(31, peak + boost))
    tints = []
    for mid, material in enumerate(materials):
        i = owners[mid]
        room = rooms[i]
        if material["lighting_group"]:
            tints.append(16 if slots[i] == 0 else static(room["peak"]))
        else:
            tints.append(room["nearFlat"])
    first_v = max(m["v1"] for m in materials)
    trim_v = first_v + 64
    for face in trim_faces:
        world["render_surfaces"][face]["trim_v"] = trim_v
    trim_data = [
        dict(material=m, first=start, tint=static(rooms[owners[m]]["peak"]))
        for m, start in trims.items()
    ]
    return dict(
        rooms=rooms,
        holes=holes,
        palette=palette,
        lighting=cfg,
        tints=tints,
        gateBase=1,
        gateSlots=slots,
        dynamicBanks=1,
        compact=False,
        trimV=trim_v,
        texelShift=shift,
        trims=trim_data,
        bandLow=0,
        bandHigh=0,
        joined=[],
        visibility=graph,
    )


def residency(plan, software):
    """Color the software rooms by possible simultaneous use.

    Reuse a slot only across disjoint roots. Wider chambers go first so a
    smaller successor can use the same storage. All entrances to a merge
    use the same slot. Affine BG data remains available for cache misses.
    """
    rooms = plan["rooms"]
    roots = {i: set() for i in software}
    for route in plan["visibility"]["routes"]:
        if len(route["path"]) >= 2:
            roots[route["destination"]].add(route["root"])
    slots, widths, owners = [], [], {}
    for i in sorted(software, key=lambda i: (-rooms[i]["width"], i)):
        slot = next((j for j, used in enumerate(slots) if roots[i].isdisjoint(used)), len(slots))
        if slot == len(slots):
            widths.append(rooms[i]["width"])
            slots.append(set())
        slots[slot].update(roots[i])
        owners[i] = slot
    # Keep packed, direct access for short maps and large apertures.
    # Charge a full byte per texel and one tag per cached source row.
    static = sum(rooms[i]["width"] * 128 for i in software)
    streamed = sum(w * 192 + 28 for w in widths)
    if streamed >= static or any(v > 32 for v in widths):
        return False
    start = elevation_store(plan, False)
    offsets = []
    for width in widths:
        offsets.append(start)
        start += width * 192
    for i, slot in owners.items():
        rooms[i].update(cache=offsets[slot], slot=slot)
    plan.update(streamSlots=len(slots), copies=[], packedFlats=False, textureBytes=start)
    return True


def specialize_graph(world):
    plan = world["render_plan"]
    graph, rooms = plan["visibility"], plan["rooms"]
    openings, lines = world["openings"], world["linedefs"]
    views, verts = world["portal_views"], world["vertices"]
    software = {r["destination"] for r in graph["routes"] if len(r["path"]) >= 2}
    for i in sorted(software):
        room = rooms[i]
        room["width"] = room["half"] * 2 >> plan["texelShift"]
    # Only adjacent apertures at depths one and two need BG3 copies.
    # All full-scale surrounds share an atlas band. Disjoint U comes
    # from the original authored gate rectangles.
    live = {}
    for route in graph["routes"]:
        path = route["path"]
        if len(path) < 2:
            continue
        edge = path[1]
        gate = openings[edge]
        line = lines[gate["linedef"]]
        source = line["front_sector"]
        origin = rooms[source]
        target = rooms[route["destination"]]
        # Check both projection axes at the closest legal Z. A graph
        # keeps the root on BG2 for the whole frame, including near gates.
        distance = origin["end"] - origin["start"]
        scale = ((target["end"] - origin["start"]) * 4096 + distance - 1) // distance
        h = verts[line["v1"]]["y"] - verts[line["v0"]]["y"]
        root = rooms[route["root"]]
        span = max(
            abs(x - y)
            for x in (root["low"], root["high"])
            for y in (origin["low"], origin["high"], target["low"], target["high"])
        )
        if (
            span * (scale + 4096) >= 2**31
            or h * scale >= 2**31
            or (root["half"] + gate["right"]) * scale >= 2**31
        ):
            raise ValueError("graph exceeds fixed-point projection range")
        for bottom, top in (("bottom", "top"), ("rearBottom", "rearTop")):
            wall = verts[target[bottom]]["y"]
            ratio = (64 << 16) // (verts[target[top]]["y"] - wall)
            dv = h * scale // 64
            if dv * ratio >= 2**31:
                raise ValueError("graph exceeds fixed-point row step")
            for eye in (root["low"], root["high"]):
                for t in (4096, scale):
                    v = (eye - wall) * 4096 + (verts[line["v0"]]["y"] - eye) * t
                    if abs(((v + dv // 2) >> 6) * ratio) >= 2**31:
                        raise ValueError("graph exceeds fixed-point wall projection")
        if len(path) == 2:
            live.setdefault(edge, set()).add(route["root"])
    occupied = {}
    capacity = 0
    for edge, roots in sorted(live.items()):
        gate = openings[edge]
        line = lines[gate["linedef"]]
        face = line["sidedef_offset"]
        x0, x1, y0, y1 = plan["holes"][edge]
        y = plan["trimV"] - 64
        count = (x1 - x0) * (y1 - y0) // 64
        base = 0
        while any(roots & occupied.get(tile, set()) for tile in range(base, base + count)):
            base += 1
        if x1 - x0 > 64 or count + base > 48:
            raise ValueError("simultaneous graph apertures exceed 64 columns or 48 writable tiles")
        for tile in range(base, base + count):
            occupied.setdefault(tile, set()).update(roots)
        capacity = max(capacity, base + count)
        world["render_surfaces"][face]["vista_v"] = y
        views.append(
            dict(
                surface=face,
                destination=gate["next"],
                v=y,
                source=line["front_sector"],
                edge=edge,
                layout=[x0, x1, y, y + y1 - y0],
                base=base,
            )
        )
    plan["pageTiles"] = capacity
    # Tiny, unoccupied vistas behind a second gate can be baked once.
    # The first gate still uses normal BG2/BG3 perspective. Require the
    # gate crossings to have authored camera transitions.
    turns = {tuple(p["rooms"]) for p in world.get("camera_paths", [])}
    if (software and all((v["source"], v["destination"]) in turns for v in views)
            and all(v["layout"][1]-v["layout"][0] <= 16 for v in views)
            and all(len(graph["exits"][i]) <= 1 for i in software)
            and all(actor["sector"] not in software for actor in world["map_things"])
            and all(verts[rooms[i]["bottom"]]["y"] == verts[rooms[i]["rearBottom"]]["y"]
                    and verts[rooms[i]["top"]]["y"] == verts[rooms[i]["rearTop"]]["y"]
                    for i in software)):
        plan.update(bakedVistas=True, pageTiles=0, copies=[], packedFlats=False,
                    textureBytes=elevation_store(plan, False))
    elif not residency(plan, software):
        offset = elevation_store(plan, views)
        finish_copies(plan, [], offset, sorted(software), world["materials"])
    # The final cost also includes compressed art and code. Reject
    # layouts that cannot fit even with those two costs set to zero.
    double_buffers = 2 * (10240 + 6924 + 1288 + 644 + 3542) + 6144
    if plan["textureBytes"] + double_buffers > 256 * 1024:
        raise ValueError("software cache and frame buffers exceed multiboot EWRAM")
