"""Build the editable comparison and a separate library of sparse PC camera takes."""
import csv
from math import asin, ceil, degrees, pi, tan, tau
from pathlib import Path
import sys

import bpy
from mathutils import Matrix, Quaternion, Vector

here = Path(__file__).resolve().parent
root = here.parents[1]
sys.path[:0] = [str(here),str(root)]
from camera_tracks import FPS, OUT, UNITS, matrix, read, unit
from camera_guides import guides, link

ORIGIN = Vector((608,128,384))/256
BASE = pi/2-2731*tau/65536
GOLD, ICE = (1,.45,.12), (.12,.9,.84)
CORAL = (1,.28,.18)
review = "--pitch" in sys.argv
pitch_dir = OUT.parent/"pitch"
optics = "--optics" in sys.argv
optics_dir = OUT.parent/"optics"
translate = "--translation" in sys.argv
translation_dir = OUT.parent/"translation"


def configure(scene,stage_meshes,rate):
    scene.collection.children.link(stage_meshes)
    scene.render.resolution_x,scene.render.resolution_y = 240,160
    scene.render.resolution_percentage = 100
    scene.render.fps = round(rate)
    scene.render.fps_base = round(rate)/rate
    scene.sync_mode = 'NONE'


def camera(scene,name):
    obj = link(scene.collection,name,bpy.data.cameras.new(name))
    obj.data.sensor_fit = 'VERTICAL'
    obj.data.sensor_height = 24
    obj.data.lens = 12/tan(pi*10923/65536)
    obj.data.display_size = .25
    obj.data.clip_start = .03
    return obj


def curve(obj,path,index,group,times,values,color=None):
    anim = obj.animation_data_create()
    if not anim.action:
        anim.action = bpy.data.actions.new(obj.name)
    fc = anim.action.fcurve_ensure_for_datablock(obj,data_path=path,index=index,group_name=group)
    if color:
        fc.color_mode = 'CUSTOM'
        fc.color = color
    points = fc.keyframe_points
    points.add(len(times))
    points.foreach_set("co",[v for pair in zip(times,values,strict=True) for v in pair])
    for key in points:
        key.interpolation = 'LINEAR'
    fc.update()
    return fc


def transforms(obj,path,times,values):
    return [curve(obj,path,i,"Position" if path=="location" else "Orientation",times,column)
            for i,column in enumerate(zip(*values))]


def swap(v):
    return Vector((v[0],v[2],v[1]))


def orientation(q):
    z,y,x = matrix(unit(q))
    return Matrix((-swap(z),swap(y),-swap(x))).transposed().to_quaternion()


def library(scene):
    tracks = read()
    first = ["Sprint","Walk","Run","Default","OnAiming","OnReload","OnHitFromLeft"]
    start = 1
    for name in first+[n for n in tracks if n not in first]:
        clip = tracks[name]
        cam = camera(scene,name)
        scene.timeline_markers.new(name,frame=start).camera = cam
        cam["Source rate"] = clip.rate
        cam["First frame"] = start
        cam["KEYS offset"] = hex(clip.header)
        cam["PC origin"] = clip.position.values[0]
        cam.rotation_mode = 'QUATERNION'
        step = 60/clip.rate
        rotations = []
        for key in clip.rotation.values:
            q = orientation(key)
            if rotations and q.dot(rotations[-1])<0:
                q.negate()
            rotations.append(q)
        rot = transforms(cam,"rotation_quaternion",[start+t*step for t in clip.rotation.times],rotations)
        origin = swap(clip.position.values[0])
        pos = transforms(cam,"location",[start+t*step for t in clip.position.times],
                         [ORIGIN+(swap(v)-origin)/UNITS for v in clip.position.values])
        times = [start+i*step for i in range(clip.frames)]
        samples = [clip.sample(i) for i in range(clip.frames)]
        for k,label in enumerate(("Pitch","Yaw","Roll")):
            prop = label+" (deg)"
            cam[prop] = 0.
            curve(cam,f'["{prop}"]',0,"Source angles",times,[v[3+k] for v in samples],GOLD if k==0 else None)
        # Verify the transforms themselves, independently of the angle display.
        for t,s in zip(times,samples):
            q = Quaternion(tuple(fc.evaluate(t) for fc in rot)).normalized()
            pitch = degrees(asin((q @ Vector((0,0,-1))).z))
            p = Vector(tuple(fc.evaluate(t) for fc in pos))
            assert abs(pitch-s[3])<.005 and (p-ORIGIN-swap(s)/UNITS).length<.0001, (name,t,pitch,s)
        start = ceil(times[-1])+1
    scene.frame_end = start-1
    scene.camera = scene.objects["Sprint"]
    scene.frame_set(1)
    layer = scene.view_layers[0]
    layer.update()
    scene.camera.select_set(True,view_layer=layer)
    layer.objects.active = scene.camera
    scene["Notes"] = "Markers switch takes. Source angles are measurements. Edit location and quaternion keys."
    scene["PC units per stage unit"] = UNITS


