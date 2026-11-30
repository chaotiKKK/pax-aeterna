"""249 NEW campaign meshes, four UI textures and two independent style masters.

Root owns the Unreal process. Run the system-Python source sealer first; this
editor script rechecks every file and actual binary FBX before editor writes.
Legacy meshes/materials/textures are read-only and their package hashes checked.
"""
from pathlib import Path
import datetime
import hashlib
import json
import os
import re
import struct
import sys
import uuid

SCRIPT_DIR=Path(__file__).resolve().parent
PROJECT=SCRIPT_DIR.parents[2]
sys.path.insert(0,str(SCRIPT_DIR))
from import_contract import inspect_fbx, run_transaction, ImportValidationError, sha256

RECEIPT=Path(os.environ.get("PAX_CAMPAIGN_SOURCE_RECEIPT",str(PROJECT/"Saved/QualityUpgrade/campaign-sources-final.json")))
STYLE_SPECS={
 "Organic":{"body":[.075,.24,.12],"roughness":.62,"metallic":0.0,"specular":.32},
 "Crystalline":{"body":[.12,.17,.34],"roughness":.18,"metallic":.08,"specular":.78}}
STYLE_NAMES={"Organic":"M_PaxOrganic","Crystalline":"M_PaxCrystal"}
MATERIAL_SCHEMA="1:"+hashlib.sha256(json.dumps(STYLE_SPECS,sort_keys=True).encode()).hexdigest()
TAG_SCHEMA="PaxCampaignMaterialSchema"
TAG_SOURCE="PaxCampaignSourceSHA256"

def tag_promoted_asset(library,asset,record,save):
    if record["kind"]=="material":library.set_metadata_tag(asset,TAG_SCHEMA,MATERIAL_SCHEMA)
    elif record["kind"]=="texture":library.set_metadata_tag(asset,TAG_SOURCE,record["sha256"])
    else:return
    save(asset)

def staged_path(root,record):
    if record["kind"]=="material":return root+"/Materials/"+record["name"]
    folder=root+"/"+hashlib.sha256(record["destination"].encode()).hexdigest()[:12]+"/"+record["name"]
    return folder+"/"+record["name"]+("_LOD0" if record["kind"]=="mesh" else "")

def preflight(path=RECEIPT):
    report=json.loads(Path(path).read_text(encoding="utf8"))
    expected={"hull":57,"module":45,"building":147}
    if not report.get("valid") or report.get("counts")!=expected or len(report.get("assets",[]))!=249:
        raise ImportValidationError("A complete, valid canonical 249-mesh source seal is required")
    records=[];destinations=set()
    for asset in report["assets"]:
        recipe=asset["recipe"];path=recipe["asset_path"]
        if path in destinations or not path.startswith(("/Game/Pax/Ships/Styles/","/Game/Pax/Ships/Modules/","/Game/Pax/Buildings/")):
            raise ImportValidationError("Unexpected/duplicate campaign destination: "+path)
        destinations.add(path)
        if sha256(asset["fbx"])!=asset["fbx_sha256"] or sha256(asset["source_blend"])!=asset["source_sha256"]:
            raise ImportValidationError("Source changed after sealed preflight: "+path)
        lods=inspect_fbx(asset["fbx"],recipe["key"])
        if lods!=asset["actual_fbx_lods"]:raise ImportValidationError("Actual FBX differs from source seal: "+path)
        records.append(dict(kind="mesh",name=recipe["key"],source=asset["fbx"],destination=path,
            sha256=asset["fbx_sha256"],materials=[recipe["material"]],collision=recipe["kind"]=="hull",
            lods=lods,triangle_limits=recipe["lod_triangle_limits"],style=recipe["style"],asset_kind=recipe["kind"]))
    required={"T_ResearchAtlas","T_ControlAtlas","T_PanelFrame","T_TitlePanorama"}
    if set(report.get("ui",{}))!=required:raise ImportValidationError("All four validated UI textures are required")
    for name,info in sorted(report["ui"].items()):
        path=Path(info["file"]);raw=path.read_bytes()
        if hashlib.sha256(raw).hexdigest()!=info["sha256"] or not raw.startswith(b"\x89PNG\r\n\x1a\n") or struct.unpack_from(">II",raw,16)!=tuple(info["size"]):
            raise ImportValidationError("UI PNG changed after source seal: "+name)
        records.append(dict(kind="texture",name=name,source=str(path),destination="/Game/Pax/UI/"+name,
            sha256=info["sha256"],size=info["size"],source_provenance=info.get("provenance")))
    materials=[dict(kind="material",name=STYLE_NAMES[style],destination="/Game/Pax/Materials/"+STYLE_NAMES[style],style=style,sha256=MATERIAL_SCHEMA) for style in STYLE_SPECS]
    return materials+records

