"""Exercise explicit cook map selection without starting UAT or Unreal."""

import os
from pathlib import Path
import shutil
import subprocess
from tempfile import TemporaryDirectory
import unittest


POWERSHELL = shutil.which("pwsh") or shutil.which("powershell")
CI = Path(__file__).resolve().parents[1] / "ci"
BASE_MAPS = "-map=/Game/Pax/Maps/Galaxy+/Game/Pax/Demo/DemoRound"


@unittest.skipUnless(POWERSHELL, "PowerShell is required for the shared cook argument.")
class CookMapArgumentTests(unittest.TestCase):
    def run_fixture(self, version):
        with TemporaryDirectory(prefix="pax cook maps ") as scratch:
            project = Path(scratch)
            config = project / "Config/DefaultGame.ini"
            config.parent.mkdir()
            config.write_text(f"[Section]\nProjectVersion={version}\n", encoding="utf-8")
            return subprocess.run(
                [POWERSHELL, "-NoProfile", "-NonInteractive", "-Command",
                 "$ErrorActionPreference='Stop'; . $env:PAX_MAP_HELPER; "
                 "Get-PaxCookMapArgument -ProjectRoot $env:PAX_MAP_PROJECT"],
                env={**os.environ, "PAX_MAP_HELPER": str(CI / "Get-PaxCookMapArgument.ps1"),
                     "PAX_MAP_PROJECT": str(project)},
                capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=15,
            )

    def test_campaign_only_roster_is_version_independent(self):
        for version in ("0.6.8", "0.6.9", "1.0.10"):
            with self.subTest(version=version):
                result = self.run_fixture(version)
                self.assertEqual(result.returncode, 0, result.stderr)
                self.assertEqual(result.stdout.strip(), BASE_MAPS)

    def test_roster_never_mentions_the_removed_arena(self):
        result = self.run_fixture("1.0.10")
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertNotIn("Survival", result.stdout)


if __name__ == "__main__":
    unittest.main()
