"""Prepare the approved, hash-pinned local space sources using Blender 5.2.

This file is a preparation artifact. It does not launch Blender or another tool.
The coordinator invokes Blender with --background --factory-startup
--disable-autoexec --python-exit-code 1 --python THIS_FILE -- --plan PLAN.
Use --inspect-only --render first: its new inspection-v1 directory is separate
from the new normalized-v1 directory. Every invocation refuses existing output.
No source file or sealed source package is ever written.
"""
from __future__ import annotations

import argparse
import hashlib
import json
import math
from pathlib import Path
import re
import struct
import sys
from datetime import datetime, timezone

import bpy
from mathutils import Matrix, Vector


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def sha(path):
    with Path(path).open("rb") as stream:
        return hashlib.file_digest(stream, "sha256").hexdigest()


def json_new(path, data):
    path = Path(path)
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("x", encoding="utf-8", newline="\n") as stream:
        json.dump(data, stream, ensure_ascii=False, indent=2)
        stream.write("\n")


def bytes_new(path, data):
    path.parent.mkdir(parents=True, exist_ok=True)
    with path.open("xb") as stream:
        stream.write(data)


def safe_name(value):
    return re.sub(r"[^A-Za-z0-9_-]", "_", value)[:36] or "unnamed"


def verify_package(plan):
    root = Path(plan["source_package"])
    manifest_path = root / "manifest.json"
    receipt_path = root / "package-verification-receipt.json"
    require(sha(manifest_path) == plan["source_manifest_sha256"], "Source manifest changed")
    require(sha(receipt_path) == plan["source_receipt_sha256"], "Source receipt changed")
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    expected = {f["path"] for f in manifest["files"]} | {"manifest.json", "package-verification-receipt.json"}
    actual = {p.relative_to(root).as_posix() for p in root.rglob("*") if p.is_file()}
    require(actual == expected, "Sealed source package has extra or missing files")
    snapshot = {}
    for relative in sorted(expected):
        path = root / relative
        require(path.resolve().is_relative_to(root.resolve()), "Source path escaped package")
        detail = path.stat()
        snapshot[relative] = (detail.st_size, detail.st_mtime_ns, sha(path))
    for record in manifest["files"]:
        require(snapshot[record["path"]][0] == record["size_bytes"] and snapshot[record["path"]][2] == record["sha256"], "Source payload hash/size mismatch: " + record["path"])
    return snapshot


def read_glb(path):
    blob = path.read_bytes()
    require(len(blob) >= 20, "Truncated GLB")
    magic, version, total = struct.unpack_from("<4sII", blob)
    require(magic == b"glTF" and version == 2 and total == len(blob), "Invalid GLB header")
    document, binary, position = None, None, 12
    while position + 8 <= len(blob):
        length, kind = struct.unpack_from("<I4s", blob, position)
        start, end = position + 8, position + 8 + length
        require(end <= len(blob), "GLB chunk exceeds file")
        if kind == b"JSON":
            document = json.loads(blob[start:end].decode("utf-8").rstrip("\x00 \t\r\n"))
        elif kind == b"BIN\x00":
            binary = (start, length)
        position = end
    require(document is not None and binary is not None and position == len(blob), "Missing or malformed GLB chunks")
    require(all(not b.get("uri") for b in document.get("buffers", [])), "External/data URI buffers are outside this pinned plan")
    images = []
    for image in document.get("images", []):
        require("bufferView" in image and not image.get("uri"), "Only embedded bufferView images are supported")
        view = document["bufferViews"][image["bufferView"]]
        offset, length = view.get("byteOffset", 0), view["byteLength"]
        require(view.get("buffer", 0) == 0 and offset >= 0 and offset + length <= binary[1], "Image view exceeds embedded BIN")
        require(image.get("mimeType") in ("image/png", "image/jpeg"), "Unexpected embedded image encoding")
        images.append(blob[binary[0] + offset:binary[0] + offset + length])
    return document, images


def indexed_import_copy(path, output, source_id):
    """Preserve every original BIN byte; add nonvisual, collision-checked extras."""
    blob = path.read_bytes()
    chunks, position, original_document = [], 12, None
    while position + 8 <= len(blob):
        length, kind = struct.unpack_from("<I4s", blob, position)
        payload = blob[position + 8:position + 8 + length]
        require(len(payload) == length, "Invalid source chunk during identity derivation")
        chunks.append((kind, payload))
        if kind == b"JSON":
            original_document = json.loads(payload.decode("utf-8").rstrip("\x00 \t\r\n"))
        position += 8 + length
    require(original_document is not None and position == len(blob), "Missing indexed import document")
    document = json.loads(json.dumps(original_document))

    def stamp(item, fields):
        extra = item.setdefault("extras", {})
        require(isinstance(extra, dict), "Cannot add identity keys to non-object source extras without changing their meaning")
        for key, value in fields.items():
            require(key not in extra, "Source extras already contain our identity namespace")
            extra[key] = value

    for index, mesh in enumerate(document.get("meshes", [])):
        stamp(mesh, {"pax_import_source_mesh_index": index})
    for index, node in enumerate(document.get("nodes", [])):
        fields = {"pax_import_source_node_index": index}
        if "mesh" in node:
            fields["pax_import_source_mesh_index"] = node["mesh"]
        stamp(node, fields)
    for index, material in enumerate(document.get("materials", [])):
        stamp(material, {"pax_import_source_material_index": index})
    encoded = json.dumps(document, ensure_ascii=True, separators=(",", ":")).encode("utf-8")
    encoded += b" " * (-len(encoded) % 4)
    rebuilt = b"".join(struct.pack("<I4s", len(encoded if kind == b"JSON" else payload), kind) + (encoded if kind == b"JSON" else payload) for kind, payload in chunks)
    result = struct.pack("<4sII", b"glTF", 2, 12 + len(rebuilt)) + rebuilt
    target = output / "ImportSources" / f"{source_id}.indexed.glb"
    bytes_new(target, result)
    bin_hashes = [hashlib.sha256(payload).hexdigest() for kind, payload in chunks if kind == b"BIN\x00"]
    reread, cursor, derived_bin_hashes = target.read_bytes(), 12, []
    while cursor + 8 <= len(reread):
        length, kind = struct.unpack_from("<I4s", reread, cursor)
        if kind == b"BIN\x00":
            derived_bin_hashes.append(hashlib.sha256(reread[cursor + 8:cursor + 8 + length]).hexdigest())
        cursor += 8 + length
    require(cursor == len(reread) and bin_hashes == derived_bin_hashes, "Derived GLB BIN bytes changed")
    receipt = {"original_source": str(path), "original_sha256": hashlib.sha256(blob).hexdigest(), "derived_import_source": str(target), "derived_sha256": sha(target), "change": "Only collision-checked node/mesh/material extras index keys added; names, geometry, materials, transforms, texture bytes and every non-JSON chunk remain unchanged.", "source_bin_sha256": bin_hashes, "derived_bin_sha256": derived_bin_hashes, "bin_chunks_byte_identical": True}
    json_new(output / "Diagnostics" / f"{source_id}.identity-derivation.json", receipt)
    return target, receipt


def texture_uses(material, document):
    result = []

    def walk(value, path):
        if not isinstance(value, dict):
            return
        for key, child in value.items():
            current = path + [key]
            if key.endswith("Texture") and isinstance(child, dict) and "index" in child:
                texture = document["textures"][child["index"]]
                require("source" in texture, "Unsupported texture extension source")
                srgb = key in ("baseColorTexture", "emissiveTexture", "specularColorTexture", "sheenColorTexture", "diffuseTexture")
                result.append({"semantic": ".".join(current), "texture_index": child["index"], "image_index": texture["source"], "srgb": srgb, "texture_info": child, "sampler": document.get("samplers", [])[texture["sampler"]] if "sampler" in texture else {}})
            else:
                walk(child, current)

    walk(material, [])
    return result


