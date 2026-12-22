"""The README's field terminal, rendered in Blender.

    blender -b --factory-startup -P tools/docs/terminal.py -- <out dir> <width> <samples> <screen.png ...>

A rugged console with the launcher on its screen, in front of the eclipse
panorama. Everything is built here; no downloaded models or textures. Writes
one 2:1 picture per screen (same names) and screen.json, the corners of the
screen in the picture as fractions of its size. Needs Blender 5.2 or newer.
make_media.py runs it and puts the lettering on top.
"""
import json
import math
import os
import random
import sys

import bpy
from bpy_extras.object_utils import world_to_camera_view
from mathutils import Vector

ROOT = os.path.dirname(os.path.dirname(os.path.dirname(os.path.abspath(__file__))))
ARGS = sys.argv[sys.argv.index("--") + 1:]
OUT, WIDTH, SAMPLES = os.path.abspath(ARGS[0]), int(ARGS[1]), int(ARGS[2])
SCREENS = [os.path.abspath(a) for a in ARGS[3:]]
FONT = os.path.join(ROOT, "assets", "fonts", "Rajdhani-Bold.ttf")
GREEN = (0.38, 0.80, 0.055)          # the launcher's accent, linear
rng = random.Random(2005)

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene


# ---------------------------------------------------------------- materials
def nodes_of(name):
    m = bpy.data.materials.new(name)
    m.use_nodes = True
    t = m.node_tree
    t.nodes.clear()
    out = t.nodes.new("ShaderNodeOutputMaterial")
    bsdf = t.nodes.new("ShaderNodeBsdfPrincipled")
    t.links.new(bsdf.outputs[0], out.inputs[0])
    return m, t, bsdf


def ramp(t, value, stops):
    r = t.nodes.new("ShaderNodeValToRGB")
    el = r.color_ramp.elements
    while len(el) < len(stops):
        el.new(0.5)
    for e, (pos, col) in zip(el, stops):
        e.position = pos
        e.color = (*col, 1) if len(col) == 3 else col
    t.links.new(value, r.inputs[0])
    return r.outputs[0]


def noise(t, scale, detail=6, stretch=None, rough=0.6):
    co = t.nodes.new("ShaderNodeTexCoord").outputs["Object"]
    if stretch:
        mp = t.nodes.new("ShaderNodeMapping")
        mp.inputs["Scale"].default_value = stretch
        t.links.new(co, mp.inputs[0])
        co = mp.outputs[0]
    n = t.nodes.new("ShaderNodeTexNoise")
    n.inputs["Scale"].default_value = scale
    n.inputs["Detail"].default_value = detail
    n.inputs["Roughness"].default_value = rough
    t.links.new(co, n.inputs["Vector"])
    return n.outputs[0]


def math_node(t, op, a, b):
    m = t.nodes.new("ShaderNodeMath")
    m.operation = op
    for i, v in enumerate((a, b)):
        if isinstance(v, (int, float)):
            m.inputs[i].default_value = v
        else:
            t.links.new(v, m.inputs[i])
    return m.outputs[0]


def edges(t, radius):
    """1 along the edges of the model, where paint wears off first."""
    bevel = t.nodes.new("ShaderNodeBevel")
    bevel.samples = 8
    bevel.inputs["Radius"].default_value = radius
    geo = t.nodes.new("ShaderNodeNewGeometry")
    dot = t.nodes.new("ShaderNodeVectorMath")
    dot.operation = "DOT_PRODUCT"
    t.links.new(bevel.outputs[0], dot.inputs[0])
    t.links.new(geo.outputs["Normal"], dot.inputs[1])
    return math_node(t, "SUBTRACT", 1.0, dot.outputs["Value"])


def mix(t, fac, a, b):
    m = t.nodes.new("ShaderNodeMix")
    m.data_type = "RGBA"
    t.links.new(fac, m.inputs[0])
    for sock, v in ((m.inputs[6], a), (m.inputs[7], b)):
        if isinstance(v, tuple):
            sock.default_value = (*v, 1)
        else:
            t.links.new(v, sock)
    return m.outputs[2]


