"""Import approved public NASA title inputs. Coordinator launches Unreal.

Outputs only /Game/Pax/TitleAssets/NASA20261125 and its import-receipt.json.
Never imports the restricted user asset folder. No engine process is launched.
"""
from pathlib import Path
import hashlib
import json
import unreal

PROJECT = Path(__file__).resolve().parents[3]
ROOT = PROJECT / "Assets/Title/NASA20261125"
DEST = "/Game/Pax/TitleAssets/NASA20261125"
EAL = unreal.EditorAssetLibrary
MEL = unreal.MaterialEditingLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()
MESH = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
ROSTER = []
PROGRESS = None


def sha(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def package(asset):
    return asset.get_path_name().split(".")[0]


def register(asset):
    if asset not in ROSTER:
        ROSTER.append(asset)
    return asset


def flush_progress():
    (ROOT / "import-progress.json").write_text(json.dumps(PROGRESS, indent=2) + "\n", encoding="utf-8")


def owned_existing(target):
    if not EAL.does_asset_exist(target):
        return None
    expected = PROGRESS["saved_packages"].get(target)
    file = PROJECT / "Content" / (target.removeprefix("/Game/") + ".uasset")
    assert expected and file.is_file() and sha(file) == expected, "Refusing unknown or changed existing package: " + target
    return register(EAL.load_asset(target))


def create(name, folder, cls, factory):
    target = DEST + "/" + folder + "/" + name
    existing = owned_existing(target)
    if existing:
        assert isinstance(existing, cls)
        if isinstance(existing, unreal.Material):
            MEL.delete_all_material_expressions(existing)
        return existing
    asset = TOOLS.create_asset(name, DEST + "/" + folder, cls, factory)
    assert asset is not None
    return register(asset)


def import_one(path, name, folder, mesh=False):
    existing = owned_existing(DEST + "/" + folder + "/" + name)
    if existing:
        assert isinstance(existing, unreal.StaticMesh if mesh else unreal.Texture2D)
        return existing
    task = unreal.AssetImportTask()
    values = {"filename": str(path), "destination_path": DEST + "/" + folder,
              "destination_name": name, "replace_existing": False, "automated": True, "save": False}
    if mesh:
        values["factory"] = unreal.FbxFactory()
        options = unreal.FbxImportUI()
        for key, value in {"import_mesh": True, "import_materials": False, "import_textures": False,
                           "import_as_skeletal": False, "automated_import_should_detect_type": False,
                           "mesh_type_to_import": unreal.FBXImportType.FBXIT_STATIC_MESH}.items():
            options.set_editor_property(key, value)
        data = unreal.FbxStaticMeshImportData()
        for key, value in {"combine_meshes": True, "generate_lightmap_u_vs": False, "auto_generate_collision": False,
                           "remove_degenerates": False, "normal_import_method": unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS,
                           "convert_scene": True, "convert_scene_unit": True, "import_uniform_scale": 1.}.items():
            data.set_editor_property(key, value)
        options.set_editor_property("static_mesh_import_data", data)
        values["options"] = options
    else:
        values["factory"] = unreal.TextureFactory()
    for key, value in values.items():
        task.set_editor_property(key, value)
    TOOLS.import_asset_tasks([task])
    paths = task.get_editor_property("imported_object_paths")
    assert len(paths) == 1, str(paths)
    return register(EAL.load_asset(paths[0]))


def expression(material, kind, **properties):
    node = MEL.create_material_expression(material, getattr(unreal, "MaterialExpression" + kind), 0, 0)
    for key, value in properties.items():
        node.set_editor_property(key, value)
    return node


def connect(node, material, prop, output=""):
    assert MEL.connect_material_property(node, output, getattr(unreal.MaterialProperty, "MP_" + prop))


def finish_compilation():
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    unreal.SystemLibrary.execute_console_command(world, "Editor.AsyncAssetCompilationFinishAll")


def scaled_normal(material, sample, scale):
    if abs(scale - 1.) < 0.000001:
        return sample
    factor = expression(material, "Constant3Vector", constant=unreal.LinearColor(scale, scale, 1., 1.))
    multiply = expression(material, "Multiply")
    assert MEL.connect_material_expressions(sample, "RGB", multiply, "A")
    assert MEL.connect_material_expressions(factor, "", multiply, "B")
    normal = expression(material, "Normalize")
    pins = list(MEL.get_material_expression_input_names(normal))
    assert len(pins) == 1, str(pins)
    assert MEL.connect_material_expressions(multiply, "", normal, str(pins[0]))
    return normal


def create_title_clouds(mask):
    """A title-only unlit layer avoids lit-translucency lighting-channel limits."""
    material = create("M_Title_Clouds", "Materials", unreal.Material, unreal.MaterialFactoryNew())
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    color = expression(material, "VectorParameter", parameter_name="Color", default_value=unreal.LinearColor(1., 1., 1., 1.))
    density = expression(material, "ScalarParameter", parameter_name="Density", default_value=.1)
    sample = expression(material, "TextureSample", texture=mask, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
    opacity = expression(material, "Multiply")
    assert MEL.connect_material_expressions(sample, "R", opacity, "A")
    assert MEL.connect_material_expressions(density, "", opacity, "B")
    connect(color, material, "EMISSIVE_COLOR")
    connect(opacity, material, "OPACITY")
    MEL.recompile_material(material)
    return material


def main():
    global PROGRESS
    assert MESH is not None, ("StaticMeshEditorSubsystem requires initialized editor startup. "
        "Use UnrealEditor-Cmd -RenderOffscreen -ExecutePythonScript=...; -run=pythonscript is unsupported. "
        "The legacy EditorStaticMeshLibrary.ImportLOD delegates to the same unavailable subsystem.")
    assert not (ROOT / "import-receipt.json").exists(), "Completed admission exists"
    manifest = json.loads((ROOT / "manifest.json").read_text(encoding="utf-8"))
    prepared = json.loads((ROOT / "prepared/preparation-receipt.json").read_text(encoding="utf-8"))
    texture_plan = json.loads((ROOT / "texture-preparation.json").read_text(encoding="utf-8"))
    assert prepared["source_manifest_sha256"] == sha(ROOT / "manifest.json")
    progress_file = ROOT / "import-progress.json"
    provenance = {"source_manifest_sha256": sha(ROOT / "manifest.json"), "preparation_receipt_sha256": sha(ROOT / "prepared/preparation-receipt.json")}
    PROGRESS = json.loads(progress_file.read_text(encoding="utf-8")) if progress_file.exists() else dict(provenance, saved_packages={})
    assert all(PROGRESS.get(key) == value for key, value in provenance.items()), "Partial import provenance changed"
    flush_progress()
    for source in manifest["sources"]:
        assert sha(source["path"]) == source["sha256"]
    for entry in prepared["station"]["lods"] + [prepared["earth"]] + prepared["images"] + [texture_plan]:
        assert sha(entry["file"]) == entry["sha256"], "Prepared input changed"
    images = {image["index"]: image for image in prepared["images"]}
    textures = {}

    def sample(material, binding, kind):
        image_index = prepared["textures"][binding["index"]]["source"]
        key = (image_index, kind)
        if key not in textures:
            texture = import_one(images[image_index]["file"], f"T_Title_ISS_I{image_index:02d}_{kind}", "Textures")
            texture.set_editor_property("srgb", kind == "Color")
            texture.set_editor_property("max_texture_size", 2048)
            if kind == "Normal":
                texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
                texture.set_editor_property("flip_green_channel", True)
            textures[key] = texture
        sampler = {"Color": unreal.MaterialSamplerType.SAMPLERTYPE_COLOR,
                   "Linear": unreal.MaterialSamplerType.SAMPLERTYPE_MASKS,
                   "Normal": unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL}[kind]
        node = expression(material, "TextureSample", texture=textures[key], sampler_type=sampler)
        coordinates = expression(material, "TextureCoordinate", coordinate_index=binding.get("texCoord", 0))
        assert MEL.connect_material_expressions(coordinates, "", node, "UVs")
        return node

    materials = {}
    for definition in prepared["station"]["materials"]:
        material = create(definition["slot"], "Materials", unreal.Material, unreal.MaterialFactoryNew())
        raw = definition["gltf"]
        pbr = raw.get("pbrMetallicRoughness", {})
        factor = pbr.get("baseColorFactor", [1., 1., 1., 1.])
        color = expression(material, "Constant3Vector", constant=unreal.LinearColor(*factor[:3], 1.))
        if "baseColorTexture" in pbr:
            multiply = expression(material, "Multiply")
            assert MEL.connect_material_expressions(sample(material, pbr["baseColorTexture"], "Color"), "RGB", multiply, "A")
            assert MEL.connect_material_expressions(color, "", multiply, "B")
            color = multiply
        connect(color, material, "BASE_COLOR")
        if "metallicRoughnessTexture" in pbr:
            packed = sample(material, pbr["metallicRoughnessTexture"], "Linear")
            connect(packed, material, "ROUGHNESS", "G")
            connect(packed, material, "METALLIC", "B")
        else:
            connect(expression(material, "Constant", r=pbr.get("roughnessFactor", 1.)), material, "ROUGHNESS")
            connect(expression(material, "Constant", r=pbr.get("metallicFactor", 1.)), material, "METALLIC")
        connect(expression(material, "Constant", r=.22), material, "SPECULAR")
        if "normalTexture" in raw:
            node = sample(material, raw["normalTexture"], "Normal")
            scale = raw["normalTexture"].get("scale", 1.)
            connect(scaled_normal(material, node, scale), material, "NORMAL", "RGB" if abs(scale-1.) < .000001 else "")
        if "occlusionTexture" in raw:
            connect(sample(material, raw["occlusionTexture"], "Linear"), material, "AMBIENT_OCCLUSION", "R")
        material.set_editor_property("two_sided", raw.get("doubleSided", False))
        MEL.recompile_material(material)
        materials[definition["slot"]] = material

    earth_texture = import_one(texture_plan["file"], "T_Title_Earth_BMNG", "Textures")
    earth_texture.set_editor_property("srgb", True)
    earth_texture.set_editor_property("max_texture_size", 4096)
    earth_material = create("M_Title_Earth", "Materials", unreal.Material, unreal.MaterialFactoryNew())
    earth_sample = expression(earth_material, "TextureSample", texture=earth_texture, sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    connect(earth_sample, earth_material, "BASE_COLOR", "RGB")
    connect(expression(earth_material, "Constant", r=.88), earth_material, "ROUGHNESS")
    connect(expression(earth_material, "Constant", r=.12), earth_material, "SPECULAR")
    MEL.recompile_material(earth_material)
    cloud_mask = EAL.load_asset("/Game/Pax/Textures/0fb34c6a35973baa/T_PaxPlanet_Clouds")
    assert isinstance(cloud_mask, unreal.Texture2D), "Existing project-owned cloud mask missing"
    create_title_clouds(cloud_mask)
    earth = import_one(prepared["earth"]["file"], "SM_Title_Earth", "Meshes", True)
    finish_compilation()
    earth.set_material(0, earth_material)
    station = import_one(prepared["station"]["lods"][0]["file"], "SM_Title_ISS", "Meshes", True)
    finish_compilation()
    for level in (1, 2, 3):
        assert MESH.import_lod(station, level, prepared["station"]["lods"][level]["file"]) == level
        finish_compilation()
    for index, slot in enumerate(station.get_editor_property("static_materials")):
        alias = str(slot.get_editor_property("material_slot_name"))
        assert alias in materials, "Unreviewed/lost NASA material slot: " + alias
        station.set_material(index, materials[alias])
    assert station.get_num_lods() == 4
    MESH.set_lod_screen_sizes(station, [1., .75, .45, .18])
    for asset in ROSTER:
        assert EAL.save_loaded_asset(asset, False), "Could not save public title package"
        name = package(asset)
        PROGRESS["saved_packages"][name] = sha(PROJECT / "Content" / (name.removeprefix("/Game/") + ".uasset"))
        flush_progress()
    runtime = []
    for asset in ROSTER:
        name = package(asset)
        file = PROJECT / "Content" / (name.removeprefix("/Game/") + ".uasset")
        assert file.is_file()
        runtime.append({"package": name, "file": str(file), "relative_file": file.relative_to(PROJECT).as_posix(), "size_bytes": file.stat().st_size, "sha256": sha(file)})
    receipt = {"schema": "pax-public-nasa-title-import-v1", "canonical_root": DEST,
               "source_manifest_sha256": sha(ROOT / "manifest.json"), "preparation_receipt_sha256": sha(ROOT / "prepared/preparation-receipt.json"),
               "import_script_sha256": sha(__file__), "runtime_packages": runtime,
               "station_lod_triangles": [station.get_num_triangles(level) for level in range(4)],
               "earth_texture_dimensions": [4096, 2048], "scope": "Saved Unreal package inventory and hashes, not cooked-runtime or artistic acceptance"}
    (ROOT / "import-receipt.json").write_text(json.dumps(receipt, indent=2) + "\n", encoding="utf-8")
    unreal.log("PAX_NASA_TITLE_IMPORT_COMPLETE " + json.dumps({"packages": len(runtime), "receipt": str(ROOT / "import-receipt.json")}))


if __name__ == "__main__":
    main()
