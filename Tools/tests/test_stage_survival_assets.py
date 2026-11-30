"""Public release staging rules for the original Sector Survival asset bundle."""

from pathlib import Path
import json
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).parents[1] / "ci"))
import stage_public_project as stage


class PublicSurvivalAssetTests(unittest.TestCase):
    def test_campaign_profile_admits_every_authored_combat_system(self):
        roster = set(stage.title_raid_vfx_roster(None, 'campaign-and-title-v1'))
        legacy = set(stage.title_raid_vfx_roster(None, 'compact-rupture-v1'))
        systems = {'NS_Campaign_Explosion', 'NS_Campaign_Impact',
                   'NS_Campaign_ShieldImpact', 'NS_Campaign_Engine'}
        systems.update('NS_Campaign_Explosion_' + family + suffix
                       for family in ('Kinetic', 'Energy', 'Plasma', 'Torpedo')
                       for suffix in ('', '_Near'))
        expected = legacy | {'Content/Pax/VFX/' + name + '.uasset' for name in systems}
        expected.update('Content/Pax/VFX/M_CampaignFX_' + form + '.uasset'
                        for form in ('Needle', 'Ring'))
        self.assertEqual(roster, expected)
        self.assertEqual(len(roster), 19)
        self.assertEqual(set(stage.required_fallback_files(roster, title_raid_vfx_profile='campaign-and-title-v1')),
                         set(stage.REQUIRED_FALLBACKS) | expected)

    def test_campaign_profile_still_rejects_missing_or_unapproved_effects(self):
        roster = set(stage.title_raid_vfx_roster(None, 'campaign-and-title-v1'))
        for changed in (roster - {'Content/Pax/VFX/NS_Campaign_ShieldImpact.uasset'},
                        roster | {'Content/Pax/VFX/NS_Unapproved.uasset'}):
            with self.subTest(roster=sorted(changed)):
                with self.assertRaisesRegex(ValueError, 'exact.*VFX dependencies'):
                    stage.required_fallback_files(changed, title_raid_vfx_profile='campaign-and-title-v1')

    def test_legacy_title_profile_keeps_its_original_six_packages(self):
        self.assertEqual(set(stage.title_raid_vfx_roster(None, 'compact-rupture-v1')),
                         set(stage.TITLE_RAID_VFX_FILES) | {stage.TITLE_RAID_COMPACT_FILE})

    def test_current_roster_preserves_legacy_and_adds_only_the_authored_enemy_motion_and_effects(self):
        current = set(getattr(stage, "SURVIVAL_CURRENT_RUNTIME_FILES", ()))
        legacy = set(stage.SURVIVAL_RUNTIME_FILES)
        self.assertEqual(len(current), 176)
        self.assertEqual(len(legacy), 103)
        self.assertTrue(legacy < current)
        self.assertIn("Content/Pax/Survival/Models/Enemies/AN_Survival_Enemy_signal_wraith_Death.uasset", current)
        self.assertIn("Content/Pax/Survival/VFX/NS_Survival_Trail_Crystal.uasset", current)
        fallback = stage.required_fallback_files({*current, *stage.SURVIVAL_SOURCE_FILES, stage.SURVIVAL_MAP})
        self.assertEqual(set(fallback) - set(stage.REQUIRED_FALLBACKS), {*current, stage.SURVIVAL_MAP})
        with self.assertRaisesRegex(ValueError, "Survival roster"):
            stage.required_fallback_files({*current, *stage.SURVIVAL_SOURCE_FILES, stage.SURVIVAL_MAP,
                                          "Content/Pax/Survival/Models/Enemies/SM_Unapproved.uasset"})

    def test_partial_runtime_roster_is_rejected_by_the_cook_proof(self):
        with self.assertRaisesRegex(ValueError, "Survival"):
            stage.required_fallback_files({
                "Content/Pax/Survival/VFX/NS_Survival_Shield.uasset",
            })

    def test_legacy_cook_proof_without_survival_keeps_identical_fallbacks(self):
        self.assertEqual(stage.required_fallback_files({}), stage.REQUIRED_FALLBACKS)

    def test_survival_is_required_starting_with_version_0_6_9(self):
        for version, expected in (("0.6.8", False), ("0.6.8-dev", False), ("0.6.9", True),
                                  ("0.6.10", True), ("0.7.0", True)):
            with self.subTest(version=version):
                self.assertEqual(stage.survival_release_enabled(f"ProjectVersion={version}\n"), expected)

    def test_confirmed_survival_input_rejects_package_changes_after_import(self):
        with TemporaryDirectory() as directory:
            root = Path(directory).resolve()
            receipt = {
                "schema": "pax-survival-unreal-import-v1",
                "valid": True,
                "runtimePackages": [],
            }
            for name, tag, schema in stage.SURVIVAL_SOURCE_SCHEMAS:
                path = root / (stage.SURVIVAL_SOURCE_ROOT + name)
                path.parent.mkdir(parents=True, exist_ok=True)
                data = stage.encode_json({"schema": schema}) if schema else b"Project original asset provenance"
                path.write_bytes(data)
                receipt[tag] = stage.digest(data)
            for name in stage.SURVIVAL_RUNTIME_FILES:
                path = root / name
                path.parent.mkdir(parents=True, exist_ok=True)
                data = name.encode("ascii")
                path.write_bytes(data)
                receipt["runtimePackages"].append({
                    "relativeFile": name, "bytes": len(data), "sha256": stage.digest(data),
                })
            (root / stage.SURVIVAL_RECEIPT).write_bytes(stage.encode_json(receipt))

            admitted = stage.survival_input_files(root)
            self.assertEqual(len(admitted), 108)
            self.assertNotIn("Assets/Survival/README.md", admitted)
            fallback = stage.required_fallback_files({*admitted, stage.SURVIVAL_MAP})
            self.assertEqual(len(set(fallback) - set(stage.REQUIRED_FALLBACKS)), 104)
            self.assertIn("Content/Pax/Maps/SectorSurvival.umap", fallback)
            self.assertIn("Content/Pax/Survival/Models/Players/SK_Survival_Crystal_Skeleton.uasset", fallback)
            self.assertIn("Content/Pax/Survival/VFX/NS_Survival_Shield.uasset", fallback)

            package = root / "Content/Pax/Survival/VFX/NS_Survival_Shield.uasset"
            original = package.read_bytes()
            package.write_bytes(bytes([original[0] ^ 1]) + original[1:])
            with self.assertRaisesRegex(ValueError, "Survival package changed"):
                stage.survival_input_files(root)
            package.write_bytes(original)
            with self.assertRaisesRegex(ValueError, "Sector Survival roster"):
                stage.required_fallback_files(admitted)
            (root / "Assets/Survival/LICENSE.txt").write_bytes(b"Changed claim")
            with self.assertRaisesRegex(ValueError, "Survival provenance changed"):
                stage.survival_input_files(root)


