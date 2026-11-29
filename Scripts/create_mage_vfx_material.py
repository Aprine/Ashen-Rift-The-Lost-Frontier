"""Build the translucent material used by the Mage's native runtime meshes."""
import unreal

directory = "/Game/AshenRift/Materials"
name = "M_ARMageVFX"
assets = unreal.EditorAssetLibrary
edit = unreal.MaterialEditingLibrary
path = directory + "/" + name
tools = unreal.AssetToolsHelpers.get_asset_tools()
material = assets.load_asset(path) if assets.does_asset_exist(path) else tools.create_asset(
    name, directory, unreal.Material, unreal.MaterialFactoryNew())
assert material
material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
material.set_editor_property("two_sided", True)
energy = edit.get_material_property_input_node(material, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
if not energy:
    vertex = edit.create_material_expression(material, unreal.MaterialExpressionVertexColor, -440, 40)
    energy = edit.create_material_expression(material, unreal.MaterialExpressionMultiply, -180, -30)
    assert edit.connect_material_expressions(vertex, "", energy, "A")
    assert edit.connect_material_property(energy, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    assert edit.connect_material_property(vertex, "A", unreal.MaterialProperty.MP_OPACITY)
assert isinstance(energy, unreal.MaterialExpressionMultiply)
energy.set_editor_property("const_b", 1.65)
edit.recompile_material(material)
assert assets.save_loaded_asset(material, only_if_is_dirty=False)
unreal.log("ASHEN_MAGE_VFX_MATERIAL_READY")
