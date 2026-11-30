"""Render the sealed, normalized LOD0 objects; never save an input .blend.

The coordinator runs Blender, not this script's author:
  blender --background --factory-startup --disable-autoexec --python-exit-code 1
    --python THIS_FILE -- --receipt ABS/normalized-v1/normalization-receipt.json
    --receipt-sha256 SHA256 --output-root ABS/normalized-lod0-review-v1

Eight CPU Cycles contacts contain all nine roles. Saturn_Core and Saturn_Rings
share one composite contact and retain their common source normalization.
Opening the saved .blend renders the exact normalized Blender LOD0 mesh which
was measured/exported, not SOURCE_STATIC geometry or an FBX round-trip import.
"""
from __future__ import annotations

import argparse
from datetime import datetime, timezone
import hashlib
import importlib.util
import json
import math
from pathlib import Path
import re
import sys


EXPECTED_ROLES = frozenset(("Earth", "Moon", "Mars", "Jupiter", "Saturn_Core",
                            "Saturn_Rings", "Lava", "Sun", "ISS"))
EXPECTED_SOURCES = frozenset(("Earth", "Moon", "Mars", "Jupiter", "Saturn",
                              "Lava", "Sun", "ISS"))
RENDER_CONFIG = {"engine": "CYCLES", "samples": 16, "tile_pixels": 512}
HASH_PATTERN = re.compile(r"[0-9a-fA-F]{64}\Z")


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def sha(path):
    with Path(path).open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def valid_hash(value):
    return isinstance(value, str) and HASH_PATTERN.fullmatch(value) is not None


def sealed_path(root, relative):
    require(isinstance(relative, str) and relative and not Path(relative).is_absolute(),
            "Sealed roster path must be relative")
    resolved = (root / relative).resolve()
    require(resolved.is_relative_to(root) and resolved.is_file(),
            "Sealed roster file escaped the normalized directory: " + relative)
    return resolved


def verify_roster(receipt, root):
    """Check the complete closed roster, including .blend, FBX and textures."""
    rows = receipt.get("files_excluding_this_receipt")
    require(isinstance(rows, list) and rows, "Missing normalized file seal")
    seen, identities = set(), {}
    for row in rows:
        require(isinstance(row, dict), "Invalid normalized roster row")
        path = sealed_path(root, row.get("path"))
        identity = str(path).casefold()
        require(identity not in seen, "Duplicate normalized roster path")
        seen.add(identity)
        require(type(row.get("size_bytes")) is int and row["size_bytes"] > 0,
                "Invalid sealed file size: " + str(path))
        require(valid_hash(row.get("sha256")), "Invalid sealed file hash: " + str(path))
        require(path.stat().st_size == row["size_bytes"] and sha(path) == row["sha256"].lower(),
                "Normalized sealed bytes changed: " + str(path))
        identities[identity] = row["sha256"].lower()
    actual = {str(p.resolve()).casefold() for p in root.rglob("*") if p.is_file()
              and p != root / "normalization-receipt.json"}
    require(actual == seen, "Normalized directory differs from its closed file roster")
    return identities


def check_recorded_path(raw, expected_hash, root, roster):
    require(isinstance(raw, str) and Path(raw).is_absolute(), "Expected absolute sealed source path")
    path = Path(raw).resolve(strict=True)
    require(path.is_relative_to(root) and str(path).casefold() in roster,
            "Source file is outside the normalized seal: " + str(path))
    require(valid_hash(expected_hash) and roster[str(path).casefold()] == expected_hash.lower(),
            "Source record and closed file seal disagree: " + str(path))
    return path


