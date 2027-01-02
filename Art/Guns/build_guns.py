# Builds the guns and their optional parts in Blender, bakes their textures, renders previews and exports files for Unreal.
# The body is a skeletal mesh with one bone per mount point. Every swappable part is its own static mesh
# with its origin on that mount point, so any part made for a mount fits without offsets.
# Run: blender -b --factory-startup -P Art/Guns/build_guns.py -- <rifle|pistol|shotgun|sniper|smg|marksman|parts|extras|extras2|extras3> <preview folder> [texture size, default 4096]
# Units are cm in Unreal's gun space: +Y is forward, +Z is up, -X is the right side, the origin is in the gripping hand.

import math
import os
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector

ARGS = sys.argv[sys.argv.index("--") + 1:]
NAME, OUT = ARGS[:2]
SIZE = int(ARGS[2]) if len(ARGS) > 2 else 4096
TITLE = NAME.capitalize()
HERE = os.path.dirname(os.path.abspath(__file__))

# colour, roughness, metallic, worn edge colour, worn roughness, how much of the edges is worn (0 to 1), grain depth in cm
MATERIALS = {
    "Steel": ((0.030, 0.032, 0.037), 0.40, 1.0, (0.33, 0.33, 0.34), 0.28, 0.45, 0.0006),
    "Barrel": ((0.030, 0.032, 0.037), 0.42, 1.0, (0.33, 0.33, 0.34), 0.30, 0.0, 0.0006),
    "Receiver": ((0.046, 0.049, 0.054), 0.56, 1.0, (0.33, 0.33, 0.34), 0.30, 0.50, 0.0015),
    "Bare": ((0.42, 0.42, 0.43), 0.27, 1.0, (0.55, 0.55, 0.56), 0.20, 0.3, 0.0004),
    "Wood": ((0.105, 0.036, 0.013), 0.46, 0.0, (0.19, 0.085, 0.036), 0.60, 0.40, 0.006),
    "Polymer": ((0.020, 0.020, 0.022), 0.70, 0.0, (0.045, 0.045, 0.047), 0.45, 0.45, 0.003),
    "Checker": ((0.018, 0.018, 0.020), 0.76, 0.0, (0.040, 0.040, 0.042), 0.50, 0.30, 0.002),
    "Rubber": ((0.014, 0.014, 0.014), 0.90, 0.0, (0.028, 0.028, 0.028), 0.80, 0.20, 0.003),
    "Brass": ((0.60, 0.38, 0.13), 0.26, 1.0, (0.75, 0.52, 0.22), 0.20, 0.2, 0.0003),
    "Olive": ((0.060, 0.066, 0.034), 0.66, 0.0, (0.125, 0.130, 0.080), 0.50, 0.40, 0.003),
    "Sand": ((0.235, 0.165, 0.090), 0.66, 0.0, (0.330, 0.250, 0.155), 0.50, 0.40, 0.003),
    "Amber": ((0.125, 0.030, 0.010), 0.36, 0.0, (0.190, 0.062, 0.024), 0.50, 0.30, 0.002),
    "Shell": ((0.300, 0.018, 0.012), 0.42, 0.0, (0.380, 0.050, 0.040), 0.50, 0.25, 0.001),
    "Glass": ((0.010, 0.022, 0.045), 0.06, 0.0, (0.010, 0.022, 0.045), 0.06, 0.0, 0.0),
    "Mark": ((0.60, 0.60, 0.56), 0.60, 0.0, (0.60, 0.60, 0.56), 0.60, 0.0, 0.0),
}

bpy.ops.wm.read_factory_settings(use_empty=True)
scene = bpy.context.scene
scene.unit_settings.system = "METRIC"
scene.unit_settings.scale_length = 0.01  # one unit is one cm, so Unreal gets bones at scale 1
for name in MATERIALS:
    bpy.data.materials.new(name)
PARTS = []
PART = "Body"  # the part that new shapes are added to


def part(name):
    global PART
    PART = name


# --- Shapes ---

def add(bm, mat, bone, bevel, segments=2):
    """Turns a bmesh in gun space into a bevelled object. Blender is right handed, so Y flips."""
    bmesh.ops.transform(bm, matrix=Matrix.Scale(-1, 4, Vector((0, 1, 0))), verts=bm.verts)
    bmesh.ops.recalc_face_normals(bm, faces=bm.faces)
    mesh = bpy.data.meshes.new("part")
    bm.to_mesh(mesh)
    bm.free()
    mesh.materials.append(bpy.data.materials[mat])
    for p in mesh.polygons:
        p.use_smooth = True
    ob = bpy.data.objects.new("part", mesh)
    scene.collection.objects.link(ob)
    ob.vertex_groups.new(name=bone).add(range(len(mesh.vertices)), 1.0, "REPLACE")
    if bevel:
        mod = ob.modifiers.new("Bevel", "BEVEL")
        mod.width, mod.segments, mod.angle_limit = bevel, segments, math.radians(35)
        mod.harden_normals = True
    ob["part"] = PART
    PARTS.append(ob)
    return ob


def cut(target, *cutters):
    """Cuts shapes out of the target before its edges are bevelled."""
    for cutter in cutters:
        PARTS.remove(cutter)
        cutter.modifiers.clear()
        cutter.data.materials.clear()
        cutter.data.materials.append(target.data.materials[0])
    bpy.ops.object.select_all(action="DESELECT")
    for cutter in cutters:
        cutter.select_set(True)
    bpy.context.view_layer.objects.active = cutters[0]
    if len(cutters) > 1:
        bpy.ops.object.join()
    mod = target.modifiers.new("Cut", "BOOLEAN")
    mod.object, mod.operation, mod.solver, mod.use_self = cutters[0], "DIFFERENCE", "EXACT", True
    bpy.ops.object.select_all(action="DESELECT")
    target.select_set(True)
    bpy.context.view_layer.objects.active = target
    target.modifiers.move(len(target.modifiers) - 1, 0)
    bpy.ops.object.modifier_apply(modifier="Cut")
    bpy.data.objects.remove(cutters[0])
    for p in target.data.polygons:
        p.use_smooth = True
    return target


def prism(points, width, mat, bone="Root", bevel=0.12, x=0.0, top_width=None, segments=2):
    """Side profile as (y, z) points, extruded across X. top_width narrows the upper edge."""
    bm = bmesh.new()
    zs = [p[1] for p in points]
    lo, hi = min(zs), max(zs)
    sides = []
    for s in (-1, 1):
        ring = []
        for y, z in points:
            w = width if top_width is None else width + (top_width - width) * (z - lo) / (hi - lo)
            ring.append(bm.verts.new((x + s * w / 2, y, z)))
        sides.append(ring)
    bm.faces.new(sides[0])
    bm.faces.new(sides[1])
    n = len(points)
    for i in range(n):
        j = (i + 1) % n
        bm.faces.new((sides[0][i], sides[0][j], sides[1][j], sides[1][i]))
    return add(bm, mat, bone, bevel, segments)


def bar(section, y0, y1, mat, bone="Root", bevel=0.1, segments=2):
    """Cross section as (x, z) points, extruded along Y."""
    bm = bmesh.new()
    rings = [[bm.verts.new((x, y, z)) for x, z in section] for y in (y0, y1)]
    bm.faces.new(rings[0])
    bm.faces.new(rings[1])
    for i in range(len(section)):
        j = (i + 1) % len(section)
        bm.faces.new((rings[0][i], rings[0][j], rings[1][j], rings[1][i]))
    return add(bm, mat, bone, bevel, segments)


def box(y0, y1, z0, z1, width, mat, **kw):
    return prism([(y0, z0), (y1, z0), (y1, z1), (y0, z1)], width, mat, **kw)


def lathe(profile, z, mat, x=0.0, sides=40, bone="Root", bevel=0.05):
    """Spins (y, radius) points around an axis along Y."""
    bm = bmesh.new()
    rings = [[bm.verts.new((x + r * math.cos(a), y, z + r * math.sin(a)))
              for a in (2 * math.pi * k / sides for k in range(sides))] for y, r in profile]
    for a, b in zip(rings, rings[1:]):
        for k in range(sides):
            bm.faces.new((a[k], a[(k + 1) % sides], b[(k + 1) % sides], b[k]))
    bm.faces.new(rings[0])
    bm.faces.new(rings[-1])
    return add(bm, mat, bone, bevel)


def tube(y0, y1, z, r, mat, bore=0.0, **kw):
    """Cylinder along Y. bore makes it hollow at the front."""
    return lathe([(y0, r), (y1, r)] + ([(y1, bore), (y1 - 3, bore)] if bore else []), z, mat, **kw)


def pin(y, z, r, width, mat="Steel", bone="Root", x=0.0, slot=False, bevel=0.04, sides=24):
    """Short cylinder across X: pins, rivets and screws."""
    ob = prism([(y + r * math.cos(a), z + r * math.sin(a)) for a in (2 * math.pi * k / sides for k in range(sides))],
               width, mat, bone, bevel, x)
    if slot:
        edge = width / 2
        cut(ob, *(box(y - r * 1.2, y + r * 1.2, z - r * 0.16, z + r * 0.16, 0.12, mat, x=x + s * edge, bevel=0) for s in (-1, 1)))
    return ob


def guard(points, thick, width, mat):
    """Strip that follows a line of (y, z) points, for the trigger guard."""
    ends = [points[0], *points, points[-1]]
    points = [tuple(0.5 * (2 * b + (c - a) * t + (2 * a - 5 * b + 4 * c - d) * t ** 2 + (3 * b - a - 3 * c + d) * t ** 3)
                    for a, b, c, d in zip(*ends[i:i + 4]))
              for i in range(len(points) - 1) for t in (0, 0.25, 0.5, 0.75)] + [points[-1]]  # a smooth curve through the points
    left, right = [], []
    for i, p in enumerate(points):
        a, b = Vector(points[max(0, i - 1)]), Vector(points[min(len(points) - 1, i + 1)])
        d = (b - a).normalized()
        left.append((p[0] - d.y * thick / 2, p[1] + d.x * thick / 2))
        right.append((p[0] + d.y * thick / 2, p[1] - d.x * thick / 2))
    return prism(left + right[::-1], width, mat, bevel=thick * 0.25)


def ring(y, z, x, radius, wire, mat):
    """Sling loop standing in the Y-Z plane."""
    bm = bmesh.new()
    loops = []
    for i in range(28):
        a = 2 * math.pi * i / 28
        loops.append([bm.verts.new((x + wire * math.sin(b), y + (radius + wire * math.cos(b)) * math.cos(a),
                                    z + (radius + wire * math.cos(b)) * math.sin(a))) for b in (2 * math.pi * k / 10 for k in range(10))])
    for i in range(28):
        for k in range(10):
            a, b = loops[i], loops[(i + 1) % 28]
            bm.faces.new((a[k], a[(k + 1) % 10], b[(k + 1) % 10], b[k]))
    return add(bm, mat, "Root", 0)


def dome(half, z0, z1, n=22):
    """Rounded cover as a cross section: straight sides that turn into an arch."""
    return [(half, z0)] + [(half * math.cos(a), z0 + (z1 - z0) * (0.25 + 0.75 * math.sin(a)))
                           for a in (math.pi * k / n for k in range(n + 1))] + [(-half, z0)]


def text(string, y, z, size, x, mat="Mark"):
    """Marking on the right side (-X), read from the right."""
    curve = bpy.data.curves.new("text", "FONT")
    curve.body, curve.size, curve.extrude, curve.resolution_u = string, size, 0.008, 2
    ob = bpy.data.objects.new("text", curve)
    scene.collection.objects.link(ob)
    ob.rotation_euler, ob.location = (math.pi / 2, 0, -math.pi / 2), (x, -y, z)
    bpy.ops.object.select_all(action="DESELECT")
    ob.select_set(True)
    bpy.context.view_layer.objects.active = ob
    bpy.ops.object.convert(target="MESH")
    ob = bpy.context.object
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    ob.data.materials.clear()
    ob.data.materials.append(bpy.data.materials[mat])
    ob.vertex_groups.new(name="Root").add(range(len(ob.data.vertices)), 1.0, "REPLACE")
    ob["part"] = PART
    PARTS.append(ob)


def cartridge(y, z, length, r, x=0.0):
    """Loaded round pointing forward."""
    lathe([(y, r * 0.9), (y + 0.08, r), (y + 0.14, r * 0.85), (y + 0.24, r), (y + length * 0.66, r * 0.95), (y + length * 0.72, r * 0.8)], z, "Brass", x, 24)
    lathe([(y + length * 0.7, r * 0.78), (y + length * 0.82, r * 0.72), (y + length * 0.94, r * 0.4), (y + length, r * 0.08)], z, "Brass", x, 24, bevel=0)


# --- Guns ---

# Where each mount point is, as (y, z)
MOUNTS = {
    "Rifle": {"Stock": (-7, 8), "Grip": (0, 5.3), "Magazine": (10.6, 5.5), "Handguard": (20.3, 9.2), "Muzzle": (59.5, 9.2),
              "Optic": (6, 12.7), "Underbarrel": (29, 5.5)},
    "Pistol": {"Grip": (0, 6.3), "Magazine": (-1.3, 6), "Muzzle": (13.2, 9.9), "Optic": (-2, 11.15), "Underbarrel": (10.2, 6.6)},
    "Shotgun": {"Stock": (-7, 8), "Handguard": (32, 6.7), "Magazine": (17, 6.7), "Muzzle": (58, 9.6), "Optic": (5, 11.7)},
    "Sniper": {"Stock": (-7, 8), "Bolt": (-3.5, 9.4), "Magazine": (11.4, 5), "Muzzle": (72, 9.4), "Optic": (5, 11.6), "Underbarrel": (42, 5.6)},
    "Smg": {"Stock": (-7, 8), "Grip": (0, 5.2), "Magazine": (11.2, 5), "Handguard": (17, 9.2), "Muzzle": (42, 9.2), "Optic": (5, 11.7)},
    "Marksman": {"Stock": (-7, 8), "Grip": (0, 5.2), "Magazine": (11.2, 5), "Handguard": (20, 9.2), "Muzzle": (64, 9.2), "Optic": (5, 11.9)},
}


def rifle_magazine(length):
    # Curved magazine with pressed ribs, a floor plate and a round on top. Length 1 holds 30 rounds
    def arc(t, off):
        a = math.radians(4 + 44 * t)
        y, z = 10.6 + 24 * (1 - math.cos(a)), 6.4 - 17.5 * t
        return y + off * math.cos(a), z + off * math.sin(a)
    steps = 20
    span_points = [i / steps for i in range(steps + 1)]
    end = length - 1
    prism([arc(length * t, -3.1) for t in span_points] + [arc(length * t, 3.1) for t in reversed(span_points)], 2.3, "Steel", bevel=0.25, segments=3)
    for off in (-1.7, -0.1, 1.5):
        rib = [0.16 + (0.76 + end) * t for t in span_points]
        prism([arc(t, off - 0.36) for t in rib] + [arc(t, off + 0.36) for t in reversed(rib)], 2.58, "Steel", bevel=0.13, segments=3)
    for t in (0.3, 0.45, 0.6, 0.75, 0.9, 1.05):
        if t < length - 0.2:
            prism([arc(t, 2.2), arc(t, 3.18), arc(t + 0.05, 3.18), arc(t + 0.05, 2.2)], 2.42, "Steel", bevel=0.06)
    prism([arc(0.985 + end, -3.4), arc(0.985 + end, 3.4), arc(1.03 + end, 3.4), arc(1.03 + end, -3.4)], 2.75, "Steel", bevel=0.12, segments=3)
    prism([arc(1.02 + end, -1.0), arc(1.02 + end, 1.0), arc(1.045 + end, 1.0), arc(1.045 + end, -1.0)], 1.0, "Bare", bevel=0.05)
    for s in (-1, 1):
        box(7.8, 12.6, 6.1, 6.9, 0.22, "Steel", x=s * 0.95, bevel=0.05)
    cartridge(7.9, 6.75, 5.4, 0.52)


