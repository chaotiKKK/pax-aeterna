"""Import the reviewed Meshy ISS point-defense turret and its three LODs."""

import hashlib
import json
from pathlib import Path

import unreal


PROJECT = Path(__file__).resolve().parents[3]
PREPARED = PROJECT / "Assets/Generated/Meshy/20261128-iss-point-defense/prepared-title-defense-turret"
DESTINATION = "/Game/Pax/TitleAssets/Meshy20261128"
ASSET = "SM_ISSPointDefenseTurret"
MATERIAL = "M_ISSPointDefenseTurret"
TEXTURES = {
    "BaseColor": ("T_ISSPointDefenseTurret_BaseColor", unreal.TextureCompressionSettings.TC_DEFAULT, True, False, 4096),
    "MetalRoughness": ("T_ISSPointDefenseTurret_MetalRoughness", unreal.TextureCompressionSettings.TC_MASKS, False, False, 2048),
    "Normal": ("T_ISSPointDefenseTurret_Normal", unreal.TextureCompressionSettings.TC_NORMALMAP, False, True, 2048),
}
PREPARATION = PREPARED / "preparation-receipt.json"
OUTPUT = PREPARED / "unreal-import-receipt.json"


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def sha256(path):
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def set_properties(obj, values):
    for name, value in values.items():
        obj.set_editor_property(name, value)
    return obj


def import_texture(path, name, compression, srgb, flip_green, maximum_size):
    task = unreal.AssetImportTask()
    set_properties(task, {
        "filename": str(path), "destination_path": DESTINATION,
        "destination_name": name, "replace_existing": False,
        "automated": True, "save": False, "factory": unreal.TextureFactory(),
    })
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    imported = list(task.get_editor_property("imported_object_paths"))
    expected = f"{DESTINATION}/{name}.{name}"
    require(imported == [expected], f"Unexpected texture import result: {imported}")
    texture = unreal.load_asset(expected)
    require(isinstance(texture, unreal.Texture2D), f"Texture import failed: {expected}")
    return set_properties(texture, {
        "compression_settings": compression, "srgb": srgb,
        "flip_green_channel": flip_green, "max_texture_size": maximum_size,
        "never_stream": False,
    })