def validate_contract(receipt, root, roster):
    require(receipt.get("schema") == "pax-blender-user-space-assets-v1"
            and receipt.get("mode") == "normalization"
            and receipt.get("core_normalization_applied") is True,
            "Only completed normalization receipts can be reviewed")
    require(receipt.get("sealed_source_stat_and_sha256_unchanged") is True,
            "Normalization did not prove its original sources unchanged")
    require(Path(receipt.get("output_root", "")).resolve() == root,
            "Normalization receipt output root does not match its location")
    units = receipt.get("units", {})
    require(units.get("blender") == "metres"
            and units.get("contract_only_in_inspection_mode") is False
            and units.get("core_reference_radius_metres") == 1.0
            and units.get("ue_core_reference_radius_centimetres") == 100.0,
            "Normalized metre/reference-radius contract changed")
    require(valid_hash(receipt.get("source_manifest_sha256"))
            and valid_hash(receipt.get("source_receipt_sha256")), "Missing source-package provenance")
    sources = receipt.get("sources", [])
    require(isinstance(sources, list) and len(sources) == len(EXPECTED_SOURCES),
            "Review requires all eight normalized sources")
    require({s.get("source_id") for s in sources} == EXPECTED_SOURCES,
            "Unexpected or missing normalized source identity")
    roles_seen = set()
    for source in sources:
        require(valid_hash(source.get("source_sha256")), "Missing original source hash")
        check_recorded_path(source.get("blend_source"), source.get("blend_sha256"), root, roster)
        roles = source.get("roles", [])
        expected = {"Saturn_Core", "Saturn_Rings"} if source["source_id"] == "Saturn" else {source["source_id"]}
        require(isinstance(roles, list) and len(roles) == len(expected)
                and {r.get("role") for r in roles} == expected, "Source roles changed")
        for role in roles:
            name = role["role"]
            require(name not in roles_seen, "Duplicate normalized role")
            roles_seen.add(name)
            contract = role.get("normalization", {})
            radius = contract.get("actual_normalized_source_reference_radius_metres")
            require(isinstance(radius, (int, float)) and not isinstance(radius, bool)
                    and math.isfinite(radius) and math.isclose(radius, 1., abs_tol=.0001),
                    "Role is not normalized to its sealed one-metre reference")
            lods = role.get("lods", [])
            require(len(lods) == 3 and [l.get("level") for l in lods] == [0, 1, 2],
                    "Expected exactly the three exported LOD records")
            require(lods[0].get("mesh", {}).get("name") == name + "_LOD0",
                    "LOD0 receipt object name is not the normalized role")
            for lod in lods:
                check_recorded_path(lod.get("fbx"), lod.get("fbx_sha256"), root, roster)
            check_recorded_path(role.get("material_json"), role.get("material_json_sha256"), root, roster)
        if source["source_id"] == "Saturn":
            a, b = [r["normalization"] for r in roles]
            for key in ("matrix_baked", "source_center_metres", "source_reference_radius_metres"):
                require(a.get(key) is not None and a.get(key) == b.get(key),
                        "Saturn core/rings do not share the exact same normalization")
    require(roles_seen == EXPECTED_ROLES, "Review is not the complete nine-role roster")
    return sources


def compare_mesh(actual, expected):
    for key in ("name", "vertices", "triangles", "uv_layers", "material_slots",
                "material_triangle_counts", "pending_modifiers"):
        require(actual.get(key) == expected.get(key), "Saved LOD0 differs from export record: " + key)
    require(actual["pending_modifiers"] == 0 and actual["uv_layers"], "LOD0 is not the baked UV mesh")
    def close(a, b):
        if isinstance(a, list) and isinstance(b, list):
            return len(a) == len(b) and all(close(x, y) for x, y in zip(a, b))
        return (isinstance(a, (int, float)) and isinstance(b, (int, float))
                and math.isfinite(a) and math.isfinite(b) and math.isclose(a, b, rel_tol=1.e-7, abs_tol=1.e-6))
    for key in ("bounds_metres", "dimensions_metres", "max_vertex_radius_metres", "matrix_world"):
        require(close(actual.get(key), expected.get(key)), "Saved LOD0 geometry differs from export record: " + key)


