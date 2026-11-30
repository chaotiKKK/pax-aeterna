"""Import prepared Meshy meshes in the initialized Unreal editor."""

import hashlib
import json
import math
import os
from pathlib import Path

import unreal


PROJECT = Path(__file__).resolve().parents[3]
SOURCES = PROJECT / "Assets/Generated/Meshy/20261127-system-assets"
DEST = "/Game/Pax/Generated/Meshy/SystemAssets_20261127"
ASSETS = {
    "gas-giant": ("System_GasGiant_Meshy01", 6500),
    "asteroid": ("System_Asteroid_Meshy01", 3500),
}
VISUAL_SOURCE = PROJECT / "Assets/Generated/Meshy/20261127-visual-overhaul"
VISUAL_DEST = "/Game/Pax/Generated/Meshy/VisualOverhaul_20261127"
VISUAL_ASSETS = {
    "terran-corvette": ("MeshyCorvette_Terran", 7500),
    "organic-corvette": ("MeshyCorvette_Organic", 7500),
    "crystalline-corvette": ("MeshyCorvette_Crystalline", 7500),
    "terran-armor-fragment": ("MeshyFragment_Terran", 600),
    "organic-carapace-fragment": ("MeshyFragment_Organic", 600),
    "crystalline-hull-fragment": ("MeshyFragment_Crystalline", 600),
}
FRAGMENT_SOURCE = PROJECT / "Assets/Generated/Meshy/20261128-faction-debris"
FRAGMENT_DEST = "/Game/Pax/Generated/Meshy/VisualOverhaul_20261128"
FRAGMENT_ASSETS = {
    "terran-armor-shard": ("MeshyFragment_Terran_ArmorShard", 3000),
    "terran-reactor-shard": ("MeshyFragment_Terran_ReactorShard", 3000),
    "organic-carapace-shard": ("MeshyFragment_Organic_CarapaceShard", 3000),
    "organic-biostrut-shard": ("MeshyFragment_Organic_BiostrutShard", 3000),
    "crystalline-prism-shard": ("MeshyFragment_Crystalline_PrismShard", 3000),
    "crystalline-lattice-shard": ("MeshyFragment_Crystalline_LatticeShard", 3000),
}
COMMAND_SOURCE = PROJECT / "Assets/Generated/Meshy/20261127-command-ships"
COMMAND_DEST = "/Game/Pax/Meshy/CommandShips"
COMMAND_ASSETS = {
    "terran-command": ("MeshyCommand_Terran", 10000),
    "organic-command": ("MeshyCommand_Organic", 10000),
    "crystalline-command": ("MeshyCommand_Crystalline", 10000),
}
COMMAND_LOD_LIMITS = (10000, 4500, 1200)
FACILITY_SOURCE = PROJECT / "Assets/Generated/Meshy/20261127-building-facilities"
FACILITY_DEST = "/Game/Pax/Meshy/Facilities"
FACILITY_ASSETS = {
    "planet-yard": ("MeshyFacility_PlanetYard", 3500),
    "orbital-yard": ("MeshyFacility_OrbitalYard", 3500),
    "gas-skimmer": ("MeshyFacility_GasSkimmer", 3500),
}
FACILITY_DIMENSIONS_METRES = {
    "planet-yard": (6.57, 5.475, 2.11),
    "orbital-yard": (7.446, 5.27425, 1.33),
    "gas-skimmer": (11.95, 11.95, 2.795),
}
FACILITY_CENTERS_METRES = {
    "planet-yard": (0., 0., 1.055),
    "orbital-yard": (0., 0., .215),
    "gas-skimmer": (0., 0., .5525),
}
FACILITY_LOD_LIMITS = (3500, 1200, 400)
TRAFFIC_SOURCE = PROJECT / "Assets/Generated/Meshy/20261128-traffic-and-arks"
TRAFFIC_DEST = "/Game/Pax/Meshy/TrafficAndArks"
TRAFFIC_ROLE = "title-iss-cargo-shuttle"
TRAFFIC_STEM = "MeshyTraffic_ISSCargoShuttle"
TRAFFIC_LOD_LIMITS = (12500, 4500, 900)
DOCKING_COLLAR = "DockingCollar"
ARK_LOD_LIMITS = (10000, 4500, 1200)
ARK_ASSETS = {
    "terran-colony-ark": "MeshyArk_Terran",
    "organic-colony-ark": "MeshyArk_Organic",
    "crystalline-colony-ark": "MeshyArk_Crystalline",
}
ARK_DIMENSIONS_METRES = {
    "terran-colony-ark": (10.0859403610, 4.0268793106, 1.8713978529),
    "organic-colony-ark": (9.1070318222, 12.1632986069, 1.1293153167),
    "crystalline-colony-ark": (11.0476799011, 8.9025402069, 1.3362537622),
}
ARK_NORMAL_REPAIR_COUNTS = {"terran-colony-ark": 2, "organic-colony-ark": 4}


