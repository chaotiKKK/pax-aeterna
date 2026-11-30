"""Pax master materials generated from reviewed local Blender texture sources.

Run import_assets.py first. PAX_MATERIAL_DIR can point to an isolated /Game/...
directory for shader validation before rebuilding canonical masters. Existing
masters are duplicated to a per-run backup before their graphs are rebuilt.
"""
from pathlib import Path
import datetime
import json
import os
import uuid
import unreal

PROJECT = Path(__file__).resolve().parents[3]
MATERIAL_DIR = os.environ.get("PAX_MATERIAL_DIR", "/Game/Pax/Materials")
RECEIPT = Path(os.environ.get("PAX_IMPORT_RECEIPT", str(PROJECT / "Saved/PaxImport/latest-success.json")))
RUN_ID = datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%dT%H%M%S") + "_" + uuid.uuid4().hex[:8]
MEL = unreal.MaterialEditingLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()
EAL = unreal.EditorAssetLibrary
TEXTURES = None
SUMMARY = {}


def log(message):
    unreal.log("[PaxMaterials] " + str(message))


def ensure_dir(path):
    if not EAL.does_directory_exist(path):
        EAL.make_directory(path)


def load_textures():
    global TEXTURES
    if TEXTURES is None:
        receipt = json.loads(RECEIPT.read_text(encoding="utf8"))
        if not receipt.get("success"):
            raise RuntimeError("Import receipt is not successful")
        TEXTURES = {}
        for record in receipt["assets"]:
            if record["kind"] == "texture":
                asset = EAL.load_asset(record["destination"])
                if asset is None:
                    raise RuntimeError("Imported texture missing: " + record["destination"])
                TEXTURES[record["name"]] = asset
        required = ["T_PaxHull_BaseColor", "T_PaxHull_Normal", "T_PaxHull_ORM"]
        required += ["T_PaxPlanet_{}_{}".format(kind, channel)
                     for kind in ("Rock", "Ocean", "Gas") for channel in ("BaseColor", "ORM")]
        required.append("T_PaxPlanet_Clouds")
        missing = sorted(set(required) - TEXTURES.keys())
        if missing:
            raise RuntimeError("Missing imported PBR textures: " + ", ".join(missing))
    return TEXTURES


def make_material(name):
    path = MATERIAL_DIR + "/" + name
    if EAL.does_asset_exist(path):
        backup = "/Game/PaxMaterialBackups/" + RUN_ID + "/" + name
        copy = EAL.duplicate_asset(path, backup)
        if copy is None or not EAL.save_loaded_asset(copy, only_if_is_dirty=False):
            raise RuntimeError("Could not snapshot existing material: " + path)
        mat = EAL.load_asset(path)
        # UE5.8 DeleteAllMaterialExpressions mutates the GetExpressions array
        # view while iterating it, retaining alternating old nodes. Old duplicate
        # AccentColor parameters then shadow dynamic faction-color overrides.
        for old_expression in list(MEL.get_material_expressions(mat)):
            MEL.delete_material_expression(mat, old_expression)
        if MEL.get_num_material_expressions(mat) != 0:
            raise RuntimeError("Material graph reset retained old expressions: " + path)
    else:
        mat = AT.create_asset(name, MATERIAL_DIR, unreal.Material, unreal.MaterialFactoryNew())
    if mat is None:
        raise RuntimeError("Could not create material: " + path)
    # Serialized usage flags prevent launch-time fallback/recompilation for ISMs.
    mat.set_editor_property("used_with_instanced_static_meshes", True)
    mat.set_editor_property("used_with_spline_meshes", True)
    return mat


def expr(mat, kind, **properties):
    cls = getattr(unreal, "MaterialExpression" + kind)
    node = MEL.create_material_expression(mat, cls, -600, 0)
    if node is None:
        raise RuntimeError("Could not create expression: " + kind)
    for name, value in properties.items():
        node.set_editor_property(name, value)
    return node


