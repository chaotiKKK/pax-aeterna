"""Correct canonical Survival material usages and measure native skinned bounds."""

import json
import os
from pathlib import Path
import shutil
import sys

import unreal


sys.path.insert(0, str(Path(__file__).resolve().parent))
from import_sector_survival import (ANIMATION_ROOT_FORMAT, ASSETS, DESTINATION, MATERIALS, PALETTE_USAGE, PROJECT,
                                    SOURCE, TAG, digest, json_data, normalize_fbx_root_scale, properties,
                                    require, save, signature)


def xyz(vector):
    return [round(float(vector.x), 5), round(float(vector.y), 5), round(float(vector.z), 5)]


def box(value):
    return {"originCm": xyz(value.origin), "sizeCm": [round(2 * axis, 4) for axis in xyz(value.box_extent)]}


def transform(value):
    rotation = value.rotation
    return {"translationCm": xyz(value.translation), "scale": xyz(value.scale3d),
            "rotationQuat": [round(float(axis), 6) for axis in (rotation.x, rotation.y, rotation.z, rotation.w)]}


def find_asset(folder, name, kind):
    path = f"{DESTINATION}/{folder}/{name}.{name}"
    item = unreal.load_asset(path)
    require(isinstance(item, kind), f"Missing expected {kind}: {path}")
    return item


def measure_rigs(geometry):
    unreal.load_module("AnimationBlueprintLibrary")
    require(hasattr(unreal, "AnimationLibrary"), "Cannot query native AnimationLibrary poses.")
    rigs = []
    for row in geometry["meshes"]:
        if row["category"] != "Players":
            continue
        static = find_asset("Models/Players", row["name"], unreal.StaticMesh)
        skeletal = find_asset("Models/Players", row["skeletalName"], unreal.SkeletalMesh)
        component = unreal.new_object(unreal.SkeletalMeshComponent)
        component.set_skeletal_mesh_asset(skeletal)
        bones = []
        for index in range(component.get_num_bones()):
            name = component.get_bone_name(index)
            pose = component.get_ref_pose_transform(index)
            bones.append({"name": str(name), **transform(pose)})
        require(len(bones) >= 3, f"Missing reference bones for {row['skeletalName']}")
        clips = {}
        for clip in row["animations"]:
            animation = find_asset("Models/Players", clip["name"], unreal.AnimSequence)
            samples = {}
            for bone in bones:
                samples[bone["name"]] = [transform(unreal.AnimationLibrary.get_bone_pose_for_time(
                    animation, bone["name"], clip["seconds"] * time, False)) for time in (0., .25, .5, .75)]
            clips[clip["name"]] = samples
        rigs.append({"mesh": row["name"], "sourceCm": [100 * x for x in row["lods"][0]["dimensionsMetres"]],
                     "static": box(static.get_bounds()), "skeletalImported": box(skeletal.get_imported_bounds()),
                     "skeletalExtended": box(skeletal.get_bounds()), "referenceBones": bones, "clipSamples": clips,
                     "skeletalLod0Vertices": unreal.get_editor_subsystem(unreal.SkeletalMeshEditorSubsystem).get_num_verts(skeletal, 0)})
    require(len(rigs) == 3, "Expected three native player meshes.")
    return rigs


def fix_animation_roots(output, geometry, receipt_path, receipt, records):
    previous_sha = digest(receipt_path)
    previous_poses = measure_rigs(geometry)
    assets = {}
    for row in geometry["meshes"]:
        if row["category"] != "Players":
            continue
        mesh = find_asset("Models/Players", row["skeletalName"], unreal.SkeletalMesh)
        for clip in row["animations"]:
            name = clip["name"]
            animation = find_asset("Models/Players", name, unreal.AnimSequence)
            package = f"Content/Pax/Survival/Models/Players/{name}.uasset"
            require(package in records and ASSETS.get_metadata_tag(animation, TAG) == clip["sha256"],
                    f"Unexpected original animation at {package}")
            assets[package] = (mesh, animation, clip)
    require(len(assets) == 6, "Expected all six original animation packages.")
    backup = output / "original-animation"
    backup.mkdir()
    for package in assets:
        shutil.copyfile(PROJECT / package, backup / Path(package).name)
    shutil.copyfile(receipt_path, output / "original-import-receipt.json")

    clips = []
    for package, (mesh, animation, clip) in assets.items():
        keys = normalize_fbx_root_scale(animation, mesh)
        require(keys > 0, f"Expected 100:1 mismatch in original clip {clip['name']}")
        clips.append({"package": package, "correctedKeys": keys})
    corrected = measure_rigs(geometry)
    for old, new in zip(previous_poses, corrected, strict=True):
        root = old["referenceBones"][0]
        require(old["skeletalImported"] == new["skeletalImported"] and old["referenceBones"] == new["referenceBones"],
                f"Rig reference state should be preserved for {old['mesh']}")
        for name, poses in new["clipSamples"].items():
            before_poses = old["clipSamples"][name]
            for bone, transforms in poses.items():
                for replaced, original in zip(transforms, before_poses[bone], strict=True):
                    if bone == root["name"]:
                        require(replaced["translationCm"] == original["translationCm"]
                                and replaced["rotationQuat"] == original["rotationQuat"]
                                and all(abs(a-b)<.001 for a,b in zip(replaced["scale"], root["scale"])),
                                f"Root transforms drifted after repair in {name}")
                    else:
                        require(replaced == original, f"Non-root transforms drifted in {name}.{bone}")
    for info in clips:
        name = info["package"]
        _, animation, clip = assets[name]
        save(animation, signature([ANIMATION_ROOT_FORMAT, clip["sha256"]]))
        path = PROJECT / name
        records[name].update(bytes=path.stat().st_size, sha256=digest(path))
        info["sha256"] = records[name]["sha256"]
    for name, row in records.items():
        require(digest(PROJECT / name) == row["sha256"], f"Unexpected additional package write: {name}")
    evidence = output / "animation-root-repair-proof.json"
    evidence.write_text(json.dumps({"valid": True, "clips": clips, "rigs": corrected}, indent=2) + "\n", encoding="utf-8")
    receipt["animationRootRevision"] = {"previousReceiptSha256": previous_sha, "evidenceSha256": digest(evidence),
                                        "correctedPackageCount": len(clips), "rootFormat": ANIMATION_ROOT_FORMAT}
    (output / "import-receipt.json").write_text(json.dumps(receipt, ensure_ascii=False, indent=2, sort_keys=True) + "\n",
                                               encoding="utf-8")
    print(f"Pax Survival corrected {len(clips)} native animation root tracks: {evidence}")


