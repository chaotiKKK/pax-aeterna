"""Read effective UE packaging/map defaults; write evidence under Saved only.

Root owns the serialized editor process. This script does not set properties,
compile shaders, load a map, save/import assets or change configuration.
"""
from pathlib import Path
import datetime
import hashlib
import json
import os

PROJECT = Path(__file__).resolve().parents[3]
REQUIRED_ALWAYS = {"/Game/Pax", "/Engine/BasicShapes"}
REQUIRED_NEVER = {"/Game/PaxImportStaging", "/Game/PaxImportBackups",
                  "/Game/PaxMaterialBackups", "/Game/PaxImportTests",
                  "/Game/PaxShaderValidation", "/Game/PaxSolarStaging"}
REQUIRED_MAPS = {"/Game/Pax/Maps/Galaxy", "/Game/Pax/Demo/DemoRound"}


def checksum(path):
    return hashlib.sha256(path.read_bytes()).hexdigest() if path.is_file() else None


def read_property(obj, python_name, native_name):
    errors = []
    for name in dict.fromkeys((python_name, native_name)):
        try:
            return obj.get_editor_property(name)
        except Exception as error:
            errors.append(str(error))
    raise RuntimeError("Cannot read " + python_name + "/" + native_name + ": " + "; ".join(errors))


def struct_path(item, member, native_name):
    return str(read_property(item, member, native_name)).rstrip("/")


def reflected_default(unreal, name, class_path):
    # Installed builds need not publish every native UClass as a Python module
    # attribute. Load the existing reflected class; never create/save an asset.
    cls = getattr(unreal, name, None)
    if cls is None:
        cls = unreal.load_class(None, class_path)
    if cls is None:
        raise RuntimeError("Reflected settings class unavailable: " + class_path)
    return unreal.get_default_object(cls)


def soft_path_string(unreal, value):
    # FSoftObjectPath's generic Python str() displays an empty reflected struct,
    # not its native asset path. The installed BlueprintPure native break function
    # calls ToString(); StructBase.export_text is a compatible read-only fallback.
    if isinstance(value, str) and value.startswith("/"):
        return value
    breaker = getattr(unreal.SystemLibrary, "break_soft_object_path", None)
    if breaker is not None:
        result = breaker(value)
        if isinstance(result, (list, tuple)) and len(result) == 1:
            result = result[0]
        if isinstance(result, str) and result.startswith("/"):
            return result
    text = value.export_text().strip("\"'")
    if not text.startswith("/"):
        raise RuntimeError("Native SoftObjectPath export did not return an asset path: " + text)
    return text


def main():
    import unreal
    stamp = datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%dT%H%M%S_%f")
    target = Path(os.environ.get("PAX_RELEASE_SETTINGS_OUTPUT", str(PROJECT / "Saved/QualityUpgrade/release-settings" / (stamp + ".json")))).resolve()
    if not target.is_relative_to((PROJECT / "Saved").resolve()) or target.exists():
        raise RuntimeError("Output must be a NEW JSON file inside project Saved")
    configs = list((PROJECT / "Config").rglob("*.ini"))
    before = {str(path): checksum(path) for path in configs}
    report = {"schema": 1, "utc": stamp, "valid": False, "read_only": True,
              "boundary": "Effective editor/cooker class defaults; actual cooked Shipping LoadObject audit remains separate.",
              "configuration_sha256": before, "errors": []}
    try:
        settings = reflected_default(unreal, "ProjectPackagingSettings", "/Script/DeveloperToolSettings.ProjectPackagingSettings")
        maps = reflected_default(unreal, "GameMapsSettings", "/Script/EngineSettings.GameMapsSettings")
        report["settings_class"] = settings.get_class().get_path_name()
        report["always_cook"] = sorted(struct_path(item, "path", "Path") for item in read_property(settings, "directories_to_always_cook", "DirectoriesToAlwaysCook"))
        report["never_cook"] = sorted(struct_path(item, "path", "Path") for item in read_property(settings, "directories_to_never_cook", "DirectoriesToNeverCook"))
        report["maps_to_cook"] = sorted(struct_path(item, "file_path", "FilePath") for item in read_property(settings, "maps_to_cook", "MapsToCook"))
        report["game_default_map"] = soft_path_string(unreal, read_property(maps, "game_default_map", "GameDefaultMap"))
        report["settings"] = {}
        for name, native in {"use_pak_file": "UsePakFile", "use_io_store": "bUseIoStore",
                             "cook_all": "bCookAll", "skip_editor_content": "bSkipEditorContent",
                             "include_prerequisites": "IncludePrerequisites", "include_app_local_prerequisites": "IncludeAppLocalPrerequisites",
                             "compressed": "bCompressed", "full_rebuild": "FullRebuild", "share_material_shader_code": "bShareMaterialShaderCode"}.items():
            try:
                report["settings"][name] = read_property(settings, name, native)
            except Exception as error:
                report["settings"][name] = {"unavailable": str(error)}
        for key, required in (("always_cook", REQUIRED_ALWAYS), ("never_cook", REQUIRED_NEVER), ("maps_to_cook", REQUIRED_MAPS)):
            missing = sorted(required - set(report[key]))
            if missing:
                report["errors"].append("Effective " + key + " missing " + ", ".join(missing))
        if report["game_default_map"].split(".", 1)[0] != "/Game/Pax/Maps/Galaxy":
            report["errors"].append("Effective default map is not Galaxy")
        for allowed in REQUIRED_ALWAYS:
            if any(allowed == denied or allowed.startswith(denied + "/") for denied in report["never_cook"]):
                report["errors"].append("Always-cook directory excluded by never-cook: " + allowed)
        # Also establish that the three runtime engine meshes exist in this engine.
        report["engine_mesh_registry"] = {path: unreal.EditorAssetLibrary.does_asset_exist(path)
                                           for path in ("/Engine/BasicShapes/Cube", "/Engine/BasicShapes/Sphere", "/Engine/BasicShapes/Plane")}
        if not all(report["engine_mesh_registry"].values()):
            report["errors"].append("A required runtime engine shape is absent from the editor registry")
    except Exception as error:
        report["errors"].append(type(error).__name__ + ": " + str(error))
    finally:
        after = {str(path): checksum(path) for path in (PROJECT / "Config").rglob("*.ini")}
        report["configuration_unchanged"] = before == after
        if not report["configuration_unchanged"]:
            report["errors"].append("Project configuration changed while the read-only diagnosis was active")
        report["valid"] = not report["errors"]
        target.parent.mkdir(parents=True, exist_ok=True)
        target.write_text(json.dumps(report, indent=2, ensure_ascii=False), encoding="utf8")
        unreal.log("[PaxReleaseSettings] " + ("PASS " if report["valid"] else "FAIL ") + str(target))
    if not report["valid"]:
        raise RuntimeError("Release settings validation failed: " + "; ".join(report["errors"]))


if __name__ == "__main__":
    main()