def parts(value):
    return value if isinstance(value, tuple) else (value, "")


def link(mat, source, target, pin):
    node, output = parts(source)
    inputs = [str(name) for name in MEL.get_material_expression_input_names(target)]
    # MaterialEditingLibrary uses graph DISPLAY pin names, not C++ member names.
    # Native MaterialGraphNode::GetShortenPinName maps Coordinates->UVs and
    # Input->NAME_None. Resolve against the live node rather than assuming pins.
    if pin not in inputs:
        shortened = {"Coordinates": "UVs", "Input": "None", "Exponent": "Exp"}.get(pin, pin)
        if shortened not in inputs:
            raise RuntimeError("Unknown input {} on {}; live inputs {}".format(pin, target.get_name(), inputs))
        pin = "" if shortened == "None" else shortened
    if not MEL.connect_material_expressions(node, output, target, pin):
        outputs = list(MEL.get_material_expression_output_names(node))
        raise RuntimeError("Cannot connect {} output {} to {} pin {}; live outputs {}".format(
            node.get_name(), output, target.get_name(), pin, outputs))


def prop(mat, source, name):
    node, output = parts(source)
    if not MEL.connect_material_property(node, output, getattr(unreal.MaterialProperty, name)):
        raise RuntimeError("Cannot connect material output " + name)


def scalar(mat, name, value):
    return expr(mat, "ScalarParameter", parameter_name=name, default_value=float(value))


def vector(mat, name, value):
    return expr(mat, "VectorParameter", parameter_name=name, default_value=unreal.LinearColor(*value, 1.0))


def constant(mat, value):
    return expr(mat, "Constant", r=float(value))


def binary(mat, kind, a, b):
    node = expr(mat, kind)
    link(mat, a, node, "A")
    link(mat, b, node, "B")
    return node


def mul(mat, a, b):
    return binary(mat, "Multiply", a, b)


def add(mat, a, b):
    return binary(mat, "Add", a, b)


def unary(mat, kind, source):
    node = expr(mat, kind)
    link(mat, source, node, "Input")
    return node


def lerp(mat, a, b, alpha):
    node = expr(mat, "LinearInterpolate")
    for pin, source in (("A", a), ("B", b), ("Alpha", alpha)):
        link(mat, source, node, pin)
    return node


def channel(mat, source, component):
    node = expr(mat, "ComponentMask", r=component == "R", g=component == "G",
                b=component == "B", a=component == "A")
    link(mat, source, node, "Input")
    return node


def sample(mat, name, uv=None):
    texture = load_textures()[name]
    sampler = "SAMPLERTYPE_NORMAL" if name.endswith("_Normal") else (
        "SAMPLERTYPE_MASKS" if name.endswith(("_ORM", "_Clouds")) else "SAMPLERTYPE_COLOR")
    node = expr(mat, "TextureSampleParameter2D", parameter_name=name, texture=texture,
                sampler_type=getattr(unreal.MaterialSamplerType, sampler))
    if uv is not None:
        link(mat, uv, node, "Coordinates")
    return node


def finish(mat):
    names = set()
    for expression in MEL.get_material_expressions(mat):
        if expression.get_class().get_name() in ("MaterialExpressionVectorParameter",
                "MaterialExpressionScalarParameter", "MaterialExpressionTextureSampleParameter2D"):
            name = str(expression.get_editor_property("parameter_name"))
            if name in names:
                raise RuntimeError("Duplicate material parameter {} in {}".format(name, mat.get_path_name()))
            names.add(name)
    errors = MEL.recompile_material(mat)
    if errors:
        raise RuntimeError("Material shader compile failed for {}: {}".format(
            mat.get_path_name(), "; ".join(str(error) for error in errors)))
    if not EAL.save_asset(mat.get_path_name(), only_if_is_dirty=False):
        raise RuntimeError("Could not save material " + mat.get_path_name())
    log("built " + mat.get_name())


