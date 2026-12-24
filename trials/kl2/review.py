"""Reopen the generated inspection file, verify its sequence, render the comparison."""
import bpy
from mathutils import Euler, Vector
from pathlib import Path

out = Path(bpy.data.filepath).parent
scene = bpy.context.scene
space = next(a.spaces.active for a in bpy.context.screen.areas if a.type == 'IMAGE_EDITOR')
image = space.image
assert image and image.source == 'SEQUENCE'
prefix = 'gba' if image.name.startswith('mGBA') else 'step'
for i in range(45):
    scene.frame_set(i+1)
    source = bpy.path.abspath(image.filepath_from_user(image_user=space.image_user))
    assert Path(source).resolve() == out/f'{prefix}{i:02}.png'
    assert Path(source).is_file()

scene.render.engine = 'BLENDER_WORKBENCH'
shading = scene.display.shading
shading.light = 'STUDIO'
shading.color_type = 'TEXTURE'
shading.show_cavity = True
shading.show_backface_culling = True
scene.display.render_aa = '8'
scene.world = bpy.data.worlds.new('Inspection background')
shading.background_type = 'WORLD'
scene.world.color = (.018,.026,.046)
scene.render.image_settings.file_format = 'PNG'
scene.render.resolution_x,scene.render.resolution_y = 1680,1120
cam = scene.camera
plan = bpy.data.objects.new('Plan review',bpy.data.cameras.new('Plan review'))
scene.collection.objects.link(plan)
plan.data.type = 'ORTHO'
plan.data.ortho_scale = 130
plan.rotation_euler = Euler((.51,0,-.10))
plan.location = Vector((68,62,-4)) + plan.rotation_euler.to_matrix() @ Vector((0,0,145))
scene.camera = plan
scene.render.filepath = str(out/'plan.png')
bpy.ops.render.render(write_still=True)

scene.camera = cam
# Keep the track visible on the plan and out of the travelling camera.
bpy.data.objects["Illustrative path"].hide_render = True
bpy.data.collections["03   Plan labels"].hide_render = True
scene.render.resolution_x,scene.render.resolution_y = 720,480
scene.display.render_aa = 'FXAA'
for i in range(45):
    scene.frame_set(i+1)
    scene.render.filepath = str(out/f'eye{i:02}.png')
    bpy.ops.render.render(write_still=True)
(out/'comparison-source.txt').write_text(prefix)
