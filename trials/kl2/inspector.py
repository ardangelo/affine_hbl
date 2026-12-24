"""Launch with make -C trials/kl2 inspect. The installed reference stays local."""
from math import radians, pi
from pathlib import Path
import sys
import bpy
from mathutils import Euler, Vector

HERE = Path(__file__).resolve().parent
ROOT = HERE.parents[1]
sys.path.insert(0, str(ROOT))
from trials.kl2 import reference
from trials.kl2.variant import out as OUT, mode, layout
from tools.stage_designer import geometry, stage
from tools.stage_designer.sources import Sources

planes, boxes = reference.read()
scene = bpy.data.scenes.new("SubMarket  /  Last Copy")
bpy.context.window.scene = scene
scene.render.resolution_x, scene.render.resolution_y = 240, 160
scene.render.resolution_percentage = 100
scene.frame_start, scene.frame_end = 1, 45
scene.render.fps = 30
scene.render.fps_base = 30 / (16777216/561792)
scene.unit_settings.system = 'METRIC'
scene.tool_settings.use_keyframe_insert_auto = False
scene['Source'] = 'Local L01 portal planes + approximate physics bounds. No render meshes.'
scene['Scale'] = 'Blender XYZ = source XZY. Portal coordinates divided by 100.'
scene['Trial'] = 'GBA profile shown unfolded at X=112. Different scale from L01.'
scene['Guide'] = 'P12 to P8 camera is an illustrative right turn. It is not a recorded game path.'


def collection(name, parent=None):
    c = bpy.data.collections.new(name)
    (parent or scene.collection).children.link(c)
    return c


def link(c, name, data):
    obj = bpy.data.objects.new(name, data)
    c.objects.link(obj)
    return obj


def material(name, rgb):
    mat = bpy.data.materials.new(name)
    mat.diffuse_color = (*rgb, 1)
    return mat


def mesh(c, name, verts, faces, mat):
    data = bpy.data.meshes.new(name)
    data.from_pydata(verts, [], faces)
    data.materials.append(mat)
    data.update()
    return link(c, name, data)


def line(c, name, points, color, radius):
    data = bpy.data.curves.new(name, 'CURVE')
    data.dimensions = '3D'
    data.bevel_depth = radius
    data.bevel_resolution = 1
    data.materials.append(color)
    path = data.splines.new('POLY')
    path.points.add(len(points)-1)
    for p,v in zip(path.points, points):
        p.co = (*v,1)
    return link(c,name,data)


def label(c, text, loc, color, size):
    data = bpy.data.curves.new(text,'FONT')
    data.body, data.size, data.align_x = text,size,'CENTER'
    data.materials.append(color)
    o = link(c,text,data)
    o.location = loc
    o.show_in_front = True
    o.hide_select = True
    return o


def camera(c, name, pos, direction):
    cam = link(c,name,bpy.data.cameras.new(name))
    cam.data.sensor_fit = 'VERTICAL'
    cam.data.angle_y = radians(68)
    cam.data.display_size = .52
    cam.data.clip_start = .05
    cam.location = pos
    cam.rotation_euler = Vector(direction).to_track_quat('-Z','Y').to_euler()
    return cam


survey = collection('01   L01  •  physics estimates')
markers = collection('02   Portal measurements')
labels = collection('03   Plan labels')
views = collection('04   Reference cameras')
trial = collection('05   GBA  •  original profile')
colors = {'Flat surfaces':(.13,.21,.31),'Partitions':(.47,.67,.88),
          'Fixtures':(.16,.38,.53),'Upper bounds':(.45,.34,.56),'Unclassified':(.42,.35,.27)}
# Keep each measured box selectable, sharing the same five unit cube meshes.
cube = [(x,y,z) for z in (-.5,.5) for y in (-.5,.5) for x in (-.5,.5)]
faces = [(0,2,3,1),(4,5,7,6),(0,1,5,4),(2,6,7,3),(0,4,6,2),(1,3,7,5)]
for name,color in colors.items():
    c = collection(name,survey)
    data = bpy.data.meshes.new(name)
    data.from_pydata(cube,[],faces)
    data.materials.append(material(name,color))
    data.update()
    for i,(group,base,dims) in enumerate(boxes):
        if group != name:
            continue
        o = link(c, f'{name}  {i:04}', data)
        o.location = Vector(base) + Vector(dims)*.5
        o.scale = dims
        o['Estimated bounds'] = True
    c.hide_viewport = c.hide_render = name in ('Upper bounds','Unclassified')