def resolve_import_spec(role):
    if role == TRAFFIC_ROLE:
        return TRAFFIC_STEM, TRAFFIC_LOD_LIMITS[0], TRAFFIC_SOURCE, TRAFFIC_SOURCE / "source" / f"{role}.glb", TRAFFIC_DEST, ""
    if role in ARK_ASSETS:
        return ARK_ASSETS[role], ARK_LOD_LIMITS[0], TRAFFIC_SOURCE, TRAFFIC_SOURCE / "source" / f"{role}.glb", TRAFFIC_DEST, ""
    if role in FACILITY_ASSETS:
        name, maximum = FACILITY_ASSETS[role]
        return name, maximum, FACILITY_SOURCE, FACILITY_SOURCE / "source" / f"{role}.glb", FACILITY_DEST, ""
    if role in COMMAND_ASSETS:
        name, maximum = COMMAND_ASSETS[role]
        return name, maximum, COMMAND_SOURCE, COMMAND_SOURCE / "source" / f"{role}.glb", COMMAND_DEST, ""
    if role in FRAGMENT_ASSETS:
        name, maximum = FRAGMENT_ASSETS[role]
        return name, maximum, FRAGMENT_SOURCE, FRAGMENT_SOURCE / "source" / f"{role}.glb", FRAGMENT_DEST, "Meshes"
    if role in VISUAL_ASSETS:
        name, maximum = VISUAL_ASSETS[role]
        return name, maximum, VISUAL_SOURCE, VISUAL_SOURCE / "source" / f"{role}.glb", VISUAL_DEST, "Meshes"
    name, maximum = ASSETS[role]
    return name, maximum, SOURCES, SOURCES / f"{role}.glb", DEST, "Meshes"