def pistol_magazine(extra):
    # extra is how many cm it sticks out below the grip
    body = prism([(-3.9, 6.0), (1.3, 6.0), (-0.95, -4.2), (-5.3, -4.2)], 1.8, "Steel", bevel=0.14, segments=3)
    cut(body, *(pin(-1.9 + (z - 3) * 0.2, z, 0.16, 4, sides=14) for z in (3.6, 2.2, 0.8, -0.6, -2.0)))
    for s in (-1, 1):
        box(-3.4, 0.6, 5.8, 6.5, 0.18, "Steel", x=s * 0.72, bevel=0.04)
    cartridge(-3.5, 6.35, 4.0, 0.47)
    y = -0.18 * extra  # follows the rake of the grip
    if extra:
        # A polymer sleeve under the grip, with two grooves to pull on
        prism([(-5.85, -4.1), (-0.4, -4.1), (-0.4 + y, -4.15 - extra), (-5.85 + y, -4.15 - extra)], 2.45, "Polymer", bevel=0.25, segments=3)
        for z in (0.35, 0.65):
            prism([(-5.95 + y * z, -4.0 - extra * z), (-0.3 + y * z, -4.0 - extra * z), (-0.36 + y * z, -4.3 - extra * z), (-6.0 + y * z, -4.3 - extra * z)], 2.55, "Polymer", bevel=0.08)
    prism([(-6.05 + y, -4.1 - extra), (-0.2 + y, -4.1 - extra), (-0.25 + y, -4.55 - extra), (-0.6 + y, -4.9 - extra), (-5.9 + y, -4.9 - extra)], 2.7, "Polymer", bevel=0.16, segments=3)


def suppressor(y0, y1, z, r, bore_r, thread_r):
    # Plain can with a knurled mount ring and a few wrench flats, so it reads as machined and not as a pipe
    lathe([(y0, thread_r), (y0 + 0.5, thread_r + 0.3), (y0 + 1.0, r), (y1 - 0.5, r), (y1, r - 0.35), (y1, bore_r), (y1 - 3, bore_r)], z, "Receiver", sides=56, bevel=0.08)
    for i in range(18):
        a = 2 * math.pi * i / 18
        tube(y0 + 1.3, y0 + 2.7, z + r * math.sin(a), 0.13, "Steel", x=r * math.cos(a), sides=10)
    for y in (y0 + 3.3, y1 - 1.5):
        lathe([(y, r), (y, r + 0.07), (y + 0.5, r + 0.07), (y + 0.5, r)], z, "Steel", sides=56, bevel=0.03)


def reflex(y0, y1, base, z, half_w, half_h, mat="Receiver"):
    """Red dot sight: a frame around an open window at height z. The game draws the dot. base is the underside of its body."""
    t = 0.24  # frame thickness
    bottom, top = z - half_h, z + half_h
    frame = bar([(-half_w - t, bottom - 0.5), (half_w + t, bottom - 0.5), (half_w + t, top - 0.25), (half_w - 0.15, top + t), (-half_w + 0.15, top + t), (-half_w - t, top - 0.25)],
                y1 - 1.1, y1, mat, bevel=0.07, segments=3)
    cut(frame, bar([(-half_w, bottom), (half_w, bottom), (half_w, top - 0.35), (half_w - 0.3, top), (-half_w + 0.3, top), (-half_w, top - 0.35)], y1 - 3, y1 + 2, mat, bevel=0))
    # Body behind the window, with the emitter, buttons and a screw on each side
    box(y0, y1, base, bottom - 0.05, 2 * (half_w + t), mat, bevel=0.1, segments=3)
    box(y0 + 0.35, y0 + 0.8, bottom - 0.1, bottom + 0.08, 0.7, "Bare", bevel=0.04)
    mid = (base + bottom) / 2
    for s in (-1, 1):
        pin(y0 + 0.9, mid, 0.2, 0.3, "Rubber", x=s * (half_w + t), bevel=0.05)
        pin(y0 + 1.6, mid, 0.2, 0.3, "Rubber", x=s * (half_w + t), bevel=0.05)


def turn(ob, axis, degrees, y, z):
    """Turns a shape around an axis ("X" or "Y") through (y, z)."""
    centre = Matrix.Translation(Vector((0, -y, z)))
    ob.data.transform(centre @ Matrix.Rotation(math.radians(degrees), 4, axis) @ centre.inverted())
    return ob


def rail(y0, y1, z):
    """Cross-slotted mounting rail. z is its underside, the top is 0.9 higher."""
    bar([(-0.8, z), (0.8, z), (0.8, z + 0.35), (1.05, z + 0.6), (-1.05, z + 0.6), (-0.8, z + 0.35)], y0, y1, "Receiver", bevel=0.04)
    for i in range(int((y1 - y0 - 0.2) / 1.0)):
        y = y0 + 0.2 + i
        bar([(-1.05, z + 0.55), (1.05, z + 0.55), (1.05, z + 0.72), (0.85, z + 0.9), (-0.85, z + 0.9), (-1.05, z + 0.72)], y, y + 0.55, "Receiver", bevel=0.04)


def trigger(z):
    # The trigger, its guard and the front strap. z is the underside of the gun
    guard([(7.0, z), (6.95, z - 1.8), (6.7, z - 2.8), (6.1, z - 3.35), (5.2, z - 3.5), (3.2, z - 3.5), (2.3, z - 3.25), (1.75, z - 2.6), (1.5, z - 1.6), (1.4, z)], 0.3, 1.5, "Steel")
    prism([(3.5, z + 0.2), (4.5, z + 0.2), (4.45, z - 0.7), (4.6, z - 1.6), (5.0, z - 2.3), (5.15, z - 2.75), (4.8, z - 2.85), (4.3, z - 2.4), (3.9, z - 1.7), (3.65, z - 0.8)],
          0.75, "Steel", "Trigger", 0.13, segments=3)


def scope(y0, y1, base, z, tube_r, front_r, rear_r, turrets):
    """Magnified scope along y0 to y1 at height z, clamped to a rail whose top is at base."""
    lathe([(y0, rear_r - 0.25), (y0 + 0.4, rear_r), (y0 + 3.4, rear_r), (y0 + 4.6, tube_r), (y1 - 6.0, tube_r), (y1 - 4.0, front_r), (y1 - 0.3, front_r), (y1, front_r - 0.1)], z, "Receiver", sides=56, bevel=0.06)
    for i in range(20):  # grip on the eyepiece ring
        a = 2 * math.pi * i / 20
        tube(y0 + 2.0, y0 + 3.2, z + rear_r * math.sin(a), 0.1, "Steel", x=rear_r * math.cos(a), sides=8, bevel=0)
    for y, r, side in ((y0, rear_r - 0.35, -1), (y1, front_r - 0.3, 1)):
        rim = lathe([(y - 0.1, r + 0.2), (y + 0.25, r + 0.2)] if side > 0 else [(y - 0.25, r + 0.2), (y + 0.1, r + 0.2)], z, "Steel", sides=56, bevel=0.04)
        cut(rim, lathe([(y - 1, r), (y + 1, r)], z, "Steel", sides=56, bevel=0))
        lathe([(y - 0.02, r), (y + 0.02, r)], z, "Glass", sides=56, bevel=0)
    # Turrets on the top and the right, on a block around the tube
    box(turrets - 1.3, turrets + 1.3, z - tube_r * 0.8, z + tube_r + 0.25, 2 * tube_r + 0.5, "Receiver", bevel=0.25, segments=3)
    pin(turrets, z, 0.85, 1.2, "Steel", x=-tube_r - 0.7, bevel=0.1, sides=32)
    turn(pin(turrets, z + tube_r + 0.7, 0.85, 1.2, "Steel", bevel=0.1, sides=32), "Y", 90, turrets, z + tube_r + 0.7)
    for y in (y0 + 6.2, y1 - 7.6):
        lathe([(y, tube_r + 0.35), (y + 1.5, tube_r + 0.35)], z, "Steel", sides=48, bevel=0.06)
        box(y, y + 1.5, base - 0.55, z - tube_r + 0.3, 2.3, "Steel", bevel=0.1)
        for s in (-1, 1):
            box(y + 0.2, y + 1.3, z - 0.35, z + 0.35, 0.5, "Steel", x=s * (tube_r + 0.45), bevel=0.08)
            pin(y + 0.75, base - 0.2, 0.28, 0.25, "Bare", x=s * 1.2, slot=True)


