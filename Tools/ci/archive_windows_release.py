"""Create a verified public Windows ZIP from an exact Shipping build receipt."""

import argparse
import hashlib
import json
import os
from pathlib import Path, PurePosixPath
import re
import stat
from tempfile import TemporaryDirectory
from zipfile import BadZipFile, ZIP_DEFLATED, ZipFile

from publish_paired_release import WINDOWS_BINARY, supplemental_meshy_notices
from stage_public_project import (
    CRUISERS_MESHY_ROOT, MESHY_ATTRIBUTION, TRAFFIC_MESHY_ROOT, check_path, digest, encode_json, read_json, require,
    restricted_package_reference,
)
from verify_public_cook import (
    LOCAL_ONLY_MEMBERS, command_meshy_source_file, cruisers_meshy_source_file, facility_meshy_source_file, file_digest, required_meshy_assets,
    traffic_meshy_source_file,
)


DEFAULT_ENGINE = Path("C:/Program Files/Epic Games/UE_5.8")
GAMEINPUT_MINIMUM = "3.1.26100.6879"
INVALID_COMPONENT = re.compile(r'[<>:"\\|?*\x00-\x1f]')
DEVICE_NAME = re.compile(r"(?:CON|PRN|AUX|NUL|(?:COM|LPT)[1-9¹²³])", re.IGNORECASE)


def validate_paths(names):
    members = set()
    spellings = {}
    for name in names:
        parts = tuple(name.split("/"))
        for index, part in enumerate(parts, start=1):
            require(part and not part.endswith((" ", ".")) and not INVALID_COMPONENT.search(part)
                    and not DEVICE_NAME.fullmatch(part.split(".", 1)[0].rstrip(" ")),
                    f"Unsafe Windows archive member: {name}")
            prefix = parts[:index]
            folded = tuple(component.casefold() for component in prefix)
            require(spellings.setdefault(folded, prefix) == prefix, f"Case-conflicting Windows archive member: {name}")
        require(folded not in members, f"Duplicate Windows archive member: {name}")
        members.add(folded)
    for name in members:
        require(not any(name[:index] in members for index in range(1, len(name))),
                "A Windows archive member conflicts with a sibling directory.")


def sealed_file(root, records, name):
    require(name in records, f"Missing sealed release input: {name}")
    path = root / name
    check_path(root, path)
    data = path.read_bytes()
    require(len(data) == records[name]["bytes"] and digest(data) == records[name]["sha256"],
            f"Sealed release input changed: {name}")
    return data


def release_notices(root, inputs, meshy):
    roster = [("Assets/Title/NASA20261125/CREDITS.txt", "CREDITS-NASA.txt"),
              ("Assets/Survival/LICENSE.txt", "SECTOR-SURVIVAL-ASSET-PROVENANCE.txt")]
    if meshy:
        roster.append((MESHY_ATTRIBUTION, "CREDITS-MESHY.txt"))
    roster.extend((source, member) for source, _, member, _ in
                  supplemental_meshy_notices(inputs.get("meshyRuntimeProfile")))
    return {member: sealed_file(root, inputs["files"], original) for original, member in roster}


def gameinput_prerequisites(project, engine_root, files):
    if not any(plugin.get("Name") == "GameInputWindows" and plugin.get("Enabled") is True
               for plugin in project["Plugins"]):
        return {}, {}
    engine = engine_root.resolve(strict=True)
    installer = engine / "Engine/Extras/Redist/en-us/GameInputRedist.msi"
    check_path(engine, installer)
    official_hash = file_digest(installer)
    existing = [name for name in files if PurePosixPath(name).name.casefold() == installer.name.casefold()]
    require(len(existing) <= 1 and (not existing or file_digest(files[existing[0]]) == official_hash),
            "The staged Windows package has unexpected GameInput redistributable bytes.")
    member = existing[0] if existing else "Prerequisites/GameInputRedist.msi"
    if not existing:
        files[member] = installer
    notes = (
        "Microsoft GameInput Redistributable\n"
        "Bei fehlender GameInput-Laufzeit das offizielle MSI öffnen und anschließend PaxAeterna.exe starten.\n"
        "Start-PaxAeterna.cmd prüft die Laufzeit und installiert nichts automatisch.\n\n"
        f"Installer: {member}\nSHA-256: {official_hash}\n"
    )
    installer_cmd = member.replace("/", "\\").replace("%", "%%")
    launcher = (
        "@echo off\r\n"
        'powershell -NoProfile -Command "$p=Join-Path $env:SystemRoot \'System32/GameInputRedist.dll\'; '
        'try {$v=(Get-Item -LiteralPath $p -ErrorAction Stop).VersionInfo; '
        "$n=[version]::new($v.FileMajorPart,$v.FileMinorPart,$v.FileBuildPart,$v.FilePrivatePart); "
        f'if ($n -lt [version]\'{GAMEINPUT_MINIMUM}\') {{exit 2}}}} catch {{exit 2}}"\r\n'
        "if errorlevel 1 (\r\n"
        "  echo Microsoft GameInput fehlt oder muss aktualisiert werden.\r\n"
        f'  echo Bitte die offizielle Installationsdatei starten: "{installer_cmd}"\r\n'
        "  pause\r\n"
        "  exit /b 2\r\n"
        ")\r\n"
        'start "" "%~dp0PaxAeterna.exe" %*\r\n'
    )
    return {"Prerequisites/GameInput.txt": notes.encode("utf-8"), "Start-PaxAeterna.cmd": launcher.encode("utf-8")}, {
        "gameInputInstaller": member, "gameInputInstallerSha256": official_hash,
        "gameInputMinimumVersion": GAMEINPUT_MINIMUM,
    }


