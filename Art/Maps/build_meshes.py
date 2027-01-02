# Builds the trees, rocks, grass, ground, containers and other map pieces in Blender and exports them for Unreal.
# Run: blender -b --factory-startup -P Art/Maps/build_meshes.py
# Units are cm, +Z is up and every piece stands on its origin. Things bullets pass through are separate meshes.

import math
import os
import random
import sys

import bmesh
import bpy
from mathutils import Matrix, Vector, noise

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from forest_ground import height

bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.context.scene.unit_settings.system = "METRIC"
bpy.context.scene.unit_settings.scale_length = 0.01


class Piece:
    """Collects faces with UVs and a vertex colour, then exports them as one mesh. Red is how far a point sways, green is shade."""

    def __init__(self, name, *materials):
        self.name, self.materials = name, materials
        self.bm = bmesh.new()
        self.uv = self.bm.loops.layers.uv.new("UV")
        self.colour = self.bm.loops.layers.float_color.new("Colour")

    def face(self, points, uvs, colours=None, material=0):
        face = self.bm.faces.new([self.bm.verts.new(p) for p in points])
        face.material_index = material
        face.smooth = True
        for i, loop in enumerate(face.loops):
            loop[self.uv].uv = uvs[i]
            loop[self.colour] = (*(colours[i] if colours else (0, 1)), 0, 1)
        return face

    def box(self, centre, size, tile=200, material=0, turn=None):
        """A box with real-size UVs: one texture repeat every `tile` cm, the grain along the longest side of each face."""
        x, y, z = (s / 2 for s in size)
        for axis in range(3):
            for sign in (-1, 1):
                u, v = [a for a in range(3) if a != axis]
                if size[u] > size[v]:
                    u, v = v, u
                half = (x, y, z)
                corners = []
                for a, b in ((-1, -1), (1, -1), (1, 1), (-1, 1)):
                    p = [0, 0, 0]
                    p[axis], p[u], p[v] = sign * half[axis], a * half[u], b * half[v]
                    corners.append(Vector(p))
                normal = (corners[1] - corners[0]).cross(corners[2] - corners[0])
                if normal[axis] * sign < 0:
                    corners.reverse()
                uvs = [((p[u] + centre[u]) / tile, (p[v] + centre[v]) / tile) for p in corners]
                points = [(turn @ p if turn else p) + Vector(centre) for p in corners]
                self.face(points, uvs, material=material).smooth = False

    def tube(self, rings, sides, tile=(1, 200), cap=True, material=0, bump=None):
        """Rings of (centre, radius). The texture goes `tile[0]` times around."""
        loops, along = [], 0
        for i, (centre, radius) in enumerate(rings):
            centre = Vector(centre)
            ahead = Vector(rings[min(i + 1, len(rings) - 1)][0]) - Vector(rings[max(i - 1, 0)][0])
            turn = Vector((0, 0, 1)).rotation_difference(ahead)  # the shortest turn, or the rings of an upright trunk twist against each other
            along += (centre - Vector(rings[i - 1][0])).length if i else 0
            ring = []
            for s in range(sides + 1):
                a = math.tau * (s % sides) / sides
                r = radius * (bump(i, a) if bump else 1)
                ring.append((centre + turn @ Vector((math.cos(a) * r, math.sin(a) * r, 0)), (s / sides * tile[0], along / tile[1])))
            loops.append(ring)
        for low, high in zip(loops, loops[1:]):
            for s in range(sides):
                quad = (low[s], low[s + 1], high[s + 1], high[s])
                self.face([q[0] for q in quad], [q[1] for q in quad], material=material)
        if cap:
            for ring, flip in ((loops[0], True), (loops[-1], False)):
                middle = Vector(rings[0 if flip else -1][0])
                points = [q[0] for q in ring[:-1]]
                uvs = [((p - middle).x / 100, (p - middle).y / 100 + (p - middle).z / 100) for p in points]
                if flip:
                    points, uvs = points[::-1], uvs[::-1]
                self.face(points, uvs, material=material).smooth = False

    def card(self, base, out, side, length, width, droop, sway=(0, 1), shade=(.55, 1), steps=3):
        """A leaf card that bends down along its length. The texture's bottom edge is at the base."""
        base, out, side = Vector(base), Vector(out).normalized(), Vector(side).normalized()
        rows = []
        for i in range(steps + 1):
            t = i / steps
            middle = base + out * length * t - Vector((0, 0, droop * length * t * t))
            sag = -abs(width) * .06 * Vector((0, 0, 1))
            colour = (sway[0] + (sway[1] - sway[0]) * t, shade[0] + (shade[1] - shade[0]) * t)
            rows.append(((middle - side * width / 2 + sag, (0, t), colour), (middle, (.5, t), colour), (middle + side * width / 2 + sag, (1, t), colour)))
        for low, high in zip(rows, rows[1:]):
            for s in range(2):
                quad = (low[s], low[s + 1], high[s + 1], high[s])
                self.face(*([q[k] for q in quad] for k in range(3)))

    def export(self, merge=True, flat_normals=True, normals_from=None):
        if merge:
            bmesh.ops.remove_doubles(self.bm, verts=self.bm.verts, dist=.01)
        mesh = bpy.data.meshes.new(self.name)
        self.bm.to_mesh(mesh)
        for material in self.materials:
            mesh.materials.append(bpy.data.materials.get(material) or bpy.data.materials.new(material))
        if normals_from:
            # Round shading, so a crown or a bush reads as one volume and not as loose cards
            mesh.normals_split_custom_set_from_vertices([normals_from(v.co).normalized() for v in mesh.vertices])
        elif flat_normals:
            mesh.set_sharp_from_angle(angle=math.radians(50))
        thing = bpy.data.objects.new(self.name, mesh)
        bpy.context.scene.collection.objects.link(thing)
        bpy.ops.object.select_all(action="DESELECT")
        thing.select_set(True)
        bpy.context.view_layer.objects.active = thing
        bpy.ops.export_scene.fbx(filepath=f"{HERE}/SM_{self.name}.fbx", use_selection=True, mesh_smooth_type="FACE", colors_type="LINEAR",
                                 add_leaf_bones=False, axis_forward="-Y", axis_up="Z")
        print("MESH", self.name, len(mesh.polygons), [round(d) for d in thing.dimensions])


