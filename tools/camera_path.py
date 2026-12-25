"""Bake two editable travel curves for the shop's quarter-turn camera."""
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
    limits = [pair("height", 0, 3), pair("pitch", -19, -3, 65536/360),
              pair("fov", 50, 75, 65536/360)]
    if gate and not (gate["bottom"] < limits[0][0] < limits[0][1] < gate["top"]):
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


def compile_route(doc, world):
    source = paths(doc)
    if not isinstance(source, list) or not source:
        raise ValueError("expected a nonempty camera_paths array")
    route = []
    image = 0
    for item in source:
        path = compile_path(item, world)
        if route:
            prev = route[-1]
            if path["start"] < prev["end"] or path["anchors"][0] < prev["anchors"][1]:
                raise ValueError("camera paths must be ordered without overlap")
            if path["start"] == prev["end"]:
                if (path["anchors"][0] != prev["anchors"][1] or
                        path["rooms"][0] != prev["rooms"][1]):
                    raise ValueError("joined camera paths need a shared room and anchor")
                for a, b in zip([prev["lane"], *prev["limits"]], [path["lane"], *path["limits"]]):
                    if max(a[0], b[0]) >= min(a[1], b[1]):
                        raise ValueError("joined camera ranges must overlap")
            elif path["anchors"][0] != prev["anchors"][1]:
                image += 1
        path["image"] = image
        image += 1
        route.append(path)
    if image >= 8:
        raise ValueError("camera route exceeds the eight cached views available on GBA")
    return route


def emit_route(route):
    out = ["namespace cameraPath {", "struct Knot { int16_t right, forward, cosine, sine; };",
           "struct Path {",
           "    int start, end, lane[2], height[2], pitch[2], fov[2];",
           "    bool mirror;",
           "    unsigned image;",
           "    const Knot *left, *right;",
           "};"]
    images = {}
    for i, path in enumerate(route):
        for j, anchor in enumerate(path["anchors"]):
            images[path["image"]+j] = (anchor, path["rooms"][j])
        for side in ("left", "right"):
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
                   f'{str(path["mirror"]).lower()}, {path["image"]}, left{i}, right{i}}},')
    return "\n".join(out) + "\n};\n}\n"