def make_backend(run_id,records):
    import unreal
    from import_assets import UnrealImportBackend
    sys.path.insert(0,str(PROJECT/"Tools/unreal/Materials"))
    import build_materials as graph
    class CampaignBackend(UnrealImportBackend):
        def __init__(self):
            super().__init__(run_id);self.staged_materials={}
            recover=os.environ.get("PAX_CAMPAIGN_RECOVER_STAGE","").strip();self.recovery_root="";self.recovered_count=0
            if recover:
                if not re.fullmatch(r"campaign_[0-9]{8}T[0-9]{6}_[0-9a-f]{8}",recover):raise ImportValidationError("Recovery stage must be an explicit campaign run ID")
                failure=PROJECT/"Saved/PaxImport"/(recover+"-failed.json")
                if not failure.is_file():raise ImportValidationError("Recovery requires the failed-run receipt")
                info=json.loads(failure.read_text(encoding="utf8"))
                if info.get("run_id")!=recover or info.get("success")is not False:raise ImportValidationError("Invalid failed-run recovery receipt")
                self.recovery_root="/Game/PaxImportStaging/"+recover
            self.legacy={str(path):sha256(path) for path in (PROJECT/"Content/Pax").rglob("*.uasset")
                if "/Game/"+path.relative_to(PROJECT/"Content").with_suffix("").as_posix() not in {r["destination"] for r in records}}
            self.check_owned_targets(records)
        def check_owned_targets(self,items):
            # Existing fixed-name masters/UI may only be reused if identical to this owned import.
            # Mesh updates preserve their UObject identity through the existing snapshot/copy backend.
            for record in items:
                if record["kind"] not in ("material","texture") or not self.eal.does_asset_exist(record["destination"]):continue
                asset=self.eal.load_asset(record["destination"])
                tag=TAG_SCHEMA if record["kind"]=="material" else TAG_SOURCE
                expected=MATERIAL_SCHEMA if record["kind"]=="material" else record["sha256"]
                if str(self.eal.get_metadata_tag(asset,tag))!=expected:
                    raise ImportValidationError("Refusing to replace an unowned/different fixed-name material/UI asset: "+record["destination"])
        def build_style(self,record):
            folder=self.stage_root+"/Materials";self.eal.make_directory(folder)
            mat=self.tools.create_asset(record["name"],folder,unreal.Material,unreal.MaterialFactoryNew())
            if mat is None:raise ImportValidationError("Could not create staged style material")
            mat.set_editor_property("used_with_instanced_static_meshes",True)
            mat.set_editor_property("used_with_spline_meshes",True)
            spec=STYLE_SPECS[record["style"]]
            # The caller sets BaseColor white; the independent body constant preserves the racial palette.
            body=graph.mul(mat,graph.vector(mat,"BaseColor",(1,1,1)),graph.vector(mat,"BodyColor",tuple(spec["body"])))
            accent=graph.vector(mat,"AccentColor",(.12,.80,.95));strength=graph.scalar(mat,"AccentStrength",2.8)
            vertex=graph.expr(mat,"VertexColor");mask=(vertex,"R")
            painted=graph.lerp(mat,body,accent,graph.mul(mat,mask,graph.constant(mat,.45)))
            emission=graph.add(mat,graph.mul(mat,graph.mul(mat,accent,mask),strength),graph.mul(mat,body,graph.constant(mat,.025)))
            graph.prop(mat,painted,"MP_BASE_COLOR");graph.prop(mat,emission,"MP_EMISSIVE_COLOR")
            graph.prop(mat,graph.scalar(mat,"Roughness",spec["roughness"]),"MP_ROUGHNESS")
            graph.prop(mat,graph.scalar(mat,"Metallic",spec["metallic"]),"MP_METALLIC")
            graph.prop(mat,graph.scalar(mat,"Specular",spec["specular"]),"MP_SPECULAR")
            self.eal.set_metadata_tag(mat,TAG_SCHEMA,MATERIAL_SCHEMA);graph.finish(mat)
            self.staged_materials[record["destination"]]=mat.get_path_name();return mat.get_path_name()
        def apply_ui(self,asset):
            asset.set_editor_property("srgb",True)
            asset.set_editor_property("compression_settings",unreal.TextureCompressionSettings.TC_EDITOR_ICON)
            asset.set_editor_property("lod_group",unreal.TextureGroup.TEXTUREGROUP_UI)
            asset.set_editor_property("mip_gen_settings",unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS)
            asset.set_editor_property("never_stream",True)
            asset.set_editor_property("address_x",unreal.TextureAddress.TA_CLAMP);asset.set_editor_property("address_y",unreal.TextureAddress.TA_CLAMP)
        def stage(self,record):
            if self.recovery_root:
                path=staged_path(self.recovery_root,record);asset=self.eal.load_asset(path)
                if asset is None:raise ImportValidationError("Recovery stage asset missing: "+path)
                if record["kind"]=="material":self.staged_materials[record["destination"]]=path
                else:
                    # Hidden SourceFile registry data retains the MD5 computed by the actual importer.
                    # Tie the already imported object to the SHA-sealed current source bytes.
                    tags=self.eal.get_tag_values(path)
                    raw=next((str(value) for key,value in tags.items() if str(key)=="SourceFile"),"")
                    if not raw:raise ImportValidationError("Recovery refuses an asset without imported SourceFile provenance: "+path)
                    imported=json.loads(raw);digest=hashlib.md5(Path(record["source"]).read_bytes()).hexdigest()
                    if not any(str(info.get("FileMD5","")).lower()==digest for info in imported):raise ImportValidationError("Recovery imported source MD5 differs: "+path)
                self.validate(record,path);self.recovered_count+=1
                unreal.log("[PaxCampaignImport] Revalidated stage {}/255: {}".format(self.recovered_count,path))
                return path
            if record["kind"]=="material":return self.build_style(record)
            original=self.stage_root
            self.stage_root=original+"/"+hashlib.sha256(record["destination"].encode()).hexdigest()[:12]
            staged=dict(record)
            if record["kind"]=="mesh":staged["materials"]=[self.staged_materials.get(path,path) for path in record["materials"]]
            try:path=super().stage(staged)
            finally:self.stage_root=original
            if record["kind"]=="texture":
                asset=self.eal.load_asset(path);self.apply_ui(asset);self.eal.set_metadata_tag(asset,TAG_SOURCE,record["sha256"]);self.save(asset)
            return path
        def validate(self,record,path):
            asset=self.eal.load_asset(path)
            if record["kind"]=="material":
                if not isinstance(asset,unreal.Material) or str(self.eal.get_metadata_tag(asset,TAG_SCHEMA))!=MATERIAL_SCHEMA:
                    raise ImportValidationError("Invalid staged style material: "+path)
                names={str(node.get_editor_property("parameter_name")) for node in graph.MEL.get_material_expressions(asset) if node.get_class().get_name() in ("MaterialExpressionVectorParameter","MaterialExpressionScalarParameter")}
                if not {"BaseColor","BodyColor","AccentColor","AccentStrength","Roughness","Metallic"}<=names:raise ImportValidationError("Style parameter contract missing")
                if any(node.get_class().get_name().startswith("MaterialExpressionTextureSample") for node in graph.MEL.get_material_expressions(asset)):raise ImportValidationError("Racial style must not reuse the metal atlas")
                return
            if record["kind"]=="texture":
                if not isinstance(asset,unreal.Texture2D):raise ImportValidationError("Expected UI Texture2D: "+path)
                if (asset.blueprint_get_size_x(),asset.blueprint_get_size_y())!=tuple(record["size"]):self.finish_asset_compilation()
                if (asset.blueprint_get_size_x(),asset.blueprint_get_size_y())!=tuple(record["size"]):raise ImportValidationError("UI texture size mismatch")
                if not asset.get_editor_property("srgb") or asset.get_editor_property("lod_group")!=unreal.TextureGroup.TEXTUREGROUP_UI or asset.get_editor_property("mip_gen_settings")!=unreal.TextureMipGenSettings.TMGS_NO_MIPMAPS:raise ImportValidationError("UI texture semantics mismatch")
                return
            super().validate(record,path)
            actual=[asset.get_num_triangles(lod) for lod in range(3)]
            if any(a>record["lods"][i]["triangles"] or a>record["triangle_limits"][i] for i,a in enumerate(actual)):raise ImportValidationError("Imported mesh exceeds source budget")
            self.summaries[record["destination"]]=dict(triangles=actual,lods=3,materials=len(asset.get_editor_property("static_materials")))
        def snapshot(self,record):
            if record["kind"] in ("material","texture"):
                return record["destination"] if self.eal.does_asset_exist(record["destination"]) else None
            original=self.backup_root;self.backup_root=original+"/"+hashlib.sha256(record["destination"].encode()).hexdigest()[:12]
            try:return super().snapshot(record)
            finally:self.backup_root=original
        def promote(self,record,stage):
            super().promote(record,stage)
            if record["kind"]=="mesh":
                asset=self.eal.load_asset(record["destination"]);self.apply_materials(asset,record["materials"]);self.save(asset)
            else:
                # Package metadata is not duplicated with the UObject into a new package.
                tag_promoted_asset(self.eal,self.eal.load_asset(record["destination"]),record,self.save)
        def restore(self,record,snapshot):
            if record["kind"] in ("material","texture"):
                if snapshot is None and self.eal.does_asset_exist(record["destination"]) and not self.eal.delete_asset(record["destination"]):raise RuntimeError("Could not roll back new asset")
                return # Identical preexisting owned objects were never modified.
            super().restore(record,snapshot)
        def validate_canonical(self,record):
            super().validate_canonical(record)
            if any(sha256(path)!=digest for path,digest in self.legacy.items()):raise RuntimeError("Legacy package byte drift; owned promotion rolls back")
    return CampaignBackend()

