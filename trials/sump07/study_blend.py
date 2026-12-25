"""Build an editable Sump07 camera comparison from post-clearance native samples."""
import csv
from math import pi, tan, tau
from pathlib import Path
import sys

import bpy
from mathutils import Vector

here = Path(__file__).resolve().parent
root = here.parents[1]
out = root/"build/sump07/study"
sys.path[:0] = [str(here),str(root)]
from camera_guides import guides, link

def trace(name):
    with (out/f"{name}.csv").open() as f:
        return [{k:int(v) for k,v in r.items()} for r in csv.DictReader(f)]

def xyz(row, prefix=""):
    return Vector(tuple(row[prefix+k]/256 for k in "xzy"))

steady, handheld = trace("steady"), trace("handheld")
scene = bpy.context.scene
scene.name = "Sump 07   /   Camera study"
bpy.ops.object.select_all(action='SELECT')
bpy.ops.object.delete()
scene.frame_start, scene.frame_end = 1, len(steady)
scene.render.resolution_x, scene.render.resolution_y = 240, 160
scene.render.resolution_percentage = 100
scene.render.fps = 30
scene.render.fps_base = 30*561792/16777216
scene.sync_mode = 'NONE'
scene["Review"] = "Layout shows native pixels. Use Modeling to inspect the camera guides."
scene["Operator"] = "Handheld delta location and delta rotation track the resolved change from Steady."

stage_meshes,handles = guides()
scene.collection.children.link(stage_meshes)
runner = handles["things","Runner"]
fixed, eye = [link(scene.collection,name,bpy.data.cameras.new(name)) for name in ("Steady","Handheld")]
scene.camera = eye
for cam in (fixed,eye):
    cam.data.sensor_fit = 'VERTICAL'
    cam.data.sensor_height = 24
    cam.data.display_size = .35
    cam.data.clip_start = .03
    cam.show_in_front = True
for a,b in zip(steady,handheld):
    tic = a["tic"]
    runner.location = xyz(a,"p")
    runner.keyframe_insert(data_path="location",frame=tic)
    for cam in (fixed,eye):
        cam.location = xyz(a)
        cam.rotation_euler = (pi/2+tau*a["pitch"]/65536,0,0)
        cam.data.lens = 12/tan(pi*(b if cam==eye else a)["fov"]/65536)
        cam.keyframe_insert(data_path="location",frame=tic,group="Follow")
        cam.keyframe_insert(data_path="rotation_euler",index=0,frame=tic,group="Follow")
        cam.data.keyframe_insert(data_path="lens",frame=tic)
    eye.delta_location = xyz(b)-xyz(a)
    eye.delta_rotation_euler.x = tau*(b["pitch"]-a["pitch"])/65536
    for axis in (0,1,2):
        eye.keyframe_insert(data_path="delta_location",index=axis,frame=tic,group="Operator")
    eye.keyframe_insert(data_path="delta_rotation_euler",index=0,frame=tic,group="Operator")

for tic,name in [(1,"Strafe"),(57,"Aim"),(65,"Fire"),(80,"Reload"),(117,"Vault"),
                 (136,"Land"),(141,"Sprint"),(161,"Gate"),(188,"Aim"),(207,"Strafe"),(299,"Clear")]:
    scene.timeline_markers.new(name,frame=tic)
for b in handheld:
    scene.frame_set(b["tic"])
    assert (eye.matrix_world.translation-xyz(b)).length < .00001
    assert abs(eye.matrix_world.to_euler().x-pi/2-tau*b["pitch"]/65536) < .00001
    assert abs(eye.data.angle_y-tau*b["fov"]/65536) < .00001
    assert (out/"frames"/f'pair{b["tic"]:03d}.png').is_file()
scene.frame_set(160)
eye.select_set(True)
bpy.context.view_layer.objects.active = eye
for screen in bpy.data.screens:
    for area in screen.areas:
        if area.type == 'VIEW_3D':
            space = area.spaces.active
            space.shading.color_type = 'TEXTURE'
            space.shading.show_backface_culling = True
            space.region_3d.view_perspective = 'CAMERA'
            space.overlay.show_overlays = False

area = next(a for a in bpy.context.screen.areas if a.type=='VIEW_3D')
area.type = 'IMAGE_EDITOR'
space = area.spaces.active
image = bpy.data.images.load(str(out/"frames/pair001.png"))
image.source = 'SEQUENCE'
space.image = image
space.image_user.frame_start = 1
space.image_user.frame_duration = len(steady)
space.image_user.frame_offset = 0
space.image_user.use_auto_refresh = True
image.filepath = "//frames/pair001.png"
bpy.context.preferences.filepaths.save_version = 0
bpy.ops.wm.save_as_mainfile(filepath=str(out/"Handheld.blend"),relative_remap=False)
