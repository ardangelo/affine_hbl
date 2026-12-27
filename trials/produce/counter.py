"""Blender source for the Submarket produce counter. Coordinates are game X, Z, Y."""
from pathlib import Path
import random

import bpy
from mathutils import Matrix, Vector

OUT = Path(__file__).resolve().parents[2] / "build/produce/art"
OUT.mkdir(parents=True, exist_ok=True)
bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.name = "Submarket"
scene.render.engine = "CYCLES"
scene.cycles.samples = 16
scene.cycles.use_denoising = False
scene.cycles.max_bounces = 2
scene.render.resolution_percentage = 100
scene.render.image_settings.color_mode = "RGB"
scene.view_settings.view_transform = "Standard"
scene.world = bpy.data.worlds.new("Shop fill")
scene.world.color = (.38, .38, .38)


def material(name, color, metallic=0, gloss=.36):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    rgb = (color,) * 3 if isinstance(color, float) else color
    m.diffuse_color = (*rgb, 1)
    shader = m.node_tree.nodes["Principled BSDF"]
    shader.inputs["Base Color"].default_value = m.diffuse_color
    shader.inputs["Roughness"].default_value = gloss
    shader.inputs["Metallic"].default_value = metallic
    shader.inputs["Specular IOR Level"].default_value = .24
    return m


black = material("Gasket", .004)
slate = material("Slate enamel", .057)
steel = material("Brushed steel", .27, .55)
silver = material("Bright trim", .65, .45)
white = material("Rolled chrome", .94, .29)
aqua = material("Duck egg enamel", (.015, .22, .21))
jade = material("Jade skin", (.028, .59, .45), gloss=.25)
orange = material("Mandarin", (.93, .21, .023), gloss=.27)
peach = material("Honey mandarin", (1., .37, .055), gloss=.24)


def part(name, mat, center, size, bevel=.02, shape="box"):
    if shape == "box":
        bpy.ops.mesh.primitive_cube_add(size=1)
    else:
        bpy.ops.mesh.primitive_uv_sphere_add(segments=24, ring_count=14, radius=.5)
        bpy.ops.object.shade_smooth()
    obj = bpy.context.object
    obj.name = name
    obj.location = center
    obj.scale = size
    obj.data.materials.append(mat)
    if shape == "box" and bevel:
        obj.data.transform(Matrix.Diagonal((*size, 1)))
        obj.scale = (1, 1, 1)
        edge = obj.modifiers.new("Radius", "BEVEL")
        edge.width = min(bevel, min(size) * .46)
        edge.segments = 3
        edge.harden_normals = True
    return obj


