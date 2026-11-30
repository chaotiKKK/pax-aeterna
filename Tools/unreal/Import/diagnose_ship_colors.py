"""Read-only imported mesh/material diagnosis; exports evidence only to Saved.

Native FBX export bridges editor MeshDescription/render color data without
enabling Geometry Script or modifying canonical assets. ExportSourceMesh reads
MeshDescription colors (FbxMainExport.cpp:4862/5135); render export reads the
actual LOD ColorVertexBuffer (same owning source:5413).
"""
from pathlib import Path
import datetime
import json
import os
import re
import unreal

PROJECT = Path(__file__).resolve().parents[3]


def expression_parameters():
    material = unreal.EditorAssetLibrary.load_asset("/Game/Pax/Materials/M_PaxHull")
    expressions = list(unreal.MaterialEditingLibrary.get_material_expressions(material))
    rows = []
    counts = {}
    for expression in expressions:
        kind = expression.get_class().get_name()
        if kind not in ("MaterialExpressionVectorParameter", "MaterialExpressionScalarParameter",
                        "MaterialExpressionTextureSampleParameter2D"):
            continue
        name = str(expression.get_editor_property("parameter_name"))
        counts[name] = counts.get(name, 0) + 1
        row = dict(expression=expression.get_name(), kind=kind, parameter=name)
        if kind == "MaterialExpressionVectorParameter":
            value = expression.get_editor_property("default_value")
            row["default"] = [value.r, value.g, value.b, value.a]
        elif kind == "MaterialExpressionScalarParameter":
            row["default"] = expression.get_editor_property("default_value")
        else:
            texture = expression.get_editor_property("texture")
            row["texture"] = texture.get_path_name() if texture else None
        rows.append(row)
    result = dict(expression_count=len(expressions), parameters=rows,
                  duplicate_names={name: count for name, count in counts.items() if count > 1})
    unreal.log("[PaxShipParameters] " + json.dumps(result))
    return result


def stage_materials(world):
    # Creates only a transient review stage in the caller-owned Editor world;
    # no level or asset is saved. The console uses the real production builder.
    unreal.SystemLibrary.execute_console_command(world, "Pax.LookDev 2")
    result = []
    actors = unreal.get_editor_subsystem(unreal.EditorActorSubsystem).get_all_level_actors()
    for actor in actors:
        if actor.get_class().get_name() != "PaxLookDevActor":
            continue
        for component in actor.get_components_by_class(unreal.StaticMeshComponent):
            if not component.get_name().startswith(("Concordia", "Korrath", "Hero")):
                continue
            slots = []
            for slot in range(component.get_num_materials()):
                material = component.get_material(slot)
                item = dict(slot=slot, material=material.get_path_name() if material else None,
                            dynamic=isinstance(material, unreal.MaterialInstanceDynamic))
                if isinstance(material, unreal.MaterialInstanceDynamic):
                    parent = material.get_editor_property("parent")
                    item["parent"] = parent.get_path_name() if parent else None
                    item["vectors"] = {}
                    for name in ("BaseColor", "AccentColor", "Color", "Accent"):
                        # Native MaterialInstanceDynamic.h:127 ScriptName explicitly
                        # maps K2_GetVectorParameterValue to GetVectorParameterValue.
                        value = material.get_vector_parameter_value(name)
                        item["vectors"][name] = [value.r, value.g, value.b, value.a]
                slots.append(item)
            item = dict(actor=actor.get_name(), component=component.get_name(), slots=slots)
            result.append(item)
            unreal.log("[PaxShipMID] " + json.dumps(item))
    if len(result) < 6:
        raise RuntimeError("Production LookDev command did not expose six review ship components")
    return result


def ascii_attributes(filename):
    text = Path(filename).read_text(encoding="utf8", errors="replace")
    geometries = list(re.finditer(r'Geometry:\s*-?\d+,\s*"([^"]+)"\s*,\s*"Mesh"\s*\{', text))
    results = []
    for index, match in enumerate(geometries):
        stop = geometries[index + 1].start() if index + 1 < len(geometries) else len(text)
        section = text[match.end():stop]
        colors = []
        for color_block in re.finditer(r'(?<!\w)Colors:\s*\*\d+\s*\{\s*a:\s*([^}]+)\}', section, re.S):
            values = [float(value) for value in color_block.group(1).replace("\n", "").replace("\r", "").split(",") if value.strip()]
            if len(values) % 4:
                raise RuntimeError("Malformed exported FBX color array")
            colors.extend(zip(values[0::4], values[1::4], values[2::4], values[3::4]))
        red = [color[0] for color in colors]
        normals = re.findall(r'(?<!\w)Normals:\s*\*(\d+)\s*\{', section)
        results.append(dict(geometry=match.group(1), color_count=len(colors),
                            red_min=min(red) if red else None, red_max=max(red) if red else None,
                            red_zero=sum(value < 0.01 for value in red),
                            red_one=sum(value > 0.99 for value in red),
                            normal_scalar_counts=[int(value) for value in normals]))
    return results


