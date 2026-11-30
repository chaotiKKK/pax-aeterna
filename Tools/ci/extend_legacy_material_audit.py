"""Extend the actual 530-entry runtime audit with seven hash-pinned prior paths.

This preparation tool never loads Unreal classes, edits asset packages or starts
another process. The coordinator executes it only inside a source-edit window;
the generated C++ roster still needs a native rebuild and actual class/shader QA.
"""
import argparse
from collections import Counter
from datetime import datetime, timezone
import hashlib
import json
from pathlib import Path
import re


ROOT = Path(__file__).resolve().parents[2]
ADMISSION_SHA256 = "74a3cab19ca36ad9adda6ec2b57d9833a27be1d2db8f543dba145c21994d3161"
MATERIAL_NAMES = ("M_PaxHull", "M_PaxPlanet", "M_PaxStar", "M_PaxNebula",
                  "M_PaxRoute", "M_PaxAtmosphere", "M_PaxClouds")
OLD_COUNTS = {"Mesh": 261, "Material": 52, "Texture": 44, "SoundWave": 173}
NEW_COUNTS = {"Mesh": 261, "Material": 59, "Texture": 44, "SoundWave": 173}
ENTRY_PATTERN = r'^\s*\{TEXT\("([^"\n]+)"\),EAuditKind::(\w+),(\d+),(\d+),(\d+)\},\s*$'


def require(condition, message):
    if not condition:
        raise SystemExit(message)


