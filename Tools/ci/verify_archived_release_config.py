"""Audit the actual packaged Windows/Android INIs without exposing their values.

UnrealPak extracts only *.ini. Container copies and decoded INIs are temporary;
native resource logs remain in the explicitly chosen private work directory.
This verifies configuration and archive integrity, not gameplay or device QA.
"""

import argparse
import hashlib
import json
from pathlib import Path, PurePosixPath
import re
import subprocess
from tempfile import TemporaryDirectory
from zipfile import BadZipFile, ZipFile

from stage_public_project import check_path, encode_json, read_json
from verify_public_cook import archive_path, file_digest, input_containers


DEFAULT_UNREAL_PAK = Path("C:/Program Files/Epic Games/UE_5.8/Engine/Binaries/Win64/UnrealPak.exe")
PRIVATE_SETTING = re.compile(
    r"(?im)^[ \t]*[+.!-]?(?:KeyStore|KeyAlias|KeyStorePassword|KeyPassword|"
    r"DebugKeyStore|DebugKeyAlias|DebugKeyStorePassword|DebugKeyPassword|SecurityToken)"
    r"[ \t]*=[ \t]*([^\r\n]*)"
)
PROJECT_SECTION = "/Script/EngineSettings.GeneralProjectSettings"
MAP_SECTION = "/Script/EngineSettings.GameMapsSettings"
ANDROID_SECTION = "/Script/AndroidRuntimeSettings.AndroidRuntimeSettings"
GAME_CONFIG = "Config/DefaultGame.ini"
ENGINE_CONFIG = "Config/DefaultEngine.ini"
ANDROID_CONFIG = "Config/Android/AndroidEngine.ini"


class ConfigurationAuditError(ValueError):
    """A static diagnostic containing neither config values nor native output."""


def require(condition, safe_message):
    if not condition:
        raise ConfigurationAuditError(safe_message)


def decode_ini(raw):
    encoding = "utf-16" if raw.startswith((b"\xff\xfe", b"\xfe\xff")) else "utf-8-sig"
    try:
        return raw.decode(encoding)
    except UnicodeError:
        raise ConfigurationAuditError("A packaged configuration could not be decoded reliably.") from None


def setting_values(text, section, key):
    active = ""
    values = []
    for line in text.splitlines():
        stripped = line.strip()
        if not stripped or stripped.startswith((";", "#")):
            continue
        if stripped.startswith("[") and stripped.endswith("]"):
            active = stripped[1:-1].strip().casefold()
        elif active == section.casefold() and "=" in stripped:
            name, value = stripped.split("=", 1)
            if name.strip().casefold() == key.casefold():
                values.append(value.strip().strip("\"'"))
    return values


def sealed_config(candidate, records, name):
    record = records.get(name, {})
    path = candidate / name
    check_path(candidate, path)
    raw = path.read_bytes()
    require(len(raw) == record.get("bytes")
            and hashlib.sha256(raw).hexdigest() == record.get("sha256"),
            "A required sealed project configuration changed.")
    return decode_ini(raw)


def expected_settings(version, manifest):
    inputs = read_json(manifest)
    require(inputs.get("schema") == 1 and inputs.get("profile") == "pax-aeterna-public"
            and inputs.get("staged") is True and isinstance(inputs.get("files"), dict),
            "Use the applied public input manifest from the release build.")
    candidate, records = manifest.parent, inputs["files"]
    expected = {}
    fields = {
        GAME_CONFIG: ((PROJECT_SECTION, "ProjectVersion"),),
        ENGINE_CONFIG: ((MAP_SECTION, "GameDefaultMap"), (MAP_SECTION, "GlobalDefaultGameMode")),
        ANDROID_CONFIG: ((ANDROID_SECTION, "bPackageDataInsideApk"),),
    }
    for name, keys in fields.items():
        text = sealed_config(candidate, records, name)
        expected[name] = {}
        for section, key in keys:
            values = setting_values(text, section, key)
            require(len(values) == 1 and values[0], "A required sealed release setting is missing or ambiguous.")
            expected[name][(section, key)] = values[0]
    require(expected[GAME_CONFIG][(PROJECT_SECTION, "ProjectVersion")] == version,
            "The requested version differs from the sealed project version.")
    require(expected[ANDROID_CONFIG][(ANDROID_SECTION, "bPackageDataInsideApk")].casefold() == "true",
            "The sealed Android release must embed its game data.")
    return expected


