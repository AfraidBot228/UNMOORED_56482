# Кладёт в проект материал постобработки из набора «PSX - Pro Shader Material» (автор Mind Rapture, Fab;
# источник и лицензия — в README.md) и добавляет в него маску надписей.
#
# Что делает материал набора: это постобработка после тонмаппинга, то есть он работает с готовым кадром.
#   - Пикселизация: кадр читается крупными квадратами. Сколько квадратов — разрешение экрана, умноженное на
#     1 - 0.95 * Pixelation% (параметр от 0 до 1). Квадрат берёт цвет своего левого верхнего угла.
#   - Меньше оттенков: каждый канал цвета округляется вниз до Quantization уровней — floor(цвет * Quantization) / Quantization.
# Дрожания вершин, аффинных текстур и дизеринга в наборе нет.
#
# Маска надписей — наше добавление: где на кадре надпись на панели, квадраты не укрупняются, текст остаётся чётким.
# Надпись отмечена в трафарете (Custom Stencil) невидимой карточкой — её ставит UPanelText (Bridge/PanelText.cpp).
# Меньше оттенков становится и там: на краю надписи цвет не прыгает.
#
# Работает в два приёма.
#   1. Обычный Python копирует из папки набора (кэш Epic Games Launcher, путь ниже или первым аргументом) только
#      материал Materials/Base/M_PSX_Shader в Content\MR_PSX_Shader\. Демо-карты и экземпляр материала игре не нужны.
#      python -I Tools\import_psx_shader.py
#   2. Тот же скрипт из движка добавляет в материал маску надписей. Повторный запуск ничего не меняет.
#      "C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%CD%\Unmoored.uproject" ^
#          -EnablePlugins=PythonScriptPlugin -run=pythonscript -script="%CD%/Tools/import_psx_shader.py"

import os
import shutil
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SOURCE = r"C:\ProgramData\Epic\EpicGamesLauncher\VaultCache\PSXProSh1c9531025cd0V1\data\Content\MR_PSX_Shader"
MATERIAL = "Materials/Base/M_PSX_Shader.uasset"
TEXT_STENCIL = 1  # то же число, что TextStencil в Bridge/PanelText.cpp


def copy():
    source = sys.argv[1] if len(sys.argv) > 1 else SOURCE
    target = os.path.join(ROOT, "Content", "MR_PSX_Shader", *MATERIAL.split("/"))
    os.makedirs(os.path.dirname(target), exist_ok=True)
    shutil.copyfile(os.path.join(source, *MATERIAL.split("/")), target)
    print("Скопирован " + target)


def add_text_mask():
    lib = unreal.MaterialEditingLibrary
    material = unreal.load_asset("/Game/MR_PSX_Shader/Materials/Base/M_PSX_Shader")

    # Граф набора: выход ← деление ← округление ← умножение на Quantization ← кадр (PostProcessInput0) ← переключатель
    # Pixelation, у которого «да» — координата угла квадрата, «нет» — координата самой точки.
    node = lib.get_material_property_input_node(material, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    while not isinstance(node, unreal.MaterialExpressionStaticSwitchParameter):
        inputs = [item for item in lib.get_inputs_for_material_expression(material, node) if item]
        scene = [item for item in inputs if isinstance(item, unreal.MaterialExpressionSceneTexture)]
        node = lib.get_inputs_for_material_expression(material, scene[0])[0] if scene else inputs[0]
    switch = node
    square, point = lib.get_inputs_for_material_expression(material, switch)[:2]
    if isinstance(square, unreal.MaterialExpressionLinearInterpolate):
        unreal.log("Маска надписей уже есть: материал не изменён")
        return

    def scene_texture(texture_id):
        result = lib.create_material_expression(material, unreal.MaterialExpressionSceneTexture, -1400, 0)
        result.set_editor_property("scene_texture_id", texture_id)
        return result

    # Надпись видна, если в трафарете её число и её карточка не закрыта ничем ближе (глубина карточки не дальше кадра).
    mask = lib.create_material_expression(material, unreal.MaterialExpressionCustom, -1200, 0)
    mask.set_editor_property("description", "TextMask")
    mask.set_editor_property("output_type", unreal.CustomMaterialOutputType.CMOT_FLOAT1)
    mask.set_editor_property("code", "return (abs(Stencil.r - %d) < 0.5 && CustomDepth.r < SceneDepth.r + 5) ? 1 : 0;" % TEXT_STENCIL)
    pins = []
    for name in ("Stencil", "CustomDepth", "SceneDepth"):
        pin = unreal.CustomInput()
        pin.set_editor_property("input_name", name)
        pins.append(pin)
    mask.set_editor_property("inputs", pins)
    for name, texture_id in (("Stencil", unreal.SceneTextureId.PPI_CUSTOM_STENCIL),
                             ("CustomDepth", unreal.SceneTextureId.PPI_CUSTOM_DEPTH),
                             ("SceneDepth", unreal.SceneTextureId.PPI_SCENE_DEPTH)):
        if not lib.connect_material_expressions(scene_texture(texture_id), "", mask, name):
            raise RuntimeError("Не удалось подключить " + name)

    # На надписи — координата самой точки, вне надписи — угол квадрата, как в наборе.
    choose = lib.create_material_expression(material, unreal.MaterialExpressionLinearInterpolate, -1000, 0)
    ok = lib.connect_material_expressions(square, "", choose, "A")
    ok &= lib.connect_material_expressions(point, "", choose, "B")
    ok &= lib.connect_material_expressions(mask, "", choose, "Alpha")
    ok &= lib.connect_material_expressions(choose, "", switch, "True")
    if not ok:
        raise RuntimeError("Не удалось вставить маску надписей")
    lib.recompile_material(material)
    if not unreal.EditorAssetLibrary.save_loaded_asset(material):
        raise RuntimeError("Не удалось сохранить материал")
    unreal.log("Маска надписей добавлена в M_PSX_Shader")


try:
    import unreal
except ImportError:
    unreal = None

if unreal:
    add_text_mask()
else:
    copy()
