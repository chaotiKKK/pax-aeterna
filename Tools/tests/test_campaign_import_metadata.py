import importlib.util
from pathlib import Path
import unittest
ROOT=Path(__file__).resolve().parents[2]
SPEC=importlib.util.spec_from_file_location("campaign_import_metadata",ROOT/"Tools/unreal/Import/import_campaign_assets.py")
IMPORT=importlib.util.module_from_spec(SPEC);SPEC.loader.exec_module(IMPORT)
class MetadataTest(unittest.TestCase):
    def test_canonical_package_receives_its_own_tag_after_object_duplication(self):
        class Library:
            def __init__(self):self.tags={}
            def set_metadata_tag(self,asset,key,value):self.tags[(asset,key)]=value
        library=Library();saved=[]
        IMPORT.tag_promoted_asset(library,"canonical",{"kind":"material"},saved.append)
        self.assertEqual(library.tags.get(("canonical",IMPORT.TAG_SCHEMA)),IMPORT.MATERIAL_SCHEMA)
        self.assertEqual(saved,["canonical"])
        IMPORT.tag_promoted_asset(library,"texture",{"kind":"texture","sha256":"abc"},saved.append)
        self.assertEqual(library.tags.get(("texture",IMPORT.TAG_SOURCE)),"abc")
if __name__=="__main__":unittest.main()
