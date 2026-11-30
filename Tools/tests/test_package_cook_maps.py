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
ARENA_MAPS = BASE_MAPS + "+/Game/Pax/Maps/SectorSurvival"


@unittest.skipUnless(POWERSHELL, "PowerShell is required for the shared cook argument.")
class CookMapArgumentTests(unittest.TestCase):
    def run_fixture(self, version, arena):
        with TemporaryDirectory(prefix="pax cook maps ") as scratch:
            project = Path(scratch)
            config = project / "Config/DefaultGame.ini"
            config.parent.mkdir()
            config.write_text(f"[Section]\nProjectVersion={version}\n", encoding="utf-8")
            if arena:
                map_file = project / "Content/Pax/Maps/SectorSurvival.umap"
                map_file.parent.mkdir(parents=True)
                map_file.touch()
            return subprocess.run(
                [POWERSHELL, "-NoProfile", "-NonInteractive", "-Command",
                 "$ErrorActionPreference='Stop'; . $env:PAX_MAP_HELPER; "
                 "Get-PaxCookMapArgument -ProjectRoot $env:PAX_MAP_PROJECT"],
                env={**os.environ, "PAX_MAP_HELPER": str(CI / "Get-PaxCookMapArgument.ps1"),
                     "PAX_MAP_PROJECT": str(project)},
                capture_output=True, text=True, encoding="utf-8", errors="replace", timeout=15,
            )

    def test_old_versions_keep_their_original_explicit_map_roster(self):
        result = self.run_fixture("0.6.8", arena=False)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout.strip(), BASE_MAPS)

    def test_release_069_adds_the_arena_to_the_explicit_map_roster(self):
        result = self.run_fixture("0.6.9", arena=True)
        self.assertEqual(result.returncode, 0, result.stderr)
        self.assertEqual(result.stdout.strip(), ARENA_MAPS)

    def test_modern_release_cannot_cook_a_missing_arena(self):
        result = self.run_fixture("0.6.10", arena=False)
        self.assertNotEqual(result.returncode, 0)
        self.assertIn("SectorSurvival.umap", result.stderr)


if __name__ == "__main__":
    unittest.main()
