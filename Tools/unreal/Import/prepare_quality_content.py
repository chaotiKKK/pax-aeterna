"""Root-owned, serial preparation of the approved local asset set and play map."""
import datetime
import hashlib
import json
import os
from pathlib import Path
import runpy
import unreal

project = Path(__file__).resolve().parents[3]
if os.environ.get("PAX_REUSE_VALIDATED_IMPORT") == "1":
    receipt = json.loads((project / "Saved/PaxImport/latest-success.json").read_text(encoding="utf8"))
    if not receipt.get("success"):
        raise RuntimeError("A successful import receipt is required to resume material work")
    for record in receipt["assets"]:
        if hashlib.sha256(Path(record["source"]).read_bytes()).hexdigest() != record["sha256"]:
            raise RuntimeError("Validated source changed: " + record["source"])
        if not unreal.EditorAssetLibrary.does_asset_exist(record["destination"]):
            raise RuntimeError("Validated asset missing: " + record["destination"])
    unreal.log("[PaxQualityContent] Resuming from unchanged validated import " + receipt["run_id"])
else:
    runpy.run_path(str(project / "Tools/unreal/Import/import_assets.py"), run_name="__main__")
    runpy.run_path(str(project / "Tools/unreal/Import/verify_collision_rollback.py"), run_name="__main__")
material_script = project / "Tools/unreal/Materials/build_materials.py"
validation_root = "/Game/PaxShaderValidation/Run_" + datetime.datetime.now().strftime("%Y%m%d_%H%M%S")
os.environ["PAX_MATERIAL_DIR"] = validation_root
try:
    runpy.run_path(str(material_script), run_name="__main__")
finally:
    os.environ.pop("PAX_MATERIAL_DIR", None)
# Validate every graph first, then update the production materials with graph backups.
runpy.run_path(str(material_script), run_name="__main__")
map_path = "/Game/Pax/Maps/Galaxy"
if not unreal.EditorAssetLibrary.does_asset_exist(map_path):
    unreal.EditorAssetLibrary.make_directory("/Game/Pax/Maps")
    if not unreal.get_editor_subsystem(unreal.LevelEditorSubsystem).new_level(map_path):
        raise RuntimeError("Could not create the playable galaxy map")
if not unreal.EditorAssetLibrary.does_asset_exist(map_path):
    raise RuntimeError("Playable galaxy map was not saved")
unreal.log("[PaxQualityContent] SUCCESS: staged shaders, production assets and playable map")