def prepare_textures(document, encoded_images, source, output):
    uses = [texture_uses(material, document) for material in document.get("materials", [])]
    records, lookup, image_objects = [], {}, {}
    limit = source["texture_max_dimension"]
    for index, encoded in enumerate(encoded_images):
        usages = [u for group in uses for u in group if u["image_index"] == index]
        spaces = {u["srgb"] for u in usages} or {False}
        mime = document["images"][index]["mimeType"]
        extension = ".png" if mime == "image/png" else ".jpg"
        source_hash = hashlib.sha256(encoded).hexdigest()
        for srgb in sorted(spaces):
            label = "SRGB" if srgb else "Linear"
            target = output / "Textures" / source["id"] / f"I{index:02d}_{label}{extension}"
            require(not target.exists(), "Texture output already exists")
            # Same embedded-image decoding API as the locally installed glTF importer.
            decoded = bpy.data.images.new(f"PaxDecode_{index}_{label}", 8, 8)
            decoded.pack(data=encoded, data_len=len(encoded))
            decoded.source = "FILE"
            decoded.colorspace_settings.name = "sRGB" if srgb else "Non-Color"
            original_size = list(decoded.size)
            require(min(original_size) > 0, "Embedded image did not decode")
            resized = max(original_size) > limit
            if resized:
                factor = limit / max(original_size)
                new_size = [max(1, round(v * factor)) for v in original_size]
                # Image.scale operates on the native decoded buffer, without a view transform.
                decoded.scale(*new_size)
                target.parent.mkdir(parents=True, exist_ok=True)
                decoded.filepath_raw = str(target)
                decoded.file_format = "PNG" if extension == ".png" else "JPEG"
                decoded.save()
            else:
                new_size = original_size
                bytes_new(target, encoded)
            bpy.data.images.remove(decoded)
            final_image = bpy.data.images.load(str(target), check_existing=False)
            final_image.colorspace_settings.name = "sRGB" if srgb else "Non-Color"
            require(list(final_image.size) == new_size and max(final_image.size) <= limit, "Texture dimension validation failed")
            record = {"image_index": index, "source_image_name": document["images"][index].get("name"), "source_encoded_sha256": source_hash, "file": str(target), "sha256": sha(target), "source_dimensions": original_size, "dimensions": new_size, "srgb": srgb, "colorspace": "sRGB" if srgb else "Non-Color", "encoded_bytes_unchanged": not resized, "operation": "Blender Image.scale then native save; no view transform, crop or channel repacking" if resized else "Exact embedded PNG/JPEG byte copy", "source_usages": [u["semantic"] for u in usages if u["srgb"] == srgb]}
            if not resized:
                require(record["sha256"] == source_hash, "Unresized image bytes changed")
            records.append(record)
            lookup[(index, srgb)] = record
            image_objects[(source_hash, srgb)] = final_image
    # Preserve importer-generated shader wiring, UV transforms and channel links.
    for material in bpy.data.materials:
        if not material.use_nodes:
            continue
        for node in material.node_tree.nodes:
            original = getattr(node, "image", None)
            if original is None or not original.packed_file:
                continue
            original_hash = hashlib.sha256(original.packed_file.data).hexdigest()
            srgb = original.colorspace_settings.name not in ("Non-Color", "Raw")
            replacement = image_objects.get((original_hash, srgb))
            require(replacement is not None, "Imported image could not be mapped to its source semantic/colorspace")
            node.image = replacement
    for group in uses:
        for use in group:
            use["file"] = lookup[(use["image_index"], use["srgb"])]["file"]
    return records, uses


def triangle_count(obj):
    obj.data.calc_loop_triangles()
    return len(obj.data.loop_triangles)


def mesh_stats(obj):
    require(len(obj.data.vertices) > 0, "Empty mesh: " + obj.name)
    minimum, maximum = [float("inf")] * 3, [float("-inf")] * 3
    radius = 0.0
    for vertex in obj.data.vertices:
        point = obj.matrix_world @ vertex.co
        require(all(math.isfinite(value) for value in point), "Non-finite mesh vertex: " + obj.name)
        radius = max(radius, point.length)
        for axis in range(3):
            minimum[axis] = min(minimum[axis], point[axis])
            maximum[axis] = max(maximum[axis], point[axis])
    triangles = triangle_count(obj)
    counts = {}
    for triangle in obj.data.loop_triangles:
        index = triangle.material_index
        counts[index] = counts.get(index, 0) + 1
    return {"name": obj.name, "vertices": len(obj.data.vertices), "triangles": triangles, "bounds_metres": [minimum, maximum], "dimensions_metres": [maximum[i] - minimum[i] for i in range(3)], "max_vertex_radius_metres": radius, "uv_layers": [layer.name for layer in obj.data.uv_layers], "material_slots": [slot.material.name if slot.material else None for slot in obj.material_slots], "material_triangle_counts": [{"slot": index, "name": obj.material_slots[index].material.name if obj.material_slots[index].material else None, "triangles": count} for index, count in sorted(counts.items())], "matrix_world": [list(row) for row in obj.matrix_world], "pending_modifiers": len(obj.modifiers)}


def material_pool(document, source_id):
    pool = []
    for index, original in enumerate(document.get("materials", [])):
        original_name = original.get("name", f"Material_{index}")
        if original.get("_pax_implicit_gltf_default"):
            material = bpy.data.materials.new(original_name)
            material.use_nodes = True
            bsdf = material.node_tree.nodes.get("Principled BSDF")
            bsdf.inputs["Base Color"].default_value = (1, 1, 1, 1)
            bsdf.inputs["Metallic"].default_value = 1.0
            bsdf.inputs["Roughness"].default_value = 1.0
        else:
            candidates = [material for material in bpy.data.materials if material.get("pax_import_source_material_index") == index]
            require(len(candidates) == 1, f"Source material identity stamp is missing/ambiguous: index={index}, name={original_name}, actual={[m.name for m in candidates]}")
            material = candidates[0]
        material["pax_source_material_index"] = index
        material["pax_source_material_name"] = original_name
        material.name = f"{source_id}_M{index:02d}_{safe_name(original_name)}"
        pool.append(material)
    return pool


def source_mesh_mapping(original, document):
    object_index = original.get("pax_import_source_mesh_index")
    data_index = original.data.get("pax_import_source_mesh_index")
    require(object_index is None or data_index is None or int(object_index) == int(data_index), "Object/data source-index stamps disagree")
    index = object_index if object_index is not None else data_index
    require(index is not None and 0 <= int(index) < len(document["meshes"]), "No valid explicit source-mesh identity stamp: node=" + original.name + " mesh=" + original.data.name)
    return int(index), "derived_glb_explicit_extras_index"


def material_diagnostic(document, source_id, output):
    rows = []
    shape_references = {}
    for armature in list(bpy.context.scene.objects):
        if armature.type == "ARMATURE" and armature.pose:
            for bone in armature.pose.bones:
                if bone.custom_shape:
                    shape_references.setdefault(bone.custom_shape.as_pointer(), []).append(armature.name + "/" + bone.name)
    for obj in list(bpy.context.scene.objects):
        if obj.type != "MESH":
            continue
        try:
            index, method = source_mesh_mapping(obj, document)
            primitives = document["meshes"][index]["primitives"]
            mapping_error = None
        except Exception as error:
            index, method, primitives, mapping_error = None, None, [], str(error)[:1024]
        rows.append({"node": obj.name, "mesh_datablock": obj.data.name, "source_mesh_index": index, "source_identity_method": method, "source_mapping_error": mapping_error, "source_primitive_material_indices": [p.get("material") for p in primitives], "actual_slots": [{"slot": i, "material_name": material.name if material else None, "custom_source_index": material.get("pax_import_source_material_index") if material else None} for i, material in enumerate(obj.data.materials)], "polygon_count": len(obj.data.polygons), "hide_render": obj.hide_render, "hide_viewport": obj.hide_viewport, "parent": obj.parent.name if obj.parent else None, "collections": [c.name for c in obj.users_collection], "armature_custom_shape_references": shape_references.get(obj.as_pointer(), [])[:16], "object_custom_properties": {key: repr(obj[key])[:256] for key in list(obj.keys())[:32]}, "mesh_custom_properties": {key: repr(obj.data[key])[:256] for key in list(obj.data.keys())[:32]}})
    missing = [{"mesh_index": index, "mesh_name": mesh.get("name"), "primitive": primitive_index} for index, mesh in enumerate(document["meshes"]) for primitive_index, primitive in enumerate(mesh["primitives"]) if primitive.get("material") is None]
    report = {"source_id": source_id, "source_declared_material_count": len(document["materials"]), "source_materials": [{"index": i, "name": m.get("name")} for i, m in enumerate(document["materials"])], "source_meshes": [{"index": i, "name": m.get("name"), "primitive_materials": [p.get("material") for p in m["primitives"]]} for i, m in enumerate(document["meshes"])], "source_mesh_nodes": [{"index": i, "name": n.get("name"), "mesh_index": n["mesh"]} for i, n in enumerate(document["nodes"]) if "mesh" in n], "missing_material_primitives": missing, "imported_mesh_objects": rows, "unmatched_blender_meshes": [r["node"] for r in rows if r["source_mesh_index"] is None], "diagnostic_limit": "At most 512 mesh objects,32 custom keys per object/datablock,256 chars per value,16 bone-shape references; no image data or pixels logged"}
    require(len(rows) <= 512, "Material diagnostic exceeds this bounded source plan")
    target = output / "Diagnostics" / f"{source_id}.materials.json"
    json_new(target, report)
    print(json.dumps({"material_diagnostic": str(target), "source_id": source_id, "declared_materials": len(document["materials"]), "missing_material_primitives": len(missing), "mesh_objects": len(rows), "unmatched_meshes": report["unmatched_blender_meshes"][:16], "none_slots": sum(s["material_name"] is None for r in rows for s in r["actual_slots"]), "meshes_without_slots": sum(not r["actual_slots"] for r in rows)}), flush=True)
    return report


