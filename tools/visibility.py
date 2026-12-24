"""Conservative YZ visibility bounds for forward portal chains."""

from fractions import Fraction
from itertools import combinations


def sightline(windows):
    """Does any straight line y = slope*z + intercept pass every interval?

    A lower endpoint at i must not exceed an upper endpoint at j after
    subtracting slope*z. Eliminating the common intercept gives one range
    of possible slopes. Test every pair, using exact rational comparisons.
    """
    if len(windows) < 2:
        return True
    pairs = list(combinations(windows, 2))
    if any(b[0] <= a[0] for a, b in pairs):
        raise ValueError("portal path must advance in Z")
    lower = max(Fraction(b[1] - a[2], b[0] - a[0]) for a, b in pairs)
    upper = min(Fraction(b[2] - a[1], b[0] - a[0]) for a, b in pairs)
    return lower <= upper


def analyze(world):
    """Include every possible root, independent of camera pitch, X or FOV."""
    openings, lines = world["openings"], world["linedefs"]
    vertices = world["vertices"]
    exits = [[] for _ in world["sectors"]]
    intervals = []
    for i, gate in enumerate(openings):
        line = lines[gate["linedef"]]
        source = line["front_sector"]
        if gate["next"] != line["back_sector"] or gate["next"] <= source:
            raise ValueError("expected a forward gate")
        exits[source].append(i)
        height = vertices[line["v1"]]["y"] - vertices[line["v0"]]["y"]
        # Widen both edges by two vertical samples (including reduced
        # pages), plus one Q8 tick for the derived opening coordinate.
        guard = (height + 31) // 32 + 1
        intervals.append((gate["z"], gate["bottom"] - guard, gate["top"] + guard))

    routes = []
    blocked = []

    def visit(root, room, path):
        for edge in exits[room]:
            chain = path + [edge]
            if not sightline([intervals[i] for i in chain]):
                blocked.append(chain)
                continue
            if len(chain) >= 4:
                raise ValueError(f"fifth room may be visible through openings {chain}")
            child = openings[edge]["next"]
            routes.append(dict(root=root, destination=child, path=chain))
            visit(root, child, chain)

    for root in range(len(exits)):
        visit(root, root, [])
    if len(routes) > 255:
        raise ValueError("too many portal paths for the actor route index")
    counts = {}
    for route in routes:
        key = route["root"], route["destination"]
        counts[key] = counts.get(key, 0) + 1
        if counts[key] > 2:
            raise ValueError("more than two simultaneous paths to a chamber")
    return dict(
        exits=exits,
        routes=routes,
        blocked=blocked,
        maxDepth=max((len(r["path"]) + 1 for r in routes), default=1),
    )


def resources(world):
    plan = world["render_plan"]
    graph = plan["visibility"]
    return dict(
        max_visible_depth=graph["maxDepth"],
        possible_paths=len(graph["routes"]),
        blocked_paths=len(graph["blocked"]),
        software_texture_bytes=plan["textureBytes"],
        streamed_row_tags=plan.get("streamSlots", 0) * 28,
        software_slots=plan.get("streamSlots", sum("cache" in r for r in plan["rooms"])),
        writable_tiles=plan.get("pageTiles")
        or max(((x1 - x0) * (y1 - y0) // 64 for x0, x1, y0, y1 in plan["layouts"].values()), default=0),
        palette_banks=len(
            {v >> 4 for v in plan["tints"]}
            | {item["tint"] >> 4 for item in plan["trims"]}
            | {r[key] >> 4 for r in plan["rooms"] for key in ("wallTint", "flatTint") if key in r}
        ),
    )