def main():
    output = Path(os.environ["PAX_SURVIVAL_ART_OUTPUT"])
    require(output.is_absolute() and not output.exists(), "Use a fresh absolute Survival art output directory.")
    output.mkdir(parents=True)
    manifest_path = SOURCE / "Models/manifest.json"
    geometry = json_data(manifest_path)
    receipt_path = SOURCE / "import-receipt.json"
    old_receipt = digest(receipt_path)
    receipt = json_data(receipt_path)
    records = {row["relativeFile"]: row for row in receipt["runtimePackages"]}
    require(len(records) == 103 and receipt["valid"] and receipt["geometryManifestSha256"] == digest(manifest_path),
            "Expected the sealed Survival import roster.")
    for name, row in records.items():
        path = PROJECT / name
        require(path.is_file() and path.stat().st_size == row["bytes"] and digest(path) == row["sha256"],
                f"Sealed Survival asset changed: {name}")
    if os.environ.get("PAX_SURVIVAL_ART_FIX_ANIMATION") == "1":
        fix_animation_roots(output, geometry, receipt_path, receipt, records)
        return
    if os.environ.get("PAX_SURVIVAL_ART_DIAGNOSE_ONLY") == "1":
        proof_path = output / "rig-animation-proof.json"
        output.mkdir(parents=True, exist_ok=True)
        proof_path.write_text(json.dumps({"rigs": measure_rigs(geometry)}, indent=2) + "\n", encoding="utf-8")
        print(f"Pax Survival measured animated player poses: {proof_path}")
        return
    roster = {}
    for key, values in geometry["palette"].items():
        name = "M_Survival_" + key
        full_name = f"Content/Pax/Survival/Materials/{name}.uasset"
        require(full_name in records, f"Missing recorded palette package {full_name}")
        material = find_asset("Materials", name, unreal.Material)
        require(ASSETS.get_metadata_tag(material, TAG) == signature(["palette-v1", values]),
                f"Unexpected palette metadata: {name}")
        roster[full_name] = (material, values)
    require(len(roster) == 13, "Expected the thirteen authored palette assets.")

    # Collect measurements before changing packages so a diagnostic failure is non-mutating.
    rigs = measure_rigs(geometry)
    backup = output / "original-palette"
    backup.mkdir()
    for name in roster:
        shutil.copyfile(PROJECT / name, backup / Path(name).name)
    shutil.copyfile(receipt_path, output / "original-import-receipt.json")

    for material, _ in roster.values():
        properties(material, **PALETTE_USAGE)
        require(all(material.get_editor_property(key) is expected for key, expected in PALETTE_USAGE.items()),
                f"Unreal rejected a palette usage flag on {material.get_name()}")
        MATERIALS.recompile_material(material)
    for name, (material, values) in roster.items():
        save(material, signature(["palette-v2", values, PALETTE_USAGE]))
        path = PROJECT / name
        records[name].update(bytes=path.stat().st_size, sha256=digest(path))
    for name, row in records.items():
        require(digest(PROJECT / name) == row["sha256"], f"Unexpected additional package write: {name}")

    proof = {"valid": True, "oldReceiptSha256": old_receipt, "usage": PALETTE_USAGE, "rigs": rigs,
             "changedMaterials": [{"package": name, "sha256": records[name]["sha256"], "sourceEmissiveFactor": values[3]}
                                  for name, (_, values) in roster.items()]}
    proof_path = output / "material-and-rig-proof.json"
    proof_path.write_text(json.dumps(proof, indent=2) + "\n", encoding="utf-8")
    receipt["materialUsageRevision"] = {"previousReceiptSha256": old_receipt, "evidenceSha256": digest(proof_path),
                                        "correctedPackageCount": len(roster), "flags": PALETTE_USAGE}
    pending = output / "import-receipt.json"
    pending.write_text(json.dumps(receipt, ensure_ascii=False, indent=2, sort_keys=True) + "\n", encoding="utf-8")
    print(f"Pax Survival patched {len(roster)} materials and measured {len(rigs)} native rigs: {proof_path}")


if __name__ == "__main__":
    main()
