"""Reconcile the shared Survival Niagara view distance with the arena camera."""

import json
import os
from pathlib import Path
import shutil
import sys

import unreal

sys.path.insert(0, str(Path(__file__).resolve().parent))
from import_sector_survival import ASSETS, DESTINATION, PROJECT, SOURCE, TAG, digest, json_data, require, save
from pax_survival_niagara import LEGACY_VIEW_DISTANCE_CM, distance_effect_key, recipes


EFFECT = "NET_Survival_LocalCombat"
EFFECT_PATH = f"{DESTINATION}/VFX/{EFFECT}.{EFFECT}"
PACKAGE = f"Content/Pax/Survival/VFX/{EFFECT}.uasset"
CAMERA_DISTANCE_CM = 9500


def write_json(path, document):
    path.write_text(json.dumps(document, indent=2, sort_keys=True, ensure_ascii=False) + "\n", encoding="utf-8")


def verify_native_policy(effect, policy):
    return {
        "maxDistanceCm": effect.get_editor_property("system_scalability_settings").get_editor_property("settings")[0]
                            .get_editor_property("max_distance"),
        "systems": [verify_system(name, effect, policy) for name, _ in recipes()],
        "effectType": effect.get_path_name(),
    }


def verify_system(name, effect, policy):
    target = f"{DESTINATION}/VFX/{name}.{name}"
    system = unreal.load_asset(target)
    require(isinstance(system, unreal.NiagaraSystem), f"Missing native Niagara effect {target}")
    require(system.get_editor_property("effect_type") == effect
            and not system.get_editor_property("override_scalability_settings"),
            f"Shared scalability is overridden in {target}")
    bounds = system.get_editor_property("FixedBounds")
    limit = policy["boundsCm"]
    minimum = [getattr(bounds.min, axis) for axis in "xyz"]
    maximum = [getattr(bounds.max, axis) for axis in "xyz"]
    require(system.get_editor_property("bFixedBounds") and minimum == [-limit]*3 and maximum == [limit]*3,
            f"Unexpected fixed culling bounds: {target}")
    return {"system": target, "fixedBoundsMinCm": minimum, "fixedBoundsMaxCm": maximum,
            "sharedPolicyActive": True}


def load_rule(effect, expected_distance, pool):
    envelope = effect.get_editor_property("system_scalability_settings")
    settings = list(envelope.get_editor_property("settings"))
    require(len(settings) == 1, "Expected one cross-platform Survival effect scalability rule.")
    rule = settings[0]
    require(rule.get_editor_property("cull_by_distance") and rule.get_editor_property("max_distance") == expected_distance
            and rule.get_editor_property("cull_max_instance_count") and rule.get_editor_property("max_instances") == 72
            and rule.get_editor_property("cull_per_system_max_instance_count")
            and rule.get_editor_property("max_system_instances") == pool,
            "Survival camera cull distance or instance budgets differ.")
    return envelope, rule


