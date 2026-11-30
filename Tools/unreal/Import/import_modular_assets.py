"""Import NEW campaign hull/equipment assets without replacing the original ten.

Reuses the reviewed staging/identity/rollback backend. Root owns the UE process.
The original latest-success receipt and legacy canonical meshes stay untouched.
"""
from pathlib import Path
import datetime
import hashlib
import json
import os
import sys
import uuid

SCRIPT_DIR=Path(__file__).resolve().parent
sys.path.insert(0,str(SCRIPT_DIR))
from import_contract import preflight_sources, inspect_fbx, run_transaction, ImportValidationError, sha256
from import_assets import UnrealImportBackend

PROJECT=SCRIPT_DIR.parents[2]
SOURCE=Path(os.environ.get("PAX_ASSET_SOURCE_ROOT",str(PROJECT/"Tools/blender/out")))
HULL="/Game/Pax/Materials/M_PaxHull"
HULLS={2:"CRV_Lance_Hull_01",3:"CRL_Vigil_Hull_01",4:"LNS_Vigil_Hull_01",5:"FLG_Aegis_01"}
MODULES={1:"MOD_Kinetic_01",2:"MOD_Ion_01",3:"MOD_Missile_01",4:"MOD_Shield_01",5:"MOD_Armour_01",
         7:"MOD_CommandArray_01",8:"MOD_Sensor_01",9:"MOD_Engine_01"}
CORES={6:"MOD_Core_Fusion_01",10:"MOD_Core_Advanced_01",11:"MOD_Core_Command_01"}
GROUPS=[(list(HULLS.values()),"/Game/Pax/Ships/Hulls",[HULL,HULL],True),
        (list(MODULES.values())+list(CORES.values()),"/Game/Pax/Ships/Modules",[HULL,HULL],False)]
LEGACY={"Ships":["CRV_Lance_01","CRL_Vigil_01","ARK_01"],
        "Planets":["PLN_Rock_01","PLN_Ocean_01","PLN_Gas_01"],"Station":["STN_Ring_01"],
        "Asteroids":["AST_01","AST_02","AST_03"]}


def preflight_recipes(records):
    path=SOURCE/"modular-visual-recipes.json"
    recipe=json.loads(path.read_text(encoding="utf8"))
    if recipe.get("units")!="Unreal centimetres" or recipe.get("coordinate_space")!="HullLocal":
        raise ImportValidationError("Unsupported hardpoint coordinate contract")
    hulls={entry["hull_id"]:entry for entry in recipe["hulls"]}
    modules={entry["module_id"]:entry for entry in recipe["modules"]}
    cores={entry["core_id"]:entry for entry in recipe["cores"]}
    if set(hulls)!={1,2,3,4,5} or set(modules)!=set(MODULES) or set(cores)!=set(CORES):
        raise ImportValidationError("Visual catalog IDs do not match the campaign contract")
    for key,name in MODULES.items():
        if modules[key]["name"]!=name or modules[key]["asset_path"]!="/Game/Pax/Ships/Modules/"+name:
            raise ImportValidationError("Module path mismatch: "+name)
    for key,name in CORES.items():
        if cores[key]["name"]!=name or cores[key]["asset_path"]!="/Game/Pax/Ships/Modules/"+name:
            raise ImportValidationError("Core path mismatch: "+name)
    meshes={record["name"]:record for record in records if record["kind"]=="mesh"}
    if set(meshes)!=set(HULLS.values())|set(MODULES.values())|set(CORES.values()):
        raise ImportValidationError("Incomplete modular source set")
    for record in meshes.values():
        if not all(lod["vertex_color"] for lod in record["lods"]):
            raise ImportValidationError("Required Accent vertex layer missing: "+record["name"])
    ark=inspect_fbx(SOURCE/"ARK_01.fbx","ARK_01")
    measured=[]
    for hull_id,hull in sorted(hulls.items()):
        name="ARK_01" if hull_id==1 else HULLS[hull_id]
        expected_path=("/Game/Pax/Ships/" if hull_id==1 else "/Game/Pax/Ships/Hulls/")+name
        points=hull["hardpoints"]
        if hull["name"]!=name or hull["asset_path"]!=expected_path or len(points)!=(hull_id-1)*2:
            raise ImportValidationError("Hull/slot contract mismatch: "+name)
        if [point["design_slot_index"] for point in points]!=list(range(len(points))):
            raise ImportValidationError("Hardpoint order is not stable: "+name)
        base=ark if hull_id==1 else meshes[name]["lods"]
        budget=[]
        for lod in range(3):
            module_max=max(meshes[part]["lods"][lod]["triangles"] for key,part in MODULES.items() if hull_id==5 or key!=7)
            core_max=max(meshes[part]["lods"][lod]["triangles"] for part in CORES.values())
            budget.append(base[lod]["triangles"]+len(points)*module_max+core_max)
        if any(count>limit for count,limit in zip(budget,(70000,25000,5000))):
            raise ImportValidationError("Assembled ship exceeds geometry budget: {} {}".format(name,budget))
        measured.append(dict(hull_id=hull_id,maximum_assembled_triangles=budget))
    return recipe,measured


class ModularImportBackend(UnrealImportBackend):
    def validate(self,record,path):
        super().validate(record,path)
        if record["kind"]=="mesh":
            actual=self.summaries[record["name"]]["triangles"]
            expected=[lod["triangles"] for lod in record["lods"]]
            # Triangulated source meshes may lose degenerates; counts must never
            # grow and invalidate the conservative full-assembly preflight.
            if any(a>e for a,e in zip(actual,expected)):
                raise ImportValidationError("Imported topology exceeded validated source budget: "+record["name"])


def legacy_hashes():
    result={}
    for folder,names in LEGACY.items():
        for name in names:
            path=PROJECT/"Content/Pax"/folder/(name+".uasset")
            if not path.is_file():raise ImportValidationError("Legacy canonical asset missing: "+str(path))
            result[str(path)]=sha256(path)
    return result


def main():
    records=preflight_sources(SOURCE,GROUPS)
    recipe,budgets=preflight_recipes(records)  # Entire source/assembly contract before editor writes.
    originals=legacy_hashes()
    run_id="modular_"+datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%dT%H%M%S")+"_"+uuid.uuid4().hex[:8]
    backend=ModularImportBackend(run_id)
    paths=run_transaction(records,backend)
    if any(sha256(path)!=digest for path,digest in originals.items()):
        raise RuntimeError("Legacy canonical bytes changed during NEW modular import; inspect baseline backup")
    receipt=dict(success=True,run_id=run_id,source_root=str(SOURCE),assets=records,
        recipe_sha256=sha256(SOURCE/"modular-visual-recipes.json"),visual_recipes=recipe,
        source_assembly_budgets=budgets,mesh_validation=backend.summaries,canonical_paths=paths,
        legacy_canonical_sha256=originals,legacy_preserved=True,staging=backend.stage_root,backups=backend.backup_root)
    folder=PROJECT/"Saved/PaxImport";folder.mkdir(parents=True,exist_ok=True)
    text=json.dumps(receipt,indent=2)
    (folder/(run_id+".json")).write_text(text,encoding="utf8")
    pending=folder/"modular-latest-success.pending";pending.write_text(text,encoding="utf8")
    pending.replace(folder/"modular-latest-success.json")
    import unreal
    unreal.log("[PaxModularImport] SUCCESS: 15 new meshes; assembled budgets {}; old10 canonical hashes unchanged".format(budgets))


if __name__=="__main__":main()
