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
    timed = isinstance(path, dict) and "duration" in path
    if timed:
        fields |= {"duration", "exposure"}
    if timed and "side_opening" in path:
        fields.add("side_opening")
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
    if timed:
        ticks = path["duration"]
        if type(ticks) is not int or not 8 <= ticks <= 24 or not gate:
            raise ValueError("a committed gate turn requires 8..24 simulation tics")
        exposure = round(number(path["exposure"], -127, 127)*256)
        if not before["start"] < anchors[0] < start < end < anchors[1] < exposure <= gate["z"]:
            raise ValueError("turn pad and both eyes must precede exposure and the gate")
        if end-start > 4*256 or exposure-end < 3*256:
            raise ValueError("turn needs a compact pad and three units of safe exit")
        if gate["left"] != -gate["right"] or gate["right"] < 320:
            raise ValueError("two-way door needs a centered aperture with boom clearance")
        if any(clearance(world, first, z) < 6*256 for z in range(start-128,end+129,32)):
            raise ValueError("insufficient headroom on turn pad")
        # Check every authored edge, including sub-sample steps and slopes.
        room = world["sectors"][first]
        begin = room["polygon_offset"]
        for edge in world["visibility_chains"][begin:begin+room["polygon_count"]]:
            line = world["linedefs"][edge["linedef"]]
            a,b = (world["vertices"][line[key]] for key in ("v0","v1"))
            if a["z"] < b["z"] and a["z"] <= exposure and b["z"] >= start-128:
                if a["y"] != before["low"] or b["y"] != before["low"]:
                    raise ValueError("turn pad and approach must be level through exposure")
    elif not (before["start"] < anchors[0] < start < anchors[1] < end < after["end"]):
        raise ValueError("camera anchors and travel must alternate inside the selected rooms")
    if gate and not timed and not start < gate["z"] < anchors[1]:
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
    extra = dict(duration=ticks, exposure=exposure) if timed else {}
    if "side_opening" in path and first==1:
        side = path["side_opening"]
        if (not isinstance(side,dict) or set(side) != {"east_pocket","south_pocket"} or
                path["direction"] != "left" or ticks > 10 or end-start != 4*256):
            raise ValueError("shutter requires a folded left turn, 8..10 tics and four-unit anchors")
        extra["side_opening"] = dict(east_pocket=round(number(side["east_pocket"],3,5.125)*256),
                                     south_pocket=round(number(side["south_pocket"],8,10)*256))
    elif "side_opening" in path:
        side = path["side_opening"]
        if (not isinstance(side, dict) or set(side) != {"end_wall","counter_x","counter_z"} or first != 0 or
                path["direction"] != "right" or ticks > 10 or end-start != 4*256):
            raise ValueError("side opening requires the first right bend, 8..10 tics and four-unit anchors")
        # KL2 reaches 620 Q8 on each axis. The unfolded gate is the same
        # aperture seen broadside on entry and head-on on exit.
        if (len(rooms) != 3 or before["start"] != 0 or before["half"] != 12*256 or
                before["high"]-before["low"] != 10*256 or gate["bottom"] != before["low"] or
                gate["top"]-gate["bottom"] != 1600):
            raise ValueError("side opening requires the three-room shop and a floor-level arch")
        lines = {line["id"]: line for line in world["linedefs"]}
        for key in ("Arcade-bed1", "Gallery-bed1"):
            if key not in lines:
                raise ValueError("missing shop counter for side opening")
            a, b = (world["vertices"][lines[key][v]] for v in ("v0", "v1"))
            if a["y"] != b["y"] or a["y"]-gate["bottom"] != 512 or b["z"]-a["z"] != 192:
                raise ValueError("side opening requires level 2 by 0.75 shop counters")
        center = start+620
        wall = round(number(side["end_wall"], 0, 64)*256)
        back = world["vertices"][lines["Arcade-bed1"]["v1"]]["z"]
        # The runner may still be in an outer turn lane before aligning
        # with the opening. Check the landing against that full sweep.
        if lane[0] != -lane[1] or not 3*112+128 <= gate["right"] <= lane[1]:
            raise ValueError("side opening needs a centered lane and clearance for a sprint turn")
        jamb = center-lane[1]
        if jamb <= back:
            raise ValueError(f"Arcade-bed1 ends at {back/256:g}, turn lane begins at {jamb/256:g}. "
                             f"Leave clearance beyond the counter (overlap {(back-jamb)/256:g} units)")
        if not (center+lane[1]+128 <= wall <= center+before["half"] and
                4*256 <= 620+gate["z"]-end < before["half"]):
            raise ValueError("side opening needs a visible jamb and a clear return")
        cx = round(number(side["counter_x"], -6, -4)*256)
        cz = round(number(side["counter_z"], 0, 64)*256)
        # Both chart coordinates must land on level floor, clear of the
        # original rail, at every possible entry and return lane.
        if not (back+256 <= cz <= center-128 and gate["z"]-end+620+128 < lane[1] and
                end-620+cx >= back and center-lane[1] >= back and
                wall-center >= lane[1]+5*256):
            raise ValueError("insufficient level landing or counter clearance for a folded turn")
        extra["side_opening"] = dict(end_wall=wall, counter_x=cx, counter_z=cz)
    return dict(**extra, rooms=[first, last], mirror=path["direction"]=="left", anchors=anchors,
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
    timed = any("duration" in p for p in baked)
    if timed:
        rooms = world["render_plan"]["rooms"]
        if len(baked) != len(rooms)-1 or len(world["openings"]) != len(baked) or len(baked)>2 or any(
                "duration" not in p or p["rooms"] != [i,i+1] for i,p in enumerate(baked)):
            raise ValueError("committed route needs one turn per gate in a linear shop")
        # The last floor may descend beyond the shutter. Its first
        # landing and the two turns still share one cross section.
        if (any((r["half"], r["high"]) != (rooms[0]["half"], rooms[0]["high"]) for r in rooms)
                or any(r["low"] != rooms[0]["low"] for r in rooms[:-1])
                or world["openings"][-1]["bottom"] != rooms[0]["low"]):
            raise ValueError("two-way turns require matching room cross sections")
        if len(baked)!=2 or any("side_opening" not in p for p in baked):
            raise ValueError("both shop turns require side openings")
        left = baked[1]
        shutter = world["openings"][1]
        clearance = shutter["z"]-left["end"]+620
        arch = world["openings"][0]
        run = left["start"]-arch["z"]+620
        east = left["side_opening"]["east_pocket"]
        south = left["side_opening"]["south_pocket"]
        rail = next(line for line in world["linedefs"] if line["id"]=="Gallery-bed1")
        back = world["vertices"][rail["v1"]]["z"]
        if (south < baked[0]["lane"][1] or left["end"]-620-south < back or
                left["start"]+620+east > shutter["z"]):
            raise ValueError("shutter landing would overlap the rail, arch or shutter")
        if run <= rooms[1]["half"] or shutter["right"] >= east:
            raise ValueError("Stockroom would intersect the arch or cut off the Gallery return")
        if (not left["mirror"] or left["end"]-left["start"] != 4*256 or
                not baked[0]["lane"][1] <= clearance < rooms[1]["half"] or
                shutter["bottom"] != rooms[1]["low"] or shutter["top"]-shutter["bottom"] != 1600):
            raise ValueError("Gallery needs a four-unit left bend and room for both openings")
        for p in baked:
            for actor in world.get("map_things", []):
                if p["start"] <= actor["z_q8"] <= p["exposure"]:
                    raise ValueError("keep actors outside the protected turn and exit")
            for c in world.get("covers", []):
                line = world["linedefs"][c["tread"]]
                if (world["vertices"][line["v1"]]["z"]+c["landing"] >= p["start"] and
                    world["vertices"][line["v0"]]["z"]-c["landing"] <= p["end"]):
                    raise ValueError("turn pad overlaps a vault or landing")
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
    timed = "duration" in route[0]
    out = ["namespace cameraPath {", "struct Knot { int16_t right, forward, cosine, sine; };",
           "struct Path {",
           "    int start, end, lane[2], height[2], pitch[2], fov[2];",
           "    bool mirror;",
           "    unsigned image, exitImage;",
           "    const Knot *left, *right;",
           "};"]
    if timed:
        out += ["#define SHOP_FOLDED 1", "struct Pad { int ticks, exposure; };",
                "inline constexpr Pad pads[] = {" + ", ".join(
                    f'{{{p["duration"]}, {p["exposure"]}}}' for p in route) + "};"]
    if "side_opening" in route[0]:
        side = route[0]["side_opening"]
        landing = route[1]["side_opening"]
        out += [f'inline constexpr int eastPocket = {landing["east_pocket"]}, southPocket = {landing["south_pocket"]};']
        out += ["#define SHOP_ELBOW 1",
                "#if defined(SHOP_GAME) && !defined(SHOP_LONGPLAY)",
                "#define SHOP_TEAM 1", "#endif",
                f'inline constexpr int endWall = {side["end_wall"]};',
                f'inline constexpr int counterX = {side["counter_x"]}, counterZ = {side["counter_z"]};']
    images, rails, names = {}, {}, {}
    for i, path in enumerate(route):
        for j, anchor in enumerate(path["anchors"]):
            images[path["exit_image" if j else "image"]] = (anchor, path["rooms"][0 if timed else j])
        for side in ("left", "right"):
            # Repeated shapes (including mirrored turns) share ROM samples.
            key = tuple(map(tuple, path[side]))
            names[i,side] = rails.setdefault(key, f"{side}{i}")
            if names[i,side] != f"{side}{i}":
                continue
            out.append(f"inline constexpr Knot {side}{i}[] = {{")
            out.extend("    {" + ", ".join(map(str,row)) + "}," for row in path[side])
            out.append("};")
    out += [f"inline constexpr unsigned count = {len(route)}, imageCount = {len(images)*(2 if timed else 1)};",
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
