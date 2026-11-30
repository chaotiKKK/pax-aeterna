"""The next factory profile keeps the five shipped roles and admits one new source."""
import base64
from copy import deepcopy
import hashlib
import json
from pathlib import Path
import struct
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch

sys.path.insert(0, str(Path(__file__).parents[1] / "ci"))
import stage_public_project as stage

PROFILE = "cruisers-and-raid-smart-factory-v1"
SOURCE = "Assets/Generated/Meshy/20261128-factory-smart-topology/"
NATIVE = SOURCE + "prepared-r3/unreal-import-receipt.json"
VISUAL = SOURCE + "review/public-visual-acceptance-r3.json"
STEM = "MeshyFacility_FactoryHall"
MOUNT = "/Game/Pax/Meshy/CruisersAndRaid/"
PNG = base64.b64decode("iVBORw0KGgoAAAANSUhEUgAAAAEAAAABCAQAAAC1HAwCAAAAC0lEQVR42mP8/x8AAwMCAO+jhVQAAAAASUVORK5CYII=")


def sha(data):
    return hashlib.sha256(data).hexdigest()


def base_files():
    return {*stage.MESHY_RUNTIME_FILES, *stage.MESHY_SOURCE_FILES,
            *stage.COMMAND_MESHY_RUNTIME_FILES, *stage.COMMAND_MESHY_SOURCE_FILES,
            *stage.FACILITY_MESHY_RUNTIME_FILES, *stage.FACILITY_MESHY_SOURCE_FILES,
            *stage.TRAFFIC_MESHY_RUNTIME_FILES, *stage.TRAFFIC_MESHY_SOURCE_FILES,
            *stage.CRUISERS_MESHY_NO_FACTORY_RUNTIME_FILES, *stage.CRUISERS_MESHY_NO_FACTORY_FIXED_SOURCE_FILES,
            stage.DEVICE_PROFILE_CONFIG, stage.STUDIO_AUDIO_SOURCE, *stage.STUDIO_AUDIO_WITH_TITLE_FILES,
            *(stage.cruisers_meshy_receipt_path(role, "r7") for role, _, _ in stage.CRUISERS_MESHY_NO_FACTORY_ROLES)}


