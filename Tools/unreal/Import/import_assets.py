"""Task 4 (M7): Blender-FBX nach /Game/Pax importieren (headless).

Aufruf:
  UnrealEditor-Cmd.exe -Project="F:\\PaxAeterna\\PaxAeterna.uproject" \
      -ExecutePythonScript="F:/PaxAeterna/Tools/unreal/Import/import_assets.py" \
      -unattended -nosplash -nop4

Quelle: Tools/blender/out/*.fbx (erzeugt von Tools/blender/build_*.py).
Ziel:   /Game/Pax/Ships, /Game/Pax/Planets, /Game/Pax/Station, /Game/Pax/Asteroids

Die FBX enthalten <Name>_LOD0..2 als getrennte Objekte. Beim Import entstehen
zunaechst drei Assets (<Name>_LOD0..2); danach werden sie mit
EditorStaticMeshLibrary.set_lod_from_static_mesh zu EINER Static Mesh mit
LOD-Kette zusammengefuehrt, auf den Basisnamen umbenannt und die Zwischen-Assets
geloescht.

Wichtig: Der Import darf vorhandene Assets NICHT ersetzen, sonst wird die bereits
gebaute LOD-Kette von LOD0 ueberschrieben und geht verloren. Deshalb raeumt der
Lauf die Zielordner vor dem Import auf ( idempotent, Stichwort "fresh").
Material-Slots: 0/1 = M_PaxHull (der Akzent kommt aus der Vertex-Farbe "Accent",
nicht aus einem zweiten Material).
"""

import os
import sys

import unreal

ROOT = "F:/PaxAeterna/Tools/blender/out"
HULL = "/Game/Pax/Materials/M_PaxHull"
PLANET = "/Game/Pax/Materials/M_PaxPlanet"

SHIPS = ["CRV_Lance_01", "CRL_Vigil_01", "ARK_01"]
PLANETS = ["PLN_Rock_01", "PLN_Ocean_01", "PLN_Gas_01"]
STATIONS = ["STN_Ring_01"]
ASTEROIDS = ["AST_01", "AST_02", "AST_03"]

# Gruppen: (Dateiname, Zielordner, Material-Slots, Kollision)
GROUPS = [
    (SHIPS, "/Game/Pax/Ships", [HULL, HULL], True),
    (PLANETS, "/Game/Pax/Planets", [PLANET], False),
    (STATIONS, "/Game/Pax/Station", [HULL, HULL], True),
    (ASTEROIDS, "/Game/Pax/Asteroids", [PLANET], True),
]

EAL = unreal.EditorAssetLibrary
SML = unreal.EditorStaticMeshLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()


def log(msg):
    unreal.log("[PaxImport] " + str(msg))


def ensure_dir(path):
    if not EAL.does_directory_exist(path):
        EAL.make_directory(path)


def _fbx_options():
    options = unreal.FbxImportUI()
    options.set_editor_property("import_mesh", True)
    options.set_editor_property("import_materials", False)
    options.set_editor_property("import_textures", False)
    options.set_editor_property("import_as_skeletal", False)
    options.set_editor_property("automated_import_should_detect_type", False)
    options.set_editor_property("mesh_type_to_import", unreal.FBXImportType.FBXIT_STATIC_MESH)

    mesh = unreal.FbxStaticMeshImportData()
    mesh.set_editor_property("combine_meshes", False)
    mesh.set_editor_property("generate_lightmap_u_vs", True)
    mesh.set_editor_property("auto_generate_collision", False)
    mesh.set_editor_property("remove_degenerates", True)
    options.set_editor_property("static_mesh_import_data", mesh)
    return options


def clean(name, destination):
    """Entfernt Basis- und LOD-Zwischenassets einer Gruppe."""
    for suffix in ["", "_LOD0", "_LOD1", "_LOD2"]:
        asset = "{}/{}".format(destination, name + suffix)
        if EAL.does_asset_exist(asset):
            EAL.delete_asset(asset)