def export_attributes(mesh, filename, source):
    options = unreal.FbxExportOption()
    for name, value in dict(ascii=True, vertex_color=True, level_of_detail=not source,
                             collision=False, export_source_mesh=source,
                             bake_material_inputs=unreal.FbxMaterialBakeMode.DISABLED).items():
        options.set_editor_property(name, value)
    task = unreal.AssetExportTask()
    for name, value in dict(object=mesh, filename=str(filename), automated=True,
                             prompt=False, replace_identical=True, options=options).items():
        task.set_editor_property(name, value)
    if not unreal.Exporter.run_asset_export_task(task):
        raise RuntimeError("Could not export diagnostic FBX: " + str(filename))
    return ascii_attributes(filename)


def main():
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    unreal.SystemLibrary.execute_console_command(world, "Editor.AsyncAssetCompilationFinishAll")
    mesh_tools = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    output = PROJECT / "Saved/QualityUpgrade/ship-color-diagnostic" / datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%dT%H%M%S")
    output.mkdir(parents=True, exist_ok=True)
    result = dict(meshes={}, material={})
    if os.environ.get("PAX_SHIP_DIAGNOSTIC_MODE") == "mids":
        result["material"]["expressions"] = expression_parameters()
        result["stage_materials"] = stage_materials(world)
        filename = output / "stage-mids.json"
        filename.write_text(json.dumps(result, indent=2), encoding="utf8")
        unreal.log("[PaxShipMID] COMPLETE " + str(filename))
        return
    for name in ("CRV_Lance_01", "CRL_Vigil_01"):
        mesh = unreal.EditorAssetLibrary.load_asset("/Game/Pax/Ships/" + name)
        if mesh is None:
            raise RuntimeError("Ship missing: " + name)
        lods = []
        for lod in range(mesh.get_num_lods()):
            settings = mesh_tools.get_lod_build_settings(mesh, lod)
            lods.append(dict(lod=lod, triangles=mesh.get_num_triangles(lod),
                             uv_channels=mesh_tools.get_num_uv_channels(mesh, lod),
                             build_settings=settings.export_text()))
        item = dict(native_has_vertex_colors=mesh_tools.has_vertex_colors(mesh), lods=lods,
                    materials=[str(slot.get_editor_property("material_interface").get_path_name())
                               for slot in mesh.get_editor_property("static_materials")],
                    source_lod0=export_attributes(mesh, output / (name + "_source.fbx"), True),
                    render_lods=export_attributes(mesh, output / (name + "_render.fbx"), False))
        result["meshes"][name] = item
        unreal.log("[PaxShipColor] {} {}".format(name, json.dumps(item)))
    master = unreal.EditorAssetLibrary.load_asset("/Game/Pax/Materials/M_PaxHull")
    mel = unreal.MaterialEditingLibrary
    result["material"]["vector_parameters"] = [str(name) for name in mel.get_vector_parameter_names(master)]
    result["material"]["expressions"] = expression_parameters()
    for name in ("BaseColor", "AccentColor"):
        color = mel.get_material_default_vector_parameter_value(master, name)
        result["material"][name] = [color.r, color.g, color.b, color.a]
    result["material"]["textures"] = {}
    for name in mel.get_texture_parameter_names(master):
        texture = mel.get_material_default_texture_parameter_value(master, name)
        result["material"]["textures"][str(name)] = texture.get_path_name() if texture is not None else None
    result["stage_materials"] = stage_materials(world)
    filename = output / "diagnostic.json"
    filename.write_text(json.dumps(result, indent=2), encoding="utf8")
    unreal.log("[PaxShipColor] COMPLETE " + str(filename))


if __name__ == "__main__":
    main()