def fit_projection(anchors):
    """Fit screen velocity per radian in the nominal camera frame."""
    import numpy as np
    # The lens column is d(log focal length) / d(vertical FOV).
    from math import sin, cos, sqrt
    lens = -1/sin(10923*tau/65536)
    allowed,rotation = [],[]
    for u,v,d,w in anchors:
        allowed.extend(sqrt(w)*np.array([
            [-1/d,0,u/d,-u*v,u*lens],
            [0,-1/d,v/d,-1-v*v,v*lens]]))
        rotation.extend(sqrt(w)*np.array([[-1-u*u,v],[-u*v,-u]]))
    fit = np.linalg.lstsq(allowed,rotation,rcond=None)[0]
    # Convert local up/forward into map Y/Z before integer quantization.
    c,s = cos(BASE-pi/2),sin(BASE-pi/2)
    fit[1:3] = np.array([[c,s],[-s,c]]) @ fit[1:3]
    coefficients = fit.T*[tau,tau,tau,256,256]
    return tuple(int(x) for x in np.rint(coefficients).flat)


def optical_bench(scene):
    from bpy_extras.object_utils import world_to_camera_view
    from statistics import mean
    from math import radians, sqrt

    def gaits(folder):
        with (folder/"comparison.csv").open() as f:
            return [r for r in csv.DictReader(f) if r["take"] in ("Walk","Sprint")]

    old,new = gaits(optics_dir/"before"),gaits(OUT)
    scene.frame_end = len(new)
    times = range(1,len(new)+1)
    bank = mean(float(r["roll_deg"]) for r in new if r["take"]=="Sprint")
    labels = ("Reference","Previous","Lateral","Fixed lens","Combined")
    cameras = [camera(scene,label+"   /   Optics") for label in labels]
    control = link(scene.collection,"Angular targets and approximations")
    target,virtual = [],[]
    loc,rot,forward = [],[],[]
    for i,a,b in zip(times,old,new,strict=True):
        assert all(a[k]==b[k] for k in ("take","tic","yaw_deg","roll_deg"))
        if not int(b["tic"]):
            scene.timeline_markers.new(b["take"],frame=i)
        yaw,roll = float(b["yaw_deg"]),float(b["roll_deg"])
        if b["take"]=="Sprint":
            yaw,roll = yaw/4,(roll-bank)/6
        target.append((yaw,roll))
        virtual.append(tuple(int(b["virtual_"+k])*360/65536 for k in ("yaw","roll")))
        base = Quaternion((1,0,0),BASE+int(a["sump_pitch"])*tau/65536)
        # Positive pan aims right. Positive roll raises camera right.
        ref = base @ Quaternion((0,1,0),-radians(yaw)) @ Quaternion((0,0,1),radians(roll))
        old_pos,new_pos = [ORIGIN+Vector(tuple(int(r["sump_"+k]) for k in "xzy"))/256 for r in (a,b)]
        side = old_pos.copy()
        side.x += int(52*int(b["virtual_yaw"])/256)/256
        tuned = Quaternion((1,0,0),BASE+int(b["sump_pitch"])*tau/65536)
        loc.append((old_pos,old_pos,side,new_pos,new_pos))
        rot.append((ref,base,base,tuned,tuned))
        forward.append(base)
    for j,cam in enumerate(cameras):
        transforms(cam,"location",times,[v[j] for v in loc])
        cam.rotation_mode = 'QUATERNION'
        transforms(cam,"rotation_quaternion",times,[v[j] for v in rot])
    curve(cameras[-1].data,"lens",0,"Lens",times,
          [12/tan(pi*(10923+int(r["sump_fov"]))/65536) for r in new])
    scene.camera = cameras[-1]
    for j,name in enumerate(("Yaw","Roll")):
        for values,label,color in ((target,"Reference",GOLD),(virtual,"Virtual",ICE)):
            prop = label+" "+name+" (deg)"
            control[prop] = 0.
            curve(control,f'["{prop}"]',0,name,times,[v[j] for v in values],color)

    # Camera-local points are reset every tic to isolate the added motion.
    anchors = ((-.38,-.26,6,5),(-.38,.03,6,2),(0,.12,14,4),(.3,-.38,7,1),
               (-.65,.36,17,1),(.65,.36,17,1),(0,-.45,5,1))
    assert fit_projection(anchors)==(52,15,-18,-29,-32,4,-23,0,68,-11)
    errors = {}
    with (optics_dir/"projection.csv").open("w") as f:
        writer = csv.writer(f)
        writer.writerow(["frame","take","anchor","weight","yaw_deg","roll_deg"]+
                        [label+"_"+axis for label in labels for axis in ("u_px","v_px")])
        for i,row in zip(times,new):
            scene.frame_set(i)
            for j,cam in enumerate(cameras):
                assert (cam.matrix_world.translation-loc[i-1][j]).length<.00001
                assert abs(cam.matrix_world.to_quaternion().dot(rot[i-1][j]))>.999999
            assert abs(scene.camera.data.angle_y-(10923+int(row["sump_fov"]))*tau/65536)<.00001
            for k,(u,v,d,w) in enumerate(anchors):
                point = loc[i-1][0]+forward[i-1] @ Vector((u*d,v*d,-d))
                positions = [world_to_camera_view(scene,cam,point) for cam in cameras]
                px = [Vector((p.x*240,p.y*160)) for p in positions]
                writer.writerow([i,row["take"],k,w,*target[i-1],*(c for pair in px for c in pair)])
                for group in ("All","Runner" if k<2 else "Lane" if k==2 else "Edges"):
                    bucket = errors.setdefault((row["take"],group),[])
                    bucket.append((w,[(q-px[0]).length_squared for q in px[1:]]))
    with (optics_dir/"errors.csv").open("w") as f:
        writer = csv.writer(f)
        writer.writerow(["take","group",*labels[1:]])
        for key,rows in errors.items():
            rms = [sqrt(sum(w*r[j] for w,r in rows)/sum(w for w,_ in rows)) for j in range(4)]
            writer.writerow([*key,*rms])
            if key[1]=="All":
                assert rms[1]<rms[0]
                if key[0]=="Walk":
                    assert abs(rms[-1]-rms[1])<.00001
                else:
                    assert rms[-1]<rms[1]
    scene.frame_set(scene.timeline_markers["Sprint"].frame+84)
    control.select_set(True)
    bpy.context.view_layer.objects.active = control
    scene["Notes"] = "Gold target and cyan virtual curves in degrees. Switch cameras in Modeling. See projection.csv for screen coordinates."


