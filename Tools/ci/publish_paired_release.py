"""Publish one validated Windows and Android pair as a GitHub release."""

import argparse
import base64
import hashlib
import json
from pathlib import Path, PurePosixPath
import re
import subprocess
from urllib.parse import quote
import zipfile

from test_crossplay import (
    CURRENT_CAMPAIGN_FORMAT, CURRENT_CAMPAIGN_FORMATS, FOG_CAMPAIGN_FORMAT,
    ESCORT_FORMAT, FREE_TRAVEL_FORMAT, PROFILE, RANGE_TACTICS_FORMAT,
    validate_escort_receipts, validate_free_travel_receipts, validate_movement_profile,
    validate_range_tactics_receipts, validate_receipts,
)
from stage_public_project import (
    COMMAND_MESHY_ATTRIBUTION, COMMAND_MESHY_PROFILE, FACILITY_MESHY_ATTRIBUTION, FACILITY_MESHY_PROFILE,
    CRUISERS_MESHY_ATTRIBUTION, CRUISERS_MESHY_PROFILES, CRUISERS_MESHY_SMART_FACTORY_PROFILE,
    PACKAGE_SUFFIXES, PUBLIC_MESHY_PROFILES, SMART_FACTORY_MESHY_ATTRIBUTION,
    TRAFFIC_MESHY_ATTRIBUTION, TRAFFIC_MESHY_PROFILE, require, required_fallback_files, title_raid_vfx_roster,
)
from verify_public_cook import CONTAINER_SUFFIXES, inspect_csv, project_package, required_meshy_assets, required_studio_audio
from test_survival_crossplay import validate_receipts as validate_survival_receipts


WINDOWS_BINARY = "PaxAeterna/Binaries/Win64/PaxAeterna-Win64-Shipping.exe"
RELEASE_FIELDS = "databaseId,isDraft,tagName,targetCommitish,body,url"
META_PROFILE = "project-original-fallbacks"
NASA_TITLE_PROFILE = "project-original-nasa-title"
SURVIVAL_PROFILE = "project-original-survival-nasa-title"
COMMAND_MESHY_CREDITS = "CREDITS-MESHY-COMMAND-SHIPS.txt"
FACILITY_MESHY_CREDITS = "CREDITS-MESHY-FACILITIES.txt"
TRAFFIC_MESHY_CREDITS = "CREDITS-MESHY-TRAFFIC-AND-ARKS.txt"
CRUISERS_MESHY_CREDITS = "CREDITS-MESHY-CRUISERS-AND-RAID.txt"
SMART_FACTORY_MESHY_CREDITS = "CREDITS-MESHY-SMART-FACTORY.txt"
SHA256_PATTERN = re.compile(r"[a-f0-9]{64}")
GIT_COMMIT_PATTERN = re.compile(r"[a-f0-9]{40}")


