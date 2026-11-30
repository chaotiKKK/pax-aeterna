import importlib.util
from pathlib import Path
import unittest
ROOT=Path(__file__).resolve().parents[2]
SPEC=importlib.util.spec_from_file_location("campaign_source_validation",ROOT/"Tools/art/validate_campaign_sources.py")
VALIDATE=importlib.util.module_from_spec(SPEC);SPEC.loader.exec_module(VALIDATE)
class SourceSelectionTests(unittest.TestCase):
    def test_stale_nonracial_sample_receipts_do_not_enter_the_current_family(self):
        records=[{"asset_path":"/Game/Pax/Ships/Styles/Industrial/SM_sh_festung"},{"asset_path":"/Game/Pax/Ships/Styles/Organic/SM_sh_org_weltkoerper"}]
        receipts=[{"canonical_path":records[0]["asset_path"]},{"canonical_path":records[1]["asset_path"]},{"canonical_path":"/Game/Pax/Ships/Styles/Organic/SM_sh_festung"}]
        self.assertEqual(VALIDATE.select_current(receipts,records),receipts[:2])
    def test_duplicate_receipts_for_the_same_canonical_asset_are_rejected(self):
        with self.assertRaises(ValueError):VALIDATE.select_current([{"canonical_path":"a"},{"canonical_path":"a"}],[{"asset_path":"a"}])
if __name__=="__main__":unittest.main()