def translation(scene):
    # The reference, previous operator and tuned operator share a fixed
    # stage and pitch. Keep the three displacement graphs separate.
    def gaits(folder):
        with (folder/"comparison.csv").open() as f:
            return [r for r in csv.DictReader(f) if r["take"] in ("Walk","Sprint")]

    old,new = gaits(translation_dir/"before"),gaits(translation_dir)
    assert len(old)==len(new)
    scene.frame_end = len(new)
    times = range(1,len(new)+1)
    controls = [link(scene.collection,name) for name in ("X   Lateral","Y   Vertical","Z   Forward")]
    for i,row in zip(times,new):
        if not int(row["tic"]):
            scene.timeline_markers.new(row["take"],frame=i)
    cameras = []
    for name,color,rows,prefix in (("KL2",GOLD,new,""),("Previous",CORAL,old,"sump_"),("Tuned",ICE,new,"sump_")):
        cam = camera(scene,name+"   /   Translation")
        cameras.append((cam,rows,prefix))
        curve(cam,"rotation_euler",0,"Matched pitch",times,
              [BASE+int(r["sump_pitch"])*tau/65536 for r in new])
        for index,(axis,control) in enumerate(zip("xyz",controls)):
            key = name+" "+axis.upper()
            control[key] = 0.
            path = f'["{key}"]'
            curve(control,path,0,"Steps per 256",times,[int(r.get(prefix+axis,0)) for r in rows],color)
            component = (0,2,1)[index]
            driver = cam.driver_add("location",component).driver
            var = driver.variables.new()
            var.name = "steps"
            var.type = 'SINGLE_PROP'
            var.targets[0].id = control
            var.targets[0].data_path = path
            driver.expression = f"{ORIGIN[component]} + steps / 256"
            control.update_tag(refresh={"OBJECT","TIME"})
            control.animation_data.action.update_tag()
    scene.camera = cam
    for i in times:
        scene.frame_set(i)
        for obj,rows,prefix in cameras:
            expect = ORIGIN+Vector(tuple(int(rows[i-1].get(prefix+k,0)) for k in "xzy"))/256
            assert (obj.matrix_world.translation-expect).length<.00001
    scene.frame_set(scene.timeline_markers["Sprint"].frame+60)
    controls[0].select_set(True)
    bpy.context.view_layer.objects.active = controls[0]
    scene["Notes"] = "Select X, Y or Z. Gold = recovered translation, coral = previous, cyan = tuned. All use Sump pitch."