class SmartFactoryStagingTests(unittest.TestCase):
    def test_new_profile_admits_exact_factory_beside_five_r7_roles(self):
        files = base_files() | set(stage.CRUISERS_MESHY_FACTORY_RUNTIME_FILES) | {
            SOURCE + "ATTRIBUTION.txt", SOURCE + "public-release-selection.json", NATIVE, VISUAL}
        try:
            admitted = stage.required_meshy_files(files, PROFILE)
        except ValueError as error:
            self.fail(f"The complete new factory profile was rejected: {error}")
        self.assertEqual(len(admitted), 120)
        self.assertTrue(set(stage.CRUISERS_MESHY_FACTORY_RUNTIME_FILES).issubset(admitted))
        for broken in (files - {NATIVE}, files - {VISUAL}, files - {SOURCE + "ATTRIBUTION.txt"},
                       files | {SOURCE + "source/planetary-factory-hall.glb"},
                       files | {stage.cruisers_meshy_receipt_path("planetary-factory-hall", "r9")},
                       files - {stage.CRUISERS_MESHY_FACTORY_RUNTIME_FILES[0]}):
            with self.subTest(broken=sorted(files ^ broken)), self.assertRaises(ValueError):
                stage.required_meshy_files(broken, PROFILE)
        with self.assertRaises(ValueError):
            stage.required_meshy_files(files, stage.CRUISERS_MESHY_NO_FACTORY_PROFILE)

    def test_new_profile_requires_the_same_title_vfx_closure(self):
        files = base_files() | set(stage.CRUISERS_MESHY_FACTORY_RUNTIME_FILES) | set(stage.TITLE_RAID_VFX_FILES) | {
            SOURCE + "ATTRIBUTION.txt", SOURCE + "public-release-selection.json", NATIVE, VISUAL}
        try:
            required = set(stage.required_fallback_files(files, PROFILE))
        except ValueError as error:
            self.fail(f"The complete factory/VFX profile was rejected: {error}")
        self.assertTrue(set(stage.TITLE_RAID_VFX_FILES).issubset(required), "Factory admission must retain title break VFX")
        for broken in (files - {stage.TITLE_RAID_VFX_FILES[0]}, files | {"Content/Pax/VFX/NS_Unapproved.uasset"}):
            with self.subTest(broken=sorted(files ^ broken)), self.assertRaisesRegex(ValueError, "title raid VFX"):
                stage.required_fallback_files(broken, PROFILE)

    def test_new_profile_generates_six_role_audit_and_platform_texture_sizes(self):
        original = Path(__file__).parents[2].joinpath(stage.AUDIT_FILE).read_bytes()
        paths = {entry[1].rsplit(".", 1)[0] for entry in stage.AUDIT_ENTRY.finditer(original.decode("utf-8-sig"))}
        allowed = {"Content/" + path.removeprefix("/Game/") + ".uasset" for path in paths if path.startswith("/Game/")}
        allowed.update((*stage.TRAFFIC_MESHY_RUNTIME_FILES, *stage.CRUISERS_MESHY_RUNTIME_FILES))
        audit, _ = stage.public_runtime_audit(original, allowed, PROFILE)
        added = [line for line in audit.splitlines() if b"/CruisersAndRaid/" in line]
        self.assertEqual(len(added), 30, "The cooked audit must include the new five factory records")
        self.assertEqual(sum(b"FactoryHall" in row for row in added), 5)
        self.assertIn(b"#define PAX_PUBLIC_AUDIT_CRUISERS_AND_RAID 1", audit)
        self.assertNotIn(b"PAX_PUBLIC_AUDIT_CRUISERS_AND_RAID_NO_FACTORY", audit)
        self.assertIn(b"CruiserTextureSide=2048", audit)
        self.assertIn(b"CruiserTextureSide=4096", audit)

    def make_fixture(self, root):
        def put(relative, data):
            path = root / relative
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(data)
            return sha(data)

        def document(relative, value):
            return put(relative, stage.encode_json(value))

        source = struct.pack("<4sII", b"glTF", 2, 16) + b"test"
        source_sha = put(SOURCE + "source/planetary-factory-hall.glb", source)
        task, texture_task = "01a22124-aa66-762f-8e6b-9869202e4f21", "01a22127-19a8-77e0-871e-121739b8563b"
        document(SOURCE + "preview.json", {"schema": "pax-meshy-factory-smart-topology-preview-v1", "role": "planetary-factory-hall",
            "request": {"request_id": "fd3b8b26-2c2f-4dd1-b566-3e0e81c9e91e", "prompt": "Original factory prompt"},
            "receipt": {"task_type": "text-to-3d-preview", "task_id": task}})
        document(SOURCE + "refine.json", {"schema": "pax-meshy-factory-smart-topology-refine-v1", "role": "planetary-factory-hall",
            "request": {"request_id": "1bcd7a71-1c7f-49cd-89af-c9dc78e4f834", "preview_task_id": task, "texture_prompt": "Original PBR prompt"},
            "receipt": {"task_type": "text-to-3d-refine", "task_id": texture_task}})
        put(SOURCE + "ATTRIBUTION.txt", ("Meshy https://www.meshy.ai/ SeBBos chaotiKKK Game Studio\n"
            "https://creativecommons.org/licenses/by/4.0/\n"
            f"planetary-factory-hall | {task} | {texture_task} | source/planetary-factory-hall.glb | SHA-256 {source_sha}\n").encode())
        preparer_sha = put(SOURCE + "prepare_factory_r3.py", b"# reviewed fixture preparer\n")
        importer_sha = put(SOURCE + "import_factory.py", b"# reviewed fixture importer\n")
        helper_sha = put("Tools/unreal/Import/import_meshy_system_asset.py", b"# reviewed fixture helper\n")
        texture_sha = document(SOURCE + "prepared-r3/source-texture-receipt.json", {
            "schema": "pax-meshy-high-detail-textures-v1", "success": True, "source_glb_sha256": source_sha})
        files = {"source-texture-receipt.json": texture_sha}
        for lod in range(3):
            relative = f"FBX/SM_{STEM}_LOD{lod}.fbx"
            files[relative] = put(SOURCE + "prepared-r3/" + relative, f"fixture FBX {lod}".encode())
        textures = {}
        for kind in ("BaseColor", "Normal", "ORM"):
            for side, folder in ((4096, "Textures"), (2048, "Textures/mobile-2k")):
                relative = f"{folder}/T_{STEM}_{kind}.png"
                files[relative] = put(SOURCE + "prepared-r3/" + relative,
                    b"\x89PNG\r\n\x1a\n\x00\x00\x00\rIHDR" + struct.pack(">II", side, side))
            textures[kind] = {"object_path": f"{MOUNT}Textures/T_{STEM}_{kind}.T_{STEM}_{kind}",
                "dimensions": [4096, 4096], "lod_group": "TEXTUREGROUP_PROJECT01", "max_texture_size": 4096,
                "srgb": kind == "BaseColor", "flip_green_channel": kind == "Normal",
                "compression": {"BaseColor": "<TextureCompressionSettings.TC_DEFAULT: 0>",
                    "Normal": "<TextureCompressionSettings.TC_NORMALMAP: 1>", "ORM": "<TextureCompressionSettings.TC_MASKS: 2>"}[kind]}
        prepared = {"schema": "pax-meshy-smart-factory-preparation-v1", "success": True, "source_unchanged": True,
            "role": "planetary-factory-hall", "asset_name": "SM_" + STEM, "kind": "facility", "catalog": 2039,
            "runtime_object_path": f"{MOUNT}SM_{STEM}.SM_{STEM}", "source_glb_sha256": source_sha,
            "preparation_script_sha256": preparer_sha, "texture_receipt_sha256": texture_sha,
            "lod_targets": [8000, 1200, 400], "lod_triangles": [6951, 1191, 375],
            "lods": [{"triangles": count, "material_slots": 1, "uv_channels": 1,
                "topology": {"nontriangular_faces": 0, "zero_area_faces": 0, "unused_vertices": 0}}
                for count in (6951, 1191, 375)], "files": files,
            "texture_import_limit": 4096, "mobile_texture_limit": 2048, "fbx_use_space_transform": True,
            "target_dimensions_metres": [6.570000171661377, 5.474999904632568, 2.2200000286102295],
            "target_center_metres": [0., 0., 1.1100000143051147]}
        preparation_sha = document(SOURCE + "prepared-r3/preparation-receipt.json", prepared)
        packages = []
        for relative in stage.CRUISERS_MESHY_FACTORY_RUNTIME_FILES:
            data = ("factory fixture: " + relative).encode()
            packages.append({"package": "/Game/" + relative.removeprefix("Content/").removesuffix(".uasset"),
                             "sha256": put(relative, data), "bytes": len(data)})
        native = {"schema": "pax-meshy-smart-factory-unreal-import-v1", "success": True,
            "role": "planetary-factory-hall", "catalog": 2039, "source_glb_sha256": source_sha,
            "preparation_sha256": preparation_sha, "preparation_script_sha256": preparer_sha,
            "import_script_sha256": importer_sha, "legacy_importer_sha256": helper_sha,
            "texture_receipt_sha256": texture_sha, "runtime_object_path": prepared["runtime_object_path"],
            "triangles": [6951, 1191, 375], "lod_limits": [8000, 1200, 400], "textures": textures,
            "material_object_path": f"{MOUNT}Materials/M_{STEM}.M_{STEM}", "material_compile_errors": [],
            "selection_collision": "none", "instanced_static_meshes": True, "accent_parameter": "AccentColor",
            "bounding_dimensions_cm": [657., 547.5, 222.], "bounding_origin_cm": [0., 0., 111.],
            "mobile_cook_verified": False, "packages": packages}
        native_sha = document(NATIVE, native)
        views, evidence = {}, []
        for range_name, observed in (("Near", 0), ("Far", 2)):
            view = {"observedLOD": observed}
            for flavor, coloration in (("lit", False), ("lod", True)):
                image, receipt = f"review/{range_name}-{flavor}.png", f"review/{range_name}-{flavor}.json"
                image_sha = put(SOURCE + image, PNG)
                body = {"valid": True, "actualScreen": "Planet", "factoryEvidenceAtScreenshot": True,
                    "stateHash": "12345", "selectedPlanetId": 11,
                    "factory": {"range": range_name, "definitionId": 2039, "completedTick": 40,
                        "stateHash": "12345", "planetId": 11, "mesh": prepared["runtime_object_path"],
                        "triangles": [6951, 1191, 375], "requestedLOD": observed,
                        "showLODColoration": coloration, "factoryWorld": [1000., 2000., 3000.],
                        "cameraWorld": [1000., 1000., 10000.] if range_name == "Near" else [10000., 10000., 50000.]}}
                receipt_body = stage.encode_json(body)
                receipt_sha = put(SOURCE + receipt, receipt_body)
                evidence.extend(({"file": image, "bytes": len(PNG), "sha256": image_sha},
                    {"file": receipt, "bytes": len(receipt_body), "sha256": receipt_sha}))
                view[flavor + "Image"], view[flavor + "Receipt"] = image, receipt
            views[range_name] = view
        visual = {"schema": "pax-meshy-smart-factory-visual-acceptance-v1", "sourceGlbSha256": source_sha,
            "preparationSha256": preparation_sha, "nativeImportSha256": native_sha,
            "nearAccepted": True, "farAccepted": True, "nativeContextAccepted": True,
            "evidence": evidence, "views": views}
        visual_sha = document(VISUAL, visual)
        selection = {"schema": "pax-meshy-smart-factory-public-selection-v1", "preparationRevision": "r3",
            "preparationSha256": preparation_sha, "nativeImportReceipt": NATIVE, "nativeImportSha256": native_sha,
            "visualProof": VISUAL.removeprefix(SOURCE), "visualProofSha256": visual_sha}
        document(SOURCE + "public-release-selection.json", selection)
        return source_sha, selection, visual

    def test_source_native_and_fresh_visual_hashes_gate_admission(self):
        intake = getattr(stage, "smart_factory_meshy_input_files", None)
        self.assertTrue(callable(intake), "The new profile needs a real gated smart-factory source intake")
        with TemporaryDirectory(prefix="pax-smart-factory-test-") as directory:
            root = Path(directory).resolve()
            source_sha, selection, visual = self.make_fixture(root)
            # Only the admitted source authority is replaced for this synthetic fixture;
            # all source, receipt, texture, evidence and package bytes are read and hashed.
            with patch.object(stage, "SMART_FACTORY_MESHY_SOURCE_SHA256", source_sha):
                files, proof = intake(root)
                self.assertEqual(set(files), {SOURCE + "ATTRIBUTION.txt", SOURCE + "public-release-selection.json",
                    NATIVE, VISUAL, *stage.CRUISERS_MESHY_FACTORY_RUNTIME_FILES})
                self.assertEqual(proof["planetary-factory-hall"]["nativeImportReceipt"], NATIVE)
                self.assertEqual(proof["planetary-factory-hall"]["visualProof"], VISUAL)
                for field, value in (("nativeImportSha256", "0" * 64), ("nativeImportReceipt", "../other.json"),
                                     ("visualProofSha256", "0" * 64), ("preparationRevision", "r9")):
                    changed = {**selection, field: value}
                    (root / (SOURCE + "public-release-selection.json")).write_bytes(stage.encode_json(changed))
                    with self.subTest(field=field), self.assertRaises(ValueError):
                        intake(root)
                (root / (SOURCE + "public-release-selection.json")).write_bytes(stage.encode_json(selection))
                for mutate in (lambda d: d.update(farAccepted=False), lambda d: d.update(nativeContextAccepted=False),
                               lambda d: d.update(nearAccepted=False), lambda d: d.update(evidence=[]),
                               lambda d: d.pop("views"), lambda d: d["views"]["Far"].update(observedLOD=1),
                               lambda d: d["views"]["Far"].update(litImage=d["views"]["Near"]["litImage"]),
                               lambda d: d.update(nativeImportSha256="0" * 64),
                               lambda d: d["evidence"][0].update(sha256="0" * 64),
                               lambda d: d["evidence"][0].update(file="../outside.png")):
                    changed = deepcopy(visual); mutate(changed)
                    body = stage.encode_json(changed)
                    (root / VISUAL).write_bytes(body)
                    current = {**selection, "visualProofSha256": sha(body)}
                    (root / (SOURCE + "public-release-selection.json")).write_bytes(stage.encode_json(current))
                    with self.assertRaises(ValueError):
                        intake(root)
                (root / VISUAL).write_bytes(stage.encode_json(visual))
                (root / (SOURCE + "public-release-selection.json")).write_bytes(stage.encode_json(selection))
                prep_path = root / (SOURCE + "prepared-r3/preparation-receipt.json")
                native_path = root / NATIVE
                prep_body, native_body = prep_path.read_bytes(), native_path.read_bytes()
                for changed_field in ("success", "stock-envelope"):
                    candidate_prep, candidate_native = json.loads(prep_body), json.loads(native_body)
                    candidate_visual = deepcopy(visual)
                    if changed_field == "success":
                        candidate_native["success"] = False
                    else:
                        candidate_prep["target_dimensions_metres"][0] *= 2
                        candidate_native["bounding_dimensions_cm"][0] *= 2
                        changed_prep = stage.encode_json(candidate_prep)
                        prep_path.write_bytes(changed_prep)
                        candidate_native["preparation_sha256"] = sha(changed_prep)
                        candidate_visual["preparationSha256"] = sha(changed_prep)
                    changed_native = stage.encode_json(candidate_native)
                    native_path.write_bytes(changed_native)
                    candidate_visual["nativeImportSha256"] = sha(changed_native)
                    changed_visual = stage.encode_json(candidate_visual)
                    (root / VISUAL).write_bytes(changed_visual)
                    candidate_selection = {**selection, "preparationSha256": candidate_visual["preparationSha256"],
                        "nativeImportSha256": sha(changed_native), "visualProofSha256": sha(changed_visual)}
                    (root / (SOURCE + "public-release-selection.json")).write_bytes(stage.encode_json(candidate_selection))
                    with self.subTest(changed_field=changed_field), self.assertRaises(ValueError):
                        intake(root)
                    prep_path.write_bytes(prep_body)
                    native_path.write_bytes(native_body)
                (root / VISUAL).write_bytes(stage.encode_json(visual))
                (root / (SOURCE + "public-release-selection.json")).write_bytes(stage.encode_json(selection))
                package = root / stage.CRUISERS_MESHY_FACTORY_RUNTIME_FILES[0]
                package.write_bytes(b"changed after actual import")
                with self.assertRaises(ValueError):
                    intake(root)

    def test_visual_views_reject_requested_lod_and_mismatched_capture_state_as_observation(self):
        intake = getattr(stage, "smart_factory_meshy_input_files", None)
        self.assertTrue(callable(intake), "The source intake must validate actual view receipts")
        with TemporaryDirectory(prefix="pax-smart-factory-views-") as directory:
            root = Path(directory).resolve()
            source_sha, selection, visual = self.make_fixture(root)
            path = root / (SOURCE + visual["views"]["Far"]["lodReceipt"])
            original = path.read_bytes()
            changes = {
                "old computed-only receipt": lambda d: d["factory"].pop("requestedLOD"),
                "failed screenshot": lambda d: d.update(valid=False),
                "factory not at screenshot": lambda d: d.update(factoryEvidenceAtScreenshot=False),
                "wrong actual screen": lambda d: d.update(actualScreen="Galaxy"),
                "wrong requested range": lambda d: d["factory"].update(range="Near"),
                "wrong requested LOD": lambda d: d["factory"].update(requestedLOD=1),
                "no LOD-color witness": lambda d: d["factory"].update(showLODColoration=False),
                "stock fallback": lambda d: d["factory"].update(mesh="/Game/Pax/Buildings/Planet/SM_Stock.SM_Stock"),
                "wrong building": lambda d: d["factory"].update(definitionId=2106),
                "old factory geometry": lambda d: d["factory"].update(triangles=[6951, 1191, 392]),
                "different completed state": lambda d: (d.update(stateHash="54321"), d["factory"].update(stateHash="54321")),
                "different planet": lambda d: (d.update(selectedPlanetId=12), d["factory"].update(planetId=12)),
                "different factory pose": lambda d: d["factory"].update(factoryWorld=[1000., 2000., 9999.]),
                "different paired camera": lambda d: d["factory"].update(cameraWorld=[999., 999., 999.]),
            }
            with patch.object(stage, "SMART_FACTORY_MESHY_SOURCE_SHA256", source_sha):
                intake(root)
                for label, mutate in changes.items():
                    receipt = json.loads(original)
                    mutate(receipt)
                    body = stage.encode_json(receipt)
                    path.write_bytes(body)
                    changed = deepcopy(visual)
                    for entry in changed["evidence"]:
                        if entry["file"] == changed["views"]["Far"]["lodReceipt"]:
                            entry.update(bytes=len(body), sha256=sha(body))
                    visual_body = stage.encode_json(changed)
                    (root / VISUAL).write_bytes(visual_body)
                    (root / (SOURCE + "public-release-selection.json")).write_bytes(
                        stage.encode_json({**selection, "visualProofSha256": sha(visual_body)}))
                    with self.subTest(label=label), self.assertRaises(ValueError):
                        intake(root)
                path.write_bytes(original)


if __name__ == "__main__":
    unittest.main()
