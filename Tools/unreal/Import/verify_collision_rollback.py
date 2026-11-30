"""Real Editor rollback proof on a disposable copy, never canonical meshes."""
from pathlib import Path
import datetime
import json
import sys
import uuid
import unreal

SCRIPT_DIR = Path(__file__).resolve().parent
if str(SCRIPT_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPT_DIR))
from import_assets import UnrealImportBackend, ROOT, GROUPS, PROJECT
from import_contract import preflight_sources, run_transaction


class SaveFailureBackend(UnrealImportBackend):
    def promote(self, record, stage):
        super().promote(record, stage)
        raise RuntimeError("Intentional failure after mesh/collision promotion")


def signature(backend, mesh):
    state = backend.collision_state(mesh)
    return dict(triangles=[mesh.get_num_triangles(lod) for lod in range(mesh.get_num_lods())],
                uv_channels=[backend.mesh_tools.get_num_uv_channels(mesh, lod) for lod in range(mesh.get_num_lods())],
                materials=[str(slot.get_editor_property("material_interface").get_path_name())
                           for slot in mesh.get_editor_property("static_materials")],
                collision=state["geometry"].export_text() if state else None,
                complexity=str(state["trace_flag"]) if state else None,
                simple_collision_count=backend.mesh_tools.get_simple_collision_count(mesh))


def main():
    records = preflight_sources(ROOT, GROUPS)
    run_id = "rollback_" + datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%dT%H%M%S") + "_" + uuid.uuid4().hex[:8]
    record = next(record for record in records if record["name"] == "CRV_Lance_01")
    original = record["destination"]
    record = dict(record, destination="/Game/PaxImportTests/" + run_id + "/WorkingShip")
    backend = SaveFailureBackend(run_id)
    working = backend.eal.duplicate_asset(original, record["destination"])
    if working is None:
        raise RuntimeError("Cannot create isolated collision regression mesh")
    if backend.mesh_tools.add_simple_collisions(working, unreal.ScriptingCollisionShapeType.SPHERE) < 0:
        raise RuntimeError("Cannot author non-box regression collision")
    backend.save(working)
    before = signature(backend, working)
    try:
        run_transaction([record], backend)
    except RuntimeError as error:
        if str(error) != "Intentional failure after mesh/collision promotion":
            raise
    else:
        raise RuntimeError("Fault injector did not fail")
    after = signature(backend, working)
    if before != after:
        raise RuntimeError("Rollback changed geometry, UVs, materials or custom collision: {}".format(
            json.dumps(dict(before=before, after=after), indent=2)))
    output = PROJECT / "Saved/PaxImport" / (run_id + ".json")
    output.parent.mkdir(parents=True, exist_ok=True)
    output.write_text(json.dumps(dict(success=True, isolated_asset=record["destination"],
                                     before=before, after=after), indent=2), encoding="utf8")
    unreal.log("[PaxImportRollback] PASS: non-box collision and full mesh signature restored; proof " + str(output))


if __name__ == "__main__":
    main()
