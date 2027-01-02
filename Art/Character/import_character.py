# Imports the player model and its textures, makes the materials and detail levels, and dresses the character blueprint and weapon data.
# Run with the editor closed: UnrealEditor-Cmd LastUplink.uproject -run=pythonscript -script=<this file> -EnablePlugins=PythonScriptPlugin -AllowCommandletRendering

import os
import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
DEST = "/Game/Uplink/Characters"
MANNEQUIN = "/Game/Characters/Mannequins"
DIRECTIONS = ("Fwd", "Fwd_Right", "Right", "Bwd_Right", "Bwd", "Bwd_Left", "Left", "Fwd_Left")
LEVELS = 4

assets = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
edit = unreal.MaterialEditingLibrary
P = unreal.MaterialProperty


def asset(name, cls, factory):
    path = f"{DEST}/{name}"
    return unreal.load_asset(path) if assets.does_asset_exist(path) else tools.create_asset(name, DEST, cls, factory)


def import_file(path, options=None):
    task = unreal.AssetImportTask()
    task.set_editor_properties(dict(filename=path, destination_path=DEST, destination_name=os.path.splitext(os.path.basename(path))[0],
                                    automated=True, replace_existing=True, save=False, options=options))
    tools.import_asset_tasks([task])
    return unreal.load_asset(f"{DEST}/{task.destination_name}")


def texture(name):
    made = import_file(f"{HERE}/Textures/T_{name}.png")
    normal = name.endswith("_N")
    made.set_editor_properties(dict(
        srgb=not normal, lod_group=unreal.TextureGroup.TEXTUREGROUP_CHARACTER_NORMAL_MAP if normal else unreal.TextureGroup.TEXTUREGROUP_CHARACTER,
        compression_settings=unreal.TextureCompressionSettings.TC_NORMALMAP if normal else unreal.TextureCompressionSettings.TC_DEFAULT))
    if name in ("Hair_BC", "Strands_BC"):
        # Keep thin strands visible in the smaller mip levels
        made.set_editor_properties(dict(do_scale_mips_for_alpha_coverage=True, alpha_coverage_thresholds=unreal.Vector4(0, 0, 0, .4)))
    assets.save_loaded_asset(made)
    return made


textures = {name: texture(name) for name in ("Skin_BC", "Uniform_BC", "Uniform_N", "Gear_BC", "Gear_N", "Hair_BC", "Ghillie_BC", "Strands_BC")}


