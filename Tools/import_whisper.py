# Кладёт в проект монстра Whisper (автор Leks, Fab; источник и лицензия — в README.md).
#
# Из набора берём сетку со скелетом и физическим ассетом и анимации покоя и ходьбы. Не берём демо-карту, анимации
# атаки, удара и смерти (рейтинг 12+), бег и шаги вбок и материал автора. Карты автора (4096x4096) уменьшает
# и кладёт Tools/import_skins.py: он же собирает материал тела и глаза.
#
# Работает в два приёма.
#   1. Обычный Python копирует нужные .uasset из папки набора (кэш Epic Games Launcher, путь ниже или первым аргументом)
#      в Content\Whisper\ — с теми же путями внутри, что в наборе: ассеты ссылаются друг на друга по ним.
#      python -I Tools\import_whisper.py
#   2. Тот же скрипт из движка пересохраняет сетку: материал автора не скопирован, и в слоте сетки остаётся пусто,
#      без ссылки на чужой файл (материал ставит код, Bridge/MonsterBody.cpp).
#      Печатает в лог (Saved\Logs\Unmoored.log, строки «Whisper:») размеры сетки, кости и длины анимаций —
#      по ним настроены константы в Bridge/MonsterBody.cpp.
#      "C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%CD%\Unmoored.uproject" ^
#          -EnablePlugins=PythonScriptPlugin -run=pythonscript -script="%CD%/Tools/import_whisper.py"

import os
import shutil
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SOURCE = r"C:\ProgramData\Epic\EpicGamesLauncher\VaultCache\Whisperfe9aed4d434bV2\data\Content\Whisper"
FILES = [
    "Base_Mesh/SK_Whisper.uasset",
    "Base_Mesh/SKEL_Whisper_Skeleton.uasset",
    "Base_Mesh/Phy_Whisper_PhysicsAsset.uasset",
    "Animations/Anim_Whisper_Idle1.uasset",
    "Animations/Anim_Whisper_Idle2.uasset",
    "Animations/Anim_Whisper_Idle3.uasset",
    "Animations/Anim_Whisper_Idle4.uasset",
    "Animations/Anim_Whisper_Walk1.uasset",
    "Animations/Anim_Whisper_Walk_Back.uasset",
]
MESH = "/Game/Whisper/Base_Mesh/SK_Whisper"


def copy():
    source = sys.argv[1] if len(sys.argv) > 1 else SOURCE
    for name in FILES:
        target = os.path.join(ROOT, "Content", "Whisper", *name.split("/"))
        os.makedirs(os.path.dirname(target), exist_ok=True)
        shutil.copyfile(os.path.join(source, *name.split("/")), target)
        print("Скопирован " + target)


def setup_mesh():
    mesh = unreal.load_asset(MESH)
    if not unreal.EditorAssetLibrary.save_loaded_asset(mesh, False):  # без only_if_is_dirty: пакет не помечен изменённым
        raise RuntimeError("Не удалось сохранить SK_Whisper")
    slots = mesh.get_editor_property("materials")

    bounds = mesh.get_bounds()
    unreal.log("Whisper: слотов материала %d, границы: центр %s, полуразмер %s" % (len(slots), bounds.origin, bounds.box_extent))
    for name in FILES:
        if not name.startswith("Animations/"):
            continue
        path = "/Game/Whisper/" + name[:-len(".uasset")]
        anim = unreal.load_asset(path)
        length = anim.get_play_length()
        tracks = unreal.AnimationLibrary.get_animation_track_names(anim)
        # Сдвиг корня и таза за клип: по нему видно, идёт ли ходьба на месте и с какой скоростью.
        moves = []
        for bone in tracks[:3]:
            start = unreal.AnimationLibrary.get_bone_pose_for_time(anim, bone, 0.0, False)
            end = unreal.AnimationLibrary.get_bone_pose_for_time(anim, bone, length, False)
            moves.append("%s %s" % (bone, end.translation - start.translation))
        unreal.log("Whisper: %s — %.2f с; %s" % (path, length, "; ".join(moves)))
    unreal.log("Whisper: кости " + ", ".join(str(bone) for bone in unreal.AnimationLibrary.get_animation_track_names(
        unreal.load_asset("/Game/Whisper/Animations/Anim_Whisper_Idle1"))))


try:
    import unreal
except ImportError:
    unreal = None

if unreal:
    setup_mesh()
else:
    copy()
