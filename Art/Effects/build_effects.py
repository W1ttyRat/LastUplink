# Makes the materials and Niagara systems for shots (muzzle flash, tracer, impact, blood, bullet hole) and points BP_UplinkCharacter at them.
# The systems are rebuilt from nothing every time, so change them here and not in the editor.
# Run with the editor closed: UnrealEditor-Cmd LastUplink.uproject -run=pythonscript -script=<this file> -EnablePlugins=PythonScriptPlugin -AllowCommandletRendering

import json
import os
import unreal

DEST = "/Game/Uplink/Effects"
TEMPLATES = "/Niagara/DefaultAssets/Templates"
TRACER_LENGTH = 300  # the same as TracerLength in UplinkCharacter.cpp

assets = unreal.EditorAssetLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()
edit = unreal.MaterialEditingLibrary
P = unreal.MaterialProperty


def ref(path):
    return {"refPath": f"{path}.{path.rsplit('/', 1)[1]}"}


# --- Materials ---

def material(name, code, inputs, colour, **settings):
    """The Custom node's code gives the opacity. Particle colour tints it, or a fixed colour for a decal."""
    path = f"{DEST}/{name}"
    made = unreal.load_asset(path) if assets.does_asset_exist(path) else tools.create_asset(name, DEST, unreal.Material, unreal.MaterialFactoryNew())
    edit.delete_all_material_expressions(made)
    made.set_editor_properties(settings)

    def node(cls, **properties):
        item = edit.create_material_expression(made, getattr(unreal, "MaterialExpression" + cls), -600, 0)
        item.set_editor_properties(properties)
        return item

    pins = []
    for pin in inputs:
        pins.append(unreal.CustomInput())
        pins[-1].set_editor_property("input_name", pin)
    shape = node("Custom", code=code, output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT1, inputs=pins)
    for pin, (cls, properties) in inputs.items():
        assert edit.connect_material_expressions(node(cls, **properties), "", shape, pin), pin
    if colour is None:
        tint = node("ParticleColor")
        opacity = node("Multiply")
        assert edit.connect_material_expressions(shape, "", opacity, "A")
        assert edit.connect_material_expressions(tint, "A", opacity, "B")
    else:
        tint, opacity = node("Constant3Vector", constant=unreal.LinearColor(*colour)), shape
    unlit = settings.get("shading_model") == unreal.MaterialShadingModel.MSM_UNLIT
    assert edit.connect_material_property(tint, "", P.MP_EMISSIVE_COLOR if unlit else P.MP_BASE_COLOR)
    assert edit.connect_material_property(opacity, "", P.MP_OPACITY)
    edit.recompile_material(made)
    assets.save_loaded_asset(made)
    return path


uv = ("TextureCoordinate", {})
glowing = dict(blend_mode=unreal.BlendMode.BLEND_ADDITIVE, shading_model=unreal.MaterialShadingModel.MSM_UNLIT, used_with_niagara_sprites=True)
noise = f"{DEST}/T_Smoke"
if not assets.does_asset_exist(noise):
    assets.save_loaded_asset(tools.duplicate_asset("T_Smoke", DEST, unreal.load_asset("/NiagaraToolsets/Templates/Textures/T_SmokeTile")))

GLOW = material("M_Glow", "float2 d = UV * 2 - 1; return pow(saturate(1 - dot(d, d)), 2);", {"UV": uv}, None, **glowing)
FLASH = material("M_Flash", """float2 d = UV * 2 - 1;
float r = length(d);
float a = atan2(d.y, d.x);
float spikes = 0.3 + 0.45 * pow(abs(cos(a * 2.5)), 4) + 0.25 * pow(abs(sin(a * 3.5 + 1)), 3);
return pow(saturate(1 - r / spikes), 2);""", {"UV": uv}, None, **glowing)
SMOKE = material("M_Smoke", "float2 d = UV * 2 - 1; float n = Noise.r; return saturate(1 - dot(d, d)) * saturate(n * 1.6 - 0.1);",
                 {"UV": uv, "Noise": ("TextureSample", dict(texture=unreal.load_asset(noise), sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_ALPHA))}, None,
                 blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT, used_with_niagara_sprites=True,
                 translucency_lighting_mode=unreal.TranslucencyLightingMode.TLM_VOLUMETRIC_NON_DIRECTIONAL)
material("M_BulletHole", "float r = length(UV * 2 - 1); return saturate((0.5 - r) * 8) + 0.5 * saturate(1 - r);", {"UV": uv}, (0.012, 0.011, 0.01),
         material_domain=unreal.MaterialDomain.MD_DEFERRED_DECAL, blend_mode=unreal.BlendMode.BLEND_TRANSLUCENT)


# --- Niagara systems ---

