"""Small actual package-metadata probe in /Game/PaxImportTests only; root executes."""
from pathlib import Path
import datetime
import json
import os
import sys
import uuid
import unreal

HERE=Path(__file__).resolve().parent;sys.path.insert(0,str(HERE))
from import_campaign_assets import MATERIAL_SCHEMA,TAG_SCHEMA,TAG_SOURCE,tag_promoted_asset,staged_path,preflight

def main():
    library=unreal.EditorAssetLibrary;tools=unreal.AssetToolsHelpers.get_asset_tools()
    run=datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%dT%H%M%S")+"_"+uuid.uuid4().hex[:8]
    folder="/Game/PaxImportTests/Metadata_"+run;library.make_directory(folder);results=[]
    def save(asset):
        if not library.save_loaded_asset(asset,only_if_is_dirty=False):raise RuntimeError("Metadata probe save failed")
    source=tools.create_asset("MaterialSource",folder,unreal.Material,unreal.MaterialFactoryNew())
    if source is None:raise RuntimeError("Metadata probe material creation failed")
    tag_promoted_asset(library,source,{"kind":"material"},save)
    canonical=library.duplicate_asset(source.get_path_name(),folder+"/MaterialCanonical")
    if canonical is None:raise RuntimeError("Metadata probe duplication failed")
    before=str(library.get_metadata_tag(canonical,TAG_SCHEMA));tag_promoted_asset(library,canonical,{"kind":"material"},save)
    after=str(library.get_metadata_tag(canonical,TAG_SCHEMA))
    if after!=MATERIAL_SCHEMA:raise RuntimeError("Canonical material metadata was not established")
    results.append(dict(kind="material",before=before,after=after,path=canonical.get_path_name()))
    recovery=os.environ.get("PAX_CAMPAIGN_RECOVER_STAGE","").strip()
    if recovery:
        record=next(r for r in preflight() if r["kind"]=="texture")
        texture_source=library.duplicate_asset(staged_path("/Game/PaxImportStaging/"+recovery,record),folder+"/TextureSource")
        if texture_source is None:raise RuntimeError("Metadata probe texture source missing")
        tag_promoted_asset(library,texture_source,record,save)
        texture=library.duplicate_asset(texture_source.get_path_name(),folder+"/TextureCanonical")
        if texture is None:raise RuntimeError("Metadata probe texture duplication failed")
        before=str(library.get_metadata_tag(texture,TAG_SOURCE));tag_promoted_asset(library,texture,record,save)
        after=str(library.get_metadata_tag(texture,TAG_SOURCE))
        if after!=record["sha256"]:raise RuntimeError("Canonical texture metadata was not established")
        results.append(dict(kind="texture",before=before,after=after,path=texture.get_path_name()))
    receipt=dict(success=True,scope=folder,results=results,production_assets_touched=False)
    target=HERE.parents[2]/"Saved/PaxImport/campaign-metadata-probe.json";target.parent.mkdir(parents=True,exist_ok=True)
    target.write_text(json.dumps(receipt,indent=2),encoding="utf8")
    unreal.log("[PaxCampaignMetadata] PASS: staged -> canonical tags explicitly restored for {} kinds".format(len(results)))

if __name__=="__main__":main()
