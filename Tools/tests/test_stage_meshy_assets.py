"""Exact original Meshy admission and symmetric original cooked-inventory proof."""
from copy import deepcopy
import hashlib
import json
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch
from zipfile import ZipFile

sys.path.insert(0, str(Path(__file__).parents[1] / "ci"))
import stage_public_project as stage
import publish_paired_release as publish
import verify_public_cook as cook


class PublicMeshyTests(unittest.TestCase):
    def test_command_profile_is_opt_in_and_requires_exact_packages(self):
        old = {*stage.MESHY_RUNTIME_FILES, *stage.MESHY_SOURCE_FILES}
        new = {*stage.COMMAND_MESHY_RUNTIME_FILES, *stage.COMMAND_MESHY_SOURCE_FILES}
        self.assertEqual(len(stage.COMMAND_MESHY_RUNTIME_FILES), 15)
        self.assertIn("Content/Pax/Meshy/CommandShips/SM_MeshyCommand_Terran.uasset", new)
        self.assertIn("Content/Pax/Meshy/CommandShips/Textures/T_MeshyCommand_Organic_ORM.uasset", new)
        self.assertEqual(set(stage.required_meshy_files(old)), set(stage.MESHY_RUNTIME_FILES))
        with self.assertRaisesRegex(ValueError, "Meshy"):
            stage.required_meshy_files(old | new)
        self.assertEqual(len(stage.required_meshy_files(old | new, stage.COMMAND_MESHY_PROFILE)), 55)
        for unexpected in (
            (old | new) - {stage.COMMAND_MESHY_RUNTIME_FILES[0]},
            old | new | {"Content/Pax/Meshy/CommandShips/SM_LocalOnly.uasset"},
            old | new | {"Content/Pax/MESHY/COMMANDSHIPS/SM_LocalOnly.uasset"},
        ):
            with self.assertRaisesRegex(ValueError, "Meshy"):
                stage.required_meshy_files(unexpected, stage.COMMAND_MESHY_PROFILE)

    def test_facilities_require_both_supplemental_batches_and_exact_packages(self):
        commands = {*stage.MESHY_RUNTIME_FILES, *stage.MESHY_SOURCE_FILES,
                    *stage.COMMAND_MESHY_RUNTIME_FILES, *stage.COMMAND_MESHY_SOURCE_FILES}
        facilities = {*stage.FACILITY_MESHY_RUNTIME_FILES, *stage.FACILITY_MESHY_SOURCE_FILES}
        self.assertIn("Content/Pax/Meshy/Facilities/SM_MeshyFacility_PlanetYard.uasset", facilities)
        combined = commands | facilities
        self.assertEqual(len(stage.required_meshy_files(combined, stage.FACILITY_MESHY_PROFILE)), 70)
        with self.assertRaisesRegex(ValueError, "Meshy"):
            stage.required_meshy_files(combined, stage.COMMAND_MESHY_PROFILE)
        for broken in (
            combined - {stage.FACILITY_MESHY_RUNTIME_FILES[0]},
            combined - {stage.COMMAND_MESHY_ATTRIBUTION},
            combined | {"Content/Pax/Meshy/FACILITIES/SM_NotApproved.uasset"},
        ):
            with self.assertRaisesRegex(ValueError, "Meshy"):
                stage.required_meshy_files(broken, stage.FACILITY_MESHY_PROFILE)

    def test_traffic_profile_requires_all_ninety_packages_and_five_release_inputs(self):
        legacy = {*stage.MESHY_RUNTIME_FILES, *stage.MESHY_SOURCE_FILES,
                  *stage.COMMAND_MESHY_RUNTIME_FILES, *stage.COMMAND_MESHY_SOURCE_FILES,
                  *stage.FACILITY_MESHY_RUNTIME_FILES, *stage.FACILITY_MESHY_SOURCE_FILES}
        runtime = stage.TRAFFIC_MESHY_RUNTIME_FILES
        evidence = stage.TRAFFIC_MESHY_SOURCE_FILES
        self.assertEqual(len(set(runtime)), 20)
        self.assertEqual(len(set(evidence)), 5)
        self.assertIn("Content/Pax/Meshy/TrafficAndArks/SM_MeshyTraffic_ISSCargoShuttle.uasset", runtime)
        self.assertIn("Content/Pax/Meshy/TrafficAndArks/Textures/T_MeshyArk_Organic_ORM.uasset", runtime)
        self.assertEqual(len(stage.required_meshy_files(legacy, stage.FACILITY_MESHY_PROFILE)), 70)
        admitted = legacy | {*runtime, *evidence}
        self.assertEqual(len(stage.required_meshy_files(admitted, stage.TRAFFIC_MESHY_PROFILE)), 90)
        with self.assertRaisesRegex(ValueError, "Meshy"):
            stage.required_meshy_files(admitted, stage.FACILITY_MESHY_PROFILE)
        for invalid in (
            admitted - {runtime[0]}, admitted - {evidence[0]}, admitted - {evidence[-1]},
            admitted - {stage.FACILITY_MESHY_RUNTIME_FILES[0]},
            admitted | {"Content/Pax/MESHY/TRAFFICANDARKS/SM_Unapproved.uasset"},
            admitted | {stage.TRAFFIC_MESHY_SOURCE + "source/terran-colony-ark.glb"},
            admitted | {stage.TRAFFIC_MESHY_SOURCE + "prepared-terran-colony-ark-r3/unreal-import-receipt.json"},
        ):
            with self.subTest(invalid=sorted(invalid - admitted) or sorted(admitted - invalid)):
                with self.assertRaisesRegex(ValueError, "Meshy"):
                    stage.required_meshy_files(invalid, stage.TRAFFIC_MESHY_PROFILE)

    def test_traffic_ark_repair_proof_only_accepts_the_measured_lod0_correction(self):
        def report(count, angle=0., nonunit=0, lod=0):
            return {"lod": lod, "positions_indices_uv_identical": True,
                    "old_invalid_referenced_corners": count, "new_invalid_referenced_corners": nonunit,
                    "max_valid_normal_drift_degrees": angle, "triangles": [9992, 4492, 1192][lod]}

        for role, expected in (("terran-colony-ark", 2), ("organic-colony-ark", 4)):
            raw = [report(expected, .79), report(0, lod=1), report(0, lod=2)]
            stage.traffic_meshy_validate_normal_repair(role, raw, [9992, 4492, 1192])
            for detail in (
                [report(0), *raw[1:]], [report(expected, 1.01), *raw[1:]],
                [report(expected, nonunit=1), *raw[1:]], [raw[0], report(1, lod=1), raw[2]],
                [{**raw[0], "positions_indices_uv_identical": False}, *raw[1:]],
                [{**raw[0], "triangles": 9991}, *raw[1:]],
            ):
                with self.subTest(role=role, detail=detail):
                    with self.assertRaisesRegex(ValueError, "Meshy.*repair"):
                        stage.traffic_meshy_validate_normal_repair(role, detail, [9992, 4492, 1192])

    def test_cruisers_profile_requires_120_packages_with_one_selected_receipt_per_role(self):
        older = {*stage.MESHY_RUNTIME_FILES, *stage.MESHY_SOURCE_FILES,
                 *stage.COMMAND_MESHY_RUNTIME_FILES, *stage.COMMAND_MESHY_SOURCE_FILES,
                 *stage.FACILITY_MESHY_RUNTIME_FILES, *stage.FACILITY_MESHY_SOURCE_FILES,
                 *stage.TRAFFIC_MESHY_RUNTIME_FILES, *stage.TRAFFIC_MESHY_SOURCE_FILES}
        new_inputs = {stage.CRUISERS_MESHY_ATTRIBUTION, stage.CRUISERS_MESHY_SELECTION,
                      stage.CRUISERS_MESHY_IMPORT_CONTRACT, stage.DEVICE_PROFILE_CONFIG,
                      stage.STUDIO_AUDIO_SOURCE, *stage.STUDIO_AUDIO_WITH_TITLE_FILES,
                      *stage.CRUISERS_MESHY_RUNTIME_FILES}
        roles = {role for role, _, _ in stage.CRUISERS_MESHY_ROLES}
        self.assertEqual(len(roles), 6)
        self.assertEqual(len(set(stage.CRUISERS_MESHY_RUNTIME_FILES)), 30)
        selected = {role: "r1" if role.startswith(("organic-", "crystalline-")) else "r3" for role in roles}
        receipts = {role: stage.cruisers_meshy_receipt_path(role, revision) for role, revision in selected.items()}
        all_files = older | new_inputs | set(receipts.values())
        self.assertEqual(len(stage.required_meshy_files(older, stage.TRAFFIC_MESHY_PROFILE)), 90)
        self.assertEqual(len(stage.required_meshy_files(all_files, stage.CRUISERS_MESHY_PROFILE)), 120)
        with self.assertRaisesRegex(ValueError, "Meshy"):
            stage.required_meshy_files(all_files, stage.TRAFFIC_MESHY_PROFILE)
        role = "terran-line-cruiser"
        for broken in (all_files - {receipts[role]}, all_files - {stage.DEVICE_PROFILE_CONFIG},
                       all_files - {stage.STUDIO_AUDIO_WITH_TITLE_FILES[-1]},
                       all_files | {stage.cruisers_meshy_receipt_path(role, "r2")},
                       all_files | {stage.CRUISERS_MESHY_SOURCE + "source/iss-raid-cutlass.glb"},
                       all_files | {stage.CRUISERS_MESHY_ROOT + "SM_Unapproved.uasset"}):
            with self.assertRaisesRegex(ValueError, "Meshy"):
                stage.required_meshy_files(broken, stage.CRUISERS_MESHY_PROFILE)
        with self.assertRaisesRegex(ValueError, "Meshy"):
            stage.cruisers_meshy_receipt_path(role, "../r1")

    def test_five_model_profile_accepts_only_r7_receipts_and_excludes_factory_packages(self):
        previous = {*stage.MESHY_RUNTIME_FILES, *stage.MESHY_SOURCE_FILES,
                    *stage.COMMAND_MESHY_RUNTIME_FILES, *stage.COMMAND_MESHY_SOURCE_FILES,
                    *stage.FACILITY_MESHY_RUNTIME_FILES, *stage.FACILITY_MESHY_SOURCE_FILES,
                    *stage.TRAFFIC_MESHY_RUNTIME_FILES, *stage.TRAFFIC_MESHY_SOURCE_FILES}
        selected = {*stage.CRUISERS_MESHY_NO_FACTORY_RUNTIME_FILES, *stage.CRUISERS_MESHY_NO_FACTORY_FIXED_SOURCE_FILES,
                    stage.DEVICE_PROFILE_CONFIG, stage.STUDIO_AUDIO_SOURCE, *stage.STUDIO_AUDIO_WITH_TITLE_FILES,
                    *(stage.cruisers_meshy_receipt_path(role, "r7") for role, _, _ in stage.CRUISERS_MESHY_NO_FACTORY_ROLES)}
        files = previous | selected
        self.assertEqual(len(stage.required_meshy_files(files, stage.CRUISERS_MESHY_NO_FACTORY_PROFILE)), 115)
        with self.assertRaisesRegex(ValueError, "title raid VFX"):
            stage.required_fallback_files(files, stage.CRUISERS_MESHY_NO_FACTORY_PROFILE)
        with_vfx = files | set(stage.TITLE_RAID_VFX_FILES)
        self.assertTrue(set(stage.TITLE_RAID_VFX_FILES).issubset(
            stage.required_fallback_files(with_vfx, stage.CRUISERS_MESHY_NO_FACTORY_PROFILE)))
        for invalid in (with_vfx - {stage.TITLE_RAID_VFX_FILES[0]},
                        with_vfx | {"Content/Pax/VFX/NS_Unapproved.uasset"}):
            with self.assertRaisesRegex(ValueError, "title raid VFX"):
                stage.required_fallback_files(invalid, stage.CRUISERS_MESHY_NO_FACTORY_PROFILE)
        cutlass = stage.cruisers_meshy_receipt_path("iss-raid-cutlass", "r7")
        for invalid in (files - {cutlass},
                        files - {cutlass} | {stage.cruisers_meshy_receipt_path("iss-raid-cutlass", "r3")},
                        files | {stage.cruisers_meshy_receipt_path("planetary-factory-hall", "r9")},
                        files | set(stage.CRUISERS_MESHY_FACTORY_RUNTIME_FILES)):
            with self.assertRaisesRegex(ValueError, "Meshy"):
                stage.required_meshy_files(invalid, stage.CRUISERS_MESHY_NO_FACTORY_PROFILE)
        with self.assertRaisesRegex(ValueError, "Meshy"):
            stage.required_meshy_files(files, stage.CRUISERS_MESHY_PROFILE)

    def test_traffic_profile_adds_exact_shipping_load_probes_to_the_public_audit(self):
        original = Path(__file__).parents[2].joinpath(stage.AUDIT_FILE).read_bytes()
        paths = {entry[1].rsplit(".", 1)[0] for entry in stage.AUDIT_ENTRY.finditer(original.decode("utf-8-sig"))}
        allowed = {"Content/" + path.removeprefix("/Game/") + ".uasset" for path in paths if path.startswith("/Game/")}
        legacy, excluded = stage.public_runtime_audit(original, allowed)
        traffic = set(stage.TRAFFIC_MESHY_RUNTIME_FILES)
        same, same_exclusions = stage.public_runtime_audit(original, allowed | traffic, stage.FACILITY_MESHY_PROFILE)
        self.assertEqual((same, same_exclusions), (legacy, excluded))
        current, exclusions = stage.public_runtime_audit(original, allowed | traffic, stage.TRAFFIC_MESHY_PROFILE)
        self.assertEqual(exclusions, excluded)
        self.assertEqual(len(exclusions), 97)
        self.assertNotEqual(current.splitlines()[1], legacy.splitlines()[1])
        new_lines = set(current.decode().splitlines()) - set(legacy.decode().splitlines())
        probes = {line.strip() for line in new_lines if 'EAuditKind::' in line}
        expected = set()
        for path in traffic:
            package = "/Game/" + path.removeprefix("Content/").removesuffix(".uasset")
            leaf = package.rsplit("/", 1)[1]
            shape = ("Mesh,3,0,0" if leaf.startswith("SM_") else "Material,0,0,0"
                     if leaf.startswith("M_") else "Texture,0,2048,2048")
            expected.add(f'{{TEXT("{package}.{leaf}"),EAuditKind::{shape}}},')
        self.assertEqual(probes, expected)
        self.assertEqual(len(probes), 20)
        ordered = [line.strip() for line in current.decode().splitlines() if 'EAuditKind::' in line]
        self.assertIn(stage.digest(("\n".join(ordered) + "\n").encode()), current.splitlines()[1].decode())
        with self.assertRaisesRegex(ValueError, "Meshy.*audit"):
            stage.public_runtime_audit(original, allowed | (traffic - {min(traffic)}), stage.TRAFFIC_MESHY_PROFILE)

    def test_cruisers_profile_adds_only_six_meshes_six_materials_and_platform_sized_textures(self):
        original = Path(__file__).parents[2].joinpath(stage.AUDIT_FILE).read_bytes()
        paths = {entry[1].rsplit(".", 1)[0] for entry in stage.AUDIT_ENTRY.finditer(original.decode("utf-8-sig"))}
        allowed = {"Content/" + path.removeprefix("/Game/") + ".uasset" for path in paths if path.startswith("/Game/")}
        allowed.update(stage.TRAFFIC_MESHY_RUNTIME_FILES)
        older, excluded = stage.public_runtime_audit(original, allowed, stage.TRAFFIC_MESHY_PROFILE)
        current, current_excluded = stage.public_runtime_audit(
            original, allowed | set(stage.CRUISERS_MESHY_RUNTIME_FILES), stage.CRUISERS_MESHY_PROFILE)
        added = set(current.decode().splitlines()) - set(older.decode().splitlines())
        self.assertEqual(current_excluded, excluded)
        self.assertIn("#define PAX_PUBLIC_AUDIT_CRUISERS_AND_RAID 1", added)
        self.assertIn(b"#if PLATFORM_ANDROID\nstatic constexpr int32 CruiserTextureSide=2048;\n"
                      b"#else\nstatic constexpr int32 CruiserTextureSide=4096;\n#endif", current)
        probes = {line.strip() for line in added if "EAuditKind::" in line}
        expected = set()
        for path in stage.CRUISERS_MESHY_RUNTIME_FILES:
            package = "/Game/" + path.removeprefix("Content/").removesuffix(".uasset")
            leaf = package.rsplit("/", 1)[1]
            shape = ("Mesh,3,0,0" if leaf.startswith("SM_") else "Material,0,0,0"
                     if leaf.startswith("M_") else "Texture,0,CruiserTextureSide,CruiserTextureSide")
            expected.add(f'{{TEXT("{package}.{leaf}"),EAuditKind::{shape}}},')
        self.assertEqual(len(probes), 30)
        self.assertEqual(probes, expected)
        with self.assertRaisesRegex(ValueError, "Meshy cruisers and raid.*audit"):
            stage.public_runtime_audit(original, allowed, stage.CRUISERS_MESHY_PROFILE)

    def test_five_model_audit_diff_is_only_factory_rows_and_profile_marker(self):
        original = Path(__file__).parents[2].joinpath(stage.AUDIT_FILE).read_bytes()
        paths = {entry[1].rsplit(".", 1)[0] for entry in stage.AUDIT_ENTRY.finditer(original.decode("utf-8-sig"))}
        allowed = {"Content/" + path.removeprefix("/Game/") + ".uasset" for path in paths if path.startswith("/Game/")}
        allowed.update(stage.TRAFFIC_MESHY_RUNTIME_FILES)
        five, exclusions = stage.public_runtime_audit(original, allowed | set(stage.CRUISERS_MESHY_NO_FACTORY_RUNTIME_FILES),
                                                     stage.CRUISERS_MESHY_NO_FACTORY_PROFILE)
        full, full_exclusions = stage.public_runtime_audit(original, allowed | set(stage.CRUISERS_MESHY_RUNTIME_FILES),
                                                          stage.CRUISERS_MESHY_PROFILE)
        five_entries = {line for line in five.splitlines() if b"/CruisersAndRaid/" in line}
        full_entries = {line for line in full.splitlines() if b"/CruisersAndRaid/" in line}
        self.assertEqual(len(five_entries), 25)
        self.assertEqual(len(full_entries), 30)
        self.assertEqual(len(full_entries - five_entries), 5)
        self.assertTrue(all(b"MeshyFacility_FactoryHall" in entry for entry in full_entries - five_entries))
        self.assertIn(b"#define PAX_PUBLIC_AUDIT_CRUISERS_AND_RAID_NO_FACTORY 1", five)
        self.assertNotIn(b"PAX_PUBLIC_AUDIT_CRUISERS_AND_RAID_NO_FACTORY", full)
        self.assertEqual(exclusions, full_exclusions)

    def test_cruisers_project01_policy_requires_both_limits_without_an_android_override(self):
        windows = "[GlobalDefaults DeviceProfile]\n+TextureLODGroups=(Group=TEXTUREGROUP_Project01,MinLODSize=1,MaxLODSize=4096,LODBias=0)\n"
        android = "[Android DeviceProfile]\n+TextureLODGroups=(Group=TEXTUREGROUP_Project01,MinLODSize=1,MaxLODSize=2048,LODBias=0)\n"
        stage.cruisers_meshy_device_profiles((windows + android).encode())
        unsupported = android.replace("[Android DeviceProfile]", "[Android_High DeviceProfile]")
        unrelated = android.replace("Project01", "World")
        stage.cruisers_meshy_device_profiles((windows + android + unrelated).encode())
        for content in (windows, android, windows + android.replace("2048", "4096"), windows + android + unsupported,
                        windows + android.replace("LODBias=0", "LODBias=0,LODBias=1")):
            with self.subTest(content=content), self.assertRaisesRegex(ValueError, "Meshy Project01"):
                stage.cruisers_meshy_device_profiles(content.encode())

    def test_cruisers_release_needs_all_four_credits_and_cannot_replace_072(self):
        with TemporaryDirectory() as directory:
            archive = Path(directory) / "game.zip"
            inputs = {"meshyRuntimeProfile": stage.CRUISERS_MESHY_PROFILE, "files": {}}
            metadata = {"meshyRuntimeProfile": stage.CRUISERS_MESHY_PROFILE}
            notices = publish.supplemental_meshy_notices(stage.CRUISERS_MESHY_PROFILE)
            self.assertEqual(notices[:-1], publish.supplemental_meshy_notices(stage.TRAFFIC_MESHY_PROFILE))
            self.assertEqual(notices[-1][2], "CREDITS-MESHY-CRUISERS-AND-RAID.txt")
            with ZipFile(archive, "w") as zip_file:
                for source, key, name, label in notices:
                    credit = f"Meshy {label} attribution".encode()
                    metadata[key] = stage.digest(credit)
                    inputs["files"][source] = {"sha256": metadata[key]}
                    zip_file.writestr(name, credit)
            metadata["assetNotice"] = "\n\n".join(f"Meshy {label} attribution" for _, _, _, label in notices)
            with self.assertRaisesRegex(ValueError, "later than 0.7.2"):
                publish.check_command_meshy_release("0.7.2", inputs, metadata, archive)
            publish.check_command_meshy_release("0.7.3", inputs, metadata, archive)
            del metadata["cruisersAndRaidAttributionSha256"]
            with self.assertRaisesRegex(ValueError, "sealed Meshy cruisers and raid attribution"):
                publish.check_command_meshy_release("0.7.3", inputs, metadata, archive)

    def test_command_release_requires_future_version_and_exact_zip_notice(self):
        notice = b"Meshy command ship attribution\r\n"
        sha = hashlib.sha256(notice).hexdigest()
        inputs = {"meshyRuntimeProfile": stage.COMMAND_MESHY_PROFILE,
                  "files": {stage.COMMAND_MESHY_ATTRIBUTION: {"sha256": sha}}}
        metadata = {"meshyRuntimeProfile": stage.COMMAND_MESHY_PROFILE, "commandShipAttributionSha256": sha,
                    "assetNotice": "Additional credits\n\nMeshy command ship attribution"}
        with TemporaryDirectory() as directory:
            archive_path = Path(directory) / "pair.zip"
            with ZipFile(archive_path, "w") as archive:
                archive.writestr(publish.COMMAND_MESHY_CREDITS, notice)
            publish.check_command_meshy_release("0.7.0", inputs, metadata, archive_path)
            publish.check_command_meshy_release("0.7.0", {"files": {}}, {}, archive_path)
            for version in ("0.6.8", "0.6.9"):
                with self.assertRaisesRegex(ValueError, "later than 0.6.9"):
                    publish.check_command_meshy_release(version, inputs, metadata, archive_path)
            with self.assertRaisesRegex(ValueError, "metadata"):
                publish.check_command_meshy_release("0.7.0", inputs, {}, archive_path)
            with self.assertRaisesRegex(ValueError, "metadata"):
                publish.check_command_meshy_release("0.7.0", {"files": {}}, metadata, archive_path)
            with self.assertRaisesRegex(ValueError, "notes"):
                publish.check_command_meshy_release("0.7.0", inputs, {**metadata, "assetNotice": "wrong"}, archive_path)
            with ZipFile(archive_path, "w") as archive:
                archive.writestr(publish.COMMAND_MESHY_CREDITS, b"changed")
            with self.assertRaisesRegex(ValueError, "attribution"):
                publish.check_command_meshy_release("0.7.0", inputs, metadata, archive_path)

    def test_facility_release_requires_both_notices_bound_to_one_manifest(self):
        command = b"Meshy command attribution\r\n"
        facility = b"Meshy facility attribution\n"
        command_sha, facility_sha = stage.digest(command), stage.digest(facility)
        inputs = {"meshyRuntimeProfile": stage.FACILITY_MESHY_PROFILE, "files": {
            stage.COMMAND_MESHY_ATTRIBUTION: {"sha256": command_sha},
            stage.FACILITY_MESHY_ATTRIBUTION: {"sha256": facility_sha},
        }}
        metadata = {"meshyRuntimeProfile": stage.FACILITY_MESHY_PROFILE,
                    "commandShipAttributionSha256": command_sha, "facilityAttributionSha256": facility_sha,
                    "assetNotice": "Meshy command attribution\n\nMeshy facility attribution"}
        with TemporaryDirectory() as directory:
            archive_path = Path(directory) / "pair.zip"
            with ZipFile(archive_path, "w") as archive:
                archive.writestr(publish.COMMAND_MESHY_CREDITS, command)
            with self.assertRaisesRegex(ValueError, "facility attribution"):
                publish.check_command_meshy_release("0.7.0", inputs, metadata, archive_path)
            with ZipFile(archive_path, "a") as archive:
                archive.writestr(publish.FACILITY_MESHY_CREDITS, facility)
            publish.check_command_meshy_release("0.7.0", inputs, metadata, archive_path)
            with self.assertRaisesRegex(ValueError, "later than 0.6.9"):
                publish.check_command_meshy_release("0.6.9", inputs, metadata, archive_path)
            with self.assertRaisesRegex(ValueError, "metadata"):
                publish.check_command_meshy_release("0.7.0", inputs,
                    {**metadata, "meshyRuntimeProfile": stage.COMMAND_MESHY_PROFILE}, archive_path)
            with self.assertRaisesRegex(ValueError, "facility attribution"):
                publish.check_command_meshy_release("0.7.0", inputs,
                    {**metadata, "facilityAttributionSha256": command_sha}, archive_path)
            with self.assertRaisesRegex(ValueError, "facility attribution"):
                publish.check_command_meshy_release("0.7.0", inputs,
                    {**metadata, "assetNotice": command.decode()}, archive_path)

    def test_exact_eight_models_have_forty_packages_and_legacy_stages_stay_unchanged(self):
        files = getattr(stage, "MESHY_RUNTIME_FILES", ())
        self.assertEqual(len(files), 40)
        self.assertEqual(len(set(files)), 40)
        self.assertIn("Content/Pax/Generated/Meshy/SystemAssets_20261127/Meshes/SM_System_GasGiant_Meshy01.uasset", files)
        self.assertIn("Content/Pax/Generated/Meshy/VisualOverhaul_20261127/Meshes/SM_MeshyFragment_Organic.uasset", files)
        self.assertEqual(stage.required_meshy_files({}), ())
        self.assertEqual(stage.required_fallback_files({}), stage.REQUIRED_FALLBACKS)
        with self.assertRaisesRegex(ValueError, "Meshy"):
            stage.required_meshy_files(files)

    def test_verified_import_hashes_and_exact_attribution_are_required(self):
        self.assertTrue(hasattr(stage, "meshy_input_files"), "Meshy admission is missing")
        with TemporaryDirectory() as directory:
            root = Path(directory).resolve()
            source = {}
            for group in stage.MESHY_GROUPS:
                role, namespace, stem, prepared = group
                source[role] = {"sourceGlbSha256": "a" * 64, "preparationSha256": "b" * 64}
                packages = []
                for name in stage.meshy_group_files(group):
                    path = root / name
                    path.parent.mkdir(parents=True, exist_ok=True)
                    data = name.encode("ascii")
                    path.write_bytes(data)
                    packages.append({"package": "/Game/" + name.removeprefix("Content/").removesuffix(".uasset"),
                                     "sha256": stage.digest(data)})
                receipt = root / prepared / "unreal-import-receipt.json"
                receipt.parent.mkdir(parents=True, exist_ok=True)
                receipt.write_bytes(stage.encode_json({"role": role, "source_glb_sha256": "a" * 64,
                                                       "preparation_sha256": "b" * 64, "packages": packages}))
            notice = root / stage.MESHY_ATTRIBUTION
            notice.parent.mkdir(parents=True, exist_ok=True)
            notice.write_text(Path(__file__).parents[2].joinpath(stage.MESHY_ATTRIBUTION).read_text(encoding="utf-8"), encoding="utf-8")
            with patch.object(stage, "meshy_original_inputs", return_value=source):
                files, proof = stage.meshy_input_files(root)
                self.assertEqual(len(files), 49)
                self.assertEqual(proof, source)
                self.assertEqual(set(stage.required_meshy_files(files)), set(stage.MESHY_RUNTIME_FILES))
                target = root / stage.MESHY_RUNTIME_FILES[0]
                original = target.read_bytes()
                target.write_bytes(original + b"changed")
                with self.assertRaisesRegex(ValueError, "Meshy package changed"):
                    stage.meshy_input_files(root)
                target.write_bytes(original)
                extra = target.with_name("SM_NotApproved.uasset")
                extra.write_bytes(b"extra")
                with self.assertRaisesRegex(ValueError, "Meshy.*roster"):
                    stage.meshy_input_files(root)

    def test_both_platforms_need_every_meshy_package_in_original_inventory_and_exact_count(self):
        self.assertTrue(hasattr(stage, "MESHY_RUNTIME_FILES"), "Meshy cook profile is missing")
        for profile in (None, *stage.PUBLIC_MESHY_PROFILES):
            with self.subTest(profile=profile):
                self.check_original_platform_inventories(profile)

    def test_current_debris_is_required_in_both_platform_inventories(self):
        for profile in (None, *stage.PUBLIC_MESHY_PROFILES):
            with self.subTest(profile=profile):
                self.check_original_platform_inventories(profile, debris=True)

    def add_debris_proof(self, inputs):
        proof = inputs.setdefault("meshyOriginalSourceProof", {group[0]: {} for group in stage.MESHY_GROUPS})
        for index, (role, _, _, prepared) in enumerate(stage.DEBRIS_GROUPS, 1):
            receipt = prepared + "/unreal-import-receipt.json"
            inputs["files"][receipt] = {"sha256": "d" * 64}
            proof[role] = {"inputKind": "original-text-to-3d", "assetUse": "faction-combat-debris",
                "geometryTaskId": f"deba1111-2222-3333-4444-{index:012x}",
                "textureTaskId": f"deba2222-2222-3333-4444-{index:012x}",
                "nativeImportReceipt": receipt, "nativeImportSha256": "d" * 64,
                **{key: "e" * 64 for key in ("geometryPromptSha256", "texturePromptSha256",
                                            "sourceGlbSha256", "preparationSha256")}}

    def check_original_platform_inventories(self, profile, debris=False):
        with TemporaryDirectory() as directory:
            root = Path(directory)
            windows, android = root / "game.zip", root / "game.apk"
            with ZipFile(windows, "w") as archive:
                archive.writestr("game.txt", b"windows")
            with ZipFile(android, "w") as archive:
                archive.writestr("AndroidManifest.xml", b"manifest")
                archive.writestr("lib/arm64-v8a/libUnreal.so", b"runtime")
            audio = [f"Content/Pax/UserAssets/20261117/Audio/Interface/S_{n}.uasset" for n in range(173)]
            files = {*stage.REQUIRED_FALLBACKS, *stage.MESHY_RUNTIME_FILES, *stage.MESHY_SOURCE_FILES, *audio}
            cruisers = profile in stage.CRUISERS_MESHY_PROFILES
            omit_factory = profile == stage.CRUISERS_MESHY_NO_FACTORY_PROFILE
            smart_factory = profile == stage.CRUISERS_MESHY_SMART_FACTORY_PROFILE
            five_source = omit_factory or smart_factory
            cruiser_roles = stage.CRUISERS_MESHY_NO_FACTORY_ROLES if five_source else stage.CRUISERS_MESHY_ROLES
            facilities = profile in (stage.FACILITY_MESHY_PROFILE, stage.TRAFFIC_MESHY_PROFILE, *stage.CRUISERS_MESHY_PROFILES)
            traffic = profile == stage.TRAFFIC_MESHY_PROFILE or cruisers
            if profile:
                files.update((*stage.COMMAND_MESHY_RUNTIME_FILES, *stage.COMMAND_MESHY_SOURCE_FILES))
            if facilities:
                files.update((*stage.FACILITY_MESHY_RUNTIME_FILES, *stage.FACILITY_MESHY_SOURCE_FILES))
            if traffic:
                files.update((*stage.TRAFFIC_MESHY_RUNTIME_FILES, *stage.TRAFFIC_MESHY_SOURCE_FILES))
            selected = {role: "r7" if five_source else "r3" if role in stage.CRUISERS_MESHY_R3_LIMITS else "r1"
                        for role, _, _ in cruiser_roles}
            if cruisers:
                runtime = stage.CRUISERS_MESHY_NO_FACTORY_RUNTIME_FILES if omit_factory else stage.CRUISERS_MESHY_RUNTIME_FILES
                fixed = stage.CRUISERS_MESHY_NO_FACTORY_FIXED_SOURCE_FILES if five_source else stage.CRUISERS_MESHY_FIXED_SOURCE_FILES
                files.update((*runtime, *fixed,
                              stage.DEVICE_PROFILE_CONFIG, stage.STUDIO_AUDIO_SOURCE, *stage.STUDIO_AUDIO_WITH_TITLE_FILES,
                              *(stage.cruisers_meshy_receipt_path(role, rev) for role, rev in selected.items())))
            if smart_factory:
                visual_proof = stage.SMART_FACTORY_MESHY_SOURCE + "review/public-visual-acceptance-r3.json"
                files.update((*stage.SMART_FACTORY_MESHY_FIXED_SOURCE_FILES, visual_proof))
            if profile in stage.TITLE_RAID_VFX_MESHY_PROFILES:
                files.update(stage.TITLE_RAID_VFX_FILES)
            if debris:
                files.update((*stage.DEBRIS_RUNTIME_FILES, *stage.DEBRIS_SOURCE_FILES))
            debris_profile = stage.DEBRIS_PROFILE if debris else None
            meshy = stage.required_meshy_files(files, profile, debris_profile)
            inputs = {"schema": 1, "profile": "pax-aeterna-public", "staged": True,
                      "files": dict.fromkeys(files), "excludedUnlicensedFiles": dict.fromkeys(range(97)),
                      "requiredFallbackFiles": stage.required_fallback_files(files, profile, meshy_debris_profile=debris_profile),
                      "requiredMeshyFiles": meshy}
            if debris:
                inputs["meshyDebrisProfile"] = debris_profile
            if cruisers:
                inputs["requiredStudioAudioFiles"] = list(stage.STUDIO_AUDIO_WITH_TITLE_FILES)
                inputs["files"][stage.CRUISERS_MESHY_IMPORT_CONTRACT] = {"sha256": "c" * 64}
            if profile:
                inputs["meshyRuntimeProfile"] = profile
                proof = {group[0]: {} for group in stage.MESHY_GROUPS}
                roles = [(stage.COMMAND_MESHY_SOURCE, role, catalog_id) for role, _, catalog_id in stage.COMMAND_MESHY_ROLES]
                if facilities:
                    roles.extend((stage.FACILITY_MESHY_SOURCE, role, catalog_id) for role, _, catalog_id in stage.FACILITY_MESHY_ROLES)
                if traffic:
                    roles.extend((stage.TRAFFIC_MESHY_SOURCE, role, catalog_id) for role, _, catalog_id in stage.TRAFFIC_MESHY_ROLES)
                if cruisers:
                    roles.extend((stage.CRUISERS_MESHY_SOURCE, role, catalog_id) for role, _, catalog_id in cruiser_roles)
                if smart_factory:
                    roles.append((stage.SMART_FACTORY_MESHY_SOURCE, "planetary-factory-hall", 2039))
                for index, (source, role, catalog_id) in enumerate(roles, 1):
                    record = (stage.cruisers_meshy_receipt_path(role, selected[role]) if source == stage.CRUISERS_MESHY_SOURCE
                              else stage.SMART_FACTORY_MESHY_NATIVE_RECEIPT if source == stage.SMART_FACTORY_MESHY_SOURCE
                              else f"{source}prepared-{role}/unreal-import-receipt.json")
                    inputs["files"][record] = {"sha256": "a" * 64}
                    proof[role] = {"inputKind": "original-text-to-3d", "catalogId": catalog_id,
                        "geometryTaskId": f"a11ce111-2222-3333-4444-{index:012x}",
                        "textureTaskId": f"a11ce222-2222-3333-4444-{index:012x}",
                        **dict.fromkeys(("geometryPromptSha256", "texturePromptSha256", "sourceGlbSha256",
                                         "preparationSha256", "nativeImportSha256"), "a" * 64)}
                    if source == stage.TRAFFIC_MESHY_SOURCE:
                        proof[role]["assetUse"] = "title-docking" if catalog_id is None else "colony-hull"
                        proof[role]["preparationRevision"] = "r3" if role in {"terran-colony-ark", "organic-colony-ark"} else "original"
                    if source == stage.CRUISERS_MESHY_SOURCE:
                        proof[role].update(preparationRevision=selected[role], runtimeImportContractSha256="c" * 64,
                                           assetUse=stage.CRUISERS_MESHY_USE[stage.cruisers_meshy_kind(role, catalog_id)])
                    if source == stage.SMART_FACTORY_MESHY_SOURCE:
                        inputs["files"][visual_proof] = {"sha256": "d" * 64}
                        proof[role].update(preparationRevision="r3", assetUse="planetary-factory",
                            nativeImportReceipt=record, visualProof=visual_proof, visualProofSha256="d" * 64)
                inputs["meshyOriginalSourceProof"] = proof
                if debris:
                    self.add_debris_proof(inputs)
                broken = deepcopy(inputs)
                broken["meshyOriginalSourceProof"]["terran-command"]["nativeImportSha256"] = "b" * 64
                with self.assertRaisesRegex(ValueError, "sealed Meshy command ship source proof"):
                    cook.required_meshy_assets(broken)
                if facilities:
                    broken = deepcopy(inputs)
                    broken["meshyOriginalSourceProof"]["planet-yard"]["catalogId"] = 2030
                    with self.assertRaisesRegex(ValueError, "sealed Meshy facility source proof"):
                        cook.required_meshy_assets(broken)
                if traffic:
                    broken = deepcopy(inputs)
                    del broken["meshyOriginalSourceProof"]["title-iss-cargo-shuttle"]["catalogId"]
                    with self.assertRaisesRegex(ValueError, "sealed Meshy traffic and ark source proof"):
                        cook.required_meshy_assets(broken)
                    for role, field, invalid in (
                        ("terran-colony-ark", "preparationRevision", "original"),
                        ("crystalline-colony-ark", "preparationRevision", "r3"),
                        ("title-iss-cargo-shuttle", "assetUse", "colony-hull"),
                    ):
                        broken = deepcopy(inputs)
                        broken["meshyOriginalSourceProof"][role][field] = invalid
                        with self.subTest(role=role), self.assertRaisesRegex(ValueError, "use or preparation"):
                            cook.required_meshy_assets(broken)
                if cruisers:
                    for field, update in (("preparationRevision", "r2"), ("runtimeImportContractSha256", "b" * 64),
                                          ("assetUse", "colony-hull")):
                        broken = deepcopy(inputs)
                        broken["meshyOriginalSourceProof"]["terran-line-cruiser"][field] = update
                        with self.subTest(field=field), self.assertRaisesRegex(ValueError, "Invalid sealed Meshy cruisers and raid"):
                            cook.required_meshy_assets(broken)
            if debris:
                self.add_debris_proof(inputs)
            inputs_path = root / "PublicBuildInputs.json"
            inputs_path.write_bytes(stage.encode_json(inputs))
            paths = sorted(name for name in files if name.startswith("Content/"))
            required = len(inputs["requiredFallbackFiles"])
            audit = {"schema": 1, "publicInputsSha256": publish.file_hash(inputs_path)}
            for platform, artifact in (("windows", windows), ("android", android)):
                listing = root / f"{platform}.csv"
                listing.write_text("Filename,Offset,Size\n" + "".join(f"../../../PaxAeterna/{name},0,1\n" for name in paths), encoding="utf-8")
                audit[platform] = {"artifact": artifact.name, "sha256": publish.file_hash(artifact),
                                   "containers": [{"archivePath": "outer/content.pak", "sha256": "f" * 64,
                                                   "listing": listing.name, "listingSha256": publish.file_hash(listing),
                                                   "inventoryRows": len(paths)}], "verifiedProjectPackages": len(paths),
                                   "verifiedFallbackPackages": required, "verifiedKenneyAudioPackages": 173,
                                   "verifiedMeshyPackages": len(meshy)}
                if cruisers:
                    audit[platform]["verifiedStudioAudioPackages"] = len(stage.STUDIO_AUDIO_WITH_TITLE_FILES)
                if smart_factory:
                    audit[platform]["verifiedTitleRaidVfxPackages"] = 5
            audit_path = root / "PublicCookVerification.json"
            sealed = {artifact.name: publish.seal(artifact) for artifact in (windows, android)}
            audit_path.write_bytes(stage.encode_json(audit))
            publish.check_cook_proof(inputs_path, audit_path, windows, android, sealed)
            for platform in ("windows", "android"):
                with self.subTest(platform=platform):
                    broken = deepcopy(audit)
                    broken[platform]["verifiedMeshyPackages"] = len(meshy) - 1
                    audit_path.write_bytes(stage.encode_json(broken))
                    with self.assertRaisesRegex(ValueError, "counts"):
                        publish.check_cook_proof(inputs_path, audit_path, windows, android, sealed)
                    listing = root / f"{platform}.csv"
                    original = listing.read_text(encoding="utf-8")
                    absent = {None: stage.MESHY_RUNTIME_FILES[0],
                              stage.COMMAND_MESHY_PROFILE: stage.COMMAND_MESHY_RUNTIME_FILES[0],
                              stage.FACILITY_MESHY_PROFILE: stage.FACILITY_MESHY_RUNTIME_FILES[0],
                              stage.TRAFFIC_MESHY_PROFILE: stage.TRAFFIC_MESHY_RUNTIME_FILES[0],
                              stage.CRUISERS_MESHY_NO_FACTORY_PROFILE: stage.CRUISERS_MESHY_NO_FACTORY_RUNTIME_FILES[0],
                              stage.CRUISERS_MESHY_SMART_FACTORY_PROFILE: stage.CRUISERS_MESHY_FACTORY_RUNTIME_FILES[0],
                              stage.CRUISERS_MESHY_PROFILE: stage.CRUISERS_MESHY_RUNTIME_FILES[0]}[profile]
                    listing.write_text(original.replace(f"../../../PaxAeterna/{absent},0,1\n", ""), encoding="utf-8")
                    broken = deepcopy(audit)
                    broken[platform]["containers"][0].update(listingSha256=publish.file_hash(listing), inventoryRows=len(paths)-1)
                    broken[platform]["verifiedProjectPackages"] -= 1
                    audit_path.write_bytes(stage.encode_json(broken))
                    with self.assertRaisesRegex(ValueError, "inventories"):
                        publish.check_cook_proof(inputs_path, audit_path, windows, android, sealed)
                    listing.write_text(original, encoding="utf-8")
                    if profile in stage.TITLE_RAID_VFX_MESHY_PROFILES:
                        missing_vfx = stage.TITLE_RAID_VFX_FILES[-1]
                        listing.write_text(original.replace(f"../../../PaxAeterna/{missing_vfx},0,1\n", ""), encoding="utf-8")
                        incomplete = deepcopy(audit)
                        incomplete[platform]["containers"][0].update(
                            listingSha256=publish.file_hash(listing), inventoryRows=len(paths)-1)
                        incomplete[platform]["verifiedProjectPackages"] -= 1
                        audit_path.write_bytes(stage.encode_json(incomplete))
                        with self.assertRaisesRegex(ValueError, "title raid VFX" if smart_factory else "inventories"):
                            publish.check_cook_proof(inputs_path, audit_path, windows, android, sealed)
                        listing.write_text(original, encoding="utf-8")
                    if debris:
                        missing = stage.DEBRIS_RUNTIME_FILES[0]
                        listing.write_text(original.replace(f"../../../PaxAeterna/{missing},0,1\n", ""), encoding="utf-8")
                        incomplete = deepcopy(audit)
                        incomplete[platform]["containers"][0].update(
                            listingSha256=publish.file_hash(listing), inventoryRows=len(paths)-1)
                        incomplete[platform]["verifiedProjectPackages"] -= 1
                        audit_path.write_bytes(stage.encode_json(incomplete))
                        with self.assertRaisesRegex(ValueError, "inventories"):
                            publish.check_cook_proof(inputs_path, audit_path, windows, android, sealed)
                        listing.write_text(original, encoding="utf-8")
                    if omit_factory:
                        factory = stage.CRUISERS_MESHY_FACTORY_RUNTIME_FILES[0]
                        listing.write_text(original + f"../../../PaxAeterna/{factory},0,1\n", encoding="utf-8")
                        unexpected = deepcopy(audit)
                        unexpected[platform]["containers"][0].update(listingSha256=publish.file_hash(listing), inventoryRows=len(paths)+1)
                        unexpected[platform]["verifiedProjectPackages"] += 1
                        audit_path.write_bytes(stage.encode_json(unexpected))
                        with self.assertRaisesRegex(ValueError, "inventories"):
                            publish.check_cook_proof(inputs_path, audit_path, windows, android, sealed)
                        listing.write_text(original, encoding="utf-8")


if __name__ == "__main__":
    unittest.main()
