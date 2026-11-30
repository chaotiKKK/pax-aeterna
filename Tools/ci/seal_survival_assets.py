"""Seal the audited animated Survival stock to a fresh receipt, without running Unreal.

The receipt binds the existing r4 native import report and current bytes. It does
not attest a fresh native load, animation pose, render, or gameplay validation.
Use the normal native asset tests separately before adopting the new receipt.
"""

import argparse
from copy import deepcopy
import math
from pathlib import Path
import re
import wave

import stage_public_project as stage


PINNED_SOURCE_HASHES = {
    "catalog.json": "fff2bea57204eb14786ae1da27b2eb26d6c25859343fd8c21c9e4601f3f26547",
    "Models/manifest.json": "561f82dd42f539fb0a06dc9f47115200ec367e2cba3e3e6b83dba45ea150f51f",
    "Audio/manifest.json": "64ce8b45c34b86142377900d8e98f1f20f327f1dbbd99589a62fe14a3d6c8f95",
    "LICENSE.txt": "68ff7bc6b457b6035694cb14450f6d56d8843e59f24d2b75cadafc912fb1a463",
}
PINNED_NATIVE_REPORT_SHA256 = "3d8918786198c59da0b00f27bf214fd7e0d15294aadc63516b4030d7b7732dc0"
PROFILE = "pax-survival-animated-stock-v1"


def require(condition, message):
    stage.require(condition, message)


def finite_positive(value):
    return isinstance(value, (int, float)) and not isinstance(value, bool) and math.isfinite(value) and value > 0


def object_path(category, name):
    require(re.fullmatch(r"[A-Za-z0-9_]+", name) is not None, "Invalid Survival asset name.")
    return f"/Game/Pax/Survival/{category}/{name}.{name}"


def unique_rows(rows, field, expected, description):
    require(isinstance(rows, list) and len(rows) == len(expected)
            and all(isinstance(row, dict) and isinstance(row.get(field), str) for row in rows),
            f"Incomplete {description} roster.")
    indexed = {row[field]: row for row in rows}
    require(len(indexed) == len(rows) and set(indexed) == set(expected), f"Unexpected {description} roster.")
    return indexed