def spruce(name, seed, tall, radius):
    random.seed(seed)
    lean = [random.uniform(-14, 14) for _ in range(4)]
    centre = lambda z: Vector((math.sin(z / 400) * lean[0] + z / tall * lean[1], math.sin(z / 330) * lean[2] + z / tall * lean[3], z))
    trunk = Piece(name + "_Trunk", "Bark")
    stops = [-60, 0, 25, 70, 150, 300, 500, 750, 1000, tall]
    size = lambda z: radius * (1.6 if z <= 0 else 1.3 if z == 25 else 1.08 if z == 70 else max(.06, 1 - .93 * z / tall))
    roots = [random.uniform(.85, 1.35) for _ in range(5)]
    trunk.tube([(centre(z), size(z)) for z in stops], 16, (2, 150),
               bump=lambda i, a: 1 + (roots[int(a / math.tau * 5) % 5] - 1) * max(0, 1 - i / 3) * abs(math.sin(a * 2.5)) + .03 * math.sin(a * 5 + i))
    for _ in range(9):  # dead stubs below the crown
        z, a = random.uniform(130, 300), random.uniform(0, math.tau)
        out = Vector((math.cos(a), math.sin(a), random.uniform(-.1, .25)))
        start = centre(z) + out * size(z) * .5
        trunk.tube([(start, 2.6), (start + out * random.uniform(35, 75), 1)], 5, (1, 60), cap=False)
    trunk.export()

    crown = Piece(name + "_Leaves", "SpruceBranch")
    low = z = 390
    while z < tall - 40:
        t = (z - low) / (tall - low)
        length = 260 * (1 - t) ** .75 + 45
        count = 11 if t < .6 else 8
        turn = random.uniform(0, math.tau)
        for i in range(count):
            a = turn + math.tau * i / count + random.uniform(-.22, .22)
            out = Vector((math.cos(a), math.sin(a), random.uniform(-.05, .22) + t * .5))
            side = Vector((-math.sin(a), math.cos(a), random.uniform(-.35, .35)))
            reach = length * random.uniform(.8, 1.12)
            crown.card(centre(z + random.uniform(-18, 18)), out, side, reach, reach * .8, .3 * (1 - t), (t * .3, .35 + t * .3), (.35, 1), 4)
        z += 54 - 22 * t
    for a in (0, math.pi / 2):  # the tip
        crown.card(centre(tall - 90), (0, 0, 1), (math.cos(a), math.sin(a), 0), 150, 90, 0, (.5, .7), (.8, 1))
    crown.export(merge=False, normals_from=lambda p: Vector((p.x, p.y, 90 + p.length * .05)))


