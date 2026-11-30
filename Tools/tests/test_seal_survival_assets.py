"""Offline stock sealing must bind a closed roster without claiming a new import."""

import importlib.util
import json
from pathlib import Path
import sys
from tempfile import TemporaryDirectory
import unittest
from unittest.mock import patch
import wave

sys.path.insert(0, str(Path(__file__).parents[1] / "ci"))
import stage_public_project as stage

seal = None
if importlib.util.find_spec("seal_survival_assets"):
    import seal_survival_assets as seal


class SurvivalSealingTests(unittest.TestCase):
    def fixture(self, root):
        stock = Path(__file__).parents[2] / "Assets/Survival"
        catalog = json.loads((stock / "catalog.json").read_text(encoding="utf-8-sig"))
        geometry = json.loads((stock / "Models/manifest.json").read_text(encoding="utf-8-sig"))
        audio = json.loads((stock / "Audio/manifest.json").read_text(encoding="utf-8-sig"))
        source = root / "Assets/Survival"
        (source / "Models").mkdir(parents=True)
        (source / "Audio").mkdir()
        (source / "catalog.json").write_bytes(stage.encode_json(catalog))
        geometry["catalogSha256"] = stage.digest((source / "catalog.json").read_bytes())
        report = {"schema": "pax-survival-unreal-import-v1", "valid": True,
                  "models": [], "sounds": [], "effects": []}
        for row in geometry["meshes"]:
            for lod in [*row["lods"], *row["skeletalLods"]]:
                data = lod["file"].encode("ascii")
                (source / "Models" / lod["file"]).write_bytes(data)
                lod["sha256"] = stage.digest(data)
            directory = f"/Game/Pax/Survival/Models/{row['category']}"
            path = lambda name: f"{directory}/{name}.{name}"
            native = {"mesh": path(row["name"]), "lods": 3,
                      "triangles": [lod["triangles"] for lod in row["lods"]]}
            if row["skeletalLods"]:
                data = row["source"].encode("ascii")
                (source / "Models" / row["source"]).write_bytes(data)
                row["sourceSha256"] = stage.digest(data)
                native.update(skeletal=path(row["skeletalName"]), skeletalLods=3, animations=[])
                for clip in row["animations"]:
                    data = clip["file"].encode("ascii")
                    (source / "Models" / clip["file"]).write_bytes(data)
                    clip["sha256"] = stage.digest(data)
                    native["animations"].append({"path": path(clip["name"]), "seconds": clip["seconds"]})
            report["models"].append(native)
        for clip in audio["clips"]:
            path = source / "Audio" / clip["file"]
            with wave.open(str(path), "wb") as output:
                output.setparams((1, 2, 48000, 0, "NONE", "not compressed"))
                output.writeframes(b"\0\0" * clip["frames"])
            clip["sha256"] = stage.digest(path.read_bytes())
            report["sounds"].append({"path": clip["assetPath"], "seconds": clip["durationSeconds"],
                                     "peakDbfs": clip["peakDbfs"]})
        for name in stage.SURVIVAL_CURRENT_RUNTIME_FILES:
            path = root / name
            path.parent.mkdir(parents=True, exist_ok=True)
            path.write_bytes(name.encode("ascii"))
            if "/VFX/NS_" in name:
                leaf = path.stem
                report["effects"].append({"path": f"/Game/Pax/Survival/VFX/{leaf}.{leaf}",
                                          "cpuEmitterCount": 1, "oneShotMaxLifetimeSeconds": .2,
                                          "spawnedSprites": 1, "pool": 24, "maxDistanceCm": 9500})
        for leaf, data in (("Models/manifest.json", stage.encode_json(geometry)),
                           ("Audio/manifest.json", stage.encode_json(audio)), ("LICENSE.txt", b"Original stock fixture")):
            (source / leaf).write_bytes(data)
        pins = {}
        for leaf, tag, _ in stage.SURVIVAL_SOURCE_SCHEMAS:
            pins[leaf] = stage.digest((source / leaf).read_bytes())
            report[tag] = pins[leaf]
        report.pop("licenseSha256")  # Native importer does not attest a license or package byte hashes.
        native_path = root / "Saved/Automation/native.json"
        native_path.parent.mkdir(parents=True)
        native_path.write_bytes(stage.encode_json(report))
        return pins, native_path

    def test_offline_seal_is_deterministic_fresh_and_preserves_the_canonical_receipt(self):
        self.assertIsNotNone(seal, "The deterministic Survival sealer is missing")
        with TemporaryDirectory() as directory:
            root = Path(directory).resolve()
            pins, native = self.fixture(root)
            canonical = root / stage.SURVIVAL_RECEIPT
            canonical.write_bytes(b"Existing canonical receipt must remain unchanged")
            output = root / "Saved/new-receipt.json"
            with patch.object(seal, "PINNED_SOURCE_HASHES", pins), \
                    patch.object(seal, "PINNED_NATIVE_REPORT_SHA256", stage.digest(native.read_bytes())):
                preview = seal.prepare(root, native, output, False)
                self.assertFalse(output.exists())
                written = seal.prepare(root, native, output, True)
                self.assertEqual(preview, written)
                self.assertEqual(output.read_bytes(), stage.encode_json(preview))
                self.assertEqual(len(preview["runtimePackages"]), 176)
                self.assertEqual(preview["sealVerification"]["sourcePayloadCount"], 216)
                self.assertFalse(preview["sealVerification"]["freshNativeSemanticsVerified"])
                self.assertNotIn("animationRootRevision", preview)
                canonical.write_bytes(output.read_bytes())
                self.assertEqual(len(stage.survival_input_files(root)), 181)
                canonical.write_bytes(b"Existing canonical receipt must remain unchanged")
                with self.assertRaisesRegex(ValueError, "fresh"):
                    seal.prepare(root, native, output, True)
                with self.assertRaisesRegex(ValueError, "canonical"):
                    seal.prepare(root, native, canonical, False)
            self.assertEqual(canonical.read_bytes(), b"Existing canonical receipt must remain unchanged")

    def test_seal_rejects_unpinned_sources_payload_drift_native_drift_and_extra_packages(self):
        self.assertIsNotNone(seal, "The deterministic Survival sealer is missing")
        with TemporaryDirectory() as directory:
            root = Path(directory).resolve()
            pins, native = self.fixture(root)
            output = root / "Saved/new-receipt.json"
            with patch.object(seal, "PINNED_SOURCE_HASHES", pins), \
                    patch.object(seal, "PINNED_NATIVE_REPORT_SHA256", stage.digest(native.read_bytes())):
                for relative in ("Assets/Survival/catalog.json", "Assets/Survival/LICENSE.txt",
                                 "Assets/Survival/Models/SM_Survival_Terran_LOD0.fbx", native.relative_to(root)):
                    with self.subTest(relative=relative):
                        path = root / relative
                        original = path.read_bytes()
                        path.write_bytes(original + b" ")
                        with self.assertRaises(ValueError):
                            seal.prepare(root, native, output, True)
                        self.assertFalse(output.exists())
                        path.write_bytes(original)
                extra = root / "Content/Pax/Survival/VFX/NS_Unapproved.uasset"
                extra.write_bytes(b"extra")
                with self.assertRaisesRegex(ValueError, "roster"):
                    seal.prepare(root, native, output, True)
                self.assertFalse(output.exists())

    def test_pinned_report_still_requires_exact_native_rows_and_all_current_packages(self):
        self.assertIsNotNone(seal, "The deterministic Survival sealer is missing")
        with TemporaryDirectory() as directory:
            root = Path(directory).resolve()
            pins, native = self.fixture(root)
            output = root / "Saved/new-receipt.json"
            original = native.read_bytes()
            duplicated = json.loads(original)
            duplicated["models"][0] = duplicated["models"][1]
            native.write_bytes(stage.encode_json(duplicated))
            with patch.object(seal, "PINNED_SOURCE_HASHES", pins), \
                    patch.object(seal, "PINNED_NATIVE_REPORT_SHA256", stage.digest(native.read_bytes())):
                with self.assertRaisesRegex(ValueError, "native model roster"):
                    seal.prepare(root, native, output, True)
            native.write_bytes(original)
            missing = root / "Content/Pax/Survival/Models/Enemies/AN_Survival_Enemy_signal_wraith_Death.uasset"
            missing.unlink()
            with patch.object(seal, "PINNED_SOURCE_HASHES", pins), \
                    patch.object(seal, "PINNED_NATIVE_REPORT_SHA256", stage.digest(original)):
                with self.assertRaisesRegex(ValueError, "roster"):
                    seal.prepare(root, native, output, True)
            self.assertFalse(output.exists())


if __name__ == "__main__":
    unittest.main()
