# Builds the player model in Blender: a MakeHuman (CC0) body fitted to the game's skeleton, dressed, with our own vest and ghillie suit.
# Needs the MPFB add-on, and the CC0 packs from files.makehumancommunity.org/asset_packs unpacked side by side in one folder:
#   makehuman_system_assets, shoes01, gloves01
# Also needs the skeleton, exported from Unreal: SKM_Manny_Simple as FBX.
# Run: blender -b -P Art/Character/build_character.py -- <packs folder> <skeleton fbx> [preview folder]

import math
import os
import random
import sys

import addon_utils
import bpy
import numpy as np
from mathutils import Matrix, Vector
from mathutils.bvhtree import BVHTree
from mathutils.kdtree import KDTree

HERE = os.path.dirname(os.path.abspath(__file__))
ARGS = sys.argv[sys.argv.index("--") + 1:]
PACKS, SKELETON = ARGS[0], ARGS[1]
PREVIEW = ARGS[2] if len(ARGS) > 2 else None
SYSTEM = f"{PACKS}/makehuman_system_assets"
SLOTS = ["Skin", "Uniform", "Gear", "Hair", "Team", "Ghillie", "Strands"]

bpy.ops.wm.read_homefile(use_empty=True)
addon_utils.enable("bl_ext.user_default.mpfb")
from bl_ext.user_default.mpfb.services.humanservice import HumanService

# --- A MakeHuman person with clothes ---

human = HumanService.create_human(macro_detail_dict=dict(
    gender=1, age=.5, muscle=.68, weight=.5, proportions=.75, height=.55, cupsize=.5, firmness=.5,
    race=dict(asian=0, caucasian=1, african=0)))
source_rig = HumanService.add_builtin_rig(human, "game_engine")


def wear(path, kind="Clothes"):
    return HumanService.add_mhclo_asset(f"{PACKS}/{path}.mhclo", human, asset_type=kind, subdiv_levels=0)


worn = {
    "suit": wear("makehuman_system_assets/clothes/male_casualsuit01/male_casualsuit01"),
    "boots": wear("shoes01/clothes/toigo_ankle_boots_male/toigo_ankle_boots_male"),
    "gloves": wear("gloves01/clothes/toigo_gloves_short/toigo_gloves_short"),
    "hair": wear("makehuman_system_assets/hair/short02/short02", "Hair"),
    "brows": wear("makehuman_system_assets/eyebrows/eyebrow001/eyebrow001", "Eyebrows"),
    "eyes": wear("makehuman_system_assets/eyes/low-poly/low-poly", "Eyes"),
}


class Part:
    """Plain arrays for one piece: points in cm, faces, UVs for each face corner, and a weight column for each bone."""
    normals = None  # worked out from the faces unless set

    def __init__(self, points, faces, uvs, weights, slot):
        self.points, self.faces, self.uvs, self.weights, self.slot = points, faces, uvs, weights, slot

    def keep(self, wanted):
        """Drops the faces that are not wanted, and the points nothing uses."""
        index = [i for i, face in enumerate(self.faces) if wanted(face)]
        used = sorted({v for i in index for v in self.faces[i]})
        new = {v: i for i, v in enumerate(used)}
        kept = Part(self.points[used], [[new[v] for v in self.faces[i]] for i in index], [self.uvs[i] for i in index], self.weights[used], self.slot)
        kept.normals = None if self.normals is None else self.normals[used]
        return kept


source_bones = [b.name for b in source_rig.data.bones if b.name != "Root"]
source_rest = {b.name: np.array(source_rig.matrix_world @ b.head_local) * 100 for b in source_rig.data.bones}


def read(thing, slot, uv=lambda u, v: (u, v), masked=True):
    for modifier in thing.modifiers:
        if modifier.type == "ARMATURE" or not masked and modifier.name != "Hide helpers":
            modifier.show_viewport = False
    shape = thing.evaluated_get(bpy.context.evaluated_depsgraph_get())
    mesh = shape.to_mesh()
    points = np.array([thing.matrix_world @ v.co for v in mesh.vertices]) * 100
    layer = mesh.uv_layers.active.data
    faces = [list(p.vertices) for p in mesh.polygons]
    uvs = [[uv(*layer[i].uv) for i in p.loop_indices] for p in mesh.polygons]
    columns = {thing.vertex_groups[n].index: i for i, n in enumerate(source_bones) if n in thing.vertex_groups}
    weights = np.zeros((len(points), len(source_bones)))
    for v in mesh.vertices:
        for g in v.groups:
            if g.group in columns:
                weights[v.index, columns[g.group]] = g.weight
    shape.to_mesh_clear()
    weights /= np.maximum(weights.sum(1, keepdims=True), 1e-9)
    return Part(points, faces, uvs, weights, slot)