def build_hull():
    mat = make_material("M_PaxHull")
    base = vector(mat, "BaseColor", (1.0, 1.0, 1.0))
    accent = vector(mat, "AccentColor", (0.16, 0.66, 0.95))
    strength = scalar(mat, "AccentStrength", 1.5)
    uv = expr(mat, "TextureCoordinate")
    color = mul(mat, (sample(mat, "T_PaxHull_BaseColor", uv), "RGB"), base)
    orm = sample(mat, "T_PaxHull_ORM", uv)
    vcolor = expr(mat, "VertexColor")
    accent_mask = (vcolor, "R")
    painted = lerp(mat, color, accent, mul(mat, accent_mask, constant(mat, 0.6)))
    emissive = add(mat, mul(mat, mul(mat, accent, accent_mask), strength),
                   mul(mat, color, constant(mat, 0.025)))
    prop(mat, painted, "MP_BASE_COLOR")
    prop(mat, mul(mat, (orm, "B"), scalar(mat, "Metallic", 1.0)), "MP_METALLIC")
    prop(mat, mul(mat, (orm, "G"), scalar(mat, "Roughness", 1.0)), "MP_ROUGHNESS")
    prop(mat, (orm, "R"), "MP_AMBIENT_OCCLUSION")
    prop(mat, (sample(mat, "T_PaxHull_Normal", uv), "RGB"), "MP_NORMAL")
    prop(mat, emissive, "MP_EMISSIVE_COLOR")
    finish(mat)


def build_planet():
    mat = make_material("M_PaxPlanet")
    planet_type = scalar(mat, "PlanetType", 0.0)
    one = constant(mat, 1.0)
    offset = binary(mat, "Subtract", planet_type, one)
    ocean = unary(mat, "Saturate", unary(mat, "OneMinus", unary(mat, "Abs", offset)))
    gas = unary(mat, "Saturate", offset)
    uv = mul(mat, expr(mat, "TextureCoordinate"), scalar(mat, "NoiseScale", 1.0))
    colors = [sample(mat, "T_PaxPlanet_" + kind + "_BaseColor", uv) for kind in ("Rock", "Ocean", "Gas")]
    orms = [sample(mat, "T_PaxPlanet_" + kind + "_ORM", uv) for kind in ("Rock", "Ocean", "Gas")]
    color = lerp(mat, lerp(mat, (colors[0], "RGB"), (colors[1], "RGB"), ocean), (colors[2], "RGB"), gas)
    orm = lerp(mat, lerp(mat, (orms[0], "RGB"), (orms[1], "RGB"), ocean), (orms[2], "RGB"), gas)
    # Preserve existing palette controls as a restrained tint, not a replacement
    # for the authored continents, ocean/land roughness, craters and gas bands.
    tint = lerp(mat, vector(mat, "ColorA", (0.4, 0.3, 0.2)),
                vector(mat, "ColorB", (0.8, 0.7, 0.5)), channel(mat, orm, "G"))
    color = add(mat, mul(mat, color, constant(mat, 0.96)), mul(mat, tint, constant(mat, 0.04)))
    prop(mat, color, "MP_BASE_COLOR")
    prop(mat, channel(mat, orm, "G"), "MP_ROUGHNESS")
    prop(mat, channel(mat, orm, "B"), "MP_METALLIC")
    prop(mat, channel(mat, orm, "R"), "MP_AMBIENT_OCCLUSION")
    prop(mat, mul(mat, color, scalar(mat, "Glow", 0.01)), "MP_EMISSIVE_COLOR")
    if "T_PaxPlanet_Normal" in load_textures():
        prop(mat, (sample(mat, "T_PaxPlanet_Normal", uv), "RGB"), "MP_NORMAL")
    finish(mat)


def build_star():
    mat = make_material("M_PaxStar")
    color = vector(mat, "Color", (1.0, 0.78, 0.42))
    prop(mat, mul(mat, color, scalar(mat, "Intensity", 2.0)), "MP_EMISSIVE_COLOR")
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    finish(mat)


