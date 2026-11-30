"""The Windows archive preserves the exact cooked files and sealed credits."""

from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import unittest
from zipfile import ZipFile

sys.path.insert(0, str(Path(__file__).parents[1] / "ci"))
import archive_windows_release as archive
import stage_public_project as stage


class WindowsReleaseArchiveTests(unittest.TestCase):
    def setUp(self):
        temp = TemporaryDirectory()
        self.addCleanup(temp.cleanup)
        self.root = Path(temp.name).resolve()
        self.candidate = self.root / "candidate"
        self.cooked = self.root / "UAT" / "Windows"
        self.output = self.root / "evidence"
        self.version = "0.7.0"
        self.shipping = self.write(self.cooked, archive.WINDOWS_BINARY, b"MZShipping")
        self.write(self.cooked, "PaxAeterna.exe", b"MZBootstrap")
        self.write(self.cooked, "PaxAeterna/Content/Paks/PaxAeterna-Windows.pak", b"cooked")
        sources = {
            "Config/DefaultGame.ini": b"[Settings]\nProjectVersion=0.7.0\n",
            "PaxAeterna.uproject": b'{"Plugins":[]}',
            "Assets/Title/NASA20261125/CREDITS.txt": b"NASA",
            "Assets/Survival/LICENSE.txt": b"Survival",
            stage.MESHY_ATTRIBUTION: b"Original Meshy",
            stage.COMMAND_MESHY_ATTRIBUTION: b"Command Meshy",
            stage.FACILITY_MESHY_ATTRIBUTION: b"Facility Meshy",
        }
        self.files = {}
        for name, data in sources.items():
            self.write(self.candidate, name, data)
            self.files[name] = {"bytes": len(data), "sha256": stage.digest(data)}
        mesh_files = (*stage.MESHY_RUNTIME_FILES, *stage.COMMAND_MESHY_RUNTIME_FILES,
                      *stage.FACILITY_MESHY_RUNTIME_FILES)
        self.files.update({name: {} for name in (*mesh_files, *stage.MESHY_SOURCE_FILES,
            *stage.COMMAND_MESHY_SOURCE_FILES, *stage.FACILITY_MESHY_SOURCE_FILES) if name not in self.files})
        mesh_proof = {group[0]: {} for group in stage.MESHY_GROUPS}
        for source, roles in ((stage.COMMAND_MESHY_SOURCE, stage.COMMAND_MESHY_ROLES),
                              (stage.FACILITY_MESHY_SOURCE, stage.FACILITY_MESHY_ROLES)):
            for role, _, catalog_id in roles:
                receipt = f"{source}prepared-{role}/unreal-import-receipt.json"
                self.files[receipt] = {"sha256": "a" * 64}
                mesh_proof[role] = {"inputKind": "original-text-to-3d", "catalogId": catalog_id,
                    "geometryTaskId": f"12345678-1111-1111-1111-{catalog_id:012x}",
                    "textureTaskId": f"12345678-2222-2222-2222-{catalog_id:012x}",
                    **dict.fromkeys(("geometryPromptSha256", "texturePromptSha256", "sourceGlbSha256",
                                     "preparationSha256", "nativeImportSha256"), "a" * 64)}
        self.manifest = self.write(self.candidate, "PublicBuildInputs.json", stage.encode_json({
            "schema": 1, "profile": "pax-aeterna-public", "staged": True, "files": self.files,
            "meshyRuntimeProfile": stage.FACILITY_MESHY_PROFILE, "requiredMeshyFiles": mesh_files,
            "meshyOriginalSourceProof": mesh_proof,
        }))
        self.build = self.write(self.root, "WindowsBuild.json", stage.encode_json({
            "layout": str(self.cooked), "inputsSha256": archive.file_digest(self.manifest),
            "executableSha256": archive.file_digest(self.shipping),
        }))

    def write(self, root, name, data):
        path = root / name
        path.parent.mkdir(parents=True, exist_ok=True)
        path.write_bytes(data)
        return path

    def create_release(self, version=None):
        return archive.create_release(version or self.version, self.manifest, self.build, self.output)

    def test_exact_zip_and_extracted_shipping(self):
        result = self.create_release()
        self.assertTrue(result["archiveCrcVerified"])
        self.assertEqual(result["releaseVersion"], self.version)
        self.assertEqual(result["publicInputsSha256"], archive.file_digest(self.manifest))
        self.assertEqual(result["shippingExecutableSha256"], archive.file_digest(self.shipping))
        expected_credits = {"CREDITS-MESHY.txt": b"Original Meshy",
                            "CREDITS-MESHY-COMMAND-SHIPS.txt": b"Command Meshy",
                            "CREDITS-MESHY-FACILITIES.txt": b"Facility Meshy"}
        with ZipFile(self.output / "release-files/PaxAeterna-0.7.0-Windows.zip") as inner:
            self.assertIsNone(inner.testzip())
            for name, data in expected_credits.items():
                self.assertEqual(inner.read(name), data)
                self.assertEqual(result["releaseNoticesSha256"][name], stage.digest(data))
        self.assertEqual((self.output / "verified-zip-layout" / archive.WINDOWS_BINARY).read_bytes(),
                         self.shipping.read_bytes())
        with self.assertRaisesRegex(ValueError, "Already exists|fresh"):
            self.create_release()

    def test_traffic_release_includes_each_sealed_notice_and_requires_new_version(self):
        source = "Assets/Generated/Meshy/20261128-traffic-and-arks/ATTRIBUTION.txt"
        data = b"Traffic and arks Meshy attribution"
        member = "CREDITS-MESHY-TRAFFIC-AND-ARKS.txt"
        self.write(self.candidate, source, data)
        self.files[source] = {"bytes": len(data), "sha256": stage.digest(data)}
        inputs = {"meshyRuntimeProfile": "traffic-and-arks-v1", "files": self.files}
        notices = archive.release_notices(self.candidate, inputs, True)
        self.assertEqual(notices[member], data)
        self.assertEqual(notices["CREDITS-MESHY-COMMAND-SHIPS.txt"], b"Command Meshy")
        self.assertEqual(notices["CREDITS-MESHY-FACILITIES.txt"], b"Facility Meshy")

        from publish_paired_release import check_command_meshy_release

        path = self.root / "traffic-candidate.zip"
        with ZipFile(path, "w") as bundle:
            for name, credit in notices.items():
                bundle.writestr(name, credit)
        metadata = {
            "meshyRuntimeProfile": "traffic-and-arks-v1",
            "commandShipAttributionSha256": self.files[stage.COMMAND_MESHY_ATTRIBUTION]["sha256"],
            "facilityAttributionSha256": self.files[stage.FACILITY_MESHY_ATTRIBUTION]["sha256"],
            "trafficAndArksAttributionSha256": self.files[source]["sha256"],
            "assetNotice": "\n\n".join(credit.decode("utf-8") for credit in notices.values()),
        }
        check_command_meshy_release("0.7.2", inputs, metadata, path)
        with self.assertRaisesRegex(ValueError, "later than 0.7.1"):
            check_command_meshy_release("0.7.1", inputs, metadata, path)
        with self.assertRaisesRegex(ValueError, "sealed Meshy traffic and ark attribution"):
            check_command_meshy_release("0.7.2", inputs, {**metadata, "trafficAndArksAttributionSha256": "0" * 64}, path)
        with self.assertRaisesRegex(ValueError, "metadata and notes must include"):
            check_command_meshy_release("0.7.2", inputs, {**metadata, "assetNotice": "Command Meshy\n\nFacility Meshy"}, path)

    def test_smart_factory_release_carries_its_own_sealed_credit(self):
        from publish_paired_release import check_command_meshy_release

        profile = "cruisers-and-raid-smart-factory-v1"
        factory = "Assets/Generated/Meshy/20261128-factory-smart-topology/ATTRIBUTION.txt"
        sources = (
            (stage.COMMAND_MESHY_ATTRIBUTION, "commandShipAttributionSha256"),
            (stage.FACILITY_MESHY_ATTRIBUTION, "facilityAttributionSha256"),
            (stage.TRAFFIC_MESHY_ATTRIBUTION, "trafficAndArksAttributionSha256"),
            (stage.CRUISERS_MESHY_ATTRIBUTION, "cruisersAndRaidAttributionSha256"),
            (factory, "smartFactoryAttributionSha256"),
        )
        credits = {}
        metadata = {"meshyRuntimeProfile": profile}
        for path, key in sources:
            credit = f"Attribution for {key}".encode("utf-8")
            self.write(self.candidate, path, credit)
            self.files[path] = {"bytes": len(credit), "sha256": stage.digest(credit)}
            credits[path] = credit
            metadata[key] = stage.digest(credit)
        metadata["assetNotice"] = "\n\n".join(credit.decode("utf-8") for credit in credits.values())
        inputs = {"meshyRuntimeProfile": profile, "files": self.files}
        notices = archive.release_notices(self.candidate, inputs, True)
        self.assertEqual(notices["CREDITS-MESHY-SMART-FACTORY.txt"], credits[factory])
        path = self.root / "smart-factory-candidate.zip"
        with ZipFile(path, "w") as bundle:
            for name, credit in notices.items():
                bundle.writestr(name, credit)
        check_command_meshy_release("0.7.4", inputs, metadata, path)
        with self.assertRaisesRegex(ValueError, "later than 0.7.3"):
            check_command_meshy_release("0.7.3", inputs, metadata, path)
        with self.assertRaisesRegex(ValueError, "sealed Meshy smart factory attribution"):
            check_command_meshy_release(
                "0.7.4", inputs, {**metadata, "smartFactoryAttributionSha256": "0" * 64}, path,
            )

    def test_stale_inputs_version_or_binary_fail_before_output(self):
        with self.assertRaisesRegex(ValueError, "version"):
            self.create_release("0.7.1")
        facility = self.candidate / stage.FACILITY_MESHY_ATTRIBUTION
        facility.write_bytes(b"changed")
        with self.assertRaisesRegex(ValueError, "changed"):
            self.create_release()
        facility.write_bytes(b"Facility Meshy")
        self.shipping.write_bytes(b"MZchanged")
        with self.assertRaisesRegex(ValueError, "Shipping executable"):
            self.create_release()
        self.assertFalse(self.output.exists())

    def test_unsafe_paths_are_rejected(self):
        for names in (["../escape"], ["a//b"], ["a\u0000b"], ["dir/CON.txt"], ["a."],
                      ["a/b", "A/B"], ["a", "A/b"], ["dir/B", "Dir/c"]):
            with self.subTest(names=names), self.assertRaises(ValueError):
                archive.validate_paths(names)