def birch(name, seed, tall):
    random.seed(seed)
    bend = [random.uniform(-40, 40) for _ in range(2)]
    centre = lambda z: Vector(((z / tall) ** 2 * bend[0], (z / tall) ** 2 * bend[1], z))
    trunk = Piece(name + "_Trunk", "BirchBark")
    trunk.tube([(centre(z), 21 * max(.1, 1 - .85 * z / tall) * (1.35 if z <= 0 else 1)) for z in (-50, 0, 40, 150, 350, 550, 750, tall)], 12, (1, 130))
    crown = Piece(name + "_Leaves", "Leaves")
    for _ in range(17):
        z, a = random.uniform(300, tall * .9), random.uniform(0, math.tau)
        out = Vector((math.cos(a), math.sin(a), random.uniform(.5, 1.1))).normalized()
        length = random.uniform(130, 260) * (1.25 - .6 * z / tall)
        start = centre(z)
        trunk.tube([(start, 5.5), (start + out * length * .5, 3.6), (start + out * length, 1.2)], 6, (1, 90), cap=False)
        for i in range(9):
            at = start + out * length * random.uniform(.45, 1.05) + Vector([random.uniform(-35, 35) for _ in range(3)])
            away = Vector([random.uniform(-1, 1) for _ in range(3)]) + out * .8
            side = away.cross(Vector([random.uniform(-1, 1) for _ in range(3)]))
            crown.card(at, away, side, *(random.uniform(95, 140),) * 2, .25, (.25, .7), (.55, 1), 2)
    trunk.export()
    middle = centre(tall * .6)
    crown.export(merge=False, normals_from=lambda p: p - middle + Vector((0, 0, 120)))


def bush(name, seed, wide, tall):
    random.seed(seed)
    piece = Piece(name, "Leaves")
    for i in range(64):
        a, lift = random.uniform(0, math.tau), random.uniform(.1, 1)
        out = Vector((math.cos(a) * (1.1 - lift * .7), math.sin(a) * (1.1 - lift * .7), lift * tall / wide * 2))
        base = Vector((math.cos(a), math.sin(a), 0)) * random.uniform(0, wide * .28) + Vector((0, 0, random.uniform(0, tall * .4)))
        side = Vector((-math.sin(a), math.cos(a), random.uniform(-.6, .6)))
        piece.card(base, out, side, *(random.uniform(.5, .68) * wide / 1.5,) * 2, .2, (.05, .5), (.4, 1), 2)
    piece.export(merge=False, normals_from=lambda p: p + Vector((0, 0, tall * .3)))