def painted(name, color, wear=1.0, rough=0.46, bump=0.25):
    m, t, b = nodes_of(name)
    chips = ramp(t, noise(t, 9, 9, rough=0.72), [(0.47, (0, 0, 0)), (0.56, (1, 1, 1))])
    edge = ramp(t, math_node(t, "MULTIPLY", edges(t, 0.022), 9 * wear), [(0.10, (0, 0, 0)), (0.75, (1, 1, 1))])
    spots = ramp(t, noise(t, 21, 8, rough=0.75), [(0.665, (0, 0, 0)), (0.69, (1, 1, 1))])
    worn = math_node(t, "MAXIMUM", math_node(t, "MULTIPLY", edge, chips), math_node(t, "MULTIPLY", spots, 0.85 * wear))
    grime = ramp(t, noise(t, 2.4, 5), [(0.3, tuple(c * 0.45 for c in color)), (0.72, color)])
    t.links.new(mix(t, worn, grime, (0.42, 0.41, 0.37)), b.inputs["Base Color"])
    t.links.new(worn, b.inputs["Metallic"])
    t.links.new(ramp(t, noise(t, 14, 8), [(0.25, (rough - 0.14,) * 3), (0.75, (rough + 0.2,) * 3)]), b.inputs["Roughness"])
    bp = t.nodes.new("ShaderNodeBump")
    bp.inputs["Strength"].default_value = bump
    bp.inputs["Distance"].default_value = 0.01
    t.links.new(math_node(t, "SUBTRACT", noise(t, 70, 4), math_node(t, "MULTIPLY", worn, 0.5)), bp.inputs["Height"])
    t.links.new(bp.outputs[0], b.inputs["Normal"])
    return m


def plain(name, color, rough=0.5, metal=0.0, emit=None, power=0.0):
    m, t, b = nodes_of(name)
    b.inputs["Base Color"].default_value = (*color, 1)
    b.inputs["Roughness"].default_value = rough
    b.inputs["Metallic"].default_value = metal
    if emit:
        b.inputs["Emission Color"].default_value = (*emit, 1)
        b.inputs["Emission Strength"].default_value = power
    return m


def picture(name, path, power, rough):
    m, t, b = nodes_of(name)
    im = t.nodes.new("ShaderNodeTexImage")
    im.image = bpy.data.images.load(path)
    im.interpolation = "Cubic"
    b.inputs["Base Color"].default_value = (0, 0, 0, 1)
    b.inputs["Roughness"].default_value = rough
    b.inputs["Specular IOR Level"].default_value = 0.22
    t.links.new(im.outputs[0], b.inputs["Emission Color"])
    b.inputs["Emission Strength"].default_value = power
    return m


def hazard(name):
    m, t, b = nodes_of(name)
    co = t.nodes.new("ShaderNodeSeparateXYZ")
    t.links.new(t.nodes.new("ShaderNodeTexCoord").outputs["Object"], co.inputs[0])
    slant = math_node(t, "ADD", co.outputs[0], co.outputs[1])
    band = math_node(t, "GREATER_THAN", math_node(t, "FRACT", math_node(t, "MULTIPLY", slant, 7.0), 0), 0.5)
    chips = ramp(t, noise(t, 17, 9, rough=0.75), [(0.55, (0, 0, 0)), (0.6, (1, 1, 1))])
    t.links.new(mix(t, chips, mix(t, band, (0.012, 0.012, 0.011), (0.72, 0.31, 0.012)), (0.11, 0.105, 0.095)), b.inputs["Base Color"])
    b.inputs["Roughness"].default_value = 0.55
    return m