# One continuous foot, two open produce bins and raised corner guards.
part("Rubber foot", black, (0, 0, .18), (5.86, 4.86, .36))
part("Kick plate", slate, (0, 0, .245), (5.9, 4.9, .11))
part("Chiller", slate, (0, 0, .82), (5.8, 4.8, 1))
part("Bottom rail", steel, (0, 0, .425), (5.88, 4.88, .115))
part("Tray", black, (0, 0, 1.32), (5.91, 4.91, .24))
part("Retaining bar", steel, (0, 0, 1.245), (5.98, 4.98, .215), .07)
part("Partition", steel, (0, 0, 1.87), (.16, 4.8, 1.23))
part("Cold shelf", black, (0, 0, 1.56), (5.85, 3.66, .55))
for side in (-1, 1):
    part("End panel", steel, (side*2.904, 0, 1.4), (.08, 4.8, 1.97))
    part("Side rim", white, (side*2.9, 0, 2.389), (.2, 4.9, .222), .06)
    part("Rolled lip", white, (0, side*2.4, 2.389), (6, .2, .222), .06)
    part("Half rail", steel, (0, side*2.439, 1.39), (5.91, .11, .11))
    for x in (-2.856, 0, 2.856):
        part("Upright", silver, (x, side*2.394, 1.46), (.277, .18, 1.98), .06)
    for x in (-1.44, 1.44):
        part("Door", steel, (x, side*2.398, .807), (2.55, .128, .669), .06)
        part("Vent", black, (x, side*2.462, .79), (1.72, .035, .409))
        for z in (.73, .89):
            part("Slat", slate, (x, side*2.48, z), (1.675, .039, .063))
        for dx in (-1.075, 1.075):
            part("Bolt", silver, (x+dx, side*2.467, .818), (.1, .06, .1), shape="oval")
        part("Ticket", white, (x+.65, side*2.47, 1.26), (.69, .05, .296))
        for dx in (-.145, .033, .132):
            part("Stamp", black, (x+.65+dx, side*2.498, 1.26), (.084, .004, .163))
    # A citrus half with rind and two leaves on the compressor hatch.
    part("Enamel", aqua, (side*2.946, 0, 1.765), (.06, 4.41, 1.035))
    part("Service grille", slate, (side*2.946, 0, .785), (.06, 3.79, .478))
    for i in range(-4, 5):
        part("Cooling slot", black, (side*2.98, i*.396, .78), (.01, .215, .339))
    for x, width, height, z, mat in ((2.976, 1.33, 1.17, 1.813, white),
                                      (2.985, 1.074, .926, 1.799, peach)):
        part("Satsuma", mat, (side*x, 0, z), (.024, width, height), shape="oval")
    part("Glint", white, (side*2.996, -.188, 1.959), (.008, .263, .171), shape="oval")
    for d in (-1, 1):
        leaf = part("Enamel leaf", jade, (side*2.98, d*1.087, 1.94), (.031, .947, .402), shape="oval")
        leaf.rotation_euler.x = d*.38
        part("Stripe", silver, (side*2.982, d*1.85, 1.619), (.02, .692, .107))

# Rows slant down to the front and back. Keep the fruit below the rim.
rng = random.Random(611)
for bay in (-1, 1):
    for row in range(-3, 4):
        edge = abs(row) == 3
        stagger = abs(row) % 2 == 0
        for col in range(3):
            x = bay*1.442 + (col - 1) * .862 + (.064 if stagger else -.064)
            y = row * .695
            z = (1.698 if edge else 2.054) + rng.uniform(-.022, .022)
            skin = jade if bay == 1 else rng.choice((orange, orange, peach))
            fruit = part("Melon" if bay == 1 else "Satsuma", skin, (x, y, z),
                         (.846, .777, .772 if bay < 0 else .84), shape="oval")
            fruit.rotation_euler.y = rng.uniform(-.26, .26)
            if edge:
                d = rng.choice((-1, 1))
                leaf = part("Leaf", aqua, (x+.087*d, y-.13, z+.337),
                            (.392, .147, .108), shape="oval")
                leaf.rotation_euler.y = d*-.48

for direction, energy in (((.64, .83, -1.18), 3.41), ((-1, -.35, -.68), 1.6)):
    bpy.ops.object.light_add(type="SUN", location=Vector(direction)*-7)
    sun = bpy.context.object
    sun.rotation_euler = Vector(direction).to_track_quat("-Z", "Y").to_euler()
    sun.data.energy = energy
    sun.data.angle = .29

bpy.ops.object.camera_add()
cam = scene.camera = bpy.context.object
cam.data.type = "ORTHO"
for name, w, h, xyz in (("front", 6, 2.5, (0, -12, 1.25)),
                        ("end", 5, 2.5, (12, 0, 1.25)),
                        ("top-render", 6, 5, (0, 0, 12)),
                        ("counter", 9, 6.6, (9, -14, 8.3))):
    cam.location = xyz
    if name == "top-render":
        # Game +Z points up in the image, with the low-X bay at left.
        cam.rotation_euler = (0, 0, 0)
    else:
        cam.rotation_euler = (Vector((0, 0, 1.25))-cam.location).to_track_quat("-Z", "Y").to_euler()
    cam.data.ortho_scale = w
    scene.render.resolution_x, scene.render.resolution_y = round(w*100), round(h*100)
    scene.render.filepath = str(OUT / f"{name}.png")
    bpy.ops.render.render(write_still=True)
bpy.context.preferences.filepaths.save_version = 0
bpy.ops.wm.save_as_mainfile(filepath=str(OUT / "Submarket.blend"), compress=True)
