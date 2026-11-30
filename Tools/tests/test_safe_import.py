"""Regression: malformed source input must never erase working game content.

The Unreal boundary is represented by real files in a temporary directory.  The
actual import entry point runs unchanged; no Editor or project Content is used.
"""
from pathlib import Path
import os
import runpy
import sys
import tempfile
import types
import unittest
import io
import struct
from unittest.mock import patch

IMPORT_SCRIPT = Path(__file__).resolve().parents[1] / "unreal/Import/import_assets.py"
sys.path.insert(0, str(IMPORT_SCRIPT.parent))
from import_contract import inspect_fbx, ImportValidationError, run_transaction


def tiny_fbx(path, lod_count=3):
    """Hand-authored FBX: geometry data names differ from model/LOD names."""
    def string(value):
        raw = value.encode()
        return b"S" + struct.pack("<I", len(raw)) + raw
    def integer(value):
        return b"L" + struct.pack("<q", value)
    def array(tag, fmt, values):
        raw = struct.pack("<" + fmt * len(values), *values)
        return tag + struct.pack("<III", len(values), 0, len(raw)) + raw
    objects, connections = [], []
    for lod in range(lod_count):
        gid, mid = 100 + lod, 200 + lod
        objects.append(("Geometry", [integer(gid), string("MeshData"), string("Mesh")], [
            ("Vertices", [array(b"d", "d", [0., 0., 0., 1., 0., 0., 0., 1., 0.])], []),
            ("PolygonVertexIndex", [array(b"i", "i", [0, 1, -3])], []),
            ("LayerElementUV", [], []),
        ]))
        objects.append(("Model", [integer(mid), string("TestShip_LOD{}\x00\x01Model".format(lod)), string("Mesh")], []))
        connections.append(("C", [string("OO"), integer(gid), integer(mid)], []))
    stream = io.BytesIO(b"Kaydara FBX Binary  \x00\x1a\x00" + struct.pack("<I", 7400))
    stream.seek(0, 2)
    def write_node(item):
        name, props, children = item
        start = stream.tell()
        stream.write(bytes(13) + name.encode() + b"".join(props))
        for child in children:
            write_node(child)
        stream.write(bytes(13))
        end = stream.tell()
        stream.seek(start)
        stream.write(struct.pack("<IIIB", end, len(props), sum(map(len, props)), len(name)))
        stream.seek(end)
    write_node(("Objects", [], objects))
    write_node(("Connections", [], connections))
    stream.write(bytes(13))
    path.write_bytes(stream.getvalue())


