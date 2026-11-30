import importlib.util
from pathlib import Path
import unittest
ROOT=Path(__file__).resolve().parents[2]
SPEC=importlib.util.spec_from_file_location("campaign_recipe_export",ROOT/"Tools/art/export_campaign_visual_recipes.py")
EXPORT=importlib.util.module_from_spec(SPEC);SPEC.loader.exec_module(EXPORT)

class RecipeExportTests(unittest.TestCase):
    def test_generated_recipe_covers_only_the_57_physical_racial_assets(self):
        text=EXPORT.render_inl();records=[r for r in EXPORT.plan.asset_plan() if r["kind"]=="hull"]
        self.assertEqual(len(records),57)
        for record in records:self.assertIn(record["asset_path"]+"."+record["asset_path"].rsplit("/",1)[1],text)
        self.assertNotIn("Styles/Organic/SM_sh_festung.SM_sh_festung",text)
        self.assertIn("PaxCampaignStyleRecipes",text);self.assertIn("inline bool GetHull(",text)
    def test_transform_and_allocation_contracts_are_explicit_and_reproducible(self):
        text=EXPORT.render_inl();self.assertTrue(text)
        self.assertEqual(text,EXPORT.render_inl())
        self.assertIn("FRotator(Pitch, Yaw, Roll)",text)
        self.assertIn("Out.HardpointsCm.Reserve(",text)
        self.assertNotIn("JsonObject",text);self.assertNotIn("LoadObject",text)
        self.assertIn("inline FString GetModulePath(",text)
if __name__=="__main__":unittest.main()
