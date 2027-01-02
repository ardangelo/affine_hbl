"""One private build at a time. Only publish bytes from a successfully previewed draft."""
from collections import namedtuple
import json
import os
from pathlib import Path
import shutil
import select
import signal
import struct
import subprocess
import tempfile

from ..camera_path import compile_route, paths as camera_paths

Issue = namedtuple("Issue", "route tic z samples actual expected x y cycles entries flags")
Route = namedtuple("Route", "steps cycles complete")
Review = namedtuple("Review", "route tic game reference z x y eye_x eye_y cosine sine cycles entries samples")
REVIEW_POSE = struct.Struct("<10i")
SURFACES = ("plane", "Arcade", "Gallery", "Stockroom", "arch", "shutter", "Arcade counter", "Gallery counter")

FIELDS = ("sector", "rejected", "conflicts", "admitted", "dropped", "pitch", "fov",
          "tic", "duration", "runner_x", "runner_z", "eye_x", "eye_y", "eye_z",
          "runner_room", "turning", "heading", "mirror", "right", "forward", "cosine", "sine", "lateral", "height", "horizon")
REPORT = struct.Struct(f"<{len(FIELDS)}i")


def project_state(sources):
    root = sources.root
    # Don't overwrite a concurrent regeneration or publish a preview from a changed compiler.
    files = [root / "Makefile", root / "game/core.sources", root / "tools/stage_designer/worker.cpp",
             root / "tools/stage_designer/Traversal.hpp",
             root / "tools/bsp-viewer/viewer_core.cpp", *root.glob("tools/*.py")]
    if sources.product:
        files += [root / "tools/bsp-viewer/src/diagnostics.gen.ts",
                  *root.glob("maps/demo*"), *root.glob("game/generated/*")]
    for folder in ("game", "math", "system"):
        files.extend(p for p in (root / folder).rglob("*") if p.suffix in {".cpp", ".hpp"} and p.parent != root / "game/generated")
    return {p: p.stat().st_mtime_ns for p in files if p.is_file()}


def replace(path, data):
    with tempfile.NamedTemporaryFile(dir=path.parent, delete=False) as tmp:
        tmp.write(data)
    try:
        os.chmod(tmp.name, path.stat().st_mode if path.exists() else 0o644)
        os.replace(tmp.name, path)
    finally:
        Path(tmp.name).unlink(missing_ok=True)


def segment_data(path):
    fields = [path["start"], path["end"], int(path["mirror"]), *path["lane"]]
    for row in (*path["limits"], *path["left"], *path["right"]):
        fields.extend(row)
    return " ".join(map(str, fields))


def curve_data(route):
    return " ".join(map(segment_data, route))


def layout(doc):
    return {k:v for k,v in doc.items() if k not in ("camera_path", "camera_paths")}


