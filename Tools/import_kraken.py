# Кладёт в проект кракена, существо, щупальце и огромную ладонь (источники и лицензии — в README.md, «Источники»).
#
#   Кракен — набор Kraken (PROTOFACTOR INC, Fab): сетка со скелетом, физический ассет и четыре анимации (покой, ход,
#            два удара). Не берём демо-карту, анимационный Blueprint, смерть и попадание и материалы автора;
#            карты автора (до 8K) уменьшает и кладёт Tools/import_skins.py.
#   Существо — James PS1 (EasySystemsUE, Fab): сетка со скелетом, без текстур — тёмное тело, видны только глаза.
#   Щупальце — Creepy Tentacle (barbodoji, Sketchfab, CC BY 4.0): сетка со скелетом и её анимация (извивается);
#            его карты тоже кладёт Tools/import_skins.py.
#   Ладонь — Rigged Lowpoly Hand (JanoschR по модели scribbletoad, Sketchfab, CC BY 4.0): Blender снимает с неё скелет,
#            в проект идёт простая сетка.
#
# Работает в два приёма, как Tools/import_whisper.py.
#   1. Обычный Python копирует .uasset кракена из кэша Epic Games Launcher в Content\Kraken\ (с теми же путями внутри,
#      что в наборе: ассеты ссылаются друг на друга по ним), распаковывает архивы из Saved\ModelSource\ в
#      Saved\KrakenSource\ и запускает Blender, который делает из ладони FBX без скелета.
#      python -I Tools\import_kraken.py [папка с архивами, по умолчанию Saved\ModelSource]
#   2. Тот же скрипт из движка пересохраняет сетку кракена (в слотах материала остаётся пусто: материал ставит код),
#      импортирует существо, щупальце и ладонь, удаляет созданные импортом материалы и текстуры и пишет в лог
#      (Saved\Logs\Unmoored.log, строки «Kraken:») размеры сеток и длины анимаций — по ним настроены константы
#      в Bridge/KrakenParts.cpp.
#      "C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%CD%\Unmoored.uproject" ^
#          -EnablePlugins=PythonScriptPlugin -run=pythonscript -script="%CD%/Tools/import_kraken.py"
# Материал M_Monster и кожу с картами создаёт Tools/import_skins.py.

import os
import shutil
import subprocess
import sys
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
KRAKEN_SOURCE = r"C:\ProgramData\Epic\EpicGamesLauncher\VaultCache\Kraken\data\Content\Kraken"
MODELS = os.path.join(ROOT, "Saved", "ModelSource")  # сюда кладутся скачанные архивы (в репозиторий не входят)
PREPARED = os.path.join(ROOT, "Saved", "KrakenSource")
BLENDER = r"C:\Program Files\Blender Foundation\Blender 5.2\blender.exe"

KRAKEN_FILES = [
    "Meshes/KRAKEN.uasset",
    "Meshes/KRAKEN_Skeleton.uasset",
    "Meshes/KRAKEN_PhysicsAsset.uasset",
    "Animations/KRAKEN_idle.uasset",
    "Animations/KRAKEN_walk.uasset",
    "Animations/KRAKEN_smashAttack.uasset",
    "Animations/KRAKEN_sweepAttack.uasset",
]
KRAKEN_MESH = "/Game/Kraken/Meshes/KRAKEN"

# Архив, папка распаковки, файл модели внутри, куда в проекте.
ARCHIVES = [
    ("James_PS1/fbx.zip", "Creature", "FBX/Drifter_PS1.fbx", "/Game/Creature"),
    ("Sketchfab_CreepyTentacle/creepy-tentacle.zip", "Tentacle", "source/Tentacles.fbx", "/Game/Sketchfab/Tentacle"),
    ("Sketchfab_RiggedLowpolyHand/rigged_lowpoly_hand.zip", "Hand", "Hand.fbx", "/Game/Sketchfab/Hand"),
]