def rifle():
    # Long-stroke piston rifle, 92 cm long, 41 cm barrel. Signature: thumbhole wooden stock and a raked muzzle brake.
    bore = 9.2
    # Receiver with a real ejection port, magazine dimples and rivets
    receiver = prism([(-7, 5.2), (20, 5.2), (20, 10.6), (-7, 10.6)], 3.3, "Receiver", bevel=0.14, segments=3)
    cut(receiver, box(4.6, 13.6, 9.35, 10.9, 1.2, "Steel", x=-1.65, bevel=0),
        *(prism([(8.2, 6.3), (12.8, 6.3), (13.3, 6.8), (13.3, 7.9), (12.8, 8.4), (8.2, 8.4), (7.7, 7.9), (7.7, 6.8)], 0.16, "Steel", x=s * 1.65, bevel=0) for s in (-1, 1)),
        *(box(-6.0, 3.0, 5.75, 5.95, 0.1, "Steel", x=s * 1.65, bevel=0) for s in (-1, 1)))
    for y, z, r in ((3.2, 6.9, 0.26), (6.2, 6.9, 0.26), (-5.9, 9.0, 0.3), (-5.9, 7.0, 0.3), (18.9, 6.2, 0.3), (18.9, 8.0, 0.3), (17.2, 6.2, 0.3), (15.6, 9.0, 0.26)):
        pin(y, z, r, 3.46, "Steel", bevel=0.07)
    pin(-1.9, 9.55, 0.5, 3.6, "Steel")
    text("UPLINK LU-R1  CAL 7.6", -5.1, 6.15, 0.62, -1.655)
    # Dust cover: arched, ribbed, with the recoil spring button at the back
    bar(dome(1.6, 10.55, 12.6), -6.6, 16.4, "Steel", bevel=0.22, segments=3)
    for y in (-3.2, 0.6, 4.4, 8.2, 12.0):
        bar(dome(1.66, 10.8, 12.78), y, y + 1.0, "Steel", bevel=0.16, segments=3)
    box(-7.25, -6.3, 11.0, 11.9, 1.0, "Bare", bevel=0.12)
    # Bolt carrier, charging handle and selector on the right
    box(4.4, 13.8, 9.45, 10.75, 0.9, "Bare", bone="Bolt", x=-1.1, bevel=0.08)
    box(5.2, 8.2, 9.75, 10.35, 0.12, "Steel", bone="Bolt", x=-1.56, bevel=0.03)
    prism([(11.3, 9.9), (12.9, 9.9), (12.9, 10.9), (11.7, 10.9)], 1.1, "Steel", "Bolt", 0.14, x=-2.0, segments=3)
    knob = prism([(12.1 + 0.46 * math.cos(a), 10.4 + 0.46 * math.sin(a)) for a in (2 * math.pi * k / 28 for k in range(28))], 1.7, "Steel", "Bolt", 0.16, -3.05, segments=3)
    prism([(-2.6, 9.0), (-1.2, 9.0), (4.4, 9.1), (5.0, 8.6), (5.4, 8.7), (5.0, 9.5), (4.2, 9.8), (-1.2, 10.05), (-2.6, 9.9)], 0.16, "Steel", x=-1.76, bevel=0.05)
    prism([(4.5, 8.7), (5.3, 8.7), (5.3, 9.5), (4.5, 9.5)], 0.55, "Steel", x=-2.0, bevel=0.1)
    # Rear sight: block, ramp, leaf with range slider and notch
    block = prism([(16.2, 9.8), (23, 9.8), (23, 12.4), (21.5, 13.2), (16.8, 13.2), (16.2, 12.6)], 3.0, "Steel", bevel=0.13, segments=3)
    cut(block, *(box(17.6, 21.0, 10.5, 11.9, 0.16, "Steel", x=s * 1.5, bevel=0) for s in (-1, 1)))
    pin(22.2, 11.3, 0.28, 3.1, slot=True)
    leaf = prism([(17, 13.1), (22.3, 13.1), (22.3, 13.35), (17.6, 14.0), (17, 14.0)], 1.7, "Steel", bevel=0.05)
    cut(leaf, *(box(18.1 + i * 0.5, 18.25 + i * 0.5, 13.2, 14.2, 0.3, "Steel", x=s * 0.85, bevel=0) for i in range(7) for s in (-1, 1)))
    box(19.3, 20.2, 13.2, 13.95, 2.1, "Steel", bevel=0.08)
    box(16.9, 17.5, 13.8, 14.35, 2.2, "Steel", bevel=0.05)
    for s in (-1, 1):
        box(16.9, 17.5, 14.3, 14.95, 0.78, "Steel", x=s * 0.71, bevel=0.04)
    # Barrel, gas tube, gas block, cleaning rod. They run on under the handguard, so it can be swapped
    lathe([(20, 1.05), (24, 1.05), (25, 0.85), (52, 0.82), (59.9, 0.78)], bore, "Steel", sides=48)
    lathe([(20, 0.85), (37.5, 0.85), (37.8, 1.0), (38.6, 1.0), (38.9, 0.8), (43.5, 0.8)], 11.7, "Steel", sides=40)
    gas = prism([(41, 8.0), (45, 8.0), (45, 10.4), (43.4, 12.75), (41, 12.75)], 2.2, "Steel", bevel=0.18, segments=3)
    cut(gas, *(pin(41.9 + i * 0.75, 11.8, 0.2, 3, sides=16) for i in range(2)), box(42.2, 44.0, 8.6, 9.8, 0.2, "Steel", x=1.1, bevel=0), box(42.2, 44.0, 8.6, 9.8, 0.2, "Steel", x=-1.1, bevel=0))
    pin(44.2, 10.0, 0.2, 2.3)
    lathe([(37, 0.24), (57.2, 0.24), (57.4, 0.34), (58.3, 0.34), (58.4, 0.2)], 7.6, "Steel", sides=16)
    ring(42.2, 7.35, 0.0, 0.62, 0.15, "Steel")
    # Front sight: base, guarded post. The post tip is the aiming point at z 14.6
    front = prism([(52, 8.0), (56.4, 8.0), (56.4, 10.2), (55.4, 12.4), (53.0, 12.4), (52, 10.2)], 2.0, "Steel", bevel=0.16, segments=3)
    cut(front, prism([(53.3, 10.6), (55.1, 10.6), (54.7, 11.7), (53.7, 11.7)], 3, "Steel", bevel=0))
    for y in (52.9, 55.5):
        pin(y, 8.5, 0.16, 2.1)
    lathe([(53.85, 0.36), (54.55, 0.36)], 12.6, "Steel", sides=20)
    box(54.0, 54.4, 12.2, 14.6, 0.4, "Steel", bevel=0.03)
    for s in (-1, 1):
        prism([(53.0, 12.2), (55.4, 12.2), (55.1, 14.2), (54.7, 14.8), (54.2, 14.98), (53.7, 14.8), (53.3, 14.2)], 0.3, "Steel", x=s * 1.0, bevel=0.07)
    # Trigger group and magazine catch
    guard([(7.0, 5.2), (6.95, 3.4), (6.7, 2.4), (6.1, 1.85), (5.2, 1.7), (3.2, 1.7), (2.3, 1.95), (1.75, 2.6), (1.5, 3.6), (1.4, 5.2)], 0.28, 1.5, "Steel")
    box(6.4, 8.0, 4.95, 5.25, 1.8, "Steel", bevel=0.06)
    for s in (-1, 1):
        pin(7.5, 4.95, 0.01, 0.01, x=s * 0.5) if False else None
    prism([(7.1, 5.0), (7.7, 5.0), (7.5, 3.6), (7.9, 2.6), (7.5, 2.5), (7.0, 3.6)], 1.1, "Steel", bevel=0.1)
    prism([(3.5, 5.4), (4.5, 5.4), (4.45, 4.5), (4.6, 3.6), (5.0, 2.9), (5.15, 2.45), (4.8, 2.35), (4.3, 2.8), (3.9, 3.5), (3.65, 4.4)], 0.75, "Steel", "Trigger", 0.13, segments=3)

    part("Handguard")
    lower = prism([(20.3, 6.0), (23, 5.3), (35.5, 5.9), (36.3, 6.5), (36.3, 9.9), (20.3, 9.9)], 4.1, "Wood", bevel=0.5, segments=4)
    cut(lower, *(prism([(23.5, 7.6), (24.0, 7.2), (33.4, 7.5), (33.9, 7.9), (33.4, 8.3), (24.0, 8.2)], 0.3, "Wood", x=s * 2.05, bevel=0) for s in (-1, 1)))
    upper = bar(dome(1.45, 10.0, 12.9), 23.2, 35.8, "Wood", bevel=0.18, segments=3)
    cut(upper, *(box(y - 0.9, y + 0.9, 11.0, 11.55, 0.9, "Wood", x=s * 1.5, bevel=0) for y in (25.2, 28.1, 31.0, 33.9) for s in (-1, 1)))
    bar(dome(1.5, 9.95, 12.95), 22.6, 23.3, "Steel", bevel=0.08)
    box(20.1, 20.7, 5.8, 9.9, 3.9, "Steel", bevel=0.12)
    retainer = box(36.2, 37.6, 5.9, 12.6, 3.3, "Steel", bevel=0.25, segments=3)
    cut(retainer, *(box(36.5, 37.3, 8.0, 10.4, 0.3, "Steel", x=s * 1.65, bevel=0) for s in (-1, 1)))
    prism([(36.4, 10.9), (37.4, 10.9), (37.4, 11.6), (36.4, 11.6)], 0.4, "Steel", x=-1.8, bevel=0.1)

    part("Muzzle")
    # Raked brake with side ports
    brake = lathe([(58.5, 1.1), (58.9, 1.25), (65.5, 1.25), (65.5, 0.5), (59, 0.5)], bore, "Steel", sides=56, bevel=0.07)
    cut(brake, *(box(y, y + 0.85, bore - 0.55, bore + 0.75, 4, "Steel", bevel=0) for y in (60.7, 62.3, 63.9)))
    for i in range(8):
        a = 2 * math.pi * i / 8
        tube(59.1, 60.1, bore + 1.2 * math.sin(a), 0.13, "Steel", x=1.2 * math.cos(a), sides=10)
    rake = prism([(65.2, 7.98), (67.4, 7.98), (65.2, 10.2)], 1.6, "Steel", bevel=0.1)
    cut(rake, lathe([(64, 0.52), (69, 0.52)], bore, "Steel", sides=32, bevel=0))

    part("Magazine")
    rifle_magazine(1.0)

    part("Grip")
    prism([(-2.9, 5.3), (1.7, 5.3), (1.55, 4.2), (1.0, 2.4), (-0.1, -1.5), (-1.5, -6.4), (-2.2, -6.8), (-5.0, -5.9), (-5.5, -5.3), (-4.6, -2.0), (-3.5, 1.4), (-3.1, 3.4)],
          2.9, "Polymer", bevel=0.55, segments=4)
    for s in (-1, 1):
        prism([(-2.5, 2.9), (0.4, 2.9), (-0.35, 0.2), (-1.9, -5.0), (-4.4, -4.3), (-3.3, -0.4)], 0.12, "Checker", x=s * 1.45, bevel=0.05)

    part("Stock")
    # Thumbhole stock: two arms and a butt, with a ribbed rubber pad and a sling loop
    prism([(-6.6, 6.0), (-6.6, 10.3), (-14, 10.0), (-27, 9.6), (-27, 6.4), (-15, 7.0)], 3.0, "Wood", bevel=0.55, segments=4)
    prism([(-6.6, 5.4), (-6.6, 7.0), (-9.5, 6.4), (-20, 1.4), (-27, -1.2), (-27, -3.8), (-20, -1.6), (-9, 4.0)], 2.8, "Wood", bevel=0.5, segments=4)
    prism([(-20.5, 8.5), (-26.9, 9.0), (-26.9, -2.6), (-22.0, -0.8)], 2.9, "Wood", bevel=0.5, segments=4)
    box(-7.4, -6.5, 5.6, 10.45, 3.15, "Steel", bevel=0.12)
    pad = box(-28.1, -26.8, -4.0, 9.8, 3.1, "Rubber", bevel=0.3, segments=3)
    cut(pad, *(box(-27.7, -27.45, -4.5, 10.2, 0.3, "Rubber", x=s * 1.55, bevel=0) for s in (-1, 1)),
        *(box(-28.3, -27.95, z, z + 0.3, 4, "Rubber", bevel=0) for z in (-2.5, -1.3, -0.1, 1.1, 2.3, 3.5, 4.7, 5.9, 7.1, 8.3)))
    pin(-24.6, 7.9, 0.42, 3.0, "Steel", slot=True)
    pin(-9.5, 8.4, 0.36, 3.1, "Steel", slot=True)
    box(-24.4, -22.6, -2.85, -2.35, 1.1, "Steel", bevel=0.1)
    ring(-23.5, -3.3, 0.0, 0.7, 0.16, "Steel")

    bones = {"Trigger": (4.0, 5.2), "Bolt": (9, 10.4)}
    return bones, MOUNTS["Rifle"], (0, 17, 14.6), 24


def pistol():
    # Service pistol, 18.6 cm long. Signature: slanted windows through the front of the slide.
    bore = 9.9
    # Slide with chamfered top edges, cut serrations, windows and ejection port. The barrel shows through them
    slide = bar([(-1.27, 8.35), (1.27, 8.35), (1.27, 10.45), (0.82, 11.15), (-0.82, 11.15), (-1.27, 10.45)], -5.2, 13.2, "Steel", "Slide", 0.055)
    cuts = []
    for s in (-1, 1):
        for i in range(7):
            y = -4.6 + i * 0.5
            cuts.append(prism([(y, 8.75), (y + 0.22, 8.75), (y + 0.55, 10.5), (y + 0.33, 10.5)], 0.2, "Steel", x=s * 1.27, bevel=0))
        for i in range(3):
            y = 7.6 + i * 1.35
            cuts.append(prism([(y, 9.1), (y + 0.75, 9.1), (y + 1.1, 10.25), (y + 0.35, 10.25)], 0.9, "Steel", x=s * 1.27, bevel=0))
    cuts.append(bar([(-1.6, 9.55), (0.1, 9.55), (0.1, 11.5), (-1.6, 11.5)], 1.5, 5.0, "Steel", bevel=0))
    cuts.append(lathe([(12.2, 0.74), (14, 0.74)], bore, "Steel", bevel=0))
    cut(slide, *cuts)
    box(-5.28, -5.1, 8.7, 10.6, 1.5, "Polymer", bone="Slide", bevel=0.05)
    bar([(-0.35, 11.1), (0.35, 11.1), (0.3, 11.2), (-0.3, 11.2)], -3.4, 10.6, "Steel", "Slide", 0.02)
    box(-0.2, 1.4, 9.8, 10.08, 0.12, "Bare", bone="Slide", x=-1.26, bevel=0.03)
    text("UPLINK LU-P1  CAL 9", -0.1, 8.62, 0.48, -1.275)
    # Barrel, hood and recoil spring rod
    bar([(-1.14, 9.62), (-0.1, 9.62), (-0.1, 11.06), (-0.78, 11.06), (-1.14, 10.45)], 1.6, 4.9, "Bare", bevel=0.05)
    tube(3, 13.5, bore, 0.68, "Bare", bore=0.46, sides=48)
    lathe([(12.6, 0.34), (13.3, 0.34), (13.3, 0.16), (12.8, 0.16)], 8.85, "Bare", bone="Slide", sides=28)
    # Sights
    bar([(-1.0, 11.1), (1.0, 11.1), (0.85, 11.75), (0.28, 11.75), (0.28, 11.42), (-0.28, 11.42), (-0.28, 11.75), (-0.85, 11.75)],
        -4.6, -3.9, "Steel", "Slide", 0.03)
    for s in (-1, 1):
        tube(-4.63, -4.55, 11.52, 0.1, "Mark", sides=20, x=s * 0.55, bone="Slide", bevel=0)
    prism([(11.3, 11.1), (12.5, 11.1), (12.1, 11.72), (11.5, 11.72)], 0.3, "Steel", "Slide", 0.03)
    tube(11.42, 11.55, 11.52, 0.1, "Mark", sides=20, bone="Slide", bevel=0)
    # Frame: beavertail, dust cover with a cut rail, trigger guard
    frame = prism([(-6.0, 7.75), (-5.5, 8.45), (12.5, 8.45), (12.7, 8.1), (12.5, 6.75), (7.9, 6.55), (2.6, 6.2), (-4.3, 6.2), (-5.0, 7.2)], 2.5, "Polymer", bevel=0.12, segments=3)
    cut(frame, *(box(y, y + 0.5, 6.2, 7.0, 4, "Polymer", bevel=0) for y in (9.0, 10.2, 11.4)),
        *(box(8.3, 13, 7.15, 7.45, 0.3, "Polymer", x=s * 1.25, bevel=0) for s in (-1, 1)))
    guard([(7.7, 6.7), (7.8, 5.2), (7.65, 4.3), (7.2, 3.75), (6.4, 3.52), (4.4, 3.5), (3.5, 3.65), (2.8, 4.1), (2.3, 4.8), (2.05, 5.6), (2.0, 6.5)], 0.5, 1.25, "Polymer")
    for i in range(4):
        box(7.95, 8.1, 4.5 + i * 0.35, 4.68 + i * 0.35, 1.0, "Polymer", bevel=0.03)
    # Controls: trigger with safety blade, slide stop, takedown lever, magazine button, pins
    prism([(3.6, 6.4), (4.6, 6.4), (4.45, 5.6), (4.5, 4.8), (4.85, 4.2), (4.75, 3.98), (4.35, 4.05), (3.95, 4.6), (3.7, 5.5)], 0.72, "Steel", "Trigger", 0.12, segments=3)
    prism([(4.3, 5.9), (4.62, 5.9), (4.6, 4.9), (4.9, 4.35), (4.5, 4.4)], 0.22, "Bare", "Trigger", 0.04)
    prism([(-0.9, 7.85), (1.0, 7.75), (2.6, 7.75), (2.6, 8.1), (0.2, 8.2), (-0.9, 8.3)], 0.22, "Steel", x=1.32, bevel=0.06)
    for i in range(3):
        box(-0.75 + i * 0.28, -0.63 + i * 0.28, 7.95, 8.25, 0.1, "Steel", x=1.45, bevel=0.02)
    box(5.2, 6.3, 7.35, 7.75, 2.72, "Steel", bevel=0.08)
    pin(1.2, 6.95, 0.32, 2.8, "Steel", bevel=0.08)
    for y, z in ((3.1, 7.2), (-2.6, 7.3), (4.6, 6.95)):
        pin(y, z, 0.2, 2.54)

    part("Grip")
    # Raked grip with a palm swell, finger shelf and checkered panels
    grip = prism([(2.55, 6.35), (2.2, 5.0), (1.75, 3.6), (1.35, 2.2), (0.95, 0.8), (0.5, -0.8), (0.05, -2.4), (-0.3, -4.0),
                  (-5.9, -4.0), (-5.65, -2.6), (-5.35, -1.0), (-5.0, 0.6), (-4.6, 2.2), (-4.25, 3.6), (-4.1, 4.8), (-4.4, 6.35)], 2.85, "Polymer", bevel=0.5, segments=4)
    for s in (-1, 1):
        prism([(-3.35, 3.9), (0.9, 3.9), (0.45, 2.2), (-0.35, -0.8), (-0.95, -3.1), (-4.95, -3.1), (-4.55, -0.9), (-3.85, 1.9)], 0.14, "Checker", x=s * 1.42, bevel=0.05)
    for i in range(9):
        z = 3.2 - i * 0.72
        box(1.62 + (z - 3.2) * 0.27 - 0.12, 1.62 + (z - 3.2) * 0.27 + 0.1, z - 0.3, z, 1.7, "Polymer", bevel=0.05)
        y = -4.36 + (z - 3.2) * 0.235
        box(y - 0.1, y + 0.12, z - 0.3, z, 1.7, "Polymer", bevel=0.05)

    part("Magazine")
    pistol_magazine(0)

    bones = {"Trigger": (4.1, 6.2), "Slide": (0, bore)}
    return bones, MOUNTS["Pistol"], (0, -4.25, 11.72), 32


def shotgun_stock(points, width=3.0):
    # The grip and everything behind it are one piece
    prism([(-6.8, 5.2), (1.9, 5.2), (1.5, 3.4), (0.6, 0.6), (-0.6, -3.4), (-1.6, -5.6), (-2.6, -6.0), (-5.0, -5.2), (-5.6, -4.4), (-5.2, -2.0), (-5.4, 0.6), *points], width, "Polymer", bevel=0.55, segments=4)
    for s in (-1, 1):
        prism([(-2.5, 2.9), (0.2, 2.9), (-0.55, 0.2), (-1.9, -4.4), (-4.4, -3.8), (-3.9, -0.4)], 0.14, "Checker", x=s * width / 2, bevel=0.05)


def shotgun_magazine(y1):
    # Tube under the barrel with a knurled cap
    lathe([(17, 1.25), (y1, 1.25)], 6.7, "Steel", sides=48)
    lathe([(y1 - 0.2, 1.42), (y1 + 2.0, 1.42), (y1 + 2.5, 1.0), (y1 + 2.9, 0.95)], 6.7, "Receiver", sides=48, bevel=0.07)
    for i in range(16):
        a = 2 * math.pi * i / 16
        tube(y1 + 0.2, y1 + 1.7, 6.7 + 1.42 * math.sin(a), 0.11, "Steel", x=1.42 * math.cos(a), sides=8, bevel=0.03)


