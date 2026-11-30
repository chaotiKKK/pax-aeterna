"""Execute real material builders through a typed editor boundary.

This catches dimensional shader errors and unused runtime controls before the
more expensive real Unreal shader compile, which remains required acceptance.
"""
from pathlib import Path
import ast
import sys
import types
import unittest
from unittest.mock import patch

SCRIPT = Path(__file__).resolve().parents[1] / "unreal/Materials/build_materials.py"


class Node:
    def __init__(self, kind):
        self.kind, self.props, self.inputs = kind, {}, {}
        self.expressions = []
    def set_editor_property(self, name, value):
        self.props[name] = value
    def get_name(self):
        return self.props.get("parameter_name", self.kind)
    def get_class(self):
        return types.SimpleNamespace(get_name=lambda: self.kind)
    def get_editor_property(self, name):
        return self.props[name]
    def get_path_name(self):
        return "/Game/Test/" + self.kind


class TypedEditor:
    def __init__(self):
        self.outputs = {}
    def create_material_expression(self, material, kind, x, y):
        node = Node(kind)
        material.expressions.append(node)
        return node
    def get_material_expressions(self, material):
        return list(material.expressions)
    def get_num_material_expressions(self, material):
        return len(material.expressions)
    def delete_material_expression(self, material, expression):
        material.expressions.remove(expression)
    def get_material_expression_input_names(self, node):
        kind = node.kind.removeprefix("MaterialExpression")
        if kind == "TextureSampleParameter2D":
            return ["UVs", "Tex", "Apply View MipBias"]
        if kind == "Panner":
            return ["Coordinate", "Time", "Speed"]
        if kind in ("Multiply", "Add", "Subtract"):
            return ["A", "B"]
        if kind == "LinearInterpolate":
            return ["A", "B", "Alpha"]
        return ["None"]
    def connect_material_expressions(self, source, output, target, input_name):
        inputs = self.get_material_expression_input_names(target)
        if input_name not in inputs and not (input_name == "" and inputs[0] == "None"):
            raise ValueError("Unknown native material input pin: " + input_name)
        target.inputs[input_name] = (source, output)
        self.width(target, "")
        return True
    def connect_material_property(self, source, output, property_name):
        self.width(source, output)
        self.outputs[property_name] = (source, output)
        return True
    def width(self, node, output):
        if output in ("R", "G", "B", "A", "Value"):
            return 1
        if node.kind in ("MaterialExpressionVectorParameter", "MaterialExpressionConstant3Vector",
                         "MaterialExpressionTextureSampleParameter2D"):
            return 3
        if node.kind in ("MaterialExpressionTextureCoordinate", "MaterialExpressionPanner",
                         "MaterialExpressionConstant2Vector"):
            return 2
        if node.kind in ("MaterialExpressionLength", "MaterialExpressionFresnel"):
            return 1
        if node.kind == "MaterialExpressionComponentMask":
            return sum(bool(node.props.get(c.lower())) for c in "RGBA") or 1
        widths = [self.width(*value) for value in node.inputs.values()]
        non_scalars = {value for value in widths if value != 1}
        if node.kind == "MaterialExpressionMultiply" and len(non_scalars) > 1:
            raise ValueError("Shader arithmetic mixes incompatible vector widths")
        return max(widths, default=1)
    def recompile_material(self, material):
        return None


def load_builder():
    editor = TypedEditor()
    module = types.ModuleType("unreal")
    module.MaterialEditingLibrary = editor
    module.EditorAssetLibrary = types.SimpleNamespace(
        does_asset_exist=lambda path: False,
        save_asset=lambda *a, **k: True,
    )
    module.AssetToolsHelpers = types.SimpleNamespace(get_asset_tools=lambda: types.SimpleNamespace(
        create_asset=lambda *args: Node("Material")))
    module.LinearColor = lambda *values: values
    module.MaterialProperty = types.SimpleNamespace(**{
        "MP_" + name: name.lower() for name in ("BASE_COLOR", "ROUGHNESS", "METALLIC",
            "NORMAL", "AMBIENT_OCCLUSION", "OPACITY", "OPACITY_MASK")}, MP_EMISSIVE_COLOR="emissive")
    module.MaterialShadingModel = types.SimpleNamespace(MSM_UNLIT="unlit")
    module.MaterialSamplerType = types.SimpleNamespace(SAMPLERTYPE_COLOR="color",
        SAMPLERTYPE_NORMAL="normal", SAMPLERTYPE_MASKS="masks")
    module.BlendMode = types.SimpleNamespace(BLEND_ADDITIVE="additive", BLEND_TRANSLUCENT="translucent")
    module.MaterialFactoryNew = lambda: None
    module.log = lambda message: None
    module.__getattr__ = lambda name: name
    tree = ast.parse(SCRIPT.read_text(encoding="utf-8-sig"))
    # Legacy scripts execute main() unconditionally; load their actual functions
    # without starting unrelated materials. All shader-building code is executed.
    tree.body = [node for node in tree.body if not (
        isinstance(node, ast.Expr) and isinstance(node.value, ast.Call)
        and isinstance(node.value.func, ast.Name) and node.value.func.id == "main")]
    namespace = {"__file__": str(SCRIPT), "__name__": "pax_material_contract_test"}
    with patch.dict(sys.modules, {"unreal": module}):
        exec(compile(tree, str(SCRIPT), "exec"), namespace)
    return namespace, editor


