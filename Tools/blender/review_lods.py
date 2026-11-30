"""Reopen saved DCC sources, verify measurements, and render far-LOD silhouettes."""
from pathlib import Path
import json
import sys
sys.path.insert(0,str(Path(__file__).resolve().parent))
import bpy
from pax_asset_common import OUT,SOURCE,render_preview,stats,sha


def main():
    reviews=[]
    for receipt in sorted((OUT/"Manifests").glob("*.json")):
        name=receipt.stem
        source=SOURCE/(name+".blend")
        bpy.ops.wm.open_mainfile(filepath=str(source))
        manifest=json.loads((OUT/"Manifests"/(name+".json")).read_text(encoding="utf8"))
        lods=[bpy.data.objects[name+"_LOD"+str(i)] for i in range(3)]
        actual=[stats(obj) for obj in lods]
        assert [entry["triangles"] for entry in actual]==[entry["triangles"] for entry in manifest["lods"]]
        assert sha(source)==manifest["source_sha256"]
        assert all(item["uv_layers"] and not item["negative_scale"] and item["pending_modifiers"]==0 for item in actual)
        if name in ("CRV_Lance_01","CRL_Vigil_01") and "--skip-preview" not in sys.argv:
            for obj in lods:
                obj.hide_render=obj!=lods[2]
                obj.hide_set(obj!=lods[2])
            render_preview(name+"_LOD2",lods[2])
        reviews.append({"name":name,"source_sha256_verified":True,"measurements_verified":True,
                        "lods":actual,"preview":str(OUT/"Previews"/(name+"_LOD2_hero.png")) if name.startswith(("CRV","CRL")) else None})
    (OUT/"source-reopen-validation.json").write_text(json.dumps(reviews,indent=2),encoding="utf8")


if __name__=="__main__":main()
