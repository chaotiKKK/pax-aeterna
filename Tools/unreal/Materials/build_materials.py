"""Task 3 (M7): Master-Materialien fuer Pax Aeterna erzeugen (headless).

Aufruf:
  UnrealEditor-Cmd.exe -Project="F:\\PaxAeterna\\PaxAeterna.uproject" \
      -ExecCmds="py F:\\PaxAeterna\\Tools\\unreal\\Materials\\build_materials.py" \
      -unattended -nosplash -nop4 -nop4 -nullrhi

Erzeugt /Game/Pax/Materials/M_Pax*. Die Assets sind generiert (Quelle = dieses Skript)
und werden committet, damit der Laufzeit-Code sie laden kann.
"""

import unreal

MATERIAL_DIR = "/Game/Pax/Materials"
MEL = unreal.MaterialEditingLibrary
AT = unreal.AssetToolsHelpers.get_asset_tools()
EAL = unreal.EditorAssetLibrary


def log(msg):
    unreal.log("[PaxMaterials] " + str(msg))


def ensure_dir(path):
    if not EAL.does_directory_exist(path):
        EAL.make_directory(path)


def make_material(name):
    """Erzeugt ein neues Material oder liefert das vorhandene."""
    asset_path = "{}/{}".format(MATERIAL_DIR, name)
    if EAL.does_asset_exist(asset_path):
        mat = EAL.load_asset(asset_path)
        log("existing {}".format(name))
        return mat
    mat = AT.create_asset(name, MATERIAL_DIR, unreal.Material, unreal.MaterialFactoryNew())
    if mat is None:
        log("FAILED to create {}".format(name))
    return mat


def expr(mat, cls, x, y):
    node = MEL.create_material_expression(mat, cls, x, y)
    if node is None:
        log("FAILED expression {} in {}".format(cls, mat.get_name()))
    return node


def vparam(mat, name, value, x, y):
    node = expr(mat, unreal.MaterialExpressionVectorParameter, x, y)
    if node:
        node.set_editor_property("parameter_name", name)
        node.set_editor_property("default_value", value)
    return node


def sparam(mat, name, value, x, y):
    node = expr(mat, unreal.MaterialExpressionScalarParameter, x, y)
    if node:
        node.set_editor_property("parameter_name", name)
        node.set_editor_property("default_value", value)
    return node


def const3(mat, r, g, b, x, y):
    node = expr(mat, unreal.MaterialExpressionConstant3Vector, x, y)
    if node:
        node.set_editor_property("constant", unreal.LinearColor(r, g, b, 1.0))
    return node


def connect(mat, a, a_out, b, b_in):
    if a is None or b is None:
        return
    MEL.connect_material_expressions(a, a_out, b, b_in)


def to_prop(mat, a, a_out, prop):
    if a is None:
        return
    MEL.connect_material_property(a, a_out, prop)


def finish(mat):
    MEL.recompile_material(mat)
    EAL.save_asset(mat.get_path_name(), only_if_is_dirty=False)


