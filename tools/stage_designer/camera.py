"""Turn controls in the unfolded map and a local, enlarged top view of the swing."""
import json
import math

import bpy
from bpy.props import BoolProperty, EnumProperty, FloatProperty, IntProperty

from . import stage
from ..camera_path import paths, smooth

SIDES = ("left", "right")
SCALES = {"height": (0, 3), "pitch": (-19, -3), "fov": (50, 75)}
RANGES = ("anchors", "travel", "lane", *SCALES)
ROLES = ("rail", "range", "turn")
# The diagram is separate from the unfolded map. One local unit spans 2.4 grid units.
CX, CY, SCALE = 19, 21, 2.4


class Preview(bpy.types.PropertyGroup):
    branch: IntProperty(default=0, min=0)
    active: BoolProperty(default=False)
    progress: FloatProperty(name="Crossing", min=0, max=100, default=50, subtype='PERCENTAGE')
    runner: FloatProperty(name="Runner X", min=-5.5, max=5.5, precision=2)
    gait: EnumProperty(name="Movement", items=[('WALK', "Walk", ""), ('RUN', "Sprint", ""),
                                               ('AIM', "Aim", "Raise the weapon over eight tics")])
    handheld: BoolProperty(name="Handicam", default=True)
    reverse: BoolProperty(name="Reverse", description="Start at the exit and retrace the selected route")
    effect: EnumProperty(name="At midpoint", items=[
        ('NONE', "No impulse", ""), ('RECOIL', "Recoil", ""), ('HIT', "Impact", ""),
        ('LOAD', "Reload", "")])
    rate: EnumProperty(name="Playback", default='1', items=[
        ('1', "Real time", ""), ('2', "Half speed", ""), ('4', "Quarter speed", "")])

    def request(self, selected):
        return (1+self.branch, round(self.runner*256), round(self.progress*100),
                ('WALK', 'RUN', 'AIM').index(self.gait), int(self.handheld), int(self.reverse),
                ('NONE', 'RECOIL', 'HIT', 'LOAD').index(self.effect), selected)


def xy(x, y):
    return CX + SCALE*x, CY + SCALE*y


def bounds(ob, name):
    return (0, 8) if name == "height" and ob["stacked"] else SCALES[name]


def scale_x(ob, name, value):
    low, high = bounds(ob, name)
    return 14 + 12*(value-low)/(high-low)


def chart_z(ob, z):
    return (z-ob["center"])*ob["scale_z"]+16


def range_position(root, name, value, gate):
    if name in SCALES:
        return scale_x(root, name, value), 12 - 1.8*list(SCALES).index(name), 1
    if name == "lane":
        return value, chart_z(root, gate), 1
    return -9 if name == "anchors" else 9, chart_z(root, value), 1


def range_value(ob):
    name = ob.get("source", "").split('.')[0]
    if name in SCALES:
        low, high = bounds(ob, name)
        return low + (ob.location.x-14)*(high-low)/12
    if name == "lane":
        return ob.location.x
    delta = (ob.location.y-ob["origin"][1])/ob["scale_z"]
    if name == "travel":
        # Span must stay an integer number of eighths, even on a free drag.
        delta = round(delta*8)/8
    return ob["original_z"] + delta


def set_range(ob, value):
    name = ob.get("source", "").split('.')[0]
    if name in SCALES:
        ob.location.x = scale_x(ob, name, value)
    elif name == "lane":
        ob.location.x = value
    else:
        ob.location.y = ob["origin"][1] + (value-ob["original_z"])*ob["scale_z"]


def knot(scene, side, index, point, yaw_only):
    x, y, yaw = point
    ob = stage.create(scene, "rail", f"{side}.{index}", (*xy(x,y), 1))
    ob.empty_display_size = .21
    ob.lock_location = (yaw_only, yaw_only, True)
    ob["yaw"] = float(yaw)
    ob.id_properties_ui("yaw").update(min=0, max=90, precision=2)
    # Keep the original JSON numbers when Blender rounds an unchanged float.
    ob["right"], ob["forward"] = float(x), float(y)
    return ob