# The gear texture holds four pictures: boots, gloves, vest and eyes
quarter = lambda x, y: lambda u, v: (u % 1.0001 / 2 + x, v % 1.0001 / 2 + y)
skin = read(human, "Skin")
nude = read(human, "Skin", masked=False)  # also what the clothes hide, to shape the vest on
suit = read(worn["suit"], "Uniform")
boots = read(worn["boots"], "Gear", quarter(0, .5))
gloves = read(worn["gloves"], "Gear", quarter(.5, .5))
hair = read(worn["hair"], "Hair", lambda u, v: (u / 2, v))  # the other half of the picture is the eyebrows
brows = read(worn["brows"], "Hair", lambda u, v: (u / 2 + .5, v))
eyes = read(worn["eyes"], "Gear", quarter(.5, 0))

# --- Fit to the game's skeleton ---

bpy.ops.import_scene.fbx(filepath=SKELETON)
rig = bpy.data.objects["root"]
bones = [b.name for b in rig.data.bones]
column = {name: i for i, name in enumerate(bones)}
rest = {b.name: np.array(rig.matrix_world @ b.head_local) * 100 for b in rig.data.bones}

ENDS = {"upperarm": "lowerarm", "lowerarm": "hand", "hand": "middle_01", "thigh": "calf", "calf": "foot", "foot": "ball", "clavicle": "upperarm"}
ENDS.update({f"{f}_0{i}": f"{f}_0{i + 1}" for f in ("thumb", "index", "middle", "ring", "pinky") for i in (1, 2)})
spine_source = ["pelvis", "spine_01", "spine_02", "spine_03", "neck_01"]
ends = dict(zip(spine_source, spine_source[1:]), neck_01="head")
for a, b in ENDS.items():
    ends.update({f"{a}_l": f"{b}_l", f"{a}_r": f"{b}_r"})

# The game's spine has more joints, so place the source's joints along it at the same relative height
target = {name: rest[name] for name in source_bones if name in rest}
chain = np.array([rest[n] for n in ("pelvis", "spine_01", "spine_02", "spine_03", "spine_04", "spine_05", "neck_01")])
low, high = source_rest["pelvis"], source_rest["neck_01"]
for name in spine_source[1:4]:
    z = chain[0, 2] + (source_rest[name][2] - low[2]) / (high[2] - low[2]) * (chain[-1, 2] - chain[0, 2])
    target[name] = np.array([0, np.interp(z, chain[:, 2], chain[:, 1]), z])


def frame(a, b, across):
    """Axes along a bone, across it and the third one."""
    x = (b - a) / np.linalg.norm(b - a)
    y = across - x * across.dot(x)
    y /= np.linalg.norm(y)
    return np.array([x, y, np.cross(x, y)]).T


def across(places, name):
    side = name[-2:]
    if name.startswith(("hand", "thumb", "index", "middle", "ring", "pinky")):
        return places["pinky_01" + side] - places["index_01" + side]
    return np.array([0, 1., 0]) if name.startswith(("clavicle", "foot", "ball")) else np.array([1., 0, 0]) if not name.startswith(("upperarm", "lowerarm")) else np.array([0, 1., .6])


moves = {}
for name in source_bones:
    if name in ends:
        a, b, c, d = source_rest[name], source_rest[ends[name]], target[name], target[ends[name]]
        stretch = np.diag([np.linalg.norm(d - c) / np.linalg.norm(b - a), 1, 1])
        turn = frame(c, d, across(target, name)) @ stretch @ frame(a, b, across(source_rest, name)).T
    elif name.startswith("head"):
        turn = np.eye(3)
    else:  # finger tips and toes follow the bone before them, without its stretch
        before = next(p for p, e in ends.items() if e == name)
        u, _, v = np.linalg.svd(moves[before][0])
        turn = u @ v
    moves[name] = (turn, target[name] - turn @ source_rest[name])

lengths = lambda name: (rest[name], rest[ends[name]])


def spread(points, share, line, stops):
    """Splits one bone's share between bones placed along it. Stops are (position 0 to 1, bone)."""
    a, b = line
    t = np.clip((points - a) @ (b - a) / ((b - a) @ (b - a)), 0, 1)
    out = np.zeros((len(points), len(bones)))
    places = [s[0] for s in stops]
    for i, (_, name) in enumerate(stops):
        out[:, column[name]] += share * np.interp(t, places, np.eye(len(stops))[i])
    return out