def rock(name, seed, size, lumps=.34):
    """A boulder cut by flat planes and then roughened. Its foot goes below the ground."""
    random.seed(seed)
    piece = Piece(name, "Rock")
    bmesh.ops.create_icosphere(piece.bm, subdivisions=5, radius=1)
    planes = [(Vector((random.uniform(-1, 1), random.uniform(-1, 1), random.uniform(-.35, 1))).normalized(), random.uniform(.66, .9)) for _ in range(15)]
    shift = Vector((seed * 7.3, seed * 3.1, 0))
    for v in piece.bm.verts:
        p = v.co.copy()
        p *= 1 + lumps * noise.noise(p * 1.3 + shift)
        for normal, far in planes:
            over = p.dot(normal) - far
            if over > 0:
                p -= normal * over * .9
        p *= 1 + .07 * noise.noise(p * 4 + shift) + .025 * noise.noise(p * 11 + shift)
        # Full width down to the ground, so nothing hangs over at the foot
        foot = 1 + .45 * min(1, max(0, -p.z + .1))
        v.co = Vector((p.x * foot * size[0] / 2, p.y * foot * size[1] / 2, p.z * size[2] * .62 + size[2] * .22))
    top = max(v.co.z for v in piece.bm.verts)
    for v in piece.bm.verts:
        v.co.z *= size[2] / top if v.co.z > 0 else 1
    bmesh.ops.remove_doubles(piece.bm, verts=piece.bm.verts, dist=.5)
    piece.bm.normal_update()
    for face in piece.bm.faces:
        face.smooth = True
        flat = max(range(3), key=lambda a: abs(face.normal[a]))
        u, w = [a for a in range(3) if a != flat]
        for loop in face.loops:
            loop[piece.uv].uv = (loop.vert.co[u] / 260, loop.vert.co[w] / 260)
            loop[piece.colour] = (0, 1, 0, 1)
    piece.export()


def grass(name, seed, count, tall, wide, lean):
    """One square metre of separate blades. They are real triangles, so grass looks the same on every graphics setting."""
    random.seed(seed)
    piece = Piece(name, "Grass")
    for _ in range(count):
        x, y, a = random.uniform(-54, 54), random.uniform(-54, 54), random.uniform(0, math.tau)
        high, half = tall * random.uniform(.62, 1.08), wide * random.uniform(.35, .6)
        side, out = Vector((math.cos(a), math.sin(a), 0)), Vector((-math.sin(a), math.cos(a), 0)) * high * random.uniform(.1, lean)
        shade = random.uniform(.75, 1)
        rows = []
        for t in (0, .45, .8, 1):
            p = Vector((x, y, -6)) + Vector((0, 0, (high + 6) * (t - .12 * t * t))) + out * t * t
            rows.append((p, side * half * (1 - t ** 2.2), (t * t, shade * (.3 + .7 * t))))
        for (p, w, c), (q, v, d) in zip(rows[:-1], rows[1:-1]):
            self_uv = ((0, 0), (1, 0), (1, 1), (0, 1))
            piece.face((p - w, p + w, q + v, q - v), self_uv, (c, c, d, d))
        (p, w, c), (q, _, d) = rows[-2:]
        piece.face((p - w, p + w, q), ((0, 0), (1, 0), (.5, 1)), (c, c, d))
    piece.export(merge=False, normals_from=lambda p: Vector((p.x * .004, p.y * .004, 1)))


def fern(name, seed):
    random.seed(seed)
    piece = Piece(name, "SpruceBranch")
    for i in range(13):
        a = math.tau * i / 13 + random.uniform(-.2, .2)
        reach = random.uniform(62, 88)
        piece.card((0, 0, 0), (math.cos(a), math.sin(a), random.uniform(.9, 1.5)), (-math.sin(a), math.cos(a), 0), reach, reach * .62, .55, (0, .6), (.5, 1), 4)
    piece.export(merge=False, normals_from=lambda p: p + Vector((0, 0, 60)))


