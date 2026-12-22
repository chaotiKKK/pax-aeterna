"""A signed APK must retain the update identity of the installed public app."""

from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch
import zipfile

sys.path.insert(0, str(Path(__file__).parents[1] / "ci"))
import verify_release_apk as verifier


BADGING = (
    "package: name='com.chaotikkk.paxaeterna' versionCode='1000009' versionName='1.0.9'\n"
    "launchable-activity: name='com.epicgames.unreal.SplashActivity'\n"
)
SIGNING = (
    "Verified using v2 scheme (APK Signature Scheme v2): true\n"
    f"Signer #1 certificate SHA-256 digest: {verifier.RELEASE_SIGNER}\n"
)


class ReleaseApkTests(unittest.TestCase):
    def setUp(self):
        root = TemporaryDirectory()
        self.addCleanup(root.cleanup)
        self.apk = Path(root.name) / "PaxAeterna-1.0.9-Android.apk"
        self.write_apk(verifier.REQUIRED_ENTRIES)

    def write_apk(self, entries):
        with zipfile.ZipFile(self.apk, "w") as archive:
            for entry in entries:
                archive.writestr(entry, b"fixture")

    def check(self, badging=BADGING, signing=SIGNING):
        with patch.object(verifier, "find_build_tools", return_value=(Path("aapt"), Path("apksigner.jar"))), \
                patch.object(verifier.shutil, "which", return_value="java"), \
                patch.object(verifier, "run_tool", side_effect=[badging, signing]):
            return verifier.check_release_apk(self.apk, "1.0.9")

    def test_published_app_identity_and_release_manifest_are_accepted(self):
        report = self.check()
        self.assertEqual(report["versionCode"], 1000009)
        self.assertEqual(report["versionName"], "1.0.9")

    def test_other_package_and_stale_version_are_rejected(self):
        for field in ("com.chaotikkk.paxaeterna", "1000009", "1.0.9"):
            with self.subTest(field=field), self.assertRaisesRegex(ValueError, "APK manifest"):
                self.check(badging=BADGING.replace(field, "1234"))

    def test_debuggable_and_unlaunchable_apks_are_rejected(self):
        with self.assertRaisesRegex(ValueError, "debuggable"):
            self.check(badging=BADGING + "application-debuggable\n")
        with self.assertRaisesRegex(ValueError, "launcher activity"):
            self.check(badging=BADGING.splitlines()[0])

    def test_another_valid_signer_and_a_v1_only_signature_are_rejected(self):
        with self.assertRaisesRegex(ValueError, "does not match"):
            self.check(signing=SIGNING.replace(verifier.RELEASE_SIGNER, "0" * 64))
        with self.assertRaisesRegex(ValueError, "v2 or v3 signature"):
            self.check(signing=SIGNING.replace("v2", "v1"))

    def test_public_apk_needs_both_architectures_and_embedded_game_data(self):
        for missing in verifier.REQUIRED_ENTRIES[1:]:
            with self.subTest(missing=missing):
                self.write_apk(entry for entry in verifier.REQUIRED_ENTRIES if entry != missing)
                with self.assertRaisesRegex(ValueError, missing):
                    self.check()

    def test_version_encoding_matches_the_android_build_range(self):
        self.assertEqual(verifier.version_code("1.12.345"), 1012345)
        for malformed in ("v1.0.9", "0.0.0", "1.1000.0", "2101.0.0"):
            with self.subTest(malformed=malformed), self.assertRaises(ValueError):
                verifier.version_code(malformed)