def shotgun_pump():
    # Ribbed pump on the magazine tube, with the bars that reach into the receiver
    section = [(-2.05, 5.7), (-1.5, 4.55), (1.5, 4.55), (2.05, 5.7), (2.05, 7.7), (1.6, 8.35), (-1.6, 8.35), (-2.05, 7.7)]
    pump = bar(section, 25.2, 39.4, "Polymer", bevel=0.13, segments=3)
    cut(pump, *(box(y, y + 0.55, 4, 4.95, 5, "Polymer", bevel=0) for y in [26.8 + i * 1.3 for i in range(9)]),
        *(box(y, y + 0.55, 4, 7.6, 0.5, "Polymer", x=s * 2.1, bevel=0) for y in [26.8 + i * 1.3 for i in range(9)] for s in (-1, 1)))
    for s in (-1, 1):
        box(16.2, 25.6, 6.3, 7.1, 0.22, "Steel", x=s * 1.45, bevel=0.05)


def shotgun():
    # Pump shotgun, 88 cm long, 41 cm barrel. Signature: slotted heat shield, ghost ring sight and red shells on the left side.
    bore = 9.6
    receiver = prism([(-7, 5.3), (-6.4, 5.0), (17, 5.0), (17.3, 5.6), (17.3, 11.0), (-4.6, 11.0), (-7, 9.9)], 3.5, "Receiver", bevel=0.35, segments=4)
    cut(receiver, prism([(4.6, 8.6), (12.6, 8.6), (13.2, 9.1), (13.2, 10.2), (4.6, 10.2)], 1.4, "Steel", x=-1.75, bevel=0),
        box(6.8, 15.6, 4.4, 5.7, 2.2, "Steel", bevel=0),
        *(box(-5.6, 2.6, 5.75, 5.95, 0.1, "Steel", x=s * 1.75, bevel=0) for s in (-1, 1)))
    box(4.7, 13.0, 8.75, 10.05, 1.1, "Bare", x=-0.95, bevel=0.1)
    box(5.4, 8.2, 9.2, 9.6, 0.12, "Steel", x=-1.52, bevel=0.03)
    prism([(7.0, 5.75), (15.4, 5.75), (15.4, 5.35), (8.0, 5.15)], 1.9, "Steel", bevel=0.08)
    for y, z, r in ((2.6, 6.6, 0.3), (-5.4, 8.6, 0.3), (15.4, 7.2, 0.3), (0.2, 7.4, 0.26)):
        pin(y, z, r, 3.66, "Steel", bevel=0.07, slot=r > 0.28)
    pin(6.4, 5.9, 0.42, 3.9, "Steel", bevel=0.1)  # cross-bolt safety
    text("UPLINK LU-S2  CAL 12", -4.6, 6.25, 0.62, -1.755)
    rail(-1, 12, 10.8)
    # Barrel, its clamp on the magazine tube, and the slotted heat shield
    lathe([(17, 1.3), (19.5, 1.3), (20.5, 1.12), (58, 1.05), (58, 0.92), (54, 0.92)], bore, "Steel", sides=56)
    box(42.0, 43.5, 6.0, 9.9, 1.9, "Steel", bevel=0.25, segments=3)
    lathe([(42.0, 1.55), (43.5, 1.55)], 6.7, "Steel", sides=48, bevel=0.08)
    pin(42.75, 8.15, 0.3, 2.2, "Steel", slot=True)
    shield = bar(dome(1.85, 9.0, 11.55), 19.4, 41.0, "Receiver", bevel=0.14, segments=3)
    slots = [20.8 + i * 2.85 for i in range(7)]
    cut(shield, lathe([(18, 1.4), (42, 1.4)], bore, "Receiver", sides=40, bevel=0), box(18, 42, 8, 9.4, 2.8, "Receiver", bevel=0),
        *(box(y, y + 1.9, 9.95, 10.55, 6, "Receiver", bevel=0) for y in slots), *(box(y, y + 1.9, 10.8, 12, 0.9, "Receiver", bevel=0) for y in slots))
    # Ghost ring at the back, guarded post at the front. Both centre on z 13.3
    for s in (-1, 1):
        prism([(0.9, 11.5), (3.3, 11.5), (2.9, 13.6), (2.4, 14.1), (1.8, 14.1), (1.3, 13.6)], 0.28, "Steel", x=s * 1.15, bevel=0.07)
    box(0.9, 3.3, 11.45, 12.0, 2.5, "Steel", bevel=0.1)
    ghost = lathe([(1.9, 0.72), (2.4, 0.72)], 13.3, "Steel", sides=40, bevel=0.05)
    cut(ghost, lathe([(1, 0.5), (3.5, 0.5)], 13.3, "Steel", sides=40, bevel=0))
    box(1.95, 2.35, 11.8, 12.75, 0.5, "Steel", bevel=0.04)
    prism([(53.0, 10.2), (56.6, 10.2), (55.8, 11.7), (53.8, 11.7)], 1.3, "Steel", bevel=0.15, segments=3)
    prism([(54.2, 11.6), (55.4, 11.6), (55.0, 13.3), (54.6, 13.3)], 0.32, "Steel", bevel=0.04)
    tube(54.5, 54.58, 13.1, 0.15, "Mark", sides=20, bevel=0)
    # Shells in a carrier on the left
    box(2.9, 14.6, 6.9, 9.4, 0.5, "Polymer", x=1.95, bevel=0.1)
    for i in range(5):
        y = 4.05 + i * 2.28
        for shape in (lathe([(y - 3.0, 0.98), (y - 2.75, 0.98), (y - 2.7, 0.9), (y - 1.4, 0.92)], 8.2, "Brass", 2.95, 28),
                      lathe([(y - 1.45, 0.89), (y + 2.9, 0.89), (y + 3.2, 0.7)], 8.2, "Shell", 2.95, 28, bevel=0.08)):
            turn(shape, "X", -90, y, 8.2)
        loop = lathe([(y - 0.9, 1.07), (y + 0.9, 1.07)], 8.2, "Polymer", 2.95, 28, bevel=0.05)
        turn(loop, "X", -90, y, 8.2)
    trigger(5.0)

    part("Handguard")
    shotgun_pump()

    part("Magazine")
    shotgun_magazine(43.9)

    part("Stock")
    shotgun_stock([(-7.0, 2.6), (-10, 3.2), (-16, 1.6), (-28.5, -3.4), (-28.5, 8.6), (-15, 9.3), (-9, 10.2), (-6.8, 10.2)])
    pad = box(-30.0, -28.3, -3.8, 8.9, 3.05, "Rubber", bevel=0.3, segments=3)
    cut(pad, *(box(-30.3, -29.85, z, z + 0.3, 4, "Rubber", bevel=0) for z in [-2.6 + i * 1.2 for i in range(9)]))
    ring(-24.5, -2.5, 0.0, 0.7, 0.16, "Steel")

    return {"Trigger": (4.0, 5.2)}, MOUNTS["Shotgun"], (0, 2.15, 13.3), 24


def sniper_magazine(depth):
    body = prism([(8.3, 6.4), (14.5, 6.4), (14.5, 5.0 - depth), (8.3, 5.4 - depth)], 2.3, "Steel", bevel=0.2, segments=3)
    cut(body, *(box(y, y + 0.5, 5.2 - depth, 4.3, 0.24, "Steel", x=s * 1.15, bevel=0) for y in (9.6, 11.2, 12.8) for s in (-1, 1)))
    prism([(8.1, 5.5 - depth), (14.7, 5.1 - depth), (14.7, 4.6 - depth), (8.1, 5.0 - depth)], 2.6, "Polymer", bevel=0.14, segments=3)
    cartridge(8.6, 6.6, 5.6, 0.55)


def sniper():
    # Bolt-action rifle, 102 cm long, 55 cm barrel. Signature: olive skeleton stock, big scope and a long fluted barrel.
    bore = 9.4
    receiver = lathe([(-7, 1.5), (-6.6, 1.6), (17, 1.6), (17.3, 1.5)], bore, "Receiver", sides=56, bevel=0.06)
    cut(receiver, box(4.4, 12.6, 8.7, 11.2, 1.5, "Steel", x=-1.5, bevel=0), lathe([(-8, 0.84), (12.6, 0.84)], bore, "Steel", sides=32, bevel=0),
        prism([(-5.0, 7.5), (-2.6, 7.5), (-2.6, 10.2), (-5.0, 10.2)], 2.0, "Steel", x=-1.6, bevel=0))
    box(-7, 17, 7.3, 8.5, 2.6, "Receiver", bevel=0.1)
    text("UPLINK LU-B3  CAL 8.6", 5.2, 7.9, 0.5, -1.305)
    rail(-5, 15.5, 10.7)
    barrel = lathe([(17, 1.5), (21, 1.45), (27, 1.15), (70.2, 0.95), (70.3, 0.8), (72, 0.8), (72, 0.42), (68, 0.42)], bore, "Barrel", sides=60)
    cut(barrel, *(lathe([(33, 0.02), (34, 0.2), (65, 0.2), (66, 0.02)], bore + 1.1 * math.sin(a), "Barrel", 1.1 * math.cos(a), 12, bevel=0)
                  for a in [2 * math.pi * (k + 0.5) / 6 for k in range(6)]))
    lathe([(70.4, 0.98), (71.9, 0.98), (72.05, 0.88), (72.05, 0.5)], bore, "Receiver", sides=40, bevel=0.05)
    trigger(5.0)
    box(7.3, 8.1, 3.6, 5.3, 1.2, "Steel", bevel=0.1)
    pin(-1.0, 8.9, 0.3, 3.4, "Steel", bevel=0.08)

    part("Bolt")
    # Turns around the bore, then slides back
    lathe([(-8.8, 0.5), (-8.5, 0.72), (-5.6, 0.78), (12.0, 0.78), (12.3, 0.6)], bore, "Bare", sides=40, bevel=0.05)
    handle = pin(-3.8, bore, 0.38, 3.2, "Steel", x=-2.1, bevel=0.06)
    knob = lathe([(-3.8 + 0.86 * math.sin(a), max(0.03, 0.86 * math.cos(a))) for a in (math.pi * (k / 14 - 0.5) for k in range(15))], bore, "Polymer", x=-4.2, sides=28, bevel=0)
    for ob in (handle, knob):
        turn(ob, "Y", -28, -3.8, bore)

    part("Magazine")
    sniper_magazine(3.2)

    part("Stock")
    body = prism([(47, 8.2), (47.4, 7.4), (46, 5.9), (40, 5.3), (16, 4.8), (7.5, 5.0), (1.8, 5.0), (1.4, 3.2), (0.3, -0.8), (-1.0, -5.4), (-2.2, -6.0), (-5.2, -5.0), (-5.6, -4.2), (-4.8, -1.0),
                  (-4.8, 1.2), (-6.2, 3.0), (-9, 3.2), (-17, 0.4), (-23, -3.2), (-28.5, -3.6), (-28.5, 7.9), (-12, 8.2), (-7.5, 8.2)], 3.7, "Olive", bevel=0.55, segments=4)
    cut(body, prism([(-13.0, 5.9), (-25.4, 5.5), (-25.4, -0.6), (-22.4, -0.5), (-17.2, 2.6)], 6, "Olive", bevel=0), box(8.2, 14.6, 3, 6.6, 2.5, "Olive", bevel=0),
        *(prism([(y, 6.0), (y + 3.0, 6.0), (y + 3.6, 7.2), (y + 0.6, 7.2)], 0.5, "Olive", x=s * 1.85, bevel=0) for y in (21, 26, 31, 36) for s in (-1, 1)))
    for s in (-1, 1):
        prism([(-2.3, 2.9), (0.2, 2.9), (-0.55, 0.2), (-1.9, -4.4), (-4.4, -3.8), (-3.7, -0.4)], 0.14, "Checker", x=s * 1.85, bevel=0.05)
        for y in (-9.5, 18.6):
            pin(y, 6.9, 0.42, 0.2, "Steel", x=s * 1.85, slot=True)
    # Cheek rest on two posts, far enough back for the open bolt
    prism([(-27, 8.5), (-17.6, 8.5), (-17.2, 9.0), (-18.4, 9.9), (-27, 9.7)], 2.7, "Polymer", bevel=0.4, segments=4)
    for y in (-24.5, -20):
        turn(pin(y, 8.0, 0.4, 1.8, "Steel"), "Y", 90, y, 8.0)
    pad = box(-30.2, -28.3, -3.9, 8.2, 3.5, "Rubber", bevel=0.35, segments=3)
    cut(pad, *(box(-30.5, -30.05, z, z + 0.3, 5, "Rubber", bevel=0) for z in [-2.7 + i * 1.2 for i in range(9)]))
    ring(-26, -4.1, 0.0, 0.7, 0.16, "Steel")
    ring(43, 4.9, 0.0, 0.6, 0.15, "Steel")

    part("Optic")
    scope(-8.5, 25.5, 11.6, 14.8, 1.55, 2.75, 2.1, 8.0)

    return {"Trigger": (4.0, 5.2)}, MOUNTS["Sniper"], (0, -8.5, 14.8), 9


def smg_magazine(bottom):
    # Straight stick that leans forward, with a round on top. bottom is the height of its floor plate
    def at(y, z):
        return y + (5 - z) * 0.14, z
    prism([at(9.4, 6.6), at(13.0, 6.6), at(13.0, bottom), at(9.4, bottom)], 2.0, "Amber", bevel=0.25, segments=3)
    prism([at(9.1, bottom + 0.1), at(13.3, bottom + 0.1), at(13.3, bottom - 0.6), at(9.1, bottom - 0.6)], 2.35, "Polymer", bevel=0.14, segments=3)
    for s in (-1, 1):
        for y in (10.0, 11.9):
            prism([at(y, 2.0), at(y + 0.5, 2.0), at(y + 0.5, bottom + 0.8), at(y, bottom + 0.8)], 0.14, "Amber", x=s * 1.0, bevel=0.05)
        box(9.5, 12.5, 6.4, 6.95, 0.2, "Steel", x=s * 0.78, bevel=0.05)
    cartridge(9.5, 6.9, 3.0, 0.47)


def smg_shroud():
    # Round barrel shroud with vents
    bore = 9.2
    shroud = lathe([(16.8, 1.95), (39.4, 1.95), (39.8, 1.7)], bore, "Steel", sides=56, bevel=0.08)
    holes = [turn(pin(y, bore, 0.55, 6, bevel=0), "Y", angle, y, bore) for i in range(7) for y in [20.4 + i * 2.6] for angle in ((0, 90) if i % 2 else (45, -45))]
    cut(shroud, lathe([(16, 1.55), (41, 1.55)], bore, "Steel", sides=48, bevel=0), *holes)