def fit(part):
    """Moves a part from the MakeHuman pose to the game's, and gives it the game's bone names."""
    points = np.zeros_like(part.points)
    for i, name in enumerate(source_bones):
        turn, offset = moves[name]
        points += part.weights[:, i:i + 1] * (part.points @ turn.T + offset)
    weights = np.zeros((len(points), len(bones)))
    share = lambda name: part.weights[:, source_bones.index(name)]
    trunk = sum(share(n) for n in ("pelvis", "spine_01", "spine_02", "spine_03"))
    column_line = (rest["pelvis"] * [0, 0, 1] - [0, 0, 4], rest["neck_01"] * [0, 0, 1])
    z = lambda name, up=0: float(np.clip((rest[name][2] + up - column_line[0][2]) / (column_line[1][2] - column_line[0][2]), 0, 1))
    weights += spread(points, trunk, column_line, [(0, "pelvis"), (z("spine_01", 3), "spine_01"), (z("spine_02", 3), "spine_02"), (z("spine_03", 4), "spine_03"),
                                                   (z("spine_04", 7), "spine_04"), (z("spine_05", 5), "spine_05")])
    weights += spread(points, share("neck_01"), lengths("neck_01"), [(0, "neck_01"), (1, "neck_02")])
    for side in ("_l", "_r"):
        for bone, stops in (("upperarm", ((0, "upperarm"), (.33, "upperarm_twist_01"), (.67, "upperarm_twist_02"))), ("lowerarm", ((0, "lowerarm"), (.33, "lowerarm_twist_02"), (.67, "lowerarm_twist_01"))),
                            ("thigh", ((0, "thigh"), (.33, "thigh_twist_01"), (.67, "thigh_twist_02"))), ("calf", ((0, "calf"), (.33, "calf_twist_02"), (.67, "calf_twist_01")))):
            # Back to the bone itself at the far end, so elbows and knees bend cleanly
            far = [(1, bone)] if bone in ("upperarm", "thigh") else []
            weights += spread(points, share(bone + side), lengths(bone + side), [(t, n + side) for t, n in [*stops, *far]])
    done = ("spine", "pelvis", "neck", "upperarm", "lowerarm", "thigh", "calf")
    for name in source_bones:
        if not name.startswith(done):
            weights[:, column[name]] += share(name)
    return Part(points, part.faces, part.uvs, weights, part.slot)


skin, nude, suit, boots, gloves, hair, brows, eyes = (fit(p) for p in (skin, nude, suit, boots, gloves, hair, brows, eyes))
ground = boots.points[:, 2].min()

# Stand on the ground: squeeze what is below the ankles instead of moving the whole body
for part in (boots, suit, skin, nude):
    below = part.points[:, 2] < 9
    part.points[below, 2] = np.interp(part.points[below, 2], [ground, 9], [0, 9])

# The boots are pointed dress boots. Shorten and round the toes, and make them taller there.
for p, side in ((boots.points, 1), (boots.points, -1)):
    foot = p[:, 0] * side > 0
    ankle, ball = rest["foot_l"] * [side, 1, 1], rest["ball_l"] * [side, 1, 1]
    ahead = (ball - ankle) * [1, 1, 0]
    ahead /= np.linalg.norm(ahead)
    aside = np.array([-ahead[1], ahead[0], 0])
    along, wide = (p - ball) @ ahead, (p - ball) @ aside
    toe = foot & (along > -4)
    t = np.clip((along + 4) / 18, 0, 1)
    p[toe] -= ahead * (np.maximum(along - 2, 0) * .42)[toe, None]
    p[toe] += aside * (wide * t * .75)[toe, None]
    p[toe, 2] *= (1 + .3 * t)[toe]
    low = foot & (p[:, 2] < 3.2)
    p[low] += aside * (((p - ball) @ aside) * .07)[low, None]
    shaft = foot & (p[:, 2] > 7)  # slimmer under the trousers, or it pokes through them
    middle = p[foot & (p[:, 2] > 11)].mean(0)
    p[shaft, :2] = middle[:2] + (p[shaft, :2] - middle[:2]) * (1 - .3 * np.clip((p[shaft, 2:3] - 7) / 4, 0, 1))