def windows_layout(build):
    root = Path(build["layout"])
    require(root.is_absolute(), "The Windows build receipt requires an absolute Shipping layout.")
    require(root.is_dir() and not root.is_symlink() and not getattr(root, "is_junction", lambda: False)(),
            "Invalid Windows Shipping layout.")
    root = root.resolve(strict=True)
    files = {}
    for current, directories, names in os.walk(root):
        directory = Path(current)
        for leaf in sorted([*directories, *names]):
            path = directory / leaf
            check_path(root, path)
            if path.is_dir():
                continue
            require(path.is_file(), f"Non-regular staged Windows file: {path}")
            name = path.relative_to(root).as_posix()
            require(path.name.casefold() not in LOCAL_ONLY_MEMBERS and path.suffix.lower() not in {".jks", ".keystore"}
                    and not restricted_package_reference(name.encode("utf-8"))
                    and not command_meshy_source_file(name) and not facility_meshy_source_file(name)
                    and not traffic_meshy_source_file(name) and TRAFFIC_MESHY_ROOT.casefold() not in name.casefold()
                    and not cruisers_meshy_source_file(name) and CRUISERS_MESHY_ROOT.casefold() not in name.casefold(),
                    f"Local-only staged Windows file: {name}")
            files[name] = path
    validate_paths(files)
    require(all(name in files and files[name].stat().st_size > 0 for name in ("PaxAeterna.exe", WINDOWS_BINARY)),
            "The Windows launcher or inner Shipping executable is missing.")
    require(any(name.startswith("PaxAeterna/Content/Paks/") and name.endswith(".pak")
                and path.stat().st_size > 0 for name, path in files.items()), "The Windows layout has no cooked PAK.")
    require(file_digest(files[WINDOWS_BINARY]) == build["executableSha256"], "The staged Shipping executable changed.")
    return root, files


def extract_verified(archive, layout, expected):
    with ZipFile(archive) as package:
        names = package.namelist()
        validate_paths(names)
        require(set(names) == set(expected), "The Windows ZIP member roster differs from the complete staged layout.")
        for entry in package.infolist():
            require(not entry.is_dir() and not stat.S_ISLNK(entry.external_attr >> 16)
                    and entry.file_size == expected[entry.filename]["bytes"],
                    f"Invalid Windows ZIP member: {entry.filename}")
            target = layout.joinpath(*entry.filename.split("/"))
            target.parent.mkdir(parents=True, exist_ok=True)
            sha = hashlib.sha256()
            # Reading a member to EOF checks its CRC in ZipExtFile.
            with package.open(entry) as source, target.open("xb") as output:
                for chunk in iter(lambda: source.read(1024 * 1024), b""):
                    sha.update(chunk)
                    output.write(chunk)
            require(sha.hexdigest() == expected[entry.filename]["sha256"],
                    f"Windows ZIP bytes differ from the sealed member: {entry.filename}")


