#!/usr/bin/env python3
"""Compile the constrained Tiled YZ schema into canonical flat arrays and C++ ROM data."""
from __future__ import annotations

import argparse
import hashlib
import json
from dataclasses import dataclass
from fractions import Fraction
from pathlib import Path
from typing import Any

if __package__:
    from .camera_path import compile_route, emit_route, paths as camera_paths, routes as camera_routes
    from .render_plan import balance_flats, compile_profile
    from .portal_views import specialize
    from .visibility import analyze, resources
    from .graph_plan import specialize_graph
else:
    from camera_path import compile_route, emit_route, paths as camera_paths, routes as camera_routes
    from render_plan import balance_flats, compile_profile
    from portal_views import specialize
    from visibility import analyze, resources
    from graph_plan import specialize_graph

Q = 256
INVALID = 0xFFFF
LIGHTING_GROUPS = {"horizontal": 0, "ambient": 1}
MAX_RENDER_SEGMENTS = 64
MAX_SECTOR_BOUNDARY_EDGES = 16
MAX_MAP_THINGS = 32
OBJ_SIZES = {(8, 8), (16, 16), (32, 32)}

class MapError(ValueError):
    pass

def frac(value: Any) -> Fraction:
    if isinstance(value, bool):
        raise MapError("boolean is not a number")
    try:
        return Fraction(str(value))
    except (ValueError, ZeroDivisionError) as exc:
        raise MapError(f"invalid exact number {value!r}") from exc

def round_away(value: Fraction) -> int:
    magnitude = abs(value)
    whole, remainder = divmod(magnitude.numerator, magnitude.denominator)
    if remainder * 2 >= magnitude.denominator:
        whole += 1
    return -whole if value < 0 else whole

def q24(value: Any, *, positive: bool = False) -> int:
    number = frac(value)
    if abs(number) > 1024:
        raise MapError(f"authored value {value} exceeds ±1024")
    if positive and number <= 0:
        raise MapError(f"authored value {value} must be positive")
    return round_away(number * Q)

def signed_q8(value: Any) -> int:
    number = frac(value)
    low, high = Fraction(-128), Fraction(32767, 256)
    if number < low or number > high:
        raise MapError(f"signed Q8 value {value} outside [-128,127.99609375]")
    return round_away(number * Q)

def stable_id(text: str) -> int:
    value = 2166136261
    for byte in text.encode("utf-8"):
        value = ((value ^ byte) * 16777619) & 0xFFFFFFFF
    return value

def properties(obj: dict[str, Any]) -> dict[str, Any]:
    return {item["name"]: item.get("value") for item in obj.get("properties", [])}

def require_string(props: dict[str, Any], name: str) -> str:
    value = props.get(name)
    if not isinstance(value, str) or not value:
        raise MapError(f"property {name} must be a nonempty string")
    return value
def require_integer(props: dict[str, Any], name: str, low: int, high: int) -> int:
    value = props.get(name)
    if isinstance(value, bool) or not isinstance(value, int):
        raise MapError(f"property {name} must be an integer in [{low}, {high}]")
    if value < low or value > high:
        raise MapError(f"property {name} must be in [{low}, {high}]")
    return value


def layer_by_name(doc: dict[str, Any], name: str) -> dict[str, Any]:
    matches = [layer for layer in doc.get("layers", []) if layer.get("name") == name]
    if len(matches) != 1:
        raise MapError(f"expected exactly one layer {name}")
    return matches[0]

def object_name(obj: dict[str, Any], props: dict[str, Any]) -> str:
    value = props.get("id", obj.get("name"))
    if not isinstance(value, str) or not value:
        raise MapError("object id must be a nonempty string")
    return value

def world_point(obj: dict[str, Any], local: dict[str, Any] | None = None) -> tuple[int, int]:
    local = local or {"x": 0, "y": 0}
    z = q24(frac(obj.get("x", 0)) + frac(local.get("x", 0)))
    y = q24(-(frac(obj.get("y", 0)) + frac(local.get("y", 0))))
    return y, z

def signed_area(points: list[tuple[int, int]]) -> int:
    # Coordinates are (world Y, world Z); orientation is evaluated in the YZ plane.
    return sum(a[0] * b[1] - b[0] * a[1] for a, b in zip(points, points[1:] + points[:1]))

def orientation(a: tuple[int, int], b: tuple[int, int],
                c: tuple[int, int]) -> int:
    return (b[0] - a[0]) * (c[1] - a[1]) - \
           (b[1] - a[1]) * (c[0] - a[0])

def point_on_segment(a: tuple[int, int], b: tuple[int, int],
                     point: tuple[int, int]) -> bool:
    return orientation(a, b, point) == 0 and \
           min(a[0], b[0]) <= point[0] <= max(a[0], b[0]) and \
           min(a[1], b[1]) <= point[1] <= max(a[1], b[1])

def segments_intersect(a: tuple[int, int], b: tuple[int, int],
                       c: tuple[int, int], d: tuple[int, int]) -> bool:
    ab_c, ab_d = orientation(a, b, c), orientation(a, b, d)
    cd_a, cd_b = orientation(c, d, a), orientation(c, d, b)
    if ((ab_c > 0) != (ab_d > 0)) and ((cd_a > 0) != (cd_b > 0)):
        return True
    return (ab_c == 0 and point_on_segment(a, b, c)) or \
           (ab_d == 0 and point_on_segment(a, b, d)) or \
           (cd_a == 0 and point_on_segment(c, d, a)) or \
           (cd_b == 0 and point_on_segment(c, d, b))

def validate_simple_polygon(name: str,
                            polygon: list[tuple[int, int]]) -> None:
    if len(set(polygon)) != len(polygon):
        raise MapError(f"sector {name} polygon repeats a vertex")
    count = len(polygon)
    for first in range(count):
        a, b = polygon[first], polygon[(first + 1) % count]
        for second in range(first + 1, count):
            if second == first or second == (first + 1) % count or \
               first == (second + 1) % count:
                continue
            c, d = polygon[second], polygon[(second + 1) % count]
            if segments_intersect(a, b, c, d):
                raise MapError(f"sector {name} polygon is not simple")

def point_in_polygon(point: tuple[int, int], polygon: list[tuple[int, int]]) -> bool:
    y, z = point
    inside = False
    for (y0, z0), (y1, z1) in zip(polygon, polygon[1:] + polygon[:1]):
        cross = (z - z0) * (y1 - y0) - (y - y0) * (z1 - z0)
        if cross == 0 and min(y0, y1) <= y <= max(y0, y1) and min(z0, z1) <= z <= max(z0, z1):
            return True
        if (z0 > z) != (z1 > z):
            intersection = Fraction(y1 - y0, z1 - z0) * (z - z0) + y0
            if Fraction(y) < intersection:
                inside = not inside
    return inside

def degrees_to_bam(value: Any, low: Fraction, high: Fraction) -> int:
    degrees = frac(value)
    if degrees < low or degrees > high:
        raise MapError(f"angle {value} outside [{low},{high}]")
    return round_away(degrees * Fraction(65536, 360))

def load_json(path: Path) -> dict[str, Any]:
    try:
        return json.loads(path.read_text())
    except (OSError, json.JSONDecodeError) as exc:
        raise MapError(f"cannot read {path}: {exc}") from exc

