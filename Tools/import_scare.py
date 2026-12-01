# Кладёт в проект ассеты «страшного вида» из двух наборов Fab (источники и лицензии — в README.md):
#   - «Stylized PostProcess FX Pack – Vol. 1» (LexFount): материалы постобработки Hallucination и Distortion.
#     Hallucination — красный и зелёный каналы кадра плавают в разные стороны: страх, пока монстр подходит и слушает.
#     Distortion — кадр выгибается линзой: нехватка воздуха, пока игрок не дышит (ABridgePawn::ScareFrame,
#     числа — Fear... и BreathDistortion в look.json);
#   - «IES Light Profile Pack» (Construct Games): профиль света Star_Burst — пятно лампы кабины на пульты,
#     потолок и верх стен темнее (ABridgeRoom, путь профиля — LampProfile, доля пятна — LampPoolShare в look.json).
#     Из пятидесяти профилей набора этот — один из самых широких: узкие лучи оставляют пульты в темноте.
# Копируются только эти материалы и профиль, без демо-карт, экземпляров материалов и остальных профилей.
# Пути внутри наборов сохраняются (/Game/PostProcess_FX, /Game/LightProfilePack).
# Список файлов собран по ссылкам внутри .uasset: других пакетов /Game/ они не требуют.
#
# Работает в два приёма.
#   1. Обычный Python копирует файлы из кэша Epic Games Launcher (путь ниже или первым аргументом):
#      python -I Tools\import_scare.py
#   2. Тот же скрипт из движка ставит материалам место в очереди постобработки (Blendable Priority): в наборе оно
#      то же, что у PSX, и порядок между ними движок не обещает. Hallucination идёт раньше обводки приборов и PSX:
#      квадраты PSX ложатся поверх разошедшихся цветов. Distortion идёт после PSX: линза выгибает готовый кадр
#      целиком, и чёткие надписи панелей (маска надписей в PSX) не расходятся со своей маской.
#      Повторный запуск ничего не меняет. Первый шаг затирает это место заново: после него нужен второй.
#      "C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%CD%\Unmoored.uproject" ^
#          -EnablePlugins=PythonScriptPlugin -run=pythonscript -script="%CD%/Tools/import_scare.py"

import os
import shutil
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
VAULT = r"C:\ProgramData\Epic\EpicGamesLauncher\VaultCache"
# Материал набора и его место в очереди постобработки: обводка приборов M_Highlight — −1, M_PSX_Shader — 0, меньшее число идёт раньше.
MATERIALS = {
    "PostProcess_FX/Hallucination/Material/M_PP_Hallucination": -2,
    "PostProcess_FX/Distortion/Material/M_PP_Distortion": 1,
}
PACKS = {
    r"Stylizede85598c12011V1\data\Content": list(MATERIALS),
    r"LightProfilePack\data\Content": [
        "LightProfilePack/Lighting/Profiles/Star_Burst",
    ],
}


def copy():
    vault = sys.argv[1] if len(sys.argv) > 1 else VAULT
    for pack, packages in PACKS.items():
        for package in packages:
            source = os.path.join(vault, pack, *package.split("/")) + ".uasset"
            target = os.path.join(ROOT, "Content", *package.split("/")) + ".uasset"
            os.makedirs(os.path.dirname(target), exist_ok=True)
            shutil.copyfile(source, target)
            print("Скопирован " + target)


def set_priorities():
    for package, priority in MATERIALS.items():
        material = unreal.load_asset("/Game/" + package)
        if material.get_editor_property("blendable_priority") == priority:
            unreal.log("Место в очереди уже задано: " + package)
            continue
        material.set_editor_property("blendable_priority", priority)
        if not unreal.EditorAssetLibrary.save_loaded_asset(material):
            raise RuntimeError("Не удалось сохранить " + package)
        unreal.log("Место в очереди постобработки %d: %s" % (priority, package))


try:
    import unreal
except ImportError:
    unreal = None

if unreal:
    set_priorities()
else:
    copy()