class SourceGeometryContract(unittest.TestCase):
    def test_geometry_uses_model_connections_for_lod_names(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "mesh.fbx"
            tiny_fbx(path)
            self.assertEqual([lod["triangles"] for lod in inspect_fbx(path, "TestShip")], [1, 1, 1])

    def test_missing_third_lod_is_rejected(self):
        with tempfile.TemporaryDirectory() as directory:
            path = Path(directory) / "mesh.fbx"
            tiny_fbx(path, 2)
            with self.assertRaises(ImportValidationError):
                inspect_fbx(path, "TestShip")


class FileTransactionBackend:
    """Filesystem-backed editor boundary with controlled import/save failures."""
    def __init__(self, directory, failure):
        self.root, self.failure = Path(directory), failure
        self.snapshots = {}
    def stage(self, record):
        path = self.root / ("stage_" + record["name"])
        path.write_bytes(b"new " + record["name"].encode())
        return path
    def validate(self, record, stage):
        if self.failure == "stage" and record["name"] == "second":
            raise ImportValidationError("Missing third imported LOD")
    def snapshot(self, record):
        destination = self.root / record["destination"]
        snapshot = destination.read_bytes() if destination.exists() else None
        self.snapshots[record["name"]] = snapshot
        return snapshot
    def promote(self, record, stage):
        (self.root / record["destination"]).write_bytes(stage.read_bytes())
        if self.failure == "save" and record["name"] == "second":
            raise RuntimeError("Save failed after modifying canonical mesh")
    def restore(self, record, snapshot):
        path = self.root / record["destination"]
        if snapshot is None:
            path.unlink(missing_ok=True)
        else:
            path.write_bytes(snapshot)
    def validate_canonical(self, record):
        if not (self.root / record["destination"]).exists():
            raise ImportValidationError("Missing promoted mesh")


class TransactionFailureContract(unittest.TestCase):
    def test_staged_lod_failure_leaves_all_originals_unchanged(self):
        self.check_failure("stage")

    def test_partially_failed_save_restores_all_touched_assets(self):
        self.check_failure("save")

    def check_failure(self, failure):
        with tempfile.TemporaryDirectory() as directory:
            root = Path(directory)
            (root / "first.uasset").write_bytes(b"old first")
            (root / "second.uasset").write_bytes(b"old second")
            records = [dict(name=name, destination=name + ".uasset") for name in ("first", "second")]
            with self.assertRaises(RuntimeError):
                run_transaction(records, FileTransactionBackend(root, failure))
            self.assertEqual((root / "first.uasset").read_bytes(), b"old first")
            self.assertEqual((root / "second.uasset").read_bytes(), b"old second")


class FileAssetLibrary:
    def __init__(self, root):
        self.root = Path(root)

    def file(self, asset):
        return self.root / (asset.removeprefix("/Game/").split(".")[0] + ".uasset")

    def does_asset_exist(self, asset):
        return self.file(asset).is_file()

    def delete_asset(self, asset):
        self.file(asset).unlink()
        return True

    def does_directory_exist(self, asset):
        return self.file(asset).parent.is_dir()

    def make_directory(self, asset):
        self.file(asset).parent.mkdir(parents=True, exist_ok=True)
        return True


class SourceFailurePreservesContent(unittest.TestCase):
    def run_invalid_source(self, create_bad_fbx):
        with tempfile.TemporaryDirectory() as temporary:
            root = Path(temporary)
            sources = root / "sources"
            sources.mkdir()
            if create_bad_fbx:
                (sources / "CRV_Lance_01.fbx").write_bytes(b"corrupted export")
            eal = FileAssetLibrary(root / "Content")
            canonical = eal.file("/Game/Pax/Ships/CRV_Lance_01")
            canonical.parent.mkdir(parents=True)
            canonical.write_bytes(b"working-canonical-ship-with-three-lods")
            unreal = types.SimpleNamespace(
                EditorAssetLibrary=eal,
                EditorStaticMeshLibrary=types.SimpleNamespace(),
                AssetToolsHelpers=types.SimpleNamespace(get_asset_tools=lambda: None),
                log=lambda message: None,
                log_error=lambda message: None,
            )
            with patch.dict(sys.modules, {"unreal": unreal}), patch.dict(
                os.environ, {"PAX_ASSET_SOURCE_ROOT": str(sources)}
            ):
                error = None
                try:
                    runpy.run_path(str(IMPORT_SCRIPT), run_name="__main__")
                except Exception as caught:
                    error = caught
            self.assertIsInstance(error, ImportValidationError, "Invalid input must produce a failed preflight status")
            self.assertTrue(canonical.is_file(), "Invalid input deleted canonical content")
            self.assertEqual(canonical.read_bytes(), b"working-canonical-ship-with-three-lods")

    def test_missing_fbx_preserves_canonical_content(self):
        self.run_invalid_source(False)

    def test_broken_fbx_preserves_canonical_content(self):
        self.run_invalid_source(True)


class ColdTextureValidation(unittest.TestCase):
    def backend(self, source_size):
        class Texture:
            ready = False
            def blueprint_get_size_x(self):
                return source_size if self.ready else 32
            def blueprint_get_size_y(self):
                return source_size if self.ready else 32
            def get_editor_property(self, key):
                return {"srgb": True}[key]
        texture = Texture()
        engine = types.SimpleNamespace(Texture2D=Texture)
        with patch.dict(sys.modules, {"unreal": engine}):
            namespace = runpy.run_path(str(IMPORT_SCRIPT), run_name="texture_contract_test")
        backend = namespace["UnrealImportBackend"].__new__(namespace["UnrealImportBackend"])
        backend.eal = types.SimpleNamespace(load_asset=lambda path: texture)
        backend.finish_asset_compilation = lambda: setattr(texture, "ready", True)
        return backend

    def test_cold_placeholder_waits_for_native_compilation_then_requires_2k(self):
        backend = self.backend(2048)
        try:
            backend.validate(dict(kind="texture", name="T_PaxHull_BaseColor"), "/Game/ColdTexture")
        except ImportValidationError as error:
            self.fail("A valid cold-loaded texture was rejected before compilation finished: " + str(error))

    def test_finished_wrong_resolution_is_still_rejected(self):
        backend = self.backend(512)
        with self.assertRaises(ImportValidationError):
            backend.validate(dict(kind="texture", name="T_PaxHull_BaseColor"), "/Game/SmallTexture")


if __name__ == "__main__":
    unittest.main()
