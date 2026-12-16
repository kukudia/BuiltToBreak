"""UE Python commandlet: bake the GreatSFX masters into editable Sound Waves."""
from pathlib import Path
import json
import os

import unreal

root = Path.home() / "Desktop/GreatSFX/BuiltToBreak"
bank = json.loads((root / "bank.json").read_text())
selected = os.getenv("BTB_AUDIO_ONLY", "").split()
assert set(selected) <= set(bank)
for name, spec in bank.items():
    if selected and name not in selected:
        continue
    task = unreal.AssetImportTask()
    task.filename = str(root / (name + ".wav"))
    task.destination_path = "/Game/BTB/Art/Audio"
    task.automated = True
    task.replace_existing = True
    task.save = True
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    assert task.imported_object_paths, name
    wave = unreal.load_asset(task.destination_path + "/" + name)
    assert isinstance(wave, unreal.SoundWave), name
    wave.set_editor_property("looping", spec["loop"])
    assert unreal.EditorAssetLibrary.save_loaded_asset(wave, False)
    unreal.log("Baked " + name)