def recorded(scene,rows,times):
    scene.collection.children.link(stage_meshes)
    versions = (("before","Previous"),("xy","Fixed distance"),("full","Full forward"),("half","Half forward"))
    if optics:
        versions = (("before","Previous"),("fixed","Clearance"),("pan","Lateral"),("tuned","Combined"))
    for version,name in versions:
        prefix = version+"_" if optics else ""
        cam = camera(scene,name+"   /   mGBA")
        transforms(cam,"location",times,
                   [Vector(tuple(int(r[version+"_"+k]) for k in "xzy"))/256 for r in rows])
        curve(cam,"rotation_euler",0,"Pitch",times,[pi/2+int(r[prefix+"pitch"])*tau/65536 for r in rows])
        curve(cam.data,"lens",0,"Lens",times,[12/tan(pi*int(r[prefix+"fov"])/65536) for r in rows])
    scene.camera = cam
    scene["Notes"] = "Recorded transforms include the base follow camera. Sequencer shows the original four mGBA captures."
    return cam


def emulator(directory,movie):
    scene = bpy.data.scenes.new("02 mGBA")
    scene.render.fps = 30
    scene.render.fps_base = 30/FPS
    scene.render.resolution_x,scene.render.resolution_y = 1536,896
    scene.render.resolution_percentage = 100
    with (directory/"mGBA.csv").open() as f:
        rows = list(csv.DictReader(f))
    scene.frame_end = len(rows)
    strip = scene.sequence_editor_create().strips.new_movie("Paired captures",str(directory/movie),1,1)
    assert strip.duration==len(rows)
    strip.filepath = "//"+movie
    times = range(1,len(rows)+1)
    for i,r in zip(times,rows):
        if i==1 or r["take"]!=rows[i-2]["take"]:
            scene.timeline_markers.new(r["take"],frame=i)
    if translate or optics:
        control = recorded(scene,rows,times)
    else:
        control = link(scene.collection,"Measured pitch")
        for field,color in (("previous",CORAL),("tuned",ICE)):
            key = field.title()+" (deg)"
            control[key] = 0.
            curve(control,f'["{key}"]',0,"Camera elevation",times,[float(r[field+"_deg"]) for r in rows],color)
    layer = scene.view_layers[0]
    layer.update()
    control.select_set(True,view_layer=layer)
    layer.objects.active = control
    scene.frame_set(scene.timeline_markers["Lateral walk"].frame+(221 if optics else 120))


