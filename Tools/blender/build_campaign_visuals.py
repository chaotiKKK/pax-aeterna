"""Explicit original-asset batches. Root owns all Blender execution and UE import.

blender -b --python Tools/blender/build_campaign_visuals.py -- --styles Industrial --sample --preview
blender -b --python Tools/blender/build_campaign_visuals.py -- --buildings
Plain Python --check-plan is process-free and writes no output.
"""
import argparse
import collections
import hashlib
import json
from pathlib import Path
import sys
import time

sys.path.insert(0,str(Path(__file__).resolve().parent))
import campaign_visual_plan as plan

ROOT=Path(__file__).resolve().parent
OUT=ROOT/"campaign-out"
SOURCE=ROOT/"campaign-source"

def sha(path):return hashlib.sha256(Path(path).read_bytes()).hexdigest()

def parse_args(argv):
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--styles",nargs="?",const=",".join(plan.STYLES),help="Comma-separated style hull batches; includes modules unless --modules selects modules only")
    parser.add_argument("--buildings",action="store_true")
    parser.add_argument("--modules",action="store_true",help="Module-only batch; --styles optionally narrows styles")
    parser.add_argument("--only",help="Comma-separated exact original keys")
    parser.add_argument("--sample",action="store_true",help="Representative hulls/modules and one building of each scope")
    parser.add_argument("--preview",action="store_true",help="Explicit 1280x800 Blender beauty images for selected assets")
    parser.add_argument("--check-plan",action="store_true",help="Read-only actual mesh budget/coverage validation; no bpy required")
    parser.add_argument("--output-dir",type=Path,default=OUT)
    parser.add_argument("--source-dir",type=Path,default=SOURCE)
    collision=parser.add_mutually_exclusive_group()
    collision.add_argument("--overwrite",action="store_true",help="Replace only explicitly selected generated outputs")
    collision.add_argument("--resume",action="store_true",help="Skip only hash-verified unchanged generated outputs")
    return parser.parse_args(argv)

def selected_records(args):
    all_records=plan.asset_plan()
    if args.check_plan:return all_records
    styles=set(args.styles.split(",")) if args.styles else set(plan.STYLES)
    if not styles.issubset(plan.STYLES):raise ValueError("Unknown style; choose "+",".join(plan.STYLES))
    records=[r for r in all_records if (r["kind"]=="building" and args.buildings) or
        (r["kind"]=="module" and r["style"] in styles and (args.styles or args.modules)) or
        (r["kind"]=="hull" and r["style"] in styles and args.styles and not args.modules)]
    if args.only:
        keys=set(args.only.split(","));available={r["key"] for r in records}
        if not keys.issubset(available):raise ValueError("Requested keys outside selected batches: "+str(sorted(keys-available)))
        records=[r for r in records if r["key"] in keys]
    if args.sample:
        building_keys={next(r["key"] for r in all_records if r["kind"]=="building" and r["scope"]==scope) for scope in plan.SCOPE_NAMES.values()}
        keys={"sh_korvette","sh_festung","sh_kolonie","sh_org_schwarm","sh_org_weltkoerper","sh_org_samenkapsel", "sh_kri_splitter","sh_kri_urkristall","sh_kri_garten","mod_laser","mod_core","mod_shield"}|building_keys
        records=[r for r in records if r["key"] in keys]
    if not records:raise ValueError("Select --styles, --modules, or --buildings; no implicit generation")
    return records

def validate_plan(records):
    maxima={kind:[0,0,0] for kind in plan.BUDGETS}
    for record in records:
        counts=[plan.triangle_count(plan.geometry(record,lod)) for lod in range(3)]
        if not counts[0]>counts[1]>counts[2] or any(count>limit for count,limit in zip(counts,record["lod_triangle_limits"])):
            raise ValueError("LOD budget mismatch: "+str((record["key"],record["style"],counts)))
        maxima[record["kind"]]=[max(a,b) for a,b in zip(maxima[record["kind"]],counts)]
    return {"valid":True,"counts":dict(collections.Counter(r["kind"] for r in records)),"maximum_triangles_by_kind":maxima}