def make_material(name, cut_out):
    """One texture with roughness, or the cut-out, in its alpha."""
    material = asset(name, unreal.Material, unreal.MaterialFactoryNew())
    edit.delete_all_material_expressions(material)
    settings = dict(used_with_skeletal_mesh=True)
    if cut_out:
        settings.update(two_sided=True, shading_model=unreal.MaterialShadingModel.MSM_TWO_SIDED_FOLIAGE, blend_mode=unreal.BlendMode.BLEND_MASKED, opacity_mask_clip_value=.4)
    material.set_editor_properties(settings)

    def node(cls, y, **properties):
        made = edit.create_material_expression(material, getattr(unreal, "MaterialExpression" + cls), -600, y)
        made.set_editor_properties(properties)
        return made

    colour = node("TextureSampleParameter2D", 0, parameter_name="BC", texture=textures["Strands_BC" if cut_out else "Uniform_BC"], sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    tint = node("VectorParameter", 300, parameter_name="Tint", default_value=unreal.LinearColor(1, 1, 1, 1))
    tinted = node("Multiply", 150)
    edit.connect_material_expressions(colour, "RGB", tinted, "A")
    edit.connect_material_expressions(tint, "", tinted, "B")
    edit.connect_material_property(tinted, "", P.MP_BASE_COLOR)
    edit.connect_material_property(node("ScalarParameter", 500, parameter_name="Specular", default_value=.2 if cut_out else .35), "", P.MP_SPECULAR)
    if cut_out:
        # Lets light through like the map's grass does, or the strands turn black in the shade
        glow = node("Multiply", 400)
        edit.connect_material_expressions(tinted, "", glow, "A")
        edit.connect_material_expressions(node("ScalarParameter", 450, parameter_name="Glow", default_value=.7), "", glow, "B")
        edit.connect_material_property(glow, "", P.MP_SUBSURFACE_COLOR)
        edit.connect_material_property(colour, "A", P.MP_OPACITY_MASK)
        edit.connect_material_property(node("ScalarParameter", 600, parameter_name="Roughness", default_value=.85), "", P.MP_ROUGHNESS)
    else:
        edit.connect_material_property(colour, "A", P.MP_ROUGHNESS)
        flat = unreal.load_asset("/Engine/EngineMaterials/DefaultNormal")
        bumps = node("TextureSampleParameter2D", 700, parameter_name="N", texture=flat, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
        edit.connect_material_property(bumps, "RGB", P.MP_NORMAL)
    edit.recompile_material(material)
    assets.save_loaded_asset(material)
    return material


solid, cut_out = make_material("M_Character", False), make_material("M_CharacterCutOut", True)


def instance(name, parent, tint=None, glow=None, **maps):
    made = asset("MI_" + name, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    edit.set_material_instance_parent(made, parent)
    for parameter, value in maps.items():
        edit.set_material_instance_texture_parameter_value(made, parameter, textures[value])
    if tint:
        edit.set_material_instance_vector_parameter_value(made, "Tint", unreal.LinearColor(*tint, 1))
    if glow is not None:
        edit.set_material_instance_scalar_parameter_value(made, "Glow", glow)
    edit.update_material_instance(made)
    assets.save_loaded_asset(made)
    return made


materials = {
    "Skin": instance("Skin", solid, BC="Skin_BC"),
    "Uniform": instance("Uniform", solid, BC="Uniform_BC", N="Uniform_N"),
    "Gear": instance("Gear", solid, BC="Gear_BC", N="Gear_N"),
    "Hair": instance("Hair", cut_out, glow=.1, BC="Hair_BC"),
    "Ghillie": instance("Ghillie", solid, (.5, .42, .5), BC="Ghillie_BC", N="Uniform_N"),
    "Strands": instance("Strands", cut_out, BC="Strands_BC"),
}
painted = instance("SkinPainted", solid, (.42, .5, .3), BC="Skin_BC")  # camouflage paint for under the ghillie hood
teams = [instance("TeamBlue", solid, (.2, .75, 2.8), BC="Uniform_BC"), instance("TeamRed", solid, (3.0, .28, .2), BC="Uniform_BC")]
materials["Team"] = teams[0]


def import_mesh(name):
    ui = unreal.FbxImportUI()
    ui.set_editor_properties(dict(import_mesh=True, import_as_skeletal=True, import_materials=False, import_textures=False, import_animations=False, create_physics_asset=False,
                                  automated_import_should_detect_type=False, mesh_type_to_import=unreal.FBXImportType.FBXIT_SKELETAL_MESH,
                                  skeleton=unreal.load_asset(f"{MANNEQUIN}/Meshes/SK_Mannequin")))
    ui.skeletal_mesh_import_data.set_editor_property("normal_import_method", unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS)
    mesh = import_file(f"{HERE}/{name}.fbx", ui)
    slots = []
    for slot in mesh.materials:  # these are copies, so build a new list
        slot = slot.copy()
        kind = str(slot.get_editor_property("material_slot_name"))
        slot.set_editor_property("material_interface", painted if kind == "Skin" and "Ghillie" in name else materials[kind])
        slots.append(slot)
    mesh.set_editor_property("materials", slots)
    meshes = unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem)
    if "Arms" not in name:
        mesh.set_editor_property("physics_asset", unreal.load_asset(f"{MANNEQUIN}/Rigs/PA_Mannequin"))
        assert meshes.regenerate_lod(mesh, LEVELS, True, False), "No detail levels were made"
    assets.save_loaded_asset(mesh)
    counts = [meshes.get_num_verts(mesh, i) for i in range(meshes.get_lod_count(mesh))]
    unreal.log_warning(f"CHARACTER {name} vertices {counts} box {mesh.get_bounds().box_extent}")
    return mesh


body, arms, ghillie, ghillie_arms = (import_mesh("SKM_" + n) for n in ("Soldier", "SoldierArms", "Ghillie", "GhillieArms"))

for gun in ("Rifle", "Pistol"):
    clips = lambda gait: [unreal.load_asset(f"{MANNEQUIN}/Anims/{gun}/{gait}/MF_{gun}_{gait}_{d}") for d in DIRECTIONS]
    data = unreal.load_asset(f"/Game/Uplink/Weapons/DA_{gun}")
    data.set_editor_properties(dict(walk_anims=clips("Walk"), jog_anims=clips("Jog"), fall_anim=unreal.load_asset(f"{MANNEQUIN}/Anims/{gun}/Jump/MM_{gun}_Jump_Fall_Loop")))
    assets.save_loaded_asset(data)

blueprint = unreal.load_asset("/Game/Uplink/Blueprints/BP_UplinkCharacter")
default = unreal.get_default_object(blueprint.generated_class())
default.set_editor_properties(dict(ghillie_body=ghillie, ghillie_arms=ghillie_arms, team_materials=teams))
for component in default.get_components_by_class(unreal.SkeletalMeshComponent):
    mesh = {"CharacterMesh0": body, "First Person Mesh": arms}.get(component.get_name())
    if mesh:
        component.set_editor_property("anim_class", unreal.UplinkAnimInstance)
        component.set_editor_property("skeletal_mesh_asset", mesh)  # last, setting the class puts the old mesh back
assets.save_loaded_asset(blueprint, only_if_is_dirty=False)
