"""Portable safety tests for the actual solar import transaction."""
from pathlib import Path
import math
import runpy
import hashlib
import json
import tempfile
import types
import unittest
from test_material_graph import Node, load_builder, reachable_parameters

SCRIPT = Path(__file__).parents[1] / "unreal/Materials/build_solar_materials.py"


class Backend:
    def __init__(self, existing=None, invalid=None, promote_failure=None, snapshot_failure=None, canonical_failure=None):
        self.assets = dict(existing or {})
        self.events = []
        self.invalid = invalid
        self.promote_failure = promote_failure
        self.backups = {}
        self.snapshot_failure = snapshot_failure
        self.canonical_failure = canonical_failure
    def inspect_existing(self, record):
        self.events.append(("inspect", record))
        if record in self.assets:
            if self.assets[record] == "owned-v1":
                return False
            if self.assets[record] != "owned":
                raise RuntimeError("unowned existing material")
            return True
        return False
    def stage(self, record):
        self.events.append(("stage", record))
        return "stage:" + record
    def validate(self, record, path):
        self.events.append(("validate", record))
        if self.invalid == record:
            raise RuntimeError("shader validation failed")
    def promote(self, record, stage):
        self.events.append(("promote", record))
        self.assets[record] = "owned"
        if self.promote_failure == record:
            raise RuntimeError("save failed after duplicate")
    def snapshot(self, record):
        self.events.append(("snapshot", record))
        if self.snapshot_failure == record:
            raise RuntimeError("backup verification failed")
        self.backups[record] = self.assets.get(record)
        return self.backups[record]
    def validate_canonical(self, record):
        self.events.append(("canonical", record))
        if self.canonical_failure == record:
            raise RuntimeError("non-solar canonical drift")
    def rollback_new(self, record):
        self.events.append(("rollback", record))
        del self.assets[record]
        if self.backups.get(record) is not None:
            self.assets[record] = self.backups[record]


class SolarTransactionTests(unittest.TestCase):
    def setUp(self):
        self.run = runpy.run_path(str(SCRIPT))["execute_transaction"]
    def test_all_staged_shaders_validate_before_first_canonical_write(self):
        backend = Backend()
        result = self.run(["surface", "halo"], backend)
        first = backend.events.index(("promote", "surface"))
        self.assertLess(backend.events.index(("validate", "halo")), first)
        self.assertEqual(result, {"created": ["surface", "halo"], "updated": [], "reused": []})
    def test_invalid_shader_has_no_canonical_writes(self):
        backend = Backend(invalid="halo")
        with self.assertRaisesRegex(RuntimeError, "shader"):
            self.run(["surface", "halo"], backend)
        self.assertEqual(backend.assets, {})
        self.assertFalse(any(event[0] == "promote" for event in backend.events))
    def test_unowned_target_refused_before_any_staging(self):
        backend = Backend(existing={"halo": "legacy"})
        with self.assertRaisesRegex(RuntimeError, "unowned"):
            self.run(["surface", "halo"], backend)
        self.assertFalse(any(event[0] == "stage" for event in backend.events))
        self.assertEqual(backend.assets, {"halo": "legacy"})
    def test_failed_partial_promotion_rolls_back_only_new_assets(self):
        backend = Backend(existing={"legacy": "legacy"}, promote_failure="halo")
        with self.assertRaisesRegex(RuntimeError, "save failed"):
            self.run(["surface", "halo"], backend)
        self.assertEqual(backend.assets, {"legacy": "legacy"})
        self.assertEqual([event for event in backend.events if event[0] == "rollback"],
                         [("rollback", "halo"), ("rollback", "surface")])
    def test_identical_owned_target_is_validated_and_reused_without_rewrite(self):
        backend = Backend(existing={"surface": "owned"})
        result = self.run(["surface", "halo"], backend)
        self.assertIn(("canonical", "surface"), backend.events)
        self.assertNotIn(("promote", "surface"), backend.events)
        self.assertEqual(result, {"created": ["halo"], "updated": [], "reused": ["surface"]})
    def test_owned_v1_migration_snapshots_both_only_after_all_staged_shaders_pass(self):
        backend = Backend(existing={"surface": "owned-v1", "halo": "owned-v1"})
        result = self.run(["surface", "halo"], backend)
        self.assertIn(("snapshot", "surface"), backend.events)
        first_snapshot = backend.events.index(("snapshot", "surface"))
        self.assertLess(backend.events.index(("validate", "halo")), first_snapshot)
        self.assertLess(backend.events.index(("snapshot", "halo")), backend.events.index(("promote", "surface")))
        self.assertEqual(result, {"created": [], "updated": ["surface", "halo"], "reused": []})
    def test_failed_owned_v1_migration_restores_both_previous_materials(self):
        original = {"surface": "owned-v1", "halo": "owned-v1", "legacy": "legacy"}
        backend = Backend(existing=original, promote_failure="halo")
        with self.assertRaisesRegex(RuntimeError, "save failed"):
            self.run(["surface", "halo"], backend)
        self.assertEqual(backend.assets, original)
    def test_backup_failure_leaves_both_owned_sources_untouched(self):
        original = {"surface":"owned-v1","halo":"owned-v1"}
        backend = Backend(existing=original,snapshot_failure="halo")
        with self.assertRaisesRegex(RuntimeError,"backup"):
            self.run(["surface","halo"],backend)
        self.assertEqual(backend.assets,original)
        self.assertFalse(any(event[0] == "promote" for event in backend.events))
    def test_post_promotion_validation_failure_restores_both_sources(self):
        original = {"surface":"owned-v1","halo":"owned-v1"}
        backend = Backend(existing=original,canonical_failure="halo")
        with self.assertRaisesRegex(RuntimeError,"drift"):
            self.run(["surface","halo"],backend)
        self.assertEqual(backend.assets,original)