def log(name):
    random.seed(4)
    piece = Piece(name, "Bark")
    piece.tube([((x, math.sin(x / 130) * 7, 34), 39 - x * .018) for x in range(-230, 231, 46)], 16, (2, 220), bump=lambda i, a: 1 + .05 * math.sin(a * 3 + i))
    for x, a in ((-90, 1.0), (40, 2.2), (130, .6)):
        out = Vector((.3, math.cos(a), math.sin(a)))
        piece.tube([(Vector((x, 0, 34)) + out * 25, 8), (Vector((x, 0, 34)) + out * 72, 4)], 7, (1, 90))
    piece.export()


def stump(name):
    piece = Piece(name, "Bark")
    piece.tube([((0, 0, z), r) for z, r in ((-40, 62), (0, 56), (18, 45), (45, 40), (72, 39))], 16, (2, 220), bump=lambda i, a: 1 + .12 * max(0, 3 - i) / 3 * math.sin(a * 5))
    piece.export()


def ground(name):
    piece = Piece(name, "Ground")
    step, count = 150, 82
    # Unreal flips Y on import
    grid = {(i, j): piece.bm.verts.new((i * step, j * step, height(i * step, -j * step))) for i in range(-count, count + 1) for j in range(-count, count + 1)}
    for i in range(-count, count):
        for j in range(-count, count):
            face = piece.bm.faces.new([grid[i, j], grid[i + 1, j], grid[i + 1, j + 1], grid[i, j + 1]])
            face.smooth = True
            for loop in face.loops:
                loop[piece.uv].uv = (loop.vert.co.x / 300, loop.vert.co.y / 300)
    piece.export(flat_normals=False)


def container(name, open_ends):
    """A 20 foot shipping container: 6.1 m long, 2.44 m wide and 2.59 m tall. The open one can be walked through."""
    piece = Piece(name, "Paint", "Planks")
    long, wide, tall = 610, 244, 259
    for x in (-1, 1):
        for y in (-1, 1):
            piece.box((x * (long / 2 - 8), y * (wide / 2 - 8), tall / 2), (16, 16, tall))
        piece.box((x * (long / 2 - 7), 0, tall - 9), (14, wide - 32, 18))
        piece.box((x * (long / 2 - 7), 0, 4 if open_ends else 8), (14, wide - 32, 8 if open_ends else 16))
    for y in (-1, 1):
        for z in (8, tall - 7):
            piece.box((0, y * (wide / 2 - 6), z), (long - 32, 12, 14 if z > 20 else 16))

    def ribs(start, along, out, length, low, high, both):
        """Corrugated sheet between two heights."""
        start, along, out = Vector(start), Vector(along), Vector(out)
        profile, at = [], 0
        while at < length:
            for d, depth in ((0, 0), (7, 0), (10.5, 4), (17.5, 4)):
                if at + d < length:
                    profile.append((at + d, depth))
            at += 21
        profile.append((length, 0))
        for (a, da), (b, db) in zip(profile, profile[1:]):
            for sign in ((1, -1) if both else (1,)):
                shift = out * (0 if sign > 0 else -2)
                points = [start + along * a - out * da + shift + low, start + along * b - out * db + shift + low,
                          start + along * b - out * db + shift + high, start + along * a - out * da + shift + high]
                uvs = [(a / 200, 0), (b / 200, 0), (b / 200, (high - low).length / 200), (a / 200, (high - low).length / 200)]
                normal = (points[1] - points[0]).cross(points[2] - points[0])
                if normal.dot(out) * sign < 0:
                    points.reverse(), uvs.reverse()
                piece.face(points, uvs).smooth = False

    up = Vector((0, 0, 1))
    for y in (-1, 1):
        ribs((-long / 2 + 14, y * (wide / 2 - 3), 0), (1, 0, 0), (0, y, 0), long - 28, up * 14, up * (tall - 12), open_ends)
    ribs((-long / 2 + 6, -wide / 2 + 8, tall - 3), (1, 0, 0), (0, 0, 1), long - 12, Vector((0, 0, 0)), Vector((0, wide - 16, 0)), open_ends)
    if open_ends:
        piece.box((0, 0, 6), (long - 4, wide - 20, 6), material=1)
    else:
        ribs((-long / 2 + 4, -wide / 2 + 14, 0), (0, 1, 0), (-1, 0, 0), wide - 28, up * 14, up * (tall - 16), False)
        for y in (-1, 1):  # doors
            piece.box((long / 2 - 6, y * 53, tall / 2), (6, 103, tall - 34))
            for bar in (22, 78):
                piece.tube([((long / 2 - 1, y * bar, 16), 2), ((long / 2 - 1, y * bar, tall - 18), 2)], 8, (1, 100))
            piece.box((long / 2, y * 40, 112), (3, 30, 4))
    piece.export()


