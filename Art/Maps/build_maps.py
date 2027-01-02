# Imports the map meshes and textures, makes their materials, and builds Lvl_Forest, Lvl_Field and Lvl_Yard from the layouts below.
# It also adds spawn points to Lvl_Arena. These levels are rebuilt from nothing every time, so change them here and not in the editor.
# Afterwards run the LastUplink.Maps tests, which check the spawn points.
# Run with the editor closed: UnrealEditor-Cmd LastUplink.uproject -run=pythonscript -script=<this file> -EnablePlugins=PythonScriptPlugin -AllowCommandletRendering
# Add names after the script path to do only those steps, for example -script="<this file> forest": textures, materials, meshes, forest, field, yard, arena

import glob
import math
import os
import random
import sys
import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
sys.path.insert(0, HERE)
from forest_ground import HALF_X, HALF_Y, height

DEST = "/Game/Uplink/Environment"
MAPS = "/Game/Uplink/Maps"
SWAYING = ("Leaves", "Grass", "Bush", "Fern")  # no collision, so players can hide in them but not behind them

assets = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
edit = unreal.MaterialEditingLibrary
levels = unreal.get_editor_subsystem(unreal.LevelEditorSubsystem)
actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem)
subobjects = unreal.get_engine_subsystem(unreal.SubobjectDataSubsystem)
P = unreal.MaterialProperty


# --- Assets ---

def asset(name, cls, factory):
    path = f"{DEST}/Materials/{name}"
    return unreal.load_asset(path) if assets.does_asset_exist(path) else tools.create_asset(name, f"{DEST}/Materials", cls, factory)


def import_file(path, folder, options=None):
    name = os.path.splitext(os.path.basename(path))[0]
    task = unreal.AssetImportTask()
    task.set_editor_properties(dict(filename=path, destination_path=f"{DEST}/{folder}", destination_name=name, automated=True, replace_existing=True, save=False, options=options))
    tools.import_asset_tasks([task])
    return unreal.load_asset(f"{DEST}/{folder}/{name}")


def texture(name):
    return unreal.load_asset(f"{DEST}/Textures/T_{name}")


def import_textures():
    for path in sorted(glob.glob(f"{HERE}/Textures/*.png")):
        item = import_file(path, "Textures")
        normal = path.endswith("_N.png")
        item.set_editor_properties(dict(srgb=not normal, compression_settings=unreal.TextureCompressionSettings.TC_NORMALMAP if normal else unreal.TextureCompressionSettings.TC_DEFAULT,
                                        lod_group=unreal.TextureGroup.TEXTUREGROUP_WORLD_NORMAL_MAP if normal else unreal.TextureGroup.TEXTUREGROUP_WORLD))
        if any(word in path for word in ("Leaves", "SpruceBranch")):  # or leaves thin out with distance
            item.set_editor_properties(dict(do_scale_mips_for_alpha_coverage=True, alpha_coverage_thresholds=unreal.Vector4(0, 0, 0, .4)))
        assets.save_loaded_asset(item)


class Graph:
    """Small helper for writing a material as code."""

    def __init__(self, name, **settings):
        self.material = asset(name, unreal.Material, unreal.MaterialFactoryNew())
        edit.delete_all_material_expressions(self.material)
        self.material.set_editor_properties(dict(used_with_instanced_static_meshes=True, **settings))
        self.count = 0

    def node(self, cls, inputs=None, **properties):
        self.count += 1
        made = edit.create_material_expression(self.material, getattr(unreal, "MaterialExpression" + cls), -300 * (self.count % 7) - 300, 160 * self.count)
        made.set_editor_properties(properties)
        for pin, source in (inputs or {}).items():
            source, output = source if isinstance(source, tuple) else (source, "")
            assert edit.connect_material_expressions(source, output, made, pin), f"{cls}.{pin}"
        return made

    def number(self, name, value):
        return self.node("ScalarParameter", parameter_name=name, default_value=value)

    def colour(self, name, *rgb):
        return self.node("VectorParameter", parameter_name=name, default_value=unreal.LinearColor(*rgb, 1))

    def sample(self, name, default, uv=None, normal=False):
        return self.node("TextureSampleParameter2D", {"UVs": uv} if uv else None, parameter_name=name, texture=texture(default),
                         sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL if normal else unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)

    def times(self, a, b):
        return self.node("Multiply", {"A": a, "B": b})

    def lerp(self, a, b, alpha):
        return self.node("LinearInterpolate", {"A": a, "B": b, "Alpha": alpha})

    def variation(self, low, high):
        return self.node("LinearInterpolate", {"Alpha": self.node("PerInstanceRandom")}, const_a=low, const_b=high)

    def wind(self, strength):
        """A slow sway that comes in gusts, with still moments in between. The gusts drift across the map."""
        sway = self.node("VertexColor")
        place = self.node("ComponentMask", {"": self.node("WorldPosition")}, r=True)
        when = self.node("Add", {"A": self.times(self.node("Time"), self.node("Constant", r=.05)), "B": self.times(place, self.node("Constant", r=-.0002))})
        gust = self.node("Saturate", {"": self.node("Add", {"A": self.node("Sine", {"": when}), "B": self.node("Constant", r=.35)})})
        call = self.node("MaterialFunctionCall")
        call.set_material_function(unreal.load_asset("/Engine/Functions/Engine_MaterialFunctions01/WorldPositionOffset/SimpleGrassWind"))
        for pin, source in (("WindIntensity", (self.times(self.number("Wind", strength), gust), "")), ("WindWeight", (sway, "R")), ("WindSpeed", (self.node("Constant", r=.12), "")),
                            ("AdditionalWPO", (self.node("Constant3Vector", constant=unreal.LinearColor(0, 0, 0, 0)), ""))):
            assert edit.connect_material_expressions(*source, call, pin), pin
        return call

    def finish(self, **outputs):
        for name, source in outputs.items():
            source, output = source if isinstance(source, tuple) else (source, "")
            assert edit.connect_material_property(source, output, getattr(P, "MP_" + name)), name
        edit.recompile_material(self.material)
        assets.save_loaded_asset(self.material)
        return self.material


