"""Import the two original ambience loops with UE4's Python commandlet."""
from pathlib import Path
import unreal


directory = "/Game/AshenRift/Audio"
source = Path(unreal.Paths.project_dir()) / "Data" / "AudioSource"
for name in ("S_ARAtmosphere_Town", "S_ARAtmosphere_Ruins"):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", str(source / (name + ".wav")))
    task.set_editor_property("destination_path", directory)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    sound = unreal.EditorAssetLibrary.load_asset(directory + "/" + name)
    assert isinstance(sound, unreal.SoundWave) and sound.get_editor_property("num_channels") == 2, name
    sound.set_editor_property("looping", True)
    assert unreal.EditorAssetLibrary.save_loaded_asset(sound, only_if_is_dirty=False), name
unreal.log("ASHEN_SOUNDSCAPES_IMPORTED")
