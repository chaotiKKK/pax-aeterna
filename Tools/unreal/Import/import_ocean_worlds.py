"""Import Pax Aeterna's original ocean globe textures and shared material.

Run with UnrealEditor-Cmd -run=pythonscript -script=<this file>. The current
source manifest and asset metadata must agree before a rerun reuses assets.
"""
import hashlib
import json
import os
from pathlib import Path
import struct

import unreal


PROJECT = Path(unreal.Paths.project_dir()).resolve()
SOURCE = PROJECT / "Assets/Planets/OceanWorlds"
CONTENT = PROJECT / "Content/Pax/Materials/OceanWorlds"
FOLDER = "/Game/Pax/Materials/OceanWorlds"
MASTER = "M_PaxOceanWorld"
SCHEMA = "pax-ocean-worlds-v1"
SURFACE_MAP = "SurfaceMap"
RECEIPT = Path(os.environ.get("PAX_OCEAN_IMPORT_RECEIPT")
               or PROJECT / "Saved/QualityUpgrade/ocean-worlds-20261125/import.json")
assets = unreal.EditorAssetLibrary
graph = unreal.MaterialEditingLibrary
tools = unreal.AssetToolsHelpers.get_asset_tools()


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def sha256(path):
    with path.open("rb") as file:
        return hashlib.file_digest(file, "sha256").hexdigest()


def asset_path(name):
    return f"{FOLDER}/{name}"


def source_tables():
    manifest = SOURCE / "manifest.json"
    data = json.loads(manifest.read_text(encoding="utf-8"))
    require(data.get("schema") == SCHEMA, "Unexpected ocean source schema")
    require(data["generator"] == "build_ocean_worlds.py"
            and sha256(PROJECT / "Tools/art" / data["generator"]) == data["generator_sha256"],
            "Ocean generator does not match the baked assets")
    listed = data["variants"]
    require([entry["variant"] for entry in listed] == list(range(4)), "Expected exactly four ocean variants")
    for index, entry in enumerate(listed):
        name = f"T_PaxOceanWorld_{index:02d}"
        require(entry["texture"] == name and entry["source"] == f"{name}.png", f"Unexpected ocean variant {index}")
        path = SOURCE / entry["source"]
        require(sha256(path) == entry["sha256"], f"Ocean source checksum mismatch: {path}")
        with path.open("rb") as source:
            header = source.read(29)
        require(header.startswith(b"\x89PNG\r\n\x1a\n\x00\x00\x00\rIHDR")
                and struct.unpack(">II", header[16:24]) == (entry["width"], entry["height"]) == (1024, 512)
                and header[24:26] == b"\x08\x06", f"Expected a 1024x512 RGBA image: {path}")
    return sha256(manifest), listed


def metadata_matches(asset, digest):
    return (assets.get_metadata_tag(asset, "PaxOceanRecipe") == SCHEMA
            and assets.get_metadata_tag(asset, "PaxOceanSourceSha256") == digest)


def preflight(named_assets):
    existing = {}
    for name, asset_type, digest in named_assets:
        path = asset_path(name)
        if assets.does_asset_exist(path):
            asset = assets.load_asset(path)
            require(isinstance(asset, asset_type) and metadata_matches(asset, digest),
                    f"An unrelated asset or stale ocean recipe occupies {path}")
            existing[name] = asset
        else:
            require(not (CONTENT / f"{name}.uasset").exists(), f"Unregistered package already exists: {path}")
    return existing


def save(asset, digest):
    assets.set_metadata_tag(asset, "PaxOceanRecipe", SCHEMA)
    assets.set_metadata_tag(asset, "PaxOceanSourceSha256", digest)
    require(assets.save_loaded_asset(asset), f"Could not save {asset.get_path_name()}")
    return asset


def import_texture(entry, existing):
    name = entry["texture"]
    path = asset_path(name)
    texture = existing.get(name)
    if texture is None:
        task = unreal.AssetImportTask()
        settings = {"filename": str(SOURCE / entry["source"]), "destination_path": FOLDER,
                    "destination_name": name, "automated": True, "replace_existing": False, "save": False}
        for key, value in settings.items():
            task.set_editor_property(key, value)
        tools.import_asset_tasks([task])
        texture = assets.load_asset(path)
        require(isinstance(texture, unreal.Texture2D), f"Ocean texture import failed: {path}")
        texture.set_editor_property("srgb", True)
        texture.set_editor_property("compression_no_alpha", False)
        texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_DEFAULT)
        texture.set_editor_property("address_x", unreal.TextureAddress.TA_WRAP)
        texture.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
        texture.set_editor_property("lod_group", unreal.TextureGroup.TEXTUREGROUP_WORLD)
        texture = save(texture, entry["sha256"])
    require((texture.blueprint_get_size_x(), texture.blueprint_get_size_y()) == (1024, 512)
            and texture.get_editor_property("srgb")
            and not texture.get_editor_property("compression_no_alpha")
            and texture.get_editor_property("address_x") == unreal.TextureAddress.TA_WRAP
            and texture.get_editor_property("address_y") == unreal.TextureAddress.TA_CLAMP
            and texture.get_editor_property("lod_group") == unreal.TextureGroup.TEXTUREGROUP_WORLD
            and texture.get_editor_property("compression_settings") == unreal.TextureCompressionSettings.TC_DEFAULT,
            f"Ocean texture semantics changed: {path}")
    return texture