def validate_sources(root):
    source = root / stage.SURVIVAL_SOURCE_ROOT
    manifests = {}
    for leaf, _, schema in stage.SURVIVAL_SOURCE_SCHEMAS:
        path = source / leaf
        stage.check_path(root, path)
        require(stage.digest(path.read_bytes()) == PINNED_SOURCE_HASHES[leaf], f"Unpinned stock source: {leaf}")
        if schema:
            data = stage.read_json(path)
            require(isinstance(data, dict) and data.get("schema") == schema, f"Invalid stock manifest: {leaf}")
            manifests[leaf] = data
    catalog, geometry, audio = (manifests[name] for name in ("catalog.json", "Models/manifest.json", "Audio/manifest.json"))
    require(geometry.get("catalogSha256") == PINNED_SOURCE_HASHES["catalog.json"], "Geometry catalogue SHA differs.")
    policy = catalog["meshPolicy"]
    require(policy["enemySkeletalLods"] == 3 and policy["enemyAnimations"] == list(stage.SURVIVAL_MOTIONS),
            "Expected the complete animated enemy source policy.")
    expected = {"SM_Survival_" + row["key"]: "Players" for row in catalog["players"]}
    for key, prefix, category in (("enemies", "Enemy", "Enemies"), ("weapons", "Weapon", "Weapons"), ("props", "Prop", "Props")):
        expected.update({f"SM_Survival_{prefix}_{row['key']}": category for row in catalog[key]})
    require(len(expected) == 32 and geometry.get("meshCount") == 32, "Expected 32 stock model groups.")
    rows = unique_rows(geometry["meshes"], "name", expected, "geometry source")
    limits = {"Players": "playerLodTriangles", "Enemies": "enemyLodTriangles",
              "Weapons": "weaponLodTriangles", "Props": "propLodTriangles"}
    payloads = set()

    def payload(folder, name, sha):
        require(isinstance(name, str) and re.fullmatch(r"[A-Za-z0-9_]+\.(fbx|blend|wav)", name),
                "Unrecognized Survival source filename.")
        require(isinstance(sha, str) and re.fullmatch(r"[0-9a-f]{64}", sha), "Invalid payload SHA.")
        path = source / folder / name
        stage.check_path(root, path)
        require(path not in payloads and stage.digest(path.read_bytes()) == sha, f"Source payload changed or repeated: {name}")
        payloads.add(path)
        return path

    for name, row in rows.items():
        category = expected[name]
        rigged = category in ("Players", "Enemies")
        require(row["category"] == category and len(row["lods"]) == 3
                and len(row["skeletalLods"]) == (3 if rigged else 0), f"Wrong source rig/LOD shape: {name}")
        for lods in (row["lods"], row["skeletalLods"]):
            for index, lod in enumerate(lods):
                payload("Models", lod["file"], lod["sha256"])
                require(isinstance(lod["triangles"], int) and 0 < lod["triangles"] <= policy[limits[category]][index]
                        and lod["uv"] == ["UV0"] and len(lod["dimensionsMetres"]) == 3
                        and all(finite_positive(x) and .025 < x < 6. for x in lod["dimensionsMetres"]),
                        f"Invalid source geometry budget: {lod['file']}")
        if rigged:
            require(row["skeletalName"] == name.replace("SM_", "SK_", 1), f"Wrong rig source name: {name}")
            payload("Models", row["source"], row["sourceSha256"])
            motions = ("Idle", "Move") if category == "Players" else stage.SURVIVAL_MOTIONS
            clips = unique_rows(row["animations"], "name", {
                row["skeletalName"].replace("SK_", "AN_", 1) + "_" + motion for motion in motions}, "animation source")
            for clip in clips.values():
                payload("Models", clip["file"], clip["sha256"])
                require(finite_positive(clip["seconds"]) and clip["frames"] >= 2, "Invalid source animation duration.")
        else:
            require(not row.get("animations"), "Unrigged stock model has animation clips.")
    expected_audio = {f"S_Survival_{weapon}_{phase}" for weapon in stage.SURVIVAL_WEAPONS for phase in ("Fire", "Hit")}
    clips = unique_rows(audio["clips"], "name", expected_audio, "audio source")
    require(audio["sampleRate"] == 48000, "Wrong stock audio sample rate.")
    for clip in clips.values():
        path = payload("Audio", clip["file"], clip["sha256"])
        require(clip["assetPath"] == object_path("Audio", clip["name"])
                and clip["peakDbfs"] <= catalog["audioPolicy"]["peakMaxDbfs"] and clip["loop"] is False,
                "Invalid audio source path or level policy.")
        with wave.open(str(path), "rb") as stream:
            require((stream.getnchannels(), stream.getsampwidth(), stream.getframerate(), stream.getnframes())
                    == (1, 2, 48000, clip["frames"]), f"Stock PCM header changed: {clip['name']}")
    require(len(payloads) == 216, "Incomplete source payload roster.")
    return catalog, geometry, audio


