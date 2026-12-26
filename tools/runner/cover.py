"""Pose the supplied character on the existing weapon socket rig."""
import sys
from pathlib import Path
from mathutils import Vector, Quaternion
import bpy

sys.path.insert(0, str(Path(__file__).resolve().parent))
import rig as r

from runner_poses import COVER_NAMES as NAMES, COVER_FLASH, COVER_STILLS, CRAWL, cover_available
OUT = r.OUT / 'cover'


def pose(kit, i):
    scene = bpy.context.scene
    f = 1+kit*len(NAMES)+i
    scene.timeline_markers.new(r.KITS[kit]+' '+NAMES[i], frame=f)
    bones = r.rig.pose.bones
    def move(name, point, rotation=None):
        bone = bones[name]
        bone.location = point
        bone.keyframe_insert('location', frame=f)
        if rotation is not None:
            bone.rotation_quaternion = rotation
            bone.keyframe_insert('rotation_quaternion', frame=f)

    xrot = lambda a: Quaternion((1, 0, 0), a)
    yrot = lambda a: Quaternion((0, 1, 0), a)
    zrot = lambda a: Quaternion((0, 0, 1), a)
    low = i in (4, 11)
    down = 5 <= i <= 9
    falling = i == 10
    lean = i in (1, 2)
    firing = i in COVER_FLASH
    rail = i in (12, 13, 14)
    crawl = i >= len(COVER_STILLS)
    neck = Vector((0, .08, 1.48))
    hips = Vector((0, 0, .78))
    angle = 123
    if lean or i == 3:
        neck = Vector((.39, .12, 1.41)) if lean else Vector((.04, .09, 1.47))
        angle = 26
    if low:
        neck, hips = Vector((0, .40, .59)), Vector((0, 0, .31))
        angle = 43
    if down:
        drag = (.0, -.10, .10, .0, .0)[i-5]
        neck, hips = Vector((0, -.57+drag, .49+drag)), Vector((0, 0, .15))
        angle = 52
    if falling:
        neck, hips = Vector((0, -.50, .98)), Vector((0, 0, .46))
        angle = 43

    if rail:
        hips = Vector((0, 0, .56 if i == 12 else .84))
        neck = Vector((0, .26, 1.06) if i == 12 else (0, .12, 1.49))
        angle = 38
    if crawl:
        # Supine scoot. Brace against the floor with the left arm while
        # drawing the heels in alternately. Keep the gun hand off the floor.
        angle, phase = CRAWL[i-len(COVER_STILLS)]
        stride = (1, 0, -1, 0)[phase]
        push = (0, 1, 0, -1)[phase]
        hips = Vector((.055*stride, 0, .17+.025*push))
        neck = Vector((-.07*stride, -.55+.055*push, .49+.065*push))

    move('Pelvis', hips)
    move('Chest', neck-hips)
    head = yrot(.48 if lean else .10) @ xrot(-.24 if lean else -.42 if down else .25 if falling else -.12)
    offset = Vector((.08 if lean else 0, 0, 0))
    if rail:
        head = yrot(.31 if kit == 2 else .12) @ xrot(-.26)
        if kit == 2:
            offset = Vector((.074, 0, -.034))
    if crawl:
        head = yrot(-.11*stride) @ xrot(-.40)
    move('Head', (0, 0, 0), head)
    move('Neck', offset)
    for sign, side in ((-1,'.L'),(1,'.R')):
        foot = (sign*.32, -.18*sign, .11)
        knee = (sign*.32, .17-.12*sign, .40)
        if low:
            foot = (sign*.29, .23*sign, .10)
            knee = (sign*.36, .35+.13*sign, .26+.13*sign)
        if down:
            stretch = (sign < 0) != (i == 7)
            foot = (sign*.26, .86 if stretch else .56, .12)
            knee = (sign*.25, .40 if stretch else .28, .18 if stretch else .47)
        if falling:
            foot = (sign*.34, .40+.17*sign, .19+.09*sign)
            knee = (sign*.35, .36, .56+.07*sign)
        pitch = 1.12 if down else .43 if falling else 0
        if rail:
            foot = (sign*.29, .23*sign, .10)
            knee = (sign*.29, .27+.14*sign, .37+.07*sign if i == 12 else .46)
        if crawl:
            step = sign*stride
            foot = (sign*(.27+.07*step), .64+.19*step, .125+.075*max(0, sign*push))
            knee = (sign*(.34+.025*step), .33+.11*step, .35-.15*step)
            pitch = .84+.32*step
        move('Foot'+side, foot, xrot(pitch))
        move('Knee'+side, knee)

    hand = neck+Vector((.20,.33,-.19))
    rot = zrot(.29) @ xrot(1.12)
    if lean:
        hand, rot, _ = r.handling(kit, 16+i-1, neck, neck+Vector((.08,0,0))+head @ Vector(r.EYES['Lynch']))
        if not kit:
            hand.x += neck.x
    if i == 3:
        hand = neck+Vector((.76,.30,.01))
        rot = zrot(.045) @ xrot(.01)
        angle = 38
    if low:
        hand = neck+Vector((.34,.17,.52) if firing else (.28,.21,-.11))
        rot = xrot(.13 if firing else -.11)
    if down:
        hand = neck+Vector((.30,.51 if i>=8 else .45,.16 if i>=8 else .01))
        rot = xrot(.31 if i == 9 else .02 if i==8 else .63)
    if falling:
        hand = neck+Vector((.54,.22,.30))
        rot = xrot(.83)
    if rail:
        eye = neck + offset + head @ Vector(r.EYES['Lynch'])
        hand, rot, _ = r.handling(kit, 15+i-12, neck, eye)
    if crawl:
        # In near-profile views, push the hand forward so the receiver
        # clears the head. Open the elbow out in the end-on views.
        profile = abs(angle) in (62, 112, 113, 68)
        reach = (.28, .55) if profile else (.48, .30)
        hand = neck+Vector((reach[0], reach[1]-.04*push, .16+.03*stride))
        rot = zrot(-.18) @ xrot(.76+.10*push)
        left = Vector((-.50, -.64-.18*push, .11+.07*max(0, -stride)))
    elif down:
        left = Vector((-.42, -.75+drag, .12))
    elif falling:
        left = Vector((-.51,-.57,.45))
    elif i == 3 or low:
        left = neck+Vector((-.38,.40,-.26))
    elif kit:
        left = hand + rot @ r.PROPS[kit].socket('Support')
    else:
        left = neck+Vector((-.34,.20,-.37))
    move('Grip', hand, rot)
    move('Support', left)
    for c in list(bones['Left glove'].constraints)[1:]:
        c.influence = 0
    for sign, side, wrist in ((-1,'.L',left), (1,'.R',hand)):
        shoulder = neck+Vector((sign*.265, 0, -.08))
        elbow = r.elbow(shoulder, wrist, sign)
        if down or crawl:
            elbow.z = max(.15, elbow.z)
            if sign < 0:
                elbow.y = neck.y-.29
        move('Elbow'+side, elbow)
    for name, group in r.groups.items():
        visible = name in ('Lynch', r.KITS[kit]) or (firing and name == r.KITS[kit]+' fire')
        for obj in group.objects:
            obj.hide_render = obj.hide_viewport = not visible
            obj.keyframe_insert('hide_render', frame=f)
            obj.keyframe_insert('hide_viewport', frame=f)
    r.camera(angle, False)
    cam = scene.camera
    if down:
        cam.location.z -= .10
    if crawl:
        # Increase the downward viewing angle to separate shoulders and
        # boots even in the two nearly axial views.
        cam.location.z += 1.24
        cam.rotation_euler = (Vector((0, 0, .95)) - cam.location).to_track_quat('-Z', 'Y').to_euler()
    # Leave room around the muzzle including the longest barrel and flash.
    if rail or i in (1, 2, 3, 4, 11):
        cam.location += cam.rotation_euler.to_matrix() @ Vector((.19, 0, 0))
    cam.keyframe_insert('location', frame=f)
    cam.keyframe_insert('rotation_euler', frame=f)
    return f


