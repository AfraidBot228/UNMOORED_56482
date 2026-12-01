# Готовит и кладёт в проект поверхности Quixel Megascans, скачанные с Fab (источники и лицензия — в README.md).
#
# Работает в два приёма, как Tools/create_surface_textures.py.
#   1. Обычный Python с библиотекой Pillow читает распакованные архивы из Saved\FabSource\<имя архива>\,
#      уменьшает карты до нужного размера и пишет PNG в Saved\FabPrepared\<поверхность>\:
#        <скан>_<размер>_BaseColor — цвет;
#        <скан>_<размер>_Normal    — нормали;
#        <скан>_<размер>_ORM       — три серые карты скана в одной картинке: красный канал — затенение в щелях (AO),
#                                    зелёный — шероховатость, синий — металл. Одна картинка вместо трёх: меньше файлов и памяти;
#        <скан>_<размер>_Mask      — царапины (только у Densely Scratched Metal);
#        <скан>_<скан>_<размер>_Stains — грязь и соль для стёкол окон из двух сканов Window Stains: красный канал — потёки,
#                                    зелёный — кольца высохших брызг (0 — чистое стекло, 255 — густое пятно).
#      python -I Tools\import_fab_surfaces.py
#   2. Тот же скрипт, запущенный из движка, импортирует эти PNG в Content\Fab\Megascans\<поверхность>\ и выставляет
#      каждой карте её сжатие: цвет — sRGB, нормали — карта нормалей, остальное — линейные маски.
#      "C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%CD%\Unmoored.uproject" ^
#          -EnablePlugins=PythonScriptPlugin -run=pythonscript -script="%CD%/Tools/import_fab_surfaces.py"
# Идентификатор скана (xeutbhl и т. п.) остаётся в имени файла, чтобы источник узнавался.

import glob
import os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SOURCE = os.path.join(ROOT, "Saved", "FabSource")
PREPARED = os.path.join(ROOT, "Saved", "FabPrepared")
ASSET_FOLDER = "/Game/Fab/Megascans"

# Папка архива, папка в Content, идентификатор скана, размер цвета и масок, размер нормалей.
# 2K — у краски: она на стенах и пультах, вплотную к игроку. Остальное в кадре мелко или далеко, ему хватает 1K.
SURFACES = [
    ("industrial_metals_panel_metal_green_07_xeutbhl_2k", "Painted_Metal_Sheet", "xeutbhl", 2048, 1024),
    ("metal_tread_plate_ukukfgmew_2k", "Metal_Tread_Plate", "ukukfgmew", 1024, 1024),
    ("wooden_panel_uczmfebg_2k", "Wooden_Panel", "uczmfebg", 1024, 1024),
    ("rusty_metal_sheet_tdljebpl_2k", "Rusty_Metal_Sheet", "tdljebpl", 1024, 1024),
]
SCRATCHES = ("densely_scratched_metal_slnoebac_8k", "Densely_Scratched_Metal", "slnoebac", 2048)
# Стёкла окон: потёки и кольца высохших брызг — по скану (папка архива и идентификатор), обе карты в одной картинке.
STAINS = (("window_stains_tjrjdgoc_8k", "tjrjdgoc"), ("window_stains_tjzndjzc_8k", "tjzndjzc"), "Window_Stains", 1024)


def prepare():
    from PIL import Image

    def load(folder, name, size, mode):
        # Карта скана по её названию. Нет такой карты (у краски и дерева нет Metalness) — None.
        found = glob.glob(os.path.join(SOURCE, folder, "*_2K_" + name + ".jpg"))
        if not found:
            return None
        image = Image.open(found[0]).convert(mode)
        return image.resize((size, size * image.height // image.width), Image.LANCZOS)

    def save(image, folder, scan, size, kind):
        os.makedirs(os.path.join(PREPARED, folder), exist_ok=True)
        path = os.path.join(PREPARED, folder, "%s_%dK_%s.png" % (scan, size // 1024, kind))
        image.save(path)
        print("Готово: " + path)

    for archive, folder, scan, size, normal_size in SURFACES:
        color = load(archive, "Basecolor", size, "RGB") or load(archive, "BaseColor", size, "RGB")
        save(color, folder, scan, size, "BaseColor")
        save(load(archive, "Normal", normal_size, "RGB"), folder, scan, normal_size, "Normal")
        occlusion = load(archive, "AO", size, "L")
        roughness = load(archive, "Roughness", size, "L")
        metal = load(archive, "Metalness", size, "L") or Image.new("L", roughness.size, 0)
        save(Image.merge("RGB", (occlusion, roughness, metal)), folder, scan, size, "ORM")

    archive, folder, scan, size = SCRATCHES
    save(load(archive, "Mask", size, "RGB"), folder, scan, size, "Mask")

    def stain(archive, size):
        # У Window Stains есть только шероховатость: чистое стекло на ней — ровный серый фон, пятно светлее.
        # Фон (средняя по счёту яркость картинки) вычитается, остаток растягивается так, что почти самое яркое — 255.
        image = load(archive, "Roughness", size, "L")
        total = image.width * image.height
        seen = background = top = 0
        for level, count in enumerate(image.histogram()):
            seen += count
            if seen < total * 0.5:
                background = level + 1   # половина точек темнее — это фон
            if seen < total * 0.995:
                top = level + 1          # светлее — только самые яркие пятна
        return image.point(lambda value: max(0, min(255, (value - background) * 255 // max(top - background, 1))))

    (streaks, streaks_scan), (rings, rings_scan), folder, size = STAINS
    blank = Image.new("L", (size, size), 0)
    save(Image.merge("RGB", (stain(streaks, size), stain(rings, size), blank)), folder, streaks_scan + "_" + rings_scan, size, "Stains")


def import_prepared():
    paths = sorted(glob.glob(os.path.join(PREPARED, "*", "*.png")))
    if not paths:
        raise RuntimeError("Нет подготовленных карт в " + PREPARED + ": сначала запустите скрипт обычным Python")
    tasks = []
    for path in paths:
        task = unreal.AssetImportTask()
        task.set_editor_property("filename", path)
        task.set_editor_property("destination_path", ASSET_FOLDER + "/" + os.path.basename(os.path.dirname(path)))
        task.set_editor_property("automated", True)
        task.set_editor_property("replace_existing", True)
        task.set_editor_property("save", True)
        tasks.append(task)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)

    for path in paths:
        name = os.path.splitext(os.path.basename(path))[0]
        asset = ASSET_FOLDER + "/" + os.path.basename(os.path.dirname(path)) + "/" + name
        texture = unreal.load_asset(asset)
        if not texture:
            raise RuntimeError("Карта не попала в проект: " + asset)
        if name.endswith("_Normal"):
            texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
            texture.set_editor_property("srgb", False)
        elif not name.endswith("_BaseColor"):
            texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
            texture.set_editor_property("srgb", False)
        unreal.EditorAssetLibrary.save_loaded_asset(texture)
        unreal.log("Карта в проекте: " + asset)


try:
    import unreal
except ImportError:
    unreal = None

if unreal:
    import_prepared()
else:
    prepare()