def import_fbx(name, destination):
    """Importiert ein FBX und liefert {LOD-Index: Asset-Pfad}."""
    source = os.path.join(ROOT, name + ".fbx")
    if not os.path.isfile(source):
        log("MISSING {}".format(source))
        return {}

    ensure_dir(destination)
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", source)
    task.set_editor_property("destination_path", destination)
    task.set_editor_property("destination_name", "")
    task.set_editor_property("replace_existing", False)
    task.set_editor_property("automated", True)
    task.set_editor_property("save", True)
    task.set_editor_property("options", _fbx_options())
    AT.import_asset_tasks([task])

    imported = [str(p) for p in task.get_editor_property("imported_object_paths")]
    log("{} -> {}".format(name, imported))

    lods = {}
    for path in imported:
        for index in range(3):
            if path.endswith("_LOD{}".format(index)):
                lods[index] = path
                break
    return lods


def group_lods(name, destination, lods):
    """Baut aus den getrennten LOD-Assets eine Mesh mit LOD-Kette."""
    if 0 not in lods:
        log("{}: kein LOD0 importiert".format(name))
        return None

    base = EAL.load_asset(lods[0])
    if base is None:
        return None

    for index in sorted(k for k in lods if k > 0):
        source = EAL.load_asset(lods[index])
        if source is None:
            continue
        try:
            SML.set_lod_from_static_mesh(
                destination_static_mesh=base,
                destination_lod_index=index,
                source_static_mesh=source,
                source_lod_index=0,
                reuse_existing_material_slots=True,
            )
        except Exception as exc:
            log("{}: LOD{} konnte nicht gesetzt werden: {}".format(name, index, exc))

    EAL.save_loaded_asset(base)
    log("{}: LODs = {}".format(name, base.get_num_lods()))

    # Auf Basisnamen umbenennen und Zwischen-Assets entfernen.
    final_path = "{}/{}".format(destination, name)
    current_path = lods[0].split(".")[0]
    if current_path != final_path:
        if not EAL.rename_asset(current_path, final_path):
            log("{}: Umbenennen fehlgeschlagen ({} -> {})".format(name, current_path, final_path))
            return None
        base = EAL.load_asset(final_path)

    for index in sorted(k for k in lods if k > 0):
        EAL.delete_asset(lods[index])

    return final_path


def apply_materials(asset_path, slots):
    if not asset_path:
        return
    mesh = EAL.load_asset(asset_path)
    if mesh is None:
        log("no mesh at {}".format(asset_path))
        return
    for index, material_path in enumerate(slots):
        material = EAL.load_asset(material_path)
        if material is None:
            log("missing material {} (build_materials.py zuerst laufen lassen)".format(material_path))
            continue
        try:
            mesh.set_material(index, material)
        except Exception as exc:
            log("slot {} auf {} fehlgeschlagen: {}".format(index, asset_path, exc))
    EAL.save_loaded_asset(mesh)
    log("materials {} -> {}".format(asset_path, slots))


def add_collision(asset_path):
    if not asset_path:
        return
    mesh = EAL.load_asset(asset_path)
    if mesh is None:
        return
    try:
        SML.add_simple_collisions(mesh, unreal.ScriptingCollisionShapeType.BOX)
        EAL.save_loaded_asset(mesh)
    except Exception as exc:
        log("collision {}: {}".format(asset_path, exc))


def import_group(name, destination, slots, collision):
    lods = import_fbx(name, destination)
    path = group_lods(name, destination, lods)
    apply_materials(path, slots)
    if collision:
        add_collision(path)
    return path


def main():
    for names, destination, slots, collision in GROUPS:
        for name in names:
            # Aufraeumen, damit der Import nicht in ein bestehendes (gegruppiertes)
            # Asset hineinlaeuft und dessen LOD-Kette zerstoert.
            clean(name, destination)
        for name in names:
            import_group(name, destination, slots, collision)

    log("done")


main()