def config_role(name):
    parts = tuple(part.casefold() for part in PurePosixPath(name.replace("\\", "/")).parts)
    for role in (GAME_CONFIG, ENGINE_CONFIG, ANDROID_CONFIG):
        suffix = tuple(part.casefold() for part in PurePosixPath(role).parts)
        # UnrealPak may retain the project root or use the PAK mount point.
        # An architecture prefix is harmless; Engine/Config is never a project role.
        if parts == suffix or (len(parts) >= len(suffix) + 1
                              and parts[-len(suffix)-1:] == ("paxaeterna", *suffix)):
            return role
    return None


def inspect_config(raw, name, platform, expected, covered):
    require(PurePosixPath(name.replace("\\", "/")).name.casefold() != "generatedandroidengine.ini",
            f"{platform} contains a private signing overlay.")
    text = decode_ini(raw)
    require(not any(value.strip().strip("\"'") for value in PRIVATE_SETTING.findall(text)),
            f"{platform} contains a nonempty private build setting.")
    role = config_role(name)
    if role in expected and (platform == "Android" or role != ANDROID_CONFIG):
        for (section, key), wanted in expected[role].items():
            values = setting_values(text, section, key)
            if key == "bPackageDataInsideApk":
                matches = values and all(value.casefold() == wanted.casefold() for value in values)
            else:
                matches = values and all(value == wanted for value in values)
            require(matches, f"{platform} packaged {key} differs from the sealed release configuration.")
        covered.add(role)


def loose_configs(artifact, directory, platform):
    with ZipFile(artifact) as archive:
        for member in archive.infolist():
            if not member.is_dir() and archive_path(member.filename).suffix.casefold() == ".ini":
                yield member.filename, archive.read(member)
    if platform == "Android":
        obb = directory / "containers/embedded.obb"
        if obb.is_file():
            with ZipFile(obb) as payload:
                require(payload.testzip() is None, "Android failed embedded archive CRC validation.")
                for member in payload.infolist():
                    if not member.is_dir() and archive_path(member.filename).suffix.casefold() == ".ini":
                        yield member.filename, payload.read(member)


def verify_archive(artifact, platform, expected, unreal_pak, work):
    before = file_digest(artifact)
    with ZipFile(artifact) as archive:
        require(archive.testzip() is None, f"{platform} failed archive CRC validation.")
        entries = len(archive.infolist())
    inspected, covered, logs = 0, set(), {}
    with TemporaryDirectory(prefix=f"{platform.lower()}-configs-", dir=work) as scratch:
        directory = Path(scratch)
        containers = input_containers(artifact, platform, directory / "containers")
        for name, raw in loose_configs(artifact, directory, platform):
            inspect_config(raw, name, platform, expected, covered)
            inspected += 1
        paks = [path for path in containers if path.suffix.casefold() == ".pak"]
        if paks:
            require(unreal_pak.is_file(), "An installed UnrealPak executable is required for packaged INIs.")
        for index, package in enumerate(paks, start=1):
            extract = directory / f"ini-{index}"
            extract.mkdir()
            log = work / f"{platform}-{index:02d}-UnrealPak.log"
            native_log = work / f"{platform}-{index:02d}-UnrealPak-native.log"
            # Native output can mention private build resources. Never echo it.
            with log.open("xb") as stream:
                result = subprocess.run([str(unreal_pak), str(package), "-Extract", str(extract),
                                         "-Filter=*.ini", "-unattended", f"-abslog={native_log}"],
                                        stdout=stream, stderr=subprocess.STDOUT, check=False,
                                        creationflags=getattr(subprocess, "CREATE_NO_WINDOW", 0))
            require(result.returncode == 0, f"{platform} configuration inventory could not be extracted; inspect its private resource log.")
            logs[log.name] = file_digest(log)
            if native_log.is_file():
                logs[native_log.name] = file_digest(native_log)
            for config in sorted(extract.rglob("*")):
                require(not config.is_symlink(), f"{platform} configuration extraction contains a link.")
                if config.is_file() and config.suffix.casefold() == ".ini":
                    inspect_config(config.read_bytes(), config.relative_to(extract).as_posix(),
                                   platform, expected, covered)
                    inspected += 1
    required = {GAME_CONFIG, ENGINE_CONFIG} | ({ANDROID_CONFIG} if platform == "Android" else set())
    missing = sorted(required - covered)
    require(not missing, f"{platform} packaged project configuration was not covered: {', '.join(missing)}.")
    require(inspected > 0 and before == file_digest(artifact),
            f"{platform} verification did not cover a stable archive.")
    result = {"archiveCrcVerified": True, "archiveEntries": entries, "sha256": before,
              "configsInspected": inspected, "privateSettingsPresent": False,
              "projectVersionVerified": True, "entryMapVerified": True, "gameModeVerified": True,
              "resourceLogs": logs}
    if platform == "Android":
        result["embeddedDataSettingVerified"] = True
    return result