def smg():
    # Submachine gun, 72 cm long, 25 cm barrel. Signature: round vented barrel shroud, wire stock and an amber stick magazine.
    bore = 9.2
    upper = lathe([(-7, 1.7), (-6.7, 1.9), (17, 1.9)], bore, "Receiver", sides=56, bevel=0.08)
    cut(upper, box(6.0, 11.0, 8.9, 10.4, 1.4, "Steel", x=-1.9, bevel=0), box(11.0, 16.0, 9.5, 9.9, 1.4, "Steel", x=-1.9, bevel=0))
    tube(5.5, 15.9, bore, 1.35, "Bare", bone="Bolt", sides=40)
    pin(14.9, 9.7, 0.45, 2.2, "Steel", bone="Bolt", x=-2.3, bevel=0.1)
    lower = prism([(-7, 5.2), (8.4, 5.2), (8.8, 2.6), (14.0, 2.6), (14.2, 5.4), (16.4, 6.2), (16.4, 8.4), (-7, 8.4)], 2.9, "Receiver", bevel=0.2, segments=3)
    cut(lower, *(box(9.6, 13.2, z, z + 0.25, 0.16, "Steel", x=s * 1.45, bevel=0) for z in (3.2, 3.8, 4.4) for s in (-1, 1)),
        *(box(-6.0, 5.0, 5.65, 5.83, 0.1, "Steel", x=s * 1.45, bevel=0) for s in (-1, 1)))
    for y, z, r in ((-5.8, 7.4, 0.3), (2.2, 6.6, 0.26), (6.4, 6.6, 0.26), (15.3, 7.2, 0.3)):
        pin(y, z, r, 3.06, "Steel", bevel=0.06, slot=r > 0.28)
    # Selector on both sides, magazine catch behind the well, and the seam ring at the front of the receiver
    for s in (-1, 1):
        pin(0.4, 7.3, 0.5, 0.35, "Steel", x=s * 1.55, bevel=0.08)
        prism([(0.2, 7.0), (2.3, 7.35), (2.3, 7.75), (0.2, 7.6)], 0.25, "Steel", x=s * 1.68, bevel=0.08)
    prism([(7.4, 5.3), (8.3, 5.3), (8.2, 3.6), (7.8, 3.3)], 1.1, "Steel", bevel=0.12)
    lathe([(15.9, 2.0), (16.7, 2.0)], bore, "Steel", sides=56, bevel=0.07)
    text("UPLINK LU-K4  CAL 9", -5.0, 6.1, 0.6, -1.455)
    rail(-3, 14, 10.8)
    lathe([(16, 0.95), (20, 0.75), (42, 0.72), (42, 0.46), (39, 0.46)], bore, "Barrel", sides=48)
    # Ring at the back, hooded post at the front. Both centre on z 13.3
    box(-1.4, 0.6, 11.5, 12.3, 2.2, "Steel", bevel=0.1)
    box(-0.7, -0.1, 12.2, 12.6, 0.9, "Steel", bevel=0.05)
    ghost = lathe([(-0.7, 1.1), (-0.1, 1.1)], 13.3, "Steel", sides=40, bevel=0.05)
    cut(ghost, lathe([(-2, 0.87), (1, 0.87)], 13.3, "Steel", sides=40, bevel=0))
    prism([(35.6, 10.6), (38.4, 10.6), (37.8, 12.3), (36.2, 12.3)], 1.3, "Steel", bevel=0.15, segments=3)
    box(36.8, 37.2, 12.0, 13.3, 0.3, "Steel", bevel=0.03)
    hood = lathe([(36.3, 1.35), (37.7, 1.35)], 13.3, "Steel", sides=48, bevel=0.06)
    cut(hood, lathe([(35, 1.12), (39, 1.12)], 13.3, "Steel", sides=48, bevel=0))
    trigger(5.2)

    part("Handguard")
    smg_shroud()
    prism([(18, 8.0), (18, 5.4), (20, 4.9), (32.5, 5.1), (34.5, 6.2), (34.5, 8.0)], 3.4, "Polymer", bevel=0.45, segments=4)
    for y in [20.6 + i * 1.5 for i in range(8)]:
        box(y, y + 0.7, 5.5, 7.3, 3.62, "Polymer", bevel=0.14, segments=3)

    part("Magazine")
    smg_magazine(-13.0)

    part("Grip")
    prism([(-3.0, 5.3), (1.5, 5.3), (1.2, 3.6), (0.2, 0.2), (-1.0, -4.6), (-1.7, -5.2), (-5.0, -4.5), (-5.3, -3.8), (-4.3, -0.4), (-3.5, 2.8)], 2.8, "Polymer", bevel=0.55, segments=4)
    for s in (-1, 1):
        prism([(-2.6, 3.0), (0.3, 3.0), (-0.4, 0.2), (-1.6, -3.9), (-4.4, -3.3), (-3.5, -0.4)], 0.14, "Checker", x=s * 1.4, bevel=0.05)

    part("Stock")
    box(-8.3, -6.8, 5.6, 10.9, 3.0, "Steel", bevel=0.25, segments=3)
    for s in (-1, 1):
        tube(-27, -7.5, 10.0, 0.42, "Steel", x=s * 1.1, sides=24)
        prism([(-7.6, 7.0), (-7.6, 6.1), (-10, 5.6), (-27, -1.6), (-27, -0.7), (-10.2, 6.5)], 0.8, "Steel", x=s * 1.1, bevel=0.2, segments=3)
        pin(-7.5, 8.3, 0.45, 0.3, "Steel", x=s * 1.5, slot=True)
    box(-18.4, -17.4, 9.7, 10.3, 2.2, "Steel", bevel=0.1)
    ring(-7.6, 4.9, 0.0, 0.65, 0.16, "Steel")
    prism([(-27.9, 11.0), (-26.5, 11.0), (-25.9, 5.0), (-26.3, -2.6), (-27.7, -2.6), (-27.3, 5.0)], 3.3, "Rubber", bevel=0.35, segments=4)

    return {"Trigger": (4.0, 5.2), "Bolt": (10, bore)}, MOUNTS["Smg"], (0, -0.4, 13.3), 24


def marksman_magazine(bottom):
    prism([(7.9, 6.4), (14.6, 6.4), (15.3, bottom), (8.5, bottom - 0.5)], 2.3, "Steel", bevel=0.25, segments=3)
    for s in (-1, 1):
        for y in (9.3, 11.1, 12.9):
            prism([(y, 3.0), (y + 0.8, 3.0), (y + 1.25, bottom + 0.9), (y + 0.45, bottom + 0.9)], 0.16, "Steel", x=s * 1.15, bevel=0.06)
        box(8.4, 13.6, 6.2, 6.8, 0.2, "Steel", x=s * 0.95, bevel=0.05)
    prism([(8.2, bottom - 0.4), (15.6, bottom + 0.1), (15.7, bottom - 0.6), (8.3, bottom - 1.1)], 2.65, "Polymer", bevel=0.15, segments=3)
    cartridge(8.3, 6.7, 5.8, 0.55)


def marksman_handguard():
    # Long eight-sided tube with slots
    bore = 9.2
    half, low, high = 2.05, 6.6, 11.8
    guard_shape = bar([(-half, low + 1.1), (-1.0, low), (1.0, low), (half, low + 1.1), (half, high - 1.1), (1.0, high), (-1.0, high), (-half, high - 1.1)], 20.1, 46.5, "Sand", bevel=0.15, segments=3)
    cut(guard_shape, lathe([(19, 1.5), (48, 1.5)], bore, "Sand", sides=40, bevel=0),
        *(prism([(y, 8.6), (y + 0.5, 8.1), (y + 3.3, 8.1), (y + 3.8, 8.6), (y + 3.8, 9.8), (y + 3.3, 10.3), (y + 0.5, 10.3), (y, 9.8)], 6, "Sand", bevel=0) for y in (22.2, 27.0, 31.8, 36.6, 41.4)),
        *(box(y, y + 2.6, 6.0, 6.95, 0.7, "Sand", bevel=0) for y in (23.0, 27.8, 32.6, 37.4, 42.2)))
    for y in (21.1, 45.6):
        pin(y, 7.9, 0.34, 4.16, "Steel", slot=True)
    ring(44.9, 6.2, 0.0, 0.6, 0.15, "Steel")


def marksman():
    # Semi-automatic marksman rifle, 97 cm long, 46 cm barrel. Signature: sand coloured furniture, long slotted handguard and a straight stock.
    bore = 9.2
    upper = prism([(-7, 7.9), (20, 7.9), (20, 11.1), (-6.2, 11.1), (-7, 10.4)], 3.1, "Receiver", bevel=0.3, segments=4)
    cut(upper, box(6.2, 12.6, 8.8, 10.3, 1.2, "Steel", x=-1.55, bevel=0))
    box(6.0, 12.8, 8.9, 10.2, 1.0, "Bare", bone="Bolt", x=-0.95, bevel=0.08)
    prism([(-7, 5.2), (7.2, 5.2), (7.4, 3.6), (15.3, 3.6), (15.6, 5.6), (17.5, 6.4), (17.5, 8.1), (-7, 8.1)], 2.8, "Receiver", bevel=0.22, segments=3)
    for y, z in ((-5.9, 7.2), (1.0, 7.5), (6.2, 7.0), (16.3, 7.3)):
        pin(y, z, 0.3, 2.96, "Steel", bevel=0.07, slot=True)
    for s in (-1, 1):
        pin(2.6, 7.0, 0.5, 0.35, "Steel", x=s * 1.5, bevel=0.08)
        prism([(2.4, 6.75), (4.4, 7.0), (4.4, 7.4), (2.4, 7.3)], 0.25, "Steel", x=s * 1.63, bevel=0.08)
    pin(8.4, 6.0, 0.5, 3.1, "Steel", bevel=0.1)
    box(13.4, 14.3, 8.9, 10.2, 0.7, "Steel", x=-1.6, bevel=0.12)  # throws the empty cases forward
    # Charging handle: a bar across the back
    box(-8.0, -6.6, 10.2, 10.8, 1.4, "Steel", bevel=0.12)
    box(-8.0, -7.1, 10.15, 10.85, 4.0, "Steel", bevel=0.18, segments=3)
    text("UPLINK LU-D5  CAL 7.6", -5.0, 6.1, 0.6, -1.405)
    rail(-5.5, 19.5, 11.0)
    lathe([(19, 1.2), (24, 1.1), (50, 0.9), (64.2, 0.8)], bore, "Barrel", sides=56)
    prism([(48.5, 8.1), (52, 8.1), (52, 10.6), (51, 12.2), (48.5, 12.2)], 2.0, "Steel", bevel=0.2, segments=3)
    lathe([(44, 0.5), (49, 0.5)], 11.3, "Steel", sides=32)
    trigger(5.2)

    part("Handguard")
    marksman_handguard()

    part("Muzzle")
    hider = lathe([(63.6, 1.0), (64, 1.2), (69.5, 1.2), (69.5, 0.5), (65, 0.5)], bore, "Steel", sides=48, bevel=0.06)
    cut(hider, *(turn(box(65.6, 68.9, bore - 0.22, bore + 0.22, 4, "Steel", bevel=0), "Y", angle, 67, bore) for angle in (30, 90, 150)))

    part("Magazine")
    marksman_magazine(-4.0)

    part("Grip")
    prism([(-3.0, 5.3), (1.6, 5.3), (1.3, 3.8), (0.2, 0.2), (-1.3, -5.4), (-2.0, -5.9), (-5.2, -5.0), (-5.6, -4.3), (-4.5, -0.6), (-4.0, 2.0), (-4.4, 4.0)], 2.9, "Sand", bevel=0.55, segments=4)
    for s in (-1, 1):
        prism([(-2.7, 2.9), (0.3, 2.9), (-0.5, 0.2), (-1.9, -4.5), (-4.6, -3.8), (-3.7, -0.4)], 0.14, "Checker", x=s * 1.45, bevel=0.05)

    part("Stock")
    tube(-14, -6.8, 9.2, 1.5, "Steel", sides=48)
    body = prism([(-11, 10.9), (-11, 7.2), (-14, 6.2), (-20, 1.0), (-26.5, -2.4), (-26.5, 11.3), (-13, 11.3)], 3.2, "Sand", bevel=0.5, segments=4)
    cut(body, prism([(-16.5, 6.0), (-23.6, 6.0), (-23.6, 1.4), (-20.6, 2.6)], 6, "Sand", bevel=0))
    prism([(-25, 11.2), (-14.5, 11.2), (-15.3, 12.5), (-24.6, 12.5)], 2.6, "Polymer", bevel=0.4, segments=4)
    pad = box(-28, -26.3, -2.8, 11.6, 3.2, "Rubber", bevel=0.35, segments=3)
    cut(pad, *(box(-28.3, -27.85, z, z + 0.3, 4, "Rubber", bevel=0) for z in [-1.6 + i * 1.2 for i in range(11)]))
    for y, z in ((-13.0, 9.2), (-24.6, 8.8)):
        pin(y, z, 0.42, 3.24, "Steel", slot=True)
    ring(-24.2, -1.9, 0.0, 0.65, 0.16, "Steel")

    part("Optic")
    scope(-6.0, 18.0, 11.9, 14.9, 1.4, 2.25, 1.95, 6.8)

    return {"Trigger": (4.0, 5.2), "Bolt": (9, 9.6)}, MOUNTS["Marksman"], (0, -6, 14.9), 10


def raised_dot():
    """Red dot for a rail at z 11.7, high enough to look over a ring sight."""
    base = box(3.6, 8.8, 11.2, 13.4, 2.7, "Receiver", bevel=0.12, segments=3)
    cut(base, prism([(4.9, 12.2), (7.5, 12.2), (7.1, 13.0), (5.3, 13.0)], 4, "Receiver", bevel=0), box(1, 11, 11.0, 11.72, 2.15, "Receiver", bevel=0))
    for s in (-1, 1):
        pin(6.2, 11.75, 0.34, 0.3, "Steel", x=s * 1.4, slot=True)
    reflex(3.8, 8.6, 13.3, 15.3, 1.6, 1.4)


def slim_grip():
    # Skeleton grip: steel frame around an opening
    slim = prism([(-2.7, 5.3), (1.5, 5.3), (1.3, 4.0), (0.5, 1.4), (-0.6, -2.4), (-1.5, -5.2), (-2.0, -5.6), (-4.4, -4.9), (-4.8, -4.4), (-4.0, -1.6), (-3.2, 1.4), (-2.9, 3.4)], 2.1, "Receiver", bevel=0.35, segments=4)
    cut(slim, prism([(-1.8, 2.9), (-0.1, 2.9), (-0.7, 0.6), (-1.8, -3.2), (-3.2, -2.8), (-2.5, 0.0)], 4, "Receiver", bevel=0))
    for s in (-1, 1):
        pin(-0.7, 4.3, 0.34, 0.2, "Steel", x=s * 1.05, slot=True)
    for z in (1.2, 0.0, -1.2, -2.4, -3.6):
        y = 0.45 + (z - 1.4) * 0.29
        box(y - 0.15, y + 0.17, z - 0.35, z + 0.35, 1.5, "Rubber", bevel=0.08)


def target_grip(mat):
    # Wide target grip: palm swell, thumb shelf and a flared hand rest
    prism([(-3.1, 5.3), (1.7, 5.3), (1.6, 4.2), (1.9, 3.0), (1.0, 2.2), (1.2, 0.9), (0.3, 0.0), (0.5, -1.3), (-0.5, -2.2), (-0.3, -3.6), (-1.2, -5.6), (-5.3, -4.6), (-4.8, -1.8), (-4.2, 0.6), (-3.9, 2.6), (-4.5, 4.2)],
          3.1, mat, bevel=0.5, segments=4)
    for s in (-1, 1):
        prism([(-2.7, 3.2), (0.2, 3.2), (-0.5, 0.2), (-1.6, -3.9), (-4.2, -3.3), (-3.4, 0.2)], 0.3, "Checker", x=s * 1.55, bevel=0.1)
    prism([(-6.2, -4.1), (0.5, -5.7), (0.3, -6.7), (-6.1, -5.1)], 4.2, mat, bevel=0.35, segments=4)
    box(-2.9, 1.5, 4.75, 5.3, 3.2, "Steel", bevel=0.1)


