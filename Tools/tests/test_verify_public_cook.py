"""Archive layout checks for public Windows and Android distribution files."""

from copy import deepcopy
from io import BytesIO
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch
import warnings
from zipfile import ZipFile

sys.path.insert(0, str(Path(__file__).parents[1] / "ci"))
from stage_public_project import (
    CRUISERS_MESHY_PROFILE, CRUISERS_MESHY_ROOT, CRUISERS_MESHY_SOURCE,
    OCEAN_WORLD_FILES, OCEAN_WORLD_SOURCE, REQUIRED_FALLBACKS, STUDIO_AUDIO_FILES,
    STUDIO_AUDIO_WITH_TITLE_FILES, required_fallback_files,
)
from verify_public_cook import input_containers, inspect_csv, project_package, required_studio_audio
import stage_public_project as stage
import verify_public_cook as cook


def write_members(archive, members):
    for name, data in members:
        archive.writestr(name, data)


class PublicCookArchiveTests(unittest.TestCase):
    def setUp(self):
        scratch = TemporaryDirectory()
        self.addCleanup(scratch.cleanup)
        self.directory = Path(scratch.name)

    def create_archive(self, platform, members, embedded=()):
        artifact = self.directory / ("game.apk" if platform == "Android" else "game.zip")
        with ZipFile(artifact, "w") as archive:
            if platform == "Android":
                archive.writestr("lib/arm64-v8a/libUnreal.so", b"runtime")
            write_members(archive, members)
            if embedded:
                buffer = BytesIO()
                with ZipFile(buffer, "w") as obb:
                    write_members(obb, embedded)
                archive.writestr("assets/main.obb.png", buffer.getvalue())
        return artifact

    def test_apk_case_distinct_resource_names_are_allowed(self):
        artifact = self.create_archive(
            "Android", [("res/Bl.xml", b"a"), ("res/bL.xml", b"b")],
            embedded=[("Content/Paks/game.pak", b"cooked")],
        )
        containers = input_containers(artifact, "Android", self.directory / "examined")
        self.assertEqual([path.name for path in containers], ["game.pak"])
        self.assertEqual(containers[0].read_bytes(), b"cooked")
        self.assertFalse((self.directory / "examined/outer/res").exists())

    def test_apk_exact_resource_duplicate_is_rejected(self):
        with warnings.catch_warnings():
            warnings.simplefilter("ignore", UserWarning)
            artifact = self.create_archive("Android", [("res/Bl.xml", b"a"), ("res/Bl.xml", b"b")])
        with self.assertRaisesRegex(ValueError, "Duplicate archive member"):
            input_containers(artifact, "Android", self.directory / "examined")

    def test_case_collision_is_rejected_for_windows_and_obb(self):
        pairs = [("Content/Paks/Game.pak", b"a"), ("Content/Paks/game.pak", b"b")]
        for platform in ("Windows", "Android"):
            with self.subTest(platform=platform):
                artifact = (self.create_archive(platform, pairs) if platform == "Windows"
                            else self.create_archive(platform, [], embedded=pairs))
                with self.assertRaisesRegex(ValueError, "Duplicate archive member"):
                    input_containers(artifact, platform, self.directory / platform)

    def test_apk_extracted_container_names_must_be_unique_on_windows(self):
        artifact = self.create_archive("Android", [("res/Game.pak", b"a"), ("res/game.pak", b"b")])
        with self.assertRaisesRegex(ValueError, "Duplicate archive member"):
            input_containers(artifact, "Android", self.directory / "examined")

    def test_command_ship_raw_source_is_never_a_public_archive_member(self):
        for platform in ("Windows", "Android"):
            with self.subTest(platform=platform):
                source = [("Assets/Generated/Meshy/20261127-command-ships/requests.json", b"raw ledger")]
                artifact = self.create_archive(platform, source if platform == "Windows" else [],
                                               embedded=source if platform == "Android" else [])
                with self.assertRaisesRegex(ValueError, "Local-only file"):
                    input_containers(artifact, platform, self.directory / platform)
        listing = self.directory / "local-source.csv"
        listing.write_text("Filename,Offset,Size\n../../../PaxAeterna/terran-command.glb,0,1\n", encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "Local Meshy command ship source"):
            inspect_csv(listing, ".pak")

    def test_facility_raw_source_is_never_a_public_archive_member(self):
        for platform in ("Windows", "Android"):
            with self.subTest(platform=platform):
                source = [("Assets/Generated/Meshy/20261127-building-facilities/pbr-tasks.json", b"raw ledger")]
                artifact = self.create_archive(platform, source if platform == "Windows" else [],
                                               embedded=source if platform == "Android" else [])
                with self.assertRaisesRegex(ValueError, "Local-only file"):
                    input_containers(artifact, platform, self.directory / platform)
        listing = self.directory / "local-source.csv"
        listing.write_text("Filename,Offset,Size\n../../../PaxAeterna/planet-yard.glb,0,1\n", encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "Local Meshy facility source"):
            inspect_csv(listing, ".pak")

    def test_traffic_and_arks_authoring_files_are_rejected_in_all_archive_layers(self):
        sources = (
            "Assets/Generated/Meshy/20261128-traffic-and-arks/generation-plan.json",
            "source/TERRAN-COLONY-ARK.GLB",
            "FBX/SM_MeshyArk_Organic_LOD0.fbx",
            "SM_MeshyTraffic_ISSCargoShuttle.blend",
            "SM_MeshyArk_Terran-before-lod0-normal-repair.uasset",
        )
        for index, source in enumerate(sources):
            for platform, layer in (("Windows", "outer"), ("Android", "outer"), ("Android", "embedded")):
                with self.subTest(source=source, platform=platform, layer=layer):
                    members = [(source, b"asset authoring data")]
                    artifact = self.create_archive(platform, members if layer == "outer" else [],
                                                   embedded=members if layer == "embedded" else [])
                    with self.assertRaisesRegex(ValueError, "Local-only file"):
                        input_containers(artifact, platform, self.directory / f"{index}-{platform}-{layer}")
            listing = self.directory / f"traffic-source-{index}.csv"
            listing.write_text(f"Filename,Offset,Size\n../../../PaxAeterna/{source},0,1\n", encoding="utf-8")
            with self.subTest(source=source, layer="cooked inventory"):
                with self.assertRaisesRegex(ValueError, "Local Meshy traffic and ark source"):
                    inspect_csv(listing, ".pak")

    def test_traffic_runtime_packages_must_not_be_loose_archive_members(self):
        member = ("PaxAeterna/Content/Pax/Meshy/TrafficAndArks/SM_MeshyArk_Terran.uasset", b"native source")
        for platform in ("Windows", "Android"):
            with self.subTest(platform=platform):
                artifact = self.create_archive(platform, [member] if platform == "Windows" else [],
                                               embedded=[member] if platform == "Android" else [])
                with self.assertRaisesRegex(ValueError, "Local-only file"):
                    input_containers(artifact, platform, self.directory / platform)
        listing = self.directory / "cooked-traffic.csv"
        listing.write_text(f"Filename,Offset,Size\n../../../{member[0]},0,1\n", encoding="utf-8")
        self.assertEqual(inspect_csv(listing, ".pak")[1], 1)

    def test_cruisers_runtime_members_require_a_container_and_authoring_files_are_always_rejected(self):
        native = f"PaxAeterna/{CRUISERS_MESHY_ROOT}SM_MeshyRaidCutlass.uasset"
        members = (native, CRUISERS_MESHY_SOURCE + "public-release-selection.json", "external/ISS-RAID-CUTLASS.GLB",
                   "art/SM_MeshyCruiser_Terran_LOD2.fbx", "draft/SM_MeshyFacility_FactoryHall.blend",
                   "art/T_MeshyTurret_Kinetic_ORM.png")
        for n, name in enumerate(members):
            for platform, embedded in (("Windows", False), ("Android", False), ("Android", True)):
                with self.subTest(name=name, platform=platform, embedded=embedded):
                    pair = [(name, b"private authoring asset")]
                    archive = self.create_archive(platform, [] if embedded else pair, pair if embedded else [])
                    with self.assertRaisesRegex(ValueError, "Local-only file"):
                        input_containers(archive, platform, self.directory / f"{n}-{platform}-{embedded}")
            listing = self.directory / f"{n}.csv"
            listing.write_text(f"Filename,Offset,Size\n../../../{name},0,1\n", encoding="utf-8")
            if name == native:
                self.assertEqual(inspect_csv(listing, ".pak")[1], 1)
            else:
                with self.assertRaisesRegex(ValueError, "Local Meshy cruisers and raid source"):
                    inspect_csv(listing, ".pak")

    def test_smart_factory_authoring_and_visual_proof_stay_out_of_game_archives(self):
        name = "Assets/Generated/Meshy/20261128-factory-smart-topology/visual-acceptance.json"
        raw = [(name, b"local review evidence")]
        for platform, embed in (("Windows", False), ("Android", False), ("Android", True)):
            with self.subTest(platform=platform, embedded=embed):
                archive = self.create_archive(platform, [] if embed else raw, raw if embed else [])
                with self.assertRaisesRegex(ValueError, "Local-only file"):
                    input_containers(archive, platform, self.directory / f"smart-{platform}-{embed}")
        listing = self.directory / "smart-factory-source.csv"
        listing.write_text(f"Filename,Offset,Size\n../../../{name},0,1\n", encoding="utf-8")
        with self.assertRaisesRegex(ValueError, "Local Meshy cruisers and raid source"):
            inspect_csv(listing, ".pak")

    def test_smart_factory_cooked_inventory_binds_its_separate_native_and_visual_proofs(self):
        profile = "cruisers-and-raid-smart-factory-v1"
        source = "Assets/Generated/Meshy/20261128-factory-smart-topology/"
        native = source + "prepared-r3/unreal-import-receipt.json"
        visual = source + "prepared-r3/visual-acceptance.json"
        factory_packages = stage.CRUISERS_MESHY_FACTORY_RUNTIME_FILES
        evidence = {group[0]: {} for group in stage.MESHY_GROUPS}
        files = {stage.CRUISERS_MESHY_IMPORT_CONTRACT: {"sha256": "c" * 64}}
        inputs = {
            "meshyRuntimeProfile": profile,
            "requiredMeshyFiles": list(factory_packages),
            "meshyOriginalSourceProof": evidence,
            "files": files,
        }

        def add_proof(role, catalog, path, **extra):
            files[path] = {"sha256": "a" * 64}
            evidence[role] = {
                "inputKind": "original-text-to-3d", "catalogId": catalog,
                "geometryTaskId": "11111111-2222-3333-4444-555555555555",
                "textureTaskId": "22222222-3333-4444-5555-666666666666",
                **dict.fromkeys(("geometryPromptSha256", "texturePromptSha256", "sourceGlbSha256",
                                 "preparationSha256", "nativeImportSha256"), "a" * 64),
                **extra,
            }

        for source_root, roles in ((stage.COMMAND_MESHY_SOURCE, stage.COMMAND_MESHY_ROLES),
                                   (stage.FACILITY_MESHY_SOURCE, stage.FACILITY_MESHY_ROLES)):
            for role, _, catalog in roles:
                add_proof(role, catalog, f"{source_root}prepared-{role}/unreal-import-receipt.json")
        for role, _, catalog in stage.TRAFFIC_MESHY_ROLES:
            add_proof(role, catalog, f"{stage.TRAFFIC_MESHY_SOURCE}prepared-{role}/unreal-import-receipt.json",
                      assetUse="title-docking" if catalog is None else "colony-hull",
                      preparationRevision="r3" if role in {"terran-colony-ark", "organic-colony-ark"} else "original")
        for role, _, catalog in stage.CRUISERS_MESHY_NO_FACTORY_ROLES:
            usage = stage.CRUISERS_MESHY_USE[stage.cruisers_meshy_kind(role, catalog)]
            add_proof(role, catalog, stage.cruisers_meshy_receipt_path(role, "r7"), assetUse=usage,
                      preparationRevision="r7", runtimeImportContractSha256="c" * 64)
        add_proof("planetary-factory-hall", 2039, native, assetUse="planetary-factory",
                  preparationRevision="r3", nativeImportReceipt=native,
                  visualProof=visual, visualProofSha256="b" * 64)
        files[visual] = {"sha256": "b" * 64}

        with patch.object(cook, "required_meshy_files", return_value=factory_packages):
            self.assertEqual(cook.required_meshy_assets(inputs), {project_package(name) for name in factory_packages})
            for field, wrong in (
                ("nativeImportReceipt", stage.cruisers_meshy_receipt_path("planetary-factory-hall", "r9")),
                ("visualProof", source + "../visual-acceptance.json"),
                ("visualProofSha256", "d" * 64),
                ("preparationRevision", "r9"),
                ("assetUse", "orbital-facility"),
            ):
                broken = deepcopy(inputs)
                broken["meshyOriginalSourceProof"]["planetary-factory-hall"][field] = wrong
                with self.subTest(field=field), self.assertRaisesRegex(ValueError, "sealed Meshy smart factory"):
                    cook.required_meshy_assets(broken)

    def test_smart_factory_publisher_requires_title_effects_in_the_original_inventory(self):
        from publish_paired_release import check_platform_proof, file_hash

        effect_files = stage.TITLE_RAID_VFX_FILES
        expected = {project_package(path) for path in effect_files}
        listing = self.directory / "title-vfx.csv"
        artifact = self.directory / "game.zip"
        sealed = {"sha256": "a" * 64}
        proof = {
            "artifact": artifact.name,
            "sha256": sealed["sha256"],
            "verifiedFallbackPackages": 0,
            "verifiedKenneyAudioPackages": 0,
            "verifiedTitleRaidVfxPackages": len(effect_files),
        }

        def verify(paths):
            listing.write_text(
                "Filename,Offset,Size\n" + "".join(f"../../../PaxAeterna/{path},0,1\n" for path in paths),
                encoding="utf-8",
            )
            proof["verifiedProjectPackages"] = len(paths)
            proof["containers"] = [{
                "archivePath": "outer/content.pak", "sha256": "f" * 64,
                "listing": listing.name, "listingSha256": file_hash(listing), "inventoryRows": len(paths),
            }]
            check_platform_proof(
                artifact, sealed, proof, self.directory, expected, set(), set(), set(), title_raid=expected,
            )

        verify(effect_files)
        with self.assertRaisesRegex(ValueError, "lacks the title raid VFX"):
            verify(effect_files[1:])

    def test_iostore_bulk_rows_match_their_six_animation_packages(self):
        players = "Survival/Models/Players/"
        animations = [f"AN_Survival_{species}_{action}"
                      for species in ("Crystal", "Organic", "Terran") for action in ("Idle", "Move")]
        listing = self.directory / "Android_ETC2.csv"
        rows = ["Filename,PackageName,ChunkType"]
        for animation in animations:
            prefix = f"../../../PaxAeterna/Content/Pax/{players}{animation}"
            rows.append(f"{prefix}.uasset,,ExportBundleData")
            rows.append(f"{prefix}.m.ubulk,,MemoryMappedBulkData")
        listing.write_text("\n".join(rows), encoding="utf-8")
        names, count = inspect_csv(listing, ".utoc")
        self.assertEqual(count, 12)
        self.assertEqual({project_package(name) for name in names},
                         {f"{players}{animation}".casefold() for animation in animations})

    def test_bulk_alias_does_not_hide_an_unapproved_package_name(self):
        approved = "/Game/Pax/Survival/Models/Players/AN_Survival_Crystal_Idle"
        canonical = project_package(approved)
        self.assertEqual(project_package(f"{approved}.M.UBULK"), canonical)
        for suffix in (".m", ".m.uasset", ".m.uexp", ".m.m.ubulk"):
            with self.subTest(suffix=suffix):
                self.assertEqual(project_package(f"{approved}{suffix}"), f"{canonical}.m")
        unknown = project_package(f"{approved}_Unlisted.m.ubulk")
        self.assertEqual(unknown, f"{canonical}_unlisted")
        self.assertNotIn(unknown, {canonical})

    def test_authored_studio_inventory_is_complete_and_legacy_is_supported(self):
        self.assertEqual(required_studio_audio({"files": {}}), set())
        inputs = {"files": dict.fromkeys(STUDIO_AUDIO_FILES),
                  "requiredStudioAudioFiles": list(STUDIO_AUDIO_FILES)}
        self.assertEqual(len(required_studio_audio(inputs)), len(STUDIO_AUDIO_FILES))
        inputs["files"].pop(STUDIO_AUDIO_FILES[0])
        with self.assertRaisesRegex(ValueError, "incomplete or unapproved"):
            required_studio_audio(inputs)

    def test_original_ocean_worlds_are_required_as_a_complete_cook_roster(self):
        self.assertEqual(required_fallback_files({}), REQUIRED_FALLBACKS)
        files = {OCEAN_WORLD_SOURCE, *OCEAN_WORLD_FILES}
        self.assertEqual(set(required_fallback_files(files)), {*REQUIRED_FALLBACKS, *OCEAN_WORLD_FILES})
        files.remove(OCEAN_WORLD_FILES[-1])
        with self.assertRaisesRegex(ValueError, "ocean-world"):
            required_fallback_files(files)
        with self.assertRaisesRegex(ValueError, "ocean-world"):
            required_fallback_files(OCEAN_WORLD_FILES)

    def test_title_combat_audio_requires_all_three_new_packages(self):
        inputs = {"files": dict.fromkeys(STUDIO_AUDIO_WITH_TITLE_FILES),
                  "requiredStudioAudioFiles": list(STUDIO_AUDIO_WITH_TITLE_FILES)}
        self.assertEqual(len(required_studio_audio(inputs)), len(STUDIO_AUDIO_WITH_TITLE_FILES))
        missing = STUDIO_AUDIO_WITH_TITLE_FILES[-1]
        inputs["files"].pop(missing)
        inputs["requiredStudioAudioFiles"].remove(missing)
        with self.assertRaisesRegex(ValueError, "incomplete or unapproved"):
            required_studio_audio(inputs)
        with self.assertRaisesRegex(ValueError, "all authored title audio"):
            required_studio_audio({"meshyRuntimeProfile": CRUISERS_MESHY_PROFILE,
                                   "files": dict.fromkeys(STUDIO_AUDIO_FILES),
                                   "requiredStudioAudioFiles": list(STUDIO_AUDIO_FILES)})


if __name__ == "__main__":
    unittest.main()