def call(tool, **arguments):
    result = unreal.ToolsetRegistry.execute_tool("NiagaraToolsets.NiagaraToolset_System", tool, json.dumps(arguments))
    assert result.is_complete and not result.error, f"{tool} {arguments}: {result.error}"
    return json.loads(result.value or "{}").get("returnValue")


def typed(struct, value):
    return {"struct": {"refPath": struct}, "value": value}


def number(value):
    return typed("/Script/Niagara.NiagaraFloat", {"value": value})


def vector(*value):
    return typed("/Script/CoreUObject.Vector3f", dict(zip("xyz", value)))


def expression(code):
    return typed("/Script/NiagaraEditor.NiagaraExt_StackInputData_HlslExpression", {"hlslExpression": code})


def user(name):
    return typed("/Script/NiagaraEditor.NiagaraExt_StackInputData_Linked",
                 {"linkedVariable": {"name": f"User.{name}", "type": {"classStructOrEnum": {"refPath": "/Script/Niagara.NiagaraFloat"}}}})


def option(enum, entry):
    return typed("/Script/NiagaraEditor.NiagaraExt_StackInputData_Enum",
                 {"enum": ref(f"/Niagara/Enums/{enum}"), "enumName": f"{enum}::NewEnumerator{entry}"})


def set_defaults(**values):
    blueprint = unreal.load_asset("/Game/Uplink/Blueprints/BP_UplinkCharacter")
    unreal.get_default_object(blueprint.generated_class()).set_editor_properties(values)
    assets.save_loaded_asset(blueprint, False)


class System:
    def __init__(self, name):
        self.path = f"{DEST}/{name}"
        file = f"{unreal.Paths.project_content_dir()}Uplink/Effects/{name}.uasset"
        if os.path.exists(file):
            os.remove(file)  # saving crashes if the old system was ever loaded, so do not use delete_asset
        call("CreateNiagaraSystem", assetName=name, assetPath=DEST, templateSystem=ref(f"{TEMPLATES}/Systems/DirectionalBurst"))
        self.ref = ref(self.path)
        for emitter in ("LocationBasedRibbon", "DirectionalBurst"):
            call("RemoveEmitter", emitterRef=dict(system=self.ref, emitterName=emitter))

    def variable(self, name):
        call("AddUserVariables", system=self.ref, variablesToAdd=[
            {"name": f"User.{name}", "type": {"classStructOrEnum": {"refPath": "/Script/Niagara.NiagaraFloat"}}, "defaultValue": number(1)}])

    def emitter(self, name, material, count, life, size, speed, cone, colour, gravity=0, drag=0, grow=0, streak=False, offset=0, local=False):
        """A burst along the system's X axis. Pairs are random ranges, a name is a user variable, and a streak's size is its width and length. Grow is how much is added by the end."""
        call("AddEmitter", system=self.ref, templateEmitter=ref(f"{TEMPLATES}/Emitters/DirectionalBurst"), emitterName=name)
        emitter = dict(system=self.ref, emitterName=name)

        def put(script, module, inputs, value):
            call("SetStackInputData", stackInputRef=dict(emitter, scriptName=script, moduleName=module, inputNameStack=[inputs]), inputData=value)

        call("RemoveModule", moduleRef=dict(emitter, scriptName="ParticleUpdateScript", moduleName="ScaleSpriteSizeBySpeed"))
        put("EmitterUpdateScript", "SpawnBurst_Instantaneous", "Spawn Count", typed("/Script/Niagara.NiagaraInt32", {"value": count}))
        start = ("ParticleSpawnScript", "InitializeParticle")
        if isinstance(life, str):
            put(*start, "Lifetime Mode", option("ENiagara_LifetimeMode", 0))
            put(*start, "Lifetime", user(life))
        else:
            put(*start, "Lifetime Min", number(life[0]))
            put(*start, "Lifetime Max", number(life[1]))
        put(*start, "Color", typed("/Script/CoreUObject.LinearColor", dict(zip("rgba", colour))))
        if streak:
            for end, scale in (("Min", 0.7), ("Max", 1)):
                put(*start, f"Sprite Size {end}", typed("/Script/CoreUObject.Vector2f", {"x": size[0] * scale, "y": size[1] * scale}))
        else:
            put(*start, "Sprite Size Mode", option("ENiagara_SizeScaleMode", 1))
            put(*start, "Uniform Sprite Size Min", number(size[0]))
            put(*start, "Uniform Sprite Size Max", number(size[1]))
            put(*start, "Sprite Rotation Mode", option("ENiagara_SpriteRotationMode", 2))
        if offset:
            put(*start, "UsePositionOffset", typed("/Script/Niagara.NiagaraBool", {"value": -1}))
            put(*start, "Position Offset", vector(offset, 0, 0))
            put(*start, "Position Offset Coordinate Space", typed("/Script/NiagaraEditor.NiagaraExt_StackInputData_Enum",
                {"enum": {"refPath": "/Script/Niagara.ENiagaraCoordinateSpace"}, "enumName": "ENiagaraCoordinateSpace::Local"}))
        push = ("ParticleSpawnScript", "AddVelocity")
        put(*push, "Velocity Speed", user(speed) if isinstance(speed, str) else expression(f"lerp({speed[0]:.1f}, {speed[1]:.1f}, rand(1.0))"))
        put(*push, "Cone Angle", number(cone))
        put("ParticleUpdateScript", "GravityForce", "Gravity", vector(0, 0, gravity))
        put("ParticleUpdateScript", "Drag", "Drag", number(drag))
        put("ParticleUpdateScript", "ScaleColor", "Scale Alpha", number(1) if isinstance(life, str) else expression("1.0 - Particles.NormalizedAge * Particles.NormalizedAge"))
        if grow:
            call("AddModule", moduleLocationRef=dict(emitter, scriptName="ParticleUpdateScript"), moduleAsset=ref("/Niagara/Modules/Update/Size/ScaleSpriteSize"))
            put("ParticleUpdateScript", "ScaleSpriteSize", "Scale Sprite Size Mode", typed("/Script/NiagaraEditor.NiagaraExt_StackInputData_Enum",
                {"enum": ref("/Niagara/Enums/SpriteRenderer/ENiagara_ScaleSpriteSize"), "enumName": "ENiagara_ScaleSpriteSize::NewEnumerator0"}))
            put("ParticleUpdateScript", "ScaleSpriteSize", "Uniform Scale Factor", expression(f"1.0 + {grow:.1f} * sqrt(Particles.NormalizedAge)"))
        call("SetEmitterData", emitterRef=emitter, emitterData={"propertyValues": json.dumps({"bLocalSpace": local, "bRequiresPersistentIDs": False})})
        call("SetRendererData", rendererRef=dict(emitter, rendererIndex=0), rendererData={"propertyValues": json.dumps(
            {"Material": ref(material), "Alignment": "VelocityAligned" if streak else "Unaligned"})})

    def save(self):
        assert assets.save_asset(self.path, False)
        return unreal.load_asset(self.path)


