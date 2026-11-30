"""Validated Blender import: isolated staging, mesh snapshots and rollback.

PAX_ASSET_SOURCE_ROOT selects an alternate source directory for failure trials.
Every source is parsed before the first Unreal write. Textures use immutable
content-addressed paths; existing mesh UObjects keep their identity.
"""
from pathlib import Path
import datetime
import json
import os
import sys
import uuid

import unreal

SCRIPT_DIR = Path(__file__).resolve().parent
if str(SCRIPT_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPT_DIR))
from import_contract import preflight_sources, run_transaction, ImportValidationError, sha256

PROJECT = SCRIPT_DIR.parents[2]
ROOT = Path(os.environ.get("PAX_ASSET_SOURCE_ROOT", str(PROJECT / "Tools/blender/out")))
HULL = "/Game/Pax/Materials/M_PaxHull"
PLANET = "/Game/Pax/Materials/M_PaxPlanet"
GROUPS = [
    (["CRV_Lance_01", "CRL_Vigil_01", "ARK_01"], "/Game/Pax/Ships", [HULL, HULL], True),
    (["PLN_Rock_01", "PLN_Ocean_01", "PLN_Gas_01"], "/Game/Pax/Planets", [PLANET], False),
    (["STN_Ring_01"], "/Game/Pax/Station", [HULL, HULL], True),
    (["AST_01", "AST_02", "AST_03"], "/Game/Pax/Asteroids", [PLANET], True),
]


def log(message):
    unreal.log("[PaxImport] " + str(message))


