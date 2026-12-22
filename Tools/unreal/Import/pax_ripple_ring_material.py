"""Author an ISM-safe hollow pressure front with a transparent sprite margin.

The bell is centred at UV radius .40 with half width .022, so its entire tail
fits inside the quad. A 100 cm plane needs scale radius_cm/40. Instance channels
0..2 carry RGB, channel 3 carries the individual lifetime fade. The authored
asset keeps its identity and references when the graph is rebuilt.
"""
import unreal

EDITOR = unreal.EditorAssetLibrary
MAT = unreal.MaterialEditingLibrary
FOLDER = "/Game/Pax/VFX"
NAME = "M_PaxRippleRing"
PATH = FOLDER + "/" + NAME + "." + NAME


def node(material, kind, **fields):
    expression = MAT.create_material_expression(
        material, getattr(unreal, "MaterialExpression" + kind), 0, 0)
    for key, value in fields.items():
        expression.set_editor_property(key, value)
    return expression


def expr(source, target, port="", output=""):
    if not MAT.connect_material_expressions(source, output, target, port):
        raise RuntimeError("could not connect material node " + port)


# Rebuild the graph without stacking nodes or replacing the asset identity.
material = unreal.load_asset(PATH)
if material is None:
    material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(
        NAME, FOLDER, unreal.Material, unreal.MaterialFactoryNew())
else:
    MAT.delete_all_material_expressions(material)

material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_ADDITIVE)
material.set_editor_property("two_sided", True)
material.set_editor_property("used_with_instanced_static_meshes", True)
material.set_editor_property("used_with_niagara_sprites", True)

uv = node(material, "TextureCoordinate")
centre = node(material, "Constant2Vector", r=0.5, g=0.5)
distance = node(material, "Distance")
expr(uv, distance, "A")
expr(centre, distance, "B")
# The complete bell reaches zero before the sprite border in every direction.
FRONT_RADIUS_UV = 0.40
# A thinner band reads as a crisp shock front instead of a thick painted donut.
BAND_HALF_WIDTH_UV = 0.022
radius = node(material, "ScalarParameter", parameter_name="FrontRadiusUV", default_value=FRONT_RADIUS_UV)
width = node(material, "ScalarParameter", parameter_name="BandHalfWidthUV", default_value=BAND_HALF_WIDTH_UV)
offset = node(material, "Subtract")
expr(distance, offset, "A")
expr(radius, offset, "B")
absolute = node(material, "Abs")
expr(offset, absolute)
normalised = node(material, "Divide")
expr(absolute, normalised, "A")
expr(width, normalised, "B")
squared = node(material, "Multiply")
expr(normalised, squared, "A")
expr(normalised, squared, "B")
falloff = node(material, "OneMinus")
expr(squared, falloff)
soft = node(material, "Saturate")
expr(falloff, soft)
# Square the linear shoulder: zero slope at the peak and at both edges, which is
# what turns the band into a soft radial gradient instead of a drawn line.
bell = node(material, "Multiply")
expr(soft, bell, "A")
expr(soft, bell, "B")
intensity = node(material, "ScalarParameter", parameter_name="FrontGain", default_value=1.35)
gain = node(material, "Multiply")
expr(bell, gain, "A")
expr(intensity, gain, "B")
colour = node(material, "Multiply")
expr(gain, colour, "A")
# Cool cyan: the shock front is a pressure wave, and the cool hue keeps it
# separable from the warm burst core in the same frame.
# An exposed global colour retains the authored cyan fallback. Both runtime
# components use a neutral global tint and supply the individual instance RGB.
tint = node(material, "VectorParameter", parameter_name="Color",
            default_value=unreal.LinearColor(0.42, 0.78, 1.0, 1.0))
# Per-instance colour: one component can carry a front per empire, each in the
# shield colour of the ship it belongs to, or the shield impact's weapon family.
instance_tint = node(material, "PerInstanceCustomData3Vector", data_index=0,
                     const_default_value=unreal.LinearColor(1.0, 1.0, 1.0, 1.0))
instance_colour = node(material, "Multiply")
expr(tint, instance_colour, "A")
expr(instance_tint, instance_colour, "B")
expr(instance_colour, colour, "B")
fade = node(material, "PerInstanceCustomData", data_index=3, const_default_value=1.0)
faded_colour = node(material, "Multiply")
expr(colour, faded_colour, "A")
expr(fade, faded_colour, "B")
if not MAT.connect_material_property(faded_colour, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR):
    raise RuntimeError("missing emissive link")
if not MAT.connect_material_property(soft, "", unreal.MaterialProperty.MP_OPACITY):
    raise RuntimeError("missing opacity link")

MAT.recompile_material(material)
# Provenance tag: the reset script collects generated campaign assets by this tag
# instead of a name list, so a new generated material cannot be left behind.
EDITOR.set_metadata_tag(material, "PaxCampaignSource", "campaign-ripple-ring-v4")
EDITOR.save_loaded_asset(material)
unreal.log("PAXRING2 material {}".format(PATH))
unreal.log("PAXRING2 band_uv {}".format(BAND_HALF_WIDTH_UV))
unreal.log("PAXRING2 ism {}".format(
    material.get_editor_property("used_with_instanced_static_meshes")))
unreal.log("PAXRING2 instance_tint {}".format(instance_tint.get_editor_property("data_index")))