def make_material(common,style):
    import bpy
    if style=="Industrial":return common.material(plan.STYLE_MATERIALS[style])
    material=bpy.data.materials.new(plan.STYLE_MATERIALS[style]);material.use_nodes=True
    nodes=material.node_tree.nodes;links=material.node_tree.links
    bsdf=material.node_tree.nodes.get("Principled BSDF")
    bsdf.inputs["Roughness"].default_value=.62 if style=="Organic" else .18
    bsdf.inputs["Metallic"].default_value=0 if style=="Organic" else .08
    if style=="Organic":
        bsdf.inputs["Subsurface Weight"].default_value=.13
        noise=nodes.new("ShaderNodeTexNoise");noise.inputs["Scale"].default_value=4.0;noise.inputs["Detail"].default_value=3.0
        ramp=nodes.new("ShaderNodeValToRGB")
        ramp.color_ramp.elements[0].position=.12;ramp.color_ramp.elements[0].color=(.035,.12,.085,1)
        ramp.color_ramp.elements[1].position=.88;ramp.color_ramp.elements[1].color=(.17,.34,.20,1)
        links.new(noise.outputs["Fac"],ramp.inputs["Fac"]);links.new(ramp.outputs["Color"],bsdf.inputs["Base Color"])
        bump=nodes.new("ShaderNodeBump");bump.inputs["Strength"].default_value=.12;bump.inputs["Distance"].default_value=.025
        links.new(noise.outputs["Fac"],bump.inputs["Height"]);links.new(bump.outputs["Normal"],bsdf.inputs["Normal"])
        bsdf.inputs["Emission Color"].default_value=(.12,.85,.52,1)
    else:
        bsdf.inputs["Base Color"].default_value=(.12,.17,.34,1)
        bsdf.inputs["Coat Weight"].default_value=.6;bsdf.inputs["Coat Roughness"].default_value=.12
        bsdf.inputs["Emission Color"].default_value=(.25,.55,1,1)
    vertex=nodes.new("ShaderNodeVertexColor");vertex.layer_name="Accent"
    separate=nodes.new("ShaderNodeSeparateColor");links.new(vertex.outputs["Color"],separate.inputs["Color"])
    strength=nodes.new("ShaderNodeMath");strength.operation="MULTIPLY";strength.inputs[1].default_value=2.8
    links.new(separate.outputs["Red"],strength.inputs[0]);links.new(strength.outputs[0],bsdf.inputs["Emission Strength"])
    return material

def make_object(record,lod,material):
    import bpy
    data=plan.geometry(record,lod)
    mesh=bpy.data.meshes.new(record["key"]+"_Geometry_LOD"+str(lod))
    mesh.from_pydata(data["vertices"],[],data["faces"]);mesh.update()
    if mesh.validate(verbose=False,clean_customdata=False):raise RuntimeError("Authored geometry required repair: "+record["key"])
    obj=bpy.data.objects.new(record["key"]+"_LOD"+str(lod),mesh);bpy.context.collection.objects.link(obj)
    mesh.materials.append(material)
    colors=mesh.color_attributes.new(name="Accent",type="BYTE_COLOR",domain="CORNER")
    mesh.color_attributes.active_color=colors
    uv=mesh.uv_layers.new(name="UVMap")
    limits=[(min(v[i] for v in data["vertices"]),max(v[i] for v in data["vertices"])) for i in range(3)]
    for polygon in mesh.polygons:
        accent=data["face_accent"][polygon.index]
        armour=data["face_armour"][polygon.index]
        polygon.use_smooth=record["style"]=="Organic"
        normal_axis=max(range(3),key=lambda i:abs(polygon.normal[i]));axes=[i for i in range(3) if i!=normal_axis]
        for loop in polygon.loop_indices:
            point=mesh.vertices[mesh.loops[loop].vertex_index].co
            u=(point[axes[0]]-limits[axes[0]][0])/max(.0001,limits[axes[0]][1]-limits[axes[0]][0])
            v=(point[axes[1]]-limits[axes[1]][0])/max(.0001,limits[axes[1]][1]-limits[axes[1]][0])
            uv.data[loop].uv=(.01+u*.98,(.52 if armour else .02)+v*.46)
            colors.data[loop].color=(accent,accent,accent,1)
    bpy.ops.object.select_all(action="DESELECT");obj.select_set(True);bpy.context.view_layer.objects.active=obj
    modifier=obj.modifiers.new("AuthoredTriangles","TRIANGULATE");bpy.ops.object.modifier_apply(modifier=modifier.name)
    actual=len(obj.data.polygons)
    if actual!=plan.triangle_count(data) or actual>record["lod_triangle_limits"][lod]:raise RuntimeError("Export triangulation drift")
    return obj