def sha(path):
    with Path(path).open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def read_pinned(path, expected_hash):
    path = path.resolve(strict=True)
    require(isinstance(expected_hash, str) and re.fullmatch(r"[a-fA-F0-9]{64}", expected_hash),
            "A receipt needs an explicit SHA256 pin")
    require(sha(path) == expected_hash.lower(), "Receipt identity changed: " + str(path))
    return path, json.loads(path.read_text(encoding="utf-8-sig"))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--admission", type=Path, required=True)
    parser.add_argument("--admission-sha256", required=True)
    parser.add_argument("--runtime-extension", type=Path, required=True)
    parser.add_argument("--runtime-extension-sha256", required=True)
    parser.add_argument("--output-receipt", type=Path, required=True)
    args = parser.parse_args()
    require(args.admission_sha256.lower() == ADMISSION_SHA256,
            "This bounded extension requires the reviewed actual V7 admission")
    admission_path, admission = read_pinned(args.admission, ADMISSION_SHA256)
    extension_path, extension = read_pinned(args.runtime_extension, args.runtime_extension_sha256)
    require(admission.get("success") is True and admission.get("canonical_admission_completed") is True
            and admission.get("all_input_hashes_unchanged") is True,
            "The pinned canonical admission is not complete/successful")
    require(extension.get("valid") is True and extension.get("expectedAssets") == 530
            and extension.get("counts") == OLD_COUNTS
            and extension.get("admissionSHA256") == ADMISSION_SHA256
            and Path(extension["admission"]).resolve(strict=True) == admission_path,
            "The parent audit extension does not describe the actual admitted 530 roster")

    target = (ROOT / "Source/PaxGame/Private/PaxRuntimeAssetAudit.generated.inl").resolve(strict=True)
    require(Path(extension["generatedFile"]).resolve(strict=True) == target
            and sha(target) == extension["generatedFileSHA256"],
            "The current roster differs from its actual 530-extension receipt")
    original = target.read_bytes()
    original_sha = sha(target)
    text = original.decode("utf-8-sig")
    entries = [(p, k, int(l), int(w), int(h))
               for p, k, l, w, h in re.findall(ENTRY_PATTERN, text, re.M)]
    require(len(entries) == len({e[0] for e in entries}) == 530
            and Counter(e[1] for e in entries) == OLD_COUNTS,
            "The exact prior 530 typed entries are absent, duplicated or changed")
    manifest_match = re.search(r'\bManifestSHA256\s*=\s*TEXT\("([a-f0-9]{64})"\)', text)
    require(manifest_match is not None and manifest_match.group(1) == extension["runtimeManifestSHA256"],
            "The current roster has a different parent runtime manifest identity")

    protected_before = admission["protected_prior_content_before"]
    protected_after = admission["protected_prior_content_after"]
    existing = {e[0] for e in entries}
    prior_materials = []
    material_root = (ROOT / "Content/Pax/Materials").resolve(strict=True)
    for name in MATERIAL_NAMES:
        asset_file = (material_root / (name + ".uasset")).resolve(strict=True)
        require(asset_file.parent == material_root and asset_file.is_file(),
                "A selected prior material file escaped its expected directory")
        key = str(asset_file)
        record = protected_before.get(key)
        require(record is not None and record == protected_after.get(key),
                "A selected prior material lacks matching protected before/after bytes: " + name)
        require(type(record.get("size")) is int and record["size"] > 0
                and asset_file.stat().st_size == record["size"] and sha(asset_file) == record["sha256"],
                "A selected prior material no longer matches the admitted protected bytes: " + name)
        object_path = "/Game/Pax/Materials/" + name + "." + name
        require(object_path not in existing, "A requested legacy material is already in the roster: " + name)
        existing.add(object_path)
        entries.append((object_path, "Material", 0, 0, 0))
        prior_materials.append(dict(objectPath=object_path, expectedKind="Material", file=key,
                                    bytes=record["size"], sha256=record["sha256"],
                                    provenance="Pinned V7 protected_prior_content_before and protected_prior_content_after"))
    entries.sort()
    require(len(entries) == len({e[0] for e in entries}) == 537
            and Counter(e[1] for e in entries) == NEW_COUNTS,
            "The extended runtime roster is not the exact expected 537-entry set")
    payload = dict(parentRuntimeManifestSHA256=manifest_match.group(1),
                   parentGeneratedFileSHA256=original_sha, admissionSHA256=ADMISSION_SHA256,
                   parentExtensionReceiptSHA256=args.runtime_extension_sha256.lower(),
                   priorMaterialFiles=prior_materials, assets=entries)
    manifest = hashlib.sha256(json.dumps(payload, sort_keys=True, separators=(",", ":")).encode("utf-8")).hexdigest()
    lines = ["// Generated from the actual 530-entry roster and seven unchanged prior material paths.",
             "// These are expected types; only the native runtime audit proves loaded class/shader validity.",
             "// Admission receipt SHA256 " + ADMISSION_SHA256,
             "// Parent runtime manifest SHA256 " + manifest_match.group(1),
             'static const TCHAR* ManifestSHA256=TEXT("' + manifest + '");',
             "static const FExpectedAsset ExpectedAssets[]={"]
    lines.extend('    {TEXT("%s"),EAuditKind::%s,%d,%d,%d},' % e for e in entries)
    lines.append("};")
    generated = ("\n".join(lines) + "\n").encode("utf-8")

    saved_root = (ROOT / "Saved/QualityUpgrade").resolve(strict=True)
    backup = saved_root / "runtime-asset-audit-before-legacy-materials.inl"
    output = args.output_receipt.resolve()
    require(output.is_relative_to(saved_root) and output not in (backup, admission_path, extension_path),
            "Use a new receipt below the project QualityUpgrade evidence directory")
    require(not backup.exists() and not output.exists(), "The legacy-extension backup/receipt already exists")
    require(sha(target) == original_sha and sha(admission_path) == ADMISSION_SHA256
            and sha(extension_path) == args.runtime_extension_sha256.lower(),
            "An input changed during legacy-roster preparation")
    for material in prior_materials:
        require(sha(Path(material["file"])) == material["sha256"],
                "A selected prior material changed during preparation")
    # Only the generated source roster and new evidence are written. Asset
    # files are never modified, loaded, imported, compiled or saved by this tool.
    with backup.open("xb") as stream:
        stream.write(original)
    require(sha(backup) == original_sha, "The 530-entry backup differs from its verified input")
    with target.open("wb") as stream:
        stream.write(generated)
    require(target.read_bytes() == generated, "The generated roster write was incomplete")
    result = dict(schema="pax-legacy-material-audit-extension-v1", valid=True,
                  capturedUTC=datetime.now(timezone.utc).isoformat(),
                  admission=str(admission_path), admissionSHA256=ADMISSION_SHA256,
                  parentExtensionReceipt=str(extension_path), parentExtensionReceiptSHA256=args.runtime_extension_sha256.lower(),
                  parentRuntimeManifestSHA256=manifest_match.group(1), parentGeneratedFileSHA256=original_sha,
                  baselineBackup530=str(backup), baselineFileSHA256=sha(backup),
                  runtimeManifestSHA256=manifest, expectedAssets=len(entries), counts=dict(Counter(e[1] for e in entries)),
                  addedExpectedMaterials=prior_materials, assets=entries,
                  generatedFile=str(target), generatedFileSHA256=sha(target),
                  loadedAssetClassesVerified=False, ownShaderMapsVerified=False, contentAssetFilesWritten=False,
                  nativeRebuildAndCookStillRequired=True,
                  evidenceBoundary="Existing protected file bytes and expected object paths only. Names are not class proof; the fresh native audit must load all537 typed assets and validate their own shader maps.")
    output.parent.mkdir(parents=True, exist_ok=True)
    with output.open("x", encoding="utf-8", newline="\n") as stream:
        json.dump(result, stream, indent=2)
        stream.write("\n")
    print(json.dumps(dict(valid=True, expectedAssets=len(entries), runtimeManifestSHA256=manifest,
                          generatedFileSHA256=result["generatedFileSHA256"], receipt=str(output))))


if __name__ == "__main__":
    main()
