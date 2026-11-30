"""Read-only racial material graph/default diagnosis for the root-owned UE run.

No recompile, statistics, finish-compilation, console, set/save/import/export or
asset-creation API is called. Loading assets can naturally request shaders in UE;
this script does not wait for or repair them. Output is JSON under Saved only.

MEL.get_statistics is intentionally excluded: the installed UE5.8 implementation
submits shader jobs and FinishCompilation (MaterialEditingLibrary.cpp:2123-2127).
UMaterial::IsCompiling/IsComplete/GetCompileErrors are not reflected Python APIs.
list_shaders is a declared compilation inventory, NOT shader residency/success.
"""
from pathlib import Path
import datetime
import hashlib
import json
import os


PROJECT = Path(__file__).resolve().parents[3]
MATERIALS = {
    "Organic": ("M_PaxOrganic", (0.075, 0.24, 0.12)),
    "Crystalline": ("M_PaxCrystal", (0.12, 0.17, 0.34)),
    "IndustrialReference": ("M_PaxHull", None),
}
VECTOR_NAMES = ("BaseColor", "BodyColor", "AccentColor")
SCALAR_NAMES = ("AccentStrength", "Roughness", "Metallic", "Specular")
ROOT_NAMES = ("MP_BASE_COLOR", "MP_EMISSIVE_COLOR", "MP_ROUGHNESS",
              "MP_METALLIC", "MP_SPECULAR", "MP_NORMAL")


def json_value(value):
    if value is None or isinstance(value, (str, bool, int, float)):
        return value
    if all(hasattr(value, name) for name in ("r", "g", "b", "a")):
        return [float(value.r), float(value.g), float(value.b), float(value.a)]
    if isinstance(value, (list, tuple)):
        return [json_value(item) for item in value]
    if hasattr(value, "get_path_name"):
        return str(value.get_path_name())
    try:
        return [json_value(item) for item in value]
    except TypeError:
        return str(value)


def attempt(function, *args):
    try:
        return json_value(function(*args))
    except Exception as error:
        return {"unavailable": type(error).__name__ + ": " + str(error)}


def digest(path):
    path = Path(path)
    return hashlib.sha256(path.read_bytes()).hexdigest() if path.is_file() else None


def reachable(root, graph):
    seen, pending = set(), [root] if root else []
    while pending:
        current = pending.pop()
        if current in seen:
            continue
        seen.add(current)
        pending.extend(name for name in graph.get(current, {}).get("upstream_nodes", []) if name)
    return sorted(seen)


