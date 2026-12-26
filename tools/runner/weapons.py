"""Append the packed props and locate contacts on their original meshes."""
from dataclasses import dataclass

import bmesh
import bpy
from mathutils import Matrix, Vector

from skin import SOURCE


@dataclass(frozen=True)
class Prop:
    model: str
    triangles: int
    grip: tuple
    length_scale: float
    support: tuple
    muzzle: tuple
    sight: tuple
    stock: tuple | None
    port: tuple
    magazine: tuple
    tint: tuple

    def transform(self):
        # Profile +X becomes rig +Y. Give thin edges some weight at 32 px.
        scale = Matrix.Diagonal((1.95, self.length_scale, 1.48, 1))
        turn = Matrix(((0, -1, 0), (1, 0, 0), (0, 0, 1))).to_4x4()
        return scale @ turn @ Matrix.Translation(-Vector(self.grip))

    def socket(self, name):
        return self.transform() @ Vector(getattr(self, name.lower()))


# Positions in the centered, level source props, in Blender units.
PROPS = (None,
    Prop('M9', 1724, (-.073, 0, -.009), 1.38,
         (-.051, .031, -.015), (.114, 0, .060), (-.070, 0, .073),
         None, (-.084, 0, -.072), (-.083, 0, -.045), (.055, .54, .73)),
    Prop('AK-74', 1462, (-.195, .011, -.006), 1.0,
         (.119, .030, .037), (.470, .011, .074), (.020, .011, .125),
         (-.470, .011, .042), (-.044, .011, .049), (-.034, .011, -.055), (.37, .475, .63)),
    Prop('Hawk', 2955, (-.250, .008, -.004), 1.16,
         (.036, .028, .036), (.256, .008, .096), (-.135, .008, .110),
         None, (-.058, .008, .026), (-.048, .008, -.063), (.67, .33, .01)),
    Prop('MPi-69', 1973, (-.044, 0, .008), 1.23,
         (.102, .017, .056), (.227, 0, .076), (-.182, 0, .124),
         (-.216, 0, .023), (-.040, 0, -.051), (-.040, 0, -.093), (.11, .31, .39)))


def separate_magazine(ob, prop):
    """Collect disconnected magazine islands without welding UV seams."""
    mesh = ob.data
    # The lowest islands are the magazines on these three props.
    selected = {v.index for v in mesh.vertices if v.co.z < -.085}
    while True:
        count = len(selected)
        for face in mesh.polygons:
            if selected.intersection(face.vertices):
                selected.update(face.vertices)
        if len(selected) == count:
            break
    if len(selected) != {'AK-74': 60, 'Hawk': 28, 'MPi-69': 36}[prop.model]:
        raise ValueError(f'Unexpected magazine on {prop.model}')
    mag = ob.copy()
    mag.data = mesh.copy()
    for part in (mag, ob):
        bm = bmesh.new()
        bm.from_mesh(part.data)
        remove = [v for v in bm.verts if (v.index in selected) == (part == ob)]
        bmesh.ops.delete(bm, geom=remove, context='VERTS')
        bm.to_mesh(part.data)
        bm.free()
    if len(mag.data.polygons) + len(mesh.polygons) != prop.triangles:
        raise ValueError(f'Incomplete split on {prop.model}')
    return mag


def attach(ob, rig, bone, group, offset):
    group.objects.link(ob)
    ob.parent, ob.parent_type, ob.parent_bone = rig, 'BONE', bone
    ob.matrix_parent_inverse.identity()
    ob.location = Vector(offset) - Vector((0, rig.data.bones[bone].length, 0))


def append_prop(prop, rig, group, load):
    path = SOURCE / f'KL2-{prop.model}.blend'
    with bpy.data.libraries.load(str(path), link=False) as (src, dst):
        dst.collections = [n for n in src.collections if n.startswith('0')]
    source, = dst.collections
    ob, = [o for o in source.objects if o.type == 'MESH']
    origin = ob.parent
    if len(ob.data.polygons) != prop.triangles:
        raise ValueError(f'Incorrect mesh in {path}')
    # Retain the packed texture and normals. Lift the upper planes under shop light.
    shader = ob.data.materials[0].node_tree.nodes['Principled BSDF']
    shader.inputs['Emission Color'].default_value = (*prop.tint, 1)
    tree = ob.data.materials[0].node_tree
    normal = tree.nodes.new('ShaderNodeNewGeometry')
    dot = tree.nodes.new('ShaderNodeVectorMath')
    dot.operation = 'DOT_PRODUCT'
    dot.inputs[1].default_value = (.12, -.12, .95)
    tree.links.new(normal.outputs['Normal'], dot.inputs[0])
    ramp = tree.nodes.new('ShaderNodeMapRange')
    for socket, value in zip(ramp.inputs[1:5], (-.14, .76, .008, 1.38)):
        socket.default_value = value
    tree.links.new(dot.outputs['Value'], ramp.inputs[0])
    tree.links.new(ramp.outputs[0], shader.inputs['Emission Strength'])
    # Preserve a dark second value below the slide, handguard or heat shield.
    shade = ob.data.materials[0].copy()
    shade.node_tree.nodes['Principled BSDF'].inputs['Emission Color'].default_value = (.032, .049, .087, 1)
    ob.data.materials.append(shade)
    for face in ob.data.polygons:
        x, _, z = face.center
        if (prop.model == 'M9' and z < .042 or
                prop.model == 'AK-74' and (.035 < x < .20 or z < .025) or
                prop.model == 'Hawk' and (.0 < x < .254 and z < .084 or z < .032) or
                prop.model == 'MPi-69' and z < .062):
            face.material_index = 1
    mag = None if prop.model == 'M9' else separate_magazine(ob, prop)
    ob.data.transform(prop.transform())
    source.objects.unlink(ob)
    attach(ob, rig, 'Grip', group, (0, 0, 0))
    if mag:
        mag.name = prop.model + ' magazine'
        mag.data.transform(prop.transform())
        mag['detachable'] = True
        attach(mag, rig, 'Grip', group, (0, 0, 0))
        spare = mag.copy()
        spare.name = prop.model + ' spare'
        attach(spare, rig, 'Spare', load, -prop.socket('Magazine'))
    bpy.data.objects.remove(origin, do_unlink=True)
    bpy.data.collections.remove(source)