def radial_mask(mat):
    uv = expr(mat, "TextureCoordinate")
    center = expr(mat, "Constant2Vector", r=0.5, g=0.5)
    delta = binary(mat, "Subtract", uv, center)
    radius = expr(mat, "Length")
    link(mat, delta, radius, "Input")
    falloff = unary(mat, "Saturate", unary(mat, "OneMinus", mul(mat, radius, constant(mat, 2.0))))
    return mul(mat, falloff, falloff)


def build_nebula():
    mat = make_material("M_PaxNebula")
    color = vector(mat, "Color", (0.025, 0.06, 0.12))
    density = scalar(mat, "Density", 0.15)
    mask = mul(mat, radial_mask(mat), density)
    prop(mat, mul(mat, color, mask), "MP_EMISSIVE_COLOR")
    prop(mat, mask, "MP_OPACITY")
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    mat.set_editor_property("two_sided", True)
    finish(mat)


def build_route():
    mat = make_material("M_PaxRoute")
    color = vector(mat, "Color", (0.12, 0.45, 0.64))
    speed = scalar(mat, "Speed", 0.6)
    time = mul(mat, expr(mat, "Time"), speed)
    panner = expr(mat, "Panner", speed_x=0.0, speed_y=1.0)
    link(mat, expr(mat, "TextureCoordinate"), panner, "Coordinate")
    link(mat, time, panner, "Time")
    # The RGB color is multiplied by ONE scalar UV component. The old float3 x
    # float2 graph failed shader compilation and silently used DefaultMaterial.
    pattern = unary(mat, "Abs", unary(mat, "Sine", mul(mat, channel(mat, panner, "G"), constant(mat, 12.0))))
    pattern = add(mat, constant(mat, 0.30), mul(mat, pattern, constant(mat, 0.70)))
    prop(mat, mul(mat, color, pattern), "MP_EMISSIVE_COLOR")
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    finish(mat)


def build_atmosphere():
    mat = make_material("M_PaxAtmosphere")
    color = vector(mat, "Color", (0.10, 0.36, 0.75))
    density = scalar(mat, "Density", 0.3)
    fresnel = expr(mat, "Fresnel", exponent=3.0, base_reflect_fraction=0.0)
    mask = mul(mat, fresnel, density)
    prop(mat, mul(mat, color, mask), "MP_EMISSIVE_COLOR")
    prop(mat, mask, "MP_OPACITY")
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    finish(mat)


def build_clouds():
    mat = make_material("M_PaxClouds")
    color = vector(mat, "Color", (0.92, 0.96, 1.0))
    density = scalar(mat, "Density", 0.48)
    panner = expr(mat, "Panner", speed_x=0.008, speed_y=0.0)
    link(mat, expr(mat, "TextureCoordinate"), panner, "Coordinate")
    link(mat, mul(mat, expr(mat, "Time"), scalar(mat, "Speed", 1.0)), panner, "Time")
    if "T_PaxPlanet_Clouds" not in load_textures():
        raise RuntimeError("Cloud mask missing from validated import receipt")
    cloud = sample(mat, "T_PaxPlanet_Clouds", panner)
    prop(mat, color, "MP_BASE_COLOR")
    prop(mat, mul(mat, (cloud, "R"), density), "MP_OPACITY")
    prop(mat, constant(mat, 0.9), "MP_ROUGHNESS")
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
    finish(mat)


def main():
    if not MATERIAL_DIR.startswith("/Game/"):
        raise RuntimeError("Material destination must be under /Game/")
    load_textures()  # Validate required texture inputs before touching any graph.
    ensure_dir(MATERIAL_DIR)
    for builder in (build_hull, build_planet, build_star, build_nebula, build_route,
                    build_atmosphere, build_clouds):
        builder()
    log("SUCCESS: seven masters built in " + MATERIAL_DIR)


if __name__ == "__main__":
    main()