def inspect_material(unreal, name, expected_body):
    mel, library = unreal.MaterialEditingLibrary, unreal.EditorAssetLibrary
    path = "/Game/Pax/Materials/" + name
    material = library.load_asset(path)
    result = {"path": path, "loaded": material is not None}
    if material is None:
        return result
    result["class"] = str(material.get_class().get_name())
    result["metadata_schema"] = str(library.get_metadata_tag(material, "PaxCampaignMaterialSchema"))
    result["properties"] = {
        key: attempt(material.get_editor_property, key) for key in (
            "material_domain", "blend_mode", "shading_model", "two_sided",
            "use_material_attributes", "used_with_instanced_static_meshes",
            "used_with_spline_meshes")
    }
    nodes = list(mel.get_material_expressions(material))
    graph, parameters = {}, {}
    for node in nodes:
        node_name, kind = str(node.get_name()), str(node.get_class().get_name())
        upstream = list(mel.get_inputs_for_material_expression(material, node))
        row = {"class": kind, "path": str(node.get_path_name()),
               "input_names": attempt(mel.get_material_expression_input_names, node),
               "output_names": attempt(mel.get_material_expression_output_names, node),
               "upstream_nodes": [str(source.get_name()) if source else None for source in upstream],
               "upstream_paths": [str(source.get_path_name()) if source else None for source in upstream],
               "upstream_output_names": [attempt(mel.get_input_node_output_name_for_material_expression,
                                                 node, source) if source else None for source in upstream]}
        if "Parameter" in kind:
            parameter = attempt(node.get_editor_property, "parameter_name")
            row["parameter"] = str(parameter)
            parameters.setdefault(str(parameter), []).append(node_name)
            if kind in ("MaterialExpressionScalarParameter", "MaterialExpressionVectorParameter"):
                row["default_value"] = attempt(node.get_editor_property, "default_value")
            if "Texture" in kind:
                row["texture"] = attempt(node.get_editor_property, "texture")
        if kind == "MaterialExpressionConstant":
            row["constant"] = attempt(node.get_editor_property, "r")
        graph[node_name] = row
    result["expression_count"] = len(nodes)
    result["graph"] = graph
    result["duplicate_parameter_names"] = {key: value for key, value in parameters.items() if len(value) > 1}
    result["vector_parameter_names"] = attempt(mel.get_vector_parameter_names, material)
    result["scalar_parameter_names"] = attempt(mel.get_scalar_parameter_names, material)
    result["resolved_defaults"] = {
        "vectors": {key: attempt(mel.get_material_default_vector_parameter_value, material, key) for key in VECTOR_NAMES},
        "scalars": {key: attempt(mel.get_material_default_scalar_parameter_value, material, key) for key in SCALAR_NAMES},
    }
    roots = {}
    for key in ROOT_NAMES:
        prop = getattr(unreal.MaterialProperty, key)
        root = mel.get_material_property_input_node(material, prop)
        root_name = str(root.get_name()) if root else None
        connected = reachable(root_name, graph)
        roots[key] = {"node": root_name, "path": str(root.get_path_name()) if root else None,
                      "output_name": attempt(mel.get_material_property_input_node_output_name, material, prop),
                      "reachable_nodes": connected,
                      "reachable_parameters": sorted({graph[node]["parameter"] for node in connected if node in graph and "parameter" in graph[node]})}
    result["roots"] = roots
    result["used_textures"] = attempt(mel.get_material_used_textures, material)
    result["declared_shaders"] = {
        "meaning": "Declared compilation inventory only; does not prove shader-map readiness or absence of errors.",
        "rows": [{"vertex_factory": str(info.vertex_factory_name), "shader_type": str(info.shader_type_name)}
                 for info in mel.list_shaders(material)],
    }
    result["shader_status"] = {
        "ready": None, "compiling": None, "compile_errors": None,
        "reason": "Native status/resource/error getters are not reflected to Python; deliberately no statistics/recompile/FinishAll call.",
    }
    if expected_body is not None:
        body = result["resolved_defaults"]["vectors"]["BodyColor"]
        result["expected_body_linear"] = list(expected_body)
        result["body_default_matches"] = isinstance(body, list) and len(body) >= 3 and all(abs(body[index] - expected_body[index]) < 1.e-5 for index in range(3))
        result["body_reaches_base_color"] = "BodyColor" in roots["MP_BASE_COLOR"]["reachable_parameters"]
        result["body_reaches_emissive"] = "BodyColor" in roots["MP_EMISSIVE_COLOR"]["reachable_parameters"]
        result["no_texture_samples"] = not any("TextureSample" in row["class"] for row in graph.values())
    return result


def main():
    import unreal
    stamp = datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%dT%H%M%S_%f")
    output = Path(os.environ.get("PAX_STYLE_DIAGNOSTIC_OUTPUT", str(PROJECT / "Saved/QualityUpgrade/style-material-diagnostic" / stamp)))
    output = output.resolve()
    saved = (PROJECT / "Saved").resolve()
    if not output.is_relative_to(saved):
        raise RuntimeError("Diagnostic output must stay inside project Saved")
    output.mkdir(parents=True, exist_ok=False)
    package_paths = [PROJECT / "Content/Pax/Materials" / (item[0] + ".uasset") for item in MATERIALS.values()]
    before = {str(path): digest(path) for path in package_paths}
    result = {"schema": 1, "utc": stamp, "read_only": True,
              "boundary": "Asset load + graph/default/declared-inventory reads only. No native shader-residency proof; root native capture/status test required.",
              "packages_before": before, "materials": {}}
    try:
        for style, (name, expected_body) in MATERIALS.items():
            try:
                result["materials"][style] = inspect_material(unreal, name, expected_body)
            except Exception as error:
                result["materials"][style] = {"diagnostic_error": type(error).__name__ + ": " + str(error)}
            unreal.log("[PaxStyleDiagnostic] " + style + " " + json.dumps({key: value for key, value in result["materials"][style].items() if key not in ("graph", "declared_shaders")}, ensure_ascii=False))
    finally:
        result["packages_after"] = {str(path): digest(path) for path in package_paths}
        result["package_bytes_unchanged"] = before == result["packages_after"]
        filename = output / "material-diagnostic.json"
        filename.write_text(json.dumps(result, indent=2, ensure_ascii=False), encoding="utf8")
        unreal.log("[PaxStyleDiagnostic] COMPLETE " + str(filename))
    if not result["package_bytes_unchanged"]:
        raise RuntimeError("A canonical material package changed during diagnostic; inspect external activity")


if __name__ == "__main__":
    main()
