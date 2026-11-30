"""Read saved Stage-v3 meshes in a full editor; never import, modify or save assets.

Root launches this with -ExecutePythonScript=... -RenderOffscreen, without -run.
Only the new JSON output under Saved/QualityUpgrade/user-assets-20261117 is written.
"""
from pathlib import Path
import datetime
import hashlib
import json
import math
import os

import unreal


SCRIPT = Path(__file__).resolve()
PROJECT = SCRIPT.parents[3]
AUDIT = PROJECT / "Saved/QualityUpgrade/user-assets-20261117"
PLAN_SHA = "4b863717cc080448ba62aa9434f3f27ec3e3095465108ae98cf0e9b1d6522bea"
NORMALIZATION_SHA = "412e02c8762f95c425dc0d2e19f9854c43225b539d88c8151e87661735572640"


def require(value, message):
    if not value:
        raise RuntimeError(message)


def sha(path):
    with Path(path).open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def snapshot(roots):
    return {str(path.resolve()): {"size": path.stat().st_size, "sha256": sha(path)} for root in roots if root.exists() for path in sorted(root.rglob("*")) if path.is_file()}


def value_json(value):
    if value is None or isinstance(value, (bool, int, str)):
        return value
    if isinstance(value, float):
        return value if math.isfinite(value) else str(value)
    if all(hasattr(value, axis) for axis in ("x", "y", "z")):
        return [float(value.x), float(value.y), float(value.z)]
    return str(value)[:2048]


def properties(value, names):
    result = {}
    for name in names:
        try:
            result[name] = value_json(value.get_editor_property(name))
        except Exception as error:
            result[name] = {"read_error": str(error)[:1024]}
    return result