pink = material('Portal span',(.98,.08,.34))
mint = material('Stored normal',(.04,.94,.78))
white = material('Zone name',(.95,.95,.92))
amber = material('Camera path',(1,.55,.08))
for k,p in enumerate(planes):
    tag = f'P{p.index}  {reference.NAMES[k]} to {reference.NAMES[k+1]}'
    c = collection(tag,markers)
    ring = line(c,tag,[*p.corners,p.corners[0]],pink,.085)
    ring['Index'] = p.index
    ring['Center XYZ'] = p.center
    ring['Normal XYZ'] = p.normal
    ring['Width'],ring['Height'] = p.width,p.height
    mid = Vector(p.center)
    n = Vector(p.normal)
    side = Vector((-n.y,n.x,0))
    tip = mid + n*2.25
    line(c,tag+' normal',[mid,tip],mint,.07)
    mesh(c,tag+' head',[tip,tip-n*.68+side*.36,tip-n*.68-side*.36],[(0,1,2)],mint)
    label(labels,f'P{p.index}',mid+side*(p.width*.5+1.5)+Vector((0,0,3)),pink,1.45)
    eye = mid-Vector(p.travel)*1.5
    eye.z = mid.z-p.height/2+1.65
    camera(views,tag+' eye',eye,p.travel)
for text,x,y in [('00   /   Entry',25,57),('01   /   Stands',40,54),('Middle',57,50),
                 ('02   /   Counters',73,48),('03   /   Passage',83,77)]:
    label(labels,text,(x,y,1),white,1.7)

# Use the same textured editing guides as Stage Designer, without an active
# editor session or any dependency on the research data in the trial build.
src = Sources(ROOT,HERE/'shop.json')
if mode not in ('dual','single'):
    layout(src.doc)
guides = geometry.Guides(src)
handles = {}
offset = Vector((112,43,-5))
for group,role in [('sectors','sector'),('things','things')]:
    for row in stage.layer(src.doc,group):
        name = stage.identity(row)
        o = link(trial,'GBA   '+name,bpy.data.meshes.new(name))
        handles[role,name] = o
        o.location = offset
        if role=='things':
            o['type'] = stage.props(row)['type']
            o['angle_deg'] = stage.props(row)['angle_deg']
            o.location += Vector((stage.props(row)['x'],row['x'],-row['y']))
guides.update(src.doc,handles)
for path in {*src.sheets.values(),src.sprite}:
    for im in bpy.data.images:
        if im.filepath and Path(im.filepath)==path:
            im.pack()
label(labels,'GBA   /   Unfolded profile',(112,82,1),white,1.35)
track = [tuple(int(v)/256 for v in row.split()) for row in (OUT/'track.txt').read_text().splitlines()]
assert len(track) == 45
for z,name in [(track[12][2],'Incoming'),(track[28][2],'Outgoing')]:
    camera(trial,'GBA   '+name,offset+Vector((0,z,0)),(0,1,0))

# A suggested reference pivot by the first elbow. Travel through P12 turns
# from +X to -Z in game space. The original GBA scene has its own geometry.
pivot = Vector((planes[1].center[0],planes[0].center[1],-6.35))
path = [pivot+Vector((forward,-right,0)) for right,forward,_ in track]
line(views,'Illustrative path',path,amber,.045)
cam = camera(views,'Compare   /   entry turn',pivot,(1,0,0))
scene.camera = cam
cam.show_in_front = True
for i in range(45):
    t = min(1,max(0,(i-12)/16))
    yaw = pi*.5*t*t*(3-2*t)
    cam.location = path[i]
    cam.rotation_euler = (pi/2,0,-pi/2-yaw)
    cam.keyframe_insert(data_path='location',frame=i+1)
    cam.keyframe_insert(data_path='rotation_euler',frame=i+1)
for f,name in [(1,'Approach'),(13,'0°'),(21,'45°'),(29,'90°'),(45,'Exit')]:
    scene.timeline_markers.new(name,frame=f)

# Use the native sequence on installations without a matching mGBA replay.
verified = OUT/'verified.txt'
use_gba = (verified.is_file() and verified.read_text() == (OUT/'study.txt').read_text()
           and all((OUT/f'gba{i:02}.png').exists() for i in range(45)))
prefix = 'gba' if use_gba else 'step'
images = bpy.data.images.load(str(OUT/f'{prefix}00.png'))
images.source = 'SEQUENCE'
images.name = ('mGBA' if prefix=='gba' else 'Native')+'   /   240 × 160'
images.use_fake_user = True
for area in bpy.context.screen.areas:
    if area.type == 'PROPERTIES':
        area.type = 'IMAGE_EDITOR'
        sp = area.spaces.active
        sp.image = images
        sp.image_user.frame_start = 1
        sp.image_user.frame_duration = 45
        sp.image_user.frame_offset = -1
        sp.image_user.use_auto_refresh = True
        sp.show_region_ui = False
    elif area.type == 'VIEW_3D':
        sp = area.spaces.active
        sp.shading.type = 'SOLID'
        sp.shading.color_type = 'TEXTURE'
        sp.shading.light = 'STUDIO'
        sp.shading.show_cavity = True
        sp.shading.show_backface_culling = True
        sp.overlay.show_floor = False
        sp.overlay.show_axis_x = sp.overlay.show_axis_y = False
        sp.overlay.show_cursor = False
        sp.clip_end = 1000
        sp.region_3d.view_perspective = 'ORTHO'
        sp.region_3d.view_rotation = Euler((.48,0,-.12)).to_quaternion()
        sp.region_3d.view_location = (67,60,-5)
        sp.region_3d.view_distance = 95
        sp.show_region_ui = not bpy.app.background