muzzle = System("NS_Muzzle")
muzzle.emitter("Flash", FLASH, 1, (0.03, 0.045), (13, 18), (0, 0), 0, (14, 6, 1.6, 1), local=True)
muzzle.emitter("Tongue", GLOW, 2, (0.03, 0.045), (2.5, 24), (50, 150), 8, (14, 6, 1.6, 1), streak=True, offset=10, local=True)
muzzle.emitter("Sparks", GLOW, 5, (0.05, 0.12), (0.5, 7), (600, 1600), 30, (40, 16, 4, 1), streak=True)
muzzle.emitter("Smoke", SMOKE, 3, (0.4, 0.8), (6, 10), (40, 160), 20, (0.45, 0.45, 0.45, 0.16), gravity=40, drag=4, grow=3)

tracer = System("NS_Tracer")
tracer.variable("Lifetime")
tracer.variable("Speed")
tracer.emitter("Bullet", GLOW, 1, "Lifetime", (2.5, TRACER_LENGTH), "Speed", 0, (18, 10, 4, 1), streak=True, offset=TRACER_LENGTH / 2)

impact = System("NS_Impact")
impact.emitter("Sparks", GLOW, 7, (0.1, 0.35), (0.7, 7), (200, 700), 120, (40, 18, 5, 1), gravity=-980, drag=1, streak=True)
impact.emitter("Dust", SMOKE, 5, (0.5, 1.1), (8, 14), (30, 170), 70, (0.42, 0.38, 0.33, 0.45), gravity=-25, drag=4, grow=3)
impact.emitter("Chips", SMOKE, 6, (0.3, 0.6), (1, 2), (100, 350), 90, (0.2, 0.18, 0.16, 1), gravity=-980)

blood = System("NS_Blood")
blood.emitter("Mist", SMOKE, 5, (0.25, 0.45), (6, 11), (20, 120), 80, (0.25, 0.006, 0.004, 0.7), gravity=-100, drag=4, grow=2)
blood.emitter("Drops", SMOKE, 10, (0.3, 0.6), (1.5, 6), (80, 320), 90, (0.2, 0.004, 0.003, 1), gravity=-980, streak=True)

set_defaults(muzzle_effect=muzzle.save(), tracer_effect=tracer.save(), impact_effect=impact.save(), blood_effect=blood.save(),
             bullet_hole=unreal.load_asset(f"{DEST}/M_BulletHole"))
unreal.log("Effects built")
