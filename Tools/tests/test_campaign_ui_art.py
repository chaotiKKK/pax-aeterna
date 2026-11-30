import hashlib
import importlib.util
from pathlib import Path
import unittest

ROOT=Path(__file__).resolve().parents[2]
SPEC=importlib.util.spec_from_file_location("campaign_ui_art",ROOT/"Tools/art/generate_campaign_ui.py")
ART=importlib.util.module_from_spec(SPEC);SPEC.loader.exec_module(ART)

class UIArtTests(unittest.TestCase):
    def test_research_atlas_positions_are_stable_nonoverlapping_and_complete(self):
        entries=ART.research_entries();self.assertEqual(len(entries),270)
        self.assertEqual({e["index"] for e in entries},set(range(270)))
        for entry in entries:
            self.assertEqual(entry["index"],entry["tech_id"]-1000)
            col,row=entry["index"]%32,entry["index"]//32
            self.assertEqual(entry["pixel_rect"],[col*128,row*128,128,128])

    def test_each_research_icon_is_actual_unique_visible_art(self):
        entries=ART.research_entries();self.assertEqual(len(entries),270)
        hashes=[]
        for entry in entries:
            image=ART.render_research_icon(entry)
            self.assertEqual(image.size,(128,128));self.assertEqual(image.mode,"RGBA")
            self.assertIsNotNone(image.getbbox());hashes.append(hashlib.sha256(image.tobytes()).hexdigest())
        self.assertEqual(len(set(hashes)),270)
        self.assertEqual(hashes[0],hashlib.sha256(ART.render_research_icon(entries[0]).tobytes()).hexdigest())

    def test_control_icons_and_nine_slice_have_safe_transparent_margins(self):
        entries=ART.control_entries();self.assertEqual([e["key"] for e in entries],list(ART.CONTROL_KEYS))
        hashes=[]
        for entry in entries:
            image=ART.render_control_icon(entry["key"])
            self.assertIsNotNone(image.getbbox());self.assertEqual(image.getpixel((0,0))[3],0)
            hashes.append(hashlib.sha256(image.tobytes()).hexdigest())
        self.assertEqual(len(set(hashes)),16)
        panel=ART.render_panel_frame()
        self.assertEqual(panel.size,(256,256));self.assertEqual(panel.getpixel((128,128))[3],0)
        self.assertIsNotNone(panel.getbbox())

if __name__=="__main__":unittest.main()
