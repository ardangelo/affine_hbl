"""A single editing session. Poll on Blender's main thread, or wait in a batch script."""
import json
import time

import bpy
import numpy as np

from . import stage
from .geometry import Guides
from .preview import Build, project_state
from .sources import Sources


def camera(eye):
    x, z, y = eye.location
    return (0, round(x*256), round(y*256), round(z*256),
            round(eye["pitch_deg"]*65536/360), round(eye["fov_deg"]*65536/360), int(eye["shadows"]))


# Blender float images use linear light, bottom row first.
_s = np.arange(256, dtype=np.float32) / 255
_LINEAR = np.where(_s <= .04045, _s/12.92, ((_s+.055)/1.055)**2.4)


class Session:
    def __init__(self, root, path):
        self.sources = Sources(root, path)
        self.state = project_state(self.sources)
        self.source = self.sources.inputs[self.sources.map]
        self.guides = Guides(self.sources)
        scene = bpy.data.scenes.new(self.sources.map.stem)
        self.name = scene.name
        try:
            stage.populate(scene, self.doc)
            self.surfaces = self.sources.inputs[self.sources.surface_path]
            if self.sources.room_lighting:
                cfg = self.sources.manifest["lighting"]
                scene["arch_reach"], scene["shutter_reach"] = cfg["doorwayReach"]
                scene["shadow_weight"] = cfg["shadowWeight"]
                for key in ("arch_reach", "shutter_reach"):
                    scene.id_properties_ui(key).update(min=0, max=7, description="World units into the next room. Zero disables transfer")
                scene.id_properties_ui("shadow_weight").update(min=0, max=16, description="Floor contribution under contacts, in sixteenths")
        except Exception:
            bpy.data.scenes.remove(scene)
            raise
        self.image = bpy.data.images.new(f"{self.name} · Engine", width=240, height=160,
                                         float_buffer=True).name
        self.running = self.good = None
        self.signature = self.pose = self.draft = None
        self.status = "Loading"
        self.error = ""
        self.stats = {}
        self.pixels = self.comparison = self.review = None
        self.hidden = set()
        self.playing = False
        self.live = None
        self.last_step = 0
        self.failed_pose = None

    @property
    def doc(self):
        if "profile" in self.scene:
            return json.loads(self.scene["profile"])
        return self.sources.doc

    @property
    def scene(self):
        return bpy.data.scenes[self.name]

    @property
    def ready(self):
        return (self.good is not None and not self.error and self.good.draft == self.draft
                and self.good.surfaces == self.surfaces)

    @property
    def edited_surfaces(self):
        return self.surfaces != self.sources.inputs[self.sources.surface_path]

    def close(self):
        for build in (self.running, self.good):
            if build:
                build.close()
        self.running = self.good = None

    @property
    def showing(self):
        return self.ready or (self.live is not None and self.scene.stage_camera.active and not self.error)

    def step(self, now):
        preview = self.scene.stage_camera
        if not self.playing or not preview.active or not self.showing or not self.stats.get("duration"):
            self.last_step = now
            return
        # Run against the hardware clock. A slow redraw skips display samples
        # without dropping simulation tics from the reconstructed crossing.
        seconds = int(preview.rate) * 561792 / 16777216
        n = int((now-self.last_step)/seconds)
        if n:
            self.last_step += n*seconds
            duration = self.stats["duration"]
            preview.progress = (self.stats["tic"]+n) % (duration+1)*100/duration

    def refresh(self, wait=False):
        """Return true when the panel or preview needs redrawing."""
        try:
            handles = stage.objects(self.scene)
            eye = handles["eye", "Preview"]
        except (ValueError, KeyError):
            self.signature = None
            raise
        key = [(k, tuple(ob.location), tuple((p, ob[p]) for p in ob.keys() if p != "origin"))
               for k, ob in handles.items() if k[0] != "eye"]
        if self.sources.room_lighting:
            scene = self.scene
            reach = [scene["arch_reach"], scene["shutter_reach"]]
            key.append((tuple(reach), scene["shadow_weight"]))
        changed = key != self.signature
        if changed:
            # A chart belongs to one compiled draft. Do not leave it on
            # screen while subsequent edits update only the engine image.
            chart = bpy.data.images.get(self.name + " · Room light")
            if chart and bpy.context.screen:
                for area in bpy.context.screen.areas:
                    if area.type == 'IMAGE_EDITOR' and area.spaces.active.image == chart:
                        area.spaces.active.image = bpy.data.images.get(self.image)
            self.review = None
            self.signature = key
            self.error = ""
            self.failed_pose = None
            self.draft = self.live = None
            self.pose = None
            self.deadline = time.monotonic() + (0.35 if self.good else 0)
            self.status = "Edited · stale preview"
            if self.running:
                self.running.close()
                self.running = None
            doc = stage.export(self.doc, handles)
            if self.sources.room_lighting:
                manifest = self.sources.manifest
                lighting = dict(manifest["lighting"], doorwayReach=reach, shadowWeight=scene["shadow_weight"])
                self.surfaces = stage.encode(self.sources.inputs[self.sources.surface_path],
                                             dict(manifest, lighting=lighting))
            if self.good and self.good.surfaces == self.surfaces and self.scene.stage_camera.active:
                self.live = self.good.live_curve(doc)
            if self.live is None:
                self.guides.update(doc, handles)
            self.draft = stage.encode(self.source, doc)
            if self.ready:
                self.status = "Ready"
        preview = self.scene.stage_camera
        pose = preview.request(handles["turn","Camera"]["index"]) if preview.active else camera(eye)
        if self.error:
            if self.failed_pose is None or self.failed_pose == pose or self.draft is None:
                return changed
            self.error = ""
            self.status = "Ready"
            changed = True
        self.failed_pose = None
        if not self.ready and not self.running and (wait or time.monotonic() >= self.deadline):
            self.running = Build(self.sources, self.draft, self.surfaces)
            self.status = "Compiling · stale preview"
            changed = True
        if self.running and (wait or self.running.job.poll() is not None):
            build, self.running = self.running, None
            try:
                build.finish()
            except Exception:
                build.close()
                raise
            if self.good:
                self.good.close()
            self.good = build
            if build.crossing:
                # Authors may list either branch first. Keep the selected
                # handles on the previewed walk, including after an undo.
                routes = build.world["camera_routes"]
                index = handles["turn","Camera"]["index"]
                if preview.branch >= len(routes) or index not in routes[preview.branch]["indices"]:
                    preview.branch = next(i for i,w in enumerate(routes) if index in w["indices"])
                    if preview.active:
                        pose = preview.request(handles["turn","Camera"]["index"])
            self.live = None
            self.status = "Ready"
            self.pose = None
        if self.live and not self.ready:
            self.status = "Live draft · checking" if preview.active else "Compiling · stale preview"
        if self.ready and self.good.finish_audit(wait):
            changed = True
        if self.pose != pose or not self.ready:
            self.review = None
        if not self.showing or self.pose == pose:
            return changed
        try:
            stats, pixels = self.good.render(pose,self.live)
            if pose[0]:
                other = (*pose[:4], 1-pose[4], *pose[5:])
                _, self.comparison = self.good.render(other,self.live)
            else:
                self.comparison = None
        except ValueError:
            self.failed_pose = pose
            self.playing = False
            raise
        self.stats, self.pixels, self.pose = stats, pixels, pose
        self.display_handheld = pose[4]
        raw = np.frombuffer(pixels, np.uint8).reshape(160, 240, 4)
        image = bpy.data.images[self.image]
        image.pixels.foreach_set(_LINEAR[raw[::-1]].ravel())
        image.update()
        return True

    def poll(self, wait=False):
        try:
            return self.refresh(wait)
        except Exception as exc:
            message = str(exc) or type(exc).__name__
            changed = self.error != message
            self.error = message
            self.status = "Invalid · stale preview"
            return changed

    def validate(self):
        self.poll(wait=True)
        if not self.ready:
            raise ValueError(self.error or self.status)
        return self.pixels

    def check_preview(self):
        # A queued UI click must never publish a newer, unseen draft.
        previous = self.good
        self.poll()
        if not self.ready or self.good is not previous:
            raise ValueError(self.error or "Preview the current revision before applying")

        self.good.finish_audit(True)
        if any(not r.complete for r in self.good.routes.values()):
            raise ValueError("Incomplete round trip. Review traversal before applying.")

        if self.good.issues:
            first = self.good.issues[0]
            raise ValueError(f"Traversal failed on trip {first.route+1}, tic {first.tic}. Review before applying.")

    def apply(self):
        self.check_preview()
        self.good.publish(self.sources, self.state)
        self.state = project_state(self.sources)