# Blender: сетка ладони в позе привязки (открытая ладонь), без скелета и вложенных масштабов glTF — в FBX.
HAND_SCRIPT = """
import bpy, sys
source, target = sys.argv[sys.argv.index("--") + 1:]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=source)
mesh = [o for o in bpy.data.objects if o.type == "MESH" and o.data.polygons and o.name.startswith("mesh")][0]
for modifier in list(mesh.modifiers):
    mesh.modifiers.remove(modifier)
bpy.ops.object.select_all(action="DESELECT")
mesh.select_set(True)
bpy.context.view_layer.objects.active = mesh
bpy.ops.object.parent_clear(type="CLEAR_KEEP_TRANSFORM")
for other in [o for o in bpy.data.objects if o != mesh]:
    bpy.data.objects.remove(other)
mesh.vertex_groups.clear()
bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
bpy.ops.export_scene.fbx(filepath=target, use_selection=True, object_types={"MESH"}, add_leaf_bones=False)
"""


def prepare():
    for name in KRAKEN_FILES:
        target = os.path.join(ROOT, "Content", "Kraken", *name.split("/"))
        os.makedirs(os.path.dirname(target), exist_ok=True)
        shutil.copyfile(os.path.join(KRAKEN_SOURCE, *name.split("/")), target)
        print("Скопирован " + target)
    models = sys.argv[1] if len(sys.argv) > 1 else MODELS
    for archive, folder, model, _ in ARCHIVES:
        out = os.path.join(PREPARED, folder)
        shutil.rmtree(out, ignore_errors=True)
        with zipfile.ZipFile(os.path.join(models, *archive.split("/"))) as packed:
            packed.extractall(out, [n for n in packed.namelist() if not n.startswith("__MACOSX")])
    script = os.path.join(PREPARED, "hand_to_fbx.py")
    with open(script, "w", encoding="utf-8") as file:
        file.write(HAND_SCRIPT)
    subprocess.run([BLENDER, "-b", "--factory-startup", "--python", script, "--",
                    os.path.join(PREPARED, "Hand", "scene.gltf"), os.path.join(PREPARED, "Hand", "Hand.fbx")], check=True)
    print("Готово: " + PREPARED)


def import_model(path, destination):
    library = unreal.EditorAssetLibrary
    if library.does_directory_exist(destination):
        library.delete_directory(destination)
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", path)
    task.set_editor_property("destination_path", destination)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    # Материалы и текстуры импорта не нужны: тело тёмное, материал ставит код. Пустые слоты пересохраняются.
    for asset in library.list_assets(destination, recursive=True):
        loaded = library.load_asset(asset)
        if isinstance(loaded, (unreal.MaterialInterface, unreal.Texture)):
            library.delete_asset(asset)
    for asset in library.list_assets(destination, recursive=True):
        loaded = library.load_asset(asset)
        if isinstance(loaded, (unreal.SkeletalMesh, unreal.StaticMesh)):
            bounds = loaded.get_bounds()
            unreal.log("Kraken: %s — центр %s, полуразмер %s" % (asset, bounds.origin, bounds.box_extent))
            library.save_loaded_asset(loaded, False)
        if isinstance(loaded, unreal.AnimSequence):
            unreal.log("Kraken: %s — %.2f с, кости %s" % (asset, loaded.get_play_length(), ", ".join(
                str(bone) for bone in unreal.AnimationLibrary.get_animation_track_names(loaded))))


def setup():
    mesh = unreal.load_asset(KRAKEN_MESH)
    if not unreal.EditorAssetLibrary.save_loaded_asset(mesh, False):  # без only_if_is_dirty: пакет не помечен изменённым
        raise RuntimeError("Не удалось сохранить KRAKEN")
    bounds = mesh.get_bounds()
    unreal.log("Kraken: KRAKEN — слотов %d, центр %s, полуразмер %s" % (len(mesh.get_editor_property("materials")), bounds.origin, bounds.box_extent))
    for name in KRAKEN_FILES:
        if name.startswith("Animations/"):
            anim = unreal.load_asset("/Game/Kraken/" + name[:-len(".uasset")])
            if not unreal.EditorAssetLibrary.save_loaded_asset(anim, False):
                raise RuntimeError("Не удалось сохранить " + name)
            unreal.log("Kraken: %s — %.2f с" % (name, anim.get_play_length()))
    unreal.log("Kraken: кости кракена " + ", ".join(str(b) for b in unreal.AnimationLibrary.get_animation_track_names(
        unreal.load_asset("/Game/Kraken/Animations/KRAKEN_idle"))))
    for _, folder, model, destination in ARCHIVES:
        import_model(os.path.join(PREPARED, folder, *model.split("/")), destination)


try:
    import unreal
except ImportError:
    unreal = None

if unreal:
    setup()
else:
    prepare()
