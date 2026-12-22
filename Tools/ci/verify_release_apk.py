"""Verify the distribution identity and contents of a Pax Aeterna APK."""

import argparse
import json
import os
from pathlib import Path
import re
import shutil
import subprocess
import zipfile


PACKAGE_NAME = "com.chaotikkk.paxaeterna"
# Public certificate fingerprint, as recorded in release/v1.0.10-notes.md.
RELEASE_SIGNER = "b27b5675e8b6540f4353ddb9c0fa86b71e79d5f852f0dc99bd66dabc64e9a534"
REQUIRED_ENTRIES = (
    "AndroidManifest.xml",
    "assets/main.obb.png",
    "lib/arm64-v8a/libUnreal.so",
    "lib/x86_64/libUnreal.so",
)


def version_code(version):
    match = re.fullmatch(r"([0-9]{1,4})\.([0-9]{1,3})\.([0-9]{1,3})", version)
    if not match:
        raise ValueError("Use the Android build version format major.minor.patch.")
    major, minor, patch = map(int, match.groups())
    code = major * 1_000_000 + minor * 1_000 + patch
    if not 1 <= code <= 2_100_000_000:
        raise ValueError("Release version falls outside the supported Android version-code range.")
    return code


def find_build_tools(explicit_path):
    aapt_name = "aapt.exe" if os.name == "nt" else "aapt"
    if explicit_path is None:
        roots = [os.environ.get("ANDROID_HOME"), os.environ.get("ANDROID_SDK_ROOT")]
        if os.name == "nt" and os.environ.get("LOCALAPPDATA"):
            roots.append(Path(os.environ["LOCALAPPDATA"]) / "Android" / "Sdk")
        for root in filter(None, roots):
            folder = Path(root) / "build-tools"
            candidates = [path for path in folder.glob("*")
                          if re.fullmatch(r"[0-9]+\.[0-9]+\.[0-9]+", path.name)
                          and (path / aapt_name).is_file()
                          and (path / "lib" / "apksigner.jar").is_file()]
            if candidates:
                explicit_path = max(candidates, key=lambda path: tuple(map(int, path.name.split("."))))
                break
    if explicit_path is None:
        raise ValueError("Android SDK build-tools not found. Set ANDROID_HOME or pass --android-build-tools.")
    sdk_tools = Path(explicit_path).resolve()
    aapt = sdk_tools / aapt_name
    apksigner = sdk_tools / "lib" / "apksigner.jar"
    if not aapt.is_file() or not apksigner.is_file():
        raise ValueError(f"{sdk_tools} must contain {aapt_name} and lib/apksigner.jar.")
    return aapt, apksigner


def run_tool(label, *command):
    try:
        result = subprocess.run(command, capture_output=True, encoding="utf-8",
                                errors="replace", timeout=120, check=False)
    except subprocess.TimeoutExpired as error:
        raise ValueError(f"{label} timed out while checking the APK.") from error
    if result.returncode:
        details = (result.stderr.strip() or result.stdout.strip()).splitlines()
        reason = f": {details[0]}" if details else ""
        raise ValueError(f"{label} rejected the APK (exit {result.returncode}){reason}")
    return result.stdout


def check_release_apk(apk, version, build_tools=None):
    """Check the final upload candidate with the Android SDK, without installing."""
    expected_code = version_code(version)
    with zipfile.ZipFile(apk) as archive:
        counts = {name: 0 for name in REQUIRED_ENTRIES}
        for entry in archive.infolist():
            if entry.filename in counts:
                counts[entry.filename] += 1
        missing = [name for name, count in counts.items() if count != 1
                   or archive.getinfo(name).file_size == 0]
        if missing:
            raise ValueError(f"Missing, empty or duplicate public APK entries: {', '.join(missing)}.")

    aapt, apksigner = find_build_tools(build_tools)
    badging = run_tool("aapt", aapt, "dump", "badging", apk)
    manifest = re.search(
        r"^package: name='([^']+)' versionCode='([0-9]+)' versionName='([^']+)'",
        badging, flags=re.MULTILINE,
    )
    expected = (PACKAGE_NAME, str(expected_code), version)
    if not manifest or manifest.groups() != expected:
        observed = " / ".join(manifest.groups()) if manifest else "unreadable manifest"
        raise ValueError(f"Expected {' / '.join(expected)} in the APK manifest; found {observed}.")
    if re.search(r"^application-debuggable\b", badging, re.MULTILINE):
        raise ValueError("The Android release APK is debuggable.")
    if not re.search(r"^launchable-activity: name='[^']+'", badging, re.MULTILINE):
        raise ValueError("The Android release APK has no launcher activity.")

    java = shutil.which("java")
    if os.environ.get("JAVA_HOME"):
        java_home = Path(os.environ["JAVA_HOME"]) / "bin" / ("java.exe" if os.name == "nt" else "java")
        if java_home.is_file():
            java = java_home
    if not java:
        raise ValueError("Java is required for Android apksigner. Set JAVA_HOME or put java on PATH.")
    signing = run_tool("apksigner", java, "-jar", apksigner, "verify", "--verbose", "--print-certs", apk)
    digests = re.findall(r"^Signer #[0-9]+ certificate SHA-256 digest: ([0-9a-f]{64})$",
                         signing, re.MULTILINE | re.IGNORECASE)
    if [digest.lower() for digest in digests] != [RELEASE_SIGNER]:
        raise ValueError("The APK signer does not match the published Pax Aeterna signing certificate.")
    if not re.search(r"^Verified using v[23](?:\.1)? scheme .*: true$", signing, re.MULTILINE):
        raise ValueError("The APK requires a valid Android v2 or v3 signature.")

    return {"package": PACKAGE_NAME, "versionName": version, "versionCode": expected_code,
            "signerSha256": RELEASE_SIGNER}


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--version", required=True, help="Expected release version, without v.")
    parser.add_argument("--android", required=True, type=Path, help="Final standalone APK.")
    parser.add_argument("--android-build-tools", type=Path, help="Android SDK build-tools version folder.")
    args = parser.parse_args()
    try:
        result = check_release_apk(args.android.resolve(strict=True), args.version, args.android_build_tools)
    except (OSError, ValueError, zipfile.BadZipFile) as error:
        parser.exit(1, f"Android release verification failed: {error}\n")
    print(json.dumps(result, indent=2))


if __name__ == "__main__":
    main()