def make_material(textures):
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    material = tools.create_asset(MATERIAL, DESTINATION, unreal.Material, unreal.MaterialFactoryNew())
    require(isinstance(material, unreal.Material), "Could not create the ISS turret material")
    material.set_editor_property("two_sided", True)
    library = unreal.MaterialEditingLibrary

    def node(kind, x, y, **properties):
        result = library.create_material_expression(material, getattr(unreal, "MaterialExpression" + kind), x, y)
        return set_properties(result, properties)

    def connect(source, channel, prop):
        require(library.connect_material_property(source, channel, prop), f"Failed material connection: {prop}")

    base = node("TextureSample", -600, -250, texture=textures["BaseColor"],
                sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    metal_roughness = node("TextureSample", -600, 40, texture=textures["MetalRoughness"],
                           sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    normal = node("TextureSample", -600, 300, texture=textures["Normal"],
                  sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    connect(base, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
    # glTF packs roughness in G and metallic in B; it has no AO texture, so
    # Unreal retains the material default of one instead of sampling unused R.
    connect(metal_roughness, "G", unreal.MaterialProperty.MP_ROUGHNESS)
    connect(metal_roughness, "B", unreal.MaterialProperty.MP_METALLIC)
    connect(normal, "RGB", unreal.MaterialProperty.MP_NORMAL)
    library.recompile_material(material)
    return material


def import_mesh(path):
    task = unreal.AssetImportTask()
    mesh_data = set_properties(unreal.FbxStaticMeshImportData(), {
        "combine_meshes": True, "generate_lightmap_u_vs": False,
        "auto_generate_collision": False, "remove_degenerates": True,
        "convert_scene": True, "convert_scene_unit": True,
        "normal_import_method": unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS,
    })
    options = set_properties(unreal.FbxImportUI(), {
        "import_mesh": True, "import_as_skeletal": False,
        "import_materials": False, "import_textures": False,
        "automated_import_should_detect_type": False,
        "mesh_type_to_import": unreal.FBXImportType.FBXIT_STATIC_MESH,
        "static_mesh_import_data": mesh_data,
    })
    set_properties(task, {
        "filename": str(path), "destination_path": DESTINATION,
        "destination_name": ASSET, "replace_existing": False,
        "automated": True, "save": False,
        "factory": unreal.FbxFactory(), "options": options,
    })
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    imported = list(task.get_editor_property("imported_object_paths"))
    expected = f"{DESTINATION}/{ASSET}.{ASSET}"
    require(imported == [expected], f"Unexpected mesh import result: {imported}")
    mesh = unreal.load_asset(expected)
    require(isinstance(mesh, unreal.StaticMesh), f"Static mesh import failed: {expected}")
    return mesh


def finish_compilation():
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    require(world is not None, "Editor world is not initialized")
    unreal.SystemLibrary.execute_console_command(world, "Editor.AsyncAssetCompilationFinishAll")


def main():
    require(PREPARATION.is_file(), f"Missing Blender preparation receipt: {PREPARATION}")
    prepared = json.loads(PREPARATION.read_text(encoding="utf-8"))
    require(prepared["success"] and prepared["asset_name"] == ASSET, "Blender preparation is not approved")
    source = Path(prepared["source_glb"])
    require(sha256(source) == prepared["source_glb_sha256"], "Immutable Meshy source hash changed")
    require(not OUTPUT.exists(), f"Refusing to replace prior import receipt: {OUTPUT}")
    require([lod["actual_triangles"] for lod in prepared["lods"]] == [37600, 11280, 3289],
            "Unexpected reviewed LOD counts")
    for lod in prepared["lods"]:
        require(sha256(Path(lod["fbx"])) == lod["fbx_sha256"], f"LOD FBX hash changed: {lod['fbx']}")
    for role, (name, _, _, _, _) in TEXTURES.items():
        record = prepared["textures"][role]
        require(sha256(Path(record["path"])) == record["sha256"], f"Texture hash changed: {record['path']}")

    editor = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    mesh_api = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    require(editor is not None and mesh_api is not None, "Editor asset subsystems are unavailable")
    packages = [f"{DESTINATION}/{ASSET}", f"{DESTINATION}/{MATERIAL}"]
    packages.extend(f"{DESTINATION}/{name}" for name, _, _, _, _ in TEXTURES.values())
    for package in packages:
        disk = PROJECT / "Content" / (package.removeprefix("/Game/") + ".uasset")
        require(not disk.exists() and not editor.does_asset_exist(package), f"Refusing to overwrite {package}")

    texture_assets = {}
    for role, (name, compression, srgb, flip_green, maximum_size) in TEXTURES.items():
        texture_assets[role] = import_texture(
            PREPARED / "Textures" / f"{name}.png", name,
            compression, srgb, flip_green, maximum_size)
    material = make_material(texture_assets)
    mesh = import_mesh(Path(prepared["lods"][0]["fbx"]))
    finish_compilation()
    for index, lod in enumerate(prepared["lods"][1:], start=1):
        result = mesh_api.import_lod(mesh, index, lod["fbx"])
        require(result == index, f"LOD{index} import returned {result}")
        finish_compilation()
    require(mesh.get_num_lods() == 3, f"Expected three imported LODs, got {mesh.get_num_lods()}")
    mesh.set_material(0, material)
    require(mesh.get_material(0) == material, "The turret mesh did not retain its PBR material")
    mesh_api.set_lod_screen_sizes(mesh, [1.0, .42, .13])
    triangles = [mesh.get_num_triangles(index) for index in range(3)]
    expected = [lod["actual_triangles"] for lod in prepared["lods"]]
    require(triangles == expected, f"Unreal LOD triangles differ from Blender: {triangles} != {expected}")
    require(all(mesh.get_num_sections(index) == 1 for index in range(3)), "Each LOD must have one material section")
    require(mesh_api.get_simple_collision_count(mesh) == 0, "The decorative ISS turret must have no collision")
    bounds = mesh.get_bounds()
    dimensions = [2.0 * bounds.box_extent.x, 2.0 * bounds.box_extent.y, 2.0 * bounds.box_extent.z]
    source_dimensions_cm = [100.0 * value for value in prepared["source_dimensions_metres"]]
    require(all(abs(actual - expected) < 1.0 for actual, expected in zip(dimensions, source_dimensions_cm)),
            f"FBX unit scale changed turret dimensions: {dimensions} vs {source_dimensions_cm}")
    require(max(abs(bounds.origin.x), abs(bounds.origin.y), abs(bounds.origin.z)) < 1.0,
            f"FBX import moved the centered source pivot: {bounds.origin}")
    finish_compilation()

    for asset in [*texture_assets.values(), material, mesh]:
        require(editor.save_loaded_asset(asset, only_if_is_dirty=False), f"Could not save {asset.get_path_name()}")
    package_files = []
    for package in packages:
        path = PROJECT / "Content" / (package.removeprefix("/Game/") + ".uasset")
        require(path.is_file() and path.stat().st_size > 0, f"Missing saved Unreal package: {path}")
        package_files.append({"package": package, "bytes": path.stat().st_size, "sha256": sha256(path)})
    receipt = {
        "schema": "pax-meshy-title-defense-unreal-import-v1",
        "role": "title-iss-point-defense-turret",
        "destination": DESTINATION,
        "source_glb_sha256": prepared["source_glb_sha256"],
        "preparation_receipt_sha256": sha256(PREPARATION),
        "lod_triangles": triangles,
        "lod_screen_sizes": [1.0, .42, .13],
        "dimensions_cm": dimensions,
        "bounds_origin_cm": [bounds.origin.x, bounds.origin.y, bounds.origin.z],
        "collision": "none",
        "material_channels": prepared["material"]["metal_roughness_channels"],
        "texture_import_limits_px": {role: metadata[4] for role, metadata in TEXTURES.items()},
        "license_field_returned_by_meshy": False,
        "packages": package_files,
    }
    with OUTPUT.open("x", encoding="utf-8") as stream:
        json.dump(receipt, stream, indent=2)
        stream.write("\n")
    unreal.log(f"PAX_TITLE_DEFENSE_TURRET_IMPORTED {triangles} {DESTINATION}/{ASSET}")


main()
