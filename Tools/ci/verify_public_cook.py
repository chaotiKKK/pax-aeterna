"""List every PAK and IoStore container in the actual Windows ZIP and Android APK."""

import argparse
import csv
import hashlib
from pathlib import Path, PurePosixPath
import re
import shutil
import subprocess
from tempfile import TemporaryDirectory
from zipfile import BadZipFile, ZipFile, is_zipfile

from stage_public_project import (
    COMMAND_MESHY_PROFILE, COMMAND_MESHY_ROLES, COMMAND_MESHY_ROOT, COMMAND_MESHY_SOURCE, COMMAND_MESHY_TASK_ID,
    FACILITY_MESHY_ROLES, FACILITY_MESHY_ROOT, FACILITY_MESHY_SOURCE,
    CRUISERS_MESHY_FACTORY_ROLE, CRUISERS_MESHY_IMPORT_CONTRACT, CRUISERS_MESHY_NO_FACTORY_ROLES,
    CRUISERS_MESHY_PROFILES, CRUISERS_MESHY_ROLES, CRUISERS_MESHY_ROOT, CRUISERS_MESHY_SMART_FACTORY_PROFILE,
    CRUISERS_MESHY_SOURCE, CRUISERS_MESHY_TEXTURES, CRUISERS_MESHY_USE, PUBLIC_MESHY_PROFILES,
    MESHY_GROUPS, DEBRIS_GROUPS, DEBRIS_PROFILE, PACKAGE_SUFFIXES, SMART_FACTORY_MESHY_NATIVE_RECEIPT, SMART_FACTORY_MESHY_SOURCE,
    STUDIO_AUDIO_FILES, STUDIO_AUDIO_WITH_TITLE_FILES, TITLE_RAID_VFX_MESHY_PROFILES, title_raid_vfx_roster,
    digest, encode_json, read_json, require,
    TRAFFIC_MESHY_PROFILE, TRAFFIC_MESHY_ROLES, TRAFFIC_MESHY_ROOT, TRAFFIC_MESHY_SOURCE,
    cruisers_meshy_kind, cruisers_meshy_receipt_path, required_fallback_files, required_meshy_files, restricted_package_reference,
)


CONTAINER_SUFFIXES = {".pak", ".utoc", ".ucas"}
LOCAL_ONLY_MEMBERS = {
    "tripo_convert_09851514-0394-4a54-aba1-6bc176ecfe50.glb",
    "timeworx-world-4045.glb", "timeworx-saturn-4077.glb", "chillbroo-jupiter-4549.glb",
    "timeworx-moon-4072.glb", "timeworx-mars-4071.glb", "pixellabs-glb-3392.glb",
    "international-space-station.zip", "chaotikkk_logo", "chaotikkk_logo.png",
    "userconsent.json", "branding-provenance.json",
}
COMMAND_MESHY_RAW_MEMBERS = {f"{role}.glb" for role, _, _ in COMMAND_MESHY_ROLES}
FACILITY_MESHY_RAW_MEMBERS = {f"{role}.glb" for role, _, _ in FACILITY_MESHY_ROLES}
TRAFFIC_MESHY_RAW_MEMBERS = {f"{role}.glb" for role, _, _ in TRAFFIC_MESHY_ROLES}
TRAFFIC_MESHY_RAW_MEMBERS.update(
    f"sm_{stem.casefold()}{suffix}" for _, stem, _ in TRAFFIC_MESHY_ROLES
    for suffix in (".blend", ".blend1", "_lod0.fbx", "_lod1.fbx", "_lod2.fbx",
                   "-before-lod0-normal-repair.uasset")
)
CRUISERS_MESHY_RAW_MEMBERS = {f"{role}.glb" for role, _, _ in CRUISERS_MESHY_ROLES}
CRUISERS_MESHY_RAW_MEMBERS.update(
    f"sm_{stem.casefold()}{suffix}" for _, stem, _ in CRUISERS_MESHY_ROLES
    for suffix in (".blend", ".blend1", "_lod0.fbx", "_lod1.fbx", "_lod2.fbx")
)
CRUISERS_MESHY_RAW_MEMBERS.update(
    f"t_{stem}_{kind}.png".casefold() for _, stem, _ in CRUISERS_MESHY_ROLES for kind in CRUISERS_MESHY_TEXTURES
)


