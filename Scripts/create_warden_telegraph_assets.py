"""Import the Warden's synthesized cues and build its translucent warning material in UE4."""
from pathlib import Path
import unreal

ROOT = "/Game/AshenRift"
ASSETS = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
EDIT = unreal.MaterialEditingLibrary

audio_root = Path(unreal.Paths.project_dir()) / "Data" / "AudioSource"
for cue in ("WardenSlam", "WardenSweep", "WardenPunch"):
    name = "S_AR_" + cue
    destination = ROOT + "/Audio"
    if not ASSETS.does_asset_exist(destination + "/" + name):
        source = audio_root / (name + ".wav")
        assert source.is_file(), source
        task = unreal.AssetImportTask()
        task.filename = str(source)
        task.destination_path = destination
        task.automated = True
        task.save = True
        TOOLS.import_asset_tasks([task])
    assert ASSETS.does_asset_exist(destination + "/" + name), name

name = "M_ARWardenTelegraph"
destination = ROOT + "/Materials"
path = destination + "/" + name
material = ASSETS.load_asset(path) if ASSETS.does_asset_exist(path) else TOOLS.create_asset(
    name, destination, unreal.Material, unreal.MaterialFactoryNew())
assert material, path
EDIT.delete_all_material_expressions(material)
material.set_editor_property("two_sided", True)
material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)


def expression(kind, x, y, **properties):
    node = EDIT.create_material_expression(material, getattr(unreal, "MaterialExpression" + kind), x, y)
    for key, value in properties.items():
        node.set_editor_property(key, value)
    return node


def connect(node, target, input_name, output_name=""):
    assert EDIT.connect_material_expressions(node, output_name, target, "" if input_name == "Input" else input_name), input_name


def output(node, target):
    assert EDIT.connect_material_property(node, "", getattr(unreal.MaterialProperty, target)), target


vertex = expression("VertexColor", -1200, 230)
uv = expression("TextureCoordinate", -1450, -90)
radial = expression("ComponentMask", -1240, -90, r=True, g=False, b=False, a=False)
connect(uv, radial, "Input")
progress = expression("ScalarParameter", -1460, -280, parameter_name="Progress", default_value=0.)
offset = expression("Subtract", -1030, -150)
connect(radial, offset, "A")
connect(progress, offset, "B")
distance = expression("Abs", -850, -150)
connect(offset, distance, "Input")
band_scale = expression("Multiply", -700, -150, const_b=48.)
connect(distance, band_scale, "A")
band = expression("OneMinus", -530, -150)
connect(band_scale, band, "Input")
band_clamp = expression("Saturate", -380, -150)
connect(band, band_clamp, "Input")
band_opacity = expression("Multiply", -200, -150, const_b=.58)
connect(band_clamp, band_opacity, "A")
opacity = expression("Add", 0, 150)
connect(vertex, opacity, "A", "R")
connect(band_opacity, opacity, "B")
opacity_clamp = expression("Saturate", 190, 150)
connect(opacity, opacity_clamp, "Input")
output(opacity_clamp, "MP_OPACITY")

tint = expression("VectorParameter", -680, -400, parameter_name="Tint",
                  default_value=unreal.LinearColor(1., .10, .04, 1.))
glow = expression("Multiply", -450, -400, const_b=2.8)
connect(tint, glow, "A")

# A dark outer edge keeps the amber warning readable on warm, brightly lit floors.
edge_start = expression("Subtract", -980, -530, const_b=.977)
connect(radial, edge_start, "A")
edge_sharpness = expression("Multiply", -800, -530, const_b=220.)
connect(edge_start, edge_sharpness, "A")
edge_mask = expression("Saturate", -640, -530)
connect(edge_sharpness, edge_mask, "Input")
edge_strength = expression("Multiply", -470, -565, const_b=.95)
connect(edge_mask, edge_strength, "A")
underlay = expression("OneMinus", -310, -550)
connect(edge_strength, underlay, "Input")
outlined_glow = expression("Multiply", -130, -450)
connect(glow, outlined_glow, "A")
connect(underlay, outlined_glow, "B")
output(outlined_glow, "MP_EMISSIVE_COLOR")
EDIT.recompile_material(material)
assert ASSETS.save_loaded_asset(material, only_if_is_dirty=False)
unreal.log("ASHEN_WARDEN_TELEGRAPH_ASSETS_READY")
