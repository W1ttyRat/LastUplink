# Imports the pictures of the maps that the menu shows. They are in-game pictures, 2048 x 1024 so they can have mipmaps.
# Run with the editor closed: UnrealEditor-Cmd LastUplink.uproject -run=pythonscript -script=<this file> -EnablePlugins=PythonScriptPlugin

import glob
import os
import unreal

HERE = os.path.dirname(os.path.abspath(__file__))

for path in sorted(glob.glob(f"{HERE}/*.jpg")):
    task = unreal.AssetImportTask()
    task.set_editor_properties(dict(filename=path, destination_path="/Game/Uplink/UI", automated=True, replace_existing=True, save=False))
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    texture = task.get_objects()[0]
    # Mipmaps, because the map list shows them small
    texture.set_editor_properties(dict(lod_group=unreal.TextureGroup.TEXTUREGROUP_UI, never_stream=True, mip_gen_settings=unreal.TextureMipGenSettings.TMGS_SIMPLE_AVERAGE))
    unreal.EditorAssetLibrary.save_loaded_asset(texture)