def foregrip_clamp():
    # Wraps the bottom of the rifle's handguard
    box(25.6, 31.2, 4.5, 5.75, 3.2, "Steel", bevel=0.15, segments=3)
    for s in (-1, 1):
        prism([(26.0, 4.8), (30.8, 4.8), (30.4, 7.0), (26.4, 7.0)], 0.3, "Steel", x=s * 2.16, bevel=0.08)
        box(26.0, 30.8, 4.6, 5.1, 0.8, "Steel", x=s * 1.9, bevel=0.1)
        for y in (26.9, 29.9):
            pin(y, 5.9, 0.28, 0.2, "Bare", x=s * 2.32, slot=True)


def extra_parts_2():
    """Optional parts for the submachine gun and the marksman rifle, in a third set of textures."""
    part("Smg_Optic_RedDot")
    raised_dot()

    part("Smg_Muzzle_Suppressor")
    suppressor(40.2, 57.0, 9.2, 1.75, 0.48, 0.95)

    part("Smg_Magazine_Extended")
    smg_magazine(-18.5)

    part("Smg_Stock_Short")
    box(-8.0, -6.8, 5.6, 10.9, 3.0, "Steel", bevel=0.3, segments=4)
    ring(-8.5, 8.2, 0.0, 0.65, 0.16, "Steel")

    part("Marksman_Optic_RedDot")
    box(3.6, 8.8, 11.5, 12.6, 2.7, "Receiver", bevel=0.12, segments=3)
    for s in (-1, 1):
        pin(6.2, 12.0, 0.34, 0.3, "Steel", x=s * 1.4, slot=True)
    reflex(3.8, 8.6, 12.5, 14.5, 1.6, 1.4)

    part("Marksman_Muzzle_Suppressor")
    suppressor(63.4, 82.0, 9.2, 1.95, 0.5, 1.05)

    part("Marksman_Muzzle_Brake")
    brake = bar([(-1.6, 8.3), (-1.1, 7.9), (1.1, 7.9), (1.6, 8.3), (1.6, 10.1), (1.1, 10.5), (-1.1, 10.5), (-1.6, 10.1)], 64.0, 70.5, "Steel", bevel=0.1, segments=3)
    cut(brake, lathe([(63, 0.5), (72, 0.5)], 9.2, "Steel", sides=32, bevel=0),
        *(box(y, y + 1.1, 8.5, 9.9, 5, "Steel", bevel=0) for y in (65.2, 67.0, 68.8)))
    lathe([(63.4, 1.0), (63.7, 1.2), (64.3, 1.2)], 9.2, "Steel", sides=40, bevel=0.06)

    part("Marksman_Magazine_Extended")
    marksman_magazine(-7.4)

    return optional_mounts()


def holo(y0, y1, base, z, half_w=1.75, half_h=1.3):
    """Holographic sight: a wide window under a deep hood. The game draws the dot. base is the underside of its body."""
    t, bottom, top = 0.28, z - half_h, z + half_h
    hood = bar([(-half_w - t, bottom - 0.4), (half_w + t, bottom - 0.4), (half_w + t, top - 0.4), (half_w - 0.35, top + t), (-half_w + 0.35, top + t), (-half_w - t, top - 0.4)],
               y1 - 3.4, y1, "Receiver", bevel=0.09, segments=3)
    cut(hood, bar([(-half_w, bottom), (half_w, bottom), (half_w, top - 0.5), (half_w - 0.45, top), (-half_w + 0.45, top), (-half_w, top - 0.5)], y1 - 5, y1 + 1, "Receiver", bevel=0),
        prism([(y1 - 4, bottom + 0.7), (y1 - 2.6, bottom + 0.7), (y1 - 1.7, top + 1), (y1 - 4, top + 1)], 6, "Receiver", bevel=0))  # the back of the hood is swept
    body = box(y0, y1, base, bottom + 0.02, 2 * (half_w + t), "Receiver", bevel=0.16, segments=3)
    cut(body, *(box(y0 + 2.4, y1 - 0.8, (base + bottom) / 2 - 0.12, (base + bottom) / 2 + 0.12, 0.2, "Receiver", x=s * (half_w + t), bevel=0) for s in (-1, 1)))
    for x in (-0.75, 0.75):  # buttons at the back
        tube(y0 - 0.12, y0 + 0.2, (base + bottom) / 2, 0.32, "Rubber", x=x, sides=24, bevel=0.06)
    pin(y1 - 1.0, base + 0.35, 0.3, 2 * (half_w + t) + 0.3, "Steel", slot=True)


def prism_scope(y0, y1, base, z):
    """Short scope with a square body. base is the underside of its foot."""
    box(y0 + 2.2, y1 - 2.0, base, z - 1.2, 2.4, "Receiver", bevel=0.14, segments=3)
    bar([(-1.75, z - 1.1), (-1.1, z - 1.7), (1.1, z - 1.7), (1.75, z - 1.1), (1.75, z + 1.0), (1.0, z + 1.75), (-1.0, z + 1.75), (-1.75, z + 1.0)], y0 + 2.0, y1 - 1.4, "Receiver", bevel=0.14, segments=3)
    for a, b, r, glass in ((y0, y0 + 2.2, 1.6, y0 + 0.3), (y1 - 1.6, y1, 1.75, y1 - 0.5)):
        rim = lathe([(a, r), (b, r)], z, "Steel", sides=56, bevel=0.1)
        cut(rim, lathe([(a - 1, r - 0.3), (b + 1, r - 0.3)], z, "Steel", sides=56, bevel=0))
        lathe([(glass - 0.02, r - 0.28), (glass + 0.02, r - 0.28)], z, "Glass", sides=56, bevel=0)
    mid = (y0 + y1) / 2
    pin(mid, z, 0.7, 0.8, "Steel", x=-2.0, bevel=0.1, sides=32)
    turn(pin(mid, z + 2.0, 0.7, 0.8, "Steel", bevel=0.1, sides=32), "Y", 90, mid, z + 2.0)
    box(mid - 2.2, mid - 1.0, z + 1.6, z + 1.95, 0.9, "Steel", bevel=0.08)
    for s in (-1, 1):
        pin(mid, (base + z - 1.7) / 2, 0.32, 0.3, "Bare", x=s * 1.2, slot=True)


def rail_clamp(z0, z1):
    """Foot of an optic on the rail at z 11.7, high enough to look over a ring sight."""
    base = box(3.4, 9.0, z0, z1, 2.7, "Receiver", bevel=0.12, segments=3)
    cut(base, box(1, 11, z0 - 0.2, 11.72, 2.15, "Receiver", bevel=0))
    for s in (-1, 1):
        pin(6.2, 11.75, 0.34, 0.3, "Steel", x=s * 1.4, slot=True)


def cover_clamp():
    """Clamp over the rifle's dust cover. Its top is at z 14.3."""
    cover = box(1.6, 10.6, 11.6, 13.7, 3.9, "Receiver", bevel=0.14, segments=3)
    cut(cover, bar(dome(1.68, 9.0, 12.72), 0, 12, "Receiver", bevel=0))
    box(2.0, 10.2, 13.6, 14.3, 2.2, "Receiver", bevel=0.1)
    for s in (-1, 1):
        for y in (3.0, 9.2):
            pin(y, 12.7, 0.3, 0.3, "Steel", x=s * 1.95, slot=True)


def vertical_grip(y, top, bottom, mat="Polymer"):
    """Upright foregrip centred on y, with rubber rings."""
    h = top - bottom
    prism([(y - 1.6, top), (y + 1.6, top), (y + 1.35, top - h * 0.16), (y + 1.25, top - h * 0.5), (y + 1.45, bottom + 0.6), (y + 1.1, bottom), (y - 1.1, bottom), (y - 1.45, bottom + 0.6), (y - 1.25, top - h * 0.5), (y - 1.35, top - h * 0.16)],
          2.5, mat, bevel=0.55, segments=5)
    for i in range(5):
        z = top - h * (0.3 + i * 0.1)
        box(y - 1.4, y + 1.4, z - 0.17, z + 0.17, 2.62, "Rubber", bevel=0.14, segments=3)


def extra_parts_3():
    """More sights, grips, stocks and muzzles for every gun, in a fourth set of textures."""
    part("Rifle_Optic_Holo")
    cover_clamp()
    holo(2.6, 9.4, 14.25, 16.9)

    part("Rifle_Optic_Prism")
    cover_clamp()
    prism_scope(0.0, 11.0, 14.2, 16.9)

    part("Rifle_Underbarrel_Stubby")
    foregrip_clamp()
    prism([(26.6, 4.7), (30.3, 4.7), (29.9, 3.4), (29.7, 2.0), (30.1, 0.9), (29.6, 0.4), (27.3, 0.4), (26.8, 0.9), (27.2, 2.0), (27.0, 3.4)], 2.7, "Polymer", bevel=0.55, segments=5)
    for z in (2.9, 2.2, 1.5):
        box(26.95, 29.95, z - 0.17, z + 0.17, 2.82, "Rubber", bevel=0.14, segments=3)

    part("Rifle_Stock_Wire")
    # Folding frame: a hinge block, a steel triangle and a pad
    box(-8.4, -6.5, 5.5, 10.4, 3.1, "Steel", bevel=0.25, segments=3)
    turn(pin(-8.5, 8.0, 0.55, 5.2, "Receiver", bevel=0.1), "Y", 90, -8.5, 8.0)
    frame = prism([(-8.2, 9.9), (-28.0, 9.6), (-28.0, -2.8), (-26.4, -2.8), (-8.2, 6.0)], 1.2, "Steel", bevel=0.22, segments=3)
    cut(frame, prism([(-10.2, 8.8), (-26.6, 8.5), (-26.6, -1.2), (-10.2, 6.5)], 4, "Steel", bevel=0))
    box(-22.0, -12.0, 9.2, 10.5, 2.0, "Polymer", bevel=0.35, segments=4)
    box(-29.0, -27.6, -3.3, 10.1, 2.8, "Rubber", bevel=0.35, segments=4)

    part("Pistol_Grip_Target")
    # The service grip with a longer tang, wide wooden panels and a thumb shelf on the left
    prism([(2.55, 6.35), (2.2, 5.0), (1.75, 3.6), (1.35, 2.2), (0.95, 0.8), (0.5, -0.8), (0.05, -2.4), (-0.3, -4.0),
           (-6.1, -4.0), (-5.9, -2.6), (-5.6, -1.0), (-5.2, 0.6), (-4.8, 2.2), (-4.5, 3.6), (-4.6, 4.8), (-5.2, 6.35)], 2.85, "Polymer", bevel=0.5, segments=4)
    for s in (-1, 1):
        prism([(-3.9, 4.6), (1.2, 4.6), (0.8, 2.2), (0.0, -0.8), (-0.7, -3.5), (-5.5, -3.5), (-5.0, -0.9), (-4.3, 1.9)], 0.8, "Wood", x=s * 1.4, bevel=0.3, segments=4)
        prism([(-3.1, 3.4), (0.4, 3.4), (0.0, 1.8), (-0.7, -0.8), (-1.2, -2.6), (-4.6, -2.6), (-4.2, -0.9), (-3.5, 1.6)], 0.12, "Checker", x=s * 1.8, bevel=0.05)
    prism([(-3.6, 4.5), (1.4, 4.9), (1.4, 5.5), (-3.6, 5.1)], 1.1, "Wood", x=1.7, bevel=0.22, segments=3)

    part("Shotgun_Optic_Holo")
    rail_clamp(11.2, 13.1)
    holo(2.8, 9.4, 13.0, 15.4)

    part("Shotgun_Handguard_Grip")
    shotgun_pump()
    vertical_grip(33.0, 4.9, -3.4)

    part("Shotgun_Muzzle_Brake")
    brake = bar([(-1.75, 8.7), (-1.2, 8.1), (1.2, 8.1), (1.75, 8.7), (1.75, 10.5), (1.2, 11.1), (-1.2, 11.1), (-1.75, 10.5)], 57.2, 65.6, "Receiver", bevel=0.1, segments=3)
    cut(brake, lathe([(56, 1.1), (58.2, 1.1)], 9.6, "Receiver", sides=40, bevel=0), lathe([(58, 0.95), (67, 0.95)], 9.6, "Receiver", sides=40, bevel=0),
        *(prism([(y, 8.9), (y + 1.2, 8.9), (y + 1.7, 10.3), (y + 0.5, 10.3)], 6, "Receiver", bevel=0) for y in (59.0, 61.0, 63.0)),
        *(box(y, y + 0.6, 10.4, 12, 1.2, "Receiver", bevel=0) for y in (59.6, 61.6, 63.6)))

    part("Sniper_Optic_Long")
    scope(-9.5, 30.0, 11.6, 15.2, 1.7, 3.1, 2.25, 8.5)
    shade = lathe([(29.6, 3.1), (36.0, 3.1)], 15.2, "Receiver", sides=56, bevel=0.07)
    cut(shade, lathe([(29, 2.85), (37, 2.85)], 15.2, "Receiver", sides=56, bevel=0))
    for y in (30.2, 34.8):
        ob = lathe([(y, 3.2), (y + 0.7, 3.2)], 15.2, "Steel", sides=56, bevel=0.04)
        cut(ob, lathe([(y - 1, 2.9), (y + 2, 2.9)], 15.2, "Steel", sides=56, bevel=0))

    part("Sniper_Stock_Light")
    # Narrow metal chassis with a plain grip and a skeleton butt. The fore-end keeps its height for the bipod
    body = prism([(47, 8.2), (47.2, 7.2), (46, 5.9), (40, 5.3), (16, 5.0), (-7, 5.0), (-8.6, 6.2), (-8.6, 8.2)], 3.2, "Receiver", bevel=0.3, segments=4)
    cut(body, box(8.2, 14.6, 3, 6.6, 2.5, "Receiver", bevel=0),
        *(prism([(y, 6.1), (y + 3.4, 6.1), (y + 3.9, 7.3), (y + 0.5, 7.3)], 6, "Receiver", bevel=0) for y in (20, 25, 30, 35)))
    prism([(-2.9, 5.3), (1.7, 5.3), (1.3, 3.2), (0.3, -0.8), (-1.0, -5.4), (-1.8, -5.9), (-5.0, -5.0), (-5.4, -4.3), (-4.4, -0.8), (-3.5, 2.4)], 2.8, "Polymer", bevel=0.55, segments=4)
    for s in (-1, 1):
        prism([(-2.5, 2.9), (0.2, 2.9), (-0.55, 0.2), (-1.8, -4.3), (-4.3, -3.7), (-3.5, -0.4)], 0.14, "Checker", x=s * 1.4, bevel=0.05)
        pin(18.0, 6.6, 0.42, 0.2, "Steel", x=s * 1.6, slot=True)
    butt = prism([(-8.0, 8.1), (-28.5, 8.1), (-28.5, -3.4), (-26.4, -3.4), (-8.0, 5.4)], 1.9, "Receiver", bevel=0.3, segments=4)
    cut(butt, prism([(-11.5, 6.6), (-26.6, 6.6), (-26.6, -1.6), (-11.5, 5.4)], 6, "Receiver", bevel=0))
    prism([(-26.5, 7.9), (-17.6, 7.9), (-17.9, 9.3), (-26.5, 9.3)], 2.5, "Polymer", bevel=0.4, segments=4)
    box(-29.8, -28.2, -3.8, 8.5, 3.0, "Rubber", bevel=0.35, segments=4)

    part("Smg_Optic_Holo")
    rail_clamp(11.2, 13.1)
    holo(2.8, 9.4, 13.0, 15.4)

    part("Smg_Optic_Tube")
    # Red dot in an open tube
    rail_clamp(11.2, 13.6)
    shell = lathe([(2.6, 1.85), (3.4, 1.85), (3.8, 1.7), (8.6, 1.7), (9.0, 1.9), (10.2, 1.9)], 15.3, "Receiver", sides=56, bevel=0.07)
    cut(shell, lathe([(1, 1.45), (12, 1.45)], 15.3, "Receiver", sides=56, bevel=0))
    for s in (-1, 1):
        box(5.2, 7.2, 13.3, 13.95, 0.5, "Receiver", x=s * 1.15, bevel=0.1)
    pin(6.2, 15.3, 0.8, 0.9, "Steel", x=-2.0, bevel=0.1, sides=32)
    turn(pin(6.2, 17.2, 0.55, 0.6, "Steel", bevel=0.1, sides=32), "Y", 90, 6.2, 17.2)

    part("Smg_Handguard_Vertical")
    smg_shroud()
    prism([(18, 8.0), (18, 6.2), (19.5, 5.6), (33.0, 5.6), (34.5, 6.4), (34.5, 8.0)], 3.3, "Polymer", bevel=0.4, segments=4)
    vertical_grip(29.5, 6.0, -3.2)

    part("Smg_Muzzle_Compensator")
    comp = lathe([(40.2, 1.0), (40.5, 1.2), (41.5, 1.2), (41.9, 1.45), (47.2, 1.45), (47.6, 1.25)], 9.2, "Steel", sides=56, bevel=0.06)
    cut(comp, lathe([(40, 0.76), (42.1, 0.76)], 9.2, "Steel", sides=32, bevel=0), lathe([(41.5, 0.5), (49, 0.5)], 9.2, "Steel", sides=32, bevel=0),
        *(turn(box(y, y + 0.7, 9.6, 12, 0.8, "Steel", bevel=0), "Y", angle, y, 9.2) for y in (42.7, 44.2, 45.7) for angle in (-60, 0, 60)))

    part("Smg_Magazine_Drum")
    # A short neck into a round drum, with pressed ribs and a winding key
    prism([(9.18, 6.6), (12.78, 6.6), (13.6, 0.8), (10.0, 0.8)], 2.0, "Steel", bevel=0.25, segments=3)
    lathe([(9.6, 5.2), (9.9, 5.5), (14.5, 5.5), (14.8, 5.2)], -3.6, "Steel", sides=72, bevel=0.15)
    for y in (10.6, 13.3):
        lathe([(y, 5.62), (y + 0.5, 5.62)], -3.6, "Steel", sides=72, bevel=0.08)
    for i in range(6):
        a = 2 * math.pi * (i + 0.5) / 6
        tube(9.45, 14.95, -3.6 + 3.7 * math.sin(a), 0.75, "Steel", x=3.7 * math.cos(a), sides=28, bevel=0.1)
    lathe([(14.6, 1.5), (15.3, 1.3)], -3.6, "Receiver", sides=40, bevel=0.1)
    box(15.1, 15.9, -3.9, -3.3, 2.2, "Bare", bevel=0.12)
    for s in (-1, 1):
        box(9.5, 12.5, 6.4, 6.95, 0.2, "Steel", x=s * 0.78, bevel=0.05)
    cartridge(9.5, 6.9, 3.0, 0.47)

    part("Smg_Grip_Slim")
    slim_grip()

    part("Marksman_Optic_Prism")
    prism_scope(0.0, 11.0, 11.6, 14.7)

    part("Marksman_Optic_Long")
    scope(-7.0, 23.0, 11.9, 15.4, 1.5, 2.7, 2.05, 7.5)

    part("Marksman_Handguard_Angled")
    marksman_handguard()
    wedge = prism([(26.5, 6.9), (38.5, 6.9), (38.2, 5.9), (35.0, 4.5), (30.5, 2.0), (28.8, 1.6), (27.4, 2.6)], 2.5, "Polymer", bevel=0.5, segments=4)
    cut(wedge, *(box(y, y + 0.35, 4.0, 5.6, 0.4, "Polymer", x=s * 1.25, bevel=0) for y in (28.6, 29.8, 31.0, 32.2) for s in (-1, 1)))

    part("Marksman_Grip_Target")
    target_grip("Sand")

    part("Marksman_Stock_Light")
    # Bare tube with a skeleton butt
    tube(-27, -6.8, 9.2, 1.45, "Steel", sides=48)
    body = prism([(-12.5, 7.9), (-15.0, 7.9), (-27, 7.9), (-27, -2.6), (-24.6, -2.6), (-12.5, 6.3)], 1.9, "Sand", bevel=0.35, segments=4)
    cut(body, prism([(-16.5, 6.6), (-25.0, 6.6), (-25.0, -0.6), (-16.5, 5.2)], 6, "Sand", bevel=0))
    lathe([(-26.5, 1.75), (-13.5, 1.75)], 9.2, "Sand", sides=48, bevel=0.2)
    box(-28.4, -26.6, -3.0, 11.3, 2.9, "Rubber", bevel=0.35, segments=4)

    return optional_mounts()