def create_master(texture, existing, digest):
    material = existing.get(MASTER)
    if material is None:
        material = tools.create_asset(MASTER, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
        require(material is not None, "Could not create the ocean material")
        sample = graph.create_material_expression(material, unreal.MaterialExpressionTextureSampleParameter2D,
                                                  -320, 0)
        require(sample is not None, "Could not create SurfaceMap in the ocean material")
        sample.set_editor_property("parameter_name", SURFACE_MAP)
        sample.set_editor_property("texture", texture)
        sample.set_editor_property("sampler_type", unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
        material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_DEFAULT_LIT)
        require(graph.connect_material_property(sample, "RGB", unreal.MaterialProperty.MP_BASE_COLOR)
                and graph.connect_material_property(sample, "A", unreal.MaterialProperty.MP_ROUGHNESS),
                "Could not wire the ocean texture's color and roughness")
        errors = graph.recompile_material(material)
        require(not errors, f"Ocean master compilation failed: {errors}")
        material = save(material, digest)
    nodes = graph.get_material_expressions(material)
    require(len(nodes) == 1
            and isinstance(nodes[0], unreal.MaterialExpressionTextureSampleParameter2D)
            and str(nodes[0].get_editor_property("parameter_name")) == SURFACE_MAP
            and nodes[0].get_editor_property("texture") == texture
            and graph.get_material_property_input_node(material, unreal.MaterialProperty.MP_BASE_COLOR) == nodes[0]
            and graph.get_material_property_input_node(material, unreal.MaterialProperty.MP_ROUGHNESS) == nodes[0]
            and material.get_editor_property("shading_model") == unreal.MaterialShadingModel.MSM_DEFAULT_LIT,
            "Ocean master must use one texture sample for its lit surface and roughness")
    return material


def create_instance(index, material, texture, existing, digest):
    name = f"MI_PaxOceanWorld_{index:02d}"
    instance = existing.get(name)
    if instance is None:
        instance = tools.create_asset(name, FOLDER, unreal.MaterialInstanceConstant,
                                      unreal.MaterialInstanceConstantFactoryNew())
        require(instance is not None, f"Could not create {name}")
        graph.set_material_instance_parent(instance, material)
        # UE 5.8's editing library applies the override and refreshes the
        # instance, but returns its unchanged false result variable.
        graph.set_material_instance_texture_parameter_value(instance, SURFACE_MAP, texture)
    overrides = instance.get_editor_property("texture_parameter_values")
    require(instance.get_editor_property("parent") == material
            and len(overrides) == 1
            and str(overrides[0].get_editor_property("parameter_info").get_editor_property("name")) == SURFACE_MAP
            and overrides[0].get_editor_property("parameter_value") == texture
            and graph.get_material_instance_texture_parameter_value(instance, SURFACE_MAP) == texture,
            f"Ocean material instance does not bind its expected texture: {name}")
    return save(instance, digest) if name not in existing else instance


def main():
    manifest_hash, entries = source_tables()
    expected = [(MASTER, unreal.Material, manifest_hash)]
    for entry in entries:
        expected += [(entry["texture"], unreal.Texture2D, entry["sha256"]),
                     (f'MI_PaxOceanWorld_{entry["variant"]:02d}', unreal.MaterialInstanceConstant, entry["sha256"])]
    existing = preflight(expected)
    textures = [import_texture(entry, existing) for entry in entries]
    master = create_master(textures[0], existing, manifest_hash)
    instances = [create_instance(index, master, texture, existing, entries[index]["sha256"])
                 for index, texture in enumerate(textures)]
    package_records = {}
    for asset in [*textures, master, *instances]:
        path = CONTENT / f"{asset.get_name()}.uasset"
        require(path.stat().st_size > 0, f"An ocean package has no bytes: {path}")
        package_records[asset.get_path_name()] = {"sha256": sha256(path), "size_bytes": path.stat().st_size}
    report = {"success": True, "schema": SCHEMA, "source_sha256": manifest_hash,
              "reused_assets": len(existing), "packages": package_records}
    RECEIPT.parent.mkdir(parents=True, exist_ok=True)
    pending = RECEIPT.with_suffix(".pending")
    pending.write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    pending.replace(RECEIPT)
    unreal.log(f"Pax Ocean Worlds: four textures, one master, four instances verified in {RECEIPT}")


main()