def main():
    mesh_api = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    require(mesh_api is not None, "Full editor startup is required; use -ExecutePythonScript, not -run=pythonscript")
    plan_path = Path(os.environ.get("PAX_USER_SPACE_PLAN", str(AUDIT / "unreal-import-plan-v5.json")))
    output = Path(os.environ.get("PAX_USER_SPACE_INSPECTION_OUTPUT", str(AUDIT / "stage-v3-inspection-v1.json")))
    require(output.resolve().is_relative_to(AUDIT.resolve()) and output.resolve() != AUDIT.resolve() and not output.exists(), "Inspection output must be a NEW file inside the audit directory")
    require(sha(plan_path) == PLAN_SHA, "Inspection plan identity changed")
    plan = json.loads(plan_path.read_text(encoding="utf-8"))
    receipt_path = Path(plan["normalization_receipt"])
    require(sha(receipt_path) == NORMALIZATION_SHA == plan["normalization_receipt_sha256"], "Normalized-v4 receipt identity changed")
    normalized = json.loads(receipt_path.read_text(encoding="utf-8"))
    roles = [role for source in normalized["sources"] for role in source["roles"]]
    require(len(roles) == 9 and len({role["role"] for role in roles}) == 9, "Expected exact nine roles")
    require(plan["stage_root"] == "/Game/PaxImportStaging/UserSpace20261117_v3", "This diagnostic is limited to saved Stage-v3 assets")
    roots = [PROJECT / "Content/Pax", PROJECT / "Content/PaxImportStaging/UserSpace20261117_v3"]
    before = snapshot(roots)
    loaded = []
    for role in roles:
        package = plan["stage_root"] + "/Meshes/SM_User_" + role["role"]
        asset = unreal.EditorAssetLibrary.load_asset(package)
        loaded.append((role, package, asset))
    # Wait only for load-triggered compilation; no import/rebuild/save API is called.
    unreal.SystemLibrary.execute_console_command(None, "Editor.AsyncAssetCompilationFinishAll")
    results, errors = [], []
    build_names = ["remove_degenerates", "recompute_normals", "recompute_tangents", "use_mikk_t_space", "compute_weighted_normals", "build_reversed_index_buffer", "use_full_precision_u_vs", "generate_lightmap_u_vs", "build_scale3d"]
    reduction_names = ["percent_triangles", "percent_vertices", "max_num_of_triangles", "max_num_of_verts", "max_deviation", "pixel_error", "welding_threshold", "hard_angle_threshold", "base_lod_model", "termination_criterion", "recalculate_normals", "silhouette_importance", "texture_importance", "shading_importance"]
    for role, package, asset in loaded:
        row = {"role": role["role"], "objectPath": package + "." + package.rsplit("/", 1)[-1], "expected_triangles": [lod["mesh"]["triangles"] for lod in role["lods"]], "lods": []}
        try:
            require(isinstance(asset, unreal.StaticMesh), "Missing/wrong-class saved mesh: " + package)
            row["render_lod_count"] = asset.get_num_lods()
            row["source_model_count"] = mesh_api.get_lod_count(asset)  # GetNumSourceModels(), not private SourceModels access.
            row["source_model_indices"] = list(range(row["source_model_count"]))
            row["screen_sizes"] = list(mesh_api.get_lod_screen_sizes(asset))
            row["mesh_properties"] = properties(asset, ["lod_group", "auto_compute_lod_screen_size", "min_lod"])
            slots = list(asset.get_editor_property("static_materials"))
            row["material_slots"] = [{"index": index, "slot_name": str(slot.get_editor_property("material_slot_name")), "imported_slot_name": str(slot.get_editor_property("imported_material_slot_name")), "material": slot.get_editor_property("material_interface").get_path_name() if slot.get_editor_property("material_interface") else None} for index, slot in enumerate(slots)]
            for level in range(max(row["render_lod_count"], row["source_model_count"])):
                lod = {"level": level, "expected_triangles": row["expected_triangles"][level] if level < 3 else None}
                if level < row["render_lod_count"]:
                    lod.update({"render_triangles": asset.get_num_triangles(level), "render_vertices": asset.get_num_vertices(level), "render_uv_channels": asset.get_num_tex_coords(level), "sections": asset.get_num_sections(level)})
                    lod["section_material_indices"] = [mesh_api.get_lod_material_slot(asset, level, section) for section in range(lod["sections"])]
                    lod["triangle_delta_render_minus_expected"] = lod["render_triangles"] - lod["expected_triangles"] if lod["expected_triangles"] is not None else None
                if level < row["source_model_count"]:
                    lod["source_uv_channels"] = mesh_api.get_num_uv_channels(asset, level)
                    lod["build_settings"] = properties(mesh_api.get_lod_build_settings(asset, level), build_names)
                    lod["reduction_settings"] = properties(mesh_api.get_lod_reduction_settings(asset, level), reduction_names)
                    # Reflected read accessor loads/caches a transient description only.
                    description = asset.get_static_mesh_description(level)
                    lod["source_description"] = None if description is None else {"triangles": description.get_triangle_count(), "vertices": description.get_vertex_count(), "polygons": description.get_polygon_count()}
                row["lods"].append(lod)
            row["all_render_counts_match_expected"] = row["render_lod_count"] == 3 and [lod.get("render_triangles") for lod in row["lods"]] == row["expected_triangles"]
        except Exception as error:
            row["inspection_error"] = str(error)[:4096]
            errors.append({"role": role["role"], "error": str(error)[:4096]})
        results.append(row)
    after = snapshot(roots)
    unchanged = before == after
    require(sha(plan_path) == PLAN_SHA and sha(receipt_path) == NORMALIZATION_SHA, "Inspection inputs changed during reading")
    result = {"schema": "pax-user-space-stage-readonly-inspection-v1", "completed_utc": datetime.datetime.now(datetime.timezone.utc).isoformat(), "script_sha256": sha(SCRIPT), "plan_sha256": PLAN_SHA, "normalization_receipt_sha256": NORMALIZATION_SHA, "stage_root": plan["stage_root"], "inspection_completed": len(results) == 9 and not errors and unchanged, "all_render_counts_match_expected": all(row.get("all_render_counts_match_expected", False) for row in results), "assets": results, "errors": errors, "protected_roots": [str(root) for root in roots], "protected_before": before, "protected_after": after, "protected_content_and_stage_bytes_unchanged": unchanged, "source_models_api_limit": "Indices/count and per-LOD reflected getters only. Private SourceModels has Getter=None and is never accessed. Source-description reads may populate transient caches; no asset Modify/PostEditChange/Build/Import/Save is invoked.", "evidence_limit": "Diagnostic of saved editor mesh render/source data. Not stage approval, canonical admission, cooked runtime, shader validity, visual or performance acceptance."}
    output.parent.mkdir(parents=True, exist_ok=True)
    with output.open("x", encoding="utf-8", newline="\n") as stream:
        json.dump(result, stream, ensure_ascii=False, indent=2)
        stream.write("\n")
    unreal.log("[PaxUserStageInspect] " + json.dumps({"output": str(output), "sha256": sha(output), "inspection_completed": result["inspection_completed"], "all_render_counts_match_expected": result["all_render_counts_match_expected"], "counts": {row["role"]: [lod.get("render_triangles") for lod in row["lods"]] for row in results}, "errors": errors}))
    require(result["inspection_completed"], "Inspection API/byte-integrity failure; read the new diagnostic JSON")


if __name__ == "__main__":
    main()
