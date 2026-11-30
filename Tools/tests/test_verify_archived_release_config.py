"""Packaged INIs are audited from the exact pair without a native tool launch."""

import json
from pathlib import Path
import subprocess
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch
from zipfile import ZipFile
from io import BytesIO

sys.path.insert(0, str(Path(__file__).parents[1] / "ci"))
import verify_archived_release_config as audit
from stage_public_project import digest, encode_json


class ArchivedReleaseConfigTests(unittest.TestCase):
    def setUp(self):
        temporary = TemporaryDirectory()
        self.addCleanup(temporary.cleanup)
        self.root = Path(temporary.name).resolve()
        self.candidate = self.root / "candidate"
        self.candidate.mkdir()
        self.attempt = 0
        self.tool = self.root / "UnrealPak.exe"
        self.tool.write_bytes(b"mocked native tool, never executed")
        self.create_pair("0.7.0")

    def create_pair(self, version, loose_windows=(), loose_android=()):
        self.version = version
        self.configs = {
            "Config/DefaultGame.ini": (
                "[/Script/EngineSettings.GeneralProjectSettings]\n"
                f"ProjectVersion={version}\n").encode(),
            "Config/DefaultEngine.ini": (
                "[/Script/EngineSettings.GameMapsSettings]\n"
                "GameDefaultMap=/Game/Pax/Maps/Galaxy.Galaxy\n"
                "GlobalDefaultGameMode=/Script/PaxGame.PaxGalaxyGameMode\n").encode(),
            "Config/Android/AndroidEngine.ini": (
                "[/Script/AndroidRuntimeSettings.AndroidRuntimeSettings]\n"
                "bPackageDataInsideApk=True\n").encode(),
        }
        records = {}
        for name, data in self.configs.items():
            path = self.candidate / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
            records[name] = {"sha256": digest(data), "bytes": len(data)}
        self.inputs = self.candidate / "PublicBuildInputs.json"
        self.inputs.write_bytes(encode_json({"schema": 1, "profile": "pax-aeterna-public",
                                             "staged": True, "files": records}))
        self.windows = self.root / f"PaxAeterna-{version}-Windows.zip"
        self.android = self.root / f"PaxAeterna-{version}-Android.apk"
        with ZipFile(self.windows, "w") as archive:
            archive.writestr("PaxAeterna/Content/Paks/Windows.pak", b"Windows")
            for name, data in loose_windows:
                archive.writestr(name, data)
        buffer = BytesIO()
        with ZipFile(buffer, "w") as archive:
            archive.writestr("PaxAeterna/Content/Paks/Android.pak", b"Android")
            for name, data in loose_android:
                archive.writestr(name, data)
        with ZipFile(self.android, "w") as archive:
            archive.writestr("lib/arm64-v8a/libUnreal.so", b"native")
            archive.writestr("assets/main.obb.png", buffer.getvalue())
        self.pack_configs = {
            "Windows.pak": {f"PaxAeterna/{name}": data for name, data in self.configs.items()
                            if not name.startswith("Config/Android/")},
            # An architecture/mount prefix must never hide packaged settings.
            "Android.pak": {f"arm64/PaxAeterna/{name}": data for name, data in self.configs.items()},
        }

    def fake_extract(self, command, **kwargs):
        self.assertIn("-Filter=*.ini", command)
        self.assertIn("-unattended", command)
        extract = Path(command[command.index("-Extract") + 1])
        for name, data in self.pack_configs[Path(command[1]).name].items():
            path = extract / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
        kwargs["stdout"].write(b"Synthetic UnrealPak resource log\n")
        return subprocess.CompletedProcess(command, 0)

    def verify(self, runner=None):
        self.attempt += 1
        self.output = self.root / f"evidence-{self.attempt}/ArchiveAndConfigVerification.json"
        self.work = self.root / f"private-resources-{self.attempt}"
        with patch.object(audit.subprocess, "run", side_effect=runner or self.fake_extract):
            return audit.verify_release(self.version, self.windows, self.android,
                                        self.inputs, self.tool, self.output, self.work)

    def test_pair_checks_actual_settings_and_bound_evidence(self):
        report = self.verify()
        self.assertEqual(report["releaseVersion"], "0.7.0")
        self.assertEqual(report["publicInputsSha256"], audit.file_digest(self.inputs))
        for platform, archive in (("Windows", self.windows), ("Android", self.android)):
            result = report[platform]
            self.assertTrue(result["archiveCrcVerified"])
            self.assertFalse(result["privateSettingsPresent"])
            self.assertTrue(result["projectVersionVerified"])
            self.assertTrue(result["entryMapVerified"])
            self.assertTrue(result["gameModeVerified"])
            self.assertEqual(result["sha256"], audit.file_digest(archive))
            self.assertTrue(result["resourceLogs"])
        self.assertTrue(report["Android"]["embeddedDataSettingVerified"])
        self.assertEqual(json.loads(self.output.read_text()), report)
        self.assertFalse(any(self.work.rglob("*.ini")), "Extracted configuration contents must be temporary")

    def test_previous_release_version_uses_same_standard(self):
        self.create_pair("0.6.9")
        self.assertEqual(self.verify()["releaseVersion"], "0.6.9")

    def test_private_utf16_value_is_rejected_without_disclosure(self):
        sentinel = "TEST-ONLY-DO-NOT-PRINT"
        self.pack_configs["Android.pak"]["Engine/Config/Other.ini"] = (
            "[AnySection]\n+KeyPassword=" + sentinel + "\n").encode("utf-16")
        with self.assertRaisesRegex(ValueError, "private build setting") as context:
            self.verify()
        self.assertNotIn(sentinel, str(context.exception))
        self.assertFalse(self.output.exists())

    def test_loose_outer_and_embedded_settings_are_also_audited(self):
        for platform in ("Windows", "Android"):
            with self.subTest(platform=platform):
                extra = [("Config/Extra.INI", b"[Private]\nSecurityToken=TEST-ONLY\n")]
                self.create_pair("0.7.0", loose_windows=extra if platform == "Windows" else (),
                                 loose_android=extra if platform == "Android" else ())
                with self.assertRaisesRegex(ValueError, "private build setting"):
                    self.verify()

    def test_signing_overlay_is_forbidden_even_when_empty(self):
        self.pack_configs["Android.pak"]["Config/Android/GeneratedAndroidEngine.ini"] = b""
        with self.assertRaisesRegex(ValueError, "signing overlay"):
            self.verify()

    def test_wrong_or_missing_packaged_settings_fail(self):
        for replacement in (b"ProjectVersion=0.6.9", b"Unrelated=0.7.0"):
            with self.subTest(replacement=replacement):
                self.create_pair("0.7.0")
                name = "arm64/PaxAeterna/Config/DefaultGame.ini"
                self.pack_configs["Android.pak"][name] = (
                    b"[/Script/EngineSettings.GeneralProjectSettings]\n" + replacement + b"\n")
                with self.assertRaisesRegex(ValueError, "ProjectVersion"):
                    self.verify()
        self.create_pair("0.7.0")
        self.pack_configs["Windows.pak"].pop("PaxAeterna/Config/DefaultEngine.ini")
        with self.assertRaisesRegex(ValueError, "DefaultEngine.ini"):
            self.verify()

    def test_map_mode_and_embedded_data_mismatches_are_rejected(self):
        cases = (
            ("Windows.pak", "PaxAeterna/Config/DefaultEngine.ini",
             b"GameDefaultMap=/Game/Pax/Maps/Galaxy.Galaxy", b"GameDefaultMap=/Game/Other", "GameDefaultMap"),
            ("Windows.pak", "PaxAeterna/Config/DefaultEngine.ini",
             b"GlobalDefaultGameMode=/Script/PaxGame.PaxGalaxyGameMode",
             b"GlobalDefaultGameMode=/Script/Other.Mode", "GlobalDefaultGameMode"),
            ("Android.pak", "arm64/PaxAeterna/Config/Android/AndroidEngine.ini",
             b"bPackageDataInsideApk=True", b"bPackageDataInsideApk=False", "bPackageDataInsideApk"),
        )
        for pak, name, old, new, key in cases:
            with self.subTest(key=key):
                self.create_pair("0.7.0")
                self.pack_configs[pak][name] = self.pack_configs[pak][name].replace(old, new)
                with self.assertRaisesRegex(ValueError, key):
                    self.verify()

    def test_successful_evidence_is_never_overwritten(self):
        self.verify()
        before = self.output.read_bytes()
        with self.assertRaisesRegex(ValueError, "fresh"):
            audit.verify_release(self.version, self.windows, self.android, self.inputs,
                                 self.tool, self.output, self.work)
        self.assertEqual(self.output.read_bytes(), before)

    def test_manifest_tampering_is_rejected_before_resources(self):
        (self.candidate / "Config/DefaultGame.ini").write_bytes(b"tampered")
        with self.assertRaisesRegex(ValueError, "sealed"):
            self.verify()
        self.assertFalse(self.work.exists())
        self.assertFalse(self.output.exists())

    def test_native_failure_preserves_private_log_without_console_contents(self):
        def fail(command, **kwargs):
            kwargs["stdout"].write(b"TEST-ONLY-PRIVATE-LOG-CONTENT\n")
            return subprocess.CompletedProcess(command, 1)
        with self.assertRaisesRegex(ValueError, "could not be extracted") as context:
            self.verify(fail)
        self.assertNotIn("PRIVATE-LOG-CONTENT", str(context.exception))
        self.assertTrue(list(self.work.glob("*.log")))
        self.assertFalse(self.output.exists())

    def test_archive_change_during_audit_is_rejected(self):
        changed = False
        def mutate(command, **kwargs):
            nonlocal changed
            result = self.fake_extract(command, **kwargs)
            if not changed:
                changed = True
                with self.windows.open("ab") as stream:
                    stream.write(b"changed during audit")
            return result
        with self.assertRaisesRegex(ValueError, "stable archive"):
            self.verify(mutate)
        self.assertFalse(self.output.exists())


if __name__ == "__main__":
    unittest.main()