def json_new(path, data):
    with path.open("x", encoding="utf-8", newline="\n") as stream:
        json.dump(data, stream, ensure_ascii=False, indent=2, allow_nan=False)
        stream.write("\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--receipt", required=True, type=Path)
    parser.add_argument("--receipt-sha256", required=True)
    parser.add_argument("--output-root", required=True, type=Path)
    args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else sys.argv[1:])
    receipt_path = args.receipt.resolve(strict=True)
    require(receipt_path.name == "normalization-receipt.json", "Wrong normalization receipt filename")
    require(valid_hash(args.receipt_sha256) and sha(receipt_path) == args.receipt_sha256.lower(),
            "Normalization receipt does not match the explicitly supplied hash")
    root = receipt_path.parent
    receipt = json.loads(receipt_path.read_text(encoding="utf-8"))
    roster = verify_roster(receipt, root)
    sources = validate_contract(receipt, root, roster)
    output = args.output_root.resolve()
    require(args.output_root.is_absolute() and output.parent == root.parent
            and output != root and not output.exists(),
            "Review output must be a NEW sibling of the normalized directory")
    helper_path = Path(__file__).resolve().parent / "prepare_user_space_assets.py"
    require(valid_hash(receipt.get("script_sha256")) and sha(helper_path) == receipt["script_sha256"].lower(),
            "Render helper differs from the hash-pinned normalizer")

    # The imported module's main guard is false; no normalization is executed.
    # Blender is imported only after all input/output validation above succeeds.
    import bpy
    spec = importlib.util.spec_from_file_location("pax_normalized_render_helper", helper_path)
    helper = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(helper)
    output.mkdir(parents=True, exist_ok=False)
    report = {"schema": "pax-normalized-lod0-visual-review-v1", "completed": False,
              "receipt_file": str(receipt_path), "receipt_sha256": args.receipt_sha256.lower(),
              "source_manifest_sha256": receipt["source_manifest_sha256"],
              "source_receipt_sha256": receipt["source_receipt_sha256"],
              "normalizer_sha256": receipt["script_sha256"], "script_sha256": sha(Path(__file__)),
              "blender": bpy.app.version_string, "render_config": dict(RENDER_CONFIG),
              "units": receipt["units"], "roles_expected": sorted(EXPECTED_ROLES), "sources": [],
              "no_input_blend_saved": True, "human_visual_approval": False,
              "scope": "Saved normalized/exported Blender LOD0 meshes; no FBX round-trip, Unreal import, cooked-runtime, audio or human approval proof."}
    try:
        for source in sources:
            blend = check_recorded_path(source["blend_source"], source["blend_sha256"], root, roster)
            print("[PaxLOD0Review] Opening sealed " + source["source_id"], flush=True)
            bpy.context.preferences.filepaths.use_scripts_auto_execute = False
            require("FINISHED" in bpy.ops.wm.open_mainfile(filepath=str(blend), load_ui=False, use_scripts=False),
                    "Could not open sealed normalized .blend")
            bpy.context.preferences.filepaths.use_scripts_auto_execute = False
            require(bpy.context.scene.unit_settings.system == "METRIC"
                    and math.isclose(bpy.context.scene.unit_settings.scale_length, 1., abs_tol=1.e-9),
                    "Saved Blender scene does not use the sealed metre scale")
            objects, measures = [], []
            for role in source["roles"]:
                expected = role["lods"][0]["mesh"]
                obj = bpy.context.scene.objects.get(expected["name"])
                require(obj is not None and obj.type == "MESH" and obj.name == role["role"] + "_LOD0",
                        "Missing exact normalized LOD0 object: " + role["role"])
                actual = helper.mesh_stats(obj)
                compare_mesh(actual, expected)
                material_data = json.loads(Path(role["material_json"]).read_text(encoding="utf-8"))
                require(material_data["role"] == role["role"]
                        and material_data["slot_count"] == len(actual["material_slots"])
                        and [m["slot_name"] for m in material_data["materials"]] == actual["material_slots"],
                        "Saved LOD0 material slots differ from the source material receipt")
                objects.append(obj)
                measures.append({"role": role["role"], "mesh": actual,
                                 "normalization": role["normalization"],
                                 "fbx_file": role["lods"][0]["fbx"], "fbx_sha256": role["lods"][0]["fbx_sha256"],
                                 "material_receipt_sha256": role["material_json_sha256"],
                                 "object_custom_properties": {str(k): repr(obj[k])[:256] for k in list(obj.keys())[:32]},
                                 "identity": "Exact sealed role_LOD0 name, geometry measures, material-slot order and .blend SHA"})
            selected = {obj.as_pointer() for obj in objects}
            for obj in bpy.data.objects:
                obj.hide_render = obj.as_pointer() not in selected
                if obj.type == "MESH":
                    obj.hide_viewport = obj.as_pointer() not in selected
                    obj.hide_set(obj.as_pointer() not in selected)
            visible = sorted(obj.name for obj in bpy.context.scene.objects if obj.type == "MESH" and not obj.hide_render)
            require(visible == sorted(o.name for o in objects), "Source or another LOD leaked into the render")
            label = "Saturn_Composite_LOD0" if source["source_id"] == "Saturn" else source["source_id"] + "_LOD0"
            rendered = helper.render_contact(label, objects, output, RENDER_CONFIG)
            rendered["stage"] = "Actual sealed normalized LOD0 geometry; source-static meshes and all other LODs hidden"
            require(sorted(obj.name for obj in bpy.context.scene.objects if obj.type == "MESH" and not obj.hide_render) == visible,
                    "Render helper changed the mesh visibility selection")
            report["sources"].append({"source_id": source["source_id"], "source_sha256": source["source_sha256"],
                                      "blend_file": str(blend), "blend_sha256": source["blend_sha256"],
                                      "render_visible_meshes": visible,
                                      "other_meshes_hidden": sum(o.type == "MESH" and o.hide_render for o in bpy.context.scene.objects),
                                      "roles": measures, "render": rendered})
            require(sha(blend) == source["blend_sha256"].lower(), "Input .blend was modified during review")
        require(sha(receipt_path) == args.receipt_sha256.lower()
                and sha(helper_path) == receipt["script_sha256"].lower()
                and verify_roster(receipt, root) == roster, "Sealed input files changed during rendering")
        report.update(completed=True, completed_utc=datetime.now(timezone.utc).isoformat(),
                      source_files_unchanged=True, contact_count=len(report["sources"]),
                      role_count=sum(len(s["roles"]) for s in report["sources"]))
        json_new(output / "normalized-lod0-review.json", report)
        print(json.dumps({"completed": True, "contacts": report["contact_count"], "roles": report["role_count"],
                          "receipt": str(output / "normalized-lod0-review.json")}), flush=True)
    except Exception as error:
        report.update(failure=type(error).__name__ + ": " + str(error), failed_utc=datetime.now(timezone.utc).isoformat())
        json_new(output / "normalized-lod0-review.failed.json", report)
        raise


if __name__ == "__main__":
    main()
