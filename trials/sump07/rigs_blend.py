"""Measure pan and bank on alternate Sump 07 camera mounts in Blender."""
import csv
from math import cos, sin, radians, pi, tau, tan, sqrt
from pathlib import Path
from statistics import mean
import subprocess
import sys

import bpy
from mathutils import Quaternion, Vector

sys.path.insert(0,str(Path(__file__).resolve().parent))
from curves_blend import (OUT, BASE, ORIGIN, FPS, GOLD, ICE, camera, configure,
                          curve, fit_projection, guides, link, transforms)

out = OUT.parent/"rigs"
rigs = (("default",608,1536),("center",0,1536),("left",-608,1536),
        ("near",608,1280),("far",608,1920))


def anchors(shoulder,distance):
    # Keep the runner at the same map location. The other points describe
    # coverage of the image. Reflect the lower rail with the shoulder.
    dz = (distance-1536)/256
    up = -sin(BASE-pi/2)*dz
    depth = 6+cos(BASE-pi/2)*dz
    u = -.38*6*(shoulder/608)/depth
    return ((u,(-.26*6+up)/depth,depth,5),(u,(.03*6+up)/depth,depth,2),
            (0,.12,14,4),(.3*shoulder/608,-.38,7,1),
            (-.65,.36,17,1),(.65,.36,17,1),(0,-.45,5,1))


def samples(folder):
    with (folder/"comparison.csv").open() as f:
        return [r for r in csv.DictReader(f) if r["take"] in ("Walk","Sprint")]


def offsets(rows,shoulder,fit):
    counts = [sum(r["take"]==gait for r in rows) for gait in ("Walk","Sprint")]
    args = " ".join(map(str,[shoulder,*counts,*fit]))
    lines = subprocess.check_output([out/"probe"],input=args,text=True).splitlines()
    assert len(lines)==4*len(rows)
    for i in range(0,len(lines),4):
        yield [tuple(map(int,line.split())) for line in lines[i:i+4]]


def bench(scene):
    rows = samples(OUT)
    bank = mean(float(r["roll_deg"]) for r in rows if r["take"]=="Sprint")
    cameras = [camera(scene,label) for label in ("Reference","Original weights","Refitted","Shared")]
    poses = [[] for cam in cameras]
    points,keys = [],[]
    with (out/"weights.csv").open("w") as f:
        writer = csv.writer(f)
        writer.writerow(["rig","shoulder","distance"]+[k+"_"+v for k in ("yaw","roll")
                                                        for v in ("x","y","z","pitch","fov")])
        for name,x,d in rigs:
            markers = anchors(x,d)
            fit = fit_projection(markers)
            writer.writerow([name,x,d,*fit])
            for row,views in zip(rows,offsets(rows,x,fit),strict=True):
                assert views[1]==tuple(int(row["sump_"+k]) for k in ("x","y","z","pitch","fov"))
                if int(row["tic"])==0:
                    scene.timeline_markers.new(name+" "+row["take"],frame=len(keys)+1)
                yaw,roll = float(row["yaw_deg"]),float(row["roll_deg"])
                if row["take"]=="Sprint":
                    yaw,roll = yaw/4,(roll-bank)/6
                origin = ORIGIN+Vector((x-608,1536-d,0))/256
                for j,(dx,dy,dz,dp,df) in enumerate(views):
                    loc = origin+Vector((dx,dz,dy))/256
                    q = Quaternion((1,0,0),BASE+dp*tau/65536)
                    if j==0:
                        pos,base = loc,q
                        q = q @ Quaternion((0,1,0),-radians(yaw)) @ Quaternion((0,0,1),radians(roll))
                    poses[j].append((loc,q,10923+df))
                points.append([(pos+base @ Vector((u*z,v*z,-z)),weight) for u,v,z,weight in markers])
                keys.append((name,row["take"]))
    scene.frame_end = len(keys)
    times = range(1,len(keys)+1)
    for cam,track in zip(cameras,poses):
        cam.rotation_mode = 'QUATERNION'
        transforms(cam,"location",times,[v[0] for v in track])
        transforms(cam,"rotation_quaternion",times,[v[1] for v in track])
        curve(cam.data,"lens",0,"Lens",times,[12/tan(pi*v[2]/65536) for v in track])
    scene.camera = cameras[-1]
    graph = link(scene.collection,"Weighted error in pixels")
    errors,series = {},[[],[],[]]
    deps = bpy.context.evaluated_depsgraph_get()
    for t,group,targets in zip(times,keys,points):
        scene.frame_set(t)
        matrices = [cam.calc_matrix_camera(deps,x=240,y=160) @ cam.matrix_world.inverted()
                    for cam in cameras]
        for cam,track in zip(cameras,poses):
            assert (cam.matrix_world.translation-track[t-1][0]).length<.00001
            assert abs(cam.data.angle_y-track[t-1][2]*tau/65536)<.00001
        totals = [0.,0.,0.]
        for k,(point,w) in enumerate(targets):
            clip = [mat @ point.to_4d() for mat in matrices]
            pixels = [Vector((120*p.x/p.w,80*p.y/p.w)) for p in clip]
            for j in range(3):
                err = (pixels[j+1]-pixels[0]).length_squared
                totals[j] += w*err
                for zone in ("All","Runner" if k<2 else "Frame"):
                    bucket = errors.setdefault((*group,zone),[0.,0.,0.,0.])
                    bucket[j] += w*err
                    if not j:
                        bucket[3] += w
        for j in range(3):
            series[j].append(sqrt(totals[j]/sum(w for _,w in targets)))
    for label,values,color in zip(("Original","Refitted","Shared"),series,(GOLD,ICE,(.9,.5,1.))):
        graph[label] = 0.
        curve(graph,f'["{label}"]',0,"RMS pixels",times,values,color)
    with (out/"errors.csv").open("w") as f:
        writer = csv.writer(f)
        writer.writerow(["rig","gait","region","original_px","refit_px","shared_px"])
        for key,(a,b,c,w) in errors.items():
            writer.writerow([*key,sqrt(a/w),sqrt(b/w),sqrt(c/w)])
    scene.frame_set(scene.timeline_markers["left Sprint"].frame+84)
    graph.select_set(True)
    bpy.context.view_layer.objects.active = graph
    scene["Notes"] = "Gold uses the original right shoulder weights. Cyan refits each mount. Violet uses the shared presets. Error is against scaled recovered rotations."