def setup():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    r.setup()
    scene = bpy.context.scene
    scene.frame_end = len(NAMES)*4
    r.groups = {}
    for name in ['Lynch']+[k+s for k in r.KITS[1:] for s in ('',' fire',' load')]:
        r.groups[name] = bpy.data.collections.new(name)
        scene.collection.children.link(r.groups[name])
    bpy.ops.object.add(type='ARMATURE')
    r.rig = bpy.context.object
    r.rig.name = 'Runner controls'
    r.rig.data.display_type = 'STICK'
    r.rig.show_in_front = True
    r.skeleton()
    r.steel = r.material('Steel', 'bfd2ef')
    r.gold = r.material('Brass', 'ffb034')
    r.light = r.material('Flash', 'fffee1')
    r.bind(r.rig, 'Lynch', r.groups['Lynch'])
    leather = r.material('Chestnut leather', 'b26932')
    for obj in r.groups['Lynch'].objects:
        if obj['PRM mesh'] == 1660:
            obj.data.materials[0] = leather
    for k in range(1,4):
        r.weapon(k)


def export():
    setup()
    scene = bpy.context.scene
    frames = {(k,i): pose(k,i) for k in (1,2,3,0) for i in range(len(NAMES)) if cover_available(k, i)}
    OUT.mkdir(exist_ok=True, parents=True)
    scene.frame_set(frames[1,0])
    bpy.ops.wm.save_as_mainfile(filepath=str(OUT/'cover.blend'))
    for (k,i), f in frames.items():
        scene.frame_set(f)
        scene.render.filepath = str(OUT/f'{k}_{i}.png')
        bpy.ops.render.render(write_still=True)


if __name__ == '__main__':
    export()