def add_explicit_implicit_default(document, source):
    missing = [(mesh_index, primitive_index) for mesh_index, mesh in enumerate(document["meshes"]) for primitive_index, primitive in enumerate(mesh["primitives"]) if primitive.get("material") is None]
    document["_pax_source_declared_material_count"] = len(document["materials"])
    if not missing:
        return None
    require(source.get("explicit_implicit_default_material") is True, "Source omits material on primitives; an explicit provenance-labeled glTF default slot must be enabled in the reviewed plan")
    index = len(document["materials"])
    document["materials"].append({"name": "Implicit_glTF_Default", "_pax_implicit_gltf_default": True, "_pax_reason": "These original source primitives omit the optional material field. This is an explicit representation of their glTF default semantics; not a replacement for any declared source material.", "_pax_source_primitives": [{"mesh_index": m, "primitive": p} for m, p in missing], "pbrMetallicRoughness": {"baseColorFactor": [1, 1, 1, 1], "metallicFactor": 1, "roughnessFactor": 1}, "emissiveFactor": [0, 0, 0], "alphaMode": "OPAQUE", "doubleSided": False})
    document["_pax_implicit_material_pool_index"] = index
    return index


def static_parts(pool, pose_frame, document):
    scene = bpy.context.scene
    scene.frame_set(pose_frame)
    bpy.context.view_layer.update()
    graph = bpy.context.evaluated_depsgraph_get()
    originals = list(scene.objects)
    parts, receipts, actual_node_indices, actual_mesh_indices = [], [], [], []
    for original in originals:
        if original.type != "MESH":
            continue
        evaluated = original.evaluated_get(graph)
        mesh = bpy.data.meshes.new_from_object(evaluated, preserve_all_data_layers=True, depsgraph=graph)
        world = evaluated.matrix_world.copy()
        mesh.transform(world)
        if world.determinant() < 0:
            import bmesh
            bm = bmesh.new()
            bm.from_mesh(mesh)
            bmesh.ops.reverse_faces(bm, faces=list(bm.faces))
            bm.to_mesh(mesh)
            bm.free()
        mesh.update()
        part = bpy.data.objects.new("Static_" + original.name, mesh)
        scene.collection.objects.link(part)
        part["pax_source_node"] = original.name
        part["pax_source_matrix"] = [number for row in world for number in row]
        require(len(mesh.uv_layers) > 0, "Source part lost its UV layers: " + original.name)
        source_mesh_index, identity_method = source_mesh_mapping(original, document)
        source_node_index = original.get("pax_import_source_node_index")
        require(source_node_index is not None and document["nodes"][int(source_node_index)].get("mesh") == source_mesh_index, "Source mesh-instance node identity missing or inconsistent: " + original.name)
        part["pax_source_node_index"] = int(source_node_index)
        actual_node_indices.append(int(source_node_index))
        actual_mesh_indices.append(source_mesh_index)
        primitives = document["meshes"][source_mesh_index]["primitives"]
        require(all(p.get("mode", 4) == 4 and not any(k.startswith("COLOR_") for k in p.get("attributes", {})) for p in primitives), "This pinned material mapping requires triangle primitives without vertex-color variants")
        source_indices = [p.get("material") for p in primitives]
        actual_slots = list(mesh.materials)
        if not actual_slots:
            require(all(i is None for i in source_indices), "Materialless imported mesh conflicts with explicit source materials: " + original.name)
            slot_source_indices = [None]
        else:
            require(len(actual_slots) == len(source_indices), "Importer primitive/slot order mismatch: node=" + original.name + " mesh=" + original.data.name + " slots=" + str([m.name if m else None for m in actual_slots]) + " source_indices=" + str(source_indices))
            slot_source_indices = source_indices
        resolved = []
        for index in slot_source_indices:
            if index is None:
                index = document.get("_pax_implicit_material_pool_index")
                require(index is not None, "Implicit source material has not been explicitly represented")
            require(0 <= index < len(pool), "Source material index outside the declared/explicit-default pool")
            resolved.append(index)
        polygon_materials = [resolved[polygon.material_index] for polygon in mesh.polygons]
        mesh.materials.clear()
        for material in pool:
            mesh.materials.append(material)
        for polygon, material_index in zip(mesh.polygons, polygon_materials):
            polygon.material_index = material_index
        parts.append(part)
        receipts.append({"source_node": original.name, "source_node_index": int(source_node_index), "source_mesh_index": source_mesh_index, "source_identity_method": identity_method, "source_primitive_material_indices": source_indices, "imported_slot_names_before_mapping": [m.name if m else None for m in actual_slots], "resolved_slot_to_material_pool_indices": resolved, "world_matrix_baked": [list(row) for row in world], "source_had_armature_modifier": any(m.type == "ARMATURE" for m in original.modifiers), "static_evaluated_pose_frame": pose_frame, "mesh": mesh_stats(part)})
    require(parts, "No source meshes imported")
    reachable = set()

    def visit(index):
        if index in reachable:
            return
        reachable.add(index)
        for child in document["nodes"][index].get("children", []):
            visit(child)

    for index in document["scenes"][document.get("scene", 0)].get("nodes", []):
        visit(index)
    expected_node_indices = sorted(index for index in reachable if "mesh" in document["nodes"][index])
    require(sorted(actual_node_indices) == expected_node_indices, "Source default-scene mesh instances were lost, duplicated or added")
    expected_primitives, expected_triangles = 0, 0
    for index in expected_node_indices:
        source_mesh = document["meshes"][document["nodes"][index]["mesh"]]
        expected_primitives += len(source_mesh["primitives"])
        for primitive in source_mesh["primitives"]:
            accessor = primitive.get("indices", primitive["attributes"]["POSITION"])
            expected_triangles += document["accessors"][accessor]["count"] // 3
    actual_triangles = sum(triangle_count(part) for part in parts)
    require(actual_triangles == expected_triangles, "Static source-instance triangle count changed before normalization/decimation")
    validation = {"mesh_instances": len(parts), "unique_source_mesh_indices": len(set(actual_mesh_indices)), "source_primitive_slots": expected_primitives, "source_instance_triangles": expected_triangles, "actual_static_triangles": actual_triangles, "all_default_scene_mesh_node_indices_preserved": True, "no_unstamped_blender_helpers_in_geometry": True, "bone_shape_policy": "Importer-generated bone shapes disabled only after actual inspection-v3 proved both unmatched Icospheres are custom_shape helpers; original skin/mesh nodes are retained and evaluated."}
    for original in originals:
        bpy.data.objects.remove(original, do_unlink=True)
    return parts, receipts, validation


def select_parts(parts, node_names, node_indices=None):
    if node_indices is not None:
        selected = [p for p in parts if p["pax_source_node_index"] in node_indices]
        require({p["pax_source_node_index"] for p in selected} == set(node_indices), "Reviewed source node-index selection is incomplete")
        require(node_names is None or {p["pax_source_node"] for p in selected} == set(node_names), "Reviewed node-index/name selection disagrees")
        return selected
    if node_names is None:
        return list(parts)
    selected = [p for p in parts if p["pax_source_node"] in node_names]
    require({p["pax_source_node"] for p in selected} == set(node_names), "Expected source nodes missing: " + str(node_names))
    return selected


