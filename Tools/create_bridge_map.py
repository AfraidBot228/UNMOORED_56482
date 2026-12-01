# Создаёт пустую карту Content/Maps/Bridge.umap.
# Карта нужна только как точка входа: рубку целиком строит код (Source/Unmoored/Bridge/BridgeRoom.cpp).
#
# Запуск из корня репозитория (Python-плагин включается только на этот запуск, в проект он не входит):
#   "C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%CD%\Unmoored.uproject" ^
#       -EnablePlugins=PythonScriptPlugin -run=pythonscript -script="%CD%\Tools\create_bridge_map.py"

import unreal

MAP_PATH = "/Game/Maps/Bridge"

world = unreal.EditorLoadingAndSavingUtils.new_blank_map(False)
if not unreal.EditorLoadingAndSavingUtils.save_map(world, MAP_PATH):
    raise RuntimeError("Не удалось сохранить карту " + MAP_PATH)

unreal.log("Карта создана: " + MAP_PATH)
