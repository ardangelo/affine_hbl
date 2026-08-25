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

Q = 256
INVALID = 0xFFFF
LIGHTING_GROUPS = {"horizontal": 0, "ambient": 1}
MAX_RENDER_SEGMENTS = 64
MAX_SECTOR_BOUNDARY_EDGES = 16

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

def compile_assets(path: Path) -> tuple[list[dict[str, Any]], str]:
    doc = load_json(path)
    tile = layer_by_name(doc, "affine-map")
    if tile.get("type") != "tilelayer" or tile.get("width") != 128 or tile.get("height") != 128:
        raise MapError("affine-map must be one 128×128 tile layer")
    data = tile.get("data")
    if not isinstance(data, list) or len(data) != 128 * 128:
        raise MapError("affine-map must contain 16384 uncompressed entries")
    if any(not isinstance(entry, int) or entry < 0 or entry > 256 for entry in data):
        raise MapError("affine-map tile IDs must be untransformed 8-bit GIDs")
    tilesets = doc.get("tilesets", [])
    if len(tilesets) != 1 or not isinstance(tilesets[0].get("source"), str):
        raise MapError("asset map must use exactly one external tileset")
    objects = layer_by_name(doc, "materials").get("objects", [])
    materials: list[dict[str, Any]] = []
    seen: set[str] = set()
    for obj in objects:
        props = properties(obj)
        name = object_name(obj, props)
        if name in seen:
            raise MapError(f"duplicate material {name}")
        seen.add(name)
        x, y = q24(obj.get("x", 0)) // Q, q24(obj.get("y", 0)) // Q
        w, h = q24(obj.get("width", 0), positive=True) // Q, q24(obj.get("height", 0), positive=True) // Q
        if min(x, y) < 0 or x + w > 1024 or y + h > 1024:
            raise MapError(f"material {name} exceeds affine map")
        lighting = require_string(props, "lighting")
        if lighting not in LIGHTING_GROUPS:
            raise MapError("property lighting must be exactly ambient or horizontal")
        materials.append({"id": name, "stable_id": stable_id(name), "u0": x, "v0": y,
                          "u1": x + w, "v1": y + h, "lighting": lighting,
                          "lighting_group": LIGHTING_GROUPS[lighting]})
    canonical = json.dumps(doc, sort_keys=True, separators=(",", ":")).encode()
    return materials, hashlib.sha256(canonical).hexdigest()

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


def compile_map(map_path: Path, assets_path: Path | None = None, strict: bool = True) -> dict[str, Any]:
    doc = load_json(map_path)
    top = properties(doc)
    declared_assets = require_string(top, "asset_map")
    resolved_assets = (map_path.parent / declared_assets).resolve()
    if assets_path is not None and assets_path.resolve() != resolved_assets:
        raise MapError("--assets does not match geometry asset_map")
    materials, asset_hash = compile_assets(resolved_assets)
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
    for obj in layer_by_name(doc, "sectors").get("objects", []):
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
        authored.append({"id": name, "stable_id": stable_id(name), "canonical": line_id})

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
        if front_stack != list(reversed(back_stack)):
            raise MapError(f"portal {line['id']} sector stacks must reverse")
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
            segs, sectors, stacks, polygon_vertices, boundary_linedefs)):
        raise MapError("16-bit generated range capacity exceeded")
    report = {"strict": strict, "max_depth": max_depth, "splits": 0, "hits": len(segs),
              "third_layer_hits": 0, "out_of_stack_hits": 0, "missing_primary_hits": 0,
              "sector_transitions": sum(1 for line in linedefs if line["back_sector"] not in (INVALID, line["front_sector"])),
              "containment_violations": 0,
              "sector_boundary_edges": len(boundary_linedefs),
              "max_sector_boundary_edges": max(
                  sector["polygon_count"] for sector in sectors)}
    return {"schema": 4, "name": map_path.stem, "asset_hash": asset_hash,
            "vertices": vertices, "materials": materials, "layers": layers,
            "authored_linedefs": authored, "linedefs": linedefs, "sidedefs": sidedefs,
            "render_surfaces": render_surfaces, "segs": segs, "nodes": nodes, "sectors": sectors,
            "sector_polygon_vertices": polygon_vertices,
            "sector_boundary_linedefs": boundary_linedefs,
            "layer_stacks": stacks, "spawns": spawns, "probes": probes,
            "root": root, "analysis": report}

def cpp_array(name: str, type_name: str, rows: list[str]) -> str:
    if not rows: return f"inline constexpr {type_name} {name}[1]{{}};\n"
    return f"inline constexpr {type_name} {name}[] = {{\n" + "".join(f"    {row},\n" for row in rows) + "};\n"

