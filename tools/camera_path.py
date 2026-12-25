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
    if not isinstance(path, dict) or set(path) != fields or path["direction"] not in ("left", "right"):
        raise ValueError("invalid camera path fields or direction")
    gates = [g for g in world["openings"] if world["linedefs"][g["linedef"]]["id"] == path["gate"]]
    if len(gates) != 1:
        raise ValueError("camera path must name one opening")
    gate = gates[0]
    rooms = world["render_plan"]["rooms"]
    before = rooms[world["linedefs"][gate["linedef"]]["front_sector"]]
    after = rooms[gate["next"]]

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
    if not (before["start"] < anchors[0] < start < gate["z"] < anchors[1] < end < after["end"]):
        raise ValueError("camera anchors and runner travel must straddle the gate in order")
    if (end-start) % 32 or not 512 <= end-start <= 4096:
        raise ValueError("camera path must span 2..16 units in eighth-unit increments")
    lane = pair("lane", -12, 12)
    if lane[1]-lane[0] < 256:
        raise ValueError("camera lane too narrow")
    limits = [pair("height", 0, 3), pair("pitch", -19, -3, 65536/360),
              pair("fov", 50, 75, 65536/360)]
    if not (gate["bottom"] < limits[0][0] < limits[0][1] < gate["top"]):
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
    return dict(gate=path["gate"], mirror=path["direction"]=="left", anchors=anchors,
                start=start, end=end, lane=lane, limits=limits,
                left=bake(path["left"]), right=bake(path["right"]))


def emit_path(path):
    out = ["namespace cameraPath {", "struct Knot { int16_t right, forward, cosine, sine; };"]
    for name in ("start", "end"):
        out.append(f"inline constexpr int {name} = {path[name]};")
    out.append("inline constexpr bool mirror = " + ("true;" if path["mirror"] else "false;"))
    for name, pair in zip(("anchors", "lane", "height", "pitch", "fov"),
                          (path["anchors"], path["lane"], *path["limits"])):
        out.append(f"inline constexpr int {name}[] = {{{pair[0]}, {pair[1]}}};")
    for side in ("left", "right"):
        out.append(f"inline constexpr Knot {side}[] = {{")
        out.extend("    {" + ", ".join(map(str,row)) + "}," for row in path[side])
        out.append("};")
    return "\n".join(out) + "\n}\n"