def sha256(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def configure(obj, properties):
    for key, value in properties.items():
        obj.set_editor_property(key, value)
    return obj


def import_file(path, name, folder, destination, mesh=False):
    task = unreal.AssetImportTask()
    target = f"{destination}/{folder}" if folder else destination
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


def make_material(name, textures, prepared, destination, instanced, material=None):
    mel = unreal.MaterialEditingLibrary
    if material is None:
        tools = unreal.AssetToolsHelpers.get_asset_tools()
        material = tools.create_asset(name, f"{destination}/Materials", unreal.Material, unreal.MaterialFactoryNew())
    else:
        mel.delete_all_material_expressions(material)
    assert material is not None
    if instanced:
        material.set_editor_property("used_with_instanced_static_meshes", True)

    def node(kind, x, y, **properties):
        cls = getattr(unreal, "MaterialExpression" + kind)
        return configure(mel.create_material_expression(material, cls, x, y), properties)

    def connect(source, channel, prop):
        assert mel.connect_material_property(source, channel, prop)

    def multiply(source, channel, multiplier, y):
        product = node("Multiply", -240, y)
        assert mel.connect_material_expressions(source, channel, product, "A")
        assert mel.connect_material_expressions(multiplier, "", product, "B")
        return product

    samplers = {
        "BaseColor": unreal.MaterialSamplerType.SAMPLERTYPE_COLOR,
        "Normal": unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL,
        "ORM": unreal.MaterialSamplerType.SAMPLERTYPE_MASKS,
    }
    samples = {kind: node("TextureSample", -720, index * 260, texture=texture, sampler_type=samplers[kind])
               for index, (kind, texture) in enumerate(textures.items())}
    props = unreal.MaterialProperty
    color_factor = prepared["base_color_factor"]
    assert len(color_factor) == 4 and color_factor[3] == 1.0
    color = multiply(samples["BaseColor"], "RGB", node("Constant3Vector", -480, 80,
                     constant=unreal.LinearColor(*color_factor)), 0)
    if name.startswith(("M_MeshyCorvette_", "M_MeshyCommand_", "M_MeshyArk_")):
        # Every assembly uses the same textured surface. Arena pilots can opt
        # into a local team tint while campaign and designer keep the default.
        luminance = node("DotProduct", -20, 160)
        weights = node("Constant3Vector", -240, 260, constant=unreal.LinearColor(.2126, .7152, .0722, 1.))
        assert mel.connect_material_expressions(color, "", luminance, "A")
        assert mel.connect_material_expressions(weights, "", luminance, "B")
        tint = node("VectorParameter", -240, 400, parameter_name="BaseColor",
                    default_value=unreal.LinearColor(1., 1., 1., 1.))
        team_color = multiply(tint, "RGB", node("Constant", -480, 415, r=2.5), 390)
        tinted_surface = node("Multiply", 200, 160)
        assert mel.connect_material_expressions(team_color, "", tinted_surface, "A")
        assert mel.connect_material_expressions(luminance, "", tinted_surface, "B")
        strength = node("ScalarParameter", 0, 410, parameter_name="TeamTintStrength", default_value=0.)
        mix = node("LinearInterpolate", 420, 0)
        assert mel.connect_material_expressions(color, "", mix, "A")
        assert mel.connect_material_expressions(tinted_surface, "", mix, "B")
        assert mel.connect_material_expressions(strength, "", mix, "Alpha")
        color = mix
    if name.startswith("M_MeshyFacility_"):
        # Preserve the textured PBR surface while the existing building batches
        # retain their empire accent through their established parameter name.
        accent = node("VectorParameter", -240, 400, parameter_name="AccentColor",
                      default_value=unreal.LinearColor(.21, .78, 1., 1.))
        tinted_surface = multiply(color, "", accent, 390)
        strength = node("Constant", 0, 410, r=.18)
        mix = node("LinearInterpolate", 420, 0)
        assert mel.connect_material_expressions(color, "", mix, "A")
        assert mel.connect_material_expressions(tinted_surface, "", mix, "B")
        assert mel.connect_material_expressions(strength, "", mix, "Alpha")
        color = mix
    connect(color, "", props.MP_BASE_COLOR)
    packed = samples["ORM"]
    connect(packed, "R", props.MP_AMBIENT_OCCLUSION)
    for channel, key, prop, y in (("G", "roughness_factor", props.MP_ROUGHNESS, 520),
                                   ("B", "metallic_factor", props.MP_METALLIC, 660)):
        factor = prepared[key]
        assert math.isfinite(factor) and 0 <= factor <= 1
        connect(multiply(packed, channel, node("Constant", -480, y, r=factor), y), "", prop)
    normal = samples["Normal"]
    scale = prepared["normal_scale"]
    assert math.isfinite(scale)
    if scale == 1.0:
        connect(normal, "RGB", props.MP_NORMAL)
    else:
        scaled = multiply(normal, "RGB", node("Constant3Vector", -480, 320,
                          constant=unreal.LinearColor(scale, scale, 1., 1.)), 300)
        unit = node("Normalize", -140, 300)
        inputs = mel.get_material_expression_input_names(unit)
        assert len(inputs) == 1
        assert mel.connect_material_expressions(scaled, "", unit, str(inputs[0]))
        connect(unit, "", props.MP_NORMAL)
    mel.recompile_material(material)
    return material


def finish_compilation():
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    unreal.SystemLibrary.execute_console_command(world, "Editor.AsyncAssetCompilationFinishAll")


def add_corvette_selection_collision(mesh, meshes):
    if meshes.get_simple_collision_count(mesh) == 0:
        assert meshes.add_simple_collisions(mesh, unreal.ScriptingCollisionShapeType.BOX) >= 0
        finish_compilation()
    assert meshes.get_simple_collision_count(mesh) == 1, mesh.get_path_name()


def add_traffic_docking_collar(mesh, location_cm, bounds):
    extent = bounds.box_extent
    origin = bounds.origin
    assert all(abs(position - center) <= half_size + .5 for position, center, half_size in
               zip(location_cm, (origin.x, origin.y, origin.z), (extent.x, extent.y, extent.z), strict=True)), location_cm
    assert mesh.find_socket(DOCKING_COLLAR) is None
    socket = configure(unreal.new_object(unreal.StaticMeshSocket, outer=mesh), {
        "socket_name": DOCKING_COLLAR,
        "relative_location": unreal.Vector(*location_cm),
        "relative_rotation": unreal.Rotator(yaw=180.),
        "relative_scale": unreal.Vector(1., 1., 1.),
    })
    mesh.add_socket(socket)
    attached = mesh.find_socket(DOCKING_COLLAR)
    assert attached == socket, mesh.get_path_name()
    position = attached.get_editor_property("relative_location")
    rotation = attached.get_editor_property("relative_rotation")
    assert all(math.isclose(actual, target, abs_tol=.001)
               for actual, target in zip((position.x, position.y, position.z), location_cm, strict=True))
    assert rotation.roll == rotation.pitch == 0. and abs(rotation.yaw) == 180.


def complete_corvette_collision(role, name, prepared_dir):
    """Finish selection collision for a verified first-pass import only."""
    receipt_path = prepared_dir / "unreal-import-receipt.json"
    original = receipt_path.read_bytes()
    receipt = json.loads(original)
    assert receipt["role"] == role and len(receipt["packages"]) == 5
    package = f"{VISUAL_DEST}/Meshes/SM_{name}"
    package_record = None
    for entry in receipt["packages"]:
        assert entry["package"].startswith(VISUAL_DEST + "/")
        local = PROJECT / "Content" / (entry["package"].removeprefix("/Game/") + ".uasset")
        assert sha256(local) == entry["sha256"], local
        if entry["package"] == package:
            package_record = entry
            package_file = local
    assert package_record is not None
    mesh = unreal.load_asset(f"{package}.SM_{name}")
    assert isinstance(mesh, unreal.StaticMesh)
    meshes = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    editor = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    with (prepared_dir / "unreal-import-before-selection-collision.json").open("xb") as backup:
        backup.write(original)
    add_corvette_selection_collision(mesh, meshes)
    assert editor.save_loaded_asset(mesh, only_if_is_dirty=False)
    package_record["sha256"] = sha256(package_file)
    receipt["selection_collision"] = "one simple box"
    temporary = receipt_path.with_suffix(".json.tmp")
    with temporary.open("x", encoding="utf-8") as file:
        json.dump(receipt, file, indent=2)
        file.write("\n")
    temporary.replace(receipt_path)
    unreal.log(f"PAX_MESHY_SELECTION_COLLISION_COMPLETE {role}")


def update_corvette_team_tint(role, name, prepared_dir, prepared):
    receipt_path = prepared_dir / "unreal-import-receipt.json"
    original = receipt_path.read_bytes()
    receipt = json.loads(original)
    assert receipt["role"] == role and receipt["selection_collision"] == "one simple box"
    records = {entry["package"]: entry for entry in receipt["packages"]}
    material_package = f"{VISUAL_DEST}/Materials/M_{name}"
    textures = {kind: f"{VISUAL_DEST}/Textures/T_{name}_{kind}" for kind in ("BaseColor", "Normal", "ORM")}
    assert set(records) == {material_package, f"{VISUAL_DEST}/Meshes/SM_{name}", *textures.values()}
    for package, entry in records.items():
        path = PROJECT / "Content" / (package.removeprefix("/Game/") + ".uasset")
        assert sha256(path) == entry["sha256"], path
        if package == material_package:
            material_path = path
    if receipt.get("team_tint") == "BaseColor / TeamTintStrength":
        return
    for backup, data in (("unreal-import-before-team-tint.json", original),
                         ("material-before-team-tint.uasset", material_path.read_bytes())):
        with (prepared_dir / backup).open("xb") as file:
            file.write(data)
    material = unreal.load_asset(material_package)
    assert isinstance(material, unreal.Material)
    texture_assets = {kind: unreal.load_asset(package) for kind, package in textures.items()}
    assert all(isinstance(texture, unreal.Texture2D) for texture in texture_assets.values())
    make_material(f"M_{name}", texture_assets, prepared, VISUAL_DEST, instanced=False, material=material)
    finish_compilation()
    editor = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    assert editor.save_loaded_asset(material, only_if_is_dirty=False)
    records[material_package]["sha256"] = sha256(material_path)
    receipt["team_tint"] = "BaseColor / TeamTintStrength"
    temporary = receipt_path.with_suffix(".json.tmp")
    with temporary.open("x", encoding="utf-8") as file:
        json.dump(receipt, file, indent=2)
        file.write("\n")
    temporary.replace(receipt_path)
    unreal.log(f"PAX_MESHY_TEAM_TINT_COMPLETE {role}")


def import_ark_lod0(meshes, mesh, source):
    # LOD0 was originally imported by FbxFactory. Use its synchronous reimport
    # result instead of ImportLOD's Interchange branch, which only reports dispatch.
    system = unreal.SystemLibrary
    world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
    flag = "Interchange.FeatureFlags.Import.FBX"
    previous = system.get_console_variable_int_value(flag)
    try:
        system.execute_console_command(world, f"{flag} 0")
        assert system.get_console_variable_int_value(flag) == 0, flag
        assert meshes.import_lod(mesh, 0, str(source)) == 0, source
    finally:
        system.execute_console_command(world, f"{flag} {previous}")
    finish_compilation()


def repair_ark_normals(role, revision):
    assert role in ARK_NORMAL_REPAIR_COUNTS, role
    assert revision.startswith("r") and revision[1:].isascii() and revision[1:].isdigit() and int(revision[1:]) >= 2, revision
    name, _, source, glb, destination, _ = resolve_import_spec(role)
    original_dir = source / f"prepared-{role}"
    repaired_dir = source / f"prepared-{role}-{revision}"
    source_root = source.resolve(strict=True)
    assert source_root.is_relative_to(PROJECT.resolve()), source_root
    for path in (original_dir, repaired_dir, glb):
        assert path.resolve(strict=True).is_relative_to(source_root), path
    receipt_path = original_dir / "unreal-import-receipt.json"
    mirror = repaired_dir / receipt_path.name
    pending = repaired_dir / "unreal-import-receipt.pending"
    assert not mirror.exists() and not pending.exists(), repaired_dir
    previous_preparation = original_dir / "preparation-receipt.json"
    repaired_preparation = repaired_dir / previous_preparation.name
    for path in (receipt_path, previous_preparation, repaired_preparation):
        assert path.resolve(strict=True).is_relative_to(path.parent.resolve()), path
    original_receipt_bytes = receipt_path.read_bytes()
    receipt = json.loads(original_receipt_bytes)
    old = json.loads(previous_preparation.read_bytes())
    new = json.loads(repaired_preparation.read_bytes())
    assert receipt["role"] == role and "geometry_repair" not in receipt
    assert receipt["preparation_sha256"] == sha256(previous_preparation)
    assert sha256(glb) == receipt["source_glb_sha256"] == old["source_glb_sha256"] == new["source_glb_sha256"]
    for prepared in (old, new):
        assert prepared["success"] and prepared["asset_name"] == f"SM_{name}" and prepared["kind"] == "ark"
        assert prepared["texture_import_limit"] == receipt["texture_import_limit"] == 2048
    assert new["target_dimensions_metres"] == old["target_dimensions_metres"]
    assert new["lod_triangles"] == old["lod_triangles"] == receipt["triangles"]
    repairs = [lod["invalid_corner_normal_repair"] for lod in new["lods"]]
    assert [repair["replaced_corners"] for repair in repairs] == [ARK_NORMAL_REPAIR_COUNTS[role], 0, 0]
    assert all(repair["nonunit_corners_after"] == 0 for repair in repairs)
    assert all(0. <= repair["max_unchanged_direction_degrees"] <= 1. for repair in repairs)

    texture_kinds = ("BaseColor", "Normal", "ORM")
    fbxs = [f"FBX/SM_{name}_LOD{lod}.fbx" for lod in range(3)]
    textures = [f"Textures/T_{name}_{kind}.png" for kind in texture_kinds]
    for relative in [*fbxs, *textures]:
        for directory, prepared in ((original_dir, old), (repaired_dir, new)):
            path = directory / relative
            assert path.resolve(strict=True).is_relative_to(directory.resolve()), path
            assert sha256(path) == prepared["files"][relative], path
        assert (old["files"][relative] != new["files"][relative]) == (relative == fbxs[0]), relative
    repaired_source = repaired_dir / fbxs[0]

    package = f"{destination}/SM_{name}"
    material_package = f"{destination}/Materials/M_{name}"
    records = {entry["package"]: entry for entry in receipt["packages"]}
    assert len(receipt["packages"]) == 5 and set(records) == {
        package, material_package, *(f"{destination}/Textures/T_{name}_{kind}" for kind in texture_kinds)}
    content = (PROJECT / "Content").resolve(strict=True)
    assert content.is_relative_to(PROJECT.resolve()), content
    package_files = {key: content / (key.removeprefix("/Game/") + ".uasset") for key in records}
    for key, path in package_files.items():
        assert path.resolve(strict=True).is_relative_to(content), path
        assert sha256(path) == records[key]["sha256"], path
    package_file = package_files[package]
    original_package_bytes = package_file.read_bytes()
    originals = {repaired_dir / "unreal-import-before-lod0-normal-repair.json": original_receipt_bytes,
                 repaired_dir / f"SM_{name}-before-lod0-normal-repair.uasset": original_package_bytes}

    object_path = f"{package}.SM_{name}"
    mesh = unreal.load_asset(object_path)
    material = unreal.load_asset(f"{material_package}.M_{name}")
    meshes = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    editor = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    assert isinstance(mesh, unreal.StaticMesh) and isinstance(material, unreal.Material) and meshes and editor
    finish_compilation()

    def mesh_contract():
        assert mesh.get_path_name() == object_path and mesh == unreal.load_asset(object_path)
        assert mesh.get_num_lods() == 3 and len(mesh.get_editor_property("static_materials")) == 1
        assert mesh.get_material(0) == material and meshes.get_simple_collision_count(mesh) == 1
        assert [mesh.get_num_triangles(lod) for lod in range(3)] == receipt["triangles"]
        for lod in range(3):
            assert mesh.get_num_sections(lod) == 1 and meshes.get_lod_material_slot(mesh, lod, 0) == 0
            assert meshes.get_num_uv_channels(mesh, lod) >= 1
        bounds = mesh.get_bounds()
        origin = [bounds.origin.x, bounds.origin.y, bounds.origin.z]
        dimensions = [2. * bounds.box_extent.x, 2. * bounds.box_extent.y, 2. * bounds.box_extent.z]
        assert all(math.isclose(value, expected, abs_tol=.5) for value, expected in
                   zip(dimensions, receipt["bounding_dimensions_cm"], strict=True)), dimensions
        assert all(math.isclose(value, expected, abs_tol=.5) for value, expected in
                   zip(origin, receipt["bounding_origin_cm"], strict=True)), origin
        body = mesh.get_editor_property("body_setup")
        assert body is not None
        boxes = body.get_editor_property("agg_geom").get_editor_property("box_elems")
        assert len(boxes) == 1
        box = boxes[0]
        center = box.get_editor_property("center")
        rotation = box.get_editor_property("rotation")
        collision = (center.x, center.y, center.z, rotation.roll, rotation.pitch, rotation.yaw,
                     *(box.get_editor_property(key) for key in ("x", "y", "z", "collision_enabled", "rest_offset")))
        return (tuple(meshes.get_lod_screen_sizes(mesh)), collision,
                body.get_editor_property("collision_trace_flag"), bounds.sphere_radius, dimensions, origin)

    before = mesh_contract()
    for backup, data in originals.items():
        if backup.exists():
            assert backup.resolve(strict=True).is_relative_to(repaired_dir.resolve()), backup
            assert backup.read_bytes() == data, backup
        else:
            with backup.open("xb") as file:
                file.write(data)

    import_ark_lod0(meshes, mesh, repaired_source)
    after = mesh_contract()
    assert after[:3] == before[:3], "LOD screen sizes or collision changed"
    assert receipt_path.read_bytes() == original_receipt_bytes
    assert all(sha256(path) == records[key]["sha256"] for key, path in package_files.items())

    original_mesh_hash = records[package]["sha256"]
    receipt["geometry_repair"] = {
        "lod": 0, "preparation_path": repaired_preparation.relative_to(PROJECT).as_posix(),
        "previous_preparation_sha256": receipt["preparation_sha256"],
        "original_fbx_sha256": old["files"][fbxs[0]], "repaired_fbx_sha256": new["files"][fbxs[0]],
        "original_mesh_sha256": original_mesh_hash, "prepared_corner_normal_repair": repairs[0],
    }
    receipt["preparation_sha256"] = sha256(repaired_preparation)
    receipt["bounding_radius_cm"], receipt["bounding_dimensions_cm"], receipt["bounding_origin_cm"] = after[3:]
    wrote_mirror = False
    wrote_pending = False
    try:
        assert editor.save_loaded_asset(mesh, only_if_is_dirty=False), object_path
        records[package]["sha256"] = sha256(package_file)
        assert records[package]["sha256"] != original_mesh_hash, package_file
        assert all(sha256(path) == records[key]["sha256"] for key, path in package_files.items())
        data = (json.dumps(receipt, indent=2) + "\n").encode("utf-8")
        with pending.open("xb") as file:
            wrote_pending = True
            file.write(data)
        with mirror.open("xb") as file:
            wrote_mirror = True
            file.write(data)
        pending.replace(receipt_path)
    except BaseException:
        if not package_file.is_file() or sha256(package_file) != original_mesh_hash:
            restore = package_file.with_suffix(".lod0-repair-restore.tmp")
            with restore.open("xb") as file:
                file.write(original_package_bytes)
            restore.replace(package_file)
        if wrote_pending:
            pending.unlink(missing_ok=True)
        if wrote_mirror:
            mirror.unlink(missing_ok=True)
        raise
    unreal.log(f"PAX_MESHY_ARK_LOD0_NORMAL_REPAIR_COMPLETE {role} {revision}")


def import_asset(role):
    name, max_triangles, source, source_glb, destination, mesh_folder = resolve_import_spec(role)
    prepared_dir = source / f"prepared-{role}"
    preparation_path = prepared_dir / "preparation-receipt.json"
    prepared = json.loads(preparation_path.read_text(encoding="utf-8"))
    assert prepared["success"] and prepared["asset_name"] == f"SM_{name}"
    assert sha256(source_glb) == prepared["source_glb_sha256"]
    is_corvette = name.startswith("MeshyCorvette_")
    is_command = role in COMMAND_ASSETS
    is_facility = role in FACILITY_ASSETS
    is_traffic = role == TRAFFIC_ROLE
    is_ark = role in ARK_ASSETS
    is_ship = is_corvette or is_command or is_ark
    traffic_and_arks_limits = TRAFFIC_LOD_LIMITS if is_traffic else ARK_LOD_LIMITS if is_ark else None
    if traffic_and_arks_limits is not None:
        assert prepared["kind"] == ("traffic" if is_traffic else "ark")
        assert prepared["texture_import_limit"] == 2048
        assert len(prepared["lod_triangles"]) == 3 and all(0 < value <= limit
                   for value, limit in zip(prepared["lod_triangles"], traffic_and_arks_limits, strict=True))
    if is_ark:
        assert all(math.isclose(value, target, rel_tol=1e-7, abs_tol=1e-7) for value, target in
                   zip(prepared["target_dimensions_metres"], ARK_DIMENSIONS_METRES[role], strict=True))
    if is_traffic:
        location = prepared["docking_collar_metres"]
        assert len(location) == 3 and all(math.isfinite(value) for value in location), location
        assert prepared["docking_collar_normal"] == [-1., 0., 0.]
        dock_location_cm = [100. * value for value in location]
    if is_command:
        assert prepared["kind"] == "command"
        assert len(prepared["lod_triangles"]) == 3 and all(0 < value <= limit
                   for value, limit in zip(prepared["lod_triangles"], COMMAND_LOD_LIMITS, strict=True))
    if is_facility:
        assert prepared["kind"] == "facility" and prepared["texture_import_limit"] == 1024
        assert len(prepared["lod_triangles"]) == 3 and all(0 < value <= limit
                   for value, limit in zip(prepared["lod_triangles"], FACILITY_LOD_LIMITS, strict=True))
        assert all(math.isclose(value, target, rel_tol=1e-7, abs_tol=1e-7)
                   for value, target in zip(prepared["target_dimensions_metres"], FACILITY_DIMENSIONS_METRES[role], strict=True))
        assert all(math.isclose(value, target, rel_tol=1e-7, abs_tol=1e-7)
                   for value, target in zip(prepared["target_bounds_center_metres"], FACILITY_CENTERS_METRES[role], strict=True))
    if is_corvette and os.environ.get("PAX_MESHY_CORVETTE_TEAM_TINT") == "1":
        update_corvette_team_tint(role, name, prepared_dir, prepared)
        return
    if is_corvette and os.environ.get("PAX_MESHY_REPAIR_EXISTING_CORVETTES") == "1":
        complete_corvette_collision(role, name, prepared_dir)
        return
    lod_files = [f"FBX/SM_{name}_LOD{lod}.fbx" for lod in range(3)]
    texture_kinds = ("BaseColor", "Normal", "ORM")
    texture_files = {kind: f"Textures/T_{name}_{kind}.png" for kind in texture_kinds}
    for relative in [*lod_files, *texture_files.values()]:
        assert sha256(prepared_dir / relative) == prepared["files"][relative], relative
    mesh_destination = f"{destination}/{mesh_folder}" if mesh_folder else destination
    packages = [f"{mesh_destination}/SM_{name}", f"{destination}/Materials/M_{name}"]
    packages.extend(f"{destination}/Textures/T_{name}_{kind}" for kind in texture_kinds)
    editor = unreal.get_editor_subsystem(unreal.EditorAssetSubsystem)
    meshes = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
    assert meshes is not None
    for package in packages:
        disk_path = PROJECT / "Content" / (package.removeprefix("/Game/") + ".uasset")
        assert not disk_path.exists() and not editor.does_asset_exist(package), package

    textures = {}
    compression = unreal.TextureCompressionSettings
    formats = {"BaseColor": compression.TC_DEFAULT, "Normal": compression.TC_NORMALMAP, "ORM": compression.TC_MASKS}
    for kind, path in texture_files.items():
        texture = import_file(prepared_dir / path, f"T_{name}_{kind}", "Textures", destination)
        assert isinstance(texture, unreal.Texture2D)
        textures[kind] = configure(texture, {
            "compression_settings": formats[kind], "srgb": kind == "BaseColor",
            "flip_green_channel": kind == "Normal", "max_texture_size": 1024 if is_facility else 512 if name.startswith("MeshyFragment_") else 2048,
        })
    material = make_material(f"M_{name}", textures, prepared, destination,
                             instanced=is_facility or role == "asteroid" or name.startswith("MeshyFragment_"))
    mesh = import_file(prepared_dir / lod_files[0], f"SM_{name}", mesh_folder, destination, mesh=True)
    assert isinstance(mesh, unreal.StaticMesh)
    finish_compilation()
    for index, path in enumerate(lod_files[1:], start=1):
        assert meshes.import_lod(mesh, index, str(prepared_dir / path)) == index
        finish_compilation()
    assert mesh.get_num_lods() == 3
    mesh.set_material(0, material)
    for lod in range(3):
        assert mesh.get_num_sections(lod) == 1
        assert meshes.get_num_uv_channels(mesh, lod) >= 1
        meshes.set_lod_material_slot(mesh, 0, lod, 0)
        assert meshes.get_lod_material_slot(mesh, lod, 0) == 0
    meshes.set_lod_screen_sizes(mesh, [1., .42, .13])
    assert mesh.get_material(0) == material
    triangles = [mesh.get_num_triangles(index) for index in range(3)]
    assert max_triangles >= triangles[0] > triangles[1] > triangles[2] > 0, triangles
    if traffic_and_arks_limits is not None:
        assert all(value <= limit for value, limit in zip(triangles, traffic_and_arks_limits, strict=True)), triangles
    if is_command:
        assert all(value <= limit for value, limit in zip(triangles, COMMAND_LOD_LIMITS, strict=True)), triangles
    if is_facility:
        assert all(value <= limit for value, limit in zip(triangles, FACILITY_LOD_LIMITS, strict=True)), triangles
    assert all(actual <= source for actual, source in zip(triangles, prepared["lod_triangles"], strict=True))
    bounds = mesh.get_bounds()
    radius = bounds.sphere_radius
    extent = bounds.box_extent
    dimensions = [2. * extent.x, 2. * extent.y, 2. * extent.z]
    if is_ship or is_facility:
        expected = [100. * value for value in prepared["target_dimensions_metres"]]
        assert all(math.isclose(actual, target, rel_tol=.02, abs_tol=.5)
                   for actual, target in zip(dimensions, expected, strict=True)), (dimensions, expected)
    else:
        assert 94. <= radius <= 106., radius
    origin = bounds.origin
    if is_facility:
        expected_origin = [100. * value for value in FACILITY_CENTERS_METRES[role]]
        assert all(math.isclose(value, target, rel_tol=.02, abs_tol=.5)
                   for value, target in zip((origin.x, origin.y, origin.z), expected_origin, strict=True)), (origin, expected_origin)
    else:
        center_tolerance_cm = 2. if is_traffic else 1.
        assert max(abs(origin.x), abs(origin.y), abs(origin.z)) <= center_tolerance_cm, origin
    if is_ship:
        add_corvette_selection_collision(mesh, meshes)
    if is_traffic:
        assert meshes.get_simple_collision_count(mesh) == 0
        add_traffic_docking_collar(mesh, dock_location_cm, bounds)
    finish_compilation()

    # Save dependencies first, so a partial save cannot activate a broken mesh.
    for asset in [*textures.values(), material, mesh]:
        assert editor.save_loaded_asset(asset, only_if_is_dirty=False), asset.get_path_name()
    receipt = {"role": role, "source_glb_sha256": prepared["source_glb_sha256"],
               "preparation_sha256": sha256(preparation_path), "triangles": triangles,
               "bounding_radius_cm": radius, "bounding_dimensions_cm": dimensions, "packages": []}
    if is_ship:
        receipt["selection_collision"] = "one simple box"
        receipt["team_tint"] = "BaseColor / TeamTintStrength"
    if is_traffic:
        receipt["docking_collar"] = {"name": DOCKING_COLLAR, "relative_location_cm": dock_location_cm,
                                     "outward_normal": prepared["docking_collar_normal"]}
    if traffic_and_arks_limits is not None:
        receipt["bounding_origin_cm"] = [origin.x, origin.y, origin.z]
        receipt["texture_import_limit"] = 2048
    if is_facility:
        receipt["bounding_origin_cm"] = [origin.x, origin.y, origin.z]
        receipt["accent_tint"] = "AccentColor; 18 percent textured-surface multiplication"
        receipt["instanced_static_meshes"] = True
        receipt["texture_import_limit"] = 1024
    for package in packages:
        path = PROJECT / "Content" / (package.removeprefix("/Game/") + ".uasset")
        receipt["packages"].append({"package": package, "sha256": sha256(path)})
    output = prepared_dir / "unreal-import-receipt.json"
    with output.open("x", encoding="utf-8") as file:
        json.dump(receipt, file, indent=2)
        file.write("\n")
    unreal.log(f"PAX_MESHY_SYSTEM_IMPORT_COMPLETE {role} {triangles}")


def main():
    roles = os.environ["PAX_MESHY_SYSTEM_KIND"].split(",")
    assert roles and len(roles) == len(set(roles))
    revision = os.environ.get("PAX_MESHY_SYSTEM_REPAIR_ARK_NORMALS")
    if revision:
        assert set(roles) <= ARK_NORMAL_REPAIR_COUNTS.keys(), roles
        for role in roles:
            repair_ark_normals(role, revision)
        return
    assert all(role in ASSETS or role in VISUAL_ASSETS or role in FRAGMENT_ASSETS or role in COMMAND_ASSETS or role in FACILITY_ASSETS
               or role == TRAFFIC_ROLE or role in ARK_ASSETS for role in roles), roles
    for role in roles:
        import_asset(role)


if __name__ == "__main__":
    main()