def validate_native_report(root, path, catalog, geometry, audio):
    stage.check_path(root, path)
    require(stage.digest(path.read_bytes()) == PINNED_NATIVE_REPORT_SHA256, "Unpinned native r4 import report.")
    report = stage.read_json(path)
    require(isinstance(report, dict) and report.get("schema") == "pax-survival-unreal-import-v1"
            and report.get("valid") is True and set(report) == {
                "schema", "valid", "catalogSha256", "geometryManifestSha256", "audioManifestSha256", "models", "sounds", "effects"},
            "Unexpected native r4 report shape.")
    for leaf, tag, _ in stage.SURVIVAL_SOURCE_SCHEMAS:
        if leaf != "LICENSE.txt":
            require(report.get(tag) == PINNED_SOURCE_HASHES[leaf], f"Native r4 source SHA differs: {leaf}")
    expected = {object_path("Models/" + row["category"], row["name"]): row for row in geometry["meshes"]}
    models = unique_rows(report["models"], "mesh", expected, "native model")
    for path, native in models.items():
        source = expected[path]
        require(native["lods"] == 3 and native["triangles"] == [lod["triangles"] for lod in source["lods"]],
                "Native static LOD evidence differs.")
        if source["skeletalLods"]:
            directory = "Models/" + source["category"]
            require(native["skeletal"] == object_path(directory, source["skeletalName"]) and native["skeletalLods"] == 3,
                    "Native skeletal LOD evidence differs.")
            expected_clips = {object_path(directory, clip["name"]): clip for clip in source["animations"]}
            for clip_path, clip in unique_rows(native["animations"], "path", expected_clips, "native animation").items():
                require(finite_positive(clip["seconds"]) and abs(clip["seconds"] - expected_clips[clip_path]["seconds"]) <= .08,
                        "Native animation duration differs.")
        else:
            require(not native.get("skeletal") and not native.get("animations"), "Unexpected native rig evidence.")
    expected_sounds = {clip["assetPath"]: clip for clip in audio["clips"]}
    for sound_path, sound in unique_rows(report["sounds"], "path", expected_sounds, "native sound").items():
        source = expected_sounds[sound_path]
        require(finite_positive(sound["seconds"]) and abs(sound["seconds"] - source["durationSeconds"]) < .003
                and sound["peakDbfs"] == source["peakDbfs"], "Native sound evidence differs.")
    effect_paths = {object_path("VFX", Path(name).stem) for name in stage.SURVIVAL_CURRENT_RUNTIME_FILES if "/VFX/NS_" in name}
    for effect in unique_rows(report["effects"], "path", effect_paths, "native effect").values():
        require(effect["pool"] == catalog["vfxPolicy"]["maxPoolSize"]
                and effect["maxDistanceCm"] == catalog["vfxPolicy"]["cullDistanceCm"]
                and finite_positive(effect["cpuEmitterCount"]) and finite_positive(effect["spawnedSprites"])
                and finite_positive(effect["oneShotMaxLifetimeSeconds"]), "Invalid native effect budget evidence.")
    return report


def prepare(root, native_report, output, apply):
    root = root.resolve(strict=True)
    output = output.resolve()
    require(output != (root / stage.SURVIVAL_RECEIPT).resolve(), "Do not overwrite the canonical Survival receipt.")
    require(output.is_absolute() and output.suffix == ".json" and not output.exists(), "Use a fresh JSON output path.")
    catalog, geometry, audio = validate_sources(root)
    native = validate_native_report(root, native_report, catalog, geometry, audio)
    expected = set(stage.SURVIVAL_CURRENT_RUNTIME_FILES)
    require(set(stage.files_in(root, stage.SURVIVAL_ROOT, stage.PACKAGE_SUFFIXES)) == expected,
            "The current Survival runtime roster differs.")
    records = []
    for name in sorted(expected):
        path = root / name
        stage.check_path(root, path)
        data = path.read_bytes()
        require(data, f"Empty Survival package: {name}")
        records.append({"relativeFile": name, "bytes": len(data), "sha256": stage.digest(data)})
    receipt = deepcopy(native)
    receipt.update(licenseSha256=PINNED_SOURCE_HASHES["LICENSE.txt"], runtimePackages=records,
                   verifiedImportReceiptSha256=PINNED_NATIVE_REPORT_SHA256,
                   sealVerification={"mode": "offline-stock-integrity", "profile": PROFILE,
                                     "sourcePayloadCount": 216, "runtimePackageCount": 176,
                                     "freshNativeSemanticsVerified": False})
    if apply:
        output.parent.mkdir(parents=True, exist_ok=True)
        with output.open("xb") as stream:
            stream.write(stage.encode_json(receipt))
    return receipt


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, required=True)
    parser.add_argument("--native-report", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--apply", action="store_true", help="Write the verified receipt to a fresh file; otherwise inspect only.")
    args = parser.parse_args()
    try:
        receipt = prepare(args.source, args.native_report.resolve(strict=True), args.output, args.apply)
    except (OSError, ValueError, KeyError, TypeError, wave.Error) as error:
        parser.exit(1, f"Survival sealing failed: {error}\n")
    print(stage.encode_json(receipt).decode("utf-8"), end="")


if __name__ == "__main__":
    main()