def comparison(scene):
    control = link(scene.collection,"Pitch comparison")
    control.empty_display_size = .1
    def samples(directory):
        with (directory/"comparison.csv").open() as f:
            for row in csv.DictReader(f):
                if review:
                    if row["take"] in ("Walk","Sprint"):
                        yield row
                elif row["take"]!="Default" or int(row["tic"])<round(3*FPS):
                    yield row
    rows = list(samples(pitch_dir if review and (pitch_dir/"comparison.csv").exists() else OUT))
    cameras = [("KL2","",GOLD),("Sump 07","sump_",ICE)]
    if review:
        cameras = [("Target","",GOLD),("Previous","old_",CORAL),("Tuned","sump_",ICE)]
        for r,old in zip(rows,samples(pitch_dir/"before"),strict=True):
            assert all(r[k]==old[k] for k in r if k not in ("sump_pitch","sump_horizon"))
            for k in ("x","y","pitch"):
                r["old_"+k] = old["sump_"+k]
            if r["take"]=="Sprint":
                r["pitch"] = int(r["pitch"])/6
    times = range(1,len(rows)+1)
    for i,r in zip(times,rows):
        if not int(r["tic"]):
            scene.timeline_markers.new(r["take"],frame=i)
    scene.frame_end = len(rows)
    for label,prefix,color in cameras:
        cam = camera(scene,label+"   /   GBA view")
        if label==("Tuned" if review else "KL2"):
            scene.camera = cam
        transforms(cam,"location",times,
                   [ORIGIN+Vector(tuple(int(r.get(prefix+k,0)) for k in "xzy"))/256 for r in rows])
        if not review and prefix:
            curve(cam.data,"lens",0,"Lens",times,
                  [12/tan(pi*(10923+int(r["sump_fov"]))/65536) for r in rows])
        prop = label+" pitch (deg)"
        control[prop] = 0.
        path = f'["{prop}"]'
        angles = [float(r[prefix+"pitch"])*360/65536 for r in rows]
        curve(control,path,0,"Offset above base view",times,angles,color)
        driver = cam.driver_add("rotation_euler",0).driver
        var = driver.variables.new()
        var.name = "pitch"
        var.type = 'SINGLE_PROP'
        var.targets[0].id = control
        var.targets[0].data_path = path
        driver.expression = f"{BASE} + pitch * {pi/180}"
        control.update_tag(refresh={"OBJECT","TIME"})
        control.animation_data.action.update_tag()
        for i,angle in zip(times,angles):
            scene.frame_set(i)
            assert abs(cam.matrix_world.to_euler().x-BASE-angle*pi/180)<.00001, (i,cam.name)
    scene["Notes"] = "Gold = KL2. Cyan = Sump 07. Edit Pitch comparison to steer the cameras. Switch cameras in Modeling."
    if review:
        scene["Notes"] = "Gold = KL2 walk or 1/6 sprint pitch. Coral = previous. Cyan = tuned. Edit Pitch comparison."
    scene.frame_set(scene.timeline_markers["Sprint"].frame+60)
    control.select_set(True)
    bpy.context.view_layer.objects.active = control


if __name__=="__main__":
    scene = bpy.context.scene
    scene.name = "01 Optics" if optics else "01 Translation" if translate else "01 Pitch tuning" if review else "01 Comparison"
    bpy.ops.object.select_all(action='SELECT')
    bpy.ops.object.delete()
    stage_meshes,_ = guides()
    configure(scene,stage_meshes,FPS)
    if optics:
        optical_bench(scene)
        emulator(optics_dir,"Optics.mp4")
    elif translate:
        translation(scene)
        emulator(translation_dir,"Translation.mp4")
    else:
        comparison(scene)
        if review:
            emulator(pitch_dir,"mGBA.mp4")
    sources = bpy.data.scenes.new("03 KL2 sources" if review or translate or optics else "02 KL2 sources")
    configure(sources,stage_meshes,60)
    library(sources)
    for screen in bpy.data.screens:
        for area in screen.areas:
            if area.type == 'VIEW_3D':
                space = area.spaces.active
                space.shading.color_type = 'TEXTURE'
                space.shading.show_backface_culling = True
                space.region_3d.view_perspective = 'CAMERA'
                space.overlay.show_overlays = False
    area = next(a for a in bpy.context.screen.areas if a.type=='VIEW_3D')
    area.type = 'GRAPH_EDITOR'
    area.spaces.active.show_region_ui = False
    with bpy.context.temp_override(area=area,region=next(r for r in area.regions if r.type=='WINDOW')):
        bpy.ops.graph.view_all()
    bpy.context.preferences.filepaths.save_version = 0
    output = pitch_dir/"Pitch.blend" if review else OUT/"CameraCurves.blend"
    if optics:
        output = optics_dir/"Optics.blend"
    elif translate:
        output = translation_dir/"Translation.blend"
    bpy.ops.wm.save_as_mainfile(filepath=str(output),relative_remap=False)