def compile_assets(path: Path) -> tuple[dict[str, Any], str]:
    # The Blender editor uses the Tiled readers without needing Pillow.
    from PIL import Image

    doc = load_json(path)
    tile = layer_by_name(doc, "affine-map")
    if tile.get("type") != "tilelayer" or tile.get("width") != 128 or tile.get("height") != 128:
        raise MapError("affine-map must be one 128×128 tile layer")
    data = tile.get("data")
    if not isinstance(data, list) or len(data) != 128 * 128:
        raise MapError("affine-map must contain 16384 uncompressed entries")
    if any(not isinstance(entry, int) or entry < 0 or entry > 65535 for entry in data):
        raise MapError("affine-map tile IDs must be untransformed 16-bit GIDs")
    tilesets = doc.get("tilesets", [])
    if len(tilesets) != 1 or not isinstance(tilesets[0].get("source"), str):
        raise MapError("asset map must use exactly one external tileset")

    # Tiled source GIDs are independent of the local eight-bit IDs
    # allocated by the hardware packer. Validate the external sheet.
    sheet = path.parent / tilesets[0]["source"]
    if sheet.is_file():
        count = require_integer(load_json(sheet), "tilecount", 1, 65535)
        if max(data) > count:
            raise MapError("affine-map references a tile outside the source tileset")

    materials: list[dict[str, Any]] = []
    seen: set[str] = set()
    for obj in layer_by_name(doc, "materials").get("objects", []):
        props = properties(obj)
        name = object_name(obj, props)
        if name in seen:
            raise MapError(f"duplicate material {name}")
        seen.add(name)
        x, y = q24(obj.get("x", 0)) // Q, q24(obj.get("y", 0)) // Q
        w = q24(obj.get("width", 0), positive=True) // Q
        h = q24(obj.get("height", 0), positive=True) // Q
        if min(x, y) < 0 or x + w > 1024 or y + h > 1024:
            raise MapError(f"material {name} exceeds affine map")
        lighting = require_string(props, "lighting")
        if lighting not in LIGHTING_GROUPS:
            raise MapError("property lighting must be exactly ambient or horizontal")
        materials.append({"id": name, "stable_id": stable_id(name), "u0": x, "v0": y,
                          "u1": x + w, "v1": y + h, "lighting": lighting,
                          "lighting_group": LIGHTING_GROUPS[lighting]})

    top = properties(doc)
    obj_image_name = require_string(top, "obj_image")
    obj_image_path = (path.parent / obj_image_name).resolve()
    try:
        obj_image_bytes = obj_image_path.read_bytes()
        with Image.open(obj_image_path) as image:
            obj_width, obj_height = image.size
            if image.mode != "P" or image.info.get("transparency") != 0:
                raise MapError("sprites need an indexed PNG with transparent index zero")
            pixels = image.copy()
    except (OSError, ValueError) as exc:
        raise MapError(f"cannot read OBJ image {obj_image_path}: {exc}") from exc

    sprite_patches: list[dict[str, Any]] = []
    patch_ids: dict[str, int] = {}
    rectangles: list[tuple[int, int, int, int]] = []
    next_tile = 0
    for obj in layer_by_name(doc, "sprite-patches").get("objects", []):
        props = properties(obj)
        name = object_name(obj, props)
        if name in patch_ids:
            raise MapError(f"duplicate sprite patch {name}")
        raw = [q24(obj.get(field, 0), positive=field in ("width", "height"))
               for field in ("x", "y", "width", "height")]
        if any(value % Q for value in raw):
            raise MapError(f"sprite patch {name} rectangle must use integer pixels")
        x, y, width, height = (value // Q for value in raw)
        if x % 8 or y % 8 or width % 8 or height % 8:
            raise MapError(f"sprite patch {name} rectangle must be 8-pixel aligned")
        if (width, height) not in OBJ_SIZES:
            raise MapError(f"sprite patch {name} uses unsupported OBJ size {width}×{height}")
        if x < 0 or y < 0 or x + width > obj_width or y + height > obj_height:
            raise MapError(f"sprite patch {name} exceeds OBJ image")
        rectangle = (x, y, x + width, y + height)
        if any(x < other[2] and rectangle[2] > other[0] and
               y < other[3] and rectangle[3] > other[1]
               for other in rectangles):
            raise MapError(f"sprite patch {name} overlaps another patch")
        tile_count = width * height // 64
        pivot_x = require_integer(props, "pivot_x", 0, width)
        pivot_y = require_integer(props, "pivot_y", 0, height)
        # One bit per texel encodes every opaque run, including holes.
        masks = [sum(1 << u for u in range(width) if pixels.getpixel((x+u, y+v)))
                 for v in range(height)]
        bounds = pixels.crop(rectangle).getbbox()
        if not bounds:
            raise MapError(f"sprite patch {name} is empty")
        patch_ids[name] = len(sprite_patches)
        sprite_patches.append({
            "id": name, "tile_index": next_tile, "x": x, "y": y,
            "width": width, "height": height,
            "pivot_x": pivot_x, "pivot_y": pivot_y, "bounds": list(bounds), "rows": masks,
        })
        rectangles.append(rectangle)
        next_tile += tile_count
    if next_tile > 1024:
        raise MapError("OBJ patches exceed 32 KiB")

    sprite_frames: list[dict[str, Any]] = []
    frame_ids: dict[str, int] = {}
    frame_specs: list[tuple[str, dict[str, Any]]] = []
    for obj in layer_by_name(doc, "sprite-frames").get("objects", []):
        props = properties(obj)
        name = object_name(obj, props)
        if name in frame_ids:
            raise MapError(f"duplicate sprite frame {name}")
        frame_ids[name] = len(frame_specs)
        frame_specs.append((name, props))
    for name, props in frame_specs:
        keys = [f"rotation{i}" for i in range(8)]
        count = len(props)
        if count not in (1, 5, 8) or set(props) != set(keys[:count]):
            raise MapError(f"frame {name} needs rotation0, rotations 0 through 4 or rotations 0 through 7")
        names = [require_string(props, key) for key in keys[:count]]
        if any(patch not in patch_ids for patch in names):
            raise MapError(f"sprite frame {name} references unknown patch")
        if count == 5:
            names += names[3:0:-1]
        sprite_frames.append({
            "id": name, "mirror_mask": 0xe0 if count == 5 else 0,
            "patches": [patch_ids[patch] for patch in names],
        })

    state_specs: list[tuple[str, dict[str, Any]]] = []
    state_ids: dict[str, int] = {}
    for obj in layer_by_name(doc, "sprite-states").get("objects", []):
        props = properties(obj)
        name = object_name(obj, props)
        if name in state_ids:
            raise MapError(f"duplicate sprite state {name}")
        state_ids[name] = len(state_specs)
        state_specs.append((name, props))
    sprite_states: list[dict[str, Any]] = []
    for name, props in state_specs:
        frame = require_string(props, "frame")
        next_state = require_string(props, "next_state")
        if frame not in frame_ids or next_state not in state_ids:
            raise MapError(f"sprite state {name} references unknown frame or next state")
        sprite_states.append({
            "id": name, "frame": frame_ids[frame], "next": state_ids[next_state],
            "tics": require_integer(props, "tics", 0, 255),
        })

    thing_types: list[dict[str, Any]] = []
    type_ids: dict[str, int] = {}
    for obj in layer_by_name(doc, "thing-types").get("objects", []):
        props = properties(obj)
        name = object_name(obj, props)
        if name in type_ids:
            raise MapError(f"duplicate thing type {name}")
        kind_name = require_string(props, "kind")
        if kind_name not in ("enemy", "prop") or "size_z" in props:
            raise MapError("thing type requires enemy or prop and two dimensions")
        dimensions = [q24(props.get(key), positive=True) for key in ("size_x", "size_y")]
        if any(value > 32767 for value in dimensions):
            raise MapError(f"thing type {name} dimensions exceed signed Q8")
        spawn_state = require_string(props, "spawn_state")
        if spawn_state not in state_ids:
            raise MapError(f"thing type {name} references unknown spawn state")
        kind = int(kind_name == "enemy")
        type_ids[name] = len(thing_types)
        thing_types.append({
            "id": name, "stable_id": stable_id(name), "kind": kind,
            "size_x_q8": dimensions[0], "size_y_q8": dimensions[1],
            "spawn_state": state_ids[spawn_state],
        })

    canonical = json.dumps(doc, sort_keys=True, separators=(",", ":")).encode()
    digest = hashlib.sha256(canonical + obj_image_bytes).hexdigest()
    return {
        "profile": doc.get("render_profile"),
        "materials": materials,
        "tilemap": data,
        "obj_image_path": obj_image_path,
        "sprite_patches": sprite_patches,
        "sprite_frames": sprite_frames,
        "sprite_states": sprite_states,
        "thing_types": thing_types,
        "thing_type_ids": type_ids,
    }, digest

def build_segment_bsp(vertices: list[dict[str, int]], linedefs: list[dict[str, Any]],
                      source_segs: list[dict[str, Any]]) -> tuple[list[dict[str, Any]], list[dict[str, Any]], int, int]:
    nodes: list[dict[str, Any]] = []
    segs: list[dict[str, Any]] = []
    max_depth = 0

    def point_side(split: dict[str, int], vertex_id: int) -> int:
        point = vertices[vertex_id]
        return split["dy"] * (point["z"] - split["z"]) - split["dz"] * (point["y"] - split["y"])

    def build(indices: list[int], depth: int) -> int:
        nonlocal max_depth
        if not indices:
            return INVALID
        if depth > 32:
            raise MapError("runtime continuation depth exceeds 32")
        max_depth = max(max_depth, depth)
        candidates: list[tuple[int, int, int, dict[str, int], list[int], list[int], list[int]]] = []
        for splitter_index in indices:
            splitter_seg = source_segs[splitter_index]
            a = vertices[splitter_seg["v0"]]
            b = vertices[splitter_seg["v1"]]
            split = {"y": a["y"], "z": a["z"], "dy": b["y"] - a["y"], "dz": b["z"] - a["z"]}
            if not (-32768 <= split["dy"] <= 32767 and -32768 <= split["dz"] <= 32767):
                raise MapError("BSP partition delta exceeds signed 16-bit range")
            front: list[int] = []
            back: list[int] = []
            coplanar: list[int] = []
            valid = True
            for index in indices:
                seg = source_segs[index]
                side0 = point_side(split, seg["v0"])
                side1 = point_side(split, seg["v1"])
                if side0 and side1 and (side0 < 0) != (side1 < 0):
                    valid = False
                    break
                if side0 == 0 and side1 == 0:
                    coplanar.append(index)
                elif side0 > 0 or side1 > 0:
                    back.append(index)
                else:
                    front.append(index)
            if valid:
                candidates.append((
                    abs(len(front) - len(back)),
                    linedefs[splitter_seg["linedef"]]["stable_id"],
                    splitter_index, split, coplanar, front, back,
                ))
        if not candidates:
            raise MapError("BSP geometry must be pre-split at intersections")
        _, _, _, split, coplanar, front, back = min(candidates, key=lambda item: item[:3])
        node_id = len(nodes)
        nodes.append({})
        seg_offset = len(segs)
        for index in sorted(coplanar):
            segs.append(source_segs[index])
        front_id = build(front, depth + 1)
        back_id = build(back, depth + 1)
        nodes[node_id] = {
            **split, "seg_offset": seg_offset, "seg_count": len(coplanar),
            "front": front_id, "back": back_id,
        }
        return node_id

    root = build(list(range(len(source_segs))), 1)
    return nodes, segs, root, max_depth


def shop_visibility(boxes):
    """Conservative visibility from eight-unit squares. A wall can
    exclude a box only when it cuts every corner-to-corner segment.
    If a separating line existed it would also separate two corners.
    Avoid edge ties and let cutaways bypass these masks entirely.
    """
    def corners(l,r,a,b):
        return ((l,a),(l,b),(r,a),(r,b))
    def hidden(src, dst, wall):
        l,r,a,b=wall
        for x,z in src:
            for u,v in dst:
                if (min(x,u)>=r or max(x,u)<=l or min(z,v)>=b or max(z,v)<=a):
                    return False
                dx,dz=u-x,v-z
                e,f=(l-x)*dz,(r-x)*dz
                g,h=(a-z)*dx,(b-z)*dx
                if min(e,f)>=max(g,h) or max(e,f)<=min(g,h):
                    return False
        return True
    walls=[(l+2,r-2,a+2,b-2) for l,r,a,b,k in boxes if k not in ("case","rack")]
    masks=[]
    targets=[corners(*b[:4]) for b in boxes]
    for z in range(-40,123,8):
        for x in range(-40,50,8):
            src=corners(x*Q,(x+8)*Q,z*Q,(z+8)*Q)
            flags=sum(1<<i for i,dst in enumerate(targets)
                      if not any(hidden(src,dst,w) for w in walls))
            masks.extend((flags>>i)&255 for i in range(0,len(boxes),8))
    return masks


def compile_sales(rows, stair=None):
    """L01 metres, east/north to Q8 forward/right. Split free space at
    every expanded obstacle end. Each contiguous strip is a convex cell.
    Shared intervals are portals with clearance for a half-unit body.
    """
    if not isinstance(rows, list) or not 1 <= len(rows) <= 96:
        raise MapError("sales floor needs 1..96 footprints")
    boxes, names = [], set()
    for row in rows:
        if not isinstance(row, list) or len(row) != 6:
            raise MapError("expected name, material and four coordinates")
        name, kind, *coords = row
        if not isinstance(name, str) or not name or name in names or kind not in ("wall","pier","case","rack","endcap"):
            raise MapError(f"invalid sales fixture {row}")
        names.add(name)
        a,b,c,d = [frac(v)*640 for v in coords]
        x,y,z,w = 44*640-d,44*640-b,a-27*640-40*Q,c-27*640-40*Q
        if not (-127*Q <= x < y <= 50*Q and -135*Q//2 <= z < w <= 127*Q and
                all(v.denominator == 1 for v in (x,y,z,w))):
            raise MapError(f"invalid footprint {name}")
        for l,r,s,t,_ in boxes:
            if x < r and y > l and z < t and w > s:
                raise MapError(f"overlap at {name}")
        boxes.append([int(x),int(y),int(z),int(w),kind])
    # A maximal transversal of closed rectangles can pivot and slide
    # until it meets two corners. Include grazing rays and all hidden
    # obstacles, so cutaway cameras obey the same upper bound.
    low = [[(a,c),(a,d),(b,c),(b,d)] for a,b,c,d,k in boxes if k in ("case","rack")]
    corners = [pt for rect in low for pt in rect]
    for i,(x,y) in enumerate(corners):
        for u,v in corners[:i]:
            if (x,y)==(u,v):
                continue
            hits = 0
            for rect in low:
                side = [(a-x)*(v-y)-(b-y)*(u-x) for a,b in rect]
                hits += min(side) <= 0 <= max(side)
            if hits > (8 if stair is not None else 5):
                raise MapError("more than eight low hits on one ray" if stair is not None else "more than five low hits on one ray")
    radius = Q//2
    enlarged = [(x-radius,y+radius,z-radius,w+radius) for x,y,z,w,_ in boxes]
    lo, hi = -135*Q//2+radius, 127*Q-radius
    cuts = sorted({lo,hi} | {k for _,_,a,b in enlarged for k in (a,b) if lo < k < hi})
    cells = []
    for a,b in zip(cuts,cuts[1:]):
        left, right = -127*Q+radius, 50*Q-radius
        for x,y in sorted((x,y) for x,y,z,w in enlarged if z < b and w > a):
            if left < x:
                cells.append([left,x,a,b])
            left = max(left,y)
        if left < right:
            cells.append([left,right,a,b])
    # Coalesce runs whose portals have identical lateral bounds.
    merged = []
    last = {}
    for l,r,a,b in cells:
        prev = last.get((l,r))
        if prev is not None and prev[3] == a:
            prev[3] = b
        else:
            last[l,r] = [l,r,a,b]
            merged.append(last[l,r])
    cells = merged
    if not 1 <= len(cells) < 255:
        raise MapError("cell index overflow")
    edges = [[j for j,(l,r,s,t) in enumerate(cells)
              if (s == b or t == a) and max(x,l) < min(y,r)] for x,y,a,b in cells]
    hops = []
    for i in range(len(cells)):
        route = {i:i}
        queue = [i]
        for j in queue:
            for k in edges[j]:
                if k not in route:
                    route[k] = k if j == i else route[j]
                    queue.append(k)
        if len(route) != len(cells):
            raise MapError("disconnected sales floor")
        hops.append([route[j] for j in range(len(cells))])
    green = next((i for i,row in enumerate(rows) if row[:2] == ["green","case"]), None)
    if green is None:
        raise MapError("missing green case for sentry")
    data = dict(names=[row[0] for row in rows],boxes=boxes,cells=cells,hops=hops,green=green)
    if stair is not None:
        if (len(rows)!=85 or [row[0] for row in rows[16:18]]!=["P07-north","P07-south"]
                or rows[24][0]!="stair-north" or rows[54][0]!="low-entry"
                or any(b[3]>20*Q for b in boxes[:16])
                or any(b[2]<20*Q for b in boxes[16:30])
                or any(b[2]<105*Q//2 for b in boxes[34:69])):
            raise MapError("invalid Middle Hall portal groups")
        if stair != {"east":62.1,"run":1.5,"rise":1,"steps":5}:
            raise MapError("expected the measured five Middle Hall treads")
        data["visibility"] = shop_visibility(boxes[:69])
        data["stair"] = [int((frac(stair["east"])-27)*640-40*Q),
                         int(frac(stair["run"])*640/5), int(frac(stair["rise"])*640/5)]
    return data


def compile_grades(world: dict) -> list[dict]:
    """Extract the final aisle's descending floor edges in route order."""
    room = world["render_plan"]["rooms"][-1]
    z, y = room["start"], world["openings"][-1]["bottom"]
    grades = []
    edges = []
    for line in world["linedefs"]:
        if line["front_sector"] != len(world["sectors"]) - 1:
            if "steps" in line:
                raise MapError("stairs require the final aisle")
            continue
        a, b = (world["vertices"][line[k]] for k in ("v0", "v1"))
        if a["z"] < b["z"]:
            edges.append((a, b, line.get("steps", 0)))
        elif a["z"] > b["z"] and (a["y"] != room["high"] or b["y"] != room["high"]):
            raise MapError("folded route needs a level ceiling")
    for a, b, steps in sorted(edges, key=lambda e: e[0]["z"]):
        if (a["z"], a["y"]) != (z, y):
            raise MapError("discontinuous floor after shutter")
        length, drop = b["z"] - z, y - b["y"]
        if drop or steps:
            if not 0 < 2 * drop <= length or b["y"] < -32768:
                raise MapError("expected a descent no steeper than 1 in 2")
            if steps and (length != Q * steps or drop != 64 * steps):
                raise MapError("stairs need one-unit treads and quarter-unit risers")
            # A rounded-up Q16 multiplier gives exact downward distances
            # for these spans. Reject slopes whose error can reach one Q8 tick.
            rate = ((drop << 16) + length - 1) // length
            if any((t * rate >> 16) != t * drop // length for t in range(length)):
                raise MapError("descent cannot be represented exactly in Q16")
            grades.append(dict(z0=z, z1=b["z"], y0=y, y1=b["y"], drop_q16=rate, steps=steps))
        z, y = b["z"], b["y"]
    if not 1 <= len(grades) <= 4 or sum(g["steps"] for g in grades) > 12:
        raise MapError("folded floor needs one to four descents and at most twelve risers")
    if grades[0]["y0"] - y > 6*Q:
        raise MapError("folded floor exceeds six-unit total drop")
    if grades[0]["z0"] < room["start"] + 2*Q or grades[-1]["z1"] > room["end"] - 2*Q:
        raise MapError("descents need level landings at both ends of the aisle")
    return grades


def compile_partitions(source: Any, world: dict, bank: str = "partitions") -> list[dict]:
    """Ordered XZ solids. Low cover retains the host partition's footprint."""
    route = world.get("camera_paths", [])
    if len(route) != 2 or "side_opening" not in route[1]:
        raise MapError("partitions require a folded route")
    if not isinstance(source, list) or not 1 <= len(source) <= 8:
        raise MapError("expected one to eight partitions for the visibility mask")
    room = world["render_plan"]["rooms"][route[1]["rooms"][1]]
    half = room["half"]
    if room["end"] > 32767:
        raise MapError("folded route exceeds signed Q8")
    result = []
    previous = room["start"]
    for box in source:
        if (not isinstance(box, dict) or set(box) - {"cover", "height"} != {"id", "x", "z"}
                or ("cover" in box) != ("height" in box)):
            raise MapError("invalid partition fields")
        name = require_string(box, "id")
        if any(p["id"] == name for p in result):
            raise MapError(f"duplicate partition {name}")
        for axis in ("x", "z"):
            pair = box[axis]
            if (not isinstance(pair, list) or len(pair) != 2 or
                    any(type(v) not in (float, int) for v in pair)):
                raise MapError(f"expected two numeric {axis} bounds for partition {name}")
        x0, x1 = map(signed_q8, box["x"])
        z0, z1 = map(signed_q8, box["z"])
        if x1 - x0 < 2*Q:
            raise MapError(f"partition {name} needs two units of width for cover")
        if not -half <= x0 < x1 <= half or not previous < z0 < z1 < room["end"]:
            raise MapError(f"partition {name} outside room or out of order")
        # Leave enough room to change sides at every landing, and make
        # both paths around a free-standing display usable in either direction.
        gaps = (x0 + half, half - x1)
        if (not any(gaps) or any(0 < g < 2*Q for g in gaps) or
                z0 - previous < 2*Q or room["end"] - z1 < 2*Q):
            raise MapError(f"insufficient passage around partition {name}")
        for point in world["spawns"] + world["probes"]:
            if x0 <= point["x"] <= x1 and z0 <= point["z"] <= z1:
                raise MapError(f"spawn or probe inside partition {name}")
        for actor in world["map_things"]:
            if x0 <= actor["x_q8"] <= x1 and z0 <= actor["z_q8"] <= z1:
                raise MapError(f"map thing {actor['id']} inside partition {name}")
        result.append(dict(id=name, x0=x0, x1=x1, z0=z0, z1=z1))
        if "cover" in box:
            kind = box["cover"]
            if (bank, kind) not in (("partitions", "case"), ("partitions", "rack"), ("market", "produce"), ("market", "delivery"), ("market", "ice"), ("street", "sedan")):
                raise MapError(f"unsupported cover on {bank}/{name}")
            if (x0 | x1 | z0 | z1) & 7:
                raise MapError(f"cover {name} needs 1/32-unit alignment for the slot index")
            if any(z0 < g["z1"] and z1 > g["z0"] for g in world["grades"]):
                raise MapError(f"cover {name} requires level ground")
            size = {"case": (8, 3), "rack": (8.5, 3), "produce": (6, 5), "delivery": (9, 5), "ice": (10, 3),
                    "sedan": (8, 3) if len(result) == 1 else (9, 4)}[kind]
            if (x1-x0, z1-z0) != (size[0]*Q, size[1]*Q):
                raise MapError(f"invalid {kind} footprint on {name}")
            height = box["height"]
            if (type(height) not in (float, int) or not 1 <= height <= 4 or
                    height*Q != int(height*Q)):
                raise MapError(f"invalid cover height on {name}, expected 1..4 in Q8")
            result[-1].update(cover=kind, height=signed_q8(height))
        previous = z1
    low = [i for i, b in enumerate(result) if "cover" in b]
    if bank == "market":
        kinds = [result[i]["cover"] for i in low]
        if kinds.count("produce") != 1:
            raise MapError("market requires one produce counter")
        if kinds.count("delivery") != 1:
            raise MapError("market requires one delivery stack")
        if kinds.count("ice") != 1:
            raise MapError("market requires one ice display")
    if bank == "street" and low != [0, 1, 2, 3]:
        raise MapError("street requires four initial sedan bays")
    return result


def compile_map(map_path: Path, assets_path: Path | None = None, strict: bool = True) -> dict[str, Any]:
    world, _ = compile_level(map_path, assets_path, strict)
    return world


def compile_level(map_path: Path, assets_path: Path | None = None,
                  strict: bool = True) -> tuple[dict[str, Any], dict[str, Any]]:
    """Return the canonical map and the same validated assets used to compile it."""
    doc = load_json(map_path)
    top = properties(doc)
    declared_assets = require_string(top, "asset_map")
    resolved_assets = (map_path.parent / declared_assets).resolve()
    if assets_path is not None and assets_path.resolve() != resolved_assets:
        raise MapError("--assets does not match geometry asset_map")
    asset_data, asset_hash = compile_assets(resolved_assets)
    materials = asset_data["materials"]
    material_ids = {item["id"]: i for i, item in enumerate(materials)}

    layers: list[dict[str, Any]] = []
    layer_ids: dict[str, int] = {}
    for obj in layer_by_name(doc, "affine-layers").get("objects", []):
        props = properties(obj); name = object_name(obj, props)
        if name in layer_ids: raise MapError(f"duplicate layer {name}")
        layer_ids[name] = len(layers)
        layers.append({"id": name, "stable_id": stable_id(name),
                       "x_offset": q24(props.get("x_offset")),
                       "x_width": q24(props.get("x_width"), positive=True),
                       "texels_per_unit": q24(props.get("texels_per_unit"), positive=True)})
    for layer in layers:
        right = layer["x_offset"] + layer["x_width"]
        if not (-32768 <= layer["x_offset"] <= 32767 and -32768 <= right <= 32767):
            raise MapError(f"layer {layer['id']} X endpoints exceed signed 16-bit Q8")
        if not (-32768 <= layer["texels_per_unit"] <= 32767):
            raise MapError(f"layer {layer['id']} texels_per_unit exceeds signed 16-bit Q8")

    vertices: list[dict[str, int]] = []
    vertex_ids: dict[tuple[int, int], int] = {}
    def vertex(point: tuple[int, int]) -> int:
        if point not in vertex_ids:
            vertex_ids[point] = len(vertices); vertices.append({"y": point[0], "z": point[1]})
        return vertex_ids[point]

    sectors: list[dict[str, Any]] = []
    sector_ids: dict[str, int] = {}
    sector_polygons: list[list[tuple[int, int]]] = []
    stacks: list[int] = []; polygon_vertices: list[int] = []
    objects = layer_by_name(doc, "sectors").get("objects", [])
    profile = asset_data["profile"]
    if profile is None and ("partitions" in doc or "sales_floor" in doc):
        raise MapError("partitions require a folded route")
    if profile is not None:
        # Use a topological order. Siblings can start at the same depth.
        objects = sorted(objects, key=lambda obj: min(
            (world_point(obj, p)[1] for p in obj.get("polygon", [])), default=0))
    for obj in objects:
        props = properties(obj); name = object_name(obj, props)
        if name in sector_ids: raise MapError(f"duplicate sector {name}")
        polygon = [world_point(obj, p) for p in obj.get("polygon", [])]
        if len(polygon) < 3 or signed_area(polygon) <= 0:
            raise MapError(f"sector {name} polygon must be CCW in world YZ")
        validate_simple_polygon(name, polygon)
        stack_names = [require_string(props, "layer0")]
        if "layer1" in props: stack_names.append(require_string(props, "layer1"))
        if any(item not in layer_ids for item in stack_names): raise MapError(f"sector {name} references unknown layer")
        stack_offset = len(stacks); stacks.extend(layer_ids[item] for item in stack_names)
        poly_offset = len(polygon_vertices); polygon_vertices.extend(vertex(p) for p in polygon)
        sector_ids[name] = len(sectors); sector_polygons.append(polygon)
        sectors.append({"id": name, "stable_id": stable_id(name), "polygon_offset": poly_offset,
                        "polygon_count": len(polygon), "stack_offset": stack_offset,
                        "stack_count": len(stack_names),
                        "light_level": require_integer(props, "light_level", 0, 31)})

    linedefs: list[dict[str, Any]] = []; linedef_ids: dict[str, int] = {}
    covers = []
    authored: list[dict[str, Any]] = []
    for obj in layer_by_name(doc, "linedefs").get("objects", []):
        props = properties(obj); name = object_name(obj, props)
        if name in linedef_ids: raise MapError(f"duplicate linedef {name}")
        polyline = obj.get("polyline", [])
        if len(polyline) != 2: raise MapError(f"linedef {name} must have exactly two points")
        p0, p1 = world_point(obj, polyline[0]), world_point(obj, polyline[1])
        if p0 == p1: raise MapError(f"linedef {name} has zero length")
        front_name = require_string(props, "front_sector")
        back_name = props.get("back_sector")
        if front_name not in sector_ids or (back_name is not None and back_name not in sector_ids):
            raise MapError(f"linedef {name} references unknown sector")
        line_id = len(linedefs); linedef_ids[name] = line_id
        linedefs.append({"id": name, "stable_id": stable_id(name), "v0": vertex(p0), "v1": vertex(p1),
                         "front_sector": sector_ids[front_name],
                         "back_sector": sector_ids[back_name] if back_name is not None else INVALID,
                         "sidedef_offset": 0, "sidedef_count": 0,
                         "special": props.get("special"), "tag": props.get("tag")})
        if "steps" in props:
            if not ("partitions" in doc or "sales_floor" in doc) or back_name or p0[1] >= p1[1]:
                raise MapError("stairs require a folded floor linedef")
            linedefs[-1]["steps"] = require_integer(props, "steps", 1, 255)
        authored.append({"id": name, "stable_id": stable_id(name), "canonical": line_id})
        if {"cover", "vault", "approach", "landing"} & props.keys():
            sides = {"none": 0, "near": 1, "far": 2, "both": 3}
            cover, vault = props.get("cover", "none"), props.get("vault", "none")
            if any(not isinstance(v, str) or v not in sides for v in (cover, vault)):
                raise MapError(f"linedef {name} cover and vault require none, near, far or both")
            if not (sides[cover] or sides[vault]):
                if "approach" in props or "landing" in props:
                    raise MapError(f"linedef {name} needs cover or vault")
                continue
            if back_name or p0[0] != p1[0] or p0[1] >= p1[1]:
                raise MapError(f"linedef {name} cover requires a horizontal floor")
            polygon = sector_polygons[sector_ids[front_name]]
            if p0[1] <= min(z for _, z in polygon) or p1[1] >= max(z for _, z in polygon):
                raise MapError(f"linedef {name} cover needs an interior raised tread")
            for endpoint in (p0, p1):
                i = polygon.index(endpoint) if endpoint in polygon else -1
                if i < 0 or not any(y < endpoint[0] and z == endpoint[1] for y, z in
                                    (polygon[i-1], polygon[(i+1) % len(polygon)])):
                    raise MapError(f"linedef {name} cover needs a raised tread with two risers")
            approach = q24(props.get("approach", 1), positive=True)
            landing = q24(props.get("landing", 0.75), positive=True)
            if not (0 < approach <= 65535 and 0 < landing <= 65535):
                raise MapError(f"linedef {name} cover distance outside unsigned Q8")
            covers.append(dict(tread=line_id, cover=sides[cover], vault=sides[vault],
                               approach=approach, landing=landing))

    boundary_linedefs: list[int] = []
    for sector_id, polygon in enumerate(sector_polygons):
        sector = sectors[sector_id]
        if len(polygon) > MAX_SECTOR_BOUNDARY_EDGES:
            raise MapError(
                f"sector {sector['id']} boundary exceeds "
                f"{MAX_SECTOR_BOUNDARY_EDGES} edges")
        chain: list[int] = []
        for start, end in zip(polygon, polygon[1:] + polygon[:1]):
            start_id, end_id = vertex_ids[start], vertex_ids[end]
            matches = [
                line_id for line_id, line in enumerate(linedefs)
                if {line["v0"], line["v1"]} == {start_id, end_id} and
                sector_id in (line["front_sector"], line["back_sector"])
            ]
            if len(matches) != 1:
                raise MapError(
                    f"sector {sector['id']} boundary edge {start}->{end} "
                    f"matches {len(matches)} incident linedefs")
            chain.append(matches[0])
        incident = [
            line_id for line_id, line in enumerate(linedefs)
            if sector_id in (line["front_sector"], line["back_sector"])
        ]
        if len(incident) != len(chain) or set(incident) != set(chain):
            raise MapError(
                f"sector {sector['id']} has incident linedef outside polygon")
        boundary_linedefs.extend(chain)

    sidedefs: list[dict[str, Any]] = []; side_keys: set[tuple[int, int, int]] = set()
    by_line: list[list[dict[str, Any]]] = [[] for _ in linedefs]
    for obj in layer_by_name(doc, "sidedefs").get("objects", []):
        props = properties(obj); line_name = require_string(props, "linedef")
        side_name = require_string(props, "side"); layer_name = require_string(props, "layer")
        material_name = require_string(props, "material")
        if line_name not in linedef_ids or layer_name not in layer_ids or material_name not in material_ids:
            raise MapError("sidedef references unknown linedef, layer, or material")
        if side_name not in ("front", "back"): raise MapError("sidedef side must be front or back")
        line_id, side, layer_id = linedef_ids[line_name], int(side_name == "back"), layer_ids[layer_name]
        key = (line_id, side, layer_id)
        if key in side_keys: raise MapError(f"duplicate sidedef {line_name}/{side_name}/{layer_name}")
        side_keys.add(key)
        item = {"id": f"{line_name}:{side_name}:{layer_name}", "stable_id": stable_id(f"{line_name}:{side_name}:{layer_name}"),
                "linedef": line_id, "side": side, "layer": layer_id, "material": material_ids[material_name],
                "texture_v0": q24(props.get("texture_v0")), "texture_v1": q24(props.get("texture_v1"))}
        if "software_portal" in props:
            raise MapError("software_portal is obsolete; views are derived from the profile")
        by_line[line_id].append(item)
    for line_id, group in enumerate(by_line):
        group.sort(key=lambda item: (item["side"], item["layer"]))
        linedefs[line_id]["sidedef_offset"] = len(sidedefs); linedefs[line_id]["sidedef_count"] = len(group)
        sidedefs.extend(group)
    for line_id, line in enumerate(linedefs):
        if line["back_sector"] == INVALID:
            continue
        front = sectors[line["front_sector"]]
        back = sectors[line["back_sector"]]
        if front["stack_count"] != 2 or back["stack_count"] != 2:
            raise MapError(f"portal {line['id']} requires two-layer sector stacks")
        front_stack = stacks[front["stack_offset"]:front["stack_offset"] + 2]
        back_stack = stacks[back["stack_offset"]:back["stack_offset"] + 2]
        if front_stack[1] != back_stack[0]:
            raise MapError(f"portal {line['id']} secondary layer must match the destination primary layer")
        if (line_id, 0, front_stack[0]) not in side_keys:
            raise MapError(f"portal {line['id']} needs a front primary-layer sidedef")
        if (line_id, 1, back_stack[0]) not in side_keys:
            raise MapError(f"portal {line['id']} needs a back primary-layer sidedef")
        endpoints = [
            (vertices[line[vertex_name]]["y"], vertices[line[vertex_name]]["z"])
            for vertex_name in ("v0", "v1")
        ]
        for sector_id in (line["front_sector"], line["back_sector"]):
            if any(point not in sector_polygons[sector_id] for point in endpoints):
                raise MapError(f"portal {line['id']} endpoints must be vertices of both sectors")

    render_surfaces: list[dict[str, int]] = []
    for side in sidedefs:
        layer = layers[side["layer"]]
        material = materials[side["material"]]
        material_height_q8 = (material["v1"] - material["v0"]) * Q
        texture_low = min(side["texture_v0"], side["texture_v1"])
        texture_high = max(side["texture_v0"], side["texture_v1"])
        if texture_low < 0 or texture_high > material_height_q8 or texture_low == texture_high:
            raise MapError(f"sidedef {side['id']} texture V escapes its material")
        material_width = material["u1"] - material["u0"]
        if layer["x_width"] * layer["texels_per_unit"] != material_width * Q * Q:
            raise MapError(f"sidedef {side['id']} layer width does not match its material")
        render_surfaces.append({
            "layer": side["layer"], "side": side["side"],
            "lighting_group": material["lighting_group"],
            "x_left_q8": layer["x_offset"],
            "x_right_q8": layer["x_offset"] + layer["x_width"],
            "texels_per_unit_q8": layer["texels_per_unit"],
            "material_u0": material["u0"],
            "material_v0": material["v0"],
            "material_v1": material["v1"],
            "texture_v0_q8": side["texture_v0"],
            "texture_v_delta_q8": side["texture_v1"] - side["texture_v0"],
        })

    # The profile compiler assigns software views after resolving visibility.
    vistas = []
    for surface in render_surfaces:
        surface["vista_v"] = INVALID

    # Rays always travel toward increasing Z (pitch <= 30, half-FOV <= 45).
    # Resolve material/side and the next sector once. A descending far-Z key
    # lets the walker discard a whole suffix behind the eye. Equal keys retain
    # polygon order. Intersecting depth ranges still need a runtime comparison.
    surfaces = {(side["linedef"], side["side"], side["layer"]): i
                for i, side in enumerate(sidedefs)}
    visibility = []
    for sector_id, sector in enumerate(sectors):
        start = sector["polygon_offset"]
        layer = stacks[sector["stack_offset"]]
        chain = []
        for line_id in boundary_linedefs[start:start + sector["polygon_count"]]:
            line = linedefs[line_id]
            side = int(line["front_sector"] != sector_id)
            destination = line["front_sector" if side else "back_sector"]
            a, b = vertices[line["v0"]], vertices[line["v1"]]
            chain.append({
                "linedef": line_id,
                "surface": surfaces.get((line_id, side, layer), INVALID),
                "destination": destination,
                "far_z": max(a["z"], b["z"]),
                "dy": b["y"] - a["y"], "dz": b["z"] - a["z"],
            })
        visibility.extend(sorted(chain, key=lambda edge: -edge["far_z"]))

    # Collect contiguous exit ranges. Only a single far gate can qualify
    # for the compact renderer's full-screen skip.
    openings = []
    for sector_id, sector in enumerate(sectors):
        sector["opening"] = INVALID
        polygon = sector_polygons[sector_id]
        depths = sorted({z for _, z in polygon})
        if len(depths) < 2:
            continue
        first = sector["polygon_offset"]
        for edge in visibility[first:first + sector["polygon_count"]]:
            if (edge["dz"] or edge["far_z"] != depths[-1]
                    or edge["destination"] in (sector_id, INVALID)):
                continue
            line = linedefs[edge["linedef"]]
            if edge["surface"] == INVALID:
                continue
            side = sidedefs[edge["surface"]]
            mat = materials[side["material"]]
            layer = layers[side["layer"]]
            if (side["texture_v0"] or side["texture_v1"] != (mat["v1"] - mat["v0"]) * Q
                    or any(mat[k] % 8 for k in ("u0", "u1", "v0", "v1"))):
                continue
            # Demo tileset GID 1 is the guaranteed all-zero tile. Other
            # transparent patterns keep the normal two-surface traversal.
            cells = [(u, v) for u in range(mat["u0"], mat["u1"], 8)
                     for v in range(mat["v0"], mat["v1"], 8)
                     if asset_data["tilemap"][v // 8 * 128 + u // 8] == 1]
            if not cells:
                continue
            us, vs = zip(*cells)
            if (max(us) + 8 - min(us)) * (max(vs) + 8 - min(vs)) != 64 * len(cells):
                continue
            def world_x(u):
                return layer["x_offset"] + Fraction((u - mat["u0"]) * Q * Q, layer["texels_per_unit"])
            def world_y(v):
                return vertices[line["v0"]]["y"] + Fraction((v - mat["v0"]) * edge["dy"],
                                                             mat["v1"] - mat["v0"])
            low, high = sorted([world_y(min(vs)), world_y(max(vs) + 8)])
            # Store actual material edges. Only the full-screen skip test
            # needs an inset. Sidewall coverage must reach the visible jamb.
            if sector["opening"] == INVALID:
                sector["opening"] = len(openings)
            openings.append({"linedef": edge["linedef"], "next": edge["destination"],
                             "start": depths[-2], "z": depths[-1],
                             "left": round_away(world_x(min(us))),
                             "right": round_away(world_x(max(us) + 8)),
                             "bottom": round_away(low), "top": round_away(high)})

    source_segs = [{"v0": line["v0"], "v1": line["v1"], "linedef": i,
                    "authored_order": i, "texture_v0": 0, "texture_v1": 0}
                   for i, line in enumerate(linedefs)]
    for seg in source_segs:
        candidates = [s for s in by_line[seg["linedef"]] if s["side"] == 0]
        if not candidates: candidates = by_line[seg["linedef"]]
        if candidates:
            seg["texture_v0"], seg["texture_v1"] = candidates[0]["texture_v0"], candidates[0]["texture_v1"]
    nodes, segs, root, max_depth = build_segment_bsp(vertices, linedefs, source_segs)

    spawns: list[dict[str, Any]] = []
    for obj in layer_by_name(doc, "spawns").get("objects", []):
        props = properties(obj); y, z = world_point(obj)
        sector = next((i for i, poly in enumerate(sector_polygons) if point_in_polygon((y, z), poly)), INVALID)
        if sector == INVALID: raise MapError("spawn lies outside all sectors")
        spawns.append({"x": q24(props.get("x", 0)), "y": y, "z": z,
                       "pitch": degrees_to_bam(props.get("pitch_deg", 0), Fraction(-30), Fraction(30)),
                       "fov": degrees_to_bam(props.get("fov_deg", 60), Fraction(30), Fraction(90)), "sector": sector})
    if not spawns: raise MapError("map requires a spawn")

    map_things: list[dict[str, Any]] = []
    thing_names: set[str] = set()
    for obj in layer_by_name(doc, "things").get("objects", []):
        props = properties(obj)
        name = object_name(obj, props)
        if name in thing_names:
            raise MapError(f"duplicate map thing {name}")
        thing_names.add(name)
        type_name = require_string(props, "type")
        if type_name not in asset_data["thing_type_ids"]:
            raise MapError(f"map thing {name} references unknown type")
        type_id = asset_data["thing_type_ids"][type_name]
        y, z = world_point(obj)
        owners = [i for i, polygon in enumerate(sector_polygons)
                  if point_in_polygon((y, z), polygon)]
        if len(owners) != 1:
            raise MapError(f"map thing {name} must lie in exactly one sector")
        angle_degrees = frac(props.get("angle_deg", 0))
        if angle_degrees < 0 or angle_degrees >= 360:
            raise MapError(f"map thing {name} angle_deg must be in [0,360)")
        angle = round_away(angle_degrees * Fraction(65536, 360)) & 0xffff
        primary = layers[stacks[sectors[owners[0]]["stack_offset"]]]
        half = -primary["x_offset"]
        patrol = q24(props["patrol_half_width"], positive=True) if "patrol_half_width" in props else 0
        if patrol and (patrol > half or not asset_data["thing_types"][type_id]["kind"]):
            raise MapError(f"map thing {name} needs an enemy patrol within the room")
        if profile and abs(q24(props.get("x", 0))) > (patrol or half):
            raise MapError(f"map thing {name} outside lateral bounds")
        map_things.append({
            "patrol_half_q8": patrol,
            "id": name, "stable_id": stable_id(name),
            "x_q8": q24(props.get("x", 0)), "y_q8": y, "z_q8": z,
            "velocity_x_q8": signed_q8(props.get("velocity_x", 0)),
            "velocity_y_q8": signed_q8(props.get("velocity_y", 0)),
            "velocity_z_q8": signed_q8(props.get("velocity_z", 0)),
            "type": type_id, "angle": angle, "sector": owners[0],
        })
    if len(map_things) > MAX_MAP_THINGS:
        raise MapError(f"map thing capacity {MAX_MAP_THINGS} exceeded")

    probes: list[dict[str, Any]] = []; connection_sides: dict[int, set[int]] = {}
    for obj in layer_by_name(doc, "camera-probes").get("objects", []):
        props = properties(obj); y, z = world_point(obj); expected = require_string(props, "expect_sector")
        if expected not in sector_ids: raise MapError("probe expects unknown sector")
        actual = next((i for i, poly in enumerate(sector_polygons) if point_in_polygon((y, z), poly)), INVALID)
        if actual != sector_ids[expected]: raise MapError(f"probe {obj.get('name','')} sector mismatch")
        conn, side_name = props.get("connection_linedef"), props.get("connection_side")
        if (conn is None) != (side_name is None): raise MapError("probe connection fields must be paired")
        connection = INVALID; side = 0
        if conn is not None:
            if conn not in linedef_ids or side_name not in ("front", "back"): raise MapError("invalid probe connection")
            connection = linedef_ids[conn]; side = int(side_name == "back")
            connection_sides.setdefault(connection, set()).add(side)
        probes.append({"x": q24(props.get("x", 0)), "y": y, "z": z, "expect_sector": sector_ids[expected],
                       "connection": connection, "connection_side": side})
    for i, line in enumerate(linedefs):
        if line["back_sector"] != INVALID and line["front_sector"] != line["back_sector"]:
            if connection_sides.get(i) != {0, 1}: raise MapError(f"connection {line['id']} needs front and back probes")

    if len(segs) > MAX_RENDER_SEGMENTS:
        raise MapError(f"renderer segment capacity {MAX_RENDER_SEGMENTS} exceeded")
    if len(nodes) > 65535:
        raise MapError("16-bit generated node capacity exceeded")
    if any(len(items) > 65535 for items in (
            vertices, materials, layers, linedefs, sidedefs, render_surfaces,
            segs, sectors, stacks, polygon_vertices, boundary_linedefs,
            asset_data["sprite_patches"], asset_data["sprite_frames"],
            asset_data["sprite_states"], asset_data["thing_types"], map_things)):
        raise MapError("16-bit generated range capacity exceeded")
    report = {"strict": strict, "max_depth": max_depth, "splits": len(segs) - len(linedefs),
              "bsp_segments": len(segs),
              "sector_transitions": sum(1 for line in linedefs if line["back_sector"] not in (INVALID, line["front_sector"])),
              "sector_boundary_edges": len(boundary_linedefs),
              "openings": len(openings), "compiled_edges": len(visibility), "portal_views": len(vistas),
              "bound_surfaces": sum(e["surface"] != INVALID for e in visibility),
              "max_sector_boundary_edges": max(
                  sector["polygon_count"] for sector in sectors)}
    world = {"schema": 6, "name": map_path.stem, "asset_hash": asset_hash,
            "vertices": vertices, "materials": materials, "layers": layers,
            "authored_linedefs": authored, "linedefs": linedefs, "sidedefs": sidedefs,
            "render_surfaces": render_surfaces, "segs": segs, "nodes": nodes,
            "sectors": sectors, "sector_polygon_vertices": polygon_vertices,
            "sector_boundary_linedefs": boundary_linedefs, "layer_stacks": stacks,
            "openings": openings, "visibility_chains": visibility, "portal_views": vistas,
            "spawns": spawns, "sprite_patches": asset_data["sprite_patches"],
            "sprite_frames": asset_data["sprite_frames"],
            "sprite_states": asset_data["sprite_states"],
            "thing_types": asset_data["thing_types"], "map_things": map_things,
            "probes": probes, "root": root, "analysis": report}
    if covers:
        world["covers"] = covers
    if profile is not None:
        try:
            visibility_plan = analyze(world)
            paths = camera_paths(doc)
            if isinstance(paths, list) and any(isinstance(p, dict) and "duration" in p for p in paths):
                # An opaque perpendicular end wall interrupts every second sightline.
                visibility_plan["folded"] = True
                visibility_plan["routes"] = [r for r in visibility_plan["routes"] if len(r["path"]) == 1]
                visibility_plan["maxDepth"] = 2
            world["render_plan"] = compile_profile(world, asset_data, [properties(o) for o in objects], visibility_plan)
            world["render_plan"]["visibility"] = visibility_plan
            if "camera_paths" in doc or "camera_path" in doc:
                world["camera_paths"] = compile_route(doc, world)
                world["camera_routes"] = camera_routes(world["camera_paths"], world)
            if "sales_floor" in doc or "partitions" in doc or visibility_plan.get("folded"):
                world["grades"] = compile_grades(world)
                if "sales_floor" in doc:
                    if any(name in doc for name in ("street", "market", "partitions")):
                        raise MapError("sales floor cannot include legacy cover banks")
                    if not isinstance(doc.get("hall_stair"), dict):
                        raise MapError("sales floor requires hall_stair")
                    world["sales"] = compile_sales(doc["sales_floor"], doc["hall_stair"])
                    if doc.get("approaches") != [["neon","east",19,23.5,-5,-8],
                            ["landing","south",54.5,53,-8,-9],["market","north",88,91,-8,-6]]:
                        raise MapError("invalid approach stairs")
            if visibility_plan.get("folded") and "sales_floor" not in doc and "partitions" not in doc:
                raise MapError("folded route requires sales floor or partitions")
            if "partitions" in doc:
                world["partitions"] = compile_partitions(doc.get("partitions"), world)
                stock = world["partitions"]
                if [i for i,b in enumerate(stock) if "cover" in b] != [5, 6] or (
                        stock[5]["cover"], stock[6]["cover"]) != ("case", "rack"):
                    raise MapError("expected rental case and rack on the last two Stock rows")
                for name in ("market", "street"):
                    if name in doc:
                        boxes = compile_partitions(doc[name], world, name)
                        if len(boxes) != 7 or boxes[0]["z0"] < 54*Q:
                            raise MapError(f"{name} needs seven panels beyond the entry landing")
                        world[name] = boxes
            balance_flats(world, asset_data["tilemap"])
            if not world["render_plan"]["compact"]:
                specialize_graph(world)
            specialize(world)
            report.update(resources(world))
            report["portal_views"] = len(vistas)
            canonical = json.dumps(world, sort_keys=True, separators=(",", ":")).encode()
            world["profile_hash"] = int(hashlib.sha256(canonical).hexdigest()[:8], 16)
        except ValueError as exc:
            raise MapError(str(exc)) from exc
    return world, asset_data

def cpp_array(name: str, type_name: str, rows: list[str]) -> str:
    if not rows: return f"inline constexpr {type_name} {name}[1]{{}};\n"
    return f"inline constexpr {type_name} {name}[] = {{\n" + "".join(f"    {row},\n" for row in rows) + "};\n"

def emit_header(data: dict[str, Any], namespace: str) -> str:
    p: list[str] = ["#pragma once\n#include \"game/level/MapValidation.hpp\"\n\n", f"namespace generated::{namespace} {{\n"]
    p.append(f"inline constexpr uint8_t lightingGroupHorizontal = {LIGHTING_GROUPS['horizontal']};\n")
    p.append(f"inline constexpr uint8_t lightingGroupAmbient = {LIGHTING_GROUPS['ambient']};\n")
    p.append("static_assert(lightingGroupHorizontal == uint8_t(bsp::LightingGroup::Horizontal));\n")
    p.append("static_assert(lightingGroupAmbient == uint8_t(bsp::LightingGroup::Ambient));\n")
    scales = {s["texels_per_unit_q8"] for s in data["render_surfaces"]}
    scale = next(iter(scales)) if len(scales) == 1 else 0
    fits = all(0 <= s["texture_v_delta_q8"] <= 65535 for s in data["render_surfaces"])
    p.append(f"inline constexpr int32_t uniformScaleQ8 = {scale};\n")
    p.append(f"inline constexpr bool forwardTextureV = {str(fits).lower()};\n")
    p.append(cpp_array("vertices", "bsp::Vertex", [f"{{{x['y']}, {x['z']}}}" for x in data["vertices"]]))
    p.append(cpp_array("materials", "bsp::Material", [f"{{{x['stable_id']}u, {x['u0']}, {x['v0']}, {x['u1']}, {x['v1']}}}" for x in data["materials"]]))
    p.append(cpp_array("layers", "bsp::Layer", [f"{{{x['stable_id']}u, {x['x_offset']}, {x['x_width']}, {x['texels_per_unit']}}}" for x in data["layers"]]))
    p.append(cpp_array("authored", "bsp::AuthoredLinedef", [f"{{{x['stable_id']}u, {x['canonical']}}}" for x in data["authored_linedefs"]]))
    p.append(cpp_array("linedefs", "bsp::Linedef", [f"{{{x['v0']}, {x['v1']}, {x['front_sector']}, {x['back_sector']}, {x['sidedef_offset']}, {x['sidedef_count']}, 0, {x['stable_id']}u}}" for x in data["linedefs"]]))
    p.append(cpp_array("sidedefs", "bsp::Sidedef", [f"{{{x['linedef']}, {x['layer']}, {x['material']}, {x['side']}, 0, {x['texture_v0']}, {x['texture_v1']}, {x['stable_id']}u}}" for x in data["sidedefs"]]))
    p.append(cpp_array("renderSurfaces", "bsp::RenderSurface", [f"{{{x['layer']}, {x['side']}, {x['lighting_group']}, {x['x_left_q8']}, {x['x_right_q8']}, {x['texels_per_unit_q8']}, {x['material_u0']}, {x.get('trim_v', x['material_v0'])}, {x.get('trim_v', 0) + x['material_v1']}, {x['vista_v']}, {x['texture_v0_q8']}, {x['texture_v_delta_q8']}}}" for x in data["render_surfaces"]]))
    p.append(cpp_array("segs", "bsp::Seg", [f"{{{x['v0']}, {x['v1']}, {x['linedef']}, {x['authored_order']}, {x['texture_v0']}, {x['texture_v1']}}}" for x in data["segs"]]))
    p.append(cpp_array("nodes", "bsp::BspNode", [f"{{{x['y']}, {x['z']}, {x['dy']}, {x['dz']}, {x['seg_offset']}, {x['seg_count']}, 0, {x['front']}, {x['back']}}}" for x in data["nodes"]]))
    p.append(cpp_array("sectors", "bsp::Sector", [f"{{{x['stable_id']}u, {x['polygon_offset']}, {x['polygon_count']}, {x['stack_offset']}, {x['stack_count']}, {x['light_level']}, {x['opening']}}}" for x in data["sectors"]]))
    p.append(cpp_array("polygonVertices", "bsp::VertexId", [str(x) for x in data["sector_polygon_vertices"]]))
    p.append(cpp_array("boundaryLinedefs", "bsp::LinedefId", [str(x) for x in data["sector_boundary_linedefs"]]))
    p.append(cpp_array("visibilityChains", "bsp::ChainEdge", [
        f"{{{x['far_z']}, {x['dy']}, {x['dz']}, {x['linedef']}, {x['surface']}, {x['destination']}}}"
        for x in data["visibility_chains"]]))
    p.append(cpp_array("openings", "bsp::Opening", [
        f"{{{x['linedef']}, {x['next']}, {x['start']}, {x['z']}, {x['left']}, {x['right']}, {x['bottom']}, {x['top']}}}"
        for x in data["openings"]]))
    p.append(cpp_array("stacks", "bsp::LayerId", [str(x) for x in data["layer_stacks"]]))
    covers = data.get("covers", [])
    p.append(cpp_array("coverData", "bsp::Cover", [
        f"{{{c['tread']}, {c['cover']}, {c['vault']}, {c['approach']}, {c['landing']}}}"
        for c in covers]))
    p.append(f"inline constexpr bsp::Span<bsp::Cover> covers{{coverData, {len(covers)}}};\n")
    p.append(cpp_array("stateNames", "uint32_t", [
        f"{stable_id(state['id'])}u" for state in data["sprite_states"]]))
    p.append(cpp_array("spawns", "bsp::Spawn", [f"{{{x['x']}, {x['y']}, {x['z']}, {x['pitch']}, {x['fov']}, {x['sector']}}}" for x in data["spawns"]]))
    p.append(cpp_array("spritePatches", "bsp::SpritePatch", [
        f"{{{x['tile_index']}, {x['width']}, {x['pivot_x']}, {x['pivot_y']}, " +
        ", ".join(map(str, x["bounds"])) + ", {" +
        ", ".join(f"0x{mask:x}u" for mask in x["rows"]) + "}}"
        for x in data["sprite_patches"]]))
    p.append(cpp_array("spriteFrames", "bsp::SpriteFrame", [
        "{{" + ", ".join(str(patch) for patch in
            (x["patches"] + [INVALID] * (8 - len(x["patches"])))) + "}, " +
        f"{len(x['patches'])}, {x['mirror_mask']}}}"
        for x in data["sprite_frames"]]))
    p.append(cpp_array("spriteStates", "bsp::SpriteState", [
        f"{{{x['frame']}, {x['next']}, {x['tics']}, 0}}"
        for x in data["sprite_states"]]))
    p.append(cpp_array("thingTypes", "bsp::ThingType", [
        f"{{{x['stable_id']}u, {x['size_x_q8']}, {x['size_y_q8']}, "
        f"{x['spawn_state']}, "
        f"bsp::ThingKind::{'Enemy' if x['kind'] else 'Prop'}, 0}}"
        for x in data["thing_types"]]))
    p.append(cpp_array("mapThings", "bsp::MapThing", [
        f"{{{x['stable_id']}u, {x['x_q8']}, {x['y_q8']}, {x['z_q8']}, "
        f"{x['velocity_x_q8']}, {x['velocity_y_q8']}, {x['velocity_z_q8']}, "
        f"{x['type']}, {x['angle']}, {x['sector']}, {x['patrol_half_q8']}}}"
        for x in data["map_things"]]))
    p.append(cpp_array("probes", "bsp::Probe", [f"{{{x['x']}, {x['y']}, {x['z']}, {x['expect_sector']}, {x['connection']}, {x['connection_side']}, 0}}" for x in data["probes"]]))
    if "camera_paths" in data:
        p.append(emit_route(data["camera_paths"], data["camera_routes"]))
    if "partitions" in data or "sales" in data:
        p.append("namespace cameraPath {\nstruct Partition { int16_t x0, x1, z0, z1; };\n")
        for name in ("partitions", "market", "street"):
            if name in data:
                p.append(cpp_array(name, "Partition", [
                    f"{{{b['x0']}, {b['x1']}, {b['z0']}, {b['z1']}}}" for b in data[name]]))
                p.append(cpp_array(name + "Heights", "int16_t",
                                   [str(b.get("height", 0)) for b in data[name]]))
                slots = [i for i, b in enumerate(data[name]) if "cover" in b]
                mask = sum(1 << i for i in slots)
                p.append(f"inline constexpr unsigned {name}Mask = {mask};\n")
                if name == "market":
                    for kind, label in (("produce", "counter"), ("delivery", "delivery"), ("ice", "ice")):
                        slot = next(i for i in slots if data[name][i]["cover"] == kind)
                        p.append(f"inline constexpr int {label}Slot = {slot};\n")
                elif name == "street":
                    p.append(f"inline constexpr int carCount = {len(slots)};\n")
        if "sales" in data:
            sales = data["sales"]
            start, run, rise = sales["stair"]
            p.append(f"inline constexpr int stairStart={start}, treadRun={run}, treadRise={rise};\n")
            for name, rows in (("sales",sales["boxes"]),("cells",sales["cells"])):
                p.append(cpp_array(name,"Partition",["{" + ", ".join(map(str,r[:4])) + "}" for r in rows]))
            p.append(f"inline constexpr int greenSlot = {sales['green']};\n")
            mask=sales["visibility"]
            rows=[tuple(mask[i:i+9]) for i in range(0,len(mask),9)]
            unique=list(dict.fromkeys(rows))
            if len(unique)>256:
                raise MapError("visibility index overflow")
            p.append(cpp_array("viewOffsets","uint8_t",[str(unique.index(r)) for r in rows]))
            p.append(cpp_array("viewMask","uint8_t",[str(b) for r in unique for b in r]))
            flags = {"wall":0, "pier":12, "endcap":4, "case":5, "rack":7}
            p.append(cpp_array("fixture","uint8_t",[str(flags[r[4]]) for r in sales["boxes"]]))
            # Consecutive destinations often have the same first hop.
            # Encode the signed neighbour delta and a run of 1..7 cells.
            # A zero run code introduces an explicit byte length.
            starts, turns = [], []
            for here,row in enumerate(sales["hops"]):
                starts.append(str(len(turns)))
                i=0
                while i<len(row):
                    delta=row[i]-here
                    if not -16<=delta<=15:
                        raise MapError("route neighbour delta overflow")
                    end=i+1
                    while end<len(row) and row[end]==row[i]:
                        end+=1
                    n=end-i
                    turns.append(str((delta+16)*8+(n if n<8 else 0)))
                    if n>=8:
                        turns.append(str(n))
                    i=end
            p.append(cpp_array("routeStart","uint16_t",starts+[str(len(turns))]))
            p.append(cpp_array("routeTurn","uint8_t",turns))
        p.append("struct Grade { int16_t z0, z1, y0, y1; uint16_t dropQ16; uint8_t steps; };\n")
        p.append(cpp_array("grades", "Grade", [
            f"{{{g['z0']}, {g['z1']}, {g['y0']}, {g['y1']}, {g['drop_q16']}, {g['steps']}}}"
            for g in data["grades"]]))
        p.append("}\n")
    if "profile_hash" in data:
        p.append(f'inline constexpr uint32_t profileHash = {data["profile_hash"]}u;\n')
    h = int(data["asset_hash"][:8], 16)
    def span(name: str, key: str) -> str: return f"{{{name}, {len(data[key])}}}"
    p.append("inline constexpr bsp::MapData map = {" + ", ".join([
        span("vertices", "vertices"), span("materials", "materials"), span("layers", "layers"),
        span("authored", "authored_linedefs"), span("linedefs", "linedefs"), span("sidedefs", "sidedefs"), span("renderSurfaces", "render_surfaces"),
        span("segs", "segs"), span("nodes", "nodes"), span("sectors", "sectors"),
        span("polygonVertices", "sector_polygon_vertices"), span("boundaryLinedefs", "sector_boundary_linedefs"),
        span("visibilityChains", "visibility_chains"), span("openings", "openings"),
        span("stacks", "layer_stacks"), span("spawns", "spawns"),
        span("spritePatches", "sprite_patches"), span("spriteFrames", "sprite_frames"),
        span("spriteStates", "sprite_states"), span("thingTypes", "thing_types"),
        span("mapThings", "map_things"), span("probes", "probes"),
        str(data["root"]), f"0x{h:08x}u"]) + "};\n")
    p.append("static_assert(bsp::validateMap(map), \"invalid generated map\");\n")
    p.append("inline constexpr auto runtime = bsp::runtimeMap(map);\n}\n")
    return "".join(p)

def write_outputs(data: dict[str, Any], namespace: str, canonical: Path | None,
                  header: Path | None, analysis: Path | None) -> None:
    if canonical or not (header or analysis):
        encoded = json.dumps(data, sort_keys=True, indent=2) + "\n"
        if canonical:
            canonical.write_text(encoded)
        else:
            print(encoded, end="")
    if analysis:
        analysis.write_text(json.dumps(data["analysis"], sort_keys=True, indent=2) + "\n")
    if header:
        header.write_text(emit_header(data, namespace))


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--map", required=True, type=Path)
    parser.add_argument("--assets", type=Path)
    parser.add_argument("--json", type=Path)
    parser.add_argument("--header", type=Path)
    parser.add_argument("--analysis", type=Path)
    parser.add_argument("--namespace")
    parser.add_argument("--no-strict", action="store_true")
    args = parser.parse_args()
    try:
        data = compile_map(args.map, args.assets, not args.no_strict)
        write_outputs(data, args.namespace or args.map.stem.replace("-", "_"),
                      args.json, args.header, args.analysis)
    except MapError as exc:
        parser.error(str(exc))
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
