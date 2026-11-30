"""Import Pax Aeterna's original galactic dust texture and unlit material."""
from pathlib import Path

import unreal


PROJECT = Path(unreal.Paths.project_dir()).resolve()
SOURCE = PROJECT / "Assets/Hologram/GalacticDust.png"
TEXTURES = "/Game/Pax/Textures"
MATERIALS = "/Game/Pax/Materials"
TEXTURE_NAME = "T_PaxGalacticDust"
MATERIAL_NAME = "M_PaxGalacticDust"
tools = unreal.AssetToolsHelpers.get_asset_tools()
assets = unreal.EditorAssetLibrary
graph = unreal.MaterialEditingLibrary


def import_dust():
    texture_path = f"{TEXTURES}/{TEXTURE_NAME}"
    texture = assets.load_asset(texture_path) if assets.does_asset_exist(texture_path) else None
    if texture is None:
        task = unreal.AssetImportTask()
        task.set_editor_property("filename", str(SOURCE))
        task.set_editor_property("destination_path", TEXTURES)
        task.set_editor_property("destination_name", TEXTURE_NAME)
        task.set_editor_property("automated", True)
        task.set_editor_property("replace_existing", False)
        task.set_editor_property("save", True)
        tools.import_asset_tasks([task])
        texture = assets.load_asset(texture_path)
    if not isinstance(texture, unreal.Texture2D):
        raise RuntimeError(f"Texture import failed: {texture_path}")
    texture.set_editor_property("address_x", unreal.TextureAddress.TA_CLAMP)
    texture.set_editor_property("address_y", unreal.TextureAddress.TA_CLAMP)
    if not assets.save_loaded_asset(texture):
        raise RuntimeError(f"Could not save {texture_path}")

    material_path = f"{MATERIALS}/{MATERIAL_NAME}"
    if assets.does_asset_exist(material_path):
        unreal.log(f"Pax galactic dust available: {material_path}")
        return
    mat = tools.create_asset(MATERIAL_NAME, MATERIALS, unreal.Material, unreal.MaterialFactoryNew())
    if mat is None:
        raise RuntimeError(f"Material creation failed: {material_path}")
    mat.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    mat.set_editor_property("two_sided", True)
    sample = graph.create_material_expression(mat, unreal.MaterialExpressionTextureSample, -520, 0)
    sample.set_editor_property("texture", texture)
    exposure = graph.create_material_expression(mat, unreal.MaterialExpressionConstant, -420, 180)
    exposure.set_editor_property("r", 9.0)
    emissive = graph.create_material_expression(mat, unreal.MaterialExpressionMultiply, -160, 0)
    if not (graph.connect_material_expressions(sample, "RGB", emissive, "A")
            and graph.connect_material_expressions(exposure, "", emissive, "B")
            and graph.connect_material_property(emissive, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)):
        raise RuntimeError(f"Material wiring failed: {material_path}")
    graph.recompile_material(mat)
    if not assets.save_loaded_asset(mat):
        raise RuntimeError(f"Could not save {material_path}")
    unreal.log(f"Pax galactic dust available: {material_path}")


import_dust()
