"""Contract checks for the in-game Android update installer."""

import re
import unittest
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]


class AndroidUpdatePermissionContractTests(unittest.TestCase):
    def test_manifest_declares_package_install_permission(self):
        manifest = ROOT / "Build/Android/ManifestRequirementsAdditions.txt"
        self.assertTrue(manifest.is_file(), "ManifestRequirementsAdditions.txt is missing")
        text = manifest.read_text(encoding="utf-8")
        self.assertRegex(
            text,
            r'<uses-permission\s+android:name="android\.permission\.REQUEST_INSTALL_PACKAGES"\s*/>',
            "Android updates need REQUEST_INSTALL_PACKAGES to open the package installer",
        )

    def test_installer_guides_the_player_to_allow_unknown_sources(self):
        installer = ROOT / "Build/Android/src/com/chaotikkk/paxaeterna/PaxUpdateInstaller.java"
        text = installer.read_text(encoding="utf-8")
        self.assertIn("canRequestPackageInstalls()", text)
        self.assertIn("Settings.ACTION_MANAGE_UNKNOWN_APP_SOURCES", text)
        self.assertIn('return "PERMISSION_REQUIRED";', text)

    def test_update_status_explains_the_permission_step(self):
        subsystem = ROOT / "Source/PaxGame/Private/PaxUpdateSubsystem.cpp"
        text = subsystem.read_text(encoding="utf-8")
        self.assertIn('Code == TEXT("PERMISSION_REQUIRED")', text)
        self.assertRegex(text, re.compile(r"unbekannter Apps", re.IGNORECASE))


if __name__ == "__main__":
    unittest.main()
