"""Source/schema/generator contracts; no editor, source-document writes or runtime JSON."""
import copy
import collections
import hashlib
import importlib.util
import json
import pathlib
import random
import re
import unittest

ROOT = pathlib.Path(__file__).resolve().parents[2]
DATA = ROOT / "Data" / "ResearchCatalog"
SPEC = importlib.util.spec_from_file_location("pax_catalog_generator", ROOT / "Tools" / "catalog" / "generate_research_catalog.py")
GEN = importlib.util.module_from_spec(SPEC)
SPEC.loader.exec_module(GEN)

class CatalogTests(unittest.TestCase):
    def setUp(self):
        self.sources = GEN.read_sources(DATA)

    def test_exact_original_receipt_and_counts(self):
        receipt = json.loads((DATA / "manifest.json").read_text(encoding="utf8"))
        self.assertEqual(len(receipt["files"]), 20)
        for name, expected in receipt["files"].items():
            raw = (DATA / name).read_bytes()
            self.assertEqual(len(raw), expected["bytes"], name)
            self.assertEqual(hashlib.sha256(raw).hexdigest(), expected["sha256"], name)
        self.assertEqual([len(self.sources[k]) for k in ("research", "buildings", "ships", "stats")], [270, 147, 57, 198])

    def test_duplicate_json_fields_and_nonfinite_numbers_are_rejected(self):
        for text in ['{"id":1,"id":2}', '{"x":NaN}', '{"x":Infinity}', '{"x":1e999}']:
            with self.subTest(text=text), self.assertRaises(GEN.CatalogError): GEN.parse_json(text)

    def test_valid_sources_validate(self):
        GEN.validate_sources(self.sources)

    def test_invalid_schema_references_flags_and_cycles_are_rejected(self):
        edits = [
            lambda s: s["research"].append(copy.deepcopy(s["research"][0])),
            lambda s: s["research"][0].update(cat="unknown"),
            lambda s: s["research"][0].update(line="unknown"),
            lambda s: s["research"][0].update(tier=True),
            lambda s: s["research"][0].update(tier=11),
            lambda s: s["research"][0].update(req=["unknown"]),
            lambda s: s["research"][0].update(req=[s["research"][0]["id"]]),
            lambda s: s["research"][0]["stats"].update(unknown=1),
            lambda s: s["research"][0]["stats"].update(ablation=2),
            lambda s: s["research"][0]["stats"].update(energie=True),
            lambda s: s["research"][0]["stats"].update(energie=float("inf")),
            lambda s: s["research"][0]["stats"].update(laserSchaden=40),
            lambda s: s["buildings"][0].update(req="unknown"),
            lambda s: s["buildings"][0].update(cat="unknown"),
            lambda s: s["ships"][0].update(req="unknown"),
            lambda s: s["ships"][0].update(slots=-1),
            lambda s: s["stats"]["ablation"].update(ueberLinien="summe"),
            lambda s: s["balance"].update(kostenWachstum=-1),
            lambda s: s["budget"]["familien"]["laser"].update(schadensSchluessel="unknown"),
        ]
        for i, edit in enumerate(edits):
            with self.subTest(case=i), self.assertRaises(GEN.CatalogError):
                data = copy.deepcopy(self.sources); edit(data); GEN.validate_sources(data)

    def test_implicit_sparse_line_predecessors_and_exact_dag(self):
        edges = GEN.effective_prerequisites(self.sources)
        self.assertEqual(sum(map(len, edges.values())), 284)
        self.assertIn("antrieb_manoever_3", edges["antrieb_manoever_5"])
        self.assertIn("antrieb_manoever_5", edges["antrieb_manoever_7"])
        self.assertEqual(sum(not parents for parents in edges.values()), 35)

    def test_costs_are_exact_source_curve_not_tick_costs(self):
        b = self.sources["balance"]
        self.assertEqual([GEN.research_cost(t, "waffen", b) for t in range(1, 11)], [40,85,175,370,780,1635,3430,7205,15130,31770])
        self.assertEqual(GEN.research_cost(1, "energie", b), 35)
        self.assertEqual(sum(GEN.research_cost(t["tier"], t["cat"], b) for t in self.sources["research"]), 478900)

    def test_id_registry_is_append_only_and_reserves_legacy_ids(self):
        first = GEN.make_id_lock(self.sources)
        for kind, values in first["ids"].items():
            lo, hi = GEN.RANGES[kind]
            self.assertEqual(len(values), len(set(values.values())))
            self.assertTrue(all(lo <= value <= hi for value in values.values()))
        extended = copy.deepcopy(self.sources)
        new = copy.deepcopy(extended["research"][0]); new["id"] = "aaa_future_technology"; extended["research"].append(new)
        second = GEN.make_id_lock(extended, first)
        for key, value in first["ids"]["technologies"].items(): self.assertEqual(second["ids"]["technologies"][key], value)
        self.assertGreater(second["ids"]["technologies"][new["id"]], max(first["ids"]["technologies"].values()))
        removed = copy.deepcopy(self.sources); removed["research"].pop()
        retired = GEN.make_id_lock(removed, first)
        self.assertEqual(retired["ids"]["technologies"], first["ids"]["technologies"])

    def test_normalized_catalog_preserves_all_original_fields(self):
        model = GEN.normalize(self.sources, GEN.make_id_lock(self.sources))
        self.assertEqual([len(model[k]) for k in ("technologies", "buildings", "hulls", "stats", "categories", "lines", "families")], [270,147,57,198,10,43,9])
        bykey = {x["Key"]: x for x in model["technologies"]}
        self.assertEqual(bykey["energie_reaktor_1"]["Name"], "Fissionsspaltreaktor")
        self.assertEqual(bykey["energie_reaktor_1"]["Description"], self.sources["research"][0]["desc"])
        self.assertEqual(bykey["energie_reaktor_1"]["CostFP"], 35)

    def test_hash_and_generated_output_ignore_json_record_order(self):
        lock = GEN.make_id_lock(self.sources)
        a = GEN.normalize(self.sources, lock)
        changed = copy.deepcopy(self.sources)
        rng = random.Random(97)
        for name in ("research", "buildings", "ships", "races", "modules"): rng.shuffle(changed[name])
        b = GEN.normalize(changed, lock)
        self.assertEqual(GEN.catalog_hash(a), GEN.catalog_hash(b))
        self.assertEqual(GEN.render_cpp(a), GEN.render_cpp(b))

    def test_data_change_changes_versioned_hash(self):
        lock = GEN.make_id_lock(self.sources)
        a = GEN.normalize(self.sources, lock)
        changed = copy.deepcopy(self.sources); changed["research"][0]["desc"] += " Zusatz."
        self.assertNotEqual(GEN.catalog_hash(a), GEN.catalog_hash(GEN.normalize(changed, lock)))
        self.assertRegex(GEN.catalog_hash(a), r"^[0-9a-f]{64}$")

    def test_cpp_literal_preserves_utf8_and_cannot_inject_source(self):
        original = 'Überlicht "Kern" \\ Pfad\nA9'
        literal = GEN.cpp_string(original)
        self.assertTrue(literal.isascii())
        encoded = literal[1:-1]
        values = re.sub(r"\\([0-7]{3})", lambda m: chr(int(m[1], 8)), encoded)
        values = values.replace('\\n', '\n').replace('\\r', '\r').replace('\\t', '\t').replace('\\"', '"').replace('\\\\', '\\')
        self.assertEqual(values.encode("latin1"), original.encode("utf8"))

    def test_registry_rejects_aliases_wrong_ranges_and_unsupported_schema(self):
        first = GEN.make_id_lock(self.sources)
        edits = [lambda x: x.update(schemaVersion=3),
                 lambda x: x["ids"]["technologies"].update(energie_reaktor_1=1),
                 lambda x: x["ids"]["technologies"].update(energie_reaktor_1=True),
                 lambda x: x["ids"]["technologies"].update(energie_reaktor_1=x["ids"]["technologies"]["energie_reaktor_2"])]
        for edit in edits:
            with self.subTest(edit=edit), self.assertRaises(GEN.CatalogError):
                changed = copy.deepcopy(first); edit(changed); GEN.make_id_lock(self.sources, changed)

    def test_original_negative_percent_flags_and_scope_are_preserved(self):
        model = GEN.normalize(self.sources, GEN.make_id_lock(self.sources))
        self.assertEqual(collections.Counter(x["Kind"] for x in model["stats"]), {"Absolute":72,"Percent":68,"Flag":58})
        stat_ids = {x["Key"]:x["Id"] for x in model["stats"]}
        techs = {x["Key"]:x for x in model["technologies"]}
        underlight = {x["StatId"]:x["Value"] for x in techs["antrieb_unterlicht_3"]["Stats"]}
        self.assertEqual(underlight[stat_ids["treibstoffVerbrauch"]], -40)
        self.assertEqual(collections.Counter(x["Scope"] for x in model["buildings"]), {"Planet":86,"Orbital":36,"System":25})
        self.assertEqual(max(x["ModuleSlots"] for x in model["hulls"]), 42)
        self.assertEqual([x["Key"] for x in model["stats"] if x["Kind"]=="Absolute" and x["AcrossLines"]=="Sum"], ["systemSlots"])

    def test_cpp_runtime_and_schema_accept_the_same_source_bounds(self):
        edits = [lambda s:s["balance"].update(maxStufe=11),
                 lambda s:s["balance"]["gebaeudeKosten"].append(1),
                 lambda s:s["budget"]["kampf"].update(trefferquoteBasis=101),
                 lambda s:s["budget"]["kampf"].update(waffenAnteilDerSlots=1.1),
                 lambda s:s["budget"]["kampf"].update(reichweiteUnbegrenzt=1)]
        for edit in edits:
            with self.subTest(edit=edit), self.assertRaises(GEN.CatalogError):
                changed=copy.deepcopy(self.sources);edit(changed);GEN.validate_sources(changed)

    def test_embedded_nul_cannot_silently_truncate_generated_cpp_strings(self):
        changed=copy.deepcopy(self.sources);changed["research"][0]["name"]="A\0B"
        with self.assertRaises(GEN.CatalogError):GEN.validate_sources(changed)

    def test_int64_min_has_a_signed_msvc_safe_cpp_representation(self):
        changed=copy.deepcopy(self.sources);changed["research"][0]["stats"]["energieEffizienz"] = -(2**63)
        cpp=GEN.render_cpp(GEN.normalize(changed,GEN.make_id_lock(changed)))
        self.assertIn("(-9223372036854775807LL - 1LL)",cpp)
        self.assertNotIn("-9223372036854775808LL",cpp)

    def test_v1_snapshot_and_registry_remain_preserved(self):
        old=DATA/"versions"/"5d2e8d31ec9517695ce45b4c220ab6b6c6e0fbf7ddae8e38b0700d0854a8aeb2"
        receipt=json.loads((old/"manifest.json").read_text(encoding="utf8"))
        self.assertEqual(len(receipt["files"]),14)
        for key,record in receipt["files"].items():self.assertEqual(hashlib.sha256((old/key).read_bytes()).hexdigest(),record["sha256"])
        previous=json.loads((old/"id-lock.json").read_text(encoding="utf8"))
        updated=GEN.make_id_lock(self.sources,previous)
        for kind,values in previous["ids"].items():
            for key,value in values.items():self.assertEqual(updated["ids"][kind][key],value)

    def test_v2_explicit_races_mass_probability_and_budget_are_data(self):
        model=GEN.normalize(self.sources,GEN.make_id_lock(self.sources))
        techs={x["Key"]:x for x in model["technologies"]};hulls={x["Key"]:x for x in model["hulls"]}
        self.assertEqual(techs["ras_brut_1"]["RaceKey"],"organisch")
        self.assertEqual(techs["waf_laser_1"]["RaceKey"],"kristallin")
        self.assertEqual(hulls["sh_korvette"]["RaceKey"],"terran");self.assertGreater(hulls["sh_korvette"]["Mass"],0)
        stats={x["Key"]:x for x in model["stats"]}
        self.assertTrue(stats["trefferchance"]["bHasClampMaximum"]);self.assertEqual(stats["trefferchance"]["ClampMaximum"],100)
        self.assertFalse(stats["bevoelkerungsWachstum"]["bHasClampMaximum"] if "bevoelkerungsWachstum" in stats else stats["energie"]["bHasClampMaximum"])
        self.assertEqual(model["modulePolicy"],{"CostGrowthPermille":1210,"UpkeepPermille":10,"DamagePerCreditPermille":320,"RangeWeightPermille":50,"MassWeightPermille":400})
        self.assertEqual(len(model["roles"]),9)

    def test_v2_race_module_and_original_order_corruption_are_rejected(self):
        edits=[lambda s:s["ships"][0].update(slots=65),lambda s:s["ships"][0].update(race="unknown"),
            lambda s:s["meta"]["linien"][0].update(race="unknown"),lambda s:s["races"][0].update(zweig="reaktoren"),
            lambda s:s["races"][0]["balance"].update(abweichung=True),lambda s:s["modules"][0].update(familie="unknown"),
            lambda s:s["modules"][0].update(slots=9),lambda s:s["stats"]["trefferchance"].update(deckel=True),
            lambda s:s["source_ids"]["research"].append(s["source_ids"]["research"][0])]
        for index,edit in enumerate(edits):
            with self.subTest(index=index),self.assertRaises(GEN.CatalogError):
                changed=copy.deepcopy(self.sources);edit(changed);GEN.validate_sources(changed)

    def test_raw_catalog_module_ids_do_not_overlap_engine_abilities(self):
        model=GEN.normalize(self.sources,GEN.make_id_lock(self.sources))
        self.assertEqual({x["Id"] for x in model["modules"]},set(range(15000,15016)))
        self.assertEqual({x["Id"] for x in model["races"]},set(range(16000,16003)))
        self.assertEqual(model["sourceIdOrder"]["research"][0],GEN.make_id_lock(self.sources)["ids"]["technologies"]["energie_reaktor_1"])

    def test_all_original_definition_metadata_participates_in_catalog_hash(self):
        lock=GEN.make_id_lock(self.sources);original=GEN.catalog_hash(GEN.normalize(self.sources,lock))
        changed=copy.deepcopy(self.sources);changed["budget"]["pruefungen"]["deckelAbstand"]+=1
        self.assertNotEqual(original,GEN.catalog_hash(GEN.normalize(changed,lock)))

    def test_cross_race_prerequisite_is_rejected(self):
        changed=copy.deepcopy(self.sources)
        next(r for r in changed["research"] if r["id"]=="ras_brut_1")["req"]=["ras_serie_1"]
        with self.assertRaises(GEN.CatalogError):GEN.validate_sources(changed)

    def test_each_explicit_race_can_reach_every_allowed_technology(self):
        edges=GEN.effective_prerequisites(self.sources)
        line_races={r["id"]:r.get("race","") for r in self.sources["meta"]["linien"]}
        owners={r["id"]:line_races[r["line"]] for r in self.sources["research"]}
        for race in self.sources["races"]:
            allowed={key for key,owner in owners.items() if not owner or owner==race["id"]};reached=set()
            for _ in range(len(allowed)):
                more={key for key in allowed-reached if set(edges[key])<=reached}
                if not more:break
                reached.update(more)
            self.assertEqual(reached,allowed,race["id"])

    def test_generated_cpp_has_canonical_lookup_and_no_runtime_json(self):
        cpp = GEN.render_cpp(GEN.normalize(self.sources, GEN.make_id_lock(self.sources)))
        self.assertIn('#include "FPaxResearchCatalog.h"', cpp)
        self.assertIn("energie_reaktor_1", cpp)
        self.assertIn("sh_festung", cpp)
        self.assertIn("FPaxResearchCatalog::Validate", cpp)
        self.assertNotIn("JsonObject", cpp)
        self.assertNotIn("freebuff-desktop", cpp)

if __name__ == "__main__": unittest.main()
