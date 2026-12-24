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
    return (round(x*256), round(y*256), round(z*256),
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
        self.pixels = None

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
        return self.good is not None and not self.error and self.good.draft == self.draft

    def close(self):
        for build in (self.running, self.good):
            if build:
                build.close()
        self.running = self.good = None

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
        changed = key != self.signature
        if changed:
            self.signature = key
            self.error = ""
            self.draft = None
            self.deadline = time.monotonic() + (0.35 if self.good else 0)
            self.status = "Edited · stale preview"
            if self.running:
                self.running.close()
                self.running = None
            doc = stage.export(self.doc, handles)
            self.guides.update(doc, handles)
            self.draft = stage.encode(self.source, doc)
            if self.ready:
                self.status = "Ready"
        if self.error:
            return changed
        pose = camera(eye)
        if not self.ready and not self.running and (wait or time.monotonic() >= self.deadline):
            self.running = Build(self.sources, self.draft)
            self.status = "Compiling · stale preview"
            changed = True
        if self.running and (wait or self.running.job.poll() is not None):
            build, self.running = self.running, None
            try:
                build.finish()
                stats, pixels = build.render(pose)
            except Exception:
                build.close()
                raise
            if self.good:
                self.good.close()
            self.good = build
            self.status = "Ready"
        elif self.good and pose != self.pose:
            stats, pixels = self.good.render(pose)
        else:
            return changed
        self.stats, self.pixels, self.pose = stats, pixels, pose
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

    def apply(self):
        self.check_preview()
        self.good.publish(self.sources, self.state)
        self.state = project_state(self.sources)
