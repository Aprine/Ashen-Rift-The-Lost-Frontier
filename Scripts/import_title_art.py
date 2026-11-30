"""Import the project's title backdrop into UE4 as a UI texture."""
from pathlib import Path
import unreal


directory = "/Game/AshenRift/UI"
name = "T_AR_TitleEnvironment"
source = Path(unreal.Paths.project_dir()) / "Data" / "UI" / "TitleEnvironment.png"
assert source.is_file(), source

task = unreal.AssetImportTask()
task.filename = str(source)
task.destination_path = directory
task.destination_name = name
task.automated = True
task.replace_existing = True
unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])

texture = unreal.EditorAssetLibrary.load_asset(f"{directory}/{name}")
assert isinstance(texture, unreal.Texture2D), name
texture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_UI)
texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_EDITOR_ICON)
texture.set_editor_property("mip_gen_settings", unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
texture.set_editor_property("never_stream", True)
assert unreal.EditorAssetLibrary.save_loaded_asset(texture, only_if_is_dirty=False), name
unreal.log("ASHEN_TITLE_ART_IMPORTED")