def build_hull():
    mat = make_material("M_PaxHull")
    if mat is None:
        return
    base = vparam(mat, "BaseColor", unreal.LinearColor(0.60, 0.62, 0.66, 1.0), -900, -300)
    accent = vparam(mat, "AccentColor", unreal.LinearColor(0.21, 0.78, 1.0, 1.0), -900, -500)
    metallic = sparam(mat, "Metallic", 0.85, -900, -700)
    rough = sparam(mat, "Roughness", 0.35, -900, -850)

    vcol = expr(mat, unreal.MaterialExpressionVertexColor, -900, 300)
    accent_mask = expr(mat, unreal.MaterialExpressionMultiply, -600, 300)
    connect(mat, vcol, "R", accent_mask, "A")
    connect(mat, accent, "", accent_mask, "B")

    noise = expr(mat, unreal.MaterialExpressionNoise, -900, 500)
    noise.set_editor_property("scale", 6.0)
    noise.set_editor_property("noise_function", unreal.NoiseFunction.NOISEFUNCTION_SIMPLEX_TEX)

    to_prop(mat, base, "", unreal.MaterialProperty.MP_BASE_COLOR)
    to_prop(mat, metallic, "", unreal.MaterialProperty.MP_METALLIC)
    to_prop(mat, rough, "", unreal.MaterialProperty.MP_ROUGHNESS)
    to_prop(mat, accent_mask, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    finish(mat)
    log("built M_PaxHull")


def build_planet():
    mat = make_material("M_PaxPlanet")
    if mat is None:
        return
    color_a = vparam(mat, "ColorA", unreal.LinearColor(0.35, 0.28, 0.22, 1.0), -1100, -300)
    color_b = vparam(mat, "ColorB", unreal.LinearColor(0.72, 0.78, 0.82, 1.0), -1100, -450)
    noise_scale = sparam(mat, "NoiseScale", 3.0, -1100, -600)
    glow = sparam(mat, "Glow", 0.15, -1100, -750)

    noise = expr(mat, unreal.MaterialExpressionNoise, -1100, 300)
    noise.set_editor_property("scale", 3.0)
    noise.set_editor_property("noise_function", unreal.NoiseFunction.NOISEFUNCTION_SIMPLEX_TEX)

    lerp = expr(mat, unreal.MaterialExpressionLinearInterpolate, -600, -300)
    connect(mat, noise, "Value", lerp, "Alpha")
    connect(mat, color_a, "", lerp, "A")
    connect(mat, color_b, "", lerp, "B")

    emit = expr(mat, unreal.MaterialExpressionMultiply, -350, 300)
    connect(mat, color_b, "", emit, "A")
    connect(mat, glow, "", emit, "B")

    to_prop(mat, lerp, "", unreal.MaterialProperty.MP_BASE_COLOR)
    to_prop(mat, emit, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    finish(mat)
    log("built M_PaxPlanet")


def build_star():
    mat = make_material("M_PaxStar")
    if mat is None:
        return
    color = vparam(mat, "Color", unreal.LinearColor(1.0, 0.82, 0.55, 1.0), -900, -300)
    intensity = sparam(mat, "Intensity", 8.0, -900, -450)
    mul = expr(mat, unreal.MaterialExpressionMultiply, -500, -300)
    connect(mat, color, "", mul, "A")
    connect(mat, intensity, "", mul, "B")
    to_prop(mat, mul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    finish(mat)
    log("built M_PaxStar")


def build_nebula():
    mat = make_material("M_PaxNebula")
    if mat is None:
        return
    color = vparam(mat, "Color", unreal.LinearColor(0.07, 0.23, 0.29, 1.0), -900, -300)
    density = sparam(mat, "Density", 0.6, -900, -450)
    noise = expr(mat, unreal.MaterialExpressionNoise, -900, 300)
    noise.set_editor_property("scale", 1.5)
    mul = expr(mat, unreal.MaterialExpressionMultiply, -500, 0)
    connect(mat, color, "", mul, "A")
    connect(mat, noise, "Value", mul, "B")
    mul2 = expr(mat, unreal.MaterialExpressionMultiply, -300, 0)
    connect(mat, mul, "", mul2, "A")
    connect(mat, density, "", mul2, "B")
    to_prop(mat, mul2, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
    finish(mat)
    log("built M_PaxNebula")


def build_route():
    mat = make_material("M_PaxRoute")
    if mat is None:
        return
    color = vparam(mat, "Color", unreal.LinearColor(0.21, 0.78, 1.0, 1.0), -900, -300)
    speed = sparam(mat, "Speed", 0.6, -900, -450)
    tex = expr(mat, unreal.MaterialExpressionTextureCoordinate, -1100, 300)
    panner = expr(mat, unreal.MaterialExpressionPanner, -900, 300)
    panner.set_editor_property("speed_x", 0.0)
    panner.set_editor_property("speed_y", 0.6)
    connect(mat, tex, "", panner, "Coordinate")
    mul = expr(mat, unreal.MaterialExpressionMultiply, -500, 0)
    connect(mat, color, "", mul, "A")
    connect(mat, panner, "", mul, "B")
    to_prop(mat, mul, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    finish(mat)
    log("built M_PaxRoute")


def main():
    ensure_dir(MATERIAL_DIR)
    build_hull()
    build_planet()
    build_star()
    build_nebula()
    build_route()
    log("done")


main()