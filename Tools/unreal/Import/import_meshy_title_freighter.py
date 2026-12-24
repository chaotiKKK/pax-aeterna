"""Import the Meshy-generated title cargo freighter into the title asset folder.

Placement under /Game/Pax/TitleAssets/TitleTraffic keeps the original traffic/ark
Meshy package roster untouched while still packaging the new title asset.
"""
import hashlib
import json
import math
import os
from pathlib import Path

import unreal

NAME = "TitleFreighter"
MESH_NAME = "SM_TitleFreighter"
DESTINATION = "/Game/Pax/TitleAssets/TitleTraffic"
MESH_FOLDER = "Meshes"
SOURCE = Path(os.environ["PAX_TITLE_FREIGHTER_DIR"]).resolve(strict=True)
PREPARED = SOURCE / "prepared"
RECEIPT = SOURCE / "unreal-import-receipt.json"


def sha256(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def configure(obj, properties):
    for key, value in properties.items():
        obj.set_editor_property(key, value)
    return obj


def import_file(path, name, folder, destination, mesh=False):
    task = unreal.AssetImportTask()
    target = f"{destination}/{folder}"
    values = {
        "filename": str(path), "destination_path": target,
        "destination_name": name, "replace_existing": False,
        "automated": True, "save": False,
    }
    if mesh:
        data = configure(unreal.FbxStaticMeshImportData(), {
            "combine_meshes": True, "generate_lightmap_u_vs": False,
            "auto_generate_collision": False, "remove_degenerates": True,
            "convert_scene": True, "convert_scene_unit": True,
            "normal_import_method": unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS,
        })
        values["factory"] = unreal.FbxFactory()
        values["options"] = configure(unreal.FbxImportUI(), {
            "import_mesh": True, "import_as_skeletal": False,
            "import_materials": False, "import_textures": False,
            "automated_import_should_detect_type": False,
            "mesh_type_to_import": unreal.FBXImportType.FBXIT_STATIC_MESH,
            "static_mesh_import_data": data,
        })
    else:
        values["factory"] = unreal.TextureFactory()
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    tools.import_asset_tasks([configure(task, values)])
    paths = list(task.get_editor_property("imported_object_paths"))
    assert paths == [f"{target}/{name}.{name}"], str(paths)
    return unreal.load_asset(paths[0])


def make_material(name, textures, destination):
    mel = unreal.MaterialEditingLibrary
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    material = tools.create_asset(name, f"{destination}/Materials", unreal.Material, unreal.MaterialFactoryNew())
    assert material is not None

    def node(kind, x, y, **properties):
        cls = getattr(unreal, "MaterialExpression" + kind)
        return configure(mel.create_material_expression(material, cls, x, y), properties)

    samplers = {
        "BaseColor": unreal.MaterialSamplerType.SAMPLERTYPE_COLOR,
        "Normal": unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL,
        "ORM": unreal.MaterialSamplerType.SAMPLERTYPE_MASKS,
    }
    samples = {kind: node("TextureSample", -620, index * 260, texture=texture, sampler_type=samplers[kind])
               for index, (kind, texture) in enumerate(textures.items())}
    props = unreal.MaterialProperty
    assert mel.connect_material_property(samples["BaseColor"], "RGB", props.MP_BASE_COLOR)
    assert mel.connect_material_property(samples["Normal"], "RGB", props.MP_NORMAL)
    assert mel.connect_material_property(samples["ORM"], "R", props.MP_AMBIENT_OCCLUSION)
    assert mel.connect_material_property(samples["ORM"], "G", props.MP_ROUGHNESS)
    assert mel.connect_material_property(samples["ORM"], "B", props.MP_METALLIC)
    mel.recompile_material(material)
    return material


def main():
    fbxs = [PREPARED / "FBX" / f"{MESH_NAME}.fbx"]
    textures = {kind: PREPARED / "Textures" / f"T_{NAME}_{kind}.png" for kind in ("BaseColor", "Normal", "ORM")}
    for path in [*fbxs, *textures.values()]:
        assert path.is_file(), path
    editor = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    packages = [
        f"{DESTINATION}/{MESH_FOLDER}/{MESH_NAME}",
        f"{DESTINATION}/Materials/M_{NAME}",
        *(f"{DESTINATION}/Textures/T_{NAME}_{kind}" for kind in textures),
    ]
    for package in packages:
        disk = Path(unreal.Paths.project_content_dir()) / (package.removeprefix("/Game/") + ".uasset")
        assert not disk.exists() and not editor.does_asset_exist(package), package

    compression = unreal.TextureCompressionSettings
    formats = {"BaseColor": compression.TC_DEFAULT, "Normal": compression.TC_NORMALMAP, "ORM": compression.TC_MASKS}
    imported_textures = {}
    for kind, path in textures.items():
        texture = import_file(path, f"T_{NAME}_{kind}", "Textures", DESTINATION)
        assert isinstance(texture, unreal.Texture2D)
        imported_textures[kind] = configure(texture, {
            "compression_settings": formats[kind], "srgb": kind == "BaseColor",
            "flip_green_channel": kind == "Normal", "max_texture_size": 2048,
        })
    material = make_material(f"M_{NAME}", imported_textures, DESTINATION)
    mesh = import_file(fbxs[0], MESH_NAME, MESH_FOLDER, DESTINATION, mesh=True)
    assert isinstance(mesh, unreal.StaticMesh)
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    unreal.SystemLibrary.execute_console_command(world, "Editor.AsyncAssetCompilationFinishAll")
    mesh.set_material(0, material)
    assert mesh.get_material(0) == material
    assert mesh.get_num_sections(0) == 1
    meshes = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    assert meshes.get_num_uv_channels(mesh, 0) >= 1
    bounds = mesh.get_bounds()
    extent = bounds.box_extent
    dimensions = [2. * extent.x, 2. * extent.y, 2. * extent.z]
    origin = bounds.origin
    assert max(abs(origin.x), abs(origin.y), abs(origin.z)) <= 2., origin
    assert 900. <= max(dimensions) <= 1100., dimensions
    triangles = mesh.get_num_triangles(0)
    assert triangles > 0
    unreal.SystemLibrary.execute_console_command(world, "Editor.AsyncAssetCompilationFinishAll")

    for asset in [*imported_textures.values(), material, mesh]:
        assert editor.save_loaded_asset(asset, only_if_is_dirty=False), asset.get_path_name()
    receipt = {
        "asset": f"{DESTINATION}/{MESH_FOLDER}/{MESH_NAME}",
        "material": f"{DESTINATION}/Materials/M_{NAME}",
        "source_fbx_sha256": sha256(fbxs[0]),
        "source_textures_sha256": {kind: sha256(path) for kind, path in textures.items()},
        "triangles": triangles,
        "dimensions_cm": dimensions,
        "origin_cm": [origin.x, origin.y, origin.z],
        "packages": [],
    }
    for package in packages:
        path = Path(unreal.Paths.project_content_dir()) / (package.removeprefix("/Game/") + ".uasset")
        receipt["packages"].append({"package": package, "sha256": sha256(path)})
    with RECEIPT.open("x", encoding="utf-8") as file:
        json.dump(receipt, file, indent=2)
        file.write("\n")
    unreal.log(f"PAX_TITLE_FREIGHTER_IMPORTED triangles={triangles} dimensions={dimensions}")


if __name__ == "__main__":
    main()
