"""Compile editable quarter turns along the BSP opening graph."""
import math


def number(value, low, high):
    if type(value) not in (int, float) or not low <= value <= high:
        raise ValueError(f"camera path needs a number in [{low}, {high}]")
    return value


def smooth(values, index, t):
    # Monotone cubic Hermite. A zero derivative at a reversal keeps the
    # operator within each interval, including the widest part of the arc.
    def tangent(i):
        if not 0 < i < len(values)-1:
            return 0
        a = values[i] - values[i-1]
        b = values[i+1] - values[i]
        return 2*a*b/(a+b) if a*b > 0 else 0
    return (values[index] + (values[index+1]-values[index])*t*t*(3-2*t)
            + t*(1-t)*((1-t)*tangent(index) - t*tangent(index+1)))


def clearance(world, room, z):
    # Match spatial::sample at a point, rounding each boundary inward.
    sector = world["sectors"][room]
    start = sector["polygon_offset"]
    floor, ceiling = -32768, 32768
    for edge in world["visibility_chains"][start:start+sector["polygon_count"]]:
        line = world["linedefs"][edge["linedef"]]
        a,b = (world["vertices"][line[key]] for key in ("v0", "v1"))
        if a["z"] == b["z"] or not min(a["z"],b["z"]) <= z <= max(a["z"],b["z"]):
            continue
        n = (b["y"]-a["y"])*(z-a["z"])
        span = b["z"]-a["z"]
        if span > 0:
            floor = max(floor, a["y"]-(-n//span))
        else:
            ceiling = min(ceiling, a["y"]+n//span)
    return ceiling-floor


def compile_path(path, world):
    fields = {"gate", "direction", "anchors", "travel", "lane", "height", "pitch", "fov",
              "left", "right"}
    if isinstance(path, dict) and "room" in path:
        fields = fields - {"gate"} | {"room"}
    if not isinstance(path, dict) or set(path) != fields or path["direction"] not in ("left", "right"):
        raise ValueError("invalid camera path fields or direction")
    rooms = world["render_plan"]["rooms"]
    if "gate" in path:
        gates = [g for g in world["openings"] if world["linedefs"][g["linedef"]]["id"] == path["gate"]]
        if len(gates) != 1:
            raise ValueError("camera path must name one opening")
        gate = gates[0]
        first = world["linedefs"][gate["linedef"]]["front_sector"]
        last = gate["next"]
    else:
        ids = [i for i, s in enumerate(world["sectors"]) if s["id"] == path["room"]]
        if len(ids) != 1:
            raise ValueError("camera path must name one room")
        first = last = ids[0]
        gate = None
    before, after = rooms[first], rooms[last]

    def pair(name, lo, hi, scale=256):
        v = path[name]
        if not isinstance(v, list) or len(v) != 2:
            raise ValueError(f"expected two camera path {name} values")
        a, b = [round(number(x, lo, hi)*scale) for x in v]
        if a >= b:
            raise ValueError(f"inverted or empty camera path {name}")
        return [a, b]

    anchors = pair("anchors", -127, 127)
    start, end = pair("travel", -127, 127)
    if not (before["start"] < anchors[0] < start < anchors[1] < end < after["end"]):
        raise ValueError("camera anchors and travel must alternate inside the selected rooms")
    if gate and not start < gate["z"] < anchors[1]:
        raise ValueError("camera anchors and runner travel must straddle the gate in order")
    if (end-start) % 32 or not 512 <= end-start <= 4096:
        raise ValueError("camera path must span 2..16 units in eighth-unit increments")
    lane = pair("lane", -12, 12)
    if lane[1]-lane[0] < 256:
        raise ValueError("camera lane too narrow")
    # On stacked profiles heights are measured from the runner's floor.
    stacked = any(len(edges)>1 for edges in exits(world))
    limits = [pair("height", 0, 8 if stacked else 3), pair("pitch", -19, -3, 65536/360),
              pair("fov", 50, 75, 65536/360)]
    if stacked and any(clearance(world, room, z) <= max(1152, limits[0][1])
                       for room,z in zip((first,last), anchors)):
        raise ValueError("camera anchor lacks floor-to-ceiling clearance")
    if gate:
        bottom = gate["bottom"] if stacked else 0
        if not (gate["bottom"] < bottom+limits[0][0] < bottom+limits[0][1] < gate["top"]):
            raise ValueError("camera height exceeds gate")
    count = (end-start)//32

    def bake(keys):
        if not isinstance(keys, list) or not 3 <= len(keys) <= 17:
            raise ValueError("camera path needs 3..17 equally spaced knots")
        for knot in keys:
            if not isinstance(knot, list) or len(knot) != 3:
                raise ValueError("expected right, forward and yaw at each camera knot")
            number(knot[0], -2, 4)
            number(knot[1], -4, 2)
            number(knot[2], 0, 90)
        if keys[0] != [0, -2.421875, 0] or keys[-1] != [2.421875, 0, 90]:
            raise ValueError("camera endpoints must match KL2 quarter-turn anchors")
        if any(a[2] > b[2] for a,b in zip(keys, keys[1:])):
            raise ValueError("camera yaw must progress toward the exit")
        rows = []
        axes = list(zip(*keys))
        for i in range(count+1):
            u = i*(len(keys)-1)/count
            j = min(int(u), len(keys)-2)
            x, z, yaw = [smooth(axis, j, u-j) for axis in axes]
            angle = math.radians(yaw)
            rows.append([round(x*256), round(z*256), round(math.cos(angle)*4096),
                         round(math.sin(angle)*4096)])
        return rows
    return dict(rooms=[first, last], mirror=path["direction"]=="left", anchors=anchors,
                start=start, end=end, lane=lane, limits=limits,
                left=bake(path["left"]), right=bake(path["right"]))


def paths(doc):
    if "camera_path" in doc:
        if "camera_paths" in doc:
            raise ValueError("declare only one camera route")
        return [doc["camera_path"]]
    return doc.get("camera_paths", [])


def exits(world):
    edges = [[] for _ in world["sectors"]]
    for gate in world["openings"]:
        edges[world["linedefs"][gate["linedef"]]["front_sector"]].append(gate)
    return edges


def routes(paths, world):
    # The BSP is a forward DAG. Enumerate walks in lower-before-upper order.
    # A common segment is authored once and referenced by both walks.
    edges = exits(world)
    result = []

    def walk(rooms, names):
        outgoing = edges[rooms[-1]]
        if outgoing:
            for gate in sorted(outgoing, key=lambda g: g["bottom"]):
                dest = gate["next"]
                label = [world["sectors"][dest]["id"]] if len(outgoing)>1 else []
                walk(rooms+[dest], names+label)
            return
        indices = [i for i,p in enumerate(paths) if all(r in rooms for r in p["rooms"])]
        if not indices:
            raise ValueError("each branch needs a camera path")
        result.append(dict(name=" / ".join(names) or "Main", rooms=rooms, indices=indices))

    walk([0], [])
    return result


def compile_route(doc, world):
    source = paths(doc)
    if not isinstance(source, list) or not source:
        raise ValueError("expected a nonempty camera_paths array")
    baked = [compile_path(item, world) for item in source]
    images = {}
    for p in baked:
        for field, room, z in zip(("image", "exit_image"), p["rooms"], p["anchors"]):
            p[field] = images.setdefault((room,z), len(images))
    if len(images)>8:
        raise ValueError("camera route exceeds the eight cached views available on GBA")

    # All curves meeting at the same view and travel coordinate share
    # one envelope, including parallel siblings and a common continuation.
    nodes = {}
    for p in baked:
        for key in ((p["image"],p["start"]), (p["exit_image"],p["end"])):
            nodes.setdefault(key, []).append([p["lane"], *p["limits"]])
    for group in nodes.values():
        for ranges in zip(*group):
            if max(lo for lo,_ in ranges) >= min(hi for _,hi in ranges):
                raise ValueError("joined camera ranges must overlap")

    headings = {}
    for route in routes(baked, world):
        prev = None
        turns = {}
        for i in route["indices"]:
            p = baked[i]
            if prev:
                if p["start"] < prev["end"] or p["anchors"][0] < prev["anchors"][1]:
                    raise ValueError("camera paths must be ordered without overlap along each branch")
                if p["start"] == prev["end"] and p["image"] != prev["exit_image"]:
                    raise ValueError("joined camera paths need a shared room and anchor")
            room = p["rooms"][0]
            turns[room] = turns.get(room, 0) + (-1 if p["mirror"] else 1)
            prev = p
        # Compare the arriving heading even when a straight follows the
        # merge and no shared camera image is needed in that room.
        heading = 0
        for room in route["rooms"]:
            if headings.setdefault(room, heading) != heading:
                raise ValueError("camera headings disagree at the merge")
            heading += turns.get(room, 0)

    # A fork and its merge each have one common endpoint, even when
    # the intermediate anchor Z values coincide in the two distinct arms.
    for edges in exits(world):
        if len(edges) != 2:
            continue
        arms = [g["next"] for g in edges]
        for side, label in ((0, "fork"), (1, "merge")):
            group = [p for p in baked if p["rooms"][0] != p["rooms"][1]
                     and p["rooms"][1-side] in arms]
            if not group:
                continue
            endpoint = "exit_image" if side else "image"
            travel = "end" if side else "start"
            targets = sorted(p["rooms"][1-side] for p in group)
            if targets != sorted(arms) or len({(p[endpoint],p[travel]) for p in group}) != 1:
                raise ValueError(f"both camera arms must share the {label} anchor and travel endpoint")
    return baked


def emit_route(route, walks):
    out = ["namespace cameraPath {", "struct Knot { int16_t right, forward, cosine, sine; };",
           "struct Path {",
           "    int start, end, lane[2], height[2], pitch[2], fov[2];",
           "    bool mirror;",
           "    unsigned image, exitImage;",
           "    const Knot *left, *right;",
           "};"]
    images, rails, names = {}, {}, {}
    for i, path in enumerate(route):
        for j, anchor in enumerate(path["anchors"]):
            images[path["exit_image" if j else "image"]] = (anchor, path["rooms"][j])
        for side in ("left", "right"):
            # Repeated shapes (including mirrored turns) share ROM samples.
            key = tuple(map(tuple, path[side]))
            names[i,side] = rails.setdefault(key, f"{side}{i}")
            if names[i,side] != f"{side}{i}":
                continue
            out.append(f"inline constexpr Knot {side}{i}[] = {{")
            out.extend("    {" + ", ".join(map(str,row)) + "}," for row in path[side])
            out.append("};")
    out += [f"inline constexpr unsigned count = {len(route)}, imageCount = {len(images)};",
            "struct Image { int z; unsigned room; };",
            "inline constexpr Image images[] = {" + ", ".join(
                f"{{{z}, {room}}}" for z,room in images.values()) + "};",
            "inline constexpr Path paths[] = {"]
    for i, path in enumerate(route):
        pairs = ", ".join(f"{{{a}, {b}}}" for a,b in (path["lane"], *path["limits"]))
        out.append(f'    {{{path["start"]}, {path["end"]}, {pairs}, '
                   f'{str(path["mirror"]).lower()}, {path["image"]}, {path["exit_image"]}, '
                   f'{names[i,"left"]}, {names[i,"right"]}}},')
    out += ["};", "struct Route { uint16_t rooms; uint8_t size, indices[count]; };",
            "inline constexpr Route routes[] = {"]
    for walk in walks:
        mask = sum(1<<r for r in walk["rooms"])
        ids = ", ".join(map(str,walk["indices"]))
        out.append(f'    {{{mask}, {len(walk["indices"])}, {{{ids}}}}},')
    return "\n".join(out) + "\n};\n}\n"
