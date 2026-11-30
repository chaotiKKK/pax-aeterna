"""Prepare the explicitly authorized local user-source package; never imports runtime assets.

Run once. Both output directories must be new. Original files are only read.
The closed payload roster excludes its own manifest and verification receipt,
whose identities are recorded separately to avoid a self-referential hash.
"""
from __future__ import annotations

import hashlib
import io
import json
import os
from pathlib import Path, PurePosixPath
import shutil
import stat
import struct
import sys
from datetime import datetime, timezone
import zipfile

from PIL import Image


PROJECT = Path(r"F:\PaxAeterna")
AUDIT = PROJECT / "Saved/QualityUpgrade/user-assets-20261117"
PACKAGE = PROJECT / "Assets/UserImports/2026-11-17"
PREVIEWS = AUDIT / "previews"
RESUME_VERIFIED = "--resume-verified-partial" in sys.argv[1:]


def digest(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as stream:
        for chunk in iter(lambda: stream.read(4 * 1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()


def write_json(path: Path, value) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("x", encoding="utf-8", newline="\n") as stream:
        json.dump(value, stream, ensure_ascii=False, indent=2)
        stream.write("\n")


def write_text(path: Path, value: str) -> None:
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("x", encoding="utf-8", newline="\n") as stream:
        stream.write(value)


def safe_member(root: Path, member: zipfile.ZipInfo) -> Path:
    name = member.filename.replace("\\", "/")
    parts = PurePosixPath(name).parts
    if not parts or name.startswith("/") or any(p in (".", "..") or ":" in p or p.endswith((" ", ".")) for p in parts):
        raise ValueError(f"Unsafe archive path: {member.filename!r}")
    if stat.S_ISLNK(member.external_attr >> 16):
        raise ValueError(f"Archive symlink rejected: {member.filename!r}")
    result = root.joinpath(*parts)
    if not result.resolve().is_relative_to(root.resolve()):
        raise ValueError(f"Archive path escapes output: {member.filename!r}")
    return result


def filtered_extract(raw: Path, destination: Path, kind: str) -> dict:
    included, excluded, seen, collisions = [], [], set(), []
    destination.mkdir(parents=True, exist_ok=RESUME_VERIFIED)
    with zipfile.ZipFile(raw) as archive:
        members = archive.infolist()
        if len(members) > 10000 or sum(m.file_size for m in members) > 1024**3:
            raise ValueError("Archive exceeds this preparation's bounded limits")
        for entry_index, member in enumerate(members):
            target = safe_member(destination, member)
            key = str(target.relative_to(destination)).casefold()
            if key in seen:
                original_target = target
                target = target.with_name(f"{target.stem}__zip-entry-{entry_index:05d}{target.suffix}")
                key = str(target.relative_to(destination)).casefold()
                if key in seen:
                    raise ValueError("Collision-resolved output path is not unique")
                collisions.append({"archive_entry_index_zero_based": entry_index, "original_archive_path": member.filename, "resolved_output_path": target.relative_to(PACKAGE).as_posix(), "reason": "Duplicate original path; both distinct archive entries preserved without overwriting.", "first_output_path": original_target.relative_to(PACKAGE).as_posix()})
            seen.add(key)
            if member.file_size > 512 * 1024**2:
                raise ValueError("Archive entry exceeds the bounded single-entry limit")
            if member.is_dir():
                continue
            suffix = target.suffix.lower()
            allowed = suffix in {".glb", ".png", ".jpg", ".jpeg", ".webp"} if kind == "iss" else suffix == ".ogg" or target.name.lower() == "license.txt"
            if not allowed:
                excluded.append(member.filename)
                continue
            target.parent.mkdir(parents=True, exist_ok=True)
            if not target.parent.resolve().is_relative_to(destination.resolve()):
                raise ValueError("Resolved extraction parent escaped output")
            if target.exists():
                if not RESUME_VERIFIED:
                    raise FileExistsError(target)
                with archive.open(member) as source:
                    expected_hash = hashlib.file_digest(source, "sha256").hexdigest()
                if digest(target) != expected_hash:
                    raise ValueError("Existing partial extraction differs from its archive entry")
            else:
                with archive.open(member) as source, target.open("xb") as output:
                    shutil.copyfileobj(source, output, 1024 * 1024)
            if target.stat().st_size != member.file_size:
                raise ValueError("Extracted byte count does not match archive entry")
            included.append({"archive_entry_index_zero_based": entry_index, "archive_path": member.filename, "package_path": target.relative_to(PACKAGE).as_posix(), "size_bytes": member.file_size, "sha256": digest(target), "zip_crc32": f"{member.CRC:08x}"})
    return {"source_archive": raw.name, "kind": kind, "selected_entries": included, "excluded_entries": excluded, "input_path_collisions": collisions, "gates": {"all_entry_paths_checked": True, "no_symlinks": True, "unique_output_paths": True, "input_path_collisions_preserved_with_entry_suffix": True, "resolved_root_containment": True, "bounded_sizes": True, "zip_crc_checked_on_read": True}}


def glb_data(path: Path):
    blob = path.read_bytes()
    magic, version, total = struct.unpack_from("<4sII", blob)
    if magic != b"glTF" or version != 2 or total != len(blob):
        raise ValueError("Invalid GLB header")
    position, document, binary = 12, None, None
    while position + 8 <= len(blob):
        size, kind = struct.unpack_from("<I4s", blob, position)
        start, end = position + 8, position + 8 + size
        if end > len(blob):
            raise ValueError("Invalid GLB chunk extent")
        if kind == b"JSON":
            document = json.loads(blob[start:end].decode("utf-8").rstrip("\x00 \t\r\n"))
        elif kind == b"BIN\x00":
            binary = (start, size)
        position = end
    if document is None or binary is None:
        raise ValueError("Expected GLB JSON and BIN chunks")
    return blob, document, binary


def make_previews(model: Path, source_identity: dict, chosen_images=None):
    blob, document, binary = glb_data(model)
    materials_by_image = {}
    for index, material in enumerate(document.get("materials", [])):
        texture = material.get("pbrMetallicRoughness", {}).get("baseColorTexture")
        if texture is not None:
            image = document["textures"][texture["index"]]["source"]
            materials_by_image.setdefault(image, []).append({"index": index, "name": material.get("name")})
    candidates = list(materials_by_image) if chosen_images is None else chosen_images
    results = []
    for image_index in candidates[:3]:
        if image_index not in materials_by_image:
            raise ValueError("Preview must reference a material's actual baseColorTexture")
        image = document["images"][image_index]
        view = document["bufferViews"][image["bufferView"]]
        if view.get("buffer", 0) != 0 or document["buffers"][0].get("uri"):
            raise ValueError("Preview only supports embedded BIN buffer images")
        offset, count = view.get("byteOffset", 0), view["byteLength"]
        if offset < 0 or offset + count > binary[1]:
            raise ValueError("Image buffer view escapes BIN chunk")
        encoded = blob[binary[0] + offset:binary[0] + offset + count]
        extension = ".png" if image.get("mimeType") == "image/png" else ".jpg" if image.get("mimeType") == "image/jpeg" else None
        if extension is None:
            raise ValueError("Only PNG/JPEG preview copying is authorized here")
        with Image.open(io.BytesIO(encoded)) as picture:
            original_dimensions = list(picture.size)
            name = source_identity["canonical_source_filename"].removesuffix(".zip").removesuffix(".glb")
            target = PREVIEWS / f"{name}__basecolor-image-{image_index:02d}{extension}"
            downscaled = max(picture.size) > 4096
            if downscaled:
                picture.thumbnail((4096, 4096), Image.Resampling.LANCZOS)
                with target.open("xb") as output:
                    picture.save(output, format="JPEG" if extension == ".jpg" else "PNG", **({"quality": 95, "subsampling": 0} if extension == ".jpg" else {}))
                dimensions = list(picture.size)
            else:
                with target.open("xb") as output:
                    output.write(encoded)
                dimensions = original_dimensions
        results.append({"path": str(target), "source_file": source_identity["canonical_source_filename"], "source_file_sha256": source_identity["sha256"], "model_path": str(model), "model_sha256": digest(model), "image_index": image_index, "image_name": image.get("name"), "basecolor_materials": materials_by_image[image_index], "original_encoded_image_sha256": hashlib.sha256(encoded).hexdigest(), "preview_sha256": digest(target), "size_bytes": target.stat().st_size, "original_dimensions": original_dimensions, "preview_dimensions": dimensions, "encoded_bytes_unchanged": not downscaled, "operation": "Pillow thumbnail to maximum 4096 pixels; LANCZOS; JPEG quality95 subsampling0. No crop, recoloring, compositing or 3D rendering. Original image remains embedded in unchanged raw GLB." if downscaled else "Exact embedded image byte copy; no decode/re-encode, pixel change, crop or 3D rendering."})
    return results


def main():
    inventory = json.loads((AUDIT / "inventory.json").read_text(encoding="utf-8"))
    summary = json.loads((AUDIT / "inventory-summary.json").read_text(encoding="utf-8"))
    consent = summary["ConsentException"]
    if consent["scope"] != "LocalWindowsPackage" or len(consent["approved_source_identities"]) != 8:
        raise ValueError("Missing bounded user consent record")
    if (PACKAGE.exists() or PREVIEWS.exists()) and not RESUME_VERIFIED:
        raise FileExistsError("Package and previews directories must both be new; no overwrite permitted")
    if RESUME_VERIFIED and ((PACKAGE / "manifest.json").exists() or (PACKAGE / "package-verification-receipt.json").exists() or any(PREVIEWS.iterdir())):
        raise ValueError("Only an unsealed raw/filtered partial package and empty previews may resume")
    before = {}
    for asset in inventory["assets"]:
        source = Path(asset["original_path"])
        details = source.stat()
        if digest(source) != asset["sha256"] or details.st_size != asset["size_bytes"]:
            raise ValueError(f"Source changed since inventory: {source}")
        before[str(source)] = (details.st_size, details.st_mtime_ns)
    if not PACKAGE.resolve().is_relative_to((PROJECT / "Assets/UserImports").resolve()) or not PREVIEWS.resolve().is_relative_to(AUDIT.resolve()):
        raise ValueError("Output roots escape the authorized directories")
    PACKAGE.mkdir(parents=True, exist_ok=RESUME_VERIFIED)
    PREVIEWS.mkdir(parents=True, exist_ok=RESUME_VERIFIED)
    (PACKAGE / "raw").mkdir(exist_ok=RESUME_VERIFIED)
    for asset in inventory["assets"]:
        source = Path(asset["original_path"])
        target = PACKAGE / "raw" / source.name
        if target.exists():
            if not RESUME_VERIFIED:
                raise FileExistsError(target)
        else:
            with source.open("rb") as stream, target.open("xb") as output:
                shutil.copyfileobj(stream, output, 4 * 1024 * 1024)
            shutil.copystat(source, target)
        if digest(target) != asset["sha256"]:
            raise ValueError("Raw source-copy hash mismatch")
    archives = []
    for filename, key, kind in [("international-space-station.zip", "iss", "iss"), ("kenney_interface-sounds.zip", "kenney-interface-sounds", "audio"), ("kenney_sci-fi-sounds.zip", "kenney-sci-fi-sounds", "audio")]:
        archives.append(filtered_extract(PACKAGE / "raw" / filename, PACKAGE / "workspace/filtered" / key, kind))
    expected_initial_files = {"raw/" + a["canonical_source_filename"] for a in inventory["assets"]} | {e["package_path"] for archive in archives for e in archive["selected_entries"]}
    actual_initial_files = {p.relative_to(PACKAGE).as_posix() for p in PACKAGE.rglob("*") if p.is_file()}
    if actual_initial_files != expected_initial_files:
        raise ValueError("Unrecognized files in the resumed partial source package")
    for key in ["kenney-interface-sounds", "kenney-sci-fi-sounds"]:
        source = PACKAGE / "workspace/filtered" / key / "License.txt"
        destination = PACKAGE / "LICENSES" / f"{key}-License.txt"
        destination.parent.mkdir(exist_ok=True)
        with source.open("rb") as stream, destination.open("xb") as output:
            shutil.copyfileobj(stream, output)
    write_json(PACKAGE / "UserConsent.json", consent)
    write_text(PACKAGE / "ATTRIBUTION.md", "# User-provided asset provenance\n\nKenney Interface Sounds (1.0), created/distributed by Kenney (www.kenney.nl), creation date 11-02-2020.\nKenney Sci-Fi Sounds (1.0), created/distributed by Kenney (www.kenney.nl), creation date 11-10-2020.\nBoth archives declare Creative Commons Zero (CC0); attribution is voluntary. Exact bundled license bytes are retained in LICENSES and workspace/filtered.\n\nThe seven standalone GLBs and international-space-station.zip have no locally supplied license declaration. Their rights remain UNKNOWN. The user expressly accepted incorporating these eight SHA-identified sources into their LOCAL WINDOWS PACKAGE while documenting the unknown license status. UserConsent.json preserves the exact conversation question and answer as relayed by the parent agent. No public redistribution license, CC0 status or authorship is inferred.\n\nTripo identifies its generator and AIGC ProduceID; the remaining GLBs identify Blender glTF exporters. These technical fields do not establish reuse rights.\n")
    write_text(PACKAGE / "README.md", "# Local user-source package, 2026-11-17\n\nThis newly created package contains all ten user-provided source files byte-for-byte in raw, a filtered extraction of ISS GLB/images and Kenney OGG/license files, bundled license evidence, and the user's bounded local-package exception for eight unknown-license sources.\n\nNo Unreal/Blender import, 3D conversion, runtime Content modification, executable archive content, external download or paid provider was invoked by this preparation. This is an independently checked LOCAL SOURCE PACKAGE and is not a game-dev CLI canonical package, seal or verification claim; that CLI was unavailable.\n\nmanifest.json closes the payload path/size/SHA-256 roster. package-verification-receipt.json records its hash and the exact permitted two metadata files. A manifest cannot include its own hash; these two metadata records are expressly outside the payload roster. Any additional or missing file invalidates the closed inventory.\n\nBase-color texture previews live outside this package in Saved/QualityUpgrade/user-assets-20261117/previews. They are texture sheets, not 3D model renders. Up to three actual material base-color images per model are copied. Only images exceeding 4096 pixels are explicitly downscaled with Pillow; all other encoded image bytes are unchanged. See audit/preview-manifest.json for exact source and preview hashes and operations.\n")
    (PACKAGE / "audit").mkdir()
    for name in ["inventory.json", "inventory-summary.json"]:
        with (AUDIT / name).open("rb") as stream, (PACKAGE / "audit" / name).open("xb") as output:
            shutil.copyfileobj(stream, output)
    previews = []
    for asset in inventory["assets"]:
        if asset["canonical_source_filename"].endswith(".glb"):
            previews.extend(make_previews(PACKAGE / "raw" / asset["canonical_source_filename"], asset))
        elif asset["canonical_source_filename"] == "international-space-station.zip":
            previews.extend(make_previews(PACKAGE / "workspace/filtered/iss/source/космонавты.glb", asset, [3, 5, 6]))
    preview_manifest = {"schema": "pax-embedded-basecolor-previews-v1", "note": "Texture-sheet inspection only; model identity requires separate native visual inspection. ISS previews select its ISS_03/ISS_01/ISS_02 base-color sheets; the complete original model and all its images remain in the package.", "previews": previews}
    write_json(PREVIEWS / "preview-manifest.json", preview_manifest)
    write_json(PACKAGE / "audit/preview-manifest.json", preview_manifest)
    write_json(PACKAGE / "audit/extraction-receipt.json", {"schema": "pax-filtered-archive-extraction-v1", "archives": archives})
    after_checks = []
    for asset in inventory["assets"]:
        source = Path(asset["original_path"])
        details = source.stat()
        actual_hash = digest(source)
        unchanged = before[str(source)] == (details.st_size, details.st_mtime_ns) and actual_hash == asset["sha256"]
        if not unchanged:
            raise ValueError(f"Original changed during preparation: {source}")
        after_checks.append({"original_path": str(source), "size_bytes": details.st_size, "mtime_ns_before_after": details.st_mtime_ns, "sha256_before_after": actual_hash, "unchanged": True})
    write_json(PACKAGE / "audit/original-before-after.json", {"all_originals_unchanged": True, "checks": after_checks})
    payload = [{"path": p.relative_to(PACKAGE).as_posix(), "size_bytes": p.stat().st_size, "sha256": digest(p)} for p in sorted(PACKAGE.rglob("*")) if p.is_file()]
    roster_digest = hashlib.sha256(json.dumps(payload, ensure_ascii=False, sort_keys=True, separators=(",", ":")).encode("utf-8")).hexdigest()
    manifest = {"schema": "pax-local-user-source-package-v1", "created_utc": datetime.now(timezone.utc).isoformat(), "package_root": str(PACKAGE), "canonical_game_dev_package": False, "integration_scope": "LocalWindowsPackage", "unknown_license_source_count": 8, "declared_CC0_source_count": 2, "payload_roster_sha256": roster_digest, "metadata_files_excluded_from_payload_roster": ["manifest.json", "package-verification-receipt.json"], "files": payload}
    write_json(PACKAGE / "manifest.json", manifest)
    expected = {f["path"] for f in payload} | {"manifest.json"}
    actual = {p.relative_to(PACKAGE).as_posix() for p in PACKAGE.rglob("*") if p.is_file()}
    if actual != expected or any(digest(PACKAGE / f["path"]) != f["sha256"] or (PACKAGE / f["path"]).stat().st_size != f["size_bytes"] for f in payload):
        raise ValueError("Closed package roster verification failed")
    receipt = {"schema": "pax-local-source-package-verification-receipt-v1", "verified_utc": datetime.now(timezone.utc).isoformat(), "verified": True, "package_root": str(PACKAGE), "manifest_sha256": digest(PACKAGE / "manifest.json"), "payload_roster_sha256": roster_digest, "payload_file_count": len(payload), "payload_total_bytes": sum(f["size_bytes"] for f in payload), "permitted_metadata_files": ["manifest.json", "package-verification-receipt.json"], "final_total_file_count": len(payload) + 2, "raw_source_count": 10, "all_raw_sha256_match_original_inventory": True, "all_original_stat_and_sha256_unchanged_before_after": True, "archive_path_symlink_and_containment_gates_passed": True, "preview_count": len(previews), "preview_directory": str(PREVIEWS), "not_a_game_dev_cli_seal": True, "no_engine_or_converter_invoked": True}
    write_json(PACKAGE / "package-verification-receipt.json", receipt)
    if {p.relative_to(PACKAGE).as_posix() for p in PACKAGE.rglob("*") if p.is_file()} != expected | {"package-verification-receipt.json"}:
        raise ValueError("Unexpected file after receipt creation")
    print(json.dumps(receipt, ensure_ascii=True))
    print(json.dumps({"preview_paths": [p["path"] for p in previews]}, ensure_ascii=True))


if __name__ == "__main__":
    main()