def populate(scene, doc, index=0):
    route = paths(doc)
    if not route:
        return
    path = route[index]
    if "gate" in path:
        gate = next((r for r in stage.layer(doc, "linedefs") if stage.identity(r) == path["gate"]), None)
        if gate is None:
            raise ValueError("Camera path needs an existing gate")
        z = stage.point(gate, gate["polyline"][0])[0]
    else:
        z = sum(path["travel"])/2
    root = stage.create(scene, "turn", "Camera")
    # Fit the selected turn in the chart even far from the shop entrance.
    low, high = path["anchors"][0], path["travel"][1]
    if "duration" in path:
        high = path["exposure"]
    root["center"] = 16.0 if low >= 8 and high <= 24 else (low+high)/2
    root["scale_z"] = min(1.0, 16/max(1,high-low))
    root["index"] = index
    root["route"] = json.dumps(route)
    gates = {stage.identity(line): stage.props(line) for line in stage.layer(doc, "linedefs")
             if "back_sector" in stage.props(line)}
    fronts = [gate["front_sector"] for gate in gates.values()]
    root["stacked"] = len(fronts) != len(set(fronts))
    rooms = []
    for segment in route:
        if "gate" in segment:
            gate = gates[segment["gate"]]
            rooms.append([gate["front_sector"], gate["back_sector"]])
        else:
            rooms.append([segment["room"]]*2)
    root["rooms"] = json.dumps(rooms)
    root["mirror"] = path["direction"] == "left"
    if "duration" in path:
        if "side_opening" in path:
            for key, value in path["side_opening"].items():
                root[key] = float(value)
        root["duration"] = path["duration"]
        root["exposure"] = float(path["exposure"])
        root.id_properties_ui("duration").update(min=8,max=10 if "side_opening" in path else 24)
        root.id_properties_ui("exposure").update(precision=3)
    root.lock_location = (True, True, True)
    for side in SIDES:
        root[side] = len(path[side])-2
        for i, point in enumerate(path[side][1:-1], 1):
            knot(scene, side, i, point, "side_opening" in path)
    for name in RANGES:
        for i, value in enumerate(path[name]):
            ob = stage.create(scene, "range", f"{name}.{i}", range_position(root, name, value, z))
            ob["stacked"] = root["stacked"]
            ob["original_z"] = float(value)
            ob["scale_z"] = root["scale_z"]
            ob.empty_display_type = 'CUBE'
            ob.empty_display_size = .22
            horizontal = name not in ("anchors", "travel")
            ob.lock_location = (not horizontal, horizontal, True)
    visible(scene, False)


def visible(scene, active):
    for ob in scene.objects:
        if ob.get("role") in ROLES:
            ob.hide_viewport = not active or ob["role"] == "turn"


def point(ob):
    if ob.get("role") != "rail":
        return (0, 0, 0)
    x, y, _ = ob.location
    ox, oy, _ = ob["origin"]
    return [ob["right"] if x == ox else round((x-CX)/SCALE, 6),
            ob["forward"] if y == oy else round((y-CY)/SCALE, 6), ob["yaw"]]


def export(handles):
    root = handles["turn", "Camera"]
    route = json.loads(root["route"])
    index = root["index"]
    path = route[index]
    rooms = json.loads(root["rooms"])
    def endpoint(j, side):
        return rooms[j][side], route[j]["anchors"][side], route[j]["travel"][side]
    shared = [(i,j,k) for i in range(2) for j in range(len(route)) if j != index
              for k in range(2) if endpoint(index,i) == endpoint(j,k)]
    path["direction"] = "left" if root["mirror"] else "right"
    if "duration" in path:
        for key, value in path.get("side_opening", {}).items():
            if root[key] != value:
                path["side_opening"][key] = round(root[key],5)
        path["duration"] = root["duration"]
        if root["exposure"] != path["exposure"]:
            path["exposure"] = round(root["exposure"],5)
    for side in SIDES:
        points = [point(handles["rail", f"{side}.{i}"]) for i in range(1, root[side]+1)]
        path[side] = [path[side][0], *points, path[side][-1]]
    for name in RANGES:
        for i in range(2):
            ob = handles["range", f"{name}.{i}"]
            if tuple(ob.location) != tuple(ob["origin"]):
                path[name][i] = round(range_value(ob), 5)

    # A shared endpoint is a single edit even when viewed from the other bend.
    for side, other, k in shared:
        for field in ("anchors", "travel"):
            route[other][field][k] = path[field][side]
    return route


def resize(scene, ob, remove):
    handles = stage.objects(scene)
    root = handles["turn", "Camera"]
    side, index = ob["source"].split('.')
    index = int(index)
    count = root[side]
    if (remove and count <= 1) or (not remove and count >= 15):
        raise ValueError("Keep 3 to 17 knots including the two anchors")
    rail = [handles["rail", f"{side}.{i}"] for i in range(1,count+1)]
    if remove:
        scene.collection.objects.unlink(ob)
        rail.remove(ob)
    else:
        a = point(ob)
        b = point(rail[index]) if index < count else [2.421875, 0, 90]
        yaw_only = "end_wall" in root or "east_pocket" in root
        rail.insert(index, knot(scene, side, index+1, [(u+v)/2 for u,v in zip(a,b)], yaw_only))
    root[side] = len(rail)
    for i, handle in enumerate(rail,1):
        handle["source"] = f"{side}.{i}"
        handle.name = "rail · " + handle["source"]
    return rail[min(index, len(rail)-1)]


def samples(points):
    axes = list(zip(*points))
    for i in range(len(points)-1):
        for j in range(12):
            yield xy(*(smooth(a, i, j/12) for a in axes[:2]))
    yield xy(*points[-1][:2])


def yaw(stats):
    return math.degrees(math.atan2(stats["sine"], stats["cosine"]))
