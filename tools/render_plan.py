"""Specialize the two live affine layers and at most two software depths."""

try:
    from .graph_plan import compile_graph
except ImportError:
    from graph_plan import compile_graph

Q = 256
INVALID = 65535


def require(condition, message):
    if not condition:
        raise ValueError(message)


def compile_profile(world, assets, authored, graph):
    sectors, vertices = world["sectors"], world["vertices"]
    lines, sides = world["linedefs"], world["sidedefs"]
    materials, openings = world["materials"], world["openings"]
    profile = assets["profile"]
    kinds = profile["kinds"]
    n = len(sectors)
    require(1 <= n <= 16, "sector ID exceeds four-bit lighting field")
    exits = graph["exits"]
    branched = any(len(row) > 1 for row in exits)
    incoming = [[] for _ in sectors]
    for gate in openings:
        incoming[gate["next"]].append(gate)
    require(all(incoming[1:]), "all sectors must be reachable from the first sector")
    require(
        sum(line["back_sector"] != INVALID for line in lines) == len(openings),
        "every connection needs a rectangular forward opening",
    )
    software = {r["destination"] for r in graph["routes"] if len(r["path"]) >= 2}
    require(not world["portal_views"], "software views are derived from forward depth")
    require(
        set(profile["kinds"].get(m["id"]) for m in materials) <= {"gate", "floor", "ceiling"},
        "missing affine face definitions",
    )
    owners = {}
    rooms, trims, holes = [], {}, []
    trim_faces = []
    density = world["layers"][world["layer_stacks"][0]]["texels_per_unit"]
    require(density in (2 * Q, 4 * Q, 8 * Q), "density must be 2, 4 or 8 texels per unit")
    # Convert a Q8 world distance to a horizontal texel count with one shift.
    texel_shift = 8 - ((density // Q).bit_length() - 1)
    used = set()
    floor_max, ceiling_min = -(2**31), 2**31
    for i, sector in enumerate(sectors):
        name = sector["id"]
        start = sector["polygon_offset"]
        edges = world["visibility_chains"][start : start + sector["polygon_count"]]
        layer = world["layers"][world["layer_stacks"][sector["stack_offset"]]]
        half = -layer["x_offset"]
        require(2 * half == layer["x_width"], f"{name}: side planes must be centered")
        require(layer["texels_per_unit"] == density, f"{name}: density must be uniform")
        points = [vertices[j] for j in world["sector_polygon_vertices"][start : start + len(edges)]]
        lo, hi = min(p["z"] for p in points), max(p["z"] for p in points)
        low, high = min(p["y"] for p in points), max(p["y"] for p in points)
        require(all(gate["z"] == lo for gate in incoming[i]), f"{name}: sectors must be contiguous in Z")
        require(
            sum(max(0, e["dz"]) for e in edges) == hi - lo
            and sum(min(0, e["dz"]) for e in edges) == lo - hi,
            f"{name}: floor and ceiling must be monotone in Z",
        )
        walls = [authored[i].get(k) for k in ("left_wall", "right_wall")]
        require(all(kinds.get(w) == "side" for w in walls), f"{name}: missing side elevation")
        room = dict(
            sideUV=[[64 * (2 * (i % 8) + j), 512 + 64 * (i // 8)] for j in range(2)],
            start=lo,
            end=hi,
            low=low,
            high=high,
            half=half,
            walls=walls,
            sideKeys=[profile["sideKeys"][name][s] for s, name in enumerate(walls)],
        )
        rooms.append(room)
        ends = []
        for e in edges:
            line = lines[e["linedef"]]
            a, b = vertices[line["v0"]], vertices[line["v1"]]
            require(e["surface"] != INVALID, f"{name}: missing primary surface")
            used.add(e["surface"])
            side = sides[e["surface"]]
            require(side["texture_v1"] > side["texture_v0"], f"{name}: expected increasing V")
            mid = side["material"]
            mat = materials[mid]
            require(
                owners.setdefault(mid, i) == i,
                f"{name}: shared material needs a distinct atlas copy for each room palette",
            )
            kind = kinds[mat["id"]]
            require((kind == "gate") == (e["dz"] == 0), f"{name}: wall/flat assignment")
            if e["dz"]:
                require(
                    kind == ("floor" if e["dz"] > 0 else "ceiling"),
                    f"{name}: flat orientation disagrees with sidedef",
                )
                if kind == "floor":
                    floor_max = max(floor_max, a["y"], b["y"])
                else:
                    ceiling_min = min(ceiling_min, a["y"], b["y"])
                if i in software:
                    require(
                        (side["texture_v0"], side["texture_v1"]) == (0, 64 * Q),
                        f"{name}: software flats must span the full face",
                    )
                    room[kind] = mid
            elif a["z"] == hi:
                require(
                    a["y"] < b["y"]
                    and side["side"] == 0
                    and (side["texture_v0"], side["texture_v1"]) == (0, 64 * Q),
                    f"{name}: need an upright forward wall mapped bottom to top",
                )
                ends.append(
                    dict(
                        endLine=e["linedef"],
                        bottom=line["v0"],
                        top=line["v1"],
                        gate=mid,
                        surface=e["surface"],
                    )
                )
            elif e["destination"] == INVALID:
                # A riser stays static even when it spans the full texture.
                hole = profile["holes"].get(mat["id"])
                require(
                    not hole or side["texture_v0"] >= (hole[3] - mat["v0"]) * Q,
                    "trim crosses transparent aperture",
                )
                first = side["texture_v0"] // (8 * Q)
                trims[mid] = min(first, trims.get(mid, 8))
                trim_faces.append(e["surface"])
        require(
            1 <= len(ends) <= 2 and len(ends) == max(1, len(exits[i])),
            f"{name}: need a terminal face or one or two upright exits",
        )
        ends.sort(key=lambda face: vertices[face["bottom"]]["y"])
        room.update(ends[0])
        room["top"] = ends[-1]["top"]
        if len(ends) == 2:
            require(ends[0]["top"] == ends[1]["bottom"], f"{name}: split exits must meet")
            require(i not in software, f"{name}: fork must be in a live affine layer")
            require(
                ends[0]["gate"] != ends[1]["gate"], f"{name}: each exit needs distinct art placement"
            )
        a, b = vertices[room["bottom"]], vertices[room["top"]]
        require(
            all(a["y"] - (hi - p["z"]) <= p["y"] <= b["y"] + hi - p["z"] for p in points),
            f"{name}: pitched depth exceeds far edge bound",
        )
        if i in software:
            require(
                len(edges) == 3 + len(incoming[i]) and "floor" in room and "ceiling" in room,
                f"{name}: software depth requires straight floor and ceiling",
            )
        if i in software:
            rear = [
                j
                for j in world["sector_polygon_vertices"][start : start + len(edges)]
                if vertices[j]["z"] == lo
            ]
            room["rearBottom"] = min(rear, key=lambda v: vertices[v]["y"])
            room["rearTop"] = max(rear, key=lambda v: vertices[v]["y"])
        for index in exits[i]:
            gate = openings[index]
            face = next((f for f in ends if f["endLine"] == gate["linedef"]), None)
            require(face and gate["left"] == -gate["right"], f"{name}: need a centered exit")
            a, b = vertices[face["bottom"]], vertices[face["top"]]
            require(gate["bottom"] == a["y"], f"{name}: opening must start at floor")
            mat = materials[face["gate"]]
            require(gate["top"] > gate["bottom"], f"{name}: degenerate opening")
            hole = profile["holes"].get(mat["id"])
            require(
                hole
                and hole[0] + hole[1] == mat["u0"] + mat["u1"]
                and hole[2] == mat["v0"]
                and (hole[1] - hole[0]) << texel_shift == 2 * gate["right"]
                and abs((gate["top"] - a["y"]) * 64 - (hole[3] - hole[2]) * (b["y"] - a["y"])) <= 32,
                f"{name}: opening and indexed mask disagree",
            )
            holes.append(hole)
        if not exits[i]:
            require(
                materials[room["gate"]]["id"] not in profile["holes"],
                f"{name}: terminal wall must be opaque",
            )

    require(len(used) == len(sides), "profile accepts primary-layer sidedefs only")
    for gate in openings:
        require(gate["right"] <= rooms[gate["next"]]["half"], "opening wider than destination")
    require(len(owners) == len(materials), "unbound material in profile")
    for side, surface in zip(sides, world["render_surfaces"]):
        surface["kind"] = kinds[materials[side["material"]]["id"]]
    if branched:
        validate_forks(world, rooms, exits)
    if n > 4 or branched or graph.get("folded"):
        plan = compile_graph(world, profile, rooms, owners, trims, trim_faces, holes, texel_shift, graph)
        if graph.get("folded"):
            # Linear sector order permits the same clear-band lookup as compact maps.
            plan.update(bandLow=floor_max, bandHigh=ceiling_min)
        return plan
    # Allocate 16-color banks by role. Keep the dynamic gate banks contiguous.
    # Zero is transparent. Bank 1 and any space after the distant flats
    # can hold trim. Only rooms after the first need distant wall shades.
    gate_base = n + 1
    far_flat = 3 * n + 1
    free = [1] + list(range(15, far_flat + max(0, n - 2) - 1, -1))
    trim_banks = dict.fromkeys(owners[m] for m in trims)
    require(len(trim_banks) <= len(free), "insufficient BG palette banks for trim")
    palette = [0] * 16
    light = profile["lighting"]
    tints = []
    for i, room in enumerate(rooms):
        level = sectors[i]["light_level"]
        peak = min(31, level + light["nearBoost"])
        far = (level * light["farSixteenths"] + 8) // 16
        boost = light["horizontalBoost"]
        palette[gate_base + i] = peak
        palette[gate_base + n + i] = min(31, peak + boost)
        if i:
            palette[1 + i] = far
            room["wallTint"] = (1 + i) * 16
        if i in software:
            palette[far_flat + i - 2] = min(31, far + boost)
            room["flatTint"] = (far_flat + i - 2) * 16
    for mid in range(len(materials)):
        tints.append((gate_base + owners[mid] + (0 if materials[mid]["lighting_group"] else n)) * 16)
    for owner, bank in zip(trim_banks, free):
        trim_banks[owner] = bank
        palette[bank] = palette[gate_base + owner]
    first_v = max(m["v1"] for m in materials)
    for i in range(1, n - 1):
        surface = rooms[i]["surface"]
        world["render_surfaces"][surface]["vista_v"] = first_v
        world["portal_views"].append(dict(surface=surface, destination=i + 1, v=first_v))
        first_v += 64
    require(first_v + 64 <= 512, "no space for trim in affine map")
    for face in trim_faces:
        world["render_surfaces"][face]["trim_v"] = first_v
    return dict(
        rooms=rooms,
        holes=holes,
        palette=palette,
        lighting=light,
        tints=tints,
        gateBase=gate_base,
        gateSlots=list(range(n - 1)) + [255],
        dynamicBanks=n - 1,
        compact=True,
        trimV=first_v,
        texelShift=texel_shift,
        trims=[dict(material=m, first=trims[m], tint=trim_banks[owners[m]] * 16) for m in trims],
        bandLow=floor_max,
        bandHigh=ceiling_min,
    )


def validate_forks(world, rooms, exits):
    vertices, gates = world["vertices"], world["openings"]
    for outgoing in exits:
        if len(outgoing) != 2:
            continue
        low, high = sorted((gates[j] for j in outgoing), key=lambda g: g["bottom"])
        a, b = low["next"], high["next"]
        lower, upper = rooms[a], rooms[b]
        require(
            a != b and lower["end"] == upper["end"] and low["right"] == high["right"],
            "fork needs separate destinations with equal lengths and aperture widths",
        )
        require(
            world["sectors"][a]["light_level"] == world["sectors"][b]["light_level"],
            "sibling walls share one OBJ light bank",
        )
        require(
            all(world["sectors"][j]["polygon_count"] == 4 for j in (a, b))
            and vertices[lower["top"]]["y"] <= vertices[upper["bottom"]]["y"],
            "fork needs two non-overlapping trapezoids",
        )
        require(
            not exits[a]
            and not exits[b]
            or len(exits[a]) == len(exits[b]) == 1
            and gates[exits[a][0]]["next"] == gates[exits[b][0]]["next"],
            "fork arms must terminate together or rejoin the same sector",
        )


def balance_flats(world, tilemap):
    """Preserve authored UVs when possible. On overflow, repack whole
    flat faces by exact tinted tile usage into the two flat blocks."""
    mats = world["materials"]
    tints = world["render_plan"]["tints"]
    faces = {}
    used = {64: set(), 128: set()}
    for i, mat in enumerate(mats):
        if mat["v0"] not in used:
            continue
        rows = []
        for y in range(mat["v0"], mat["v1"], 8):
            start = y // 8 * 128 + mat["u0"] // 8
            rows.append(tilemap[start:start + (mat["u1"] - mat["u0"]) // 8])
        ids = {(tints[i], tile) for row in rows for tile in row if tile != 1}
        faces[i] = (ids, rows)
        used[mat["v0"]].update(ids)
    if max(map(len, used.values())) < 256:
        return

    # One tile per bank is reserved for transparency. Prefer a bank that
    # already contains the same pixels, then the less occupied one.
    used = {64: set(), 128: set()}
    cursor = {64: 0, 128: 0}
    tilemap[8 * 128:24 * 128] = [1] * (16 * 128)
    for i in sorted(faces, key=lambda j: -len(faces[j][0])):
        ids, rows = faces[i]
        width = len(rows[0]) * 8
        fits = [v for v in used if cursor[v] + width <= 512 and len(used[v] | ids) < 256]
        require(fits, "flat atlas cannot fit two affine character blocks")
        v = min(fits, key=lambda b: (len(ids - used[b]), len(used[b]), cursor[b]))
        u = cursor[v]
        mats[i].update(u0=u, v0=v, u1=u + width, v1=v + 64)
        for j, row in enumerate(rows):
            start = (v // 8 + j) * 128 + u // 8
            tilemap[start:start + len(row)] = row
        cursor[v] += width
        used[v].update(ids)
    for side, surface in zip(world["sidedefs"], world["render_surfaces"]):
        mat = mats[side["material"]]
        surface.update(material_u0=mat["u0"], material_v0=mat["v0"], material_v1=mat["v1"])
    world["analysis"]["repacked_flats"] = True
