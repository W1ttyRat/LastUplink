# Makes the first person arms: a copy of the mannequin with everything but the arms removed, so no head or chest gets in view.
# Run with the editor closed: UnrealEditor-Cmd LastUplink.uproject -run=pythonscript -script=<this file>
#   -EnablePlugins=PythonScriptPlugin,GeometryScripting -AllowCommandletRendering

import unreal

SOURCE = "/Game/Characters/Mannequins/Meshes/SKM_Manny_Simple"
ARMS = "/Game/Uplink/Characters/SKM_FirstPersonArms"
CHARACTER = "/Game/Uplink/Blueprints/BP_UplinkCharacter"

assets = unreal.EditorAssetLibrary
bones = unreal.GeometryScript_BoneWeights
copy = unreal.GeometryScript_AssetUtils

arms = unreal.load_asset(ARMS) if assets.does_asset_exist(ARMS) else assets.duplicate_asset(SOURCE, ARMS)
mesh = unreal.DynamicMesh()
copy.copy_mesh_from_skeletal_mesh(unreal.load_asset(SOURCE), mesh, unreal.GeometryScriptCopyMeshFromAssetOptions(), unreal.GeometryScriptMeshReadLOD())

infos = bones.get_all_bones_info(mesh)
infos = infos[-1] if isinstance(infos, tuple) else infos
parents = {i.get_editor_property("index"): i.get_editor_property("parent_index") for i in infos}
keep = {i.get_editor_property("index") for i in infos if str(i.get_editor_property("name")) in ("upperarm_l", "upperarm_r")}
assert len(keep) == 2, "The mannequin's arm bones were not found"


def on_arm(index):
    while index >= 0:
        if index in keep:
            return True
        index = parents.get(index, -1)
    return False


remove = []
count = unreal.GeometryScript_MeshQueries.get_vertex_count(mesh)
for v in range(count):
    result = bones.get_largest_vertex_bone_weight(mesh, v)
    weight = next(r for r in (result if isinstance(result, tuple) else (result,)) if isinstance(r, unreal.GeometryScriptBoneWeight))
    if not on_arm(weight.get_editor_property("bone_index")):
        remove.append(v)
vertices = unreal.GeometryScript_List.convert_array_to_index_list(remove, unreal.GeometryScriptIndexType.VERTEX)
vertices = vertices[0] if isinstance(vertices, tuple) else vertices
unreal.GeometryScript_MeshEdits.delete_vertices_from_mesh(mesh, vertices)
options = unreal.GeometryScriptCopyMeshToAssetOptions()
options.set_editor_property("emit_transaction", False)
copy.copy_mesh_to_skeletal_mesh(mesh, arms, options, unreal.GeometryScriptMeshWriteLOD())

# The mannequin material erases everything close to the camera, which tears holes in the arms
slots = []
for slot, source in zip(arms.materials, unreal.load_asset(SOURCE).materials):
    name = "MI_Arms_" + str(source.get_editor_property("material_slot_name"))
    path = "/Game/Uplink/Characters/" + name
    material = unreal.load_asset(path) if assets.does_asset_exist(path) else unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        name, "/Game/Uplink/Characters", unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
    unreal.MaterialEditingLibrary.set_material_instance_parent(material, source.get_editor_property("material_interface"))
    unreal.MaterialEditingLibrary.set_material_instance_scalar_parameter_value(material, "Head Cutout", 0.0)
    assets.save_loaded_asset(material)
    slot = slot.copy()
    slot.set_editor_property("material_interface", material)
    slots.append(slot)
arms.set_editor_property("materials", slots)
assets.save_loaded_asset(arms)

blueprint = unreal.load_asset(CHARACTER)
default = unreal.get_default_object(blueprint.generated_class())
body = next(c for c in default.get_components_by_class(unreal.SkeletalMeshComponent) if c.get_name() == "First Person Mesh")
body.set_editor_property("skeletal_mesh_asset", arms)
assets.save_loaded_asset(blueprint, only_if_is_dirty=False)
unreal.log_warning(f"ARMS removed {len(remove)} of {count} vertices, box {arms.get_bounds().box_extent}")
