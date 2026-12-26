"""Orthographic lighting rig for packed L01 scenery, in Blender background mode."""
import math
from pathlib import Path

import bpy
from mathutils import Matrix, Vector

OUT = Path('build/lamplight').resolve()
OUT.mkdir(parents=True, exist_ok=True)
source = {int(o.name[:5]): o for o in bpy.context.scene.objects
          if o.type == 'MESH' and o.name[:5].isdigit()}
truck = (9373,9374,9375,9376,9377,9378,9379,9443,9445,9446,9460,9461)
rig = bpy.data.scenes.new('Last Copy • lighting stage')
bpy.context.window.scene = rig
rig.world = bpy.data.worlds.new('Ambient bounce')
rig.world.color = (.14,.18,.22)
rig.render.engine = 'CYCLES'
rig.render.threads_mode = 'FIXED'
rig.render.threads = 6
rig.cycles.samples = 16
rig.cycles.use_denoising = False
rig.cycles.max_bounces = 2
rig.render.film_transparent = True
rig.render.resolution_percentage = 100
rig.render.image_settings.file_format = 'PNG'
rig.render.image_settings.color_mode = 'RGBA'
rig.view_settings.view_transform = 'Standard'

def add(data, xyz):
    obj = bpy.data.objects.new(data.name, data)
    rig.collection.objects.link(obj)
    obj.location = xyz
    return obj

rig.camera = add(bpy.data.cameras.new('Elevation'), (0,-5,0))
rig.camera.data.type = 'ORTHO'
rig.camera.rotation_euler.x = math.pi/2
for name, pos, color, power, size in [
    ('Fluorescent', (-.9,-1.2,1.2), (.75,1,1), 95, .65),
    ('Sign spill', (1,-.5,.1), (1,.34,.15), 30, .65),
    ('Top edge', (.3,.7,.9), (.3,.65,1), 140, .35),
]:
    lamp = add(bpy.data.lights.new(name,'AREA'),pos)
    lamp.rotation_euler = (-lamp.location).to_track_quat('-Z','Y').to_euler()
    lamp.data.color = color
    lamp.data.energy = power
    lamp.data.shape = 'DISK'
    lamp.data.size = size

def bake(name, ids, angle):
    turn = Matrix.Rotation(math.radians(angle), 4, 'Z')
    transforms = [turn @ source[n].matrix_world for n in ids]
    bounds = list(zip(*(m @ Vector(c) for m,n in zip(transforms,ids) for c in source[n].bound_box)))
    center = Vector([(min(b)+max(b))/2 for b in bounds])
    width, _, height = [max(b)-min(b) for b in bounds]
    scale = max(width,height)
    frame = Matrix.Scale(1/scale,4) @ Matrix.Translation(-center)
    batch = []
    for m, n in zip(transforms,ids):
        obj = add(source[n].data, (0,0,0))
        obj.matrix_world = frame @ m
        batch.append(obj)
    rig.camera.data.ortho_scale = 1.02
    rig.render.resolution_x = round(400*width/scale)
    rig.render.resolution_y = round(400*height/scale)
    rig.render.filepath = str(OUT / (name+'.png'))
    bpy.ops.render.render(write_still=True)
    for obj in batch:
        rig.collection.objects.unlink(obj)

for key, ids, yaw in [
    ('truck',truck,-107),('side',truck,-17),('rear',truck,73),
    ('tubes',[22441],193),('shop',[22451],-90),
    ('counter',[22665,22663,22669],-38),('stall',[7608],0),('rack',[7425],90),
    ('sign',[22437],90),('crate',[23529],0),
]:
    rig.view_settings.exposure = -2.0 if key in ('tubes', 'shop', 'crate', 'rack') else -0.7
    bake(key, ids, yaw)