OLIVE = painted("olive", (0.062, 0.074, 0.040))
STEEL = painted("gunmetal", (0.030, 0.034, 0.033), wear=0.8, rough=0.40)
DARK = painted("dark", (0.013, 0.015, 0.014), wear=0.45, rough=0.5)
RUBBER = plain("rubber", (0.010, 0.010, 0.010), 0.72)
BOLT = plain("bolt", (0.30, 0.29, 0.26), 0.34, 1.0)
KEY = plain("key", (0.016, 0.018, 0.017), 0.42)
GLOW = plain("glow", (0, 0, 0), 0.5, emit=GREEN, power=6)
BACKLIGHT = plain("backlight", (0, 0, 0), 0.5, emit=GREEN, power=0.55)
LETTER = plain("letter", (0, 0, 0), 0.5, emit=(0.55, 0.78, 0.38), power=1.1)
AMBER = plain("amber", (0, 0, 0), 0.5, emit=(1.0, 0.33, 0.03), power=9)
STRIPES = hazard("hazard")


# ---------------------------------------------------------------- shapes
def plate(name, loops, depth, mat, bevel=0.012, parent=None, at=(0, 0, 0), segments=3):
    """A flat outline (with holes) made thick. Outlines are in x, z; it faces -y."""
    cu = bpy.data.curves.new(name, "CURVE")
    cu.dimensions = "2D"
    cu.fill_mode = "BOTH"
    cu.extrude = depth / 2 - bevel
    cu.bevel_depth = bevel
    cu.bevel_resolution = segments
    for pts in loops:
        sp = cu.splines.new("POLY")
        sp.points.add(len(pts) - 1)
        for p, (x, z) in zip(sp.points, pts):
            p.co = (x, z, 0, 1)
        sp.use_cyclic_u = True
    ob = bpy.data.objects.new(name, cu)
    ob.data.materials.append(mat)
    ob.rotation_euler = (math.pi / 2, 0, 0)
    ob.location = at
    ob.parent = parent
    scene.collection.objects.link(ob)
    return ob


def cut(x0, z0, x1, z1, tl=0.0, tr=0.0, br=0.0, bl=0.0):
    pts = []
    for (x, z, c, a, b) in ((x0, z1, tl, (0, -1), (1, 0)), (x1, z1, tr, (-1, 0), (0, -1)),
                            (x1, z0, br, (0, 1), (-1, 0)), (x0, z0, bl, (1, 0), (0, 1))):
        if c:
            pts += [(x + a[0] * c, z + a[1] * c), (x + b[0] * c, z + b[1] * c)]
        else:
            pts.append((x, z))
    return pts


def box(name, size, at, mat, bevel=0.012, parent=None, rot=(0, 0, 0)):
    bpy.ops.mesh.primitive_cube_add(size=1)
    ob = bpy.context.object
    ob.name = name
    ob.scale = size
    bpy.ops.object.transform_apply(location=False, rotation=False)
    ob.location, ob.rotation_euler, ob.parent = at, rot, parent
    ob.data.materials.append(mat)
    if bevel:
        mod = ob.modifiers.new("b", "BEVEL")
        mod.width, mod.segments = bevel, 3
        for p in ob.data.polygons:
            p.use_smooth = True
        ob.modifiers.new("n", "WEIGHTED_NORMAL")
    return ob


def rod(name, a, b, radius, mat, parent=None, verts=32):
    a, b = Vector(a), Vector(b)
    bpy.ops.mesh.primitive_cylinder_add(radius=radius, depth=(b - a).length, vertices=verts)
    ob = bpy.context.object
    ob.name = name
    ob.location = (a + b) / 2
    ob.rotation_mode = "QUATERNION"
    ob.rotation_quaternion = (b - a).to_track_quat("Z", "Y")
    ob.parent = parent
    ob.data.materials.append(mat)
    mod = ob.modifiers.new("b", "BEVEL")
    mod.width, mod.segments = min(0.01, radius * 0.3), 2
    for p in ob.data.polygons:
        p.use_smooth = True
    ob.modifiers.new("n", "WEIGHTED_NORMAL")
    return ob


