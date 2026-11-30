"""Coordinator-approved headless preparation of public NASA title assets."""
from pathlib import Path
import hashlib
import json
import math
import struct
import sys
import bpy
from mathutils import Vector

ROOT = Path(__file__).resolve().parents[2] / "Assets/Title/NASA20261125"
OUT = ROOT / "prepared"


def sha(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def triangles(obj):
    obj.data.calc_loop_triangles()
    return len(obj.data.loop_triangles)


def export(obj, path):
    assert not path.exists(), f"Refusing replacement: {path}"
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.export_scene.fbx(filepath=str(path), use_selection=True, object_types={"MESH"},
        global_scale=1., apply_unit_scale=True, apply_scale_options="FBX_SCALE_ALL",
        axis_forward="-Y", axis_up="Z", mesh_smooth_type="FACE", use_mesh_modifiers=True,
        use_triangles=True, bake_anim=False, add_leaf_bones=False, path_mode="STRIP")
    return {"file": str(path), "sha256": sha(path), "triangles": triangles(obj)}


def main():
    assert not (OUT / "preparation-receipt.json").exists(), "Completed preparation already exists; use a new reviewed revision"
    OUT.mkdir(parents=True, exist_ok=True)
    textures = OUT / "textures"
    textures.mkdir(exist_ok=True)
    manifest = json.loads((ROOT / "manifest.json").read_text(encoding="utf-8"))
    for source in manifest["sources"]:
        assert sha(source["path"]) == source["sha256"], "NASA source changed"
    source = ROOT / "source/ISS_NASA_VTAD.glb"
    data = source.read_bytes()
    size = struct.unpack_from("<I", data, 12)[0]
    document = json.loads(data[20:20 + size])
    binary_start = 20 + size + 8
    image_records = []
    for index, image in enumerate(document.get("images", [])):
        view = document["bufferViews"][image["bufferView"]]
        begin = binary_start + view.get("byteOffset", 0)
        extension = ".png" if image["mimeType"] == "image/png" else ".jpg"
        path = textures / f"ISS_I{index:02d}{extension}"
        payload = data[begin:begin + view["byteLength"]]
        if path.exists():
            assert path.read_bytes() == payload, "Partial texture changed"
        else:
            path.write_bytes(payload)
        image_records.append({"index": index, "file": str(path), "sha256": sha(path), "source_name": image.get("name", "")})
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.unit_settings.system = "METRIC"
    bpy.context.scene.unit_settings.scale_length = 1.
    bpy.ops.import_scene.gltf(filepath=str(source))
    materials = []
    for index, definition in enumerate(document["materials"]):
        material = bpy.data.materials.get(definition.get("name", ""))
        assert material is not None, f"Original material missing: {definition.get('name')}"
        material.name = f"M_Title_ISS_{index:02d}"
        materials.append(dict(index=index, slot=material.name, gltf=definition))
    objects = [obj for obj in bpy.context.scene.objects if obj.type == "MESH"]
    default = bpy.data.materials.new("M_Title_ISS_28")
    default.use_nodes = True
    for obj in objects:
        if not obj.material_slots:
            obj.data.materials.append(default)
        for slot in obj.material_slots:
            if slot.material is None:
                slot.material = default
    materials.append({"index": 28, "slot": default.name, "gltf": {"name": "Explicit glTF default", "pbrMetallicRoughness": {"baseColorFactor": [1.,1.,1.,1.], "metallicFactor": 1., "roughnessFactor": 1.}}})
    bpy.ops.object.select_all(action="DESELECT")
    for obj in objects:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = objects[0]
    bpy.ops.object.join()
    station = bpy.context.object
    station.name = "SM_Title_ISS"
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    bounds = [vertex.co.copy() for vertex in station.data.vertices]
    lo = Vector(tuple(min(v[axis] for v in bounds) for axis in range(3)))
    hi = Vector(tuple(max(v[axis] for v in bounds) for axis in range(3)))
    center = (lo + hi) * .5
    extent = max((hi - lo) * .5)
    for vertex in station.data.vertices:
        vertex.co = (vertex.co - center) / extent
    source_triangles = triangles(station)
    slots = [material.name for material in station.data.materials]
    lods = []
    for index, budget in enumerate((None, 120000, 60000, 24000)):
        clone = station.copy()
        clone.data = station.data.copy()
        bpy.context.collection.objects.link(clone)
        bpy.context.view_layer.objects.active = clone
        if budget is not None and source_triangles > budget:
            modifier = clone.modifiers.new("MobileBudget", "DECIMATE")
            modifier.ratio = (budget - 500) / source_triangles
            bpy.ops.object.modifier_apply(modifier=modifier.name)
        for polygon in clone.data.polygons:
            polygon.use_smooth = True
        record = export(clone, OUT / f"SM_Title_ISS_LOD{index}.fbx")
        assert budget is None or record["triangles"] <= budget
        record["level"] = index
        lods.append(record)
        bpy.data.objects.remove(clone, do_unlink=True)
    bpy.ops.object.select_all(action="DESELECT")
    bpy.ops.mesh.primitive_uv_sphere_add(segments=128, ring_count=64, radius=1.)
    earth = bpy.context.object
    earth.name = "SM_Title_Earth"
    for polygon in earth.data.polygons:
        polygon.use_smooth = True
    earth_fbx = export(earth, OUT / "SM_Title_Earth.fbx")
    result = {"schema": "pax-nasa-title-preparation-v1", "source_manifest_sha256": sha(ROOT / "manifest.json"),
        "blender_version": bpy.app.version_string, "script_sha256": sha(__file__), "units": "one metre reference half-extent; FBX metre units become 100cm in Unreal",
        "station": {"source_triangles": source_triangles, "source_dimensions_metres": list(hi - lo), "normalized_dimensions": list((hi - lo) / extent), "material_slots": slots, "materials": materials, "lods": lods},
        "earth": earth_fbx, "images": image_records, "textures": document.get("textures", []), "scope": "Blender static geometry/FBX preparation; not Unreal import or runtime acceptance"}
    (OUT / "preparation-receipt.json").write_text(json.dumps(result, indent=2) + "\n", encoding="utf-8")
    print(json.dumps({"completed": True, "receipt": str(OUT / 'preparation-receipt.json'), "station_lods": [lod['triangles'] for lod in lods], "station_dimensions": result['station']['normalized_dimensions'], "materials": len(materials)}), flush=True)


if __name__ == "__main__":
    main()