def main():
    records=preflight() # All file hashes/actual FBX checked before any editor object is created.
    run_id="campaign_"+datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%dT%H%M%S")+"_"+uuid.uuid4().hex[:8]
    folder=PROJECT/"Saved/PaxImport";folder.mkdir(parents=True,exist_ok=True)
    try:
        backend=make_backend(run_id,records)
        paths=run_transaction(records,backend)
        receipt=dict(success=True,run_id=run_id,source_receipt=str(RECEIPT),source_receipt_sha256=sha256(RECEIPT),
            counts={"mesh":249,"texture":4,"material":2},assets=records,canonical_paths=paths,mesh_validation=backend.summaries,
            legacy_canonical_sha256=backend.legacy,legacy_preserved=True,staging=backend.recovery_root or backend.stage_root,
            reused_stage_assets=backend.recovered_count,backups=backend.backup_root)
        text=json.dumps(receipt,indent=2);(folder/(run_id+".json")).write_text(text,encoding="utf8")
        pending=folder/"campaign-latest-success.pending";pending.write_text(text,encoding="utf8");pending.replace(folder/"campaign-latest-success.json")
        import unreal
        unreal.log("[PaxCampaignImport] SUCCESS: 249 meshes,4 UI textures,2 independent style masters; legacy hashes unchanged")
    except Exception as error:
        (folder/(run_id+"-failed.json")).write_text(json.dumps(dict(success=False,run_id=run_id,error=str(error)),indent=2),encoding="utf8")
        raise

if __name__=="__main__":main()