def letters(text, size, at, mat, parent=None, rot=(0, 0, 0), align="CENTER"):
    cu = bpy.data.curves.new(text, "FONT")
    cu.body, cu.size, cu.align_x, cu.align_y = text, size, align, "CENTER"
    cu.font = bpy.data.fonts.load(FONT, check_existing=True)
    ob = bpy.data.objects.new(text, cu)
    ob.data.materials.append(mat)
    ob.location, ob.rotation_euler, ob.parent = at, rot, parent
    scene.collection.objects.link(ob)
    return ob


def cable(points, radius, mat):
    cu = bpy.data.curves.new("cable", "CURVE")
    cu.dimensions = "3D"
    cu.bevel_depth = radius
    cu.bevel_resolution = 6
    cu.resolution_u = 24
    sp = cu.splines.new("NURBS")
    sp.points.add(len(points) - 1)
    for p, co in zip(sp.points, points):
        p.co = (*co, 1)
    sp.use_endpoint_u = True
    sp.order_u = 4
    ob = bpy.data.objects.new("cable", cu)
    ob.data.materials.append(mat)
    scene.collection.objects.link(ob)


# ---------------------------------------------------------------- the console
W, H = 2.48, 1.52                    # the screen, 1240 x 760
lid = bpy.data.objects.new("lid", None)
scene.collection.objects.link(lid)
lid.location = (0, 0.05, 0.20)
lid.rotation_euler = (math.radians(-11), 0, 0)
cz = 0.27 + H / 2                    # the screen's centre above the hinge

outer = cut(-W/2 - 0.25, 0.02, W/2 + 0.25, 0.27 + H + 0.22, tl=0.20, tr=0.09, br=0.09, bl=0.09)
hole = cut(-W/2, 0.27, W/2, 0.27 + H)
plate("frame", [outer, hole], 0.26, OLIVE, 0.02, lid)
inner = cut(-W/2 - 0.045, 0.225, W/2 + 0.045, 0.27 + H + 0.045, tl=0.05, br=0.05)
plate("gasket", [inner, hole], 0.05, RUBBER, 0.010, lid, (0, -0.135, 0))
plate("back", [cut(-W/2 - 0.16, 0.1, W/2 + 0.16, 0.27 + H + 0.12, 0.16, 0.16, 0.05, 0.05)], 0.16, STEEL, 0.02, lid, (0, 0.17, 0))

bpy.ops.mesh.primitive_plane_add(size=1)
glass = bpy.context.object
glass.scale = (W, H, 1)
glass.rotation_euler = (math.pi / 2, 0, 0)
glass.location = (0, -0.055, cz)
glass.parent = lid
glass.data.materials.append(picture("screen", SCREENS[0], 1.55, 0.16))

for sx in (-1, 1):                   # corner guards, handles, bolts
    for z0, z1 in ((-0.02, 0.36), (0.27 + H - 0.08, 0.27 + H + 0.27)):
        x0, x1 = sx * (W/2 + 0.11), sx * (W/2 + 0.31)
        a, b = min(x0, x1), max(x0, x1)
        top = z1 > 1
        c = {("tl" if sx < 0 else "tr") if top else ("bl" if sx < 0 else "br"): 0.11 if not (top and sx < 0) else 0.21}
        plate("guard", [cut(a, z0, b, z1, **c)], 0.36, RUBBER, 0.03, lid)
        for k in range(3):
            box("rib", (0.205, 0.372, 0.016), (sx * (W/2 + 0.21), 0, z0 + 0.12 + 0.06 * k), RUBBER, 0.006, lid)
    x = sx * (W/2 + 0.40)
    rod("grip", (x, 0, 0.62), (x, 0, 1.44), 0.045, RUBBER, lid)
    for z in (0.60, 1.46):
        rod("arm", (sx * (W/2 + 0.22), 0, z), (x + sx * 0.02, 0, z), 0.038, BOLT, lid)
    for z in (0.52, 0.80, 1.08, 1.36):
        rod("bolt", (sx * (W/2 + 0.175), -0.12, z), (sx * (W/2 + 0.175), -0.142, z), 0.024, BOLT, lid, 6)
