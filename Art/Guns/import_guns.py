# Imports the gun bodies, parts and textures, makes their materials and points the weapon data at them.
# Run with the editor closed: UnrealEditor-Cmd LastUplink.uproject -run=pythonscript -script=<this file> -EnablePlugins=PythonScriptPlugin -AllowCommandletRendering
# Add names after the script path to import only those, for example -script="<this file> Parts"

import glob
import os
import sys
import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
DEST = "/Game/Uplink/Weapons"
ANIMS = "/Game/Characters/Mannequins/Anims"
# Textures from build_guns.py. ORM holds occlusion, roughness and metallic in its red, green and blue channels
TEXTURES = {
    "BC": (unreal.TextureCompressionSettings.TC_DEFAULT, unreal.MaterialSamplerType.SAMPLERTYPE_COLOR),
    "N": (unreal.TextureCompressionSettings.TC_NORMALMAP, unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL),
    "ORM": (unreal.TextureCompressionSettings.TC_MASKS, unreal.MaterialSamplerType.SAMPLERTYPE_MASKS),
}
# reload_hand: from that grip to the magazine or the loading port, in the gun's space
# left_hand: where the idle pose has the left grip in the right hand's space, and where the gun wants it
GUNS = {
    "Rifle": dict(hide_left_arm=True, reload_hand=(0, -16, -15), left_hand=((8.4, 33.3, -2.5), (0, 33, 6.0)), idle_anim="Rifle/MF_Rifle_Idle_ADS", sight_offset=(0, 17, 14.6), eye_relief=24, hip_offset=(22, 11, -18),
                  bloom_per_shot=0.35, bloom_max=2.8, bloom_recovery=7, recoil_pitch=0.6, recoil_yaw=0.3),
    "Pistol": dict(hide_left_arm=False, reload_hand=(0, -3, -9), left_hand=None, idle_anim="Pistol/MF_Pistol_Idle_ADS", sight_offset=(0, -4.25, 11.72), eye_relief=32, hip_offset=(42, 12, -18),
                   bloom_per_shot=0.7, bloom_max=2.5, bloom_recovery=6, recoil_pitch=1.1, recoil_yaw=0.3),
    # The rest are made here from nothing, so they list every stat. They borrow the rifle's animations
    "Shotgun": dict(display_name="Shotgun", hide_left_arm=True, reload_hand=(0, -20, -5), loads_shells=True, left_hand=((8.4, 33.3, -2.5), (0, 33, 6.0)), idle_anim="Rifle/MF_Rifle_Idle_ADS", sight_offset=(0, 2.15, 13.3), eye_relief=24, hip_offset=(22, 11, -18),
                    damage=13, head_multiplier=1.25, pellets=9, pellet_spread=3.2, fire_rate=1.1, magazine_size=6, reload_seconds=2.8, falloff_start=600, falloff_end=2000, min_damage_scale=0.25,
                    hip_spread=1.0, aim_spread=0.3, move_spread=1.0, bloom_per_shot=0.5, bloom_max=0.5, bloom_recovery=4, recoil_pitch=3.2, recoil_yaw=0.6, aim_seconds=0.2),
    "Sniper": dict(display_name="Sniper rifle", hide_left_arm=True, reload_hand=(0, -21, -7), left_hand=((8.4, 33.3, -2.5), (0, 33, 6.0)), idle_anim="Rifle/MF_Rifle_Idle_ADS", sight_offset=(0, -8.5, 14.8), eye_relief=10, hip_offset=(22, 11, -18),
                   damage=90, head_multiplier=2.5, fire_rate=0.8, magazine_size=5, reload_seconds=2.6, falloff_start=5000, falloff_end=10000, min_damage_scale=0.85,
                   hip_spread=5, aim_spread=0, move_spread=5, bloom_per_shot=1, bloom_max=1, bloom_recovery=5, recoil_pitch=3.0, recoil_yaw=0.4, aim_seconds=0.35),
    "Smg": dict(display_name="Submachine gun", hide_left_arm=True, reload_hand=(0, -20, -14), left_hand=((8.4, 33.3, -2.5), (0, 33, 6.0)), idle_anim="Rifle/MF_Rifle_Idle_ADS", sight_offset=(0, -0.4, 13.3), eye_relief=24, hip_offset=(22, 11, -18),
                damage=21, head_multiplier=2.5, fire_rate=15, automatic=True, magazine_size=30, reload_seconds=1.9, falloff_start=900, falloff_end=2500, min_damage_scale=0.5,
                hip_spread=1.1, aim_spread=0.35, move_spread=0.8, bloom_per_shot=0.25, bloom_max=2.4, bloom_recovery=8, recoil_pitch=0.4, recoil_yaw=0.35, aim_seconds=0.14),
    "Marksman": dict(display_name="Marksman rifle", hide_left_arm=True, reload_hand=(0, -21, -10), left_hand=((8.4, 33.3, -2.5), (0, 33, 6.0)), idle_anim="Rifle/MF_Rifle_Idle_ADS", sight_offset=(0, -6, 14.9), eye_relief=10, hip_offset=(22, 11, -18),
                     damage=45, head_multiplier=2.5, fire_rate=3.5, magazine_size=15, reload_seconds=2.3, falloff_start=4000, falloff_end=8000, min_damage_scale=0.9,
                     hip_spread=3.5, aim_spread=0.03, move_spread=4, bloom_per_shot=0.6, bloom_max=1.8, bloom_recovery=4, recoil_pitch=1.5, recoil_yaw=0.35, aim_seconds=0.27),
}
# What the parts a gun comes with need besides a mesh. cycle: how a pump or bolt moves between shots
STANDARD = {
    "Shotgun": {"Handguard": dict(cycle_offset=(0, -7.5, 0))},
    "Sniper": {"Bolt": dict(cycle_offset=(0, -7, 0), cycle_turn=-60),
               "Optic": dict(optic=True, sight_offset=(0, -13.5, 3.2), eye_relief=10, scope_fov=16)},
    "Marksman": {"Optic": dict(optic=True, sight_offset=(0, -11, 3.0), eye_relief=10, scope_fov=24)},
}
# Parts a player can choose, by mesh name. The numbers multiply the gun's stats, and every part needs an upside and a downside.
# sight: the centre of an optic's window measured from its mount
OPTIONS = {
    "Rifle": {
        "Optic_RedDot": dict(display_name="Red dot", optic=True, sight_offset=(0, 1.95, 4.1), eye_relief=18, aim_time_scale=1.1),
        "Muzzle_Suppressor": dict(display_name="Suppressor", suppressor=True, range_scale=0.75, aim_time_scale=1.1),
        "Muzzle_Compensator": dict(display_name="Compensator", recoil_scale=0.85, hip_spread_scale=1.25),
        "Underbarrel_Vertical": dict(display_name="Vertical foregrip", recoil_scale=0.85, aim_time_scale=1.15),
        "Magazine_Short": dict(display_name="Short", magazine_scale=2 / 3, reload_time_scale=0.75),
        "Magazine_Extended": dict(display_name="Extended", magazine_scale=4 / 3, reload_time_scale=1.25),
        "Grip_Slim": dict(display_name="Slim grip", aim_time_scale=0.8, recoil_scale=1.1),
        "Grip_Target": dict(display_name="Target grip", hip_spread_scale=0.8, aim_time_scale=1.15),
    },
    "Pistol": {
        "Optic_RedDot": dict(display_name="Red dot", optic=True, sight_offset=(0, 1.15, 2.0), eye_relief=30, aim_time_scale=1.1),
        "Muzzle_Suppressor": dict(display_name="Suppressor", suppressor=True, range_scale=0.75, aim_time_scale=1.1),
        "Magazine_Extended": dict(display_name="Extended", magazine_scale=1.5, reload_time_scale=1.25),
    },
}
# The same for the parts that share the second set of textures
EXTRAS = {
    "Rifle": {
        "Optic_Scope": dict(display_name="Scope", optic=True, sight_offset=(0, -9, 4.1), eye_relief=10, scope_fov=32, aim_time_scale=1.3),
        "Underbarrel_Angled": dict(display_name="Angled foregrip", aim_time_scale=0.85, recoil_scale=1.1),
    },
    "Pistol": {
        "Muzzle_Compensator": dict(display_name="Compensator", recoil_scale=0.75, hip_spread_scale=1.25),
        "Underbarrel_Weight": dict(display_name="Front weight", hip_spread_scale=0.8, aim_time_scale=1.15),
    },
    "Shotgun": {
        "Optic_RedDot": dict(display_name="Red dot", optic=True, sight_offset=(0, 3.05, 3.6), eye_relief=18, aim_time_scale=1.1),
        "Muzzle_Choke": dict(display_name="Choke", pellet_spread_scale=0.75, aim_time_scale=1.2),
        "Magazine_Extended": dict(display_name="Long tube", magazine_scale=4 / 3, reload_time_scale=1.25),
        "Stock_Short": dict(display_name="No stock", aim_time_scale=0.75, recoil_scale=1.35),
    },
    "Sniper": {
        "Optic_Short": dict(display_name="Short scope", optic=True, sight_offset=(0, -10, 2.6), eye_relief=10, scope_fov=32, aim_time_scale=0.75, range_scale=0.8),
        "Muzzle_Suppressor": dict(display_name="Suppressor", suppressor=True, range_scale=0.6, aim_time_scale=1.1),
        "Muzzle_Brake": dict(display_name="Muzzle brake", recoil_scale=0.65, aim_time_scale=1.1),
        "Magazine_Extended": dict(display_name="Extended", magazine_scale=1.6, reload_time_scale=1.25),
        "Underbarrel_Bipod": dict(display_name="Folded bipod", recoil_scale=0.75, hip_spread_scale=1.25),
    },
}
# And the third
EXTRAS2 = {
    "Smg": {
        "Optic_RedDot": dict(display_name="Red dot", optic=True, sight_offset=(0, 3.05, 3.6), eye_relief=18, aim_time_scale=1.1),
        "Muzzle_Suppressor": dict(display_name="Suppressor", suppressor=True, range_scale=0.75, aim_time_scale=1.1),
        "Magazine_Extended": dict(display_name="Extended", magazine_scale=4 / 3, reload_time_scale=1.25),
        "Stock_Short": dict(display_name="No stock", aim_time_scale=0.75, recoil_scale=1.35),
    },
    "Marksman": {
        "Optic_RedDot": dict(display_name="Red dot", optic=True, sight_offset=(0, 3.05, 2.6), eye_relief=18, aim_time_scale=0.75, range_scale=0.8),
        "Muzzle_Suppressor": dict(display_name="Suppressor", suppressor=True, range_scale=0.6, aim_time_scale=1.1),
        "Muzzle_Brake": dict(display_name="Muzzle brake", recoil_scale=0.65, aim_time_scale=1.1),
        "Magazine_Extended": dict(display_name="Extended", magazine_scale=4 / 3, reload_time_scale=1.25),
    },
}
# And the fourth. A handguard with a foregrip replaces the whole handguard, as only the rifle and the pistol have a mount under the barrel
EXTRAS3 = {
    "Rifle": {
        "Optic_Holo": dict(display_name="Holographic sight", optic=True, sight_offset=(0, 2, 4.2), eye_relief=18, hip_spread_scale=0.9, aim_time_scale=1.2),
        "Optic_Prism": dict(display_name="Prism scope", optic=True, sight_offset=(0, -6, 4.2), eye_relief=10, scope_fov=45, aim_time_scale=1.15),
        "Underbarrel_Stubby": dict(display_name="Stubby foregrip", hip_spread_scale=0.8, aim_time_scale=1.1),
        "Stock_Wire": dict(display_name="Wire stock", aim_time_scale=0.8, recoil_scale=1.2),
    },
    "Pistol": {
        "Grip_Target": dict(display_name="Target grip", recoil_scale=0.85, aim_time_scale=1.15),
    },
    "Shotgun": {
        "Optic_Holo": dict(display_name="Holographic sight", optic=True, sight_offset=(0, 3, 3.7), eye_relief=18, hip_spread_scale=0.9, aim_time_scale=1.2),
        "Handguard_Grip": dict(display_name="Pump with grip", recoil_scale=0.8, aim_time_scale=1.15, cycle_offset=(0, -7.5, 0)),
        "Muzzle_Brake": dict(display_name="Muzzle brake", recoil_scale=0.7, pellet_spread_scale=1.15),
    },
    "Sniper": {
        "Optic_Long": dict(display_name="Long scope", optic=True, sight_offset=(0, -14.5, 3.6), eye_relief=10, scope_fov=10, range_scale=1.2, aim_time_scale=1.25),
        "Stock_Light": dict(display_name="Light chassis", aim_time_scale=0.8, recoil_scale=1.25),
    },
    "Smg": {
        "Optic_Holo": dict(display_name="Holographic sight", optic=True, sight_offset=(0, 3, 3.7), eye_relief=18, hip_spread_scale=0.9, aim_time_scale=1.2),
        "Optic_Tube": dict(display_name="Tube sight", optic=True, sight_offset=(0, 1.4, 3.6), eye_relief=18, aim_time_scale=0.95, hip_spread_scale=1.15),
        "Handguard_Vertical": dict(display_name="Vertical foregrip", recoil_scale=0.85, aim_time_scale=1.15),
        "Muzzle_Compensator": dict(display_name="Compensator", recoil_scale=0.8, hip_spread_scale=1.25),
        "Magazine_Drum": dict(display_name="Drum", magazine_scale=5 / 3, reload_time_scale=1.5, aim_time_scale=1.2),
        "Grip_Slim": dict(display_name="Slim grip", aim_time_scale=0.8, recoil_scale=1.1),
    },
    "Marksman": {
        "Optic_Prism": dict(display_name="Prism scope", optic=True, sight_offset=(0, -5, 2.8), eye_relief=10, scope_fov=40, aim_time_scale=0.85, range_scale=0.9),
        "Optic_Long": dict(display_name="Long scope", optic=True, sight_offset=(0, -12, 3.5), eye_relief=10, scope_fov=15, range_scale=1.15, aim_time_scale=1.25),
        "Handguard_Angled": dict(display_name="Angled foregrip", aim_time_scale=0.85, recoil_scale=1.1),
        "Grip_Target": dict(display_name="Target grip", hip_spread_scale=0.8, aim_time_scale=1.15),
        "Stock_Light": dict(display_name="Light stock", aim_time_scale=0.8, recoil_scale=1.2),
    },
}
STATS = ("damage", "head_multiplier", "pellets", "pellet_spread", "fire_rate", "automatic", "magazine_size", "reload_seconds", "falloff_start", "falloff_end", "min_damage_scale",
         "hip_spread", "aim_spread", "move_spread", "bloom_per_shot", "bloom_max", "bloom_recovery", "recoil_pitch", "recoil_yaw", "aim_seconds")