scene.frame_set(1)
bpy.context.view_layer.update()

class MARKET_OT_view(bpy.types.Operator):
    bl_idname = 'market.view'
    bl_label = 'Inspect scene'
    target: bpy.props.StringProperty()

    def execute(self, context):
        rv = context.space_data.region_3d
        if self.target in {'Plan','Profile','Entry'}:
            center, distance = {'Plan':((57,62,-6),86),'Profile':((112,61,-4),50),
                                'Entry':((31,60,-6),26)}[self.target]
            rv.view_perspective = 'ORTHO'
            rv.view_location = center
            rv.view_distance = distance
            rv.view_rotation = Euler((.48,0,-.18) if self.target=='Profile' else (0,0,0)).to_quaternion()
            labels.hide_viewport = False
        else:
            context.scene.camera = context.scene.objects[self.target]
            rv.view_perspective = 'CAMERA'
            rv.view_camera_zoom = 5
            labels.hide_viewport = True
        return {'FINISHED'}


class MARKET_PT_inspect(bpy.types.Panel):
    bl_label = 'SubMarket   /   L01'
    bl_idname = 'MARKET_PT_inspect'
    bl_space_type = 'VIEW_3D'
    bl_region_type = 'UI'
    bl_category = 'Market'

    @classmethod
    def poll(cls, context):
        return context.scene == scene

    def draw(self, context):
        ui = self.layout
        def button(row, text, target):
            row.operator('market.view',text=text).target = target
        row = ui.row(align=True)
        for mode in ['Plan','Entry','Profile']:
            button(row,mode,mode)
        ui.label(text='Reference portals  /  eye height 1.65')
        for k,p in enumerate(planes):
            tag = f'P{p.index}  {reference.NAMES[k]} to {reference.NAMES[k+1]}'
            button(ui,tag,tag+' eye')
        ui.label(text='Approximate physics bounds')
        col = ui.column(align=True)
        for c in [*survey.children,labels,markers]:
            col.prop(c,'hide_viewport',text=c.name,invert_checkbox=True)
        ui.separator()
        ui.label(text='Comparison   /   45 frames')
        button(ui,'Turn at entry','Compare   /   entry turn')
        row = ui.row(align=True)
        for title in ('Incoming','Outgoing'):
            button(row,'GBA '+title,'GBA   '+title)
        ui.prop(scene,'frame_current',text='Frame',slider=True)
        ui.label(text='0° at 13    •    45° at 21    •    90° at 29')
        obj = context.active_object
        if obj and obj.get('Estimated bounds'):
            ui.label(text='Selected box · XYZ')
            ui.label(text=' × '.join(f'{v:.2f}' for v in obj.dimensions))


def sidebar():
    for area in bpy.context.screen.areas:
        if area.type == 'VIEW_3D':
            r = next(r for r in area.regions if r.type == 'UI')
            if r.width > 1:
                r.active_panel_category = 'Market'


bpy.utils.register_class(MARKET_OT_view)
bpy.utils.register_class(MARKET_PT_inspect)
if bpy.app.background:
    area = next(a for a in bpy.context.screen.areas if a.type == 'VIEW_3D')
    with bpy.context.temp_override(area=area):
        for p in planes:
            name = next(o.name for o in views.objects if o.name.startswith(f'P{p.index}  '))
            bpy.ops.market.view(target=name)
            assert scene.camera.name == name
        bpy.ops.market.view(target=cam.name)
        bpy.ops.market.view(target='Plan')
    area.spaces.active.region_3d.view_location = (67,60,-5)
    area.spaces.active.region_3d.view_rotation = Euler((.48,0,-.12)).to_quaternion()
    area.spaces.active.region_3d.view_distance = 95
    assert len(markers.children)==6 and len(trial.objects)==7
    assert len(survey.all_objects)==len(boxes)
    for f,deg in [(1,0),(13,0),(21,45),(29,90),(45,90)]:
        scene.frame_set(f)
        look = cam.matrix_world.to_quaternion() @ Vector((0,0,-1))
        expected = Euler((0,0,-radians(deg))).to_quaternion() @ Vector((1,0,0))
        assert (look-expected).length < .001
        assert (cam.location-path[f-1]).length < .001
    scene.frame_set(1)
    images.filepath = "//" + Path(images.filepath).name
    bpy.ops.wm.save_as_mainfile(filepath=str(OUT/'SubMarket.blend'),relative_remap=False)
    print(f'Checked {len(boxes)} reference bounds, {len(planes)} portals, {images.name}')
else:
    bpy.context.preferences.view.show_splash = False
    bpy.app.timers.register(sidebar,first_interval=.7)