class SolarOwnershipTests(unittest.TestCase):
    def setUp(self):
        self.module = runpy.run_path(str(SCRIPT))
        self.directory = tempfile.TemporaryDirectory()
        self.addCleanup(self.directory.cleanup)
        self.folder = Path(self.directory.name)
        self.name = "M_PaxSolarSurface"
        self.schema = "1:ec498a0b699037e9ef38bf74ad27755c8bdf1b75b52ef49aa673104d6881bf24"
        self.source_hash = "ab"*32
        self.record = {"success": True, "schema": self.schema, "legacy_preserved": True,
                       "canonical_paths": self.module["PATHS"], "canonical_sha256": {self.name:self.source_hash}}
    def write(self):
        target = self.folder / "solar_owned.json"
        target.write_text(json.dumps(self.record),encoding="utf8")
        return target
    def test_owned_schema1_requires_success_receipt_and_exact_canonical_source_hash(self):
        source = self.write()
        proof = self.module["find_owned_receipt"](self.name,self.schema,self.source_hash,self.folder)
        self.assertIsNotNone(proof)
        self.assertEqual(proof["path"],str(source))
        self.assertEqual(proof["sha256"],hashlib.sha256(source.read_bytes()).hexdigest())
        self.assertEqual(proof["schema"],self.schema)
    def test_metadata_alone_or_modified_source_never_authorizes_overwrite(self):
        with self.assertRaisesRegex(RuntimeError,"receipt"):
            self.module["find_owned_receipt"](self.name,self.schema,self.source_hash,self.folder)
        self.write()
        with self.assertRaisesRegex(RuntimeError,"receipt"):
            self.module["find_owned_receipt"](self.name,self.schema,"cd"*32,self.folder)
    def test_failed_or_other_destination_receipt_does_not_establish_ownership(self):
        self.record["success"] = False
        self.write()
        with self.assertRaisesRegex(RuntimeError,"receipt"):
            self.module["find_owned_receipt"](self.name,self.schema,self.source_hash,self.folder)
        self.record["success"] = True
        self.record["canonical_paths"] = dict(self.module["PATHS"],M_PaxSolarSurface="/Game/Other/Material")
        self.write()
        with self.assertRaisesRegex(RuntimeError,"receipt"):
            self.module["find_owned_receipt"](self.name,self.schema,self.source_hash,self.folder)
    def test_successful_recovery_records_new_bytes_without_disguising_failed_migration(self):
        self.write()
        rebuilt_hash = "ef"*32  # Restored graph semantics, regenerated ExpressionGUID bytes.
        path = self.module["write_recovery_receipt"]("solar_test",self.schema,
            {self.name:{"source_sha256":self.source_hash,"restored_sha256":rebuilt_hash}},self.folder,True)
        self.assertIsNotNone(path)
        recovery = json.loads(Path(path).read_text(encoding="utf8"))
        self.assertTrue(recovery["success"])
        self.assertFalse(recovery["migration_success"])
        self.assertEqual(recovery["operation"],"rollback_recovery")
        self.assertEqual(recovery["schema"],self.schema)
        proof = self.module["find_owned_receipt"](self.name,self.schema,rebuilt_hash,self.folder)
        self.assertEqual(proof["path"],str(path))
        with self.assertRaisesRegex(RuntimeError,"protected"):
            self.module["write_recovery_receipt"]("solar_test_bad",self.schema,
                {self.name:{"source_sha256":self.source_hash,"restored_sha256":rebuilt_hash}},self.folder,False)