def emit_header(data: dict[str, Any], namespace: str) -> str:
    p: list[str] = ["#pragma once\n#include \"game/BSP.hpp\"\n\n", f"namespace generated::{namespace} {{\n"]
    p.append(f"inline constexpr uint8_t lightingGroupHorizontal = {LIGHTING_GROUPS['horizontal']};\n")
    p.append(f"inline constexpr uint8_t lightingGroupAmbient = {LIGHTING_GROUPS['ambient']};\n")
    p.append("static_assert(lightingGroupHorizontal == uint8_t(bsp::LightingGroup::Horizontal));\n")
    p.append("static_assert(lightingGroupAmbient == uint8_t(bsp::LightingGroup::Ambient));\n")
    p.append(cpp_array("vertices", "bsp::Vertex", [f"{{{x['y']}, {x['z']}}}" for x in data["vertices"]]))
    p.append(cpp_array("materials", "bsp::Material", [f"{{{x['stable_id']}u, {x['u0']}, {x['v0']}, {x['u1']}, {x['v1']}}}" for x in data["materials"]]))
    p.append(cpp_array("layers", "bsp::Layer", [f"{{{x['stable_id']}u, {x['x_offset']}, {x['x_width']}, {x['texels_per_unit']}}}" for x in data["layers"]]))
    p.append(cpp_array("authored", "bsp::AuthoredLinedef", [f"{{{x['stable_id']}u, {x['canonical']}}}" for x in data["authored_linedefs"]]))
    p.append(cpp_array("linedefs", "bsp::Linedef", [f"{{{x['v0']}, {x['v1']}, {x['front_sector']}, {x['back_sector']}, {x['sidedef_offset']}, {x['sidedef_count']}, 0, {x['stable_id']}u}}" for x in data["linedefs"]]))
    p.append(cpp_array("sidedefs", "bsp::Sidedef", [f"{{{x['linedef']}, {x['layer']}, {x['material']}, {x['side']}, 0, {x['texture_v0']}, {x['texture_v1']}, {x['stable_id']}u}}" for x in data["sidedefs"]]))
    p.append(cpp_array("renderSurfaces", "bsp::RenderSurface", [f"{{{x['layer']}, {x['side']}, {x['lighting_group']}, {x['x_left_q8']}, {x['x_right_q8']}, {x['texels_per_unit_q8']}, {x['material_u0']}, {x['material_v0']}, {x['material_v1']}, {x['texture_v0_q8']}, {x['texture_v_delta_q8']}}}" for x in data["render_surfaces"]]))
    p.append(cpp_array("segs", "bsp::Seg", [f"{{{x['v0']}, {x['v1']}, {x['linedef']}, {x['authored_order']}, {x['texture_v0']}, {x['texture_v1']}}}" for x in data["segs"]]))
    p.append(cpp_array("nodes", "bsp::BspNode", [f"{{{x['y']}, {x['z']}, {x['dy']}, {x['dz']}, {x['seg_offset']}, {x['seg_count']}, 0, {x['front']}, {x['back']}}}" for x in data["nodes"]]))
    p.append(cpp_array("sectors", "bsp::Sector", [f"{{{x['stable_id']}u, {x['polygon_offset']}, {x['polygon_count']}, {x['stack_offset']}, {x['stack_count']}, {x['light_level']}}}" for x in data["sectors"]]))
    p.append(cpp_array("polygonVertices", "bsp::VertexId", [str(x) for x in data["sector_polygon_vertices"]]))
    p.append(cpp_array("boundaryLinedefs", "bsp::LinedefId", [str(x) for x in data["sector_boundary_linedefs"]]))
    p.append(cpp_array("stacks", "bsp::LayerId", [str(x) for x in data["layer_stacks"]]))
    p.append(cpp_array("spawns", "bsp::Spawn", [f"{{{x['x']}, {x['y']}, {x['z']}, {x['pitch']}, {x['fov']}, {x['sector']}}}" for x in data["spawns"]]))
    p.append(cpp_array("probes", "bsp::Probe", [f"{{{x['x']}, {x['y']}, {x['z']}, {x['expect_sector']}, {x['connection']}, {x['connection_side']}, 0}}" for x in data["probes"]]))
    h = int(data["asset_hash"][:8], 16)
    def span(name: str, key: str) -> str: return f"{{{name}, {len(data[key])}}}"
    p.append("inline constexpr bsp::MapData map = {" + ", ".join([
        span("vertices", "vertices"), span("materials", "materials"), span("layers", "layers"),
        span("authored", "authored_linedefs"), span("linedefs", "linedefs"), span("sidedefs", "sidedefs"), span("renderSurfaces", "render_surfaces"),
        span("segs", "segs"), span("nodes", "nodes"), span("sectors", "sectors"),
        span("polygonVertices", "sector_polygon_vertices"), span("boundaryLinedefs", "sector_boundary_linedefs"),
        span("stacks", "layer_stacks"), span("spawns", "spawns"),
        span("probes", "probes"), str(data["root"]), f"0x{h:08x}u"]) + "};\n")
    p.append("static_assert(bsp::validateMap(map), \"invalid generated map\");\n}\n")
    return "".join(p)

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
        encoded = json.dumps(data, sort_keys=True, indent=2) + "\n"
        if args.json: args.json.write_text(encoded)
        if args.analysis: args.analysis.write_text(json.dumps(data["analysis"], sort_keys=True, indent=2) + "\n")
        if args.header: args.header.write_text(emit_header(data, args.namespace or args.map.stem.replace("-", "_")))
        if not any((args.json, args.header, args.analysis)): print(encoded, end="")
    except MapError as exc:
        parser.error(str(exc))
    return 0

if __name__ == "__main__":
    raise SystemExit(main())
