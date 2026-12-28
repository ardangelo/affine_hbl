"""Called by extract.py inside Blender. Keep the L01 Lynch binding conventions."""
from functools import lru_cache
import json
from pathlib import Path

import bpy
from mathutils import Vector
import numpy as np

OUTPUT = Path.cwd().parent
MODEL = OUTPUT / 'L01-Kane.blend'
PARTS, MATERIALS, TEXTURES = json.loads(Path('source.json').read_text())


@lru_cache(None)
def texture(tid, non_color):
    image = bpy.data.images.load(str(Path(f'{tid}.png').resolve()))
    source = TEXTURES[str(tid)]
    image.name = f"{tid}   {source.split('/')[-1]}"
    image['TEX'] = source
    if non_color:
        image.colorspace_settings.name = 'Non-Color'
    image.pack()
    image.filepath_raw = f'//Kane/{tid}.png'
    return image


def material(mid):
    source = MATERIALS[str(mid)]
    mat = bpy.data.materials.new(f"{mid}   {source['name'].split('/')[-1]}")
    mat.use_nodes = True
    mat['Material'] = source['name']
    tree = mat.node_tree
    shader = tree.nodes['Principled BSDF']
    shader.location = (90, 270)
    tree.nodes['Material Output'].location = (465, 270)
    shader.inputs['Roughness'].default_value = .54
    shader.inputs['Specular IOR Level'].default_value = .22

    def node(kind, x, y, label):
        n = tree.nodes.new('ShaderNode'+kind)
        n.location = x, y
        n.label = label
        return n

    maps = {}
    for key, tid in source['maps'].items():
        y = {'mapDiffuse': 440, 'mapNormal': -350, 'mapSpecularMask': 45}[key]
        tex = node('TexImage', -780, y, f'TEX {tid}   /   {key[3:]}')
        tex.image = texture(tid, key != 'mapDiffuse')
        maps[key] = tex
    if diffuse := maps.get('mapDiffuse'):
        tree.links.new(diffuse.outputs['Color'], shader.inputs['Base Color'])
        tree.nodes.active = diffuse
    if normal := maps.get('mapNormal'):
        tangent = node('NormalMap', -350, -365, 'Tangent space')
        tangent.inputs['Strength'].default_value = source['bump']*.88
        tree.links.new(normal.outputs['Color'], tangent.inputs['Color'])
        tree.links.new(tangent.outputs[0], shader.inputs['Normal'])
    if spec := maps.get('mapSpecularMask'):
        for x, key, low, high in [(-468, 'Specular IOR Level', .075, .72), (-223, 'Roughness', .72, .26)]:
            remap = node('MapRange', x, 45, key)
            remap.inputs['To Min'].default_value = low
            remap.inputs['To Max'].default_value = high
            tree.links.new(spec.outputs['Color'], remap.inputs['Value'])
            tree.links.new(remap.outputs[0], shader.inputs[key])
    if mid in (25, 28, 29):  # Eyelashes, beard and hair cards
        tree.links.new(diffuse.outputs['Alpha'], shader.inputs['Alpha'])
        mat.use_transparency_overlap = True
    if mid == 24:  # Thin cornea over the eyeball
        shader.inputs['Base Color'].default_value = (.001, .001, .001, 1)
        shader.inputs['Specular IOR Level'].default_value = 1
        shader.inputs['Alpha'].default_value = .16
        shader.inputs['Roughness'].default_value = .115
    return mat


def collection(name):
    group = bpy.data.collections.new(name)
    bpy.context.scene.collection.children.link(group)
    return group


def add(group, name, data=None, pos=(0, 0, 0), target=None):
    obj = bpy.data.objects.new(name, data)
    group.objects.link(obj)
    obj.location = pos
    if target is not None:
        obj.rotation_euler = (Vector(target)-obj.location).to_track_quat('-Z', 'Y').to_euler()
    return obj