class UnrealImportBackend:
    def __init__(self, run_id):
        self.eal = unreal.EditorAssetLibrary
        self.tools = unreal.AssetToolsHelpers.get_asset_tools()
        self.mesh_tools = unreal.get_editor_subsystem(unreal.StaticMeshEditorSubsystem)
        self.stage_root = "/Game/PaxImportStaging/" + run_id
        self.backup_root = "/Game/PaxImportBackups/" + run_id
        self.summaries = {}

    def save(self, asset):
        if not self.eal.save_loaded_asset(asset, only_if_is_dirty=False):
            raise RuntimeError("Could not save " + asset.get_path_name())

    def mesh_options(self):
        options = unreal.FbxImportUI()
        for key, value in dict(import_mesh=True, import_materials=False,
                               import_textures=False, import_as_skeletal=False,
                               automated_import_should_detect_type=False,
                               mesh_type_to_import=unreal.FBXImportType.FBXIT_STATIC_MESH).items():
            options.set_editor_property(key, value)
        mesh = unreal.FbxStaticMeshImportData()
        for key, value in dict(combine_meshes=False, generate_lightmap_u_vs=False,
                               auto_generate_collision=False, remove_degenerates=True,
                               normal_import_method=unreal.FBXNormalImportMethod.FBXNIM_IMPORT_NORMALS,
                               vertex_color_import_option=unreal.VertexColorImportOption.REPLACE).items():
            mesh.set_editor_property(key, value)
        options.set_editor_property("static_mesh_import_data", mesh)
        return options

    def stage(self, record):
        if sha256(record["source"]) != record["sha256"]:
            raise ImportValidationError("Source changed after preflight: " + record["source"])
        folder = self.stage_root + "/" + record["name"]
        self.eal.make_directory(folder)
        task = unreal.AssetImportTask()
        for key, value in dict(filename=record["source"], destination_path=folder,
                               destination_name=record["name"] if record["kind"] == "texture" else "",
                               replace_existing=False, automated=True, save=True).items():
            task.set_editor_property(key, value)
        if record["kind"] == "mesh":
            task.set_editor_property("options", self.mesh_options())
        self.tools.import_asset_tasks([task])
        paths = [str(path) for path in task.get_editor_property("imported_object_paths")]
        if record["kind"] == "texture":
            if len(paths) != 1:
                raise ImportValidationError("Expected one imported texture: " + record["name"])
            texture = self.eal.load_asset(paths[0])
            normal = record["name"].endswith("_Normal")
            mask = record["name"].endswith(("_ORM", "_Clouds"))
            texture.set_editor_property("srgb", not (normal or mask))
            if normal:
                texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
                texture.set_editor_property("flip_green_channel", True)
            elif mask:
                texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
            self.save(texture)
            return paths[0]
        lods = {}
        for path in paths:
            asset = self.eal.load_asset(path)
            if not isinstance(asset, unreal.StaticMesh):
                continue
            for lod in range(3):
                if asset.get_name() == "{}_LOD{}".format(record["name"], lod):
                    lods[lod] = asset
        if set(lods) != {0, 1, 2}:
            raise ImportValidationError("Imported LOD set incomplete for {}: {}".format(record["name"], paths))
        base = lods[0]
        for asset in lods.values():
            self.apply_materials(asset, record["materials"])
        for lod in (1, 2):
            result = self.mesh_tools.set_lod_from_static_mesh(base, lod, lods[lod], 0, True)
            if result != lod:
                raise ImportValidationError("Could not attach LOD{} for {}".format(lod, record["name"]))
        if not self.mesh_tools.set_lod_screen_sizes(base, [1.0, 0.30, 0.08]):
            raise ImportValidationError("LOD screen size assignment failed")
        if record["collision"]:
            result = self.mesh_tools.add_simple_collisions(base, unreal.ScriptingCollisionShapeType.BOX)
            if result < 0:
                raise ImportValidationError("Collision failed for " + record["name"])
        self.save(base)
        return base.get_path_name()

    def apply_materials(self, mesh, paths):
        slots = list(mesh.get_editor_property("static_materials"))
        if not slots:
            raise ImportValidationError("Mesh has no material slot: " + mesh.get_name())
        for index in range(len(slots)):
            material = self.eal.load_asset(paths[min(index, len(paths) - 1)])
            if material is None:
                raise ImportValidationError("Required master material missing: " + paths[0])
            mesh.set_material(index, material)

    def finish_asset_compilation(self):
        world = unreal.get_editor_subsystem(unreal.UnrealEditorSubsystem).get_editor_world()
        if world is None:
            raise RuntimeError("Cannot validate async texture data without an Editor world")
        # Registered in AsyncCompilationHelpers.cpp as Editor.Async%sCompilationFinishAll,
        # AssetCompilingManager.cpp binds 'Asset' to FinishAllCompilation(). The
        # Texture2D Blueprint size getters otherwise expose the 32px placeholder.
        unreal.SystemLibrary.execute_console_command(world, "Editor.AsyncAssetCompilationFinishAll")

    def validate(self, record, path):
        asset = self.eal.load_asset(path)
        if record["kind"] == "texture":
            if not isinstance(asset, unreal.Texture2D):
                raise ImportValidationError("Expected Texture2D at {}: {}".format(path, asset))
            size = (asset.blueprint_get_size_x(), asset.blueprint_get_size_y())
            if size != (2048, 2048):
                self.finish_asset_compilation()
                size = (asset.blueprint_get_size_x(), asset.blueprint_get_size_y())
            if size != (2048, 2048):
                raise ImportValidationError("Invalid imported texture size {} after compilation: {}".format(size, path))
            normal = record["name"].endswith("_Normal")
            mask = record["name"].endswith(("_ORM", "_Clouds"))
            if asset.get_editor_property("srgb") != (not (normal or mask)):
                raise ImportValidationError("Texture color/data semantics changed: " + path)
            if normal and (not asset.get_editor_property("flip_green_channel") or
                    asset.get_editor_property("compression_settings") != unreal.TextureCompressionSettings.TC_NORMALMAP):
                raise ImportValidationError("Normal compression/handedness mismatch: " + path)
            if mask and asset.get_editor_property("compression_settings") != unreal.TextureCompressionSettings.TC_MASKS:
                raise ImportValidationError("Mask texture compression mismatch: " + path)
            return
        if not isinstance(asset, unreal.StaticMesh) or asset.get_num_lods() != 3:
            raise ImportValidationError("Expected 3 mesh LODs: " + path)
        triangles = [asset.get_num_triangles(lod) for lod in range(3)]
        uv_channels = [self.mesh_tools.get_num_uv_channels(asset, lod) for lod in range(3)]
        if any(count <= 0 for count in triangles):
            raise ImportValidationError("Empty imported mesh LOD: " + path)
        if any(count < 1 for count in uv_channels):
            raise ImportValidationError("Imported mesh LOD is missing UV0: " + path)
        if record["name"].startswith(("CRV_", "CRL_", "ARK_")) and triangles[2] > 5000:
            raise ImportValidationError("Imported ship LOD2 exceeds budget: " + path)
        if len(asset.get_editor_property("static_materials")) > 2:
            raise ImportValidationError("Mesh exceeds two material slots: " + path)
        self.summaries[record["name"]] = dict(triangles=triangles, lods=3, uv_channels=uv_channels,
                                              materials=len(asset.get_editor_property("static_materials")))

    def collision_state(self, mesh):
        body = mesh.get_editor_property("body_setup")
        if body is None:
            return None
        return dict(geometry=body.get_editor_property("agg_geom").copy(),
                    trace_flag=body.get_editor_property("collision_trace_flag"))

    def apply_collision(self, mesh, state, preserve_policy=False):
        # Never assign another asset's instanced BodySetup UObject. Copy the
        # reflected aggregate STRUCT, preserving custom primitives/convex data.
        body = mesh.get_editor_property("body_setup")
        policy = body.get_editor_property("collision_trace_flag") if body is not None else None
        if body is None and state is not None:
            if self.mesh_tools.add_simple_collisions(mesh, unreal.ScriptingCollisionShapeType.BOX) < 0:
                raise RuntimeError("Could not initialize owned collision body")
            body = mesh.get_editor_property("body_setup")
        if body is None:
            return
        if not self.mesh_tools.remove_collisions_with_notification(mesh, False):
            raise RuntimeError("Could not invalidate old collision data")
        if state is not None:
            body.set_editor_property("agg_geom", state["geometry"].copy())
            body.set_editor_property("collision_trace_flag", policy if preserve_policy and policy is not None else state["trace_flag"])
        # Setting this editable property to its SAME owned object invokes native
        # UStaticMesh::PostEditChangeProperty -> Build/physics and nav refresh.
        mesh.set_editor_property("body_setup", body)

    def snapshot(self, record):
        path = record["destination"]
        if not self.eal.does_asset_exist(path):
            return None
        if record["kind"] == "texture":
            return path  # Content-addressed textures are reused, never overwritten.
        backup = self.backup_root + "/" + record["name"]
        asset = self.eal.duplicate_asset(path, backup)
        if asset is None:
            raise RuntimeError("Snapshot failed: " + path)
        self.save(asset)
        return dict(path=backup, collision=self.collision_state(self.eal.load_asset(path)))

    def copy_mesh(self, source, destination, collision_state=None, restore=False):
        destination.set_editor_property("static_materials", source.get_editor_property("static_materials"))
        if not self.mesh_tools.remove_lods(destination):
            raise RuntimeError("Could not reset mesh LODs: " + destination.get_path_name())
        for lod in range(source.get_num_lods()):
            result = self.mesh_tools.set_lod_from_static_mesh(destination, lod, source, lod, True)
            if result != lod:
                raise RuntimeError("Could not copy mesh LOD: " + destination.get_path_name())
        if not self.mesh_tools.set_lod_screen_sizes(destination, self.mesh_tools.get_lod_screen_sizes(source)):
            raise RuntimeError("Could not copy LOD screen sizes")
        state = collision_state if restore else self.collision_state(source)
        self.apply_collision(destination, state, preserve_policy=not restore)
        self.save(destination)

    def promote(self, record, stage):
        path = record["destination"]
        if self.eal.does_asset_exist(path):
            if record["kind"] == "mesh":
                self.copy_mesh(self.eal.load_asset(stage), self.eal.load_asset(path))
            return
        asset = self.eal.duplicate_asset(stage, path)
        if asset is None:
            raise RuntimeError("Promotion failed: " + path)
        self.save(asset)

    def restore(self, record, snapshot):
        path = record["destination"]
        if snapshot is None:
            if self.eal.does_asset_exist(path) and not self.eal.delete_asset(path):
                raise RuntimeError("Could not remove newly promoted asset: " + path)
        elif record["kind"] == "mesh":
            self.copy_mesh(self.eal.load_asset(snapshot["path"]), self.eal.load_asset(path),
                           collision_state=snapshot["collision"], restore=True)

    def validate_canonical(self, record):
        self.validate(record, record["destination"])


def main():
    records = preflight_sources(ROOT, GROUPS)  # Before creating editor objects.
    run_id = datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%dT%H%M%S") + "_" + uuid.uuid4().hex[:8]
    backend = UnrealImportBackend(run_id)
    paths = run_transaction(records, backend)
    receipt = dict(run_id=run_id, success=True, source_root=str(ROOT), assets=records,
                   mesh_validation=backend.summaries, backups=backend.backup_root,
                   staging=backend.stage_root, canonical_paths=paths)
    output = PROJECT / "Saved/PaxImport"
    output.mkdir(parents=True, exist_ok=True)
    text = json.dumps(receipt, indent=2)
    (output / (run_id + ".json")).write_text(text, encoding="utf8")
    pending = output / "latest-success.pending"
    pending.write_text(text, encoding="utf8")
    pending.replace(output / "latest-success.json")
    log("SUCCESS: {} validated assets; receipt {}".format(len(records), output / (run_id + ".json")))
    # Retain staging as inspectable evidence rather than deleting project directories.


if __name__ == "__main__":
    main()
