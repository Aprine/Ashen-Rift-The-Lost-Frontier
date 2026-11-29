"""Import the original loops or refresh the Warden sweep cue with UE4's commandlet."""
from pathlib import Path
import sys
import unreal


directory = "/Game/AshenRift/Audio"
source = Path(unreal.Paths.project_dir()) / "Data" / "AudioSource"
loops = ("Town", "Ruins", "Warden")
for track in sys.argv[1:] or loops:
    assert track in loops or track == "WardenSweep", track
    looping = track in loops
    name = ("S_ARAtmosphere_" if looping else "S_AR_") + track
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", str(source / (name + ".wav")))
    task.set_editor_property("destination_path", directory)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    sound = unreal.EditorAssetLibrary.load_asset(directory + "/" + name)
    assert isinstance(sound, unreal.SoundWave) and sound.get_editor_property("num_channels") == (2 if looping else 1), name
    sound.set_editor_property("looping", looping)
    assert unreal.EditorAssetLibrary.save_loaded_asset(sound, only_if_is_dirty=False), name
unreal.log("ASHEN_SOUNDSCAPES_IMPORTED")
