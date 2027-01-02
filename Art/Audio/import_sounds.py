# Imports the sounds from build_sounds.py and points the blueprints and the guns from import_guns.py at them.
# Run with the editor closed: UnrealEditor-Cmd LastUplink.uproject -run=pythonscript -script=<this file> -EnablePlugins=PythonScriptPlugin

import glob
import os
import unreal

HERE = os.path.dirname(os.path.abspath(__file__))
DEST = "/Game/Uplink/Audio"
BLUEPRINTS = "/Game/Uplink/Blueprints"

assets = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()

sounds = {}
for file in sorted(glob.glob(f"{HERE}/*.wav")):
    name = os.path.splitext(os.path.basename(file))[0]
    task = unreal.AssetImportTask()
    task.set_editor_properties(dict(filename=file, destination_path=DEST, destination_name=name, automated=True, replace_existing=True, save=True))
    tools.import_asset_tasks([task])
    sounds[name] = unreal.load_asset(f"{DEST}/{name}")

path = f"{DEST}/SA_Step"
falloff = unreal.load_asset(path) if assets.does_asset_exist(path) else tools.create_asset("SA_Step", DEST, unreal.SoundAttenuation, unreal.SoundAttenuationFactory())
settings = falloff.get_editor_property("attenuation")
settings.set_editor_property("attenuation_shape_extents", unreal.Vector(200, 0, 0))
settings.set_editor_property("falloff_distance", 2300)
falloff.set_editor_property("attenuation", settings)
assets.save_loaded_asset(falloff)


def set_defaults(name, values):
    blueprint = unreal.load_asset(f"{BLUEPRINTS}/{name}")
    unreal.get_default_object(blueprint.generated_class()).set_editor_properties(values)
    assets.save_loaded_asset(blueprint, False)


set_defaults("BP_UplinkCharacter", dict(step_sounds=[sounds[f"S_Step_{n}"] for n in (1, 2, 3)], step_attenuation=falloff,
                                      magazine_out_sound=sounds["S_MagazineOut"], magazine_in_sound=sounds["S_MagazineIn"], shell_sound=sounds["S_Shell"], rack_sound=sounds["S_Rack"]))
set_defaults("BP_UplinkPlayerController", dict(hit_sound=sounds["S_Hit"], headshot_sound=sounds["S_Headshot"], kill_sound=sounds["S_Kill"], hurt_sound=sounds["S_Hurt"]))
for gun in ("Rifle", "Pistol", "Shotgun", "Sniper", "Smg", "Marksman"):
    data = unreal.load_asset(f"/Game/Uplink/Weapons/DA_{gun}")
    data.set_editor_property("fire_sound", sounds[f"S_{gun}"])
    assets.save_loaded_asset(data)
unreal.log("Sounds imported")