class SolarShaderBudgetTests(unittest.TestCase):
    def test_native_halo_pipeline_budget_is_exactly_one_with_zero_graph_samples_and_dependencies(self):
        module = runpy.run_path(str(SCRIPT)); check=module["validate_shader_statistics"]
        # Actual v5 native RED after FogFalse: solar_20261117T030546_d8156dc6.
        native = {"num_pixel_shader_instructions":155,"num_vertex_shader_instructions":140,
                  "num_samplers":1,"num_pixel_texture_samples":0,"num_vertex_texture_samples":0}
        try:
            check([],native,halo=True)
        except RuntimeError as error:
            self.fail("The observed halo pipeline inventory is distinct from graph samples: "+str(error))
        for changes in ({"num_samplers":0},{"num_samplers":2},{"num_pixel_texture_samples":1},{"num_vertex_texture_samples":1}):
            with self.subTest(changes=changes),self.assertRaisesRegex(RuntimeError,"shader"):
                check([],dict(native,**changes),halo=True)
        with self.assertRaisesRegex(RuntimeError,"shader"):
            check([],native,halo=True,material_texture_count=1)
        with self.assertRaisesRegex(RuntimeError,"shader"):
            check([],native,halo=False)
        legacy = dict(native,num_pixel_texture_samples=3)
        try:
            check([],legacy,module["LEGACY_SPEC"],halo=True)
        except RuntimeError as error:
            self.fail("Original legacy halo fog sampler must be recoverable: "+str(error))
        with self.assertRaisesRegex(RuntimeError,"shader"):
            check([],legacy,module["LEGACY_SPEC"],halo=False)
        with self.assertRaisesRegex(RuntimeError,"shader"):
            check([],dict(legacy,num_samplers=2),module["LEGACY_SPEC"],halo=True)
    def test_native_three_dbuffer_sample_record_is_rejected_for_schema2_and_only_expected_in_legacy_recovery(self):
        module = runpy.run_path(str(SCRIPT))
        check = module["validate_shader_statistics"]
        # Actual native RED: solar_20261117T024459_33889d54, UE5.8.3 CL58210709.
        native = {"num_pixel_shader_instructions":253,"num_vertex_shader_instructions":136,
                  "num_samplers":0,"num_pixel_texture_samples":3,"num_vertex_texture_samples":0}
        with self.assertRaisesRegex(RuntimeError,"shader"):
            check([],native)
        check([],native,module["LEGACY_SPEC"])
        clean = dict(native,num_pixel_texture_samples=0)
        check([],clean)
        for changes in ({"num_samplers":1},{"num_pixel_texture_samples":1},{"num_vertex_texture_samples":1},
                        {"num_pixel_shader_instructions":0}):
            with self.subTest(changes=changes), self.assertRaisesRegex(RuntimeError,"shader"):
                check([],dict(clean,**changes))
        with self.assertRaisesRegex(RuntimeError,"shader"):
            check(["genuine compiler error"],clean)
        with self.assertRaisesRegex(RuntimeError,"shader"):
            check([],dict(native,num_pixel_texture_samples=4),module["LEGACY_SPEC"])


