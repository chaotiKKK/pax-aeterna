"""Sealed historical and compact ISS explosion package rosters."""

from pathlib import Path
import sys
from tempfile import TemporaryDirectory
from types import SimpleNamespace
import unittest
from unittest.mock import patch
from zipfile import ZipFile

sys.path.insert(0, str(Path(__file__).parents[1] / "ci"))
import publish_paired_release as publish
import stage_public_project as stage
import verify_public_cook as cook


COMPACT_FILE = "Content/Pax/VFX/NS_Title_HullRupture.uasset"
COMPACT_PROFILE = "compact-rupture-v1"
TITLE_SOURCE = "Source/PaxGame/Private/PaxTitleSceneActor.cpp"


class PublicTitleRuptureTests(unittest.TestCase):
    def test_source_controls_admission_even_without_optional_meshy_profile(self):
        with TemporaryDirectory() as directory:
            root = Path(directory).resolve()
            source = root / "source"
            for name, data in (
                ("PaxAeterna.uproject", b'{"FileVersion":3}'),
                (stage.AUDIT_FILE, b"audit"),
                (TITLE_SOURCE, b'TEXT("/Game/Pax/VFX/NS_Campaign_Explosion_Energy_Near")'),
                *((f, b"trusted original effect fixture") for f in stage.TITLE_RAID_VFX_FILES),
                (COMPACT_FILE, b"compact title effect fixture"),
            ):
                path = source / name
                path.parent.mkdir(parents=True, exist_ok=True)
                path.write_bytes(data)
            allowed = ["PaxAeterna.uproject", stage.AUDIT_FILE, TITLE_SOURCE]
            with patch.object(stage, "inventory", return_value=(allowed, {})), \
                    patch.object(stage, "public_runtime_audit", return_value=(b"audit", [])):
                legacy = stage.prepare(source, root / "legacy", apply=False)
                self.assertNotIn(COMPACT_FILE, legacy["files"])
                self.assertNotIn("titleRaidVfxProfile", legacy)
                (source / TITLE_SOURCE).write_bytes(
                    b'TEXT("/Game/Pax/VFX/NS_Title_HullRupture.NS_Title_HullRupture")'
                )
                compact = stage.prepare(source, root / "compact", apply=True)
                self.assertEqual(compact["titleRaidVfxProfile"], COMPACT_PROFILE)
                self.assertEqual(
                    {name for name in compact["files"] if name.startswith(stage.TITLE_RAID_VFX_ROOT)},
                    {*stage.TITLE_RAID_VFX_FILES, COMPACT_FILE},
                )
                self.assertTrue((root / "compact" / COMPACT_FILE).is_file())
                self.assertIn(COMPACT_FILE, compact["requiredFallbackFiles"])
                (source / COMPACT_FILE).unlink()
                with self.assertRaisesRegex(ValueError, "Missing required title raid VFX"):
                    stage.prepare(source, root / "missing", apply=False)

    def test_explicit_manifest_selection_accepts_only_exact_closed_roster(self):
        legacy_profile = stage.CRUISERS_MESHY_NO_FACTORY_PROFILE
        legacy = set(stage.TITLE_RAID_VFX_FILES)
        full = legacy | {COMPACT_FILE}
        with patch.object(stage, "required_meshy_files", return_value=()):
            self.assertTrue(legacy.issubset(stage.required_fallback_files(legacy, legacy_profile)))
            self.assertTrue(full.issubset(stage.required_fallback_files(full, legacy_profile, COMPACT_PROFILE)))
            for roster, profile in (
                (full, None), (legacy, COMPACT_PROFILE), (full | {"Content/Pax/VFX/NS_LocalOnly.uasset"}, COMPACT_PROFILE),
                (full, "unknown"), (full - {next(iter(legacy))}, COMPACT_PROFILE),
            ):
                with self.subTest(profile=profile, roster=roster), self.assertRaisesRegex(ValueError, "title raid VFX"):
                    stage.required_fallback_files(roster, legacy_profile, profile)

    def test_actual_cook_and_publisher_require_new_effect_on_both_platforms(self):
        with TemporaryDirectory() as directory:
            root = Path(directory)
            effects = (*stage.TITLE_RAID_VFX_FILES, COMPACT_FILE)
            audio = tuple(f"Content/Pax/UserAssets/20261117/Audio/Interface/Test{i}.uasset" for i in range(173))
            files = (*stage.REQUIRED_FALLBACKS, *effects, *audio)
            inputs = {
                "schema": 1, "profile": "pax-aeterna-public", "staged": True,
                "files": dict.fromkeys(files), "excludedUnlicensedFiles": dict.fromkeys(map(str, range(97))),
                "titleRaidVfxProfile": COMPACT_PROFILE, "requiredFallbackFiles": (*stage.REQUIRED_FALLBACKS, *effects),
            }
            inputs_path = root / "inputs.json"
            inputs_path.write_bytes(stage.encode_json(inputs))
            windows, android = root / "game.zip", root / "game.apk"
            windows.write_bytes(b"zip")
            with ZipFile(android, "w") as apk:
                apk.writestr("AndroidManifest.xml", b"manifest")
                apk.writestr("lib/arm64-v8a/libUnreal.so", b"elf")

            def containers(artifact, platform, scratch):
                path = scratch / "outer/content.pak"
                path.parent.mkdir()
                path.write_bytes(b"pak")
                return (path,)

            missing_platform = None

            def fake_unrealpak(args, **_unused):
                output = Path(next(arg.removeprefix("-Csv=") for arg in args if arg.startswith("-Csv=")))
                roster = files if missing_platform is None or not output.name.startswith(missing_platform) else (
                    name for name in files if name != COMPACT_FILE
                )
                output.write_text("Filename,Offset,Size\n" + "".join(
                    f"../../../PaxAeterna/{name},0,1\n" for name in roster
                ), encoding="utf-8")
                return SimpleNamespace(returncode=0, stdout=b"", stderr=b"")

            with patch.object(cook, "input_containers", side_effect=containers), \
                    patch.object(cook.subprocess, "run", side_effect=fake_unrealpak):
                proof = {name.lower(): cook.verify_platform(artifact, name, root / "unused-pak", root, inputs)
                         for name, artifact in (("Windows", windows), ("Android", android))}
                self.assertEqual([row["verifiedTitleRaidVfxPackages"] for row in proof.values()], [6, 6])
                for missing_platform, artifact in (("Windows", windows), ("Android", android)):
                    failed_evidence = root / f"missing-{missing_platform}"
                    failed_evidence.mkdir()
                    with self.subTest(missing=missing_platform), self.assertRaisesRegex(ValueError, "missing title raid VFX"):
                        cook.verify_platform(artifact, missing_platform, root / "unused-pak", failed_evidence, inputs)

            sealed = {artifact.name: {"sha256": publish.file_hash(artifact)} for artifact in (windows, android)}
            proof_path = root / "proof.json"
            proof_document = {"schema": 1, "publicInputsSha256": publish.file_hash(inputs_path), **proof}
            proof_path.write_bytes(stage.encode_json(proof_document))
            publish.check_cook_proof(inputs_path, proof_path, windows, android, sealed)
            for name in proof:
                proof[name]["verifiedTitleRaidVfxPackages"] = 5
                proof_path.write_bytes(stage.encode_json(proof_document))
                with self.subTest(old_count_on=name), self.assertRaisesRegex(ValueError, "lacks the title raid VFX"):
                    publish.check_cook_proof(inputs_path, proof_path, windows, android, sealed)
                proof[name]["verifiedTitleRaidVfxPackages"] = 6


if __name__ == "__main__":
    unittest.main()