def reachable_parameters(root):
    node, output = root
    result = {node.props["parameter_name"]} if "parameter_name" in node.props else set()
    for child in node.inputs.values():
        result.update(reachable_parameters(child))
    return result


class MaterialGraphContract(unittest.TestCase):
    def test_duplicate_parameter_aborts_before_compile(self):
        builder, editor = load_builder()
        material = Node("Material")
        for _ in range(2):
            parameter = Node("MaterialExpressionVectorParameter")
            parameter.set_editor_property("parameter_name", "AccentColor")
            material.expressions.append(parameter)
        with self.assertRaisesRegex(RuntimeError, "[Dd]uplicate"):
            builder["finish"](material)

    def test_rebuild_removes_every_previous_parameter(self):
        builder, editor = load_builder()
        material = Node("Material")
        for name in ("BaseColor", "AccentColor", "Metallic", "Roughness"):
            old = Node("MaterialExpressionVectorParameter")
            old.set_editor_property("parameter_name", name)
            material.expressions.append(old)
        editor.get_material_expressions = lambda asset: list(asset.expressions)
        editor.get_num_material_expressions = lambda asset: len(asset.expressions)
        editor.delete_material_expression = lambda asset, expression: asset.expressions.remove(expression)
        def native_unsafe_delete_all(asset):
            # Mirrors installed UE5.8: its range view is mutated during deletion.
            for expression in asset.expressions:
                editor.delete_material_expression(asset, expression)
        editor.delete_all_material_expressions = native_unsafe_delete_all
        builder["EAL"] = types.SimpleNamespace(does_asset_exist=lambda path: True,
            duplicate_asset=lambda *args: Node("Backup"), save_loaded_asset=lambda *a, **k: True,
            load_asset=lambda path: material)
        builder["make_material"]("M_PaxHull")
        self.assertEqual(material.expressions, [], "Rebuild retained old parameters that shadow dynamic faction colors")

    def test_shader_compile_error_aborts_before_saving(self):
        builder, editor = load_builder()
        editor.recompile_material = lambda material: ["A required shader input is invalid"]
        with self.assertRaisesRegex(RuntimeError, "shader|compile"):
            builder["build_route"]()

    def test_route_scalar_pattern_is_rgb_compatible(self):
        builder, editor = load_builder()
        builder["build_route"]()
        self.assertEqual(editor.width(*editor.outputs["emissive"]), 3)

    def test_runtime_speed_controls_route_output(self):
        builder, editor = load_builder()
        builder["build_route"]()
        self.assertIn("Speed", reachable_parameters(editor.outputs["emissive"]))

    def test_planet_type_and_scale_drive_color_and_roughness(self):
        builder, editor = load_builder()
        names = ["T_PaxPlanet_{}_{}".format(kind, channel)
                 for kind in ("Rock", "Ocean", "Gas") for channel in ("BaseColor", "ORM")]
        builder["TEXTURES"] = {name: object() for name in names}
        builder["build_planet"]()
        for output in ("base_color", "roughness"):
            controls = reachable_parameters(editor.outputs[output])
            self.assertIn("PlanetType", controls)
            self.assertIn("NoiseScale", controls)

    def test_hull_normal_orm_and_accent_are_connected(self):
        builder, editor = load_builder()
        builder["TEXTURES"] = {"T_PaxHull_" + name: object() for name in ("BaseColor", "Normal", "ORM")}
        builder["build_hull"]()
        self.assertIn("T_PaxHull_Normal", reachable_parameters(editor.outputs["normal"]))
        self.assertIn("T_PaxHull_ORM", reachable_parameters(editor.outputs["roughness"]))
        self.assertIn("AccentColor", reachable_parameters(editor.outputs["emissive"]))


if __name__ == "__main__":
    unittest.main()