for i in range(5):
    x = -0.9 + i * 0.45
    rod("bolt", (x, -0.12, 0.27 + H + 0.125), (x, -0.142, 0.27 + H + 0.125), 0.018, BOLT, lid, 6)
plate("band", [cut(-W/2 + 0.02, 0.085, -W/2 + 0.70, 0.175)], 0.012, STRIPES, 0.002, lid, (0, -0.133, 0))
letters("REBORN   FIELD TERMINAL   Q4-R", 0.075, (-W/2 + 0.78, -0.135, 0.128), LETTER, lid, (math.pi / 2, 0, 0), "LEFT")
for i, m in enumerate((GLOW, GLOW, AMBER)):
    rod("led", (W/2 - 0.36 + i * 0.12, -0.12, 0.13), (W/2 - 0.36 + i * 0.12, -0.145, 0.13), 0.019, m, lid)

# the keyboard deck, with the keys the game uses lit
box("deck", (W + 0.52, 1.30, 0.17), (0, -0.62, 0.085), OLIVE, 0.03)
box("well", (W + 0.14, 0.93, 0.03), (0, -0.60, 0.165), DARK, 0.01)
box("lip", (W + 0.30, 0.10, 0.05), (0, -1.20, 0.165), RUBBER, 0.02)
rod("hinge", (-1.1, 0.03, 0.20), (1.1, 0.03, 0.20), 0.085, STEEL)
ROWS = ["`1234567890-=", "QWERTYUIOP[]\\", "ASDFGHJKL;'", "ZXCVBNM,./"]
unit = 0.176
for row, keys in enumerate(ROWS):
    x = -W/2 + 0.20 + (0, 0.08, 0.13, 0.22)[row]
    y = -0.24 - row * unit
    box("light", (len(keys) * unit - 0.03, unit, 0.004), (x + (len(keys) - 1) * unit / 2, y, 0.181), BACKLIGHT, 0)
    for ch in keys:
        lit = ch in "WASD" or ch in "1234567890"
        box("key", (unit - 0.022, unit - 0.022, 0.075), (x, y, 0.205), KEY, 0.016)
        if lit:
            box("under", (unit - 0.004, unit - 0.004, 0.008), (x, y, 0.182), GLOW, 0)
        letters(ch, 0.085, (x, y, 0.2432), GLOW if ch in "WASD" else LETTER)
        x += unit
box("space", (0.98, unit - 0.022, 0.075), (-0.20, -0.24 - 4 * unit, 0.205), KEY, 0.016)
box("under", (1.0, unit - 0.004, 0.008), (-0.20, -0.24 - 4 * unit, 0.182), GLOW, 0)
box("enter", (0.30, unit - 0.022, 0.075), (W/2 - 0.12, -0.24 - 2 * unit, 0.205), KEY, 0.016)

# ---------------------------------------------------------------- where it stands
m, t, b = nodes_of("bench")          # tread plate: raised lozenges, every other one turned
b.inputs["Metallic"].default_value = 0.9
co = t.nodes.new("ShaderNodeSeparateXYZ")
t.links.new(t.nodes.new("ShaderNodeTexCoord").outputs["Object"], co.inputs[0])
px, py = (math_node(t, "MULTIPLY", co.outputs[i], 6.2) for i in (0, 1))
odd = math_node(t, "MODULO", math_node(t, "ADD", math_node(t, "ADD", math_node(t, "FLOOR", px, 0), math_node(t, "FLOOR", py, 0)), 400), 2)
turn = math_node(t, "SUBTRACT", math_node(t, "MULTIPLY", odd, 2), 1)
fx, fy = (math_node(t, "SUBTRACT", math_node(t, "FRACT", v, 0), 0.5) for v in (px, py))
along = math_node(t, "ADD", fx, math_node(t, "MULTIPLY", turn, fy))
across = math_node(t, "SUBTRACT", fx, math_node(t, "MULTIPLY", turn, fy))
oval = math_node(t, "ADD", math_node(t, "POWER", math_node(t, "DIVIDE", along, 0.56), 2),
                 math_node(t, "POWER", math_node(t, "DIVIDE", across, 0.17), 2))