def write_json(path,value):
    path.parent.mkdir(parents=True,exist_ok=True)
    path.write_text(json.dumps(value,indent=2,ensure_ascii=False,allow_nan=False)+"\n",encoding="utf8")

def main(argv=None):
    args=parse_args(sys.argv[sys.argv.index("--")+1:] if argv is None and "--" in sys.argv else (argv if argv is not None else sys.argv[1:]))
    records=selected_records(args);report=validate_plan(records)
    if args.check_plan:print(json.dumps(report,sort_keys=True));return 0
    import bpy
    import pax_asset_common as common
    for name in ("T_PaxHull_BaseColor.png","T_PaxHull_Normal.png","T_PaxHull_ORM.png"):
        if not (ROOT/"out/Textures"/name).is_file():raise RuntimeError("Required original shared PBR source missing: "+name)
    output=args.output_dir.resolve();source=args.source_dir.resolve()
    if output==ROOT/"out" or source==ROOT/"source":raise RuntimeError("Campaign batches must not target legacy asset directories")
    generators={str(path.relative_to(plan.ROOT)):sha(path) for path in (Path(__file__),ROOT/"campaign_visual_plan.py",ROOT/"pax_asset_common.py")}
    for index,record in enumerate(records):
        relative=Path(record["relative_file"]);fbx=output/relative;blend=source/relative.with_suffix(".blend")
        receipt=output/"Manifests"/(record["kind"]+"_"+record["style"]+"_"+record["key"]+".asset.json")
        geometry_hashes=[plan.geometry_hash(plan.geometry(record,lod)) for lod in range(3)]
        if args.resume and receipt.is_file():
            prior=json.loads(receipt.read_text(encoding="utf8"))
            if prior.get("recipe")==json.loads(json.dumps(record)) and prior.get("geometry_sha256")==geometry_hashes and prior.get("generator_sources")==generators and fbx.is_file() and blend.is_file() and sha(fbx)==prior.get("fbx_sha256") and sha(blend)==prior.get("source_sha256"):
                print("[CampaignAssets] verified skip "+record["relative_file"],flush=True);continue
        if not args.overwrite and (fbx.exists() or blend.exists() or receipt.exists()):raise RuntimeError("Output exists; use explicit --resume or --overwrite: "+str(fbx))
        started=time.monotonic();common.reset();common.OUT=fbx.parent;common.SOURCE=blend.parent
        common.PREVIEW=output/"Previews";common.TEXTURES=ROOT/"out/Textures"
        for directory in (common.OUT,common.SOURCE,common.OUT/"Manifests",common.PREVIEW):directory.mkdir(parents=True,exist_ok=True)
        material=make_material(common,record["style"])
        lods=[make_object(record,lod,material) for lod in range(3)]
        result=common.export_asset(record["key"],lods,ship=False)
        result.update(recipe=record,geometry_sha256=geometry_hashes,generator_sources=generators,
            generator="build_campaign_visuals.py",asset_kind=record["kind"],triangle_limits=list(record["lod_triangle_limits"]),
            canonical_path=record["asset_path"],elapsed_seconds=round(time.monotonic()-started,3))
        if args.preview:
            preview_name=record["style"]+"_"+record["key"]
            common.render_preview(preview_name,lods[0])
            result["preview"]=str(common.PREVIEW/(preview_name+"_hero.png"))
        write_json(receipt,result)
        print(f"[CampaignAssets] {index+1}/{len(records)} {record['relative_file']} triangles="+str([m["triangles"] for m in result["lods"]]),flush=True)
    receipts=[json.loads(p.read_text(encoding="utf8")) for p in sorted((output/"Manifests").glob("*.asset.json"))]
    write_json(output/"campaign-visual-manifest.json",{"schema":1,"provenance":"Original local deterministic geometry; no external/provider assets", "license":"LicenseRef-ProjectOriginal", "catalog_id_lock_sha256":sha(plan.ROOT/"Data/ResearchCatalog/id-lock.json"),
        "generator_sources":generators,"planned_counts":{"hull":57,"building":147,"module":45},"assets":receipts,"completed_counts":dict(collections.Counter(r["asset_kind"] for r in receipts)),
        "units":"Blender metres; Unreal centimetres after FBX import","forward":"+X","up":"+Z","bounds_and_lod_evidence":"Per-asset measured Blender manifests; root must independently re-open FBX and verify engine import"})
    return 0

if __name__=="__main__":raise SystemExit(main())