# The suit comes with its own shoes, which our boots replace. They have their own corners of the texture.
middle = [np.mean(uv, axis=0) for uv in suit.uvs]
shoe = {i for i, (u, v) in enumerate(middle) if u < .31 and v > .69 or u > .72 and .8 < v < .88}
suit = Part(suit.points, [f for i, f in enumerate(suit.faces) if i not in shoe], [u for i, u in enumerate(suit.uvs) if i not in shoe], suit.weights, suit.slot).keep(lambda face: True)


# --- Our own gear ---

class Builder:
    """Collects quads for a part we model ourselves. Weights come from the nearest point of the clothes below."""

    def __init__(self, slot):
        self.points, self.faces, self.uvs, self.rigid, self.slot = [], [], [], [], slot

    def quad(self, points, uvs, rigid=None):
        start = len(self.points)
        self.points += [tuple(p) for p in points]
        self.rigid += [rigid] * len(points)
        self.faces.append(list(range(start, start + len(points))))
        self.uvs.append(list(uvs))

    def grid(self, rows, uv, rigid=None):
        """Rows of points joined into a sheet. uv gets the row and column, both 0 to 1."""
        for r in range(len(rows) - 1):
            for c in range(len(rows[r]) - 1):
                corners = ((r, c), (r, c + 1), (r + 1, c + 1), (r + 1, c))
                self.quad([rows[i][j] for i, j in corners], [uv(i / (len(rows) - 1), j / (len(rows[r]) - 1)) for i, j in corners], rigid)

    def box(self, centre, out, size, uv, edge=.8, up=Vector((0, 0, 1))):
        """A soft-edged box standing out from a surface, moving as one piece."""
        out = Vector(out).normalized()
        side = up.cross(out).normalized()
        up = out.cross(side)
        w, h, d = size[0] / 2, size[1] / 2, size[2]
        place = lambda x, y, z: Vector(centre) + side * x + up * y + out * z
        loops = []
        for inset, depth in ((0, -.6), (0, d - edge), (edge * .35, d - edge * .35), (edge, d)):
            a, b, c = w - inset, h - inset, min(edge, w * .5, h * .5) * .7
            loops.append([(x, y, depth) for x, y in ((-a + c, -b), (a - c, -b), (a, -b + c), (a, b - c), (a - c, b), (-a + c, b), (-a, b - c), (-a, -b + c), (-a + c, -b))])
        flat = lambda p: uv(.5 + p[0] / (2 * w + 2 * d) * (1 + p[2] / (2 * w + 2 * d)) , .5 + p[1] / (2 * h + 2 * d) * (1 + p[2] / (2 * h + 2 * d)))
        for low_ring, high_ring in zip(loops, loops[1:]):
            for i in range(8):
                four = (low_ring[i], low_ring[i + 1], high_ring[i + 1], high_ring[i])
                self.quad([place(*p) for p in four], [flat(p) for p in four], tuple(centre))
        top = loops[-1][:-1]
        self.quad([place(*p) for p in top], [flat(p) for p in top], tuple(centre))

    def part(self, below):
        points = np.array(self.points)
        # Shared corners become one point, so the shading is smooth across them
        keys, index = {}, []
        for p in points:
            index.append(keys.setdefault(tuple(np.round(p, 2)), len(keys)))
        first = [index.index(i) for i in range(len(keys))] if len(points) < 20000 else None
        if first is None:
            first = [0] * len(keys)
            for i, k in reversed(list(enumerate(index))):
                first[k] = i
        tree = KDTree(len(below.points))
        for i, p in enumerate(below.points):
            tree.insert(p, i)
        tree.balance()
        weights = np.array([np.mean([below.weights[i] for _, i, _ in tree.find_n(self.rigid[f] or points[f], 6)], axis=0) for f in first])
        return Part(points[first], [[index[v] for v in face] for face in self.faces], self.uvs, weights, self.slot)


def group(*names):
    return [column[n] for n in bones if n.startswith(names)]


trunk_bones = group("pelvis", "spine", "clavicle", "neck")
on_trunk = suit.keep(lambda face: suit.weights[face][:, trunk_bones].sum(1).min() > .6)
trunk = BVHTree.FromPolygons([tuple(p) for p in on_trunk.points], on_trunk.faces)


def outward(start, direction):
    """The outermost point of the clothes from a point inside them."""
    start, direction, found = Vector(start), Vector(direction).normalized(), None
    at = start
    for _ in range(8):
        hit = trunk.ray_cast(at, direction, 60)[0]
        if hit is None:
            break
        found, at = hit, hit + direction * .05
    return found


