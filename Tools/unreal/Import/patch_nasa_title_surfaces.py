"""Pinned Earth-texture and title-cloud correction; coordinator starts full editor."""
from pathlib import Path
import hashlib
import importlib.util
import json
import unreal

PROJECT = Path(__file__).resolve().parents[3]
ROOT = PROJECT / "Assets/Title/NASA20261125"
RECEIPT = ROOT / "import-receipt.json"
PLAN_FILE = ROOT / "surface-patch-plan.json"
PROGRESS_FILE = ROOT / "surface-patch-progress.json"
TEXTURE_PACKAGE = "/Game/Pax/TitleAssets/NASA20261125/Textures/T_Title_Earth_BMNG"


def sha(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def write(path, data):
    path.write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")


def record(asset):
    name = asset.get_path_name().split(".")[0]
    file = PROJECT / "Content" / (name.removeprefix("/Game/") + ".uasset")
    return {"package": name, "file": str(file), "relative_file": file.relative_to(PROJECT).as_posix(),
        "size_bytes": file.stat().st_size, "sha256": sha(file)}


def main():
    plan = json.loads(PLAN_FILE.read_text(encoding="utf-8"))
    data = json.loads(RECEIPT.read_text(encoding="utf-8"))
    if data.get("surface_correction", {}).get("plan_sha256") == sha(PLAN_FILE):
        for item in data["runtime_packages"]:
            assert sha(item["file"]) == item["sha256"]
        unreal.log("PAX_NASA_SURFACE_PATCH_ALREADY_COMPLETE")
        return
    assert sha(RECEIPT) == plan["input_receipt_sha256"], "Receipt changed before narrow surface correction"
    assert sha(ROOT / "manifest.json") == plan["source_manifest_sha256"]
    assert sha(ROOT / "prepared/preparation-receipt.json") == plan["preparation_receipt_sha256"]
    assert sha(plan["texture"]["file"]) == plan["texture"]["sha256"]
    assert sha(plan["cloud_mask_file"]) == plan["cloud_mask_sha256"]
    progress = json.loads(PROGRESS_FILE.read_text(encoding="utf-8")) if PROGRESS_FILE.exists() else {"plan_sha256": sha(PLAN_FILE), "saved_packages": {}}
    assert progress["plan_sha256"] == sha(PLAN_FILE)
    for item in data["runtime_packages"]:
        expected = progress["saved_packages"].get(item["package"], item)["sha256"]
        assert sha(item["file"]) == expected, "Refusing changed package: " + item["package"]
    helper_path = Path(__file__).with_name("import_nasa_title_assets.py")
    spec = importlib.util.spec_from_file_location("pax_title_surface_helpers", helper_path)
    helper = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(helper)
    assert helper.MESH is not None, "Use full initialized editor, not Python commandlet"
    helper.PROGRESS = {"saved_packages": {name: item["sha256"] for name, item in progress["saved_packages"].items()}}
    # The only existing runtime package that may change is the admitted Earth color texture.
    if TEXTURE_PACKAGE not in progress["saved_packages"]:
        task = unreal.AssetImportTask()
        for key, value in {"filename": plan["texture"]["file"], "destination_path": TEXTURE_PACKAGE.rsplit("/", 1)[0],
            "destination_name": "T_Title_Earth_BMNG", "replace_existing": True, "replace_existing_settings": False,
            "automated": True, "save": False, "factory": unreal.TextureFactory()}.items():
            task.set_editor_property(key, value)
        helper.TOOLS.import_asset_tasks([task])
        assert len(task.get_editor_property("imported_object_paths")) == 1
        texture = helper.EAL.load_asset(TEXTURE_PACKAGE)
        assert isinstance(texture, unreal.Texture2D)
        texture.set_editor_property("srgb", True)
        texture.set_editor_property("max_texture_size", 4096)
        helper.finish_compilation()
        assert helper.EAL.save_loaded_asset(texture, False)
        progress["saved_packages"][TEXTURE_PACKAGE] = record(texture)
        write(PROGRESS_FILE, progress)
    # A new title-only material references the unchanged canonical project cloud mask.
    cloud_package = plan["new_cloud_material"]
    if cloud_package not in progress["saved_packages"]:
        assert not helper.EAL.does_asset_exist(cloud_package), "Refusing unknown pre-existing title cloud material"
        mask = helper.EAL.load_asset(plan["cloud_mask_package"])
        assert isinstance(mask, unreal.Texture2D)
        clouds = helper.create_title_clouds(mask)
        helper.finish_compilation()
        assert helper.EAL.save_loaded_asset(clouds, False)
        progress["saved_packages"][cloud_package] = record(clouds)
        write(PROGRESS_FILE, progress)
    existing = {item["package"]: item for item in data["runtime_packages"]}
    for name, item in progress["saved_packages"].items():
        assert name in (TEXTURE_PACKAGE, cloud_package)
        existing[name] = item
    data["runtime_packages"] = list(existing.values())
    for item in data["runtime_packages"]:
        assert sha(item["file"]) == item["sha256"], "Unexpected package changed during surface correction"
    assert sha(plan["cloud_mask_file"]) == plan["cloud_mask_sha256"]
    data["source_manifest_sha256"] = sha(ROOT / "manifest.json")
    data["preparation_receipt_sha256"] = sha(ROOT / "prepared/preparation-receipt.json")
    data["import_script_sha256"] = sha(helper_path)
    data["surface_correction"] = {"input_receipt_sha256": plan["input_receipt_sha256"], "plan_sha256": sha(PLAN_FILE),
        "patch_script_sha256": sha(__file__), "changed_existing_packages": [TEXTURE_PACKAGE],
        "added_packages": [cloud_package], "unchanged_cloud_dependency": {"package": plan["cloud_mask_package"], "sha256": plan["cloud_mask_sha256"]},
        "geometry_packages_changed": False}
    write(RECEIPT, data)
    write(ROOT / "import-progress.json", {"source_manifest_sha256": data["source_manifest_sha256"],
        "preparation_receipt_sha256": data["preparation_receipt_sha256"],
        "saved_packages": {item["package"]: item["sha256"] for item in data["runtime_packages"]}})
    unreal.log("PAX_NASA_SURFACE_PATCH_COMPLETE " + json.dumps(data["surface_correction"]))


main()
