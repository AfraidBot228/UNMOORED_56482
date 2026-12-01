# Кладёт в проект туман из двух наборов Fab (источники и лицензии — в README.md):
#   - «Fog Area» (Light Stefar): материал локального объёмного тумана с шумом — коробка тумана над водой;
#   - «Niagara Examples Pack» (Epic Games): материал карточки туманного банка и его текстуры.
# Копируются только материалы, функции и текстуры, без демо-карт и Blueprint. Пути внутри наборов сохраняются
# (/Game/FogArea, /Game/NiagaraExamples): ассеты ссылаются друг на друга по этим путям.
# Список файлов собран по ссылкам внутри .uasset: других пакетов /Game/ они не требуют.
#
#   python -I Tools\import_fog.py [<папка VaultCache>]

import os
import shutil
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
VAULT = sys.argv[1] if len(sys.argv) > 1 else r"C:\ProgramData\Epic\EpicGamesLauncher\VaultCache"
PACKS = {
    r"FogArea62bf9d5aad6cV1\data\Content": [
        "FogArea/Materials/M_FogArea",
        "FogArea/Materials/Functions/MF_Fog",
        "FogArea/Materials/Functions/MF_Shapes",
        "FogArea/Materials/Base/MI_FogArea_Box",
        "FogArea/Materials/Base/MI_FogArea_Box_DF",
        "FogArea/Materials/Base/MI_FogArea_Box_Shadows",
        "FogArea/Materials/Base/MI_FogArea_Box_Shafts",
        "FogArea/Textures/T_Noise_Shafts",
        "FogArea/Textures/T_Volume_Curl_01",
        "FogArea/Textures/T_Volume_Noises_01",
        "FogArea/Textures/VT_Curl_Low",
        "FogArea/Textures/VT_Noises",
    ],
    r"NiagaraExamplesPack\data\Content": [
        "NiagaraExamples/Materials/MasterMaterials/M_FogBankCard",
    ] + ["NiagaraExamples/FX_Fog/T_FogBank_%sSeed%d_NNOO" % (kind, seed) for kind in ("", "Whisps_") for seed in range(3)],
}

for pack, packages in PACKS.items():
    for package in packages:
        source = os.path.join(VAULT, pack, *package.split("/")) + ".uasset"
        target = os.path.join(ROOT, "Content", *package.split("/")) + ".uasset"
        os.makedirs(os.path.dirname(target), exist_ok=True)
        shutil.copyfile(source, target)
        print("Скопирован " + target)