assets = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
edit = unreal.MaterialEditingLibrary


def asset(name, folder, cls, factory):
    path = f"{folder}/{name}"
    return unreal.load_asset(path) if assets.does_asset_exist(path) else tools.create_asset(name, folder, cls, factory)


def import_texture(gun, kind):
    name = f"T_Uplink{gun}_{kind}"
    task = unreal.AssetImportTask()
    task.set_editor_properties(dict(filename=f"{HERE}/Textures/{name}.png", destination_path=f"{DEST}/{gun}", destination_name=name,
                                    automated=True, replace_existing=True, save=False))
    tools.import_asset_tasks([task])
    texture = unreal.load_asset(f"{DEST}/{gun}/{name}")
    texture.set_editor_properties(dict(compression_settings=TEXTURES[kind][0], srgb=kind == "BC",
                                       lod_group=unreal.TextureGroup.TEXTUREGROUP_WEAPON_NORMAL_MAP if kind == "N" else unreal.TextureGroup.TEXTUREGROUP_WEAPON))
    assets.save_loaded_asset(texture)
    return texture


ONLY = sys.argv[1:] or [*GUNS, "Parts", "Extras", "Extras2", "Extras3"]
textures = {name: {kind: import_texture(name, kind) for kind in TEXTURES} for name in ONLY}