def create_release(version, public_inputs, windows_build, output, engine_root=DEFAULT_ENGINE):
    require(re.fullmatch(r"\d+\.\d+\.\d+", version), "Use an explicit release version such as 0.7.0.")
    manifest = public_inputs.resolve(strict=True)
    manifest_hash = file_digest(manifest)
    inputs = read_json(manifest)
    require(inputs["schema"] == 1 and inputs["profile"] == "pax-aeterna-public" and inputs["staged"] is True,
            "Use the applied public input manifest from the Windows build.")
    records = inputs["files"]
    candidate = manifest.parent
    build = read_json(windows_build)
    build_hash = file_digest(windows_build)
    require(build["inputsSha256"] == manifest_hash, "The Windows build receipt belongs to different public inputs.")
    config = sealed_file(candidate, records, "Config/DefaultGame.ini").decode("utf-8-sig")
    configured_versions = re.findall(r"(?im)^[ \t]*ProjectVersion[ \t]*=[ \t]*([^\s;]+)", config)
    require(configured_versions == [version], "The requested version differs from the sealed project version.")
    project = sealed_file(candidate, records, "PaxAeterna.uproject")
    notices = release_notices(candidate, inputs, required_meshy_assets(inputs))
    cooked, files = windows_layout(build)
    staged_count = len(files)
    generated, prerequisites = gameinput_prerequisites(json.loads(project.decode("utf-8-sig")), engine_root, files)
    validate_paths([*files, *notices, *generated])
    generated.update(notices)

    output = output.resolve()
    release = output / "release-files"
    destination = release / f"PaxAeterna-{version}-Windows.zip"
    layout = output / "verified-zip-layout"
    receipt = output / "WindowsArchiveVerification.json"
    require(not output.is_relative_to(cooked), "Keep release evidence outside the source Shipping layout.")
    require(not any(path.exists() or path.is_symlink() for path in (destination, layout, receipt)),
            "Use fresh Windows archive evidence paths.")
    output.mkdir(parents=True, exist_ok=True)
    release.mkdir(exist_ok=True)
    check_path(output, release)

    expected = {name: {"bytes": path.stat().st_size, "sha256": file_digest(path)} for name, path in files.items()}
    expected.update({name: {"bytes": len(data), "sha256": digest(data)} for name, data in generated.items()})
    require(expected[WINDOWS_BINARY]["sha256"] == build["executableSha256"], "The staged Shipping executable changed.")
    with TemporaryDirectory(prefix=".windows-release-", dir=output) as scratch_directory:
        scratch = Path(scratch_directory)
        pending_zip = scratch / destination.name
        pending_layout = scratch / layout.name
        with ZipFile(pending_zip, "x", compression=ZIP_DEFLATED, compresslevel=6) as package:
            for name, path in sorted(files.items()):
                package.write(path, name)
            for name, data in sorted(generated.items()):
                package.writestr(name, data)
        extract_verified(pending_zip, pending_layout, expected)
        shipping_hash = file_digest(pending_layout / WINDOWS_BINARY)
        require(shipping_hash == build["executableSha256"], "The extracted Shipping executable differs from the build.")
        require(file_digest(manifest) == manifest_hash and file_digest(windows_build) == build_hash,
                "The input manifest or Windows build receipt changed during archiving.")
        summary = dict(releaseVersion=version, filename=destination.name, entries=len(expected),
                       stagedFileCount=staged_count, sourceLayout=str(cooked), publicInputsSha256=manifest_hash,
                       windowsBuildSha256=build_hash, archiveCrcVerified=True, sha256=file_digest(pending_zip),
                       shippingExecutableSha256=shipping_hash, archiveBytes=pending_zip.stat().st_size,
                       membersSha256=digest(encode_json(expected)), meshyRuntimeProfile=inputs.get("meshyRuntimeProfile"),
                       releaseNoticesSha256={name: expected[name]["sha256"] for name in notices}, **prerequisites)
        require(not any(path.exists() or path.is_symlink() for path in (destination, layout, receipt)),
                "Windows archive destinations appeared during verification.")
        pending_zip.rename(destination)
        pending_layout.rename(layout)
        with receipt.open("xb") as stream:
            stream.write(encode_json(summary))
    return summary


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--version", required=True)
    parser.add_argument("--public-inputs", type=Path, required=True)
    parser.add_argument("--windows-build", type=Path, required=True)
    parser.add_argument("--engine-root", type=Path, default=DEFAULT_ENGINE)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    try:
        summary = create_release(args.version, args.public_inputs, args.windows_build, args.output, args.engine_root)
    except (BadZipFile, OSError, ValueError, KeyError) as error:
        parser.exit(1, f"Windows archive failed: {error}\n")
    print(encode_json(summary).decode("utf-8"), end="")


if __name__ == "__main__":
    main()