class Build:
    def __init__(self, sources, draft, surfaces):
        self.temp = tempfile.TemporaryDirectory(prefix="stage-")
        self.path = Path(self.temp.name)
        self.draft = draft
        self.worker = self.audit = None
        self.routes = {}
        self.issues = []
        doc = json.loads(draft)
        groups = {layer["name"]: layer.get("objects", []) for layer in doc["layers"]}
        self.crossing = (bool(camera_paths(doc)) and len(groups["sectors"]) >= 2 and
                         [o.get("name") for o in groups["things"]] ==
                         ["Lookout", "Mechanic", "Chief", "Runner"])
        self.layout = layout(doc)
        paths = sources.stage(self.path, draft)
        self.asset_map = paths[1]
        self.surfaces = surfaces
        (self.asset_map.parent / "surfaces.json").write_bytes(surfaces)
        for folder in ("tools/bsp-viewer/src", "game/generated", "maps"):
            (self.path / folder).mkdir(parents=True, exist_ok=True)
        for src in (sources.root / "tools").glob("*.py"):
            shutil.copyfile(src, self.path / "tools" / src.name)
        self.log = self.path / "build.log"
        # The generator writes its fixed engine outputs relative to its own copy.
        bake = ("from tools.generate_demo_assets import generate; from pathlib import Path; "
                "import sys; generate(*map(Path, sys.argv[1:]))")
        with self.log.open("w") as log:
            self.job = subprocess.Popen(
                ["sh", "-ec", 'if test -n "$7"; then make build/characters/contacts.json; fi; '
                 '(cd "$1" && python3 -c "$2" "$3" "$4" "$5") && '
                 'make stage-worker STAGE="$1" STAGE_CAMERA="$6"', "stage", self.path, bake, *paths,
                 "1" if self.crossing else "", "1" if sources.shop else ""],
                cwd=sources.root, stdout=log, stderr=subprocess.STDOUT, start_new_session=True)

    def finish(self):
        if self.job.wait():
            lines = self.log.read_text().splitlines()
            raise ValueError(next((s for s in reversed(lines) if "Error:" in s or "error:" in s),
                                  "\n".join(lines[-6:])))
        world = json.loads((self.path / "game/generated/doorway.json").read_text())
        self.world = world
        if self.crossing:
            self.curve = curve_data(world["camera_paths"])
        self.sectors = [s["id"] for s in world["sectors"]]
        self.worker = subprocess.Popen([self.path / "preview"], stdin=subprocess.PIPE,
                                       stdout=subprocess.PIPE, bufsize=0)
        self.hash, = struct.unpack("<I", self.read(4))
        if self.hash != world["profile_hash"]:
            raise ValueError("Preview and draft profile hashes differ")

        if self.crossing and world["camera_paths"][0].get("side_opening"):
            # A file keeps the diagnostic stream off Blender's event loop,
            # even when a broken draft fails on every frame.
            self.report = self.path / "traversal.txt"
            curve = self.path / "rails.txt"
            curve.write_text(self.curve + "\n")
            with curve.open() as src, self.report.open("w") as dst:
                self.audit = subprocess.Popen([self.path / "preview", "-1", "-1"], stdin=src, stdout=dst)

    def finish_audit(self, wait):
        if not self.audit or (not wait and self.audit.poll() is None):
            return False
        if self.audit.wait(timeout=30):
            raise ValueError("Traversal checker failed")
        routes, issues = {}, []
        for record in self.report.read_text().splitlines():
            kind, *values = record.split()
            if kind == "route":
                routes[int(values[0])] = Route(*map(int, values[1:]))
            elif kind == "issue":
                issues.append(Issue(*map(int, values)))
        if set(routes) != set(range(34)):
            raise ValueError("Incomplete traversal report")
        self.routes, self.issues = routes, issues
        self.audit = None
        return True

    def review(self, route, tic):
        tic = min(max(tic, 0), self.routes[route].steps-1)
        result = subprocess.run([self.path / "preview", str(route), str(tic)],
                                input=(self.curve+"\n").encode(), capture_output=True, timeout=5)
        size = 240*160*4
        if result.returncode or len(result.stdout) != REVIEW_POSE.size + size*2:
            raise ValueError("Cannot reconstruct traversal frame")
        pixels = result.stdout[REVIEW_POSE.size:]
        return Review(route, tic, pixels[:size], pixels[size:], *REVIEW_POSE.unpack_from(result.stdout))

    def read(self, size):
        data = bytearray()
        pipe = self.worker.stdout
        while len(data) < size:
            if not select.select([pipe], [], [], 3)[0]:
                raise TimeoutError("Preview timed out")
            part = pipe.read(size - len(data))
            if not part:
                raise ValueError("Preview worker stopped")
            data.extend(part)
        return bytes(data)

    def live_curve(self, doc):
        if not self.crossing or self.layout != layout(doc):
            return None
        route = compile_route(doc, self.world)
        def views(items):
            return [(p["rooms"], p["anchors"], p["image"], p["exit_image"], p.get("duration"), p.get("exposure"), p.get("side_opening"),
                     p["start"] if items[0].get("side_opening") else None) for p in items]
        if views(route) == views(self.world["camera_paths"]):
            return curve_data(route)
        return None

    def render(self, pose, live=None):
        if pose[0] and not self.crossing:
            raise ValueError("Turn preview needs the shop roster. Switch to Free Eye for this layout.")
        command = " ".join(map(str, pose))
        if pose[0]:
            command += " " + (live or self.curve)
        self.worker.stdin.write((command + "\n").encode())
        stats = dict(zip(FIELDS, REPORT.unpack(self.read(REPORT.size)), strict=True))
        if stats["tic"] < 0:
            raise ValueError("Cannot traverse the turn. Center Runner X within the door and check travel and anchors.")
        return stats, self.read(240 * 160 * 4)

    def publish(self, sources, state):
        sources.check()
        if project_state(sources) != state:
            raise ValueError("Build files changed on disk. Reload before applying.")
        updates = {}
        if sources.product:
            outputs = [*(self.path / "game/generated").iterdir(),
                       self.path / "tools/bsp-viewer/src/diagnostics.gen.ts",
                       *(self.path / "maps").glob("demo*")]
            updates = {sources.root / p.relative_to(self.path): p.read_bytes() for p in outputs}
            updates[sources.assets] = self.asset_map.read_bytes()
            updates[sources.surface_path] = self.surfaces
        updates[sources.map] = self.draft
        backups = {}
        try:
            for dest, new in updates.items():
                old = dest.read_bytes() if dest.exists() else None
                if old != new:
                    backups[dest] = old
                    replace(dest, new)
        except Exception:
            for dest, old in backups.items():
                if old is None:
                    dest.unlink(missing_ok=True)
                else:
                    replace(dest, old)
            raise
        sources.inputs[sources.map] = self.draft
        if sources.product:
            sources.inputs[sources.surface_path] = self.surfaces
            sources.inputs[sources.assets] = updates[sources.assets]
            sources.manifest = json.loads(self.surfaces)

    def close(self):
        if self.job.poll() is None:
            try:
                os.killpg(self.job.pid, signal.SIGTERM)
            except ProcessLookupError:
                pass
            self.job.wait()
        if self.audit:
            self.audit.terminate()
            self.audit.wait()
        if self.worker:
            self.worker.stdin.close()
            self.worker.stdout.close()
            self.worker.terminate()
            self.worker.wait()
        self.temp.cleanup()