def normalization(reference_parts):
    lower, upper = [float("inf")] * 3, [float("-inf")] * 3
    for obj in reference_parts:
        for vertex in obj.data.vertices:
            for axis in range(3):
                lower[axis] = min(lower[axis], vertex.co[axis])
                upper[axis] = max(upper[axis], vertex.co[axis])
    center = Vector([(lower[i] + upper[i]) * .5 for i in range(3)])
    radius = max((vertex.co - center).length for obj in reference_parts for vertex in obj.data.vertices)
    require(math.isfinite(radius) and radius > 1e-9, "Degenerate normalization reference")
    scale = 1.0 / radius
    matrix = Matrix.Scale(scale, 4) @ Matrix.Translation(-center)
    return matrix, {"source_center_metres": list(center), "source_reference_radius_metres": radius, "uniform_scale": scale, "normalized_reference_radius_metres": 1.0, "normalized_reference_radius_ue_centimetres": 100.0, "matrix_baked": [list(row) for row in matrix], "pivot": [0, 0, 0], "radius_definition": "Maximum source vertex distance from reference-part bounds center, before decimation. All LODs retain this same scale; Saturn rings use the Saturn core reference without separate normalization."}


def activate_only(objects):
    bpy.ops.object.select_all(action="DESELECT")
    for obj in objects:
        obj.hide_set(False)
        obj.select_set(True)
    bpy.context.view_layer.objects.active = objects[0]


def duplicate_part(original, matrix, name):
    copy = bpy.data.objects.new(name, original.data.copy())
    bpy.context.scene.collection.objects.link(copy)
    copy.data.transform(matrix)
    copy.data.update()
    return copy