AXIS_Y = -1.0
BOTTOM, ARMPIT, CHEST = 103, 125, 139
vest_uv = lambda u, v: (.02 + u * .46, .02 + v * .46)


def radius(angle, z):
    out = Vector((math.sin(angle), -math.cos(angle), 0))
    hit = outward((0, AXIS_Y, z), out)
    return (hit - Vector((0, AXIS_Y, z))).length if hit else None


# How far out the vest sits at each angle and height, smoothed so it reads as stiff plates and not as the shirt's folds
ANGLES, LEVELS = 48, 15
field = np.array([[radius(math.tau * a / ANGLES, z) or np.nan for a in range(ANGLES)] for z in np.linspace(BOTTOM, CHEST, LEVELS)])
for row in field:
    bad = np.isnan(row)
    row[bad] = np.interp(np.flatnonzero(bad), np.flatnonzero(~bad), row[~bad], period=ANGLES)
bulge = field.copy()
for _ in range(6):
    padded = np.pad(bulge, ((1, 1), (0, 0)), mode="edge")
    bulge = (bulge * 2 + np.roll(bulge, 1, 1) + np.roll(bulge, -1, 1) + padded[2:] + padded[:-2]) / 6
    bulge = np.maximum(bulge, field)


def on_vest(angle, z, above=2.4):
    a = (angle / math.tau * ANGLES) % ANGLES
    r = np.interp(z, np.linspace(BOTTOM, CHEST, LEVELS), bulge[:, int(a)] * (1 - a % 1) + bulge[:, (int(a) + 1) % ANGLES] * (a % 1)) + above
    return Vector((math.sin(angle) * r, AXIS_Y - math.cos(angle) * r, z))


gear = Builder("Gear")


def sheet(rows, uv):
    """An outer surface with its four edges folded in towards the body."""
    gear.grid(rows, uv)
    inward = lambda p: Vector((p.x, p.y, p.z)) + (Vector((0, AXIS_Y, p.z)) - p).normalized() * 2.6
    edge = lambda line, flip: gear.grid([line, [inward(p) for p in line]] if flip else [[inward(p) for p in line], line], lambda r, c: vest_uv(c, .01 + r * .02))
    edge(rows[0], False)
    edge(rows[-1], True)
    edge([row[0] for row in rows], True)
    edge([row[-1] for row in rows], False)


front_uv = lambda turn: lambda r, c: vest_uv(c * .5 + turn, r)
for turn, facing in ((0, 0), (.5, math.pi)):
    # Each half covers the side up to the armpit, then narrows to the chest plate
    rows = []
    for z in np.linspace(BOTTOM, CHEST, 16):
        half = math.pi / 2 if z < ARMPIT - 4 else np.interp(z, [ARMPIT - 4, ARMPIT, CHEST], [math.pi / 2 * .8, .9, .72])
        rows.append([on_vest(facing + half * (2 * c / 20 - 1), z) for c in range(21)])
    sheet(rows, front_uv(turn))

for side in (-1, 1):  # straps over the shoulders
    path = []
    for step in range(13):
        angle = math.pi * (.06 + .88 * step / 12)
        out = Vector((0, -math.cos(angle), math.sin(angle)))
        start = Vector((side * 9.5, 0, 136))
        hit = outward(start, out) or path[-1][0]
        path.append((hit + out * 1.3, out))
    front, back = on_vest(side * .62, CHEST - 2), on_vest(math.pi - side * .62, CHEST - 2)
    line = [front] + [p for p, _ in path if p.z > CHEST + 1] + [back]
    wide = Vector((2.7, 0, 0))
    lift = lambda p: Vector((0, 0, -1.2)) if p.z > CHEST else Vector((0, 0, 0))
    gear.grid([[p - wide + lift(p), p - wide * .8, p + wide * .8, p + wide + lift(p)] for p in line], lambda r, c: vest_uv(.02 + c * .1, r))

pouch = lambda u, v: vest_uv(u * .2 + .05, v * .3 + .08)
for a in (-.42, 0, .42):
    gear.box(on_vest(a, 111, 2.2), (math.sin(a), -math.cos(a), 0), (7.6, 14, 3.4), pouch)
    gear.box(on_vest(a, 117.2, 5.2), (math.sin(a), -math.cos(a), 0), (7.9, 3.2, 1), pouch, edge=.4)