tread = ramp(t, oval, [(0.35, (1, 1, 1)), (1.0, (0, 0, 0))])
worn = ramp(t, noise(t, 1.7, 8), [(0.3, (0.018, 0.021, 0.021)), (0.7, (0.050, 0.054, 0.052))])
t.links.new(mix(t, tread, worn, (0.095, 0.098, 0.092)), b.inputs["Base Color"])
t.links.new(ramp(t, noise(t, 3.2, 10), [(0.3, (0.24,) * 3), (0.7, (0.50,) * 3)]), b.inputs["Roughness"])
bp = t.nodes.new("ShaderNodeBump")
bp.inputs["Strength"].default_value = 0.8
bp.inputs["Distance"].default_value = 0.014
t.links.new(math_node(t, "ADD", tread, math_node(t, "MULTIPLY", noise(t, 45, 4), 0.12)), bp.inputs["Height"])
t.links.new(bp.outputs[0], b.inputs["Normal"])
box("bench", (16, 5.2, 0.2), (0, 0.3, -0.1), m, 0.03)
box("case", (1.5, 0.9, 0.62), (2.95, 1.15, 0.31), OLIVE, 0.03, None, (0, 0, -0.18))
box("strap", (0.12, 0.93, 0.65), (2.62, 1.21, 0.315), RUBBER, 0.01, None, (0, 0, -0.18))
cable([(-1.2, 0.5, 0.22), (-1.6, 1.3, 0.05), (-2.4, 2.1, 0.05), (-3.6, 2.2, 0.05), (-5.0, 2.5, 0.05), (-8, 2.4, 0.05)], 0.045, RUBBER)
cable([(-1.1, 0.5, 0.28), (-1.5, 1.7, 0.05), (-2.6, 2.4, 0.05), (-3.8, 2.5, 0.05), (-5.6, 2.7, 0.05), (-8, 2.7, 0.05)], 0.028, plain("lead", (0.16, 0.030, 0.008), 0.55))
for x in (-9.0, -4.7, 1.75, 4.6):    # the window's uprights
    box("upright", (0.46, 0.5, 9), (x, 3.4, 3.5), STEEL, 0.05)
    for z in range(9):
        rod("bolt", (x, 3.13, 0.2 + z * 0.55), (x, 3.08, 0.2 + z * 0.55), 0.05, BOLT, None, 6)
box("sill", (20, 0.7, 0.5), (0, 3.3, 0.1), STEEL, 0.06)
box("header", (20, 0.7, 0.6), (0, 3.3, 4.6), STEEL, 0.06)

bpy.ops.mesh.primitive_plane_add(size=1)
view = bpy.context.object
PW = 19.5                            # the eclipse (64 %, 28 % of the picture) stands beside the console
view.scale = (PW, PW / 2, 1)
view.rotation_euler = (math.pi / 2, 0, 0)
view.location = (-0.35 - 0.143 * PW, 16, 0.55 - 0.215 * PW / 2)
view.data.materials.append(picture("panorama", os.path.join(ROOT, "assets", "eclipse.png"), 1.25, 1.0))

for i in range(120):                 # sparks on the draught, clear of the screen
    x, y = rng.uniform(-5.2, 3.6), rng.uniform(-2.2, 3.0)
    if y < 0.4 and x > -1.75:
        continue
    bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=1, radius=rng.uniform(0.003, 0.008), location=(x, y, rng.uniform(0.1, 3.4)))
    bpy.context.object.data.materials.append(AMBER)
    bpy.context.object.scale.z = rng.uniform(1, 1.9)