def character(data):
    group = collection('01   •   Kane')
    root = add(group, 'Kane   /   Origin')
    root.empty_display_type = 'CIRCLE'
    root.empty_display_size = .105
    root['Level'] = 'L01'
    root['Source'] = 'Kane_L01__'
    root['GMS mesh node'] = 681
    bottom = min(data[f'p{part}'][:, 2].min() for part, _, _ in PARTS)
    top = max(data[f'p{part}'][:, 2].max() for part, _, _ in PARTS)
    root['Height (m)'] = float(top-bottom)
    root['Triangles'] = sum(len(data[f'i{part}']) for part, _, _ in PARTS)
    for part, label, mid in PARTS:
        points = data[f'p{part}']
        points[:, 2] -= bottom
        triangles = data[f'i{part}']
        uv = data[f'u{part}'][triangles.ravel()]
        name = 'Kane   /   '+label
        mesh = bpy.data.meshes.new(name)
        mesh.from_pydata(points.tolist(), [], triangles.tolist())
        mesh.update()
        if mesh.validate(verbose=True):
            raise ValueError(f'Invalid mesh {part}')
        mesh.uv_layers.new(name='UV0', do_init=False).uv.foreach_set('vector', uv.ravel())
        mesh.polygons.foreach_set('use_smooth', np.ones(len(triangles), dtype=bool))
        mesh.normals_split_custom_set_from_vertices(data[f'n{part}'].tolist())
        mesh.materials.append(material(mid))
        obj = add(group, name, mesh)
        obj.parent = root
        obj['PRM group'] = 1521
        obj['PRM mesh'] = part
        obj['MAT'] = mid
        if mid == 24:
            obj.visible_shadow = False
    root.select_set(True)
    bpy.context.view_layer.objects.active = root


def studio(scene):
    scene.name = 'Kane   /   L01'
    scene.render.engine = 'CYCLES'
    scene.cycles.samples = 24
    scene.cycles.use_denoising = True
    scene.cycles.max_bounces = 3
    scene.cycles.transparent_max_bounces = 28
    scene.cycles.sample_clamp_indirect = 4
    scene.render.resolution_x = 1320
    scene.render.resolution_y = 1650
    scene.render.resolution_percentage = 100
    scene.render.image_settings.color_mode = 'RGB'
    scene.render.filepath = '//Kane-'
    scene.view_settings.view_transform = 'AgX'
    scene.view_settings.look = 'AgX - Medium High Contrast'
    scene.unit_settings.system = 'METRIC'
    scene.world = bpy.data.worlds.new('Slate')
    scene.world.use_nodes = True
    tree = scene.world.node_tree
    # Vertical sweep in the camera background with neutral environment lighting.
    coords = tree.nodes.new('ShaderNodeTexCoord')
    coords.location = (-1050, 620)
    xyz = tree.nodes.new('ShaderNodeSeparateXYZ')
    xyz.location = (-860, 620)
    ramp = tree.nodes.new('ShaderNodeValToRGB')
    ramp.location = (-625, 640)
    ramp.color_ramp.elements[0].color = (.175, .213, .249, 1)
    ramp.color_ramp.elements[1].color = (.042, .055, .074, 1)
    path = tree.nodes.new('ShaderNodeLightPath')
    path.location = (-650, 270)
    mix = tree.nodes.new('ShaderNodeMixRGB')
    mix.location = (-190, 470)
    mix.inputs[1].default_value = (.098, .119, .148, 1)
    tree.links.new(coords.outputs['Window'], xyz.inputs[0])
    tree.links.new(xyz.outputs['Y'], ramp.inputs[0])
    tree.links.new(path.outputs[0], mix.inputs[0])
    tree.links.new(ramp.outputs[0], mix.inputs[2])
    tree.links.new(mix.outputs[0], tree.nodes['Background'].inputs['Color'])
    lights = collection('90   •   Studio')
    for name, loc, z, power, width, height, color in [
        ('Key', (-3.5, -4.1, 4.3), 1, 545, 3.5, 0, (1, .845, .735)),
        ('Fill', (3.6, -3.2, 2.65), 1.18, 300, 3.2, 0, (.72, .85, 1)),
        ('Rim', (0, 2.1, 3.7), 1.1, 390, 5.4, .8, (.78, .91, 1)),
        ('Back', (-2.7, 4.1, 2.1), 1.16, 238, 3.3, 0, (1, .87, .77)),
        ('Eyelight', (0, -3.8, 1.8), 1.52, 46, 2.5, .26, (.98, .98, 1)),
    ]:
        light = bpy.data.lights.new(name, 'AREA')
        light.energy = power
        light.color = color
        light.shape = 'RECTANGLE' if height else 'DISK'
        light.size = width
        if height:
            light.size_y = height
        add(lights, name, light, loc, (0, 0, z))