for a, z, size in ((1.35, 112, (11, 13, 5)), (-1.35, 112, (9, 15, 4)), (.45, 131, (5.5, 11, 3)), (math.pi, 124, (24, 30, 4)), (math.pi, 113, (20, 11, 7.5))):
    gear.box(on_vest(a, z, 2.2), (math.sin(a), -math.cos(a), 0), size, pouch, edge=1.2)
gear.box(on_vest(.36, 139, 4.4), (0, 0, 1), (.9, .9, 15), pouch, edge=.3, up=Vector((0, 1, 0)))  # the radio's aerial
gear = gear.part(on_trunk)

whole = BVHTree.FromPolygons([tuple(p) for p in suit.points], suit.faces)


def around(bone, t, steps=16, lift=.6):
    """A ring on the clothes around a limb."""
    a, b = (Vector(x) for x in lengths(bone))
    along = (b - a).normalized()
    side = along.cross(Vector((0, 1, 0))).normalized()
    up = side.cross(along)
    ring = []
    for i in range(steps + 1):
        out = side * math.cos(math.tau * i / steps) + up * math.sin(math.tau * i / steps)
        hit = whole.ray_cast(a + (b - a) * t, out, 20)[0] or a + (b - a) * t + out * 6
        ring.append(hit + out * lift)
    return ring


def strip(slot, bone, start, end, uv):
    band = Builder(slot)
    rings = [around(bone, t, lift=l) for t, l in ((start, 0), (start + .01, .7), ((start + end) / 2, .8), (end - .01, .7), (end, 0))]
    band.grid(rings[::-1] if bone.endswith("_l") else rings[::-1], uv)
    return band.part(suit)


bands = [strip("Team", "upperarm" + s, .42, .62, lambda r, c: (c, r)) for s in ("_l", "_r")]
pockets = Builder("Uniform")
for side in (-1, 1):
    hip, knee = (Vector(x) for x in lengths("thigh_l" if side > 0 else "thigh_r"))
    at = hip.lerp(knee, .55)
    hit = whole.ray_cast(at, Vector((side, 0, 0)), 20)[0]
    pockets.box(hit - Vector((side * 1.2, 0, 0)), (side, .1, .08), (12, 17, 4.2), lambda u, v: (.46 + u * .08, .62 + v * .1), edge=.6)
    pockets.box(hit + Vector((side * .2, 0, 7)), (side, .1, .08), (12.6, 4.5, 3.6), lambda u, v: (.46 + u * .08, .7 + v * .02), edge=.4)
pockets = pockets.part(suit)

normal_outfit = [skin, suit, boots, gloves, hair, brows, eyes, gear, pockets, *bands]

# --- Ghillie suit: the same clothes in camouflage, a hood, and bunches of grass and jute hanging from them ---

random.seed(5)
camouflage = Part(suit.points, suit.faces, suit.uvs, suit.weights, "Ghillie")
head_parts = (skin.keep(lambda face: skin.points[face][:, 2].min() > 140), hair, suit)
head_shape = [BVHTree.FromPolygons([tuple(p) for p in part.points], part.faces) for part in head_parts]
HEAD = Vector((0, -1, 163))


def over_head(out, above):
    """The outermost point of head, hair and shoulders in one direction."""
    best = 0
    for shape in head_shape:
        hit = shape.ray_cast(HEAD + out * 60, -out, 60)[0]
        best = max(best, (hit - HEAD).length if hit else 0)
    return HEAD + out * (min(best, 30) + above)


hood = Builder("Ghillie")
rows = []
for r in range(13):  # from the crown down to the shoulders, open around the face
    down = math.pi * (.02 + .72 * r / 12)
    gap = np.interp(down, [.6, 1, 1.35, 2.2], [0, .35, .85, .42])
    row = []
    for c in range(25):
        a = gap + (math.tau - 2 * gap) * c / 24
        out = Vector((math.sin(a) * math.sin(down), -math.cos(a) * math.sin(down), math.cos(down)))
        row.append(over_head(out, 2.2))
    rows.append(row)
for _ in range(2):  # loose cloth does not follow the ears
    rows = [[(row[max(c - 1, 0)] + row[min(c + 1, 24)] + rows[max(r - 1, 0)][c] + rows[min(r + 1, 12)][c] + row[c] * 2) / 6 for c in range(25)] for r, row in enumerate(rows)]
hood.grid(rows, lambda r, c: (.1 + c * .5, .1 + r * .35))
under = Part(np.concatenate([p.points for p in head_parts]), [], [], np.concatenate([p.weights for p in head_parts]), "")
hood = hood.part(under)