class SolarGraphTests(unittest.TestCase):
    def evaluate(self, root, material, *, cell=.5, fine=.5, brightness=None, fresnel=0.0):
        noises = [node for node in material.expressions if node.kind == "MaterialExpressionNoise"]
        def visit(root):
            node, output = root
            kind = node.kind.removeprefix("MaterialExpression")
            values = [visit(source) for source in node.inputs.values()]
            def vector(value): return value if isinstance(value, tuple) else (value,)
            def binary(function, a=None, b=None):
                a, b = vector(values[0] if a is None else a), vector(values[1] if b is None else b)
                size = max(len(a), len(b))
                result = tuple(function(a[i % len(a)], b[i % len(b)]) for i in range(size))
                return result[0] if size == 1 else result
            if kind == "Constant": return node.props["r"]
            if kind == "ScalarParameter":
                return brightness if node.props["parameter_name"] == "Brightness" and brightness is not None else node.props["default_value"]
            if kind == "VectorParameter": return node.props["default_value"][:3]
            if kind == "VertexNormalWS": return (1.0, 0.0, 0.0)
            if kind == "PerInstanceRandom": return .5
            if kind == "Noise": return cell if node is noises[0] else fine
            if kind == "Fresnel": return fresnel
            if kind == "Add": return binary(lambda a,b: a+b)
            if kind == "Subtract": return binary(lambda a,b: a-b)
            if kind == "Multiply": return binary(lambda a,b: a*b)
            if kind == "Saturate": return max(0.0,min(1.0,values[0]))
            if kind == "LinearInterpolate":
                return binary(lambda a,b: a+(b-a)*values[2])
            self.fail("Unknown numeric graph operation " + kind)
        return visit(root)
    def build(self, name, legacy=False):
        builder, editor = load_builder()
        unreal = builder["unreal"]
        unreal.NoiseFunction = types.SimpleNamespace(NOISEFUNCTION_VALUE_ALU="value")
        unreal.MaterialDecalResponse = types.SimpleNamespace(MDR_NONE="none",MDR_COLOR_NORMAL_ROUGHNESS="color-normal-roughness")
        original_inputs, original_width = editor.get_material_expression_input_names, editor.width
        editor.get_material_expression_input_names = lambda node: (
            # Captured from installed UE5.8's actual MaterialEditingLibrary.
            ["World Position", "FilterWidth"] if node.kind == "MaterialExpressionNoise" else
            ["A", "B"] if node.kind == "MaterialExpressionAppendVector" else original_inputs(node))
        def width(node, output):
            if node.kind == "MaterialExpressionVertexNormalWS":
                return 3
            if node.kind in ("MaterialExpressionNoise", "MaterialExpressionPerInstanceRandom"):
                return 1
            if node.kind == "MaterialExpressionAppendVector":
                return sum(editor.width(*source) for source in node.inputs.values())
            return original_width(node, output)
        editor.width = width
        # Existing typed graph boundary checks the actual builder arithmetic.
        module = runpy.run_path(str(SCRIPT))
        functions = module["graph_builders"](unreal, types.SimpleNamespace(**builder),
                    module["LEGACY_SPEC"] if legacy else module["SPEC"])
        material = Node("Material")
        functions[name](material)
        return material, editor.outputs
    def test_solar2_disables_default_three_dbuffer_reads_without_allowing_texture_samples(self):
        for name in ("M_PaxSolarSurface","M_PaxSolarHalo"):
            material, _ = self.build(name)
            self.assertEqual(material.props.get("material_decal_response"),"none")
            self.assertIs(material.props.get("use_translucency_vertex_fog"),False)
    def test_legacy_rollback_explicitly_restores_original_decal_response(self):
        material, _ = self.build("M_PaxSolarSurface",legacy=True)
        self.assertEqual(material.props.get("material_decal_response"),"color-normal-roughness")
        self.assertIs(material.props.get("use_translucency_vertex_fog"),True)
    def test_actual_graphs_use_simtime_without_wall_time_or_textures(self):
        for name in ("M_PaxSolarSurface", "M_PaxSolarHalo"):
            with self.subTest(name=name):
                material, outputs = self.build(name)
                self.assertTrue({"SimTime", "Brightness", "Spectrum"} <= reachable_parameters(outputs["emissive"]) |
                                reachable_parameters(outputs.get("opacity", outputs["emissive"])))
                self.assertFalse(any(node.kind == "MaterialExpressionTime" or "TextureSample" in node.kind
                                     for node in material.expressions))
                self.assertTrue(all(node.props["levels"] == 1 for node in material.expressions
                                    if node.kind == "MaterialExpressionNoise"))
    def test_surface_has_fine_24_scale_two_noise_budget_and_visible_ev3_floor(self):
        material, outputs = self.build("M_PaxSolarSurface")
        noises = [node for node in material.expressions if node.kind == "MaterialExpressionNoise"]
        self.assertEqual(len(noises), 2)
        self.assertEqual(self.evaluate(noises[0].inputs["World Position"], material), (24.0,0.0,0.0))
        dark = self.evaluate(outputs["emissive"], material, cell=0.0, fine=0.0)
        bright = self.evaluate(outputs["emissive"], material, cell=1.0, fine=1.0)
        self.assertGreaterEqual(dark[0], 8.0)
        self.assertGreaterEqual(dark[1], 5.0)
        self.assertGreaterEqual(dark[2], 2.0)
        self.assertGreater(bright[1]/bright[0], .65)
        self.assertGreater(dark[0]/bright[0], .30)
        self.assertLess(dark[0]/bright[0], .60)
    def test_ev3_surface_defaults_and_hdr_cap_preserve_convection_without_low_ceiling(self):
        material, outputs = self.build("M_PaxSolarSurface")
        brightness = next(node for node in material.expressions if node.props.get("parameter_name") == "Brightness")
        self.assertEqual(brightness.props["default_value"], 24.0)
        self.assertAlmostEqual(self.evaluate(outputs["emissive"], material, cell=1,fine=1,brightness=1000)[0],64.0)
        halo, _ = self.build("M_PaxSolarHalo")
        brightness = next(node for node in halo.expressions if node.props.get("parameter_name") == "Brightness")
        self.assertEqual(brightness.props["default_value"],3.5)
    def test_halo_is_two_sided_additive_with_soft_empty_center_and_edges(self):
        material, outputs = self.build("M_PaxSolarHalo")
        self.assertEqual(material.props["blend_mode"], "additive")
        self.assertTrue(material.props["two_sided"])
        def evaluate(root, uv):
            node, output = root
            kind = node.kind.removeprefix("MaterialExpression")
            values = [evaluate(source, uv) for source in node.inputs.values()]
            def vector(value):
                return value if isinstance(value, tuple) else (value,)
            def binary(function):
                a, b = vector(values[0]), vector(values[1]); size = max(len(a), len(b))
                result = tuple(function(a[i % len(a)], b[i % len(b)]) for i in range(size))
                return result[0] if size == 1 else result
            if kind == "Constant": return node.props["r"]
            if kind == "Constant2Vector": return (node.props["r"], node.props["g"])
            if kind == "TextureCoordinate": return uv
            if kind == "ScalarParameter": return node.props["default_value"]
            if kind == "Noise": return .5  # Isolate the actual geometric mask, not a shader emulation.
            if kind == "Length": return math.sqrt(sum(value * value for value in vector(values[0])))
            if kind == "Add": return binary(lambda a, b: a + b)
            if kind == "Subtract": return binary(lambda a, b: a - b)
            if kind == "Multiply": return binary(lambda a, b: a * b)
            if kind == "AppendVector": return tuple(item for value in values for item in vector(value))
            if kind == "Saturate": return max(0.0, min(1.0, values[0]))
            self.fail("Unknown mask operation " + kind)
        root = outputs["opacity"]
        self.assertEqual(evaluate(root, (.5, .5)), 0.0)
        self.assertEqual(evaluate(root, (1., .5)), 0.0)
        self.assertEqual(evaluate(root, (1., 1.)), 0.0)
        self.assertGreater(evaluate(root, (.8, .5)), 0.0)
        self.assertLess(evaluate(root, (.999, .5)), .001)


if __name__ == "__main__":
    unittest.main()
