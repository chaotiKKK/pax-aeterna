"""Pinned correction of three NASA material normal strengths; full editor only."""
from pathlib import Path
import hashlib
import importlib.util
import json
import unreal

PROJECT = Path(__file__).resolve().parents[3]
ROOT = PROJECT / "Assets/Title/NASA20261125"
RECEIPT = ROOT / "import-receipt.json"
EXPECTED_RECEIPT = "bda8c5d679ce1e092a98c2ea31865903be040634b0dec96aa43fdcfe98429c2d"
EXPECTED = {
    "M_Title_ISS_10": "1886d7d80d4cb429995dbe660d3d1799ac30c24f8e3efe909a73d1f85a53d898",
    "M_Title_ISS_12": "33d5bcd622ebe1db542c3a90674432bd8a49604d3690b4f24e3ba569ddab32fd",
    "M_Title_ISS_18": "06b24cd4cbed2e74748bc2b7a2432037a7e8fc8185a3996134f3907f8c506b1c",
}


def sha(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def main():
    assert sha(RECEIPT) == EXPECTED_RECEIPT, "Import receipt changed; review new pins before editing"
    data = json.loads(RECEIPT.read_text(encoding="utf-8"))
    for record in data["runtime_packages"]:
        assert sha(record["file"]) == record["sha256"], "A source package changed before the narrow correction"
    path = Path(__file__).with_name("import_nasa_title_assets.py")
    spec = importlib.util.spec_from_file_location("pax_nasa_material_helpers", path)
    helper = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(helper)
    assert helper.MESH is not None, "Use initialized full editor startup"
    prepared = json.loads((ROOT / "prepared/preparation-receipt.json").read_text(encoding="utf-8"))
    scales = {entry["slot"]: entry["gltf"].get("normalTexture", {}).get("scale", 1.) for entry in prepared["station"]["materials"]}
    changed = []
    for name, expected in EXPECTED.items():
        record = next(item for item in data["runtime_packages"] if item["package"].endswith("/" + name))
        assert record["sha256"] == expected
        material = helper.EAL.load_asset(record["package"])
        samples = [node for node in helper.MEL.get_material_expressions(material)
                   if node.get_class().get_name() == "MaterialExpressionTextureSample"
                   and node.get_editor_property("sampler_type") == unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL]
        assert len(samples) == 1, "Expected one original normal sample: " + name
        helper.connect(helper.scaled_normal(material, samples[0], scales[name]), material, "NORMAL")
        helper.MEL.recompile_material(material)
        changed.append((material, record, scales[name], expected))
    helper.finish_compilation()
    for material, record, scale, old_hash in changed:
        assert helper.EAL.save_loaded_asset(material, False)
        record["size_bytes"] = Path(record["file"]).stat().st_size
        record["sha256"] = sha(record["file"])
    for record in data["runtime_packages"]:
        assert sha(record["file"]) == record["sha256"], "A package outside the three-material correction changed"
    data["import_script_sha256"] = sha(path)
    data["normal_scale_correction"] = {"input_receipt_sha256": EXPECTED_RECEIPT, "patch_script_sha256": sha(__file__),
        "materials": [{"package": record["package"], "normal_scale": scale, "before_sha256": old, "after_sha256": record["sha256"]}
                      for _, record, scale, old in changed], "mesh_packages_changed": False}
    RECEIPT.write_text(json.dumps(data, indent=2) + "\n", encoding="utf-8")
    unreal.log("PAX_NASA_NORMAL_SCALE_PATCH_COMPLETE " + json.dumps(data["normal_scale_correction"]))


main()