def bunches(base, count, share, length, width, gap=4.2, way=lambda m: (0, 0, -1)):
    """Cards of strands rooted on a surface. share says how much of them a spot gets, 0 to 1, and way where they hang."""
    faces = [(f, np.mean(base.points[f], axis=0)) for f in base.faces]
    areas = [share(m) * np.linalg.norm(np.cross(base.points[f[1]] - base.points[f[0]], base.points[f[2]] - base.points[f[0]])) for f, m in faces]
    strands = Builder("Strands")
    weights, normals, placed = [], [], []
    tries = 0
    while len(placed) < count and tries < count * 40:
        tries += 1
        f, m = random.choices(faces, areas)[0]
        root_at = Vector(m)
        if any((root_at - p).length < gap for p in placed[-400:]):
            continue
        placed.append(root_at)
        q = [Vector(base.points[v]) for v in f]
        out = (q[1] - q[0]).cross(q[2] - q[0]).normalized()
        middle = Vector((0, 0, root_at.z)) if abs(root_at.x) < 22 else None
        if middle and root_at.z < 150 and out.dot(root_at - middle) < 0:
            out = -out
        # Hang down along the surface, a little away from it
        fall = Vector(way(m)) + Vector((random.uniform(-.35, .35), random.uniform(-.35, .35), 0))
        fall = (fall - out * fall.dot(out) * .85 + out * .22).normalized()
        side = out.cross(fall).normalized()
        long, wide = length * random.uniform(.7, 1.25), width * random.uniform(.8, 1.25)
        lift = length / 19  # short ones lie flatter
        pick = random.randrange(4) / 4
        start = len(strands.points)
        line = [root_at - fall * 2 + out * .3 * lift, root_at + fall * long * .5 + out * random.uniform(1, 2.5) * lift, root_at + fall * long + out * random.uniform(-.5, 1.5) * lift]
        strands.grid([[p - side * wide / 2 * (.8 + .2 * i), p + side * wide / 2 * (.8 + .2 * i)] for i, p in enumerate(line)], lambda r, c: (pick + (.01 + c * .98) / 4, 1 - r))
        added = len(strands.points) - start
        weights += [base.weights[f].mean(0)] * added
        normals += [tuple((out + Vector((0, 0, .35))).normalized())] * added
    made = Part(np.array(strands.points), strands.faces, strands.uvs, np.array(weights), "Strands")
    made.normals = np.array(normals)
    return made


def coverage(m):
    """Most on the back, shoulders and arms, little on the belly and the inside of the legs, none at the hands and face."""
    x, y, z = m
    hand = min(np.linalg.norm(m - rest["hand_l"]), np.linalg.norm(m - rest["hand_r"]))
    if hand < 9 or z < 9:
        return 0
    if z > 132:
        return 1.5
    if abs(x) > 24 and z > 95:
        return 1.3
    return (.95 if y > 0 else .4) if z > 92 else .5


cover = Part(np.concatenate([camouflage.points, hood.points]), camouflage.faces + [[v + len(camouflage.points) for v in f] for f in hood.faces],
             camouflage.uvs + hood.uvs, np.concatenate([camouflage.weights, hood.weights]), "Ghillie")
strands = bunches(cover, 520, coverage, 19, 10)
ghillie_bands = [strip("Team", "upperarm" + s, .5, .6, lambda r, c: (c, r)) for s in ("_l", "_r")]
for band in ghillie_bands:
    band.points += (band.points - band.points.mean(0)) * .12  # out from between the strands
ghillie_outfit = [skin, camouflage, boots, gloves, brows, eyes, hood, strands, *ghillie_bands]


# --- Export ---
# In centimetres with a scene to match, or Unreal gets a root bone with a scale of 100

bpy.context.scene.unit_settings.scale_length = .01
rig.data.transform(Matrix.Scale(100, 4) @ rig.matrix_world)
rig.parent = None
rig.matrix_world = Matrix()
# Unreal drops the object called Armature, so the root has to be a real bone. Along +Y it is unrotated in Unreal.
rig.name = "Armature"
bpy.context.view_layer.objects.active = rig
bpy.ops.object.mode_set(mode="EDIT")
root_bone = rig.data.edit_bones.new("root")
root_bone.head, root_bone.tail = (0, 0, 0), (0, 10, 0)
for bone in rig.data.edit_bones:
    if bone.parent is None and bone != root_bone:
        bone.parent = root_bone
bpy.ops.object.mode_set(mode="OBJECT")

