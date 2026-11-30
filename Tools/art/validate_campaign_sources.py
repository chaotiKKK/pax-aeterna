"""Independent byte/hash/LOD admission evidence. No Blender/UE/import or original writes."""
from pathlib import Path
import argparse
import collections
import hashlib
import json
import sys
ROOT=Path(__file__).resolve().parents[2]
sys.path.insert(0,str(ROOT/"Tools/blender"))
import campaign_visual_plan as plan
sys.path.insert(0,str(ROOT/"Tools/unreal/Import"))
from import_contract import inspect_fbx

def blend_header(raw):
    if raw.startswith(b"BLENDER"):return raw[:12]
    if raw.startswith(bytes.fromhex("28b52ffd")):
        from compression import zstd # System Python 3.14 preflight; never needed inside Unreal Python.
        return zstd.ZstdDecompressor().decompress(raw,max_length=12)
    if raw.startswith(b"\x1f\x8b"):
        import gzip,io
        with gzip.GzipFile(fileobj=io.BytesIO(raw)) as stream:return stream.read(12)
    return b""

def select_current(receipts,records):
    expected={record["asset_path"] for record in records};selected=[];seen=set()
    for receipt in receipts:
        path=receipt.get("canonical_path")
        if path not in expected:continue
        if path in seen:raise ValueError("Duplicate canonical source receipt: "+path)
        seen.add(path);selected.append(receipt)
    return selected

def sha(path):return hashlib.sha256(Path(path).read_bytes()).hexdigest()

def validate_sources(output,skip_ui=False):
    output=Path(output);records=plan.asset_plan();expected={record["asset_path"]:record for record in records}
    all_receipts=[json.loads(path.read_text(encoding="utf8")) for path in sorted((output/"Manifests").glob("*.asset.json"))]
    receipts=select_current(all_receipts,records)
    if len(receipts)!=len(expected):raise ValueError("Incomplete current family: "+str(sorted(set(expected)-{r["canonical_path"] for r in receipts})))
    generators={str(path.relative_to(ROOT)):sha(path) for path in (ROOT/"Tools/blender/build_campaign_visuals.py",ROOT/"Tools/blender/campaign_visual_plan.py",ROOT/"Tools/blender/pax_asset_common.py")}
    evidence=[]
    for receipt in receipts:
        record=expected[receipt["canonical_path"]]
        if receipt["recipe"]!=json.loads(json.dumps(record)):raise ValueError("Stale recipe: "+record["asset_path"])
        if receipt.get("generator_sources")!=generators:raise ValueError("Stale generator provenance: "+record["asset_path"])
        fbx=Path(receipt["fbx"]);blend=Path(receipt["source_blend"])
        if sha(fbx)!=receipt["fbx_sha256"] or sha(blend)!=receipt["source_sha256"]:raise ValueError("Source byte hash drift: "+record["asset_path"])
        if not blend_header(blend.read_bytes()).startswith(b"BLENDER"):raise ValueError("Invalid editable Blender source: "+str(blend))
        lods=inspect_fbx(fbx,record["key"])
        expected_hashes=[plan.geometry_hash(plan.geometry(record,lod)) for lod in range(3)]
        if expected_hashes!=receipt.get("geometry_sha256"):raise ValueError("Source geometry provenance differs: "+record["asset_path"])
        for lod,details in enumerate(lods):
            count=plan.triangle_count(plan.geometry(record,lod))
            if details["triangles"]!=count or count>record["lod_triangle_limits"][lod] or not details["uv"] or not details["vertex_color"]:
                raise ValueError("Actual FBX LOD/UV/Accent mismatch: "+str((record["asset_path"],lod,details)))
        evidence.append(dict(receipt,actual_fbx_lods=lods))
    ui={}
    if not skip_ui:
        from PIL import Image
        ui_receipt=json.loads((output/"UI/atlas-manifest.json").read_text(encoding="utf8"))
        required={"T_ResearchAtlas":(4096,4096),"T_ControlAtlas":(512,512),"T_PanelFrame":(256,256),"T_TitlePanorama":None}
        for key,size in required.items():
            info=ui_receipt["files"][key];path=Path(info["file"])
            if sha(path)!=info["sha256"]:raise ValueError("UI PNG byte drift: "+key)
            with Image.open(path) as image:
                image.load()
                expected_mode=info["mode"]
                if list(image.size)!=info["size"] or (size is not None and image.size!=size) or image.mode!=expected_mode or image.mode not in ("RGB","RGBA") or hashlib.sha256(image.tobytes()).hexdigest()!=info["pixels_sha256"]:raise ValueError("UI PNG payload mismatch: "+key)
                if key=="T_TitlePanorama" and not(1024<=image.width<=8192 and 512<=image.height<=8192):raise ValueError("Title image outside declared texture budget")
            ui[key]=info
        if ui_receipt["researchAtlas"]["columns"]!=32 or ui_receipt["researchAtlas"]["cellPixels"]!=128 or len(ui_receipt["researchAtlas"]["entries"])!=270:raise ValueError("Stale research atlas layout")
    return {"valid":True,"counts":dict(collections.Counter(r["asset_kind"] for r in evidence)),"expected_counts":{"hull":57,"building":147,"module":45},
        "excluded_stale_sample_receipts":len(all_receipts)-len(receipts),"assets":evidence,"ui":ui,
        "evidence":"Actual binary FBX reparse plus source/FBX/PNG hashes; no engine import, cook or visual approval claim"}

def main(argv=None):
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output-dir",type=Path,default=ROOT/"Tools/blender/campaign-out")
    parser.add_argument("--skip-ui",action="store_true");parser.add_argument("--report",type=Path)
    args=parser.parse_args(argv);report=validate_sources(args.output_dir,args.skip_ui)
    if args.report:
        args.report.parent.mkdir(parents=True,exist_ok=True);args.report.write_text(json.dumps(report,indent=2,ensure_ascii=False)+"\n",encoding="utf8")
    print(json.dumps({key:value for key,value in report.items() if key not in ("assets","ui")},sort_keys=True));return 0

if __name__=="__main__":raise SystemExit(main())