def file_hash(path):
    with path.open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def read_json(path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def gh(*args):
    return subprocess.run(["gh", *args], check=True, capture_output=True,
                          text=True, encoding="utf-8").stdout


def seal(path):
    return {"size": path.stat().st_size, "sha256": file_hash(path)}


def normalize_notes(text):
    return text.replace("\r\n", "\n").strip()


def check_platform_proof(artifact, sealed_file, proof, directory, expected, required, audio, studio,
                         meshy=frozenset(), title_raid=frozenset()):
    require(proof["artifact"] == artifact.name and proof["sha256"] == sealed_file["sha256"],
            f"Cook proof does not match {artifact.name}.")
    container_paths = set()
    listings = set()
    found = set()
    for container in proof["containers"]:
        path = PurePosixPath(container["archivePath"])
        suffix = path.suffix.lower()
        require(len(path.parts) > 1 and path.parts[0] in {"outer", "embedded"}
                and ".." not in path.parts and "\\" not in str(path)
                and suffix in CONTAINER_SUFFIXES and path not in container_paths
                and SHA256_PATTERN.fullmatch(container["sha256"]),
                f"Invalid or repeated Unreal container in the proof for {artifact.name}.")
        container_paths.add(path)
        if suffix == ".ucas":
            continue
        name = container["listing"]
        require(name and PurePosixPath(name).name == name and "\\" not in name and ":" not in name
                and name.endswith(".csv") and name not in listings,
                f"Invalid or repeated container inventory in the proof for {artifact.name}.")
        listings.add(name)
        listing = directory / name
        require(file_hash(listing) == container["listingSha256"],
                f"Container inventory changed: {name}.")
        names, count = inspect_csv(listing, suffix)
        require(count == container["inventoryRows"], f"Container inventory count changed: {name}.")
        found.update(package for name in names if (package := project_package(name)) is not None)
    require(any(path.suffix.lower() == ".pak" for path in container_paths),
            f"Cook proof includes no PAK for {artifact.name}.")
    if title_raid:
        require(title_raid.issubset(found) and proof.get("verifiedTitleRaidVfxPackages") == len(title_raid),
                f"Cook proof lacks the title raid VFX for {artifact.name}.")
    require(required.issubset(found) and audio.issubset(found) and studio.issubset(found) and meshy.issubset(found)
            and found.issubset(expected),
            f"Cook inventories do not match the approved packages for {artifact.name}.")
    require(proof["verifiedProjectPackages"] == len(found)
            and proof["verifiedFallbackPackages"] == len(required)
            and proof["verifiedKenneyAudioPackages"] == len(audio)
            and proof.get("verifiedStudioAudioPackages", 0) == len(studio)
            and proof.get("verifiedMeshyPackages", 0) == len(meshy),
            f"Cook proof counts disagree with the original inventories for {artifact.name}.")


def check_cook_proof(inputs_path, audit_path, windows, android, sealed):
    inputs_hash = file_hash(inputs_path)
    inputs = read_json(inputs_path)
    audit = read_json(audit_path)
    meshy_profile = inputs.get("meshyRuntimeProfile")
    title_raid_vfx_profile = inputs.get("titleRaidVfxProfile")
    required_visual_files = required_fallback_files(inputs["files"], meshy_profile, title_raid_vfx_profile, inputs.get("meshyDebrisProfile"))
    require(inputs["schema"] == audit["schema"] == 1
            and inputs["profile"] == "pax-aeterna-public" and inputs["staged"] is True
            and len(inputs["excludedUnlicensedFiles"]) == 97
            and set(inputs["requiredFallbackFiles"]) == set(required_visual_files)
            and audit["publicInputsSha256"] == inputs_hash,
            "Cook proof must use the actual applied public input manifest.")
    packages = {project_package(name) for name in inputs["files"]
                if name.startswith("Content/Pax/") and PurePosixPath(name).suffix.lower() in PACKAGE_SUFFIXES}
    required = {project_package(name) for name in required_visual_files}
    audio = {name for name in packages if name.startswith("userassets/20261117/audio/")}
    studio = required_studio_audio(inputs)
    meshy = required_meshy_assets(inputs)
    title_raid = set()
    if title_raid_vfx_profile is not None or meshy_profile == CRUISERS_MESHY_SMART_FACTORY_PROFILE:
        title_raid = {project_package(name) for name in title_raid_vfx_roster(meshy_profile, title_raid_vfx_profile)}
    require(len(audio) == 173 and required.issubset(packages), "Public inputs are missing approved packages.")
    for platform, artifact in (("windows", windows), ("android", android)):
        check_platform_proof(artifact, sealed[artifact.name], audit[platform], audit_path.parent,
                             packages, required, audio, studio, meshy, title_raid)
    with zipfile.ZipFile(android) as apk:
        require({"AndroidManifest.xml", "lib/arm64-v8a/libUnreal.so"}.issubset(apk.namelist()),
                "The Android artifact is missing its manifest or ARM64 runtime.")
    return inputs_hash


def tag_commit(repo, tag):
    reference = json.loads(gh("api", f"repos/{repo}/git/ref/tags/{tag}"))["object"]
    for _ in range(8):
        require(GIT_COMMIT_PATTERN.fullmatch(reference["sha"]), "GitHub returned an invalid Git object ID.")
        if reference["type"] == "commit":
            return reference["sha"]
        require(reference["type"] == "tag", "The release tag does not resolve to a commit.")
        reference = json.loads(gh("api", f"repos/{repo}/git/tags/{reference['sha']}"))["object"]
    raise ValueError("The release tag has too many nested tag objects.")


def check_remote_source(repo, tag, commit, metadata_path, metadata):
    require(tag_commit(repo, tag) == commit, "The registered release tag does not point to the approved commit.")
    endpoint = f"repos/{repo}/contents/{quote(metadata_path, safe='/')}?ref={commit}"
    remote = json.loads(gh("api", endpoint))
    require(remote["type"] == "file" and remote["encoding"] == "base64"
            and base64.b64decode("".join(remote["content"].split()), validate=True) == metadata,
            "The release metadata on GitHub differs from the checked document.")


def release_info(repo, tag, allow_missing=False):
    try:
        return json.loads(gh("release", "view", tag, "--repo", repo, "--json", RELEASE_FIELDS))
    except subprocess.CalledProcessError as error:
        if allow_missing and "release not found" in (error.stderr or "").lower():
            return None
        raise


def matching_draft(info, tag, commit, notes):
    require(info["isDraft"] is True, "A release with this version is already published.")
    require(info["tagName"] == tag and normalize_notes(info["body"]) == notes,
            "The existing draft belongs to different release notes or tag.")
    target = info["targetCommitish"]
    require(not GIT_COMMIT_PATTERN.fullmatch(target) or target == commit,
            "The existing draft identifies a different release commit.")


def draft_assets(repo, release_id, sealed):
    assets = json.loads(gh("api", f"repos/{repo}/releases/{release_id}/assets?per_page=100"))
    existing = set()
    for asset in assets:
        name = asset["name"]
        require(name not in existing and name in sealed, "The draft contains an unexpected release asset.")
        approved = sealed[name]
        require(asset.get("state") == "uploaded" and asset.get("size") == approved["size"]
                and asset.get("digest") == "sha256:" + approved["sha256"],
                f"GitHub stores different or incomplete bytes for {name}.")
        existing.add(name)
    return existing


def publish(repo, tag, commit, metadata_path, metadata, notes, notes_path, paths, sealed):
    repo_info = json.loads(gh("repo", "view", repo, "--json", "nameWithOwner,viewerPermission,visibility"))
    require(repo_info["nameWithOwner"].casefold() == repo.casefold()
            and repo_info["visibility"] == "PUBLIC"
            and repo_info["viewerPermission"] in {"WRITE", "MAINTAIN", "ADMIN"},
            "The selected public repository must be writable by the authenticated user.")
    check_remote_source(repo, tag, commit, metadata_path, metadata)
    draft = release_info(repo, tag, allow_missing=True)
    if draft is None:
        gh("release", "create", tag, "--repo", repo, "--target", commit, "--verify-tag", "--draft",
           "--title", f"Pax Aeterna {tag[1:]}", "--notes-file", str(notes_path))
        draft = release_info(repo, tag)
    matching_draft(draft, tag, commit, notes)
    existing = draft_assets(repo, draft["databaseId"], sealed)
    for path in paths:
        if path.name not in existing:
            require(seal(path) == sealed[path.name], f"The approved file changed before upload: {path.name}.")
            gh("release", "upload", tag, str(path), "--repo", repo)
    current = release_info(repo, tag)
    matching_draft(current, tag, commit, notes)
    require(current["databaseId"] == draft["databaseId"], "The release draft changed while files were uploading.")
    require(draft_assets(repo, draft["databaseId"], sealed) == set(sealed), "The GitHub draft is missing a release file.")
    check_remote_source(repo, tag, commit, metadata_path, metadata)
    gh("release", "edit", tag, "--repo", repo, "--draft=false", "--verify-tag")
    published = release_info(repo, tag)
    require(published["isDraft"] is False and published["databaseId"] == draft["databaseId"]
            and published["tagName"] == tag, "GitHub did not return the expected public release.")
    return published["url"]


def check_crossplay_proof(version, proof_path, windows, android_sha256):
    release = tuple(map(int, version.split(".")))
    if release >= (0, 7, 4):
        format_version = FOG_CAMPAIGN_FORMAT
    elif release >= (0, 6, 8):
        format_version = ESCORT_FORMAT
    elif release >= (0, 6, 5):
        format_version = RANGE_TACTICS_FORMAT
    elif release >= (0, 6, 4):
        format_version = FREE_TRAVEL_FORMAT
    else:
        format_version = 6
    check_campaign_proof(version, proof_path, windows, android_sha256, format_version)


def check_current_campaign_proof(version, proof_path, windows, android_sha256):
    if tuple(map(int, version.split("."))) < (0, 6, 9):
        return
    format_version = FOG_CAMPAIGN_FORMAT if tuple(map(int, version.split("."))) >= (0, 7, 4) else CURRENT_CAMPAIGN_FORMAT
    require(proof_path is not None, f"Release {version} requires packaged crossplay evidence for campaign format {format_version}.")
    check_campaign_proof(version, proof_path, windows, android_sha256, format_version)


def check_campaign_proof(version, proof_path, windows, android_sha256, format_version):
    live = read_json(proof_path)
    require(live["pass"] is True and live["profile"] == PROFILE
            and live["domainFormatVersion"] == format_version and live["researchPacingVersion"] == 1
            and live["windowsRole"] == "Host" and live["androidRole"] == "Client"
            and live["androidApkSha256"] == android_sha256,
            f"The actual release APK must pass Windows–Android crossplay with campaign format {format_version}.")
    if format_version in CURRENT_CAMPAIGN_FORMATS:
        require(live.get("installedAndroidApkSha256") == android_sha256,
                "The installed APK must have the same SHA-256 as the sealed Android release artifact.")
        validate_movement_profile(live, format_version, "crossplay.json")
    if format_version in (FREE_TRAVEL_FORMAT, RANGE_TACTICS_FORMAT, ESCORT_FORMAT, *CURRENT_CAMPAIGN_FORMATS):
        require(live["releaseVersion"] == version and live["salvageVersion"] == 1
                and live["freeTravelVersion"] == 1 and live["fleetRoutingVersion"] == 0,
                "The free travel crossplay proof must be for the installed APK's exact release version.")
        require(live["salvage"] == validate_receipts(proof_path.parent, format_version),
                "The salvage summary differs from the saved claim, retry and restore receipts.")
        require(live["freeTravel"] == validate_free_travel_receipts(proof_path.parent, format_version),
                "The free travel summary differs from the saved departure, reload and arrival receipts.")
    if format_version in (RANGE_TACTICS_FORMAT, ESCORT_FORMAT, *CURRENT_CAMPAIGN_FORMATS):
        require(live.get("rangeTacticsVersion") == 1 and live.get("rangeTactics") == validate_range_tactics_receipts(proof_path.parent, format_version),
                "The range tactics summary must match the saved KeepRange RPC rejection on the paused authority.")
    if format_version in (ESCORT_FORMAT, *CURRENT_CAMPAIGN_FORMATS):
        require(live.get("escortVersion") == 1 and live.get("escort") == validate_escort_receipts(proof_path.parent, format_version),
                "The escort summary must match live individual orders and synchronized authority snapshots.")
    with zipfile.ZipFile(windows) as archive, archive.open(WINDOWS_BINARY) as stream:
        require(hashlib.file_digest(stream, "sha256").hexdigest() == live["windowsExecutableSha256"],
                "The Windows ZIP must contain the Shipping executable used in crossplay.")


def check_survival_proof(version, proof_path, windows, android_sha256):
    if tuple(map(int, version.split('.'))) < (0, 6, 9):
        return
    require(proof_path is not None, 'Release 0.6.9 and later require packaged Sector Survival crossplay evidence.')
    live = read_json(proof_path)
    require(live.get('pass') is True and live.get('schema') == 1
            and live.get('profile') == 'pax-sector-survival-crossplay'
            and live.get('pair') == 'Windows-Android' and live.get('releaseVersion') == version
            and live.get('package') == 'com.chaotikkk.paxaeterna'
            and live.get('androidApkSha256') == android_sha256,
            'Sector Survival must pass with the actual release APK and Windows host.')
    require(live.get('androidProtectedFilesUnchanged') is True
            and live.get('androidAppIdBefore') == live.get('androidAppIdAfter')
            and live.get('androidAppIdBefore') is not None
            and live.get('androidUidBefore') == live.get('androidUidAfter')
            and live.get('androidUidBefore') is not None,
            'The Survival test must preserve Android app identity, ADB identity and saved data.')
    require(live.get('roles') == validate_survival_receipts(proof_path.parent, version),
            'The Survival summary differs from the original network and purchase receipts.')
    with zipfile.ZipFile(windows) as archive, archive.open(WINDOWS_BINARY) as stream:
        require(hashlib.file_digest(stream, 'sha256').hexdigest() == live.get('windowsExecutableSha256'),
                'The Windows ZIP differs from the Survival-tested Shipping executable.')


def asset_profile(version):
    release = tuple(map(int, version.split('.')))
    return SURVIVAL_PROFILE if release >= (0, 6, 9) else NASA_TITLE_PROFILE if release >= (0, 6, 8) else META_PROFILE


def supplemental_meshy_notices(profile):
    notices = []
    if profile in PUBLIC_MESHY_PROFILES:
        notices.append((COMMAND_MESHY_ATTRIBUTION, "commandShipAttributionSha256", COMMAND_MESHY_CREDITS, "command ship"))
    if profile in (FACILITY_MESHY_PROFILE, TRAFFIC_MESHY_PROFILE, *CRUISERS_MESHY_PROFILES):
        notices.append((FACILITY_MESHY_ATTRIBUTION, "facilityAttributionSha256", FACILITY_MESHY_CREDITS, "facility"))
    if profile in (TRAFFIC_MESHY_PROFILE, *CRUISERS_MESHY_PROFILES):
        notices.append((TRAFFIC_MESHY_ATTRIBUTION, "trafficAndArksAttributionSha256", TRAFFIC_MESHY_CREDITS, "traffic and ark"))
    if profile in CRUISERS_MESHY_PROFILES:
        notices.append((CRUISERS_MESHY_ATTRIBUTION, "cruisersAndRaidAttributionSha256", CRUISERS_MESHY_CREDITS, "cruisers and raid"))
    if profile == CRUISERS_MESHY_SMART_FACTORY_PROFILE:
        notices.append((SMART_FACTORY_MESHY_ATTRIBUTION, "smartFactoryAttributionSha256", SMART_FACTORY_MESHY_CREDITS, "smart factory"))
    return notices


def check_command_meshy_release(version, inputs, metadata, windows):
    profile = inputs.get("meshyRuntimeProfile")
    require(metadata.get("meshyRuntimeProfile") == profile, "Release metadata must match the sealed Meshy profile.")
    if profile is None:
        return
    release = tuple(map(int, version.split(".")))
    notices = supplemental_meshy_notices(profile)
    require(notices and release > (0, 6, 9),
            "Meshy supplemental assets are only available for a release later than 0.6.9.")
    if profile == TRAFFIC_MESHY_PROFILE:
        require(release > (0, 7, 1), "Meshy traffic and ark assets require a release later than 0.7.1.")
    if profile in CRUISERS_MESHY_PROFILES:
        require(release > (0, 7, 2), "Meshy cruisers and raid assets require a release later than 0.7.2.")
    if profile == CRUISERS_MESHY_SMART_FACTORY_PROFILE:
        require(release > (0, 7, 3), "The Meshy smart factory requires a release later than 0.7.3.")
    with zipfile.ZipFile(windows) as archive:
        for source, metadata_key, member, label in notices:
            expected = inputs["files"].get(source, {}).get("sha256", "")
            require(SHA256_PATTERN.fullmatch(expected) and metadata.get(metadata_key) == expected,
                    f"Release metadata must identify the sealed Meshy {label} attribution.")
            names = [name for name in archive.namelist() if name.casefold() == member.casefold()]
            require(names == [member], f"The Windows ZIP requires the exact Meshy {label} attribution.")
            credit = archive.read(member)
            require(hashlib.sha256(credit).hexdigest() == expected,
                    f"The Windows ZIP Meshy {label} attribution differs from the seal.")
            notice = normalize_notes(credit.decode("utf-8-sig"))
            require(notice and notice in normalize_notes(metadata["assetNotice"]),
                    f"Release metadata and notes must include the sealed Meshy {label} attribution.")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--version", required=True)
    parser.add_argument("--windows", type=Path, required=True)
    parser.add_argument("--android", type=Path, required=True)
    parser.add_argument("--public-inputs", type=Path, required=True)
    parser.add_argument("--cook-proof", type=Path, required=True)
    parser.add_argument("--crossplay-proof", type=Path, required=True)
    parser.add_argument("--current-campaign-proof", type=Path,
                        help="Format-14 crossplay.json with original receipts, required for release 0.6.9 and later.")
    parser.add_argument("--survival-proof", type=Path)
    parser.add_argument("--notes", type=Path, required=True)
    parser.add_argument("--repo", required=True)
    parser.add_argument("--target-commit", required=True)
    parser.add_argument("--release-metadata", type=Path, required=True)
    parser.add_argument("--metadata-path", help="Path committed to GitHub. Defaults to release/v<version>.json.")
    parser.add_argument("--publish", action="store_true")
    options = parser.parse_args()
    version = options.version
    repo = options.repo
    tag = "v" + version
    commit = options.target_commit
    metadata_path = options.metadata_path or f"release/{tag}.json"
    try:
        require(re.fullmatch(r"\d+\.\d+\.\d+", version) and re.fullmatch(r"[\w.-]+/[\w.-]+", repo)
                and GIT_COMMIT_PATTERN.fullmatch(commit), "Use a semantic version, explicit repository and full commit ID.")
        path_parts = PurePosixPath(metadata_path).parts
        require(path_parts and ":" not in metadata_path and "\\" not in metadata_path
                and not PurePosixPath(metadata_path).is_absolute() and ".." not in path_parts,
                "Use a relative release metadata path in the repository.")
        windows = options.windows.resolve(strict=True)
        android = options.android.resolve(strict=True)
        expected_names = (f"PaxAeterna-{version}-Windows.zip", f"PaxAeterna-{version}-Android.apk")
        require(tuple(path.name for path in (windows, android)) == expected_names,
                "Use the versioned Windows ZIP and Android APK names.")
        sealed = {path.name: seal(path) for path in (windows, android)}
        require(all(0 < record["size"] < 2**31 for record in sealed.values()),
                "Each GitHub release asset must have content and be smaller than 2 GiB.")

        inputs_hash = check_cook_proof(options.public_inputs, options.cook_proof, windows, android, sealed)
        check_crossplay_proof(version, options.crossplay_proof, windows, sealed[android.name]["sha256"])
        check_current_campaign_proof(version, options.current_campaign_proof, windows, sealed[android.name]["sha256"])
        check_survival_proof(version, options.survival_proof, windows, sealed[android.name]["sha256"])
        metadata_raw = options.release_metadata.read_bytes()
        metadata = json.loads(metadata_raw.decode("utf-8-sig"))
        notes_path = options.notes.resolve(strict=True)
        notes = normalize_notes(notes_path.read_text(encoding="utf-8-sig"))
        require(metadata["version"] == version and metadata["publicInputsSha256"] == inputs_hash
                and metadata["publicAssetProfile"] == asset_profile(version),
                "Release metadata must identify the verified public-input digest and fallback asset profile.")
        inputs = read_json(options.public_inputs)
        require(file_hash(options.public_inputs) == inputs_hash, "Public inputs changed during release verification.")
        check_command_meshy_release(version, inputs, metadata, windows)
        notice = normalize_notes(metadata["assetNotice"])
        require(notice and notice in notes, "Release notes must include the public asset notice from the metadata.")
        contents = "".join(f"{entry['sha256']}  {name}\n" for name, entry in sealed.items()).encode("ascii")
        if not options.publish:
            print(contents.decode("ascii"), end="")
            return

        sumfile = windows.parent / f"PaxAeterna-{version}-SHA256SUMS.txt"
        try:
            with sumfile.open("xb") as stream:
                stream.write(contents)
        except FileExistsError:
            require(sumfile.read_bytes() == contents, "Existing release checksums differ.")
        sealed[sumfile.name] = {"size": len(contents), "sha256": hashlib.sha256(contents).hexdigest()}
        print(publish(repo, tag, commit, metadata_path, metadata_raw, notes, notes_path,
                      (windows, android, sumfile), sealed))
    except subprocess.CalledProcessError as error:
        parser.exit(1, f"GitHub CLI request failed with exit code {error.returncode}.\n")
    except (OSError, ValueError, KeyError, TypeError, AttributeError, zipfile.BadZipFile) as error:
        parser.exit(1, f"Release verification failed: {error}\n")


if __name__ == "__main__":
    main()