def weld_exact_sun_copy(obj, policy):
    """Exact-position-only derived repair, with source-corner UV identities."""
    import bmesh
    from array import array
    mesh = obj.data
    before_vertices, before_triangles = len(mesh.vertices), triangle_count(obj)
    require(before_vertices == policy["source_vertices"] and before_triangles == policy["source_triangles"], "Sun weld source counts differ from its actual topology proof")
    require(all(p.loop_total == 3 for p in mesh.polygons), "Exact Sun repair requires the proved triangle topology")
    before_slots = [material.name for material in mesh.materials]
    require(len(before_slots) == 1 and all(p.material_index == 0 for p in mesh.polygons), "Proved Sun repair is limited to its one original material slot")
    before_uvs = {}
    for layer in mesh.uv_layers:
        values = array("f", [0.]) * (len(mesh.loops) * 2)
        layer.data.foreach_get("uv", values)
        before_uvs[layer.name] = values
    require(before_uvs, "Sun repair requires source corner UVs")
    corner_count = len(mesh.loops)
    layer_name = "pax_original_corner_id"
    require(mesh.attributes.get(layer_name) is None, "Source already contains our temporary corner-ID namespace")
    bm = bmesh.new()
    bm.from_mesh(mesh)
    corner_ids = bm.loops.layers.int.new(layer_name)
    bm_uvs = {name: bm.loops.layers.uv.get(name) for name in before_uvs}
    require(all(bm_uvs.values()), "BMesh intake lost a source UV layer")
    # Establish IDs from the actual imported Mesh loops, not a new UV unwrap.
    bm.faces.ensure_lookup_table()
    require(len(bm.faces) == len(mesh.polygons), "BMesh intake changed face count")
    for polygon, face in zip(mesh.polygons, bm.faces):
        require(len(face.loops) == 3 and face.material_index == polygon.material_index, "BMesh intake changed face/material order")
        for source_loop, loop in zip(polygon.loop_indices, face.loops):
            source_vertex = mesh.vertices[mesh.loops[source_loop].vertex_index]
            require(tuple(loop.vert.co) == tuple(source_vertex.co), "BMesh intake changed a source corner position")
            loop[corner_ids] = source_loop
            for name, values in before_uvs.items():
                require(tuple(loop[bm_uvs[name]].uv) == (values[source_loop * 2], values[source_loop * 2 + 1]), "BMesh intake changed an original UV corner")
    first_at_position, targetmap = {}, {}
    for vertex in bm.verts:
        position = tuple(vertex.co)
        if position in first_at_position:
            targetmap[vertex] = first_at_position[position]
        else:
            first_at_position[position] = vertex
    require(len(first_at_position) == policy["exact_unique_positions"], "Derived Sun's exact position count differs from proof; no tolerance/rounding is permitted")
    bmesh.ops.weld_verts(bm, targetmap=targetmap)
    require(len(bm.verts) == policy["exact_unique_positions"] and len(bm.faces) == before_triangles, "Exact welding changed triangle count or failed its exact vertex target")
    require(all(tuple(v.co) in first_at_position for v in bm.verts), "Exact welding introduced a new vertex position")
    bm.normal_update()  # Approved for this unlit Sun with no normal map.
    bm.to_mesh(mesh)
    bm.free()
    mesh.update()
    require(len(mesh.vertices) == policy["exact_unique_positions"] and triangle_count(obj) == before_triangles, "Sun repair output count changed")
    require([material.name for material in mesh.materials] == before_slots, "Sun repair changed its material slots")
    require(all(p.material_index == 0 for p in mesh.polygons), "Sun repair changed a source face's material assignment")
    ids_attribute = mesh.attributes.get(layer_name)
    require(ids_attribute is not None and ids_attribute.domain == "CORNER", "Source corner IDs did not survive exact welding")
    ids = array("i", [0]) * len(mesh.loops)
    ids_attribute.data.foreach_get("value", ids)
    require(len(ids) == corner_count, "Sun repair changed corner count")
    seen = bytearray(corner_count)
    for value in ids:
        require(0 <= value < corner_count and not seen[value], "Source UV corner was lost or duplicated")
        seen[value] = 1
    require(all(seen), "A source corner ID is missing")
    uv_proofs = []
    for name, original in before_uvs.items():
        layer = mesh.uv_layers.get(name)
        require(layer is not None, "Sun repair removed an original UV layer")
        actual = array("f", [0.]) * (corner_count * 2)
        layer.data.foreach_get("uv", actual)
        restored_order = array("f", [0.]) * (corner_count * 2)
        for loop_index, source_id in enumerate(ids):
            restored_order[source_id * 2] = actual[loop_index * 2]
            restored_order[source_id * 2 + 1] = actual[loop_index * 2 + 1]
        before_hash = hashlib.sha256(original.tobytes()).hexdigest()
        after_hash = hashlib.sha256(restored_order.tobytes()).hexdigest()
        require(before_hash == after_hash, "Exact Sun weld changed a per-corner UV float")
        uv_proofs.append({"layer": name, "before_source_corner_order_sha256": before_hash, "after_restored_source_corner_order_sha256": after_hash, "all_corners_preserved_bit_exact_float32": True})
    # Corner→material identity also survives even if BMesh changes face order.
    for polygon in mesh.polygons:
        original_faces = {ids[index] // 3 for index in polygon.loop_indices}
        require(len(original_faces) == 1, "Sun repair mixed corners from different original faces")
    mesh.attributes.remove(ids_attribute)
    return {"operation": "BMesh weld_verts with targetmap keyed ONLY by exact existing position tuples; no epsilon or position rounding", "source_topology_receipt": policy["topology_receipt"], "source_topology_receipt_sha256": policy["topology_receipt_sha256"], "before_vertices": before_vertices, "after_vertices": len(mesh.vertices), "before_triangles": before_triangles, "after_triangles": triangle_count(obj), "all_vertex_positions_from_original_exact_set": True, "position_tolerance": 0, "material_slots_before_after": before_slots, "uv_corner_proofs": uv_proofs, "normal_policy": "Derived Sun normals may be recalculated; runtime is explicitly UNLIT and source has no normal map. No normal equivalence is claimed.", "source_files_or_pixels_modified": False}


def reduce_to_budget(obj, target):
    steps = []
    source_uv_layers = [layer.name for layer in obj.data.uv_layers]
    target = max(4, int(target))
    correction = 1.0
    for attempt in range(7):
        count = triangle_count(obj)
        if count <= target:
            break
        activate_only([obj])
        modifier = obj.modifiers.new("PaxBudgetCollapse", "DECIMATE")
        modifier.decimate_type = "COLLAPSE"
        modifier.ratio = max(0.00001, min(.999, target / count * correction))
        modifier.use_collapse_triangulate = True
        ratio = modifier.ratio
        bpy.ops.object.modifier_apply(modifier=modifier.name)
        after = triangle_count(obj)
        step = {"object": obj.name, "attempt": attempt + 1, "before": count, "target": target, "ratio": ratio, "after": after}
        steps.append(step)
        print("[PaxUserAssets.Decimate] " + json.dumps(step), flush=True)
        require(after > 0, "Decimation removed the mesh: " + json.dumps(step))
        require(after <= count, "Decimation unexpectedly increased geometry: " + json.dumps(step))
        # No-progress may be discrete topology/ratio behavior; that cause is not
        # assumed. Try a bounded stronger ratio, retaining the exact final cap.
        correction = correction * .75 if after == count else .995
    require(triangle_count(obj) <= target, "Geometry budget not met: " + obj.name)
    require(source_uv_layers and [layer.name for layer in obj.data.uv_layers] == source_uv_layers, "Decimation lost or reordered source UV layers")
    return steps


def remap_slots(obj, selected_pool):
    index_by_material = {material.as_pointer(): index for index, material in enumerate(selected_pool)}
    old = list(obj.data.materials)
    mapped = [index_by_material[old[poly.material_index].as_pointer()] for poly in obj.data.polygons]
    obj.data.materials.clear()
    for material in selected_pool:
        obj.data.materials.append(material)
    for polygon, index in zip(obj.data.polygons, mapped):
        polygon.material_index = index


def joined(name, objects, selected_pool):
    for obj in objects:
        remap_slots(obj, selected_pool)
    activate_only(objects)
    if len(objects) > 1:
        require("FINISHED" in bpy.ops.object.join(), "Could not join static mesh parts")
    result = bpy.context.object
    result.name = name
    result.matrix_world = Matrix.Identity(4)
    activate_only([result])
    triangulate = result.modifiers.new("PaxExplicitTriangles", "TRIANGULATE")
    bpy.ops.object.modifier_apply(modifier=triangulate.name)
    remap_slots(result, selected_pool)
    require([slot.material for slot in result.material_slots] == selected_pool, "Material slot order changed")
    return result


PROTECTED_CORNER_ID = "pax_protected_source_corner"


def protected_corner_ids(obj, first_id=None):
    require(obj.data.attributes.get(PROTECTED_CORNER_ID) is None, "Protected-corner identity already exists")
    attribute = obj.data.attributes.new(PROTECTED_CORNER_ID, "INT", "CORNER")
    for index, value in enumerate(attribute.data):
        value.value = -1 if first_id is None else first_id + index


def protected_snapshot(objects):
    """Record normalized source corners; integer IDs survive only copy/join."""
    corners, faces, next_id = {}, set(), 0
    for obj in objects:
        mesh = obj.data
        require(all(len(p.loop_indices) == 3 for p in mesh.polygons), "Protected source parts must already be triangles")
        protected_corner_ids(obj, next_id)
        normals = mesh.corner_normals
        for polygon in mesh.polygons:
            face_ids = tuple(next_id + index for index in polygon.loop_indices)
            faces.add(face_ids)
            for index in polygon.loop_indices:
                corners[next_id + index] = (tuple(mesh.vertices[mesh.loops[index].vertex_index].co), polygon.material_index, tuple(normals[index].vector), {layer.name: tuple(layer.data[index].uv) for layer in mesh.uv_layers})
        next_id += len(mesh.loops)
    require(len(corners) == next_id and len(faces) * 3 == next_id, "Protected source-corner identity is incomplete")
    return {"corners": corners, "faces": faces, "triangles": len(faces)}


def verify_protected_snapshot(obj, expected):
    mesh = obj.data
    attribute = mesh.attributes.get(PROTECTED_CORNER_ID)
    require(attribute is not None, "Joined LOD lost protected-corner IDs")
    ids = [value.value for value in attribute.data]
    seen, faces = set(), set()
    before_hash, after_hash = hashlib.sha256(), hashlib.sha256()
    maximum_normal_component_delta = 0.0
    normals = mesh.corner_normals
    for polygon in mesh.polygons:
        protected = [ids[index] for index in polygon.loop_indices if ids[index] >= 0]
        if not protected:
            continue
        require(len(protected) == 3 and len(polygon.loop_indices) == 3, "Protected source face mixed with reduced geometry")
        # Joining can rotate the first corner but must not reverse winding.
        start = protected.index(min(protected))
        face_ids = tuple(protected[start:] + protected[:start])
        require(face_ids in expected["faces"] and face_ids not in faces, "Protected source face/winding changed")
        faces.add(face_ids)
        for index in polygon.loop_indices:
            source_id = ids[index]
            require(source_id in expected["corners"] and source_id not in seen, "Protected corner duplicated or unknown")
            seen.add(source_id)
            position, material, normal, uvs = expected["corners"][source_id]
            actual_position = tuple(mesh.vertices[mesh.loops[index].vertex_index].co)
            require(actual_position == position and polygon.material_index == material, "Protected position or material changed")
            require(all(layer in mesh.uv_layers and tuple(mesh.uv_layers[layer].data[index].uv) == uv for layer, uv in uvs.items()), "Protected per-corner UV changed")
            maximum_normal_component_delta = max(maximum_normal_component_delta, *(abs(a - b) for a, b in zip(normals[index].vector, normal)))
    require(seen == set(expected["corners"]) and faces == expected["faces"], "Protected source geometry was omitted")
    require(maximum_normal_component_delta <= 1e-5, "Joining changed protected source normals beyond float roundoff")
    # Identical source-ID ordering makes these float32 payload hashes comparable.
    actual_by_id = {ids[index]: index for index in range(len(ids)) if ids[index] >= 0}
    for source_id, (position, material, normal, uvs) in sorted(expected["corners"].items()):
        index = actual_by_id[source_id]
        before_hash.update(struct.pack("<i3fi", source_id, *position, material))
        after_hash.update(struct.pack("<i3fi", source_id, *mesh.vertices[mesh.loops[index].vertex_index].co, material))
        for name, uv in sorted(uvs.items()):
            before_hash.update(name.encode("utf-8") + b"\0" + struct.pack("<2f", *uv))
            after_hash.update(name.encode("utf-8") + b"\0" + struct.pack("<2f", *mesh.uv_layers[name].data[index].uv))
    require(before_hash.digest() == after_hash.digest(), "Protected position/material/UV payload hash changed")
    mesh.attributes.remove(attribute)
    return {"protected_triangles": len(faces), "protected_corners": len(seen), "positions_materials_uvs_bit_exact_float32": True, "source_corner_payload_sha256": before_hash.hexdigest(), "final_lod_corner_payload_sha256": after_hash.hexdigest(), "face_identity_and_winding_preserved": True, "maximum_normal_component_delta": maximum_normal_component_delta, "normal_component_tolerance": 1e-5, "normal_policy": "Source split normals copied without intentional alteration; only bounded floating-point join roundoff is allowed."}


def role_meshes_with_protected_parts(selected, selected_pool, indices, role, matrix, ratios):
    """Keep the approved small panel assemblies intact at every LOD."""
    policy = role["preserve_source_parts_all_lods"]
    require(role["name"] == "ISS", "Whole-part preservation is authorized only for ISS")
    require(sha(Path(policy["area_diagnostic"])) == policy["area_diagnostic_sha256"], "ISS panel area proof changed")
    protected_ids = set(policy["source_node_indices"])
    protected = [part for part in selected if part["pax_source_node_index"] in protected_ids]
    matching_ids = {part["pax_source_node_index"] for part in selected if any(part.data.materials[polygon.material_index]["pax_source_material_index"] == policy["source_material_index"] for polygon in part.data.polygons)}
    require(protected_ids == matching_ids == {p["pax_source_node_index"] for p in protected}, "ISS protected node IDs no longer exactly match source material usage")
    protected_count = sum(triangle_count(part) for part in protected)
    require(len(protected) == policy["source_part_count"] and protected_count == policy["source_triangles"], "ISS protected source-part triangle count changed")
    templates = [duplicate_part(part, matrix, "ISS_ProtectedTemplate" + str(part["pax_source_node_index"])) for part in protected]
    for obj in templates:
        remap_slots(obj, selected_pool)
    expected = protected_snapshot(templates)
    reducible = [part for part in selected if part["pax_source_node_index"] not in protected_ids]
    require(reducible and protected_count < role["lod0_triangle_max"], "ISS preserved parts leave no reduction budget")
    cable = []
    for part in reducible:
        part.data.calc_loop_triangles()
        matches = {index for index, material in enumerate(part.data.materials) if re.search(role["cable_material_pattern"], material.get("pax_source_material_name", ""), re.IGNORECASE)}
        if sum(t.material_index in matches for t in part.data.loop_triangles) >= triangle_count(part) * .8:
            cable.append(part)
    rest_budget = role["lod0_triangle_max"] - protected_count
    cable_total = sum(triangle_count(part) for part in cable)
    cable_budget = min(cable_total, role["cable_triangle_max"])
    non_cable_total = sum(triangle_count(part) for part in reducible if part not in cable)
    require(not cable_total or rest_budget > cable_budget, "ISS cable reservation exceeds remaining budget")
    rate = min(1.0, (rest_budget - cable_budget) / non_cable_total) if non_cable_total else 1.0
    temporary, reductions = [], []
    for part in reducible:
        copied = duplicate_part(part, matrix, "ISS_ReduciblePart" + str(part["pax_source_node_index"]))
        count = triangle_count(copied)
        target = min(count, max(4, math.floor(count * (cable_budget / cable_total if part in cable else rate))))
        steps = reduce_to_budget(copied, target) if count > target else []
        reductions.append({"source_node": part["pax_source_node"], "source_node_index": part["pax_source_node_index"], "before": count, "target": target, "after": triangle_count(copied), "cable_budget_applied": part in cable, "protected_all_lods": False, "steps": steps})
        temporary.append(copied)
    require(sum(row["after"] for row in reductions if row["cable_budget_applied"]) <= role["cable_triangle_max"], "ISS cable-part sub-budget was exceeded")
    rest = joined("ISS_ReducibleTemplate", temporary, selected_pool)
    final_steps = reduce_to_budget(rest, rest_budget) if triangle_count(rest) > rest_budget else []
    for part in protected:
        reductions.append({"source_node": part["pax_source_node"], "source_node_index": part["pax_source_node_index"], "before": triangle_count(part), "target": triangle_count(part), "after": triangle_count(part), "cable_budget_applied": False, "protected_all_lods": True, "steps": []})
    lods, lod_proofs = [], []
    base_count = protected_count + triangle_count(rest)
    for level, maximum in enumerate([role["lod0_triangle_max"]] + [math.floor(base_count * ratio) for ratio in ratios]):
        require(maximum - protected_count >= 4, "ISS protected geometry exceeds an explicit LOD budget")
        rest_copy = duplicate_part(rest, Matrix.Identity(4), f"ISS_Reducible_LOD{level}")
        steps = reduce_to_budget(rest_copy, maximum - protected_count) if triangle_count(rest_copy) > maximum - protected_count else []
        protected_corner_ids(rest_copy)  # Reduced corners are explicitly outside the identity set.
        copies = [duplicate_part(obj, Matrix.Identity(4), f"ISS_Protected_LOD{level}") for obj in templates]
        lod = joined(f"ISS_LOD{level}", copies + [rest_copy], selected_pool)
        proof = verify_protected_snapshot(lod, expected)
        require(triangle_count(lod) <= maximum, "ISS protected-part LOD exceeds total budget")
        require(not lods or triangle_count(lod) < triangle_count(lods[-1]), "ISS requires three distinct decreasing LOD triangle counts")
        lod_proofs.append({"level": level, "triangle_max": maximum, "reducible_triangles": triangle_count(lod) - protected_count, "reducible_steps": steps, **proof})
        lods.append(lod)
    for obj in templates + [rest]:
        bpy.data.objects.remove(obj, do_unlink=True)
    return lods, indices, {"source_triangles": sum(triangle_count(p) for p in selected), "lod0_budget": role["lod0_triangle_max"], "source_parts": reductions, "final_combined_budget_steps": final_steps, "selected_lod_ratios": ratios, "role_ratio_reason": role["lod_ratio_reason"], "lod_ratio_reference": "Actual LOD0 triangle count; protected source assemblies remain intact in all LODs, only the remainder is decimated.", "protected_parts_policy": policy, "protected_parts_lod_proofs": lod_proofs, "cable_part_lod0_triangles": sum(row["after"] for row in reductions if row["cable_budget_applied"]), "cable_part_triangle_max": role["cable_triangle_max"]}


def role_meshes(parts, pool, role, matrix, ratios):
    selected = select_parts(parts, role["include_nodes"], role.get("include_source_node_indices"))
    used = sorted({part.data.materials[polygon.material_index]["pax_source_material_index"] for part in selected for polygon in part.data.polygons})
    indices = list(range(len(pool))) if role.get("preserve_all_source_material_slots") else used
    selected_pool = [pool[index] for index in indices]
    if role.get("preserve_source_parts_all_lods"):
        return role_meshes_with_protected_parts(selected, selected_pool, indices, role, matrix, ratios)
    count = sum(triangle_count(part) for part in selected)
    budget = role["lod0_triangle_max"]
    rate = min(1.0, budget / count)
    cable = []
    if role.get("cable_triangle_max"):
        for part in selected:
            part.data.calc_loop_triangles()
            matching = {index for index, material in enumerate(part.data.materials) if re.search(role["cable_material_pattern"], material.get("pax_source_material_name", ""), re.IGNORECASE)}
            cable_faces = sum(triangle.material_index in matching for triangle in part.data.loop_triangles)
            if cable_faces >= triangle_count(part) * .8:
                cable.append(part)
    cable_total = sum(triangle_count(part) for part in cable)
    cable_budget = min(cable_total, role.get("cable_triangle_max", 0))
    non_cable_total = count - cable_total
    if cable_total and non_cable_total:
        rate = min(1.0, (budget - cable_budget) / non_cable_total)
    temporary, reductions = [], []
    for index, part in enumerate(selected):
        weld_policy = role.get("exact_position_weld")
        copied = duplicate_part(part, Matrix.Identity(4) if weld_policy else matrix, f"{role['name']}_Part{index:03d}")
        weld_receipt = None
        if weld_policy:
            require(role["name"] == "Sun" and len(selected) == 1, "Exact welding is authorized only for the proved single-part unlit Sun")
            require(sha(Path(weld_policy["topology_receipt"])) == weld_policy["topology_receipt_sha256"], "Sun topology proof changed")
            weld_receipt = weld_exact_sun_copy(copied, weld_policy)
            copied.data.transform(matrix)
            copied.data.update()
        original_count = triangle_count(copied)
        target = original_count if rate == 1 else max(4, math.floor(original_count * rate))
        if part in cable:
            target = min(original_count, max(4, math.floor(original_count / cable_total * cable_budget)))
        steps = reduce_to_budget(copied, target) if original_count > target else []
        reductions.append({"source_node": part["pax_source_node"], "before": original_count, "target": target, "after": triangle_count(copied), "exact_position_weld": weld_receipt, "cable_budget_applied": part in cable, "steps": steps})
        temporary.append(copied)
    base = joined(role["name"] + "_LOD0", temporary, selected_pool)
    # Tiny-part minimums can exceed proportional allocation: final bounded pass.
    final_steps = reduce_to_budget(base, budget) if triangle_count(base) > budget else []
    lods = [base]
    base_count = triangle_count(base)
    for index, ratio in enumerate(ratios, start=1):
        lod = duplicate_part(base, Matrix.Identity(4), role["name"] + f"_LOD{index}")
        reduce_to_budget(lod, max(4, math.floor(base_count * ratio)))
        remap_slots(lod, selected_pool)
        lods.append(lod)
    return lods, indices, {"source_triangles": count, "lod0_budget": budget, "source_parts": reductions, "final_combined_budget_steps": final_steps, "selected_lod_ratios": ratios, "role_ratio_reason": role.get("lod_ratio_reason"), "lod_ratio_reference": "Actual LOD0 triangle count; geometry scale and pivot are never changed between LODs"}


def export_fbx(obj, path):
    require(not path.exists(), "FBX target already exists")
    path.parent.mkdir(parents=True, exist_ok=True)
    activate_only([obj])
    status = bpy.ops.export_scene.fbx(filepath=str(path), check_existing=False, use_selection=True, object_types={"MESH"}, global_scale=1.0, apply_unit_scale=True, apply_scale_options="FBX_SCALE_ALL", axis_forward="-Y", axis_up="Z", use_space_transform=True, bake_space_transform=False, mesh_smooth_type="FACE", use_mesh_modifiers=False, use_triangles=True, add_leaf_bones=False, bake_anim=False, path_mode="STRIP", embed_textures=False, use_custom_props=False)
    require("FINISHED" in status and path.is_file(), "FBX export failed")
    # Read back actual binary FBX bytes with the existing, side-effect-free parser.
    sys.path.insert(0, str(Path(__file__).resolve().parent))
    from inspect_fbx import inspect
    measured = inspect(path)
    require(len(measured["meshes"]) == 1 and measured["meshes"][0]["triangles"] == triangle_count(obj), "Exported FBX geometry differs from in-memory mesh")
    require(math.isclose(float(measured["global_settings"].get("UnitScaleFactor", 0)), 100.0, abs_tol=.001), "FBX must declare Blender metre units as 100 centimetres")
    return measured


def material_receipt(role, document, pool, indices, uses, textures, source):
    entries = []
    for slot, index in enumerate(indices):
        material = document["materials"][index]
        pbr = material.get("pbrMetallicRoughness", {})
        entries.append({"slot_index": slot, "slot_name": pool[index].name, "source_gltf_material_index": None if material.get("_pax_implicit_gltf_default") else index, "explicit_implicit_gltf_default": material.get("_pax_implicit_gltf_default", False), "source_name": material.get("name"), "alpha_mode": material.get("alphaMode", "OPAQUE"), "alpha_cutoff": material.get("alphaCutoff", .5), "double_sided": material.get("doubleSided", False), "pbr_metallic_roughness": pbr, "effective_pbr_factors": {"baseColorFactor": pbr.get("baseColorFactor", [1, 1, 1, 1]), "metallicFactor": pbr.get("metallicFactor", 1), "roughnessFactor": pbr.get("roughnessFactor", 1)}, "emissive_factor": material.get("emissiveFactor", [0, 0, 0]), "source_gltf_material": material, "texture_bindings": uses[index]})
    return {"schema": "pax-source-gltf-materials-v1", "role": role["name"], "source_file": source["relative_path"], "source_sha256": source["sha256"], "fbx_material_conversion_is_authoritative": False, "slot_count": len(entries), "materials": entries, "texture_files": textures, "channel_contract": {"baseColor_emissive_specularColor": "sRGB", "metallicRoughness": "Non-Color; G=roughness, B=metallic; source factor values remain authoritative", "occlusion": "Non-Color; R=occlusion with source strength", "normal": "Non-Color; source glTF tangent normal is OpenGL +Y. UE manual import must flip green or use the corresponding normal convention; this script does not flip pixels.", "texCoord": "Use the recorded texture_info.texCoord and KHR_texture_transform; source UV layers are preserved", "alpha": "Use the recorded source alphaMode, alphaCutoff, baseColor alpha and doubleSided. Do not infer these from FBX."}}


def render_contact(source_id, objects, output, config):
    import numpy as np
    scene = bpy.context.scene
    require(config["engine"] == "CYCLES", "This prepared renderer is bounded to CPU Cycles")
    scene.render.engine = "CYCLES"
    scene.cycles.device = "CPU"
    scene.cycles.samples = config["samples"]
    scene.cycles.use_denoising = True
    size = config["tile_pixels"]
    scene.render.resolution_x = scene.render.resolution_y = size
    scene.render.resolution_percentage = 100
    scene.render.image_settings.file_format = "PNG"
    scene.render.film_transparent = False
    scene.view_settings.view_transform = "AgX"
    world = bpy.data.worlds.new("PaxInspectionWorld")
    world.use_nodes = True
    world.node_tree.nodes["Background"].inputs[0].default_value = (.015, .02, .03, 1)
    world.node_tree.nodes["Background"].inputs[1].default_value = .25
    scene.world = world
    measures = [mesh_stats(obj) for obj in objects]
    minimum = Vector([min(item["bounds_metres"][0][axis] for item in measures) for axis in range(3)])
    maximum = Vector([max(item["bounds_metres"][1][axis] for item in measures) for axis in range(3)])
    center, dimension = (minimum + maximum) * .5, max(maximum - minimum)
    for label, direction, strength in [("Key", (.4, -.7, 1), 3.0), ("Fill", (-.6, .5, .2), 1.0)]:
        data = bpy.data.lights.new(label, "SUN")
        data.energy = strength
        light = bpy.data.objects.new(label, data)
        scene.collection.objects.link(light)
        light.rotation_euler = Vector(direction).to_track_quat("Z", "Y").to_euler()
    camera_data = bpy.data.cameras.new("InspectionCamera")
    camera = bpy.data.objects.new("InspectionCamera", camera_data)
    scene.collection.objects.link(camera)
    scene.camera = camera
    camera_data.type = "ORTHO"
    camera_data.ortho_scale = (maximum - minimum).length * 1.15
    camera_data.clip_start = max(dimension * .00001, .00001)
    camera_data.clip_end = max(dimension * 20, 100)
    views = [("hero", (1, -1.4, .8)), ("front", (0, -2, .1)), ("top", (.01, .01, 2))]
    contact_pixels = np.zeros((size, size * len(views), 4), dtype=np.float32)
    view_paths = []
    for index, (label, direction) in enumerate(views):
        camera.location = center + Vector(direction).normalized() * dimension * 4
        camera.rotation_euler = (center - camera.location).to_track_quat("-Z", "Y").to_euler()
        path = output / "Previews" / f"{source_id}_{label}.png"
        require(not path.exists(), "Render output already exists")
        path.parent.mkdir(parents=True, exist_ok=True)
        scene.render.filepath = str(path)
        require("FINISHED" in bpy.ops.render.render(write_still=True), "Inspection render failed")
        image = bpy.data.images.load(str(path), check_existing=False)
        values = np.empty(size * size * 4, dtype=np.float32)
        image.pixels.foreach_get(values)
        contact_pixels[:, index * size:(index + 1) * size, :] = values.reshape(size, size, 4)
        bpy.data.images.remove(image)
        view_paths.append({"view": label, "file": str(path), "sha256": sha(path), "pixels": [size, size]})
    path = output / "Previews" / f"{source_id}_contact.png"
    require(not path.exists(), "Contact sheet already exists")
    sheet = bpy.data.images.new(source_id + "_contact", size * len(views), size, alpha=True)
    sheet.pixels.foreach_set(contact_pixels.ravel())
    sheet.filepath_raw = str(path)
    sheet.file_format = "PNG"
    sheet.save()
    bpy.data.images.remove(sheet)
    for obj in list(scene.objects):
        if obj.type in ("CAMERA", "LIGHT"):
            bpy.data.objects.remove(obj, do_unlink=True)
    return {"engine": "CPU Cycles", "samples": config["samples"], "tile_pixels": size, "contact_pixels": [size * len(views), size], "contact_file": str(path), "contact_sha256": sha(path), "views": view_paths, "stage": "Imported original source geometry, evaluated static pose, original material wiring with documented bounded texture sizes. Not an Unreal runtime rendering."}


def process_source(source, plan, output, inspect_only, render, diagnose_only=False):
    path = Path(plan["source_package"]) / source["relative_path"]
    require(path.resolve().is_relative_to(Path(plan["source_package"]).resolve()) and sha(path) == source["sha256"], "Unverified source path/hash")
    document, encoded = read_glb(path)
    import_path, identity_receipt = indexed_import_copy(path, output, source["id"])
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.preferences.filepaths.use_scripts_auto_execute = False
    scene = bpy.context.scene
    scene.unit_settings.system = "METRIC"
    scene.unit_settings.scale_length = 1.0
    for material in list(bpy.data.materials):
        bpy.data.materials.remove(material)
    status = bpy.ops.import_scene.gltf(filepath=str(import_path), import_pack_images=True, merge_vertices=False, import_shading="NORMALS", import_merge_material_slots=False, import_unused_materials=True, disable_bone_shape=not diagnose_only)
    require("FINISHED" in status, "glTF import failed")
    diagnostic = material_diagnostic(document, source["id"], output)
    if diagnose_only:
        return {"source_id": source["id"], "source_sha256": source["sha256"], "identity_derivation": identity_receipt, "material_diagnostic_only": True, "material_diagnostic": diagnostic, "roles": []}
    add_explicit_implicit_default(document, source)
    textures, uses = prepare_textures(document, encoded, source, output)
    pool = material_pool(document, source["id"])
    parts, transform_receipts, scene_validation = static_parts(pool, plan["static_pose_frame"], document)
    result = {"source_id": source["id"], "source_file": str(path), "source_sha256": source["sha256"], "identity_derivation": identity_receipt, "source_scene_identity_validation": scene_validation, "source_gltf_asset": document.get("asset"), "source_extensions_used": document.get("extensionsUsed", []), "source_declared_material_count": document["_pax_source_declared_material_count"], "material_pool_count_including_explicit_implicit_default": len(pool), "source_parts": transform_receipts, "textures": textures, "roles": []}
    if render:
        selected_pointers = {part.as_pointer() for role in source["roles"] for part in select_parts(parts, role["include_nodes"], role.get("include_source_node_indices"))}
        selected_parts = [part for part in parts if part.as_pointer() in selected_pointers]
        for part in parts:
            part.hide_render = part.as_pointer() not in selected_pointers
        render_id = source["id"] + ("_selected" if len(selected_parts) != len(parts) else "")
        result["inspection_render"] = render_contact(render_id, selected_parts, output, plan["preview"])
        result["inspection_render"]["selected_source_node_indices"] = sorted(part["pax_source_node_index"] for part in selected_parts)
        result["inspection_render"]["excluded_source_node_indices"] = sorted(part["pax_source_node_index"] for part in parts if part.as_pointer() not in selected_pointers)
        for part in parts:
            part.hide_render = False
    if inspect_only:
        json_new(output / "Meshes" / f"{source['id']}_inspection.json", result)
        return result
    for role in source["roles"]:
        reference = select_parts(parts, role["reference_nodes"], role.get("reference_source_node_indices"))
        matrix, contract = normalization(reference)
        reference_radius = max((matrix @ vertex.co).length for obj in reference for vertex in obj.data.vertices)
        require(math.isclose(reference_radius, 1.0, abs_tol=.0001), "Core reference radius did not normalize to one metre")
        contract["actual_normalized_source_reference_radius_metres"] = reference_radius
        role_ratios = role.get("lod_ratios", plan["lod_ratios"])
        require(len(role_ratios) == 2 and 0 < role_ratios[1] < role_ratios[0] < 1, "Invalid reviewed role LOD ratios")
        lods, indices, reductions = role_meshes(parts, pool, role, matrix, role_ratios)
        data = {"role": role["name"], "selected_lod_ratios": role_ratios, "role_ratio_reason": role.get("lod_ratio_reason"), "normalization": contract, "source_reference_nodes": role["reference_nodes"], "source_included_nodes": role["include_nodes"], "source_reference_node_indices": role.get("reference_source_node_indices"), "source_included_node_indices": role.get("include_source_node_indices"), "reductions": reductions, "lods": []}
        for index, obj in enumerate(lods):
            measured = mesh_stats(obj)
            require(measured["uv_layers"] and measured["pending_modifiers"] == 0, "LOD has missing UVs or unapplied modifiers")
            require(obj.matrix_world == Matrix.Identity(4), "Static LOD transform is not baked")
            maximum = role["lod0_triangle_max"] if index == 0 else max(4, math.floor(data["lods"][0]["mesh"]["triangles"] * role_ratios[index - 1]))
            require(0 < measured["triangles"] <= maximum, "Final LOD geometry budget failed")
            fbx = output / "Meshes" / role["name"] / f"{role['name']}_LOD{index}.fbx"
            actual_fbx = export_fbx(obj, fbx)
            data["lods"].append({"level": index, "mesh": measured, "triangle_max": maximum, "fbx": str(fbx), "fbx_sha256": sha(fbx), "actual_binary_fbx": actual_fbx})
            obj.hide_render = True
            obj.hide_set(True)
        lods[0].hide_render = False
        lods[0].hide_set(False)
        materials = material_receipt(role, document, pool, indices, uses, textures, source)
        material_path = output / "Materials" / f"{role['name']}.materials.json"
        json_new(material_path, materials)
        data["material_json"] = str(material_path)
        data["material_json_sha256"] = sha(material_path)
        json_new(output / "Meshes" / f"{role['name']}.mesh.json", data)
        result["roles"].append(data)
    for obj in parts:
        obj.hide_render = True
        obj.hide_set(True)
        obj.name = "SOURCE_STATIC_" + obj["pax_source_node"]
    for image in list(bpy.data.images):
        if image.users == 0 and image.source != "VIEWER":
            bpy.data.images.remove(image)
    blend = output / "BlendSources" / f"{source['id']}.blend"
    require(not blend.exists(), "Blend source target already exists")
    blend.parent.mkdir(parents=True, exist_ok=True)
    require("FINISHED" in bpy.ops.wm.save_as_mainfile(filepath=str(blend), relative_remap=True), "Blend source save failed")
    result["blend_source"] = str(blend)
    result["blend_sha256"] = sha(blend)
    json_new(output / "Receipts" / f"{source['id']}.json", result)
    return result


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--plan", type=Path, required=True)
    parser.add_argument("--inspect-only", action="store_true")
    parser.add_argument("--diagnose-materials", action="store_true", help="Inspect-only: write bounded actual Blender/source material mappings, without texture preparation, pose baking, export or render")
    parser.add_argument("--render", action="store_true", help="Explicitly render three 512px CPU views and a contact sheet per source")
    parser.add_argument("--source", action="append", help="Optional source ID; repeat to select several sources")
    parser.add_argument("--output-root", type=Path, help="Explicit new directory below the plan's authorized output parent")
    args = parser.parse_args(sys.argv[sys.argv.index("--") + 1:] if "--" in sys.argv else [])
    require(bpy.app.version[:2] == (5, 2), "This script is prepared for the inspected Blender 5.2 APIs")
    require(not args.diagnose_materials or args.inspect_only, "--diagnose-materials requires --inspect-only")
    require("--disable-autoexec" in sys.argv, "Launch Blender with --disable-autoexec")
    plan_hash = sha(args.plan)
    plan = json.loads(args.plan.read_text(encoding="utf-8"))
    if plan.get("iss_role_selection_provenance"):
        selection = plan["iss_role_selection_provenance"]
        require(sha(Path(selection["file"])) == selection["sha256"], "Reviewed ISS role-selection provenance changed")
    output = args.output_root or Path(plan["inspection_output_root"] if args.inspect_only else plan["normalized_output_root"])
    allowed_parent = Path(plan["authorized_output_parent"]).resolve()
    require(output.resolve().is_relative_to(allowed_parent) and output.resolve() != allowed_parent, "Output escaped the authorized new audit subdirectory")
    require(not output.exists(), "Output directory must be NEW; overwriting/resuming is not supported")
    snapshot = verify_package(plan)
    sources = [s for s in plan["sources"] if not args.source or s["id"] in args.source]
    require(sources and (not args.source or {s["id"] for s in sources} == set(args.source)), "Unknown/empty source selection")
    output.mkdir(parents=True, exist_ok=False)
    results = []
    for source in sources:
        print("[PaxUserAssets] Preparing " + source["id"], flush=True)
        results.append(process_source(source, plan, output, args.inspect_only, args.render, args.diagnose_materials))
    require(sha(args.plan) == plan_hash and verify_package(plan) == snapshot, "Plan or sealed source package changed during processing")
    files = [{"path": path.relative_to(output).as_posix(), "size_bytes": path.stat().st_size, "sha256": sha(path)} for path in sorted(output.rglob("*")) if path.is_file()]
    receipt = {"schema": "pax-blender-user-space-assets-v1", "completed_utc": datetime.now(timezone.utc).isoformat(), "mode": "inspection_only" if args.inspect_only else "normalization", "core_normalization_applied": not args.inspect_only, "output_root": str(output), "blender": bpy.app.version_string, "script_sha256": sha(Path(__file__)), "fbx_inspector_sha256": sha(Path(__file__).resolve().parent / "inspect_fbx.py"), "plan_sha256": plan_hash, "role_selection_provenance": plan.get("iss_role_selection_provenance"), "source_manifest_sha256": plan["source_manifest_sha256"], "source_receipt_sha256": plan["source_receipt_sha256"], "sealed_source_stat_and_sha256_unchanged": True, "no_runtime_or_content_import": True, "not_a_game_dev_cli_seal": True, "units": {"blender": "metres", "contract_only_in_inspection_mode": args.inspect_only, "core_reference_radius_metres": 1.0, "ue_core_reference_radius_centimetres": 100.0, "fbx_apply_scale_options": "FBX_SCALE_ALL", "fbx_axis_forward": "-Y", "fbx_axis_up": "Z"}, "sources": results, "files_excluding_this_receipt": files, "validation_scope": "Actual Blender mesh/texture measures and exported binary FBX counts/units. This is not Unreal import, cooked-runtime, human visual approval or performance evidence."}
    json_new(output / "normalization-receipt.json", receipt)
    print(json.dumps({"completed": True, "mode": receipt["mode"], "sources": len(results), "roles": sum(len(r["roles"]) for r in results), "output_root": str(output), "receipt_sha256": sha(output / "normalization-receipt.json")}), flush=True)


if __name__ == "__main__":
    main()