def extra_parts():
    """More optional parts, in their own set of textures so the first set stays as it is."""
    part("Rifle_Optic_Scope")
    # The red dot's clamp over the dust cover, with a short scope
    cover = box(1.6, 10.6, 11.6, 13.7, 3.9, "Receiver", bevel=0.14, segments=3)
    cut(cover, bar(dome(1.68, 9.0, 12.72), 0, 12, "Receiver", bevel=0))
    box(2.0, 10.2, 13.6, 14.3, 2.2, "Receiver", bevel=0.1)
    for s in (-1, 1):
        for y in (3.0, 9.2):
            pin(y, 12.7, 0.3, 0.3, "Steel", x=s * 1.95, slot=True)
    scope(-3.0, 16.5, 14.3, 16.8, 1.35, 2.0, 1.85, 6.2)

    part("Rifle_Underbarrel_Angled")
    box(24.4, 34.0, 4.6, 5.75, 3.2, "Steel", bevel=0.15, segments=3)
    for s in (-1, 1):
        prism([(25.0, 4.8), (33.4, 4.8), (33.0, 7.0), (25.4, 7.0)], 0.3, "Steel", x=s * 2.16, bevel=0.08)
        box(25.0, 33.4, 4.7, 5.1, 0.8, "Steel", x=s * 1.9, bevel=0.1)
        for y in (26.3, 32.1):
            pin(y, 5.9, 0.28, 0.2, "Bare", x=s * 2.32, slot=True)
    wedge = prism([(24.6, 4.8), (33.8, 4.8), (33.6, 3.9), (31.0, 2.6), (27.4, 0.2), (26.0, -0.2), (25.1, 0.5)], 2.5, "Polymer", bevel=0.5, segments=4)
    cut(wedge, *(box(y, y + 0.35, 2.4, 4.0, 0.4, "Polymer", x=s * 1.25, bevel=0) for y in (26.6, 27.8, 29.0, 30.2) for s in (-1, 1)))

    part("Pistol_Muzzle_Compensator")
    comp = bar([(-1.27, 8.5), (1.27, 8.5), (1.27, 10.45), (0.82, 11.15), (-0.82, 11.15), (-1.27, 10.45)], 13.35, 17.4, "Receiver", bevel=0.08, segments=3)
    cut(comp, lathe([(12, 0.55), (19, 0.55)], 9.9, "Receiver", sides=32, bevel=0), lathe([(12, 0.76), (14.2, 0.76)], 9.9, "Receiver", sides=32, bevel=0),
        *(box(y, y + 0.55, 10.2, 12, 1.1, "Receiver", bevel=0) for y in (14.6, 15.9)),
        *(prism([(y, 9.2), (y + 0.6, 9.2), (y + 0.9, 10.2), (y + 0.3, 10.2)], 5, "Receiver", bevel=0) for y in (14.5, 15.8)))

    part("Pistol_Underbarrel_Weight")
    weight = prism([(8.15, 6.75), (13.0, 6.75), (13.0, 5.4), (12.4, 4.9), (8.6, 4.9), (8.15, 5.3)], 2.3, "Bare", bevel=0.2, segments=3)
    cut(weight, *(box(8.9, 12.3, z, z + 0.2, 0.2, "Bare", x=s * 1.15, bevel=0) for z in (5.4, 5.9) for s in (-1, 1)))
    pin(10.5, 6.5, 0.24, 2.6, "Steel", slot=True)

    part("Shotgun_Optic_RedDot")
    raised_dot()

    part("Shotgun_Muzzle_Choke")
    choke = lathe([(56.9, 1.2), (57.2, 1.42), (62.2, 1.42), (64.6, 1.18), (64.8, 1.1)], 9.6, "Receiver", sides=56, bevel=0.07)
    cut(choke, lathe([(56, 1.1), (58.2, 1.1)], 9.6, "Receiver", sides=40, bevel=0), lathe([(58, 0.78), (66, 0.78)], 9.6, "Receiver", sides=40, bevel=0),
        *(lathe([(59.6, 0.2), (62.0, 0.2)], 9.6 + 1.5 * math.sin(a), "Receiver", 1.5 * math.cos(a), 12, bevel=0) for a in (2 * math.pi * k / 10 for k in range(10))))

    part("Shotgun_Magazine_Extended")
    shotgun_magazine(53.6)

    part("Shotgun_Stock_Short")
    shotgun_stock([(-6.4, 2.6), (-7.7, 4.6), (-8.3, 7.2), (-8.1, 9.3), (-7.5, 10.2), (-6.8, 10.2)])
    ring(-8.9, 6.6, 0.0, 0.65, 0.16, "Steel")

    part("Sniper_Optic_Short")
    scope(-5.0, 15.5, 11.6, 14.2, 1.4, 1.95, 1.9, 5.8)

    part("Sniper_Muzzle_Suppressor")
    suppressor(70.5, 91.0, 9.4, 2.0, 0.5, 1.1)

    part("Sniper_Muzzle_Brake")
    brake = bar([(-1.8, 8.5), (-1.3, 8.1), (1.3, 8.1), (1.8, 8.5), (1.8, 10.3), (1.3, 10.7), (-1.3, 10.7), (-1.8, 10.3)], 71.6, 79.0, "Steel", bevel=0.1, segments=3)
    cut(brake, lathe([(70, 0.5), (81, 0.5)], 9.4, "Steel", sides=32, bevel=0),
        *(prism([(y + 0.7, 8.6), (y + 1.9, 8.6), (y + 1.2, 10.2), (y, 10.2)], 5, "Steel", bevel=0) for y in (72.8, 74.9, 77.0)))
    lathe([(70.4, 1.1), (70.7, 1.25), (71.8, 1.25)], 9.4, "Steel", sides=40, bevel=0.06)

    part("Sniper_Magazine_Extended")
    sniper_magazine(6.4)

    part("Sniper_Underbarrel_Bipod")
    # Folded forward along the fore-end
    box(39.6, 44.6, 4.3, 5.6, 2.6, "Steel", bevel=0.18, segments=3)
    pin(43.4, 4.2, 0.5, 4.2, "Steel", bevel=0.1, slot=True)
    for s in (-1, 1):
        tube(43.0, 58.0, 4.2, 0.55, "Receiver", x=s * 1.75, sides=28)
        tube(57.5, 64.0, 4.2, 0.4, "Bare", x=s * 1.75, sides=24)
        lathe([(63.6, 0.5), (63.9, 0.72), (65.6, 0.72), (66.0, 0.5)], 4.2, "Rubber", x=s * 1.75, sides=28, bevel=0.08)
        lathe([(56.8, 0.7), (58.2, 0.7)], 4.2, "Steel", x=s * 1.75, sides=28, bevel=0.06)

    return optional_mounts()


def optional_mounts():
    return {}, {key: MOUNTS[key.split("_")[0]][key.split("_")[1]] for key in {ob["part"] for ob in PARTS}}, None, None


def optional_parts():
    """Parts a player can choose, named gun_mount_variant and modelled in place on their gun."""
    part("Rifle_Grip_Slim")
    slim_grip()

    part("Rifle_Grip_Target")
    target_grip("Wood")

    part("Rifle_Underbarrel_Vertical")
    foregrip_clamp()
    prism([(27.0, 4.7), (29.9, 4.7), (29.75, 3.6), (29.5, 2.8), (29.6, 1.0), (29.5, -1.0), (29.7, -2.6), (29.4, -3.2), (27.5, -3.2), (27.2, -2.6), (27.4, -1.0), (27.3, 1.0), (27.4, 2.8), (27.15, 3.6)],
          2.5, "Polymer", bevel=0.6, segments=5)
    for z in (2.0, 1.2, 0.4, -0.4, -1.2):
        box(27.2, 29.72, z - 0.17, z + 0.17, 2.62, "Rubber", bevel=0.14, segments=3)

    part("Rifle_Muzzle_Suppressor")
    suppressor(58.5, 76.0, 9.2, 1.9, 0.5, 1.15)

    part("Rifle_Muzzle_Compensator")
    # Square block with gas ports on top and two big side windows
    comp = bar([(-1.5, 8.05), (-1.1, 7.65), (1.1, 7.65), (1.5, 8.05), (1.5, 10.25), (1.0, 10.8), (-1.0, 10.8), (-1.5, 10.25)], 59.6, 66.4, "Steel", bevel=0.09, segments=3)
    cut(comp, lathe([(58, 0.5), (68, 0.5)], 9.2, "Steel", sides=32, bevel=0),
        *(prism([(y, 8.5), (y + 1.6, 8.5), (y + 2.0, 10.0), (y + 0.4, 10.0)], 5, "Steel", bevel=0) for y in (60.9, 63.5)),
        *(box(y, y + 0.45, 9.9, 11.5, 1.3, "Steel", bevel=0) for y in (60.5, 61.9, 63.3, 64.7)))
    lathe([(58.5, 1.1), (58.8, 1.25), (59.8, 1.25)], 9.2, "Steel", sides=40, bevel=0.06)
    pin(59.2, 9.2, 0.2, 2.7)

    part("Rifle_Magazine_Short")
    rifle_magazine(0.68)
    part("Rifle_Magazine_Extended")
    rifle_magazine(1.3)

    part("Rifle_Optic_RedDot")
    # High clamp over the dust cover, so the window looks over the rear sight
    cover = box(3.6, 8.6, 11.6, 13.7, 3.9, "Receiver", bevel=0.14, segments=3)
    cut(cover, bar(dome(1.68, 9.0, 12.72), 2, 10, "Receiver", bevel=0))
    riser = box(3.9, 8.3, 13.6, 14.9, 2.0, "Receiver", bevel=0.12, segments=3)
    cut(riser, prism([(5.0, 13.9), (7.2, 13.9), (6.9, 14.6), (5.3, 14.6)], 4, "Receiver", bevel=0))
    for s in (-1, 1):
        for y in (4.5, 7.7):
            pin(y, 12.7, 0.3, 0.3, "Steel", x=s * 1.95, slot=True)
    reflex(3.7, 8.5, 14.8, 16.8, 1.6, 1.4)

    part("Pistol_Muzzle_Suppressor")
    suppressor(13.35, 27.0, 9.9, 1.5, 0.48, 0.9)

    part("Pistol_Magazine_Extended")
    pistol_magazine(3.4)

    part("Pistol_Optic_RedDot")
    reflex(-3.6, -0.3, 11.1, 13.15, 1.15, 0.95)

    return optional_mounts()


