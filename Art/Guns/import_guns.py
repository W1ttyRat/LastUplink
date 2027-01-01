# Imports the gun bodies, parts and textures, makes their materials and points the weapon data at them.
# Run with the editor closed: UnrealEditor-Cmd LastUplink.uproject -run=pythonscript -script=<this file> -EnablePlugins=PythonScriptPlugin -AllowCommandletRendering

import glob
import os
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
# left_hand: where the idle pose has the left grip in the right hand's space, and where the gun wants it
GUNS = {
    "Rifle": dict(hide_left_arm=True, left_hand=((8.4, 33.3, -2.5), (0, 33, 6.0)), idle_anim="Rifle/MF_Rifle_Idle_ADS", sight_offset=(0, 17, 14.6), eye_relief=24, hip_offset=(22, 11, -18),
                  bloom_per_shot=0.35, bloom_max=2.8, bloom_recovery=7, recoil_pitch=0.6, recoil_yaw=0.3),
    "Pistol": dict(hide_left_arm=False, left_hand=None, idle_anim="Pistol/MF_Pistol_Idle_ADS", sight_offset=(0, -4.25, 11.72), eye_relief=32, hip_offset=(42, 12, -18),
                   bloom_per_shot=0.7, bloom_max=2.5, bloom_recovery=6, recoil_pitch=1.1, recoil_yaw=0.3),
}
STATS = ("bloom_per_shot", "bloom_max", "bloom_recovery", "recoil_pitch", "recoil_yaw")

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


textures = {gun: {kind: import_texture(gun, kind) for kind in TEXTURES} for gun in GUNS}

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


for gun, values in GUNS.items():
    material = asset("MI_Uplink" + gun, DEST + "/Materials", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    edit.set_material_instance_parent(material, parent)
    for kind, texture in textures[gun].items():
        edit.set_material_instance_texture_parameter_value(material, kind, texture)
    assets.save_loaded_asset(material)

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
        part_mesh = import_fbx(name, gun, False)
        part_mesh.set_material(0, material)
        assets.save_loaded_asset(part_mesh)
        part = unreal.UplinkWeaponPart()
        part.set_editor_properties(dict(mount=name.split("_")[-1], mesh=part_mesh))
        parts.append(part)
        box = part_mesh.get_bounding_box()
        unreal.log_warning(f"GUN {name} y {box.min.y:.1f}..{box.max.y:.1f} z {box.min.z:.1f}..{box.max.z:.1f}")

    data = unreal.load_asset(f"{DEST}/DA_{gun}")
    stats = data.get_editor_property("stats")
    for key in STATS:
        stats.set_editor_property(key, values[key])
    grip = unreal.Rotator()
    if values["left_hand"]:
        hand, handguard = (unreal.Vector(*v) for v in values["left_hand"])
        grip = unreal.MathLibrary.quat_find_between_vectors(handguard, hand).rotator()
    data.set_editor_properties(dict(
        parts=parts, grip_rotation=grip, hide_left_arm=values["hide_left_arm"],
        stats=stats, mesh=mesh, idle_anim=unreal.load_asset(f"{ANIMS}/{values['idle_anim']}"),
        sight_offset=unreal.Vector(*values["sight_offset"]), eye_relief=values["eye_relief"], hip_offset=unreal.Vector(*values["hip_offset"])))
    assets.save_loaded_asset(data)
