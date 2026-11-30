"""Admit the six reviewed Smart Topology fragments through the verified Meshy importer.

PAX_DEBRIS_PREPARED_ROOT selects fresh Blender output; provider GLBs stay in the
project. This entry point refuses any existing destination package before writing.
"""
import importlib.util
import json
import os
from pathlib import Path

import unreal

PROJECT = Path(__file__).resolve().parents[3]
SOURCE = PROJECT / "Assets/Generated/Meshy/20261128-faction-debris-smarttopology-r1/textured-glb"
PREPARED = Path(os.environ["PAX_DEBRIS_PREPARED_ROOT"]).resolve(strict=True)

spec = importlib.util.spec_from_file_location("pax_meshy_import", Path(__file__).with_name("import_meshy_system_asset.py"))
helper = importlib.util.module_from_spec(spec)
spec.loader.exec_module(helper)


def resolve(role):
    name, maximum = helper.FRAGMENT_ASSETS[role]
    return name, maximum, PREPARED, SOURCE / f"{role}.glb", helper.FRAGMENT_DEST, "Meshes"


def main():
    editor = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    pending = []
    # Check the complete batch before admitting the first asset.
    for role, (name, _) in helper.FRAGMENT_ASSETS.items():
        directory = PREPARED / f"prepared-{role}"
        receipt = json.loads((directory / "preparation-receipt.json").read_text(encoding="utf-8"))
        assert receipt["success"] and receipt["source_unchanged"]
        assert receipt["source_glb_sha256"] == helper.sha256(SOURCE / f"{role}.glb")
        assert receipt["lod_triangles"] == [3000, 1200, 360]
        assert all(p["dimensions"] == [512, 512] for p in receipt["texture_provenance"])
        import_receipt = directory / "unreal-import-receipt.json"
        if import_receipt.exists():
            admitted = json.loads(import_receipt.read_text(encoding="utf-8"))
            assert admitted["role"] == role and admitted["preparation_sha256"] == helper.sha256(directory / "preparation-receipt.json")
            assert len(admitted["packages"]) == 5
            for package in admitted["packages"]:
                local = PROJECT / "Content" / (package["package"].removeprefix("/Game/") + ".uasset")
                assert helper.sha256(local) == package["sha256"] and editor.does_asset_exist(package["package"])
            unreal.log(f"PAX_FACTION_DEBRIS_VERIFIED_EXISTING {role}")
            continue
        packages = [f"Meshes/SM_{name}", f"Materials/M_{name}"]
        packages += [f"Textures/T_{name}_{kind}" for kind in ("BaseColor", "Normal", "ORM")]
        for relative in packages:
            package = f"{helper.FRAGMENT_DEST}/{relative}"
            assert not editor.does_asset_exist(package), package
            assert not (PROJECT / "Content" / (package.removeprefix("/Game/") + ".uasset")).exists(), package
        pending.append(role)
    helper.resolve_import_spec = resolve
    for role in pending:
        helper.import_asset(role)
    unreal.log("PAX_FACTION_DEBRIS_BATCH_COMPLETE six source-preserved Meshy fragments")


if __name__ == "__main__":
    main()