bones, mounts, sight, relief = {"rifle": rifle, "pistol": pistol, "shotgun": shotgun, "sniper": sniper, "smg": smg, "marksman": marksman, "parts": optional_parts, "extras": extra_parts, "extras2": extra_parts_2, "extras3": extra_parts_3}[NAME]()


def join(name, objects):
    for ob in objects:  # triangulated now, so the normal map matches what Unreal draws
        ob.modifiers.new("Triangulate", "TRIANGULATE").keep_custom_normals = True
    bpy.ops.object.select_all(action="DESELECT")
    for ob in objects:
        ob.select_set(True)
    bpy.context.view_layer.objects.active = objects[0]
    bpy.ops.object.convert(target="MESH")
    bpy.ops.object.join()
    ob = bpy.context.object
    ob.name = ob.data.name = name
    ob.data.calc_loop_triangles()
    return ob


groups = {}
for ob in PARTS:
    groups.setdefault(ob["part"], []).append(ob)
body = join(f"SKM_Uplink{TITLE}", groups.pop("Body")) if "Body" in groups else None
prefix = f"SM_Uplink{TITLE}_" if body else "SM_Uplink"
parts = {name: join(prefix + name, obs) for name, obs in groups.items()}
everything = [ob for ob in (body, *parts.values()) if ob]
counts = {ob.name: len(ob.data.loop_triangles) for ob in everything}
print(f"GUN {NAME} triangles={sum(counts.values())} {counts}")

# One UV layout for everything in this run, so it needs one set of textures
bpy.ops.object.select_all(action="DESELECT")
for ob in everything:
    for layer in list(ob.data.uv_layers):
        ob.data.uv_layers.remove(layer)
    ob.data.uv_layers.new(name="UVMap")
    ob.select_set(True)
bpy.context.view_layer.objects.active = everything[0]
bpy.ops.object.mode_set(mode="EDIT")
bpy.ops.mesh.select_all(action="SELECT")
bpy.ops.uv.smart_project(angle_limit=math.radians(60), island_margin=0.0, scale_to_bounds=False)
bpy.ops.uv.select_all(action="SELECT")
bpy.ops.uv.average_islands_scale()
bpy.ops.uv.pack_islands(rotate=True, margin_method="FRACTION", margin=0.0022)
bpy.ops.object.mode_set(mode="OBJECT")


# --- Surfaces, built from nodes and baked into textures ---

def surface(mat):
    """Returns the colour, packed occlusion/roughness/metallic and the shader for one material."""
    base, rough, metal, worn, worn_rough, amount, grain = MATERIALS[mat.name]
    mat.use_nodes = True
    tree = mat.node_tree
    tree.nodes.clear()

    def node(kind, inputs=None, **settings):
        n = tree.nodes.new(kind)
        for key, value in settings.items():
            setattr(n, key, value)
        for key, value in (inputs or {}).items():
            if isinstance(value, bpy.types.NodeSocket):
                tree.links.new(value, n.inputs[key])
            else:
                n.inputs[key].default_value = value
        return n

    def maths(op, a, b=0.0, clamp=False):
        return node("ShaderNodeMath", {0: a, 1: b}, operation=op, use_clamp=clamp).outputs[0]

    def remap(value, lo, hi, out_lo=0.0, out_hi=1.0):
        return node("ShaderNodeMapRange", {"Value": value, "From Min": lo, "From Max": hi, "To Min": out_lo, "To Max": out_hi}).outputs[0]

    def mix(factor, a, b):
        n = node("ShaderNodeMix", data_type="RGBA")
        for socket, value in ((n.inputs["Factor"], factor), (n.inputs[6], a), (n.inputs[7], b)):
            if isinstance(value, bpy.types.NodeSocket):
                tree.links.new(value, socket)
            else:
                socket.default_value = value if isinstance(value, float) else (*value, 1)
        return n.outputs[2]

    place = node("ShaderNodeTexCoord").outputs["Object"]

    def noise(scale, detail=4.0, vector=place):
        return node("ShaderNodeTexNoise", {"Vector": vector, "Scale": scale, "Detail": detail}).outputs["Fac"]

    large, medium, fine = noise(0.35), noise(2.2, 6.0), noise(38.0, 2.0)
    flat = node("ShaderNodeNewGeometry").outputs["True Normal"]
    rounded = node("ShaderNodeBevel", {"Radius": 0.11}, samples=6).outputs[0]
    bend = maths("SUBTRACT", 1.0, node("ShaderNodeVectorMath", {0: flat, 1: rounded}, operation="DOT_PRODUCT").outputs["Value"])
    # Patchy wear: only some stretches of an edge are rubbed through
    patches = remap(maths("ADD", maths("MULTIPLY", large, 0.6), maths("MULTIPLY", medium, 0.5)), 0.72 - 0.34 * amount, 0.80 - 0.26 * amount)
    wear = maths("MULTIPLY", remap(bend, 0.015, 0.09), patches, True) if amount else 0.0
    dirt = remap(node("ShaderNodeAmbientOcclusion", {"Distance": 0.7}, samples=8, only_local=True).outputs["AO"], 0.35, 0.95, 1.0, 0.0)
    occlusion = node("ShaderNodeAmbientOcclusion", {"Distance": 2.5}, samples=8, only_local=True).outputs["AO"]

    colour = mix(remap(large, 0.3, 0.7), [c * 0.82 for c in base], [c * 1.18 for c in base])
    roughness = maths("ADD", rough, maths("ADD", remap(large, 0.3, 0.7, -0.07, 0.07), remap(medium, 0.3, 0.7, -0.05, 0.05)))
    height = fine
    if mat.name == "Wood":
        along = node("ShaderNodeMapping", {"Vector": place, "Scale": (1.0, 0.055, 1.0)}).outputs[0]
        bands = noise(1.6, 5.0, along)
        pores = noise(11.0, 3.0, along)
        figure = maths("ADD", maths("MULTIPLY", remap(bands, 0.32, 0.68), 0.7), maths("MULTIPLY", remap(pores, 0.35, 0.65), 0.3))
        colour = mix(figure, [c * 0.38 for c in base], [c * 1.55 for c in base])
        roughness = maths("ADD", roughness, remap(pores, 0.35, 0.65, 0.08, -0.05))
        height = remap(pores, 0.3, 0.6)
    elif mat.name == "Checker":
        axes = node("ShaderNodeSeparateXYZ", {0: place})
        ridges = [maths("PINGPONG", maths(op, axes.outputs[1], axes.outputs[2]), 0.13) for op in ("ADD", "SUBTRACT")]
        height = maths("DIVIDE", maths("MINIMUM", *ridges), 0.13)
        colour = mix(height, [c * 0.6 for c in base], [c * 1.5 for c in base])
        grain = 0.035
    colour = mix(maths("MULTIPLY", dirt, 0.3), mix(wear, colour, worn), [c * 0.5 for c in base])
    roughness = maths("ADD", maths("ADD", maths("MULTIPLY", roughness, maths("SUBTRACT", 1.0, wear)), maths("MULTIPLY", wear, worn_rough)),
                      maths("MULTIPLY", dirt, 0.15), True)
    packed = node("ShaderNodeCombineColor", {0: occlusion, 1: roughness, 2: metal}).outputs[0]
    shader = node("ShaderNodeBsdfDiffuse")
    if grain:
        tree.links.new(node("ShaderNodeBump", {"Height": height, "Distance": grain, "Strength": 1.0}).outputs[0], shader.inputs["Normal"])
    emission, output = node("ShaderNodeEmission"), node("ShaderNodeOutputMaterial")
    target = node("ShaderNodeTexImage")
    tree.nodes.active = target
    return {"BC": colour, "ORM": packed, "N": shader.outputs[0]}, emission, output, target


used = {slot.material for ob in everything for slot in ob.material_slots if slot.material}
surfaces = {mat: surface(mat) for mat in used}
scene.render.engine = "CYCLES"
scene.cycles.device, scene.cycles.use_denoising = "CPU", False
os.makedirs(f"{HERE}/Textures", exist_ok=True)
textures = {}
for kind in ("BC", "ORM", "N"):
    image = bpy.data.images.new(f"T_Uplink{TITLE}_{kind}", SIZE, SIZE)
    image.colorspace_settings.name = "sRGB" if kind == "BC" else "Non-Color"
    for mat, (sources, emission, output, target) in surfaces.items():
        target.image = image
        links = mat.node_tree.links
        if kind != "N":
            links.new(sources[kind], emission.inputs["Color"])
        links.new(sources[kind] if kind == "N" else emission.outputs[0], output.inputs["Surface"])
    scene.cycles.samples = 2 if kind == "N" else 4
    scene.render.bake.margin = max(4, SIZE // 512)
    bpy.ops.object.select_all(action="DESELECT")
    for ob in everything:
        ob.select_set(True)
    bpy.context.view_layer.objects.active = everything[0]
    bpy.ops.object.bake(type="NORMAL" if kind == "N" else "EMIT", normal_g="NEG_Y", use_clear=True)
    image.filepath_raw, image.file_format = f"{HERE}/Textures/{image.name}.png", "PNG"
    image.save()
    textures[kind] = image
    print("GUN baked", image.name, flush=True)

# From here on the gun has one material that reads the textures
gun_material = bpy.data.materials.new("Uplink" + TITLE)
gun_material.use_nodes = True
tree = gun_material.node_tree
shader = tree.nodes["Principled BSDF"]
reads = {}
for kind, image in textures.items():
    reads[kind] = tree.nodes.new("ShaderNodeTexImage")
    reads[kind].image = image
split, flip, unpack = (tree.nodes.new(n) for n in ("ShaderNodeSeparateColor", "ShaderNodeRGBCurve", "ShaderNodeNormalMap"))
flip.mapping.curves[1].points[0].location, flip.mapping.curves[1].points[1].location = (0, 1), (1, 0)  # back to Blender's green channel
tree.links.new(reads["BC"].outputs[0], shader.inputs["Base Color"])
tree.links.new(reads["ORM"].outputs[0], split.inputs[0])
tree.links.new(split.outputs[1], shader.inputs["Roughness"])
tree.links.new(split.outputs[2], shader.inputs["Metallic"])
tree.links.new(reads["N"].outputs[0], flip.inputs["Color"])
tree.links.new(flip.outputs[0], unpack.inputs["Color"])
tree.links.new(unpack.outputs[0], shader.inputs["Normal"])
for ob in everything:
    ob.data.materials.clear()
    ob.data.materials.append(gun_material)
    for p in ob.data.polygons:
        p.material_index = 0


# --- Export ---

def export(name, objects):
    bpy.ops.object.select_all(action="DESELECT")
    for ob in objects:
        ob.select_set(True)
    bpy.ops.export_scene.fbx(filepath=f"{HERE}/{name}.fbx", use_selection=True, object_types={"ARMATURE", "MESH"},
                             add_leaf_bones=False, bake_anim=False, mesh_smooth_type="FACE", use_armature_deform_only=False)


# Unreal drops the object called Armature and keeps Root. Bones point along +Y, which leaves them unrotated in Unreal.
if body:
    arm = bpy.data.objects.new("Armature", bpy.data.armatures.new("Armature"))
    scene.collection.objects.link(arm)
    bpy.context.view_layer.objects.active = arm
    bpy.ops.object.mode_set(mode="EDIT")
    root = arm.data.edit_bones.new("Root")
    root.head, root.tail = (0, 0, 0), (0, 5, 0)
    for name, (y, z) in {**bones, **mounts}.items():
        b = arm.data.edit_bones.new(name)
        b.head, b.tail, b.parent = (0, -y, z), (0, -y + 3, z), root
    bpy.ops.object.mode_set(mode="OBJECT")
    body.parent = arm
    body.modifiers.new("Armature", "ARMATURE").object = arm
    export(body.name, [arm, body])

for name, ob in parts.items():
    y, z = mounts[name]
    mount = Vector((0, -y, z))
    ob.vertex_groups.clear()
    ob.data.transform(Matrix.Translation(-mount))
    export(ob.name, [ob])
    ob.location = mount
bpy.ops.wm.save_as_mainfile(filepath=f"{HERE}/Uplink{TITLE}.blend", compress=True, relative_remap=True)

# --- Previews ---
world = bpy.data.worlds.new("World")
scene.world = world
world.use_nodes = True
world.node_tree.nodes["Background"].inputs[0].default_value = (0.55, 0.6, 0.66, 1)
world.node_tree.nodes["Background"].inputs[1].default_value = 0.9
for rot, energy in (((0.7, 0.3, 0.6), 4.0), ((1.1, 0, -2.4), 2.0), ((0.9, 0, 1.9), 3.0)):
    light = bpy.data.objects.new("Sun", bpy.data.lights.new("Sun", "SUN"))
    light.data.energy, light.data.angle, light.rotation_euler = energy, 0.3, rot
    scene.collection.objects.link(light)
cam = bpy.data.objects.new("Camera", bpy.data.cameras.new("Camera"))
cam.data.clip_start, cam.data.clip_end = 0.5, 5000
scene.collection.objects.link(cam)
scene.camera = cam
scene.render.engine = "BLENDER_EEVEE"
scene.render.resolution_x, scene.render.resolution_y = 1280, 720
scene.view_settings.view_transform = "AgX"


def shot(tag, pos, target, ortho=None, fov=None):
    pos, target = Vector((pos[0], -pos[1], pos[2])), Vector((target[0], -target[1], target[2]))
    cam.location = pos
    cam.rotation_euler = (target - pos).to_track_quat("-Z", "Y").to_euler()
    cam.data.type = "ORTHO" if ortho else "PERSP"
    if ortho:
        cam.data.ortho_scale = ortho
    else:
        cam.data.angle = math.radians(fov)
    scene.render.filepath = f"{OUT}/{NAME}_{tag}.png"
    bpy.ops.render.render(write_still=True)


if not body:
    # Lay the parts out in a grid, seen from the right side and from behind
    for i, name in enumerate(sorted(parts)):
        ob = parts[name]
        centre = sum((Vector(c) for c in ob.bound_box), Vector()) / 8
        ob.location = Vector((0, -(i % 4 - 1.5) * 24, ((len(parts) - 1) // 4 / 2 - i // 4) * 27 * min(1, 3 / ((len(parts) + 3) // 4)))) - centre
        print("GUN cell", i, name)
    shot("side", (-200, 0, 0), (0, 0, 0), ortho=150)
    shot("close", (-150, -80, 55), (0, 0, 0), fov=46)
    sys.exit()
mid, span = {"rifle": (19, 102), "pistol": (4, 32), "shotgun": (14, 98), "sniper": (21, 114), "smg": (7, 78), "marksman": (21, 104)}[NAME]
clay = bpy.data.materials.new("Clay")
for prefix, override in (("grey_", clay), ("", None)):
    bpy.context.view_layer.material_override = override
    shot(prefix + "side", (-200, mid, 4), (0, mid, 4), ortho=span)
    shot(prefix + "close", (-span * 0.38, mid + span * 0.22, span * 0.2), (0, mid - span * 0.06, 6), fov=42)
shot("left", (span * 0.5, mid - span * 0.3, span * 0.3), (0, mid, 5), fov=42)
shot("aim", (0, sight[1] - relief, sight[2]), (0, 200, sight[2]), fov=50)
shot("top", (0, mid, 200), (0, mid + 0.01, 0), ortho=span)
shot("front", (0, 300, 4), (0, 0, 4), ortho=40)
shot("hip", (11, -22, 18), (11, 200, 18), fov=70)