def file_digest(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def archive_path(name):
    parts = PurePosixPath(name).parts
    require(parts and not any(part in (".", "..", "/") or ":" in part or "\\" in part for part in parts),
            "Unsafe archive member path.")
    return PurePosixPath(*parts)


def copy_member(archive, member, path):
    path.parent.mkdir(parents=True, exist_ok=True)
    with archive.open(member) as incoming, path.open("xb") as staged:
        shutil.copyfileobj(incoming, staged, 1024 * 1024)


def command_meshy_source_file(name):
    name = name.casefold().replace("\\", "/")
    return COMMAND_MESHY_SOURCE.casefold() in name or PurePosixPath(name).name in COMMAND_MESHY_RAW_MEMBERS


def facility_meshy_source_file(name):
    name = name.casefold().replace("\\", "/")
    return FACILITY_MESHY_SOURCE.casefold() in name or PurePosixPath(name).name in FACILITY_MESHY_RAW_MEMBERS


def traffic_meshy_source_file(name):
    name = name.casefold().replace("\\", "/")
    return TRAFFIC_MESHY_SOURCE.casefold() in name or PurePosixPath(name).name in TRAFFIC_MESHY_RAW_MEMBERS


def cruisers_meshy_source_file(name):
    name = name.casefold().replace("\\", "/")
    return (CRUISERS_MESHY_SOURCE.casefold() in name or SMART_FACTORY_MESHY_SOURCE.casefold() in name
            or PurePosixPath(name).name in CRUISERS_MESHY_RAW_MEMBERS)


def unpack_containers(archive, directory, *, apk_outer=False):
    containers = []
    names = set()
    for member in archive.infolist():
        if member.is_dir():
            continue
        path = archive_path(member.filename)
        name = path.as_posix()
        is_container = path.suffix.casefold() in CONTAINER_SUFFIXES
        # Android looks up resource names case-sensitively. These entries stay in
        # the APK, while cooked containers are copied to a Windows filesystem.
        apk_resource = apk_outer and len(path.parts) > 1 and path.parts[0] == "res" and not is_container
        key = name if apk_resource else name.casefold()
        require(key not in names, f"Duplicate archive member: {name}")
        names.add(key)
        require(path.name.casefold() not in LOCAL_ONLY_MEMBERS
                and path.suffix.casefold() not in {".jks", ".keystore"}
                and not restricted_package_reference(name.encode("utf-8"))
                and not command_meshy_source_file(name) and COMMAND_MESHY_ROOT.casefold() not in name.casefold()
                and not facility_meshy_source_file(name) and FACILITY_MESHY_ROOT.casefold() not in name.casefold()
                and not traffic_meshy_source_file(name) and TRAFFIC_MESHY_ROOT.casefold() not in name.casefold()
                and not cruisers_meshy_source_file(name) and CRUISERS_MESHY_ROOT.casefold() not in name.casefold(),
                f"Local-only file is directly archived: {path}")
        if is_container:
            extracted = directory / path
            copy_member(archive, member, extracted)
            containers.append(extracted)
    return containers


def input_containers(artifact, platform, directory):
    with ZipFile(artifact) as archive:
        containers = unpack_containers(archive, directory / "outer", apk_outer=platform == "Android")
        if platform == "Android":
            require("lib/arm64-v8a/libUnreal.so" in archive.namelist(), "The APK does not contain the ARM64 Unreal runtime.")
            obb_name = "assets/main.obb.png"
            obbs = [member for member in archive.infolist() if ".obb" in PurePosixPath(member.filename).name.casefold()]
            if obbs:
                require(len(obbs) == 1 and obbs[0].filename == obb_name,
                        "Unrecognized embedded OBB layout. Verify the complete Android payload before release.")
                obb = directory / "embedded.obb"
                copy_member(archive, obbs[0], obb)
                require(is_zipfile(obb), "The APK's embedded Unreal payload is unreadable.")
                with ZipFile(obb) as payload:
                    containers.extend(unpack_containers(payload, directory / "embedded"))
    return sorted(containers)


def inspect_csv(path, container_suffix):
    raw = path.read_bytes()
    text = raw.decode("utf-16" if raw.startswith((b"\xff\xfe", b"\xfe\xff")) else "utf-8-sig")
    rows = csv.DictReader(text.splitlines(), skipinitialspace=True)
    fields = {field.strip() for field in rows.fieldnames or ()}
    required = {"Filename", "PackageName", "ChunkType"} if container_suffix == ".utoc" else {"Filename", "Offset", "Size"}
    require(required.issubset(fields), "UnrealPak output does not contain the expected container inventory.")
    names = set()
    count = 0
    for row in rows:
        row = {field.strip(): (value or "").strip() for field, value in row.items() if field}
        count += 1
        if container_suffix == ".utoc" and row["ChunkType"].casefold() in {"exportbundledata", "exportbundle"}:
            require(row.get("Filename") or row.get("PackageName"),
                    "IoStore export package names could not be read.")
        for name in (row.get("Filename"), row.get("PackageName")):
            if name:
                require("<filenamesnotloaded>" not in name.casefold(), "PAK package names could not be read.")
                require(not restricted_package_reference(name.encode("utf-8")),
                        f"Restricted package in a cooked container: {name}")
                require(not command_meshy_source_file(name),
                        f"Local Meshy command ship source is in a cooked container: {name}")
                require(not facility_meshy_source_file(name),
                        f"Local Meshy facility source is in a cooked container: {name}")
                require(not traffic_meshy_source_file(name),
                        f"Local Meshy traffic and ark source is in a cooked container: {name}")
                require(not cruisers_meshy_source_file(name),
                        f"Local Meshy cruisers and raid source is in a cooked container: {name}")
                names.add(name)
    require(count > 0, "UnrealPak returned an empty container inventory.")
    return names, count


def project_package(name):
    normalized = name.casefold().replace("\\", "/")
    for prefix in ("content/pax/", "/game/pax/"):
        if prefix in normalized:
            package = normalized.split(prefix, 1)[1]
            # IoStore memory-mapped bulk uses a compound file suffix.
            if package.endswith(".m.ubulk"):
                return package.removesuffix(".m.ubulk")
            suffix = PurePosixPath(package).suffix
            return package.removesuffix(suffix) if suffix in PACKAGE_SUFFIXES else package
    return None


def required_studio_audio(inputs):
    """Validate the authoring roster while retaining compatibility with older manifests."""
    files = {name for name in inputs["files"] if name.startswith("Content/Pax/Audio/Studio/")
             and PurePosixPath(name).suffix.casefold() in PACKAGE_SUFFIXES}
    required = inputs.get("requiredStudioAudioFiles", [])
    if inputs.get("meshyRuntimeProfile") in CRUISERS_MESHY_PROFILES:
        require(files == set(STUDIO_AUDIO_WITH_TITLE_FILES), "Meshy cruisers and raid needs all authored title audio.")
    if not files and not required:
        return set()
    require(isinstance(required, list) and len(required) == len(files) and set(required) == files
            and files in (set(STUDIO_AUDIO_FILES), set(STUDIO_AUDIO_WITH_TITLE_FILES)),
            "Public inputs contain an incomplete or unapproved studio audio roster.")
    return {project_package(name) for name in required}


def required_meshy_assets(inputs):
    profile = inputs.get("meshyRuntimeProfile")
    debris_profile = inputs.get("meshyDebrisProfile")
    files = required_meshy_files(inputs["files"], profile, debris_profile)
    require(set(inputs.get("requiredMeshyFiles", ())) == set(files),
            "Public inputs contain an incomplete or unapproved Meshy proof roster.")
    if profile in PUBLIC_MESHY_PROFILES:
        groups = [(COMMAND_MESHY_SOURCE, "command ship", COMMAND_MESHY_ROLES)]
        if profile != COMMAND_MESHY_PROFILE:
            groups.append((FACILITY_MESHY_SOURCE, "facility", FACILITY_MESHY_ROLES))
        if profile in (TRAFFIC_MESHY_PROFILE, *CRUISERS_MESHY_PROFILES):
            groups.append((TRAFFIC_MESHY_SOURCE, "traffic and ark", TRAFFIC_MESHY_ROLES))
        if profile in CRUISERS_MESHY_PROFILES:
            roles = CRUISERS_MESHY_NO_FACTORY_ROLES if profile in TITLE_RAID_VFX_MESHY_PROFILES else CRUISERS_MESHY_ROLES
            groups.append((CRUISERS_MESHY_SOURCE, "cruisers and raid", roles))
        if profile == CRUISERS_MESHY_SMART_FACTORY_PROFILE:
            factory = tuple(row for row in CRUISERS_MESHY_ROLES if row[0] == CRUISERS_MESHY_FACTORY_ROLE)
            groups.append((SMART_FACTORY_MESHY_SOURCE, "smart factory", factory))
        proof = inputs.get("meshyOriginalSourceProof", {})
        require(isinstance(proof, dict) and set(proof) == (
            {group[0] for group in MESHY_GROUPS}
            | ({group[0] for group in DEBRIS_GROUPS} if debris_profile else set())
            | {role for _, _, roles in groups for role, _, _ in roles}
        ), "Public Meshy supplemental source proof is incomplete.")
        for source, label, roles in groups:
            for role, _, catalog_id in roles:
                entry = proof[role]
                require(isinstance(entry, dict), f"Invalid sealed Meshy {label} source proof: {role}")
                if source == CRUISERS_MESHY_SOURCE:
                    path = cruisers_meshy_receipt_path(role, entry.get("preparationRevision"))
                elif source == SMART_FACTORY_MESHY_SOURCE:
                    path = SMART_FACTORY_MESHY_NATIVE_RECEIPT
                else:
                    path = f"{source}prepared-{role}/unreal-import-receipt.json"
                receipt = inputs["files"].get(path, {})
                require(entry.get("inputKind") == "original-text-to-3d"
                        and "catalogId" in entry and entry["catalogId"] == catalog_id
                        and entry.get("nativeImportSha256") == receipt.get("sha256")
                        and all(COMMAND_MESHY_TASK_ID.fullmatch(str(entry.get(field, ""))) for field in (
                            "geometryTaskId", "textureTaskId"))
                        and all(re.fullmatch(r"[a-f0-9]{64}", str(entry.get(field, ""))) for field in (
                            "geometryPromptSha256", "texturePromptSha256", "sourceGlbSha256",
                            "preparationSha256", "nativeImportSha256")),
                        f"Invalid sealed Meshy {label} source proof: {role}")
                if source == TRAFFIC_MESHY_SOURCE:
                    use = "title-docking" if catalog_id is None else "colony-hull"
                    repair = "r3" if role in {"terran-colony-ark", "organic-colony-ark"} else "original"
                    require(entry.get("assetUse") == use and entry.get("preparationRevision") == repair,
                            f"Invalid sealed Meshy {label} use or preparation: {role}")
                if source == CRUISERS_MESHY_SOURCE:
                    contract_sha = inputs["files"][CRUISERS_MESHY_IMPORT_CONTRACT].get("sha256")
                    require(entry.get("assetUse") == CRUISERS_MESHY_USE[cruisers_meshy_kind(role, catalog_id)]
                            and re.fullmatch(r"[a-f0-9]{64}", str(contract_sha or ""))
                            and entry.get("runtimeImportContractSha256") == contract_sha,
                            f"Invalid sealed Meshy {label} use or import contract: {role}")
                if source == SMART_FACTORY_MESHY_SOURCE:
                    visual = entry.get("visualProof")
                    visual_path = PurePosixPath(visual if isinstance(visual, str) else "")
                    visual_sha = entry.get("visualProofSha256")
                    require(entry.get("preparationRevision") == "r3" and entry.get("assetUse") == "planetary-factory"
                            and entry.get("nativeImportReceipt") == path
                            and isinstance(visual, str) and visual.startswith(source) and str(visual_path) == visual
                            and ".." not in visual_path.parts and "\\" not in visual and ":" not in visual
                            and visual_path.suffix == ".json" and visual != path
                            and re.fullmatch(r"[a-f0-9]{64}", str(visual_sha or ""))
                            and visual_sha == inputs["files"].get(visual, {}).get("sha256"),
                            "Invalid sealed Meshy smart factory visual or native source proof.")
    if debris_profile:
        proof = inputs.get("meshyOriginalSourceProof", {})
        require(isinstance(proof, dict), "Missing Meshy debris source proof.")
        for role, _, _, prepared in DEBRIS_GROUPS:
            entry = proof.get(role, {})
            path = prepared + "/unreal-import-receipt.json"
            require(entry.get("inputKind") == "original-text-to-3d"
                    and entry.get("assetUse") == "faction-combat-debris"
                    and entry.get("nativeImportReceipt") == path
                    and entry.get("nativeImportSha256") == inputs["files"].get(path, {}).get("sha256")
                    and all(COMMAND_MESHY_TASK_ID.fullmatch(str(entry.get(key, "")))
                            for key in ("geometryTaskId", "textureTaskId"))
                    and all(re.fullmatch(r"[a-f0-9]{64}", str(entry.get(key, ""))) for key in (
                        "geometryPromptSha256", "texturePromptSha256", "sourceGlbSha256",
                        "preparationSha256", "nativeImportSha256")),
                    f"Invalid sealed Meshy debris source proof: {role}")
    return {project_package(name) for name in files}


def verify_platform(artifact, platform, unreal_pak, evidence, inputs):
    result = {"artifact": artifact.name, "sha256": file_digest(artifact), "containers": []}
    found = set()
    with TemporaryDirectory(prefix=f"pax-public-{platform.lower()}-", dir=evidence) as scratch:
        scratch = Path(scratch)
        containers = input_containers(artifact, platform, scratch)
        require(any(path.suffix.casefold() == ".pak" for path in containers),
                f"{platform} archive has no Unreal PAK.")
        for path in containers:
            if path.suffix.casefold() == ".ucas":
                base = re.sub(r"_s\d+$", "", path.stem)
                require(path.with_name(f"{base}.utoc") in containers, f"IoStore table of contents missing: {path.name}")
        for index, path in enumerate(containers, start=1):
            suffix = path.suffix.casefold()
            record = {"archivePath": path.relative_to(scratch).as_posix(), "sha256": file_digest(path)}
            result["containers"].append(record)
            if suffix == ".ucas":
                continue
            name = f"{platform}-{index:02d}-{path.stem}"
            listing = evidence / f"{name}.csv"
            if suffix == ".utoc":
                require(path.with_suffix(".ucas").is_file(), f"IoStore container data missing: {path.name}")
                arguments = [f"-ListContainer={path}", f"-Csv={listing}"]
            else:
                arguments = [str(path), "-List", "-ExtractToMountPoint", f"-Csv={listing}"]
            process = subprocess.run([str(unreal_pak), *arguments, "-unattended"], capture_output=True, check=False)
            (evidence / f"{name}.log").write_bytes(process.stdout + process.stderr)
            require(process.returncode == 0 and listing.is_file(), f"UnrealPak listing failed: {path.name}.")
            names, count = inspect_csv(listing, suffix)
            found.update(package for name in names if (package := project_package(name)) is not None)
            record.update(listing=listing.name, listingSha256=file_digest(listing), inventoryRows=count)

    expected = {project_package(name) for name in inputs["files"]
                if name.startswith("Content/Pax/") and Path(name).suffix.casefold() in PACKAGE_SUFFIXES}
    meshy_profile = inputs.get("meshyRuntimeProfile")
    title_raid_vfx_profile = inputs.get("titleRaidVfxProfile")
    required_files = required_fallback_files(inputs["files"], meshy_profile, title_raid_vfx_profile, inputs.get("meshyDebrisProfile"))
    require(set(inputs["requiredFallbackFiles"]) == set(required_files),
            "Public inputs do not identify the full required visual roster.")
    required = {project_package(name) for name in required_files}
    title_raid = {project_package(name) for name in title_raid_vfx_roster(meshy_profile, title_raid_vfx_profile)}
    if title_raid:
        missing = title_raid - found
        require(not missing, f"{platform} is missing title raid VFX: {', '.join(sorted(missing))}.")
        result["verifiedTitleRaidVfxPackages"] = len(title_raid)
    require(required.issubset(found), f"{platform} container inventory lacks a required project fallback.")
    require(found.issubset(expected), f"{platform} has an unapproved project package: {min(found - expected, default='')}")
    expected_sounds = {package for package in expected if package.startswith("userassets/20261117/audio/")}
    require(len(expected_sounds) == 173 and expected_sounds.issubset(found),
            f"{platform} is missing approved Kenney audio.")
    studio = required_studio_audio(inputs)
    require(studio.issubset(found), f"{platform} is missing an authored studio SoundWave.")
    meshy = required_meshy_assets(inputs)
    require(meshy.issubset(found), f"{platform} is missing an admitted original Meshy package.")
    require(file_digest(artifact) == result["sha256"], f"{platform} artifact changed during verification.")
    result["verifiedProjectPackages"] = len(found)
    result["verifiedFallbackPackages"] = len(required)
    result["verifiedKenneyAudioPackages"] = len(expected_sounds)
    if studio:
        result["verifiedStudioAudioPackages"] = len(studio)
    if meshy:
        result["verifiedMeshyPackages"] = len(meshy)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--inputs", type=Path, required=True, help="PublicBuildInputs.json from the applied stage.")
    parser.add_argument("--windows", type=Path, required=True, help="Actual distributable Windows ZIP.")
    parser.add_argument("--android", type=Path, required=True, help="Actual distributable Android APK.")
    parser.add_argument("--unreal-pak", type=Path, required=True, help="UnrealPak.exe from the cook's Unreal installation.")
    parser.add_argument("--evidence", type=Path, required=True, help="Fresh directory for listings and report.")
    args = parser.parse_args()
    try:
        inputs = read_json(args.inputs)
        require(inputs.get("profile") == "pax-aeterna-public" and inputs.get("staged") is True,
                "Expected a manifest from an applied public stage.")
        require(len(inputs["excludedUnlicensedFiles"]) == 97, "Public manifest has an unexpected exclusions set.")
        require(args.windows.suffix.casefold() == ".zip" and args.android.suffix.casefold() == ".apk",
                "Use the actual release ZIP and APK as input.")
        evidence = args.evidence.resolve()
        evidence.mkdir(parents=False, exist_ok=False)
        unreal_pak = args.unreal_pak.resolve(strict=True)
        report = {
            "schema": 1,
            "publicInputsSha256": digest(args.inputs.read_bytes()),
            "windows": verify_platform(args.windows, "Windows", unreal_pak, evidence, inputs),
            "android": verify_platform(args.android, "Android", unreal_pak, evidence, inputs),
            "runtimeRenderVerified": False,
        }
        (evidence / "PublicCookVerification.json").write_bytes(encode_json(report))
    except (OSError, ValueError, BadZipFile) as error:
        parser.exit(1, f"Public cook verification failed: {error}\n")
    print(encode_json(report).decode("utf-8"), end="")


if __name__ == "__main__":
    main()