def verify_release(version, windows, android, public_inputs, unreal_pak, output, work):
    require(re.fullmatch(r"\d+\.\d+\.\d+", version), "Use an explicit semantic release version.")
    windows, android, manifest = (path.resolve(strict=True) for path in (windows, android, public_inputs))
    require((windows.name, android.name) == (f"PaxAeterna-{version}-Windows.zip", f"PaxAeterna-{version}-Android.apk"),
            "Use the versioned release ZIP and APK.")
    manifest_hash = file_digest(manifest)
    expected = expected_settings(version, manifest)
    require(not output.is_symlink() and not work.is_symlink(),
            "Use fresh configuration report and private work paths.")
    output, work = output.resolve(), work.resolve()
    require(not output.exists() and not output.is_symlink() and not work.exists() and not work.is_symlink(),
            "Use fresh configuration report and private work paths.")
    require(not output.is_relative_to(manifest.parent) and not work.is_relative_to(manifest.parent)
            and not output.is_relative_to(work) and work != output,
            "Keep private resource logs separate from sealed inputs and the JSON report.")
    work.mkdir(parents=True, exist_ok=False)
    report = {"schema": 1, "releaseVersion": version, "publicInputsSha256": manifest_hash,
              "resourceDirectory": str(work),
              "Windows": verify_archive(windows, "Windows", expected, unreal_pak, work),
              "Android": verify_archive(android, "Android", expected, unreal_pak, work)}
    require(manifest_hash == file_digest(manifest), "The sealed public input manifest changed during configuration verification.")
    # Recheck both artifacts after the complete pair, not just each local phase.
    require(all(report[platform]["sha256"] == file_digest(path)
                for platform, path in (("Windows", windows), ("Android", android))),
            "Configuration verification did not cover a stable archive pair.")
    output.parent.mkdir(parents=True, exist_ok=True)
    with output.open("xb") as stream:
        stream.write(encode_json(report))
    return report


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--version", required=True)
    parser.add_argument("--windows", type=Path, required=True)
    parser.add_argument("--android", type=Path, required=True)
    parser.add_argument("--public-inputs", type=Path, required=True)
    parser.add_argument("--unreal-pak", type=Path, default=DEFAULT_UNREAL_PAK)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--work-dir", type=Path, required=True,
                        help="Fresh private work directory; raw native logs remain here, decoded INIs do not.")
    args = parser.parse_args()
    try:
        result = verify_release(args.version, args.windows, args.android, args.public_inputs,
                                args.unreal_pak, args.output, args.work_dir)
        print(json.dumps(result, indent=2))
    except ConfigurationAuditError as error:
        parser.exit(1, f"Archived configuration verification failed: {error}\n")
    except (OSError, ValueError, KeyError, TypeError, RuntimeError, BadZipFile):
        # Do not expose configuration values, native console output, or malformed
        # archive-controlled names through a traceback in a public build log.
        parser.exit(1, "Archived configuration verification failed. Inspect the private resource directory; no configuration values were printed.\n")


if __name__ == "__main__":
    main()