def views(scene):
    group = collection('91   •   Views')
    views = [
        ('Front', (0, -5, .92)), ('Profile', (5, 0, .92)), ('Back', (0, 5, .92)),
        ('Opposite profile', (-5, 0, .92)), ('Three-quarter', (3, -5, .92)),
        ('Portrait', (.71, -1.89, 1.78)), ('Head front', (0, -3, 1.70)), ('Head profile', (3, 0, 1.70)),
    ]
    for i, (name, loc) in enumerate(views, 1):
        cam = bpy.data.cameras.new(name)
        cam.display_size = .1
        cam.clip_start = .01
        cam.sensor_fit = 'HORIZONTAL'
        if name == 'Portrait':
            cam.lens = 132
            target = (0, -.04, 1.614)
        else:
            cam.type = 'ORTHO'
            cam.ortho_scale = .412 if name.startswith('Head') else 1.68
            target = (0, 0, loc[2])
        marker = scene.timeline_markers.new(name, frame=i)
        marker.camera = add(group, name, cam, loc, target)
    scene.frame_start = 1
    scene.frame_end = len(views)
    scene.camera = bpy.data.objects['Front']
    scene.frame_set(1)
    for area in bpy.context.screen.areas:
        if area.type == 'VIEW_3D':
            space = area.spaces.active
            space.overlay.show_overlays = False
            space.show_gizmo = False
            space.shading.type = 'MATERIAL'
            space.shading.use_scene_lights = True
            space.shading.use_scene_world = True
            space.shading.color_type = 'TEXTURE'
            view = space.region_3d
            view.view_location = (0, 0, .92)
            view.view_distance = 2.6
            view.view_rotation = scene.camera.rotation_euler.to_quaternion()
            view.view_perspective = 'CAMERA'
            view.view_camera_zoom = 5


def verify():
    bpy.ops.wm.open_mainfile(filepath=str(MODEL))
    root = bpy.data.objects['Kane   /   Origin']
    meshes = root.children
    assert len(meshes) == 9 and sum(len(o.data.polygons) for o in meshes) == root['Triangles'] == 17726
    assert all(o.data.has_custom_normals and o.data.uv_layers.active.name == 'UV0' for o in meshes)
    images = [im for im in bpy.data.images if im.source == 'FILE']
    assert len(images) == 21 and all(im.packed_file and min(im.size) > 0 for im in images)
    scene = bpy.context.scene
    assert len(scene.timeline_markers) == 8
    for marker in scene.timeline_markers:
        scene.frame_set(marker.frame)
        assert scene.camera == marker.camera
    print('Verified Kane, 9 meshes, 17,726 triangles, 21 packed maps, 8 views', flush=True)
    scene.cycles.samples = 12
    scene.render.resolution_percentage = 65
    for frame in (1, 6):
        scene.frame_set(frame)
        scene.render.filepath = str(OUTPUT / f'Kane-{scene.camera.name.lower()}.png')
        bpy.ops.render.render(write_still=True)


bpy.ops.wm.read_factory_settings(use_empty=True)
with np.load('mesh.npz') as geometry:
    character(geometry)
studio(bpy.context.scene)
views(bpy.context.scene)
bpy.data.texts.new('Kane   /   Read me').write(
    'L01_Main.zip   /   PC   /   GMS 681   /   PRM 1521\n\n'
    'Frames 1–5 select full-length views. Frames 6–8 show the portrait and head.\n'
    'Append collection 01 for the character alone. Move Origin to reposition the figure.\n'
    'The static A-pose faces −Y and stands on Z = 0. One unit equals one metre.\n'
    'The original UVs, normals and neutral texture maps are packed. Studio lighting and\n'
    'materials approximate the game shaders. The separate Photocraft bake supplies poses.\n')
bpy.context.preferences.filepaths.save_version = 0
bpy.context.preferences.filepaths.file_preview_type = 'NONE'
bpy.ops.wm.save_as_mainfile(filepath=str(MODEL), compress=True)
verify()