class PublicProjectDescriptorTests(unittest.TestCase):
    def test_public_project_explicitly_disables_the_default_enabled_file_server(self):
        project = self.descriptor(rodin=False)
        raw = json.dumps(project).encode()
        result = json.loads(stage.public_project(raw))
        afs = [entry for entry in result["Plugins"] if entry["Name"].casefold() == "androidfileserver"]
        self.assertEqual(afs, [{"Name": "AndroidFileServer", "Enabled": False}])
        self.assertEqual([entry for entry in result["Plugins"] if entry not in afs], project["Plugins"])
        self.assertEqual(stage.public_project(stage.public_project(raw)), stage.public_project(raw))

    def test_public_project_disables_an_explicit_file_server_without_removing_gameplay_plugins(self):
        project = self.descriptor(rodin=False)
        project["Plugins"].append({"Name": "AndroidFileServer", "Enabled": True})
        result = json.loads(stage.public_project(json.dumps(project).encode()))
        self.assertEqual(result["Plugins"][:-1], project["Plugins"][:-1])
        self.assertEqual(result["Plugins"][-1], {"Name": "AndroidFileServer", "Enabled": False})
        project["Plugins"].append({"Name": "androidfileserver", "Enabled": False})
        with self.assertRaisesRegex(ValueError, "File Server"):
            stage.public_project(json.dumps(project).encode())

    def descriptor(self, *, rodin=True, editor_only=True):
        project = {
            "FileVersion": 3, "EngineAssociation": "5.8",
            "Modules": [{"Name": "PaxGame", "Type": "Runtime", "LoadingPhase": "Default"}],
            "Plugins": [{"Name": "Niagara", "Enabled": True},
                        {"Name": "GameInput", "Enabled": True, "PlatformAllowList": ["Win64"]}],
        }
        if rodin:
            plugin = {"Name": "Rodin", "Enabled": True, "PlatformAllowList": ["Win64"]}
            if editor_only:
                plugin["TargetAllowList"] = ["Editor"]
            project["Plugins"].append(plugin)
        return project

    def prepare_fixture(self, root, descriptor, apply):
        source = root / "source"
        source.mkdir(exist_ok=True)
        raw = (json.dumps(descriptor, indent="\t") + "\n").encode("utf-8")
        (source / "PaxAeterna.uproject").write_bytes(raw)
        audit = source / stage.AUDIT_FILE
        audit.parent.mkdir(parents=True, exist_ok=True)
        audit.write_bytes(b"fixture audit input")
        destination = root / ("applied" if apply else "preview")
        # Asset admission has separate real-file tests; isolate only the
        # project-descriptor transformation and its copy/hash boundary here.
        with patch.object(stage, "inventory", return_value=(["PaxAeterna.uproject", stage.AUDIT_FILE], {})), \
                patch.object(stage, "public_runtime_audit", return_value=(b"fixture public audit", [])), \
                patch.object(stage, "required_fallback_files", return_value=()):
            report = stage.prepare(source, destination, apply)
        return source, destination, raw, report

    def test_public_copy_omits_editor_rodin_and_binds_sanitized_project_hash(self):
        with TemporaryDirectory() as directory:
            root = Path(directory).resolve()
            project = self.descriptor()
            source, preview, original, planned = self.prepare_fixture(root, project, False)
            self.assertFalse(preview.exists())
            source, destination, original, actual = self.prepare_fixture(root, project, True)
            copied = (destination / "PaxAeterna.uproject").read_bytes()
            expected = {**project, "Plugins": [*project["Plugins"][:-1], {"Name": "AndroidFileServer", "Enabled": False}]}
            self.assertEqual(json.loads(copied), expected)
            self.assertEqual((source / "PaxAeterna.uproject").read_bytes(), original)
            self.assertEqual(actual["files"]["PaxAeterna.uproject"],
                             {"bytes": len(copied), "sha256": stage.digest(copied)})
            self.assertEqual(planned["files"], actual["files"])

    def test_public_stage_does_not_silently_remove_a_runtime_rodin_dependency(self):
        with TemporaryDirectory() as directory:
            root = Path(directory).resolve()
            with self.assertRaisesRegex(ValueError, "Rodin.*Editor"):
                self.prepare_fixture(root, self.descriptor(editor_only=False), True)
            self.assertFalse((root / "applied").exists())

    def test_project_without_rodin_retains_its_exact_existing_bytes(self):
        with TemporaryDirectory() as directory:
            project = self.descriptor(rodin=False)
            project["Plugins"].append({"Name": "AndroidFileServer", "Enabled": False})
            _, destination, original, _ = self.prepare_fixture(Path(directory).resolve(), project, True)
            self.assertEqual((destination / "PaxAeterna.uproject").read_bytes(), original)


if __name__ == "__main__":
    unittest.main()
