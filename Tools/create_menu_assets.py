# Рисует то, что нужно главному меню и меню паузы, и кладёт в проект.
#
#   T_ChartMarks — знаки морской карты для воды в главном меню (материал M_Ocean, параметр Marks): цифры глубин
#                  0–9 курсивом Old Standard (тот же шрифт, что у картушки экрана курса) и роза ветров. Белое по
#                  чёрному, один канал. Где что лежит на картинке — числа MARKS ниже, те же — в CHART
#                  в Tools/create_materials.py.
#   coin.txt     — монетка команды для ЖК прибора паузы (Menu/PauseDevice): две стороны одна под другой, каждая —
#                  COIN x COIN точек, строка на ряд, «#» — точка горит. Нарисована в точках самого ЖК: толстый обод
#                  и крупные знаки с эмблемы YARMAK TEAM — монограмма YT на лице, корона над ромбом на обороте.
#                  (Эмблема, уменьшенная до 64 точек, на ЖК превращалась в кляксу.)
#
# Запуск в два приёма, из корня репозитория.
# 1. Обычным Python с Pillow — рисует Saved\MenuTextures\T_ChartMarks.png и Content\Data\coin.txt:
#      python -I Tools\create_menu_assets.py
# 2. Из движка — кладёт картинку в Content/Surfaces (Python-плагин включается только на этот запуск):
#      "C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%CD%\Unmoored.uproject" ^
#          -EnablePlugins=PythonScriptPlugin -run=pythonscript -script="%CD%\Tools\create_menu_assets.py"
# После шага 2 — Tools/create_materials.py: материалу моря нужна эта картинка.

import os
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PNG_FOLDER = os.path.join(ROOT, "Saved", "MenuTextures")
MARKS_PNG = os.path.join(PNG_FOLDER, "T_ChartMarks.png")
COIN_TXT = os.path.join(ROOT, "Content", "Data", "coin.txt")
FONT = os.path.join(ROOT, "Content", "Data", "Fonts", "OldStandard-Italic.ttf")
ASSET_FOLDER = "/Game/Surfaces"

# Картинка знаков: сторона, клетка цифры (десять в ряд от левого верхнего угла), роза ветров — квадрат под цифрами.
MARKS = 1024
DIGIT = (96, 160)
ROSE_CORNER = (0, 256)
ROSE = 512
COIN = 31  # сторона монетки в точках ЖК


def draw_marks():
    from PIL import Image, ImageDraw, ImageFont
    import math

    image = Image.new("L", (MARKS, MARKS), 0)
    draw = ImageDraw.Draw(image)

    # Цифры: по середине своей клетки, с полями — соседняя клетка не задевается и при сглаживании.
    font = ImageFont.truetype(FONT, 132)
    for digit in range(10):
        box = draw.textbbox((0, 0), str(digit), font=font)
        x = digit * DIGIT[0] + (DIGIT[0] - (box[2] - box[0])) / 2 - box[0]
        y = (DIGIT[1] - (box[3] - box[1])) / 2 - box[1]
        draw.text((x, y), str(digit), font=font, fill=255)

    # Роза ветров: два кольца с делениями, восемь лучей — четыре длинных (страны света) и четыре коротких; у луча
    # одна половина залита, другая — контуром, как на старых картах; над северным лучом — стрелка-лилия.
    cx, cy = ROSE_CORNER[0] + ROSE / 2, ROSE_CORNER[1] + ROSE / 2
    outer = ROSE / 2 - 14

    def at(angle, radius):
        # Угол от севера по часовой стрелке; север — вверх картинки.
        return (cx + radius * math.sin(math.radians(angle)), cy - radius * math.cos(math.radians(angle)))

    for radius, width in ((outer, 3), (outer - 26, 2), (outer * 0.42, 2)):
        draw.ellipse((cx - radius, cy - radius, cx + radius, cy + radius), outline=255, width=width)
    for tick in range(0, 360, 5):
        length = 26 if tick % 30 == 0 else (16 if tick % 10 == 0 else 9)
        draw.line((at(tick, outer), at(tick, outer - length)), fill=255, width=3 if tick % 30 == 0 else 2)
    for ray in range(8):
        angle = ray * 45
        reach = (outer - 34) if ray % 2 == 0 else (outer - 34) * 0.62
        waist = 26 if ray % 2 == 0 else 18
        tip, left, right = at(angle, reach), at(angle - 90, waist), at(angle + 90, waist)
        draw.polygon((tip, left, (cx, cy)), fill=255)
        draw.line((tip, right, (cx, cy)), fill=255, width=3)
    draw.polygon((at(0, outer + 12), at(-9, outer - 30), at(9, outer - 30)), fill=255)
    draw.ellipse((cx - 9, cy - 9, cx + 9, cy + 9), fill=0, outline=255, width=3)

    os.makedirs(PNG_FOLDER, exist_ok=True)
    image.convert("RGB").save(MARKS_PNG)
    print("Нарисована " + MARKS_PNG)


# Знаки монетки. Лицо — буквы Y и T в три точки толщиной; оборот — корона и ромб под ней (как на эмблеме команды:
# корона сверху, ромб снизу).
COIN_FACE = [
    "###...###.#########",
    "###...###.#########",
    "###...###.#########",
    ".###.###.....###...",
    ".###.###.....###...",
    "..#####......###...",
    "..#####......###...",
    "...###.......###...",
    "...###.......###...",
    "...###.......###...",
    "...###.......###...",
    "...###.......###...",
    "...###.......###...",
    "...###.......###...",
]
COIN_BACK = [
    ".#.....#.....#.",
    ".#.....#.....#.",
    "###...###...###",
    "###...###...###",
    "####.#####.####",
    "###############",
    "###############",
    ".#############.",
    "...............",
    "...............",
    ".....#####.....",
    "....#######....",
    ".....#####.....",
    "......###......",
    ".......#.......",
]
COIN_RIM = 3  # толщина обода, точек


def make_coin():
    # Сторона монетки: круг с ободом по кромке, знак — посередине.
    def side(sign):
        rows = []
        half = COIN / 2
        left = (COIN - len(sign[0])) // 2
        top = (COIN - len(sign)) // 2
        for y in range(COIN):
            row = ""
            for x in range(COIN):
                away = ((x + 0.5 - half) ** 2 + (y + 0.5 - half) ** 2) ** 0.5
                inside = 0 <= y - top < len(sign) and 0 <= x - left < len(sign[0])
                row += "#" if half - COIN_RIM < away <= half or (inside and sign[y - top][x - left] == "#") else "."
            rows.append(row)
        return rows

    rows = side(COIN_FACE) + side(COIN_BACK)
    with open(COIN_TXT, "w", encoding="ascii", newline="\n") as file:
        file.write("\n".join(rows) + "\n")
    print("\n".join(rows))
    print("Монетка: " + COIN_TXT)


try:
    import unreal
except ImportError:
    unreal = None

if unreal:
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", MARKS_PNG)
    task.set_editor_property("destination_path", ASSET_FOLDER)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    asset = ASSET_FOLDER + "/T_ChartMarks"
    if not unreal.EditorAssetLibrary.does_asset_exist(asset):
        raise RuntimeError("Текстура не попала в проект: " + asset)
    # Знаки — маска, а не цвет: без поправки яркости sRGB, сжатие как у масок.
    texture = unreal.load_asset(asset)
    texture.set_editor_property("srgb", False)
    texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
    unreal.EditorAssetLibrary.save_loaded_asset(texture)
    unreal.log("Знаки карты в проекте: " + asset)
else:
    draw_marks()
    make_coin()