def make_material():
    """The material every gun and part shares. Its default textures are the rifle's."""
    parent = asset("M_Gun", DEST + "/Materials", unreal.Material, unreal.MaterialFactoryNew())
    edit.delete_all_material_expressions(parent)
    parent.set_editor_property("used_with_skeletal_mesh", True)
    for i, (kind, outputs) in enumerate({
        "BC": {"RGB": unreal.MaterialProperty.MP_BASE_COLOR},
        "N": {"RGB": unreal.MaterialProperty.MP_NORMAL},
        "ORM": {"R": unreal.MaterialProperty.MP_AMBIENT_OCCLUSION, "G": unreal.MaterialProperty.MP_ROUGHNESS, "B": unreal.MaterialProperty.MP_METALLIC},
    }.items()):
        node = edit.create_material_expression(parent, unreal.MaterialExpressionTextureSampleParameter2D, -400, i * 300)
        node.set_editor_properties(dict(parameter_name=kind, texture=textures["Rifle"][kind], sampler_type=TEXTURES[kind][1]))
        for output, prop in outputs.items():
            edit.connect_material_property(node, output, prop)
    edit.recompile_material(parent)
    assets.save_loaded_asset(parent)
    return parent


parent = make_material() if "Rifle" in ONLY else unreal.load_asset(f"{DEST}/Materials/M_Gun")