def make_materials():
    # Solid things. Moss grows on whatever faces up
    g = Graph("M_Surface")
    uv = g.times(g.node("TextureCoordinate"), g.number("Tiling", 1))
    up = g.node("Saturate", {"": g.times(g.node("Subtract", {"A": (g.node("PixelNormalWS"), "")}, const_b=.55), g.node("Constant", r=3.5))})
    up = g.times(g.node("ComponentMask", {"": up}, r=False, g=False, b=True), g.number("Moss", 0))
    base = g.times(g.times((g.sample("BC", "Concrete_BC", uv), "RGB"), g.colour("Tint", 1, 1, 1)), g.variation(.82, 1.08))
    base = g.lerp(base, (g.sample("MossBC", "Moss_BC", uv), "RGB"), up)
    surface = g.finish(BASE_COLOR=base, NORMAL=(g.sample("N", "Concrete_N", uv, True), "RGB"), ROUGHNESS=g.number("Roughness", .85), SPECULAR=g.number("Specular", .3))

    # Ground: two surfaces mixed in large patches, placed by world position so nothing has to be unwrapped
    g = Graph("M_Ground")
    place = g.node("ComponentMask", {"": g.node("WorldPosition")}, r=True, g=True)
    uv = g.node("Divide", {"A": place, "B": g.number("Size", 320)})
    far = g.node("Divide", {"A": place, "B": g.number("PatchSize", 2600)})
    patch = g.node("TextureSampleParameter2D", {"UVs": far}, parameter_name="Patches", texture=texture("Rock_BC"), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    blend = g.node("Saturate", {"": g.node("Add", {"A": g.times((patch, "G"), g.number("Contrast", 9)), "B": g.number("Balance", -1.3)})})
    base = g.lerp((g.sample("BC", "ForestFloor_BC", uv), "RGB"), (g.sample("SecondBC", "Moss_BC", uv), "RGB"), blend)
    shade = g.lerp(g.node("Constant", r=.72), g.node("Constant", r=1.1), (patch, "R"))
    bumps = g.lerp((g.sample("N", "ForestFloor_N", uv, True), "RGB"), (g.sample("SecondN", "Moss_N", uv, True), "RGB"), blend)
    ground = g.finish(BASE_COLOR=g.times(base, shade), NORMAL=bumps, ROUGHNESS=g.number("Roughness", .95), SPECULAR=g.number("Specular", .2))

    # Leaves on cards, and grass made of real blades
    foliage = dict(two_sided=True, used_with_nanite=True, shading_model=unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE)
    g = Graph("M_Leaves", blend_mode=unreal.BlendMode.BLEND_MASKED, opacity_mask_clip_value=.4, **foliage)
    leaf = g.sample("BC", "Leaves_BC")
    base = g.times(g.times((leaf, "RGB"), g.colour("Tint", 1, 1, 1)), g.times((g.node("VertexColor"), "G"), g.variation(.75, 1.15)))
    leaves = g.finish(BASE_COLOR=base, OPACITY_MASK=(leaf, "A"), SUBSURFACE_COLOR=g.times(base, g.number("Glow", .6)), ROUGHNESS=g.number("Roughness", .75),
                      SPECULAR=g.node("Constant", r=.15), WORLD_POSITION_OFFSET=g.wind(3))
    g = Graph("M_Grass", **foliage)
    tone = g.lerp(g.colour("Dry", .125, .145, .035), g.colour("Fresh", .06, .105, .018), g.node("PerInstanceRandom"))
    base = g.times(tone, (g.node("VertexColor"), "G"))
    g.finish(BASE_COLOR=base, SUBSURFACE_COLOR=g.times(base, g.number("Glow", .7)), ROUGHNESS=g.node("Constant", r=.8), SPECULAR=g.node("Constant", r=.15), WORLD_POSITION_OFFSET=g.wind(4))

    def instance(name, parent, textures=None, tint=None, **numbers):
        made = asset("MI_" + name, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        edit.set_material_instance_parent(made, parent)
        for parameter, value in (textures or {}).items():
            edit.set_material_instance_texture_parameter_value(made, parameter, texture(value))
        for parameter, value in numbers.items():
            edit.set_material_instance_scalar_parameter_value(made, parameter, value)
        if tint:
            edit.set_material_instance_vector_parameter_value(made, "Tint", unreal.LinearColor(*tint, 1))
        edit.update_material_instance(made)
        assets.save_loaded_asset(made)

    pair = lambda name: {"BC": name + "_BC", "N": name + "_N"}
    instance("Bark", surface, pair("Bark"), Moss=.35)
    instance("BirchBark", surface, pair("BirchBark"), Moss=.2)
    instance("Rock", surface, pair("Rock"), Moss=.85)
    instance("Concrete", surface, pair("Concrete"))
    instance("Planks", surface, pair("Planks"), Roughness=.8)
    for name, tint in dict(Blue=(.05, .13, .24), Red=(.33, .055, .035), Green=(.07, .17, .10), Orange=(.50, .17, .03), Grey=(.30, .31, .32)).items():
        instance("Paint" + name, surface, pair("Paint"), tint, Roughness=.55, Specular=.5)
    instance("Ground", ground)
    instance("Asphalt", ground, {**pair("Asphalt"), "SecondBC": "Concrete_BC", "SecondN": "Concrete_N"}, Balance=-2.6)
    instance("SpruceBranch", leaves, {"BC": "SpruceBranch_BC"}, Roughness=.85)
    instance("Fern", leaves, {"BC": "SpruceBranch_BC"}, (1.3, 1.6, .9))
    instance("Leaves", leaves, {"BC": "Leaves_BC"})


def material_for(mesh, slot):
    name = "MI_Fern" if mesh == "SM_Fern" else {"Grass": "M_Grass", "Paint": "MI_PaintGrey"}.get(slot, "MI_" + slot)
    return unreal.load_asset(f"{DEST}/Materials/{name}")


def import_meshes():
    for path in sorted(glob.glob(f"{HERE}/SM_*.fbx")):
        ui = unreal.FbxImportUI()
        ui.set_editor_properties(dict(import_mesh=True, import_as_skeletal=False, import_materials=False, import_textures=False, import_animations=False,
                                      automated_import_should_detect_type=False, mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH))
        ui.static_mesh_import_data.set_editor_properties(dict(combine_meshes=True, auto_generate_collision=False, vertex_color_import_option=unreal.VertexColorImportOption.REPLACE,
                                                              normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS))
        mesh = import_file(path, "Meshes", ui)
        name = mesh.get_name()
        for index, slot in enumerate(mesh.get_editor_property("static_materials")):
            mesh.set_material(index, material_for(name, str(slot.get_editor_property("material_slot_name"))))
        sways = any(word in name for word in SWAYING)
        # Bullets and feet use the visible triangles
        mesh.get_editor_property("body_setup").set_editor_property("collision_trace_flag", unreal.CollisionTraceFlag.CTF_USE_COMPLEX_AS_SIMPLE)
        nanite = mesh.get_editor_property("nanite_settings")
        nanite.set_editor_properties(dict(enabled=sways, shape_preservation=unreal.NaniteShapePreservation.PRESERVE_AREA))
        mesh.set_editor_property("nanite_settings", nanite)
        box = mesh.get_bounding_box()
        unreal.log(f"MAPS {name} {mesh.get_num_triangles(0)} triangles, x {box.min.x:.0f} to {box.max.x:.0f}, z {box.min.z:.0f} to {box.max.z:.0f}")
        assets.save_loaded_asset(mesh)


# --- Levels ---

class Level:
    """Collects pieces by mesh and material, so each kind becomes one actor that draws them all together."""

    def __init__(self, name, ground=lambda x, y: 0):
        self.path, self.ground, self.groups, self.blocked = f"{MAPS}/{name}", ground, {}, []
        if assets.does_asset_exist(self.path):
            # Empty it instead of deleting it, other assets may point at it
            levels.load_level(self.path)
            actors.destroy_actors([a for a in actors.get_all_level_actors() if not isinstance(a, (unreal.WorldSettings, unreal.Brush))])
        else:
            levels.new_level(self.path)
        world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
        world.get_world_settings().set_editor_property("default_game_mode", unreal.load_class(None, "/Game/Uplink/Blueprints/BP_UplinkGameMode.BP_UplinkGameMode_C"))

    def put(self, mesh, x, y, yaw=0, scale=1, z=0, material=None, tilt=0, radius=0, both=True):
        """Places a piece, and its twin on the other team's side. radius keeps scattered things away from it."""
        for sign in ((1, -1) if both else (1,)):
            at = (x * sign, y * sign)
            turn = yaw + (0 if sign > 0 else 180)
            spot = unreal.Transform(unreal.Vector(*at, self.ground(*at) + z), unreal.Rotator(roll=0, pitch=tilt, yaw=turn), unreal.Vector(scale, scale, scale))
            self.groups.setdefault((mesh, material), []).append(spot)
            if radius:
                self.blocked.append((*at, radius))

    def free(self, x, y, radius):
        return all(math.hypot(x - bx, y - by) > radius + r for bx, by, r in self.blocked)

    def actor(self, cls, label, x=0, y=0, z=0, pitch=0, yaw=0, **properties):
        made = actors.spawn_actor_from_class(cls, unreal.Vector(x, y, z), unreal.Rotator(roll=0, pitch=pitch, yaw=yaw))
        made.set_actor_label(label)
        made.set_editor_properties(properties)
        return made

    def cube(self, label, at, size):
        made = self.actor(unreal.StaticMeshActor, label, *at)
        made.static_mesh_component.set_static_mesh(unreal.load_asset("/Engine/BasicShapes/Cube"))
        made.set_actor_scale3d(unreal.Vector(*size))
        return made

    def start(self, tag, index, x, y, yaw):
        self.actor(unreal.PlayerStart, f"Start_{tag}_{index}", x, y, self.ground(x, y) + 100, yaw=yaw, player_start_tag=tag)

    def starts(self, spots, targets):
        """spots are team 0's side. Everyone starts out facing the middle."""
        for index, (x, y) in enumerate(spots):
            yaw = math.degrees(math.atan2(-y * .4, -x))
            self.start("Team0", index, x, y, yaw)
            self.start("Team1", index, -x, -y, yaw + 180)
            self.blocked += [(x, y, 170), (-x, -y, 170)]
        for index, (x, y) in enumerate(targets):
            self.start("Target", index, x, y, 180)
            self.blocked.append((x, y, 90))

    def walls(self, half_x, half_y):
        """Stops players but not bullets, and cannot be seen."""
        for label, x, y, sx, sy in (("X_A", half_x + 50, 0, 1, half_y / 50 + 4), ("X_B", -half_x - 50, 0, 1, half_y / 50 + 4),
                                    ("Y_A", 0, half_y + 50, half_x / 50 + 4, 1), ("Y_B", 0, -half_y - 50, half_x / 50 + 4, 1)):
            wall = self.cube("Edge_" + label, (x, y, 900), (sx, sy, 24))
            wall.set_actor_hidden_in_game(True)
            wall.static_mesh_component.set_editor_property("cast_shadow", False)
            wall.static_mesh_component.set_collision_profile_name("InvisibleWall")

    def light(self, pitch, yaw, lux, colour, fog, fog_colour, sky):
        sun = self.actor(unreal.DirectionalLight, "Sun", z=1500, pitch=pitch, yaw=yaw).light_component
        sun.set_mobility(unreal.ComponentMobility.MOVABLE)
        sun.set_intensity(lux)
        sun.set_light_color(unreal.LinearColor(*colour, 1))
        sun.set_editor_properties(dict(atmosphere_sun_light=True, light_source_angle=1.2))
        self.actor(unreal.SkyAtmosphere, "Sky")
        self.actor(unreal.VolumetricCloud, "Clouds")
        glow = self.actor(unreal.SkyLight, "SkyLight", z=1000).light_component
        glow.set_mobility(unreal.ComponentMobility.MOVABLE)
        glow.set_editor_properties(dict(real_time_capture=True, intensity=sky))
        mist = self.actor(unreal.ExponentialHeightFog, "Fog").component
        mist.set_editor_properties(dict(fog_density=fog, fog_height_falloff=.15, fog_inscattering_luminance=unreal.LinearColor(*fog_colour, 1)))
        # Narrow limits, so looking at the sky or into a dark corner never blinds anyone. The shade is kept bright, or players in it cannot be seen
        volume = self.actor(unreal.PostProcessVolume, "Look", unbound=True)
        look = volume.get_editor_property("settings")
        look.set_editor_properties(dict(override_auto_exposure_min_brightness=True, auto_exposure_min_brightness=.5,
                                        override_auto_exposure_max_brightness=True, auto_exposure_max_brightness=1.2,
                                        override_auto_exposure_bias=True, auto_exposure_bias=1.3))
        volume.set_editor_property("settings", look)

    def finish(self):
        for (mesh_name, material), spots in self.groups.items():
            made = self.actor(unreal.Actor, mesh_name + (f"_{material}" if material else ""))
            root = subobjects.k2_gather_subobject_data_for_instance(made)[0]
            handle, problem = subobjects.add_new_subobject(unreal.AddNewSubobjectParams(parent_handle=root, new_class=unreal.InstancedStaticMeshComponent))
            assert problem.is_empty(), problem
            pieces = made.get_component_by_class(unreal.InstancedStaticMeshComponent)
            pieces.set_static_mesh(unreal.load_asset(f"{DEST}/Meshes/SM_{mesh_name}"))
            if material:
                pieces.set_material(0, unreal.load_asset(f"{DEST}/Materials/MI_{material}"))
            sways = any(word in mesh_name for word in SWAYING)
            pieces.set_collision_profile_name("NoCollision" if sways else "BlockAll")
            pieces.set_editor_property("can_character_step_up_on", unreal.CanBeCharacterBase.ECB_NO if sways else unreal.CanBeCharacterBase.ECB_YES)
            if sways:
                # Swaying far away costs a lot and cannot be seen, and it must not redraw the shadows every frame
                pieces.set_editor_property("world_position_offset_disable_distance", 2000)
                pieces.set_editor_property("shadow_cache_invalidation_behavior", unreal.ShadowCacheInvalidationBehavior.STATIC)
            if "Grass" in mesh_name:
                pieces.set_editor_property("cast_shadow", False)
            if mesh_name == "GrassShort":  # never the tall grass, or a scope would show who lies in it
                pieces.set_cull_distances(5000, 6000)
            pieces.add_instances(spots, False, True)
        assert levels.save_current_level()
        unreal.log(f"MAPS {self.path} saved, {sum(map(len, self.groups.values()))} pieces")


def build_forest():
    random.seed(11)
    level = Level("Lvl_Forest", height)
    # The middle is laid out by hand and is where normal matches start. It was drawn for a smaller map, so spread it out
    wide, deep = 3800 / 2800, 2800 / 2000
    in_middle = lambda x, y: abs(x) < 3800 and abs(y) < 2800
    spread = lambda spots: [(x * wide, y * deep, *rest) for x, y, *rest in spots]
    level.starts(spread([(-2600, -1550), (-2450, -950), (-2620, -300), (-2500, 350), (-2600, 1000), (-2400, 1600)]),
                 spread([(-900, 250), (200, 800), (350, -700), (1400, 250), (1500, -1000), (-200, -1500)]))

    # Cover that stops bullets, on team 0's side. The big rocks break every line between the two ends
    for mesh, x, y, yaw, scale, radius in (
            ("Rock_A", -2050, -250, 80, 1.25, 260), ("Rock_B", -2000, 300, 95, 1.15, 290), ("Rock_B", -1900, -1040, 85, 1.15, 280), ("Rock_B", -1950, 960, 88, 1.1, 250),
            ("Rock_A", -1900, 1510, 90, 1.1, 250), ("Rock_A", -1980, -1410, 90, 1.15, 250),
            ("Rock_A", -1150, -560, 30, 1, 220), ("Rock_B", -1050, 850, 120, 1, 250), ("Rock_C", -1350, 150, 0, 1.1, 150), ("Rock_C", -900, -1450, 40, 1.15, 150),
            ("Rock_B", -420, -950, 75, .9, 230), ("Rock_A", -380, 1500, 10, .85, 200),
            ("Log", -700, -130, 70, 1, 240), ("Log", -1450, -950, 15, 1, 240), ("Stump", -700, 560, 0, 1, 90), ("Stump", -1600, 700, 50, .9, 90), ("Stump", -250, -420, 90, 1, 90)):
        if x < -1850:  # the rocks that hide the starts stay close to them
            x, scale = x - 110, scale * 1.15
        level.put(mesh, x * wide, y * deep, yaw, scale, radius=radius)
    level.put("Rock_A", 0, 0, 25, 1.3, radius=280, both=False)  # the landmark in the middle

    # Ghillie hunts start anywhere, looking anywhere. The game picks two that are far apart and hidden from each other
    hunt = []
    while len(hunt) < 40:
        x, y = random.uniform(400 - HALF_X, HALF_X - 400), random.uniform(400 - HALF_Y, HALF_Y - 400)
        if level.free(x, y, 260) and all(math.hypot(x - hx, y - hy) > 1100 for hx, hy in hunt):
            level.start("Hunt", len(hunt), x, y, random.uniform(0, 360))
            level.blocked += [(x, y, 260), (-x, -y, 260)]  # the mirrored pieces below must miss it too
            hunt.append((x, y))

    # Cover around the middle, the same on both sides
    for mesh, count, radius in (("Rock_A", 20, 250), ("Rock_B", 20, 280), ("Rock_C", 16, 150), ("Log", 16, 240), ("Stump", 20, 90)):
        placed = 0
        while placed < count:
            x, y = random.uniform(-HALF_X, 0), random.uniform(-HALF_Y, HALF_Y)
            if not in_middle(x, y) and level.free(x, y, radius):
                level.put(mesh, x, y, random.uniform(0, 360), random.uniform(.9, 1.3), radius=radius)
                placed += 1

    # Patches of tall grass deep enough to lie down in: centre and size
    patches = [(-1000, 420, 330, 260), (-1450, -520, 340, 260), (-520, -1330, 380, 240), (-820, 1320, 330, 300), (-150, 620, 260, 330), (-1700, 1000, 220, 220), (-2250, -700, 260, 200), (-1250, -1700, 420, 200)]
    patches = [(x, y, a * 1.2, b * 1.2) for x, y, a, b in spread(patches)]
    while len(patches) < 38:
        x, y = random.uniform(-HALF_X, 0), random.uniform(-HALF_Y, HALF_Y)
        if not in_middle(x, y):
            patches.append((x, y, random.uniform(300, 560), random.uniform(260, 420)))
    patches += [(-x, -y, a, b) for x, y, a, b in patches]
    in_patch = lambda x, y, grow=1.0: any(((x - px) / (a * grow)) ** 2 + ((y - py) / (b * grow)) ** 2 < 1 for px, py, a, b in patches)
    for i in range(-97, 98):
        for j in range(-71, 72):
            x, y = i * 78 + random.uniform(-25, 25), j * 78 + random.uniform(-25, 25)
            if in_patch(x, y, random.uniform(.9, 1.05)) and level.free(x, y, -120):
                level.put("GrassTall", x, y, random.uniform(0, 360), random.uniform(.9, 1.08), both=False)

    # Trees, thin enough in the middle to see between and thick around the edge
    trees = ("Spruce_A", "Spruce_B", "Spruce_C", "Birch_A", "Birch_B")
    def tree(x, y, radius, both):
        kind, yaw, scale = random.choice(trees), random.uniform(0, 360), random.uniform(.9, 1.15)
        level.put(kind + "_Trunk", x, y, yaw, scale, radius=radius, both=both)
        level.put(kind + "_Leaves", x, y, yaw, scale, both=both)
    placed = 0
    for _ in range(32000):
        x, y = random.uniform(-HALF_X, -40), random.uniform(-HALF_Y, HALF_Y)
        if placed < 184 and level.free(x, y, 170):
            tree(x, y, 230, True)
            placed += 1
    for _ in range(12500):
        x, y = random.uniform(-HALF_X - 3400, HALF_X + 3400), random.uniform(-HALF_Y - 3400, HALF_Y + 3400)
        outside = max(abs(x) - HALF_X, abs(y) - HALF_Y)
        if outside > 120 and level.free(x, y, 130 + outside * .03):
            tree(x, y, 130, False)

    # Undergrowth: bushes along the edge and here and there inside, ferns, small stones and short grass
    for _ in range(720):
        along = random.uniform(0, 1)
        side = random.choice((-1, 1))
        x, y = (random.uniform(-HALF_X, HALF_X), side * (HALF_Y + random.uniform(60, 420))) if along < .58 else (side * (HALF_X + random.uniform(60, 420)), random.uniform(-HALF_Y, HALF_Y))
        level.put("Bush_A", x, y, random.uniform(0, 360), random.uniform(.9, 1.5), both=False)
    for mesh, count, room, low, high in (("Bush_A", 150, 60, .8, 1.1), ("Fern", 960, 10, .7, 1.25), ("Rock_D", 160, 160, .5, 1.1)):
        for _ in range(count):
            x, y = random.uniform(-HALF_X, 0), random.uniform(-HALF_Y, HALF_Y)
            if level.free(x, y, room - 130) if mesh != "Bush_A" else level.free(x, y, room):
                level.put(mesh, x, y, random.uniform(0, 360), random.uniform(low, high))
    for i in range(-82, 83):
        for j in range(-60, 61):
            x, y = i * 92 + random.uniform(-40, 40), j * 92 + random.uniform(-40, 40)
            if math.sin(x / 300) + math.cos(y / 260 + 1) + random.uniform(-.8, .8) > -.35 and not in_patch(x, y, .8):
                level.put("GrassShort", x, y, random.uniform(0, 360), random.uniform(.7, 1.3), both=False)

    level.put("ForestGround", 0, 0, z=-height(0, 0), both=False)
    level.walls(HALF_X, HALF_Y)
    level.light(-50, 52, 6, (1, .95, .86), .03, (.05, .065, .07), 8)
    level.finish()


def build_field():
    """The ghillie hunt map, on the same ground as the forest: an open field of knee-high grass with a thin belt of trees around it."""
    random.seed(23)
    level = Level("Lvl_Field", height)
    in_field = lambda x, y, grow=1.0: (x / 5200) ** 2 + (y / 3700) ** 2 < grow
    anywhere = lambda: (random.uniform(-HALF_X, 0), random.uniform(-HALF_Y, HALF_Y))

    # Both players start among the trees. The game picks two places that are far apart and hidden from each other
    hunt = []
    while len(hunt) < 40:
        x, y = random.uniform(400 - HALF_X, HALF_X - 400), random.uniform(400 - HALF_Y, HALF_Y - 400)
        if not in_field(x, y, 1.12) and level.free(x, y, 260) and all(math.hypot(x - hx, y - hy) > 900 for hx, hy in hunt):
            level.start("Hunt", len(hunt), x, y, random.uniform(0, 360))
            level.blocked += [(x, y, 260), (-x, -y, 260)]  # the mirrored pieces below must miss it too
            hunt.append((x, y))

    # A little hard cover. Rocks are rare, and the field only has a few logs and stumps
    for mesh, count, radius, inside in (("Rock_A", 4, 250, False), ("Rock_B", 4, 280, False), ("Rock_C", 5, 150, False), ("Log", 9, 240, False), ("Stump", 8, 90, False), ("Log", 4, 240, True), ("Stump", 5, 90, True)):
        placed = 0
        while placed < count:
            x, y = anywhere()
            if in_field(x, y) == inside and level.free(x, y, radius):
                level.put(mesh, x, y, random.uniform(0, 360), random.uniform(.9, 1.3), radius=radius)
                placed += 1

    # Long grass over the whole field, low enough to aim over when lying down, and patches that hide a lying player
    patches = []
    while len(patches) < 26:
        patches.append((*anywhere(), random.uniform(300, 560), random.uniform(260, 420)))
    patches += [(-x, -y, a, b) for x, y, a, b in patches]
    in_patch = lambda x, y, grow=1.0: any(((x - px) / (a * grow)) ** 2 + ((y - py) / (b * grow)) ** 2 < 1 for px, py, a, b in patches)
    for i in range(-97, 98):
        for j in range(-71, 72):
            x, y = i * 78 + random.uniform(-25, 25), j * 78 + random.uniform(-25, 25)
            if not level.free(x, y, -120):
                continue
            if in_patch(x, y, random.uniform(.9, 1.05)):
                level.put("GrassTall", x, y, random.uniform(0, 360), random.uniform(.9, 1.08), both=False)
            elif not in_field(x, y) and random.random() < .6:
                level.put("GrassShort", x, y, random.uniform(0, 360), random.uniform(.8, 1.5), both=False)
    for i in range(-96, 97):  # smaller tufts stand closer together
        for j in range(-69, 70):
            x, y = i * 57 + random.uniform(-16, 16), j * 57 + random.uniform(-16, 16)
            if in_field(x, y, random.uniform(.9, 1.1)) and not in_patch(x, y, .95) and level.free(x, y, -120):
                level.put("GrassTall", x, y, random.uniform(0, 360), random.uniform(.48, .64), both=False)

    def tree(x, y, radius, both):
        kind, yaw, scale = random.choice(("Spruce_A", "Spruce_B", "Spruce_C", "Birch_A", "Birch_B")), random.uniform(0, 360), random.uniform(.9, 1.15)
        level.put(kind + "_Trunk", x, y, yaw, scale, radius=radius, both=both)
        level.put(kind + "_Leaves", x, y, yaw, scale, both=both)
    for count, inside in ((6, True), (100, False)):
        placed = 0
        for _ in range(16000):
            x, y = anywhere()
            if placed < count and in_field(x, y) == inside and level.free(x, y, 170):
                tree(x, y, 230, True)
                placed += 1
    # Thick past the edge, so the map never looks empty behind the walls
    for _ in range(12500):
        x, y = random.uniform(-HALF_X - 3400, HALF_X + 3400), random.uniform(-HALF_Y - 3400, HALF_Y + 3400)
        outside = max(abs(x) - HALF_X, abs(y) - HALF_Y)
        if outside > 120 and level.free(x, y, 130 + outside * .03):
            tree(x, y, 130, False)

    for mesh, count, room, low, high in (("Bush_A", 130, 60, .8, 1.1), ("Fern", 600, -120, .7, 1.25), ("Rock_D", 40, 30, .5, 1.1)):
        for _ in range(count):
            x, y = anywhere()
            if not in_field(x, y) and level.free(x, y, room):
                level.put(mesh, x, y, random.uniform(0, 360), random.uniform(low, high))

    level.put("ForestGround", 0, 0, z=-height(0, 0), both=False)
    level.walls(HALF_X, HALF_Y)
    level.light(-50, 52, 6, (1, .95, .86), .03, (.05, .065, .07), 8)
    level.finish()


def build_yard():
    random.seed(5)
    level = Level("Lvl_Yard")
    half_x, half_y = 2150, 1500
    paints = ("PaintBlue", "PaintRed", "PaintGreen", "PaintOrange", "PaintGrey")
    level.starts([(-1980, -1300), (-1950, -780), (-1980, -250), (-1960, 300), (-1980, 830), (-1940, 1320)],
                 [(-800, 0), (250, 620), (350, -620), (1300, 180), (1250, -900), (-250, -1250)])

    for mesh, x, y, yaw, z, paint in (
            ("Container", -1560, -520, 90, 0, "PaintBlue"), ("Container", -1560, 560, 90, 0, "PaintRed"), ("Container", -1180, 1130, 0, 0, "PaintGreen"),
            ("Container", -1230, -1270, 4, 0, "PaintOrange"), ("Container", -560, 640, 90, 0, "PaintGrey"), ("ContainerOpen", -690, -560, 0, 0, "PaintGreen"),
            ("Container", -1180, 1130, 0, 259, "PaintBlue"), ("Container", -1560, -520, 90, 259, "PaintGrey")):
        level.put(mesh, x, y, yaw, z=z, material=paint)
    # The landmark: an open container through the middle with another one across it
    level.put("ContainerOpen", 0, 0, 90, material="PaintRed", both=False)
    level.put("Container", 0, 0, 22, z=259, material="PaintOrange", both=False)

    for mesh, x, y, yaw, z in (
            ("Barrier", -420, -50, 90, 0), ("Barrier", -1000, 30, 80, 0), ("Barrier", -160, 960, 90, 0), ("Barrier", -700, 1260, 75, 0), ("Barrier", -420, -1080, 90, 0),
            ("Barrier", -1500, 20, 90, 0), ("Crate", -1120, 420, 10, 0), ("Crate", -1000, 440, 32, 0), ("Crate", -1110, 425, 50, 84), ("Crate", -800, -900, 0, 0), ("Crate", -240, 480, 15, 0),
            ("Crate", -1560, 1000, 20, 0), ("Crate", -1500, -960, 75, 0), ("Crate", -60, 1380, 5, 0), ("Crate", -60, 1380, 30, 84), ("Crate", -1120, -300, 40, 0)):
        level.put(mesh, x, y, yaw, z=z)
    for x, y, paint in ((-860, 480, "PaintBlue"), (-800, 535, "PaintRed"), (-880, 560, "PaintBlue"), (-330, -780, "PaintOrange"), (-395, -800, "PaintOrange"), (-1260, -700, "PaintGreen"), (-1750, 1400, "PaintRed")):
        level.put("Barrel", x, y, random.uniform(0, 360), material=paint)

    # The edge: containers stacked two and three high
    for floor in range(3):
        for i in range(-4, 5):
            for side in (-1, 1):
                if floor < 2 or random.random() < .45:
                    level.put("Container", i * 622 + floor * 40, side * (half_y + 125), random.choice((0, 180)), z=floor * 259, material=random.choice(paints), both=False)
        for i in range(-2, 3):
            for side in (-1, 1):
                if floor < 2 or random.random() < .45:
                    level.put("Container", side * (half_x + 125), i * 622 + floor * 30, 90, z=floor * 259, material=random.choice(paints), both=False)

    floor = level.cube("Ground", (0, 0, -50), (400, 400, 1))
    floor.static_mesh_component.set_material(0, unreal.load_asset(f"{DEST}/Materials/MI_Asphalt"))
    level.walls(half_x, half_y)
    level.light(-40, 128, 7, (1, .9, .77), .02, (.05, .06, .075), 2.5)
    level.finish()


def add_arena_starts():
    """More places to start from behind the same screens and boxes as before."""
    levels.load_level(f"{MAPS}/Lvl_Arena")
    have = {a.get_actor_label() for a in actors.get_all_level_actors()}
    for index, (x, y) in enumerate(((-2450, -1350), (-2450, 1350), (-2400, 0), (-2420, 700)), 2):
        for team, sign in ((0, 1), (1, -1)):
            label = f"Start_Team{team}_{index}"
            if label not in have:
                made = actors.spawn_actor_from_class(unreal.PlayerStart, unreal.Vector(x * sign, y * sign, 100), unreal.Rotator(roll=0, pitch=0, yaw=0 if team == 0 else 180))
                made.set_actor_label(label)
                made.set_editor_property("player_start_tag", f"Team{team}")
    assert levels.save_current_level()


STEPS = dict(textures=import_textures, materials=make_materials, meshes=import_meshes, forest=build_forest, field=build_field, yard=build_yard, arena=add_arena_starts)
for step in sys.argv[1:] or STEPS:
    STEPS[step]()
