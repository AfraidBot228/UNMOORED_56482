# Рисует картинки шума для моря и капель на стекле и кладёт их в Content/Surfaces/.
# Картинки свои: считаются формулой из случайных чисел, сторонних картинок в них нет.
# Они 512x512 и бесшовные: узор повторяется с периодом в размер картинки, поэтому их можно класть плиткой.
#
#   T_SeaNoise   — красный и зелёный каналы: наклон мелкой ряби вдоль ширины и высоты картинки (128 — ровно);
#                  синий — пятна: из них материал моря (M_Ocean) делает пену, а материал неба (M_Sky) — тучи.
#   T_GlassDrops — капли на стекле окон (M_Glass): красный и зелёный — наклон поверхности капли вдоль ширины и высоты
#                  картинки (128 — ровно); синий — с какой влажности стекла капля появляется (мелкие раньше крупных,
#                  вне капель 255 — никогда, поэтому на краю капля проступает последней и растёт от середины);
#                  альфа — сама капля. Размер картинки на стекле задаёт GlassDropTileCm в look.json.
#
# После этого скрипта запускать Tools/create_materials.py: материалам моря и стекла нужны эти картинки.
# Поверхности кабины (стены, пол, пульты, дверь) — сканы с Fab, их кладёт в проект Tools/import_fab_surfaces.py.
#
# Запуск из корня репозитория (Python-плагин включается только на этот запуск, в проект он не входит):
#   "C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%CD%\Unmoored.uproject" ^
#       -EnablePlugins=PythonScriptPlugin -run=pythonscript -script="%CD%\Tools\create_surface_textures.py"
# Обычным Python (python Tools\create_surface_textures.py) скрипт только рисует PNG в Saved\SurfaceTextures\ —
# так картинку можно посмотреть, не открывая движок.

import os
import random
import struct
import zlib

SIZE = 512
ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
PNG_FOLDER = os.path.join(ROOT, "Saved", "SurfaceTextures")
ASSET_FOLDER = "/Game/Surfaces"


def noise(period_x, period_y, seed):
    # Плавный шум от 0 до 1: случайные числа в узлах сетки, между узлами — плавный переход.
    # Сетка замкнута сама на себя, поэтому правый край картинки сходится с левым, а нижний — с верхним.
    rnd = random.Random(seed)
    grid = [[rnd.random() for _ in range(period_x)] for _ in range(period_y)]

    def steps(period):
        result = []
        for i in range(SIZE):
            cell = i * period / SIZE
            share = cell - int(cell)
            result.append((int(cell) % period, (int(cell) + 1) % period, share * share * (3 - 2 * share)))
        return result

    columns = steps(period_x)
    rows = []
    for top, bottom, down in steps(period_y):
        a, b = grid[top], grid[bottom]
        rows.append([(a[l] + (a[r] - a[l]) * s) * (1 - down) + (b[l] + (b[r] - b[l]) * s) * down for l, r, s in columns])
    return rows


def cloud(period, octaves, seed):
    # Несколько слоёв шума, каждый вдвое мельче и вдвое слабее: крупные пятна с мелкими деталями.
    total = [[0.0] * SIZE for _ in range(SIZE)]
    weight, weights = 1.0, 0.0
    for octave in range(octaves):
        layer = noise(period << octave, period << octave, seed + octave)
        for y in range(SIZE):
            row, add = total[y], layer[y]
            for x in range(SIZE):
                row[x] += add[x] * weight
        weights += weight
        weight /= 2
    return [[value / weights for value in row] for row in total]


def ramp(low, high, value):
    # 0 ниже low, 1 выше high, между ними плавно.
    share = min(max((value - low) / (high - low), 0.0), 1.0)
    return share * share * (3 - 2 * share)


RIPPLE_GAIN = 2200  # наклон ряби (разница высот соседних точек) переводится в яркость канала


def sea_noise(x, y, layers):
    # Красный и зелёный — наклон ряби: разница высот соседей справа и слева, снизу и сверху. Синий — пятна.
    ripple, spots = layers
    across = ripple[y][(x + 1) % SIZE] - ripple[y][(x - 1) % SIZE]
    down = ripple[(y + 1) % SIZE][x] - ripple[(y - 1) % SIZE][x]
    return (128 + across * RIPPLE_GAIN, 128 + down * RIPPLE_GAIN, 255 * ramp(0.3, 0.7, spots[y][x]))


DROP_COUNT = 150
DROP_RADIUS = (9, 36)   # радиус капли в точках картинки: мелких много, крупных мало
DROP_GAIN = 110         # наклон поверхности капли переводится в яркость канала