# ---------------------------------------------------------------- light and camera
def area(name, at, target, size, color, power):
    li = bpy.data.lights.new(name, "AREA")
    li.shape, li.size, li.size_y, li.color, li.energy = "RECTANGLE", size[0], size[1], color, power
    ob = bpy.data.objects.new(name, li)
    ob.location = at
    ob.rotation_euler = (Vector(target) - Vector(at)).to_track_quat("-Z", "Y").to_euler()
    scene.collection.objects.link(ob)


area("fires", (4.6, 4.2, 2.4), (0.4, 0, 0.9), (1.6, 3.0), (1.0, 0.40, 0.11), 420)
area("fires low", (-4.6, 3.6, 1.0), (-0.4, 0, 0.4), (3.0, 0.8), (1.0, 0.46, 0.17), 26)
area("sky", (-3.4, -2.6, 5.4), (0, -0.3, 0.6), (4.0, 2.2), (0.55, 0.76, 0.70), 150)
area("key", (4.8, -3.4, 1.7), (0.6, -0.3, 0.6), (0.8, 1.6), (0.80, 1.0, 0.70), 70)

world = bpy.data.worlds.new("w")
scene.world = world
world.use_nodes = True
for n in world.node_tree.nodes:
    if n.type == "BACKGROUND":
        n.inputs[0].default_value = (0.010, 0.013, 0.011, 1)
        n.inputs[1].default_value = 0.5

cam = bpy.data.cameras.new("cam")
eye = bpy.data.objects.new("cam", cam)
scene.collection.objects.link(eye)
scene.camera = eye
eye.location = (-2.70, -6.85, 2.02)
aim = Vector((-1.20, 0, 0.98))
eye.rotation_euler = (aim - eye.location).to_track_quat("-Z", "Y").to_euler()
cam.lens = 41
cam.dof.use_dof = True
cam.dof.focus_distance = (Vector((0, -0.1, 1.15)) - eye.location).length
cam.dof.aperture_fstop = 2.0
cam.dof.aperture_blades = 7

scene.render.engine = "CYCLES"
prefs = bpy.context.preferences.addons["cycles"].preferences
for kind in ("OPTIX", "CUDA", "HIP", "ONEAPI", "METAL"):
    try:
        prefs.compute_device_type = kind
    except TypeError:
        continue
    prefs.refresh_devices()
    if any(d.type == kind for d in prefs.devices):
        for d in prefs.devices:
            d.use = d.type == kind
        scene.cycles.device = "GPU"
        break
cy = scene.cycles
cy.samples = SAMPLES
cy.use_adaptive_sampling = True
cy.adaptive_threshold = 0.012
cy.use_denoising = True
cy.max_bounces = 8
cy.sample_clamp_indirect = 6
scene.view_settings.view_transform = "AgX"
scene.view_settings.look = "AgX - Medium High Contrast"
scene.view_settings.exposure = 0.35
scene.render.resolution_x, scene.render.resolution_y = WIDTH, WIDTH // 2
scene.render.resolution_percentage = 100
scene.render.image_settings.file_format = "PNG"
scene.render.use_persistent_data = True     # only the screen changes between pictures

os.makedirs(OUT, exist_ok=True)
bpy.context.view_layer.update()
corners = [world_to_camera_view(scene, eye, glass.matrix_world @ Vector(c))
           for c in ((-0.5, 0.5, 0), (0.5, 0.5, 0), (0.5, -0.5, 0), (-0.5, -0.5, 0))]
with open(os.path.join(OUT, "screen.json"), "w", encoding="utf-8") as f:
    json.dump([[round(c.x, 5), round(1 - c.y, 5)] for c in corners], f)
image = next(n for n in glass.data.materials[0].node_tree.nodes if n.type == "TEX_IMAGE")
for path in SCREENS:
    image.image = bpy.data.images.load(path, check_existing=True)
    scene.render.filepath = os.path.join(OUT, os.path.basename(path))
    bpy.ops.render.render(write_still=True)
    print("TERMINAL", scene.render.filepath)