def crate(name):
    piece = Piece(name, "Planks")
    size, tall = 120, 84
    piece.box((0, 0, tall / 2), (size - 8, size - 8, tall - 6), 110)
    for z in (6, tall - 6):
        for s in (-1, 1):
            piece.box((0, s * (size / 2 - 3), z), (size, 6, 12), 110)
            piece.box((s * (size / 2 - 3), 0, z), (6, size - 12, 12), 110)
    for x in (-1, 1):
        for y in (-1, 1):
            piece.box((x * (size / 2 - 5), y * (size / 2 - 3), tall / 2), (10, 6, tall - 24), 110)
            piece.box((x * (size / 2 - 3), y * (size / 2 - 11), tall / 2), (6, 10, tall - 24), 110)
    piece.export()


def barrier(name):
    """A concrete road barrier, 3 m long and 105 cm tall: enough to hide a crouched player."""
    piece = Piece(name, "Concrete")
    outline = [(-31, 0), (-31, 9), (-15, 34), (-10, 105), (10, 105), (15, 34), (31, 9), (31, 0)]
    along = 0
    for (y, z), (y2, z2) in zip(outline, outline[1:]):
        step = math.hypot(y2 - y, z2 - z)
        points = [(-150, y, z), (-150, y2, z2), (150, y2, z2), (150, y, z)]
        uvs = [(0, along / 200), (0, (along + step) / 200), (1.5, (along + step) / 200), (1.5, along / 200)]
        piece.face(points, uvs).smooth = False
        along += step
    for x in (-150, 150):
        points = [(x, y, z) for y, z in outline]
        if x > 0:
            points.reverse()
        piece.face(points, [(p[1] / 200, p[2] / 200) for p in points]).smooth = False
    bmesh.ops.remove_doubles(piece.bm, verts=piece.bm.verts, dist=.01)
    bmesh.ops.recalc_face_normals(piece.bm, faces=piece.bm.faces)
    piece.export()


def barrel(name):
    piece = Piece(name, "Paint")
    rings = [(0, 29), (28, 29), (30, 30.5), (32, 29), (57, 29), (59, 30.5), (61, 29), (88, 29)]
    piece.tube([((0, 0, z), r) for z, r in rings], 24, (1, 200))
    piece.export()


spruce("Spruce_A", 1, 1250, 40)
spruce("Spruce_B", 2, 1050, 34)
spruce("Spruce_C", 5, 1400, 46)
birch("Birch_A", 3, 820)
birch("Birch_B", 8, 700)
bush("Bush_A", 1, 190, 130)
rock("Rock_A", 3, (330, 270, 215))
rock("Rock_B", 11, (420, 230, 180))
rock("Rock_C", 21, (190, 170, 110))
rock("Rock_D", 34, (90, 75, 42))
grass("GrassTall", 1, 270, 84, 1.8, .5)
grass("GrassShort", 2, 130, 20, 1.5, .8)
fern("Fern", 3)
log("Log")
stump("Stump")
ground("ForestGround")
container("Container", False)
container("ContainerOpen", True)
crate("Crate")
barrier("Barrier")
barrel("Barrel")