def build(name, parts):
    parts = [p for p in parts if p.faces]
    points = np.concatenate([p.points for p in parts])
    weights = np.concatenate([p.weights for p in parts])
    offsets = np.cumsum([0] + [len(p.points) for p in parts])
    mesh = bpy.data.meshes.new(name)
    mesh.from_pydata([tuple(p) for p in points], [], [[v + o for v in f] for p, o in zip(parts, offsets) for f in p.faces])
    layer = mesh.uv_layers.new(name="UV")
    layer.data.foreach_set("uv", np.array([c for p in parts for uv in p.uvs for c in uv]).ravel())
    used = [s for s in SLOTS if any(p.slot == s for p in parts)]
    for slot in used:
        mesh.materials.append(bpy.data.materials.get(slot) or bpy.data.materials.new(slot))
    mesh.polygons.foreach_set("material_index", [used.index(p.slot) for p in parts for _ in p.faces])
    mesh.polygons.foreach_set("use_smooth", [True] * len(mesh.polygons))
    mesh.update()
    if any(p.normals is not None for p in parts):
        usual = np.array([v.normal for v in mesh.vertices])
        for p, o in zip(parts, offsets):
            if p.normals is not None:
                usual[o:o + len(p.points)] = p.normals
        mesh.normals_split_custom_set_from_vertices(usual)
    thing = bpy.data.objects.new(name, mesh)
    bpy.context.scene.collection.objects.link(thing)
    # Four bones a point are enough, and cheaper to skin
    order = np.argsort(-weights, axis=1)[:, :4]
    for i, name_ in enumerate(bones):
        rows = np.flatnonzero((order == i).any(1) & (weights[:, i] > .01))
        if len(rows):
            vertex_group = thing.vertex_groups.new(name=name_)
            total = np.take_along_axis(weights[rows], order[rows], 1).sum(1)
            for v, w in zip(rows, weights[rows, i] / total):
                vertex_group.add([int(v)], float(w), "REPLACE")
    thing.parent = rig
    thing.modifiers.new("Rig", "ARMATURE").object = rig
    print("MESH", name, "triangles", sum(len(f) - 2 for p in parts for f in p.faces), "points", len(points), used)
    return thing


# In your own view the big bunches look like planks and hide the gun, so the sleeves get small tufts that lie back towards the elbow
def up_the_sleeve(m):
    side = "_l" if m[0] > 0 else "_r"
    return Vector(rest["lowerarm" + side] - rest["hand" + side]).normalized()


def on_sleeve(m):
    side = "_l" if m[0] > 0 else "_r"
    arm = rest["hand" + side] - rest["lowerarm" + side]
    return 1 if -.1 < np.dot(m - rest["lowerarm" + side], arm) / np.dot(arm, arm) < .93 else 0


sleeve = camouflage.keep(lambda face: camouflage.weights[face][:, group("lowerarm")].sum(1).min() > .5)
sleeve_strands = bunches(sleeve, 260, on_sleeve, 7, 3, 1.5, up_the_sleeve)
arm_bones = [c for c in group("upperarm", "lowerarm", "hand", "thumb", "index", "middle", "ring", "pinky")]
only_arms = lambda parts: [p.keep(lambda face, p=p: p.weights[face][:, arm_bones].sum(1).min() > .5) for p in parts if p.slot != "Hair"]
built = {"Soldier": build("SKM_Soldier", normal_outfit), "SoldierArms": build("SKM_SoldierArms", only_arms([skin, suit, gloves, *bands])),
         "Ghillie": build("SKM_Ghillie", ghillie_outfit), "GhillieArms": build("SKM_GhillieArms", only_arms([skin, camouflage, gloves, sleeve_strands, *ghillie_bands]))}

for thing in list(bpy.data.objects):  # the imported mannequin is only a skeleton here
    if thing.name.startswith("SKM_Manny"):
        bpy.data.objects.remove(thing)
for name, thing in built.items():
    bpy.ops.object.select_all(action="DESELECT")
    thing.select_set(True)
    rig.select_set(True)
    bpy.context.view_layer.objects.active = rig
    bpy.ops.export_scene.fbx(filepath=f"{HERE}/SKM_{name}.fbx", use_selection=True, object_types={"ARMATURE", "MESH"}, add_leaf_bones=False, mesh_smooth_type="FACE", bake_anim=False)
if PREVIEW:
    bpy.ops.wm.save_as_mainfile(filepath=f"{PREVIEW}/character.blend")
