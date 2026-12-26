"""Bind the three packed L01 A-poses to the shop's keyed socket rig."""
from pathlib import Path

import bpy
from mathutils import Matrix

MODELS = ('Lynch', 'Roof-01', 'Electro-04')
SOURCE = Path(__file__).resolve().parents[2] / 'build/kl2'


def ramp(x, a, b):
    t = max(0., min(1., (x-a)/(b-a)))
    return t*t*(3-2*t)


def weights(p, coat):
    """Blend along each limb, separating the sleeves above the armpit."""
    x, z = abs(p.x), p.z
    side = '.R' if p.x > 0 else '.L'
    # A low jacket hem is nearly as wide as the armpits.
    inner = .25-.055*ramp(z, 1.2, 1.4)
    arm = ramp(x, inner, inner+.06) * (1-ramp(z, 1.47, 1.57))
    elbow = ramp(x-z*.72, -.57, -.39)
    knee = ramp(z, .40, .56)
    ankle = ramp(z, .075, .18)
    leg = 0 if coat else 1-ramp(z, .78, 1.)
    head = ramp(z, 1.48, 1.59)
    return {
        'Sleeve'+side: arm*(1-elbow),
        'Bracer'+side: arm*elbow,
        'Shoe'+side: (1-arm)*leg*(1-ankle),
        'Shin'+side: (1-arm)*leg*ankle*(1-knee),
        'Thigh'+side: (1-arm)*leg*knee,
        'Jacket': (1-arm)*(1-leg)*(1-head),
        'Head': (1-arm)*head,
    }


def bind(rig, model, collection):
    path = SOURCE / f'L01-{model}.blend'
    with bpy.data.libraries.load(str(path), link=False) as (src, dst):
        dst.collections = [n for n in src.collections if n.startswith(('01 ', '02 ', '03 '))]
    source, = dst.collections
    root, = [o for o in source.objects if o.type == 'EMPTY']
    meshes = list(root.children)
    if sum(len(ob.data.polygons) for ob in meshes) != root['Triangles']:
        raise ValueError(f'Incomplete character in {path}')
    # Normalize the two shorter henchmen to the same joint heights as Lynch.
    scale = 1.834/root['Height (m)']
    for ob in meshes:
        collection.objects.link(ob)
        source.objects.unlink(ob)
        ob.parent = rig
        groups = {}
        ob.data.transform(Matrix.Diagonal((-scale, -scale, scale, 1)))
        for v in ob.data.vertices:
            p = v.co.copy()
            # Broaden the silhouette and enlarge the face at sprite resolution.
            face = ramp(p.z, 1.52, 1.61)
            # Fold the extended fingers back around the grip.
            curl = max(0., (abs(p.x)-.544)*.6 + (1.018-p.z)*.8) if abs(p.x) > .4 else 0.
            x = p.x - (.55*curl if p.x > 0 else -.55*curl)
            v.co = (x*(1.30+.38*face), p.y*(1.12+.28*face)-.17*curl, p.z+.83*curl+.24*max(0, p.z-1.54))
            for name, weight in weights(p, ob['PRM mesh'] == 1619).items():
                if weight:
                    if name not in groups:
                        groups[name] = ob.vertex_groups.new(name=name)
                    groups[name].add([v.index], weight, 'REPLACE')
        ob.data.update()
        ob.modifiers.new('Pose', 'ARMATURE').object = rig
    bpy.data.objects.remove(root, do_unlink=True)
    bpy.data.collections.remove(source)
