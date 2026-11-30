"""Contracts for the generated 0.7.0 combat-balance layer.

The balance layer is a separate, deterministic overlay on top of the frozen
research catalogue.  These tests pin the generator output, the validation
rules and the promise that research inputs are only read, never rewritten.
"""
import copy
import hashlib
import importlib.util
import json
import pathlib
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]
BALANCE = ROOT / "Data" / "CombatBalance"
RESEARCH = ROOT / "Data" / "ResearchCatalog"
SPEC = importlib.util.spec_from_file_location("pax_combat_balance", ROOT / "Tools" / "combat" / "generate_combat_balance.py")
GEN = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(GEN)


class CombatBalanceTests(unittest.TestCase):
    def test_generated_files_are_current(self):
        payload, _, _, _ = GEN.build_payload()
        header = GEN.generate_header()
        source = GEN.generate_source(payload)
        manifest = json.dumps(GEN.build_manifest(payload, header, source), indent=2, ensure_ascii=False) + "\n"
        self.assertEqual(GEN.HEADER.read_text(encoding="utf-8"), header)
        self.assertEqual(GEN.SOURCE.read_text(encoding="utf-8"), source)
        self.assertEqual(GEN.MANIFEST.read_text(encoding="utf-8"), manifest)

    def test_counts_hash_and_manifest(self):
        payload, _, _, _ = GEN.build_payload()
        self.assertEqual(payload["version"], 1)
        self.assertEqual(len(payload["hulls"]), 57)
        self.assertEqual(len(payload["modules"]), 85)
        self.assertEqual(len(payload["families"]), 10)
        digest = hashlib.sha256(GEN.canonical(payload)).hexdigest()
        self.assertRegex(digest, r"^[0-9a-f]{64}$")
        manifest = json.loads(GEN.MANIFEST.read_text(encoding="utf-8"))
        self.assertEqual(manifest["balanceHash"], digest)
        self.assertEqual(manifest["counts"], {"hulls": 57, "modules": 85, "families": 10})
        for name in ("budget.json", "families.json", "hulls.json", "modules.json"):
            raw = (BALANCE / name).read_bytes()
            self.assertEqual(manifest["inputs"]["Data/CombatBalance/" + name], hashlib.sha256(raw).hexdigest())

    def test_research_inputs_stay_frozen(self):
        receipt = json.loads((RESEARCH / "manifest.json").read_text(encoding="utf-8"))
        manifest = json.loads(GEN.MANIFEST.read_text(encoding="utf-8"))
        for name in ("research.json", "ships.json", "stats.json"):
            expected = receipt["files"]["data/" + name]
            raw = (RESEARCH / "data" / name).read_bytes()
            self.assertEqual(len(raw), expected["bytes"], name)
            self.assertEqual(hashlib.sha256(raw).hexdigest(), expected["sha256"], name)
            self.assertEqual(manifest["inputs"]["Data/ResearchCatalog/data/" + name], expected["sha256"], name)

    def test_role_profiles_are_complete_and_ordered(self):
        _, _, roles, _, _, _, _ = GEN.load_balance()
        self.assertEqual(len(roles), 9)
        self.assertGreater(roles["Kapital"]["hullPermille"], roles["Linie"]["hullPermille"])
        self.assertGreater(roles["Linie"]["hullPermille"], roles["Eskorte"]["hullPermille"])
        self.assertGreater(roles["Aufklärung"]["evasionPercent"], roles["Kapital"]["evasionPercent"])
        self.assertGreater(roles["Kapital"]["armour"], roles["Eskorte"]["armour"])
        self.assertGreater(roles["Aufklärung"]["battleSpeed"], roles["Kapital"]["battleSpeed"])

    def test_weapon_families_keep_their_identity(self):
        payload, _, _, _ = GEN.build_payload()
        families = {row["key"]: row for row in payload["families"]}
        self.assertEqual(families["laser"]["damagePermille"], 1000)
        self.assertGreater(families["maser"]["hitBonusPercent"], families["laser"]["hitBonusPercent"])
        self.assertGreater(families["kinetik"]["damagePermille"], families["laser"]["damagePermille"])
        self.assertGreater(families["kinetik"]["armourPenetrationPercent"], 0)
        self.assertGreater(families["graviton"]["damagePermille"], families["kinetik"]["damagePermille"])
        self.assertLess(families["graviton"]["cooldownTicks"], 60)
        modules = {row["key"]: row for row in payload["modules"]}
        self.assertGreater(modules["waf_laser_8"]["damage"], modules["waf_laser_1"]["damage"])
        self.assertGreater(modules["waf_torpedo_8"]["salvos"], 1)
        self.assertGreater(modules["sch_deflektor_8"]["shieldStrength"], modules["sch_deflektor_1"]["shieldStrength"])
        self.assertGreater(modules["kon_panzerung_8"]["armourStrength"], modules["kon_panzerung_1"]["armourStrength"])

    def test_duplicate_fields_and_nonfinite_numbers_are_rejected(self):
        for text in ['{"version":1,"version":1}', '{"x":NaN}', '{"x":Infinity}', '{"x":1e999}']:
            with self.subTest(text=text), self.assertRaises(GEN.BalanceError):
                GEN.parse_json(text, "test.json")

    def test_invalid_sources_are_rejected(self):
        edits = [
            lambda b, f, h, m: b.update(version=2),
            lambda b, f, h, m: b["combat"].update(ttkRounds=2),
            lambda b, f, h, m: b["combat"].update(baseHitPercent=True),
            lambda b, f, h, m: f["families"].append(copy.deepcopy(f["families"][0])),
            lambda b, f, h, m: f["families"][0].update(damagePermille=0),
            lambda b, f, h, m: f["families"].pop(),
            lambda b, f, h, m: h["roles"].pop("Kapital"),
            lambda b, f, h, m: h["roles"]["Linie"].update(evasionPercent=91),
            lambda b, f, h, m: h["hulls"].update({"sh_unbekannt": {"hullPermille": 1000}}),
            lambda b, f, h, m: h["hulls"]["sh_sonde"].update(unknownField=1),
            lambda b, f, h, m: m["weaponFamilies"].pop("laser"),
            lambda b, f, h, m: m["shield"].update(strengthPermille=0),
        ]
        originals = [json.loads((BALANCE / name).read_text(encoding="utf-8"))
                     for name in ("budget.json", "families.json", "hulls.json", "modules.json")]
        for index, edit in enumerate(edits):
            with self.subTest(case=index):
                docs = copy.deepcopy(originals)
                edit(*docs)
                with self.assertRaises(GEN.BalanceError):
                    GEN.build_payload_from_documents(*docs)


if __name__ == "__main__":
    unittest.main()