def main():
    output = Path(os.environ["PAX_SURVIVAL_VFX_OUTPUT"])
    require(output.is_absolute() and not output.exists(), "Use a fresh absolute VFX proof directory.")
    output.mkdir(parents=True)
    catalog_file = SOURCE / "catalog.json"
    geometry_file = SOURCE / "Models/manifest.json"
    receipt_file = SOURCE / "import-receipt.json"
    catalog = json_data(catalog_file)
    receipt = json_data(receipt_file)
    policy = catalog["vfxPolicy"]
    records = {row["relativeFile"]: row for row in receipt["runtimePackages"]}
    require(len(records) == 103 and receipt["valid"] and PACKAGE in records
            and digest(catalog_file) == receipt["catalogSha256"]
            and digest(geometry_file) == receipt["geometryManifestSha256"], "The closed Survival source receipt differs.")
    for name, row in records.items():
        path = PROJECT / name
        require(path.is_file() and path.stat().st_size == row["bytes"] and digest(path) == row["sha256"],
                f"Survival package SHA changed: {name}")
    effect = unreal.load_asset(EFFECT_PATH)
    require(isinstance(effect, unreal.NiagaraEffectType)
            and ASSETS.get_metadata_tag(effect, TAG) == distance_effect_key(policy),
            "The canonical shared Survival effect type has different provenance.")

    original_distance = policy["cullDistanceCm"]
    envelope, rule = load_rule(effect, original_distance, policy["maxPoolSize"])
    original = verify_native_policy(effect, policy)
    require(len(original["systems"]) == 10, "Not all ten native effects use the shared policy.")
    if os.environ.get("PAX_SURVIVAL_VFX_RELOAD_ONLY") == "1":
        require(original_distance == CAMERA_DISTANCE_CM, "Expected the corrected camera policy in a new editor process.")
        write_json(output / "vfx-distance-proof.json", {"valid": True, "freshReload": True, **original})
        print(f"Pax Survival reloaded distance {original_distance} cm across all ten Niagara systems")
        return

    require(original_distance == LEGACY_VIEW_DISTANCE_CM, "Expected the original 55 m VFX rule.")
    for file in (catalog_file, geometry_file, receipt_file, PROJECT / PACKAGE):
        name = "original-" + ("geometry-manifest.json" if file == geometry_file else file.name)
        shutil.copyfile(file, output / name)
    rule.set_editor_property("max_distance", CAMERA_DISTANCE_CM)
    envelope.set_editor_property("settings", [rule])
    effect.set_editor_property("system_scalability_settings", envelope)
    policy["cullDistanceCm"] = CAMERA_DISTANCE_CM
    load_rule(effect, CAMERA_DISTANCE_CM, policy["maxPoolSize"])
    save(effect, distance_effect_key(policy))
    updated = verify_native_policy(effect, policy)
    require(updated["systems"] == original["systems"], "System reference or spatial culling changed unexpectedly.")
    records[PACKAGE].update(bytes=(PROJECT / PACKAGE).stat().st_size, sha256=digest(PROJECT / PACKAGE))
    for name, row in records.items():
        require(digest(PROJECT / name) == row["sha256"], f"Unexpected additional package change: {name}")
    proof = output / "vfx-distance-proof.json"
    write_json(proof, {"valid": True, "oldDistanceCm": original_distance, "changedPackage": PACKAGE, **updated})

    old_catalog = catalog_file.read_bytes()
    old_line = f'"cullDistanceCm": {original_distance}'.encode("ascii")
    new_line = f'"cullDistanceCm": {CAMERA_DISTANCE_CM}'.encode("ascii")
    require(old_catalog.count(old_line)==1, "Unexpected Survival catalogue layout.")
    new_catalog = old_catalog.replace(old_line, new_line)
    require(json.loads(new_catalog) == catalog, "Unexpected change beyond camera policy.")
    (output / "catalog.json").write_bytes(new_catalog)
    old_catalog_sha = receipt["catalogSha256"].encode("ascii")
    new_catalog_sha = digest(output / "catalog.json").encode("ascii")
    old_geometry = geometry_file.read_bytes()
    require(old_geometry.count(old_catalog_sha)==1, "The model roster must identify the original catalog hash.")
    new_geometry = output / "geometry-manifest.json"
    new_geometry.write_bytes(old_geometry.replace(old_catalog_sha, new_catalog_sha))
    receipt.update(catalogSha256=new_catalog_sha.decode("ascii"), geometryManifestSha256=digest(new_geometry))
    for item in receipt["effects"]:
        item["maxDistanceCm"] = CAMERA_DISTANCE_CM
    receipt["niagaraDistanceRevision"] = {"oldDistanceCm": original_distance, "newDistanceCm": CAMERA_DISTANCE_CM,
        "previousReceiptSha256": digest(receipt_file), "evidenceSha256": digest(proof), "changedPackage": PACKAGE}
    write_json(output / "import-receipt.json", receipt)
    print(f"Pax Survival updated shared Niagara view distance to {CAMERA_DISTANCE_CM} cm: {proof}")


if __name__ == "__main__":
    main()