def glass_drops():
    # Капли: эллипсы, чуть вытянутые вниз, с выпуклой поверхностью. Где капли сливаются, берётся более высокая.
    rnd = random.Random(71)
    height = [[0.0] * SIZE for _ in range(SIZE)]
    cover = [[0.0] * SIZE for _ in range(SIZE)]
    since = [[255] * SIZE for _ in range(SIZE)]
    low, high = DROP_RADIUS
    for _ in range(DROP_COUNT):
        size = rnd.random() ** 2.2
        radius = low + (high - low) * size
        tall = radius * (1 + 0.3 * rnd.random())
        cx, cy = rnd.random() * SIZE, rnd.random() * SIZE
        appears = int(255 * (0.05 + 0.9 * (0.5 * rnd.random() + 0.5 * size)))
        for y in range(int(cy - tall) - 1, int(cy + tall) + 2):
            for x in range(int(cx - radius) - 1, int(cx + radius) + 2):
                d = ((x - cx) / radius) ** 2 + ((y - cy) / tall) ** 2
                if d >= 1:
                    continue
                h = radius * 0.4 * (1 - d) ** 0.5
                row, col = y % SIZE, x % SIZE  # капля у края картинки продолжается с другой стороны
                if h > height[row][col]:
                    height[row][col] = h
                    since[row][col] = appears
                cover[row][col] = max(cover[row][col], min((1 - d ** 0.5) * radius, 1.0))
    return height, cover, since


def drop_pixel(x, y, layers):
    # Наклон — разница высот соседей справа и слева, снизу и сверху, как у ряби моря.
    height, cover, since = layers
    across = (height[y][(x + 1) % SIZE] - height[y][(x - 1) % SIZE]) / 2
    down = (height[(y + 1) % SIZE][x] - height[(y - 1) % SIZE][x]) / 2
    return (128 + across * DROP_GAIN, 128 + down * DROP_GAIN, since[y][x], 255 * cover[y][x])


TEXTURES = {
    "T_SeaNoise": (sea_noise, lambda: (cloud(8, 3, 61), cloud(4, 4, 62))),
    "T_GlassDrops": (drop_pixel, glass_drops),
}


def write_png(path, pixels):
    # PNG без сторонних библиотек: заголовок, сжатые строки по три (RGB) или четыре (RGBA) байта на точку, конец.
    def chunk(kind, data):
        body = kind + data
        return struct.pack(">I", len(data)) + body + struct.pack(">I", zlib.crc32(body))

    color_type = 6 if len(pixels[0]) == SIZE * 4 else 2  # 6 — с альфой, 2 — без
    raw = b"".join(b"\x00" + bytes(row) for row in pixels)
    with open(path, "wb") as file:
        file.write(b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", struct.pack(">IIBBBBB", SIZE, SIZE, 8, color_type, 0, 0, 0)) + chunk(b"IDAT", zlib.compress(raw, 9)) + chunk(b"IEND", b""))


os.makedirs(PNG_FOLDER, exist_ok=True)
paths = []
for name, (paint, make_layers) in TEXTURES.items():
    layers = make_layers()
    pixels = []
    for y in range(SIZE):
        row = []
        for x in range(SIZE):
            row.extend(min(max(int(c), 0), 255) for c in paint(x, y, layers))
        pixels.append(row)
    paths.append(os.path.join(PNG_FOLDER, name + ".png"))
    write_png(paths[-1], pixels)
    print("Нарисована " + paths[-1])

try:
    import unreal
except ImportError:
    unreal = None  # обычный Python: картинки нарисованы, в проект их положит запуск из движка

if unreal:
    tasks = []
    for path in paths:
        task = unreal.AssetImportTask()
        task.set_editor_property("filename", path)
        task.set_editor_property("destination_path", ASSET_FOLDER)
        task.set_editor_property("automated", True)
        task.set_editor_property("replace_existing", True)
        task.set_editor_property("save", True)
        tasks.append(task)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks(tasks)
    for path in paths:
        asset = ASSET_FOLDER + "/" + os.path.splitext(os.path.basename(path))[0]
        if not unreal.EditorAssetLibrary.does_asset_exist(asset):
            raise RuntimeError("Текстура не попала в проект: " + asset)
        # Каналы — числа (наклон и доля), а не цвет: без поправки яркости sRGB, сжатие как у масок.
        texture = unreal.load_asset(asset)
        texture.set_editor_property("srgb", False)
        texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
        unreal.EditorAssetLibrary.save_loaded_asset(texture)
    unreal.log("Текстуры в проекте: " + ASSET_FOLDER)