def make_instance(name):
    material = asset("MI_Uplink" + name, DEST + "/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    edit.set_material_instance_parent(material, parent)
    for kind, texture in textures[name].items():
        edit.set_material_instance_texture_parameter_value(material, kind, texture)
    assets.save_loaded_asset(material)
    return material


def import_fbx(name, folder, skeletal):
    ui = unreal.FbxImportUI()
    ui.set_editor_properties(dict(import_mesh=True, import_as_skeletal=skeletal, import_materials=False, import_textures=False,
                                  import_animations=False, create_physics_asset=False, automated_import_should_detect_type=False,
                                  mesh_type_to_import=unreal.FBXImportType.FBXIT_SKELETAL_MESH if skeletal else unreal.FBXImportType.FBXIT_STATIC_MESH))
    data = ui.skeletal_mesh_import_data if skeletal else ui.static_mesh_import_data
    data.set_editor_property("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    if not skeletal:
        data.set_editor_properties(dict(combine_meshes=True, auto_generate_collision=False))
    task = unreal.AssetImportTask()
    task.set_editor_properties(dict(filename=f"{HERE}/{name}.fbx", destination_path=f"{DEST}/{folder}", destination_name=name,
                                    automated=True, replace_existing=True, save=True, options=ui))
    tools.import_asset_tasks([task])
    return unreal.load_asset(f"{DEST}/{folder}/{name}")


def import_part(name, folder, material):
    mesh = import_fbx(name, folder, False)
    mesh.set_material(0, material)
    assets.save_loaded_asset(mesh)
    box = mesh.get_bounding_box()
    unreal.log_warning(f"GUN {name} y {box.min.y:.1f}..{box.max.y:.1f} z {box.min.z:.1f}..{box.max.z:.1f}")
    return mesh


def make_part(mount, mesh, values):
    """A part from the plain values in the lists above."""
    values = dict(values, mount=mount, mesh=mesh)
    for key in ("sight_offset", "cycle_offset"):
        if key in values:
            values[key] = unreal.Vector(*values[key])
    if "cycle_turn" in values:
        values["cycle_turn"] = unreal.Rotator(pitch=values["cycle_turn"])
    part = unreal.UplinkWeaponPart()
    part.set_editor_properties(values)
    return part


def weapon_data(gun):
    """The gun's data, new ones with the rifle's animations."""
    path = f"{DEST}/DA_{gun}"
    if assets.does_asset_exist(path):
        return unreal.load_asset(path)
    factory = unreal.DataAssetFactory()
    factory.set_editor_property("data_asset_class", unreal.UplinkWeaponData)
    data = tools.create_asset(f"DA_{gun}", DEST, unreal.UplinkWeaponData, factory)
    rifle = unreal.load_asset(f"{DEST}/DA_Rifle")
    for key in ("walk_anims", "jog_anims", "fall_anim", "reload_anim"):
        data.set_editor_property(key, rifle.get_editor_property(key))
    data.set_editor_property("display_name", GUNS[gun]["display_name"])
    return data


for gun in [name for name in ONLY if name in GUNS]:
    values = GUNS[gun]
    material = make_instance(gun)

    mesh = import_fbx(f"SKM_Uplink{gun}", gun, True)
    slots = []
    for slot in mesh.materials:  # these are copies, so build a new list
        slot = slot.copy()
        slot.set_editor_property("material_interface", material)
        slots.append(slot)
    mesh.set_editor_property("materials", slots)
    assets.save_loaded_asset(mesh)

    parts = []
    for path in sorted(glob.glob(f"{HERE}/SM_Uplink{gun}_*.fbx")):
        name = os.path.splitext(os.path.basename(path))[0]
        if name.count("_") > 2:
            continue  # an optional part, with a variant name after the mount
        mount = name.split("_")[-1]
        parts.append(make_part(mount, import_part(name, gun, material), STANDARD.get(gun, {}).get(mount, {})))

    data = weapon_data(gun)
    stats = data.get_editor_property("stats")
    for key in STATS:
        if key in values:
            stats.set_editor_property(key, values[key])
    grip = unreal.Rotator()
    if values["left_hand"]:
        hand, handguard = (unreal.Vector(*v) for v in values["left_hand"])
        grip = unreal.MathLibrary.quat_find_between_vectors(handguard, hand).rotator()
    data.set_editor_properties(dict(
        parts=parts, grip_rotation=grip, hide_left_arm=values["hide_left_arm"],
        reload_hand_offset=unreal.Vector(*values["reload_hand"]), loads_shells=values.get("loads_shells", False),
        stats=stats, mesh=mesh, idle_anim=unreal.load_asset(f"{ANIMS}/{values['idle_anim']}"),
        sight_offset=unreal.Vector(*values["sight_offset"]), eye_relief=values["eye_relief"], hip_offset=unreal.Vector(*values["hip_offset"])))
    assets.save_loaded_asset(data)

sets = {"Parts": OPTIONS, "Extras": EXTRAS, "Extras2": EXTRAS2, "Extras3": EXTRAS3}
if any(name in ONLY for name in sets):
    materials = {name: make_instance(name) for name in sets if name in ONLY}
    for gun in GUNS:
        parts = []
        for name, options in sets.items():
            for part, values in options.get(gun, {}).items():
                mesh = f"SM_Uplink{gun}_{part}"
                mesh = import_part(mesh, "Parts", materials[name]) if name in ONLY else unreal.load_asset(f"{DEST}/Parts/{mesh}")
                parts.append(make_part(part.split("_")[0], mesh, values))
        data = unreal.load_asset(f"{DEST}/DA_{gun}")
        data.set_editor_property("options", parts)
        assets.save_loaded_asset(data)
        unreal.log_warning(f"GUN {gun} has {len(data.get_editor_property('options'))} options")

# The guns that can be dealt from gear level 1
blueprint = unreal.load_asset("/Game/Uplink/Blueprints/BP_UplinkGameMode")
defaults = unreal.get_default_object(blueprint.generated_class())
defaults.set_editor_property("main_guns", [unreal.load_asset(f"{DEST}/DA_{gun}") for gun in ("Smg", "Shotgun", "Marksman", "Sniper", "Rifle")])
defaults.set_editor_property("hunt_gun", unreal.load_asset(f"{DEST}/DA_Sniper"))
assets.save_loaded_asset(blueprint, False)