def emulator(stage):
    with (out/"mGBA.csv").open() as f:
        rows = list(csv.DictReader(f))
    scene = bpy.data.scenes.new("02 mGBA")
    configure(scene,stage,FPS)
    scene.frame_end = len(rows)
    scene.render.resolution_x,scene.render.resolution_y = 1536,720
    times = range(1,len(rows)+1)
    strip = scene.sequence_editor_create().strips.new_movie("Mount comparison",str(out/"Rigs.mp4"),1,1)
    assert strip.duration==len(rows)
    strip.filepath = "//Rigs.mp4"
    for t,row in zip(times,rows):
        if t==1 or row["rig"]!=rows[t-2]["rig"]:
            scene.timeline_markers.new(row["rig"],frame=t)
    for prefix,label in (("base","Default"),("original","Original"),("fit","Refitted")):
        obj = camera(scene,"mGBA "+label)
        transforms(obj,"location",times,
                   [Vector([int(row[prefix+"_"+k]) for k in "xzy"])/256 for row in rows])
        curve(obj,"rotation_euler",0,"Pitch",times,
              [pi/2+int(row[prefix+"_pitch"])*tau/65536 for row in rows])
        curve(obj.data,"lens",0,"Lens",times,
              [12/tan(pi*int(row[prefix+"_fov"])/65536) for row in rows])
    scene.camera = obj
    scene.frame_set(94)
    scene["Notes"] = "Use the Sequencer for synchronized pixels. All three paths include actual clearance and zoom."


bpy.ops.object.select_all(action='SELECT')
bpy.ops.object.delete()
scene = bpy.context.scene
scene.name = "01 Projection error"
stage,_ = guides()
configure(scene,stage,FPS)
bench(scene)
emulator(stage)
area = next(a for a in bpy.context.screen.areas if a.type=='VIEW_3D')
area.type = 'GRAPH_EDITOR'
area.spaces.active.show_region_ui = False
with bpy.context.temp_override(area=area,region=next(r for r in area.regions if r.type=='WINDOW')):
    bpy.ops.graph.view_all()
bpy.context.preferences.filepaths.save_version = 0
bpy.ops.wm.save_as_mainfile(filepath=str(out/"Rigs.blend"),relative_remap=False)
