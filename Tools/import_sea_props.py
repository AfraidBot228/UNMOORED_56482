# Кладёт в проект вещи в море для сцен — модели с Sketchfab (CC BY 4.0; источники — в README.md): буй, сигнальный огонь,
# судно-призрак и прожектор. Файл модели скачивает пользователь (нужен вход на Sketchfab) в Saved\ModelSource\<имя>\:
# архив glTF (.zip) или .glb, имена — в MODELS. Нет файла — вещь пропускается: в игре она собрана из фигур
# (Bridge/StageProps.cpp), а с моделью игра сама найдёт её по именам SM_<папка>_<номер>.
#
# Работает в два приёма, как Tools/import_fab_props.py (и берёт у него импорт файла):
#   1. Обычный Python с Pillow кладёт модель в папку unpacked рядом с файлом — Saved\ModelSource\<имя>\unpacked\ (архив
#      распаковывает; из .glb достаёт встроенные картинки в textures\<материал>_<вид>.png), для каждого материала уменьшает карты до размера из MODELS и пишет PNG
#      в Saved\FabPreparedProps\<папка>\ (цвет, нормали, маски в порядке M_Prop: красный канал белый, зелёный —
#      шероховатость, синий — металл), печатает автора, ссылку и лицензию — для README.
#      python -I Tools\import_sea_props.py
#   2. Тот же скрипт из движка импортирует модель и карты в Content\Fab\<папка>\ (прежний импорт удаляется), создаёт
#      на каждый материал экземпляр M_Prop со своими картами, ставит его на слоты модели с тем же именем, выбрасывает
#      части, которые не берём, называет остальные SM_<папка>_<номер> и пишет в лог число треугольников и размеры.
#      "C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%CD%\Unmoored.uproject" ^
#          -EnablePlugins=PythonScriptPlugin -run=pythonscript -script="%CD%/Tools/import_sea_props.py"
# Переменная окружения PROPS (имена через запятую) ограничивает оба приёма этими вещами: set PROPS=trawler.
# После импорта: строка в «Источники» README.md (автор, ссылка, лицензия — из вывода приёма 1).

import glob
import io
import json
import os
import re
import shutil
import struct
import sys
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
MODEL_SOURCE = os.path.join(ROOT, "Saved", "ModelSource")
PREPARED = os.path.join(ROOT, "Saved", "FabPreparedProps")
KINDS = ("baseColor", "normal", "metallicRoughness")

# Имя (папка в Saved\ModelSource), папка в Content\Fab (та же, что в Bridge/StageProps.cpp), оттенок, сторона карт
# (меньше — карта как есть), части модели или материалы, которые не берём.
# Буй: у автора под ним кусок моря (Sea_Mat). Сигнальный огонь стоит у автора на диораме: камни основания, сундук
# и стойка с канатом не берутся — остаются железная башенка и фонарь; материалов у него 35, а в кадре он далеко,
# поэтому карты — 256. Призрак притемнён: он в мгле; его карта — палитра цветов, она остаётся своего размера.
MODELS = [
    ("harbor-buoy", "TGVMisterH_Harbor_Buoy", (0.85, 0.85, 0.85), 1024, ("Sea_Mat",)),
    ("harbor-signal-lantern", "te1ko_Harbor_Signal_Lantern", (0.85, 0.85, 0.85), 256,
     ("stone_base", "tornillos", "zhelezyaki", "doski", "small_boltiki", "zamok", "stoika_verevki", "down_tornillos_verevka",
      "tornillos_verevka", "circle_kreplenie", "spatelniy_circle", "yazik__tornillos")),
    ("trawler", "JasperTobias_Trawler", (0.55, 0.55, 0.60), 1024, ()),
    ("searchlight", "KWojcik_Searchlight", (0.80, 0.80, 0.80), 1024, ()),
]


def chosen():
    """Вещи, которые обрабатывать: все или перечисленные в PROPS."""
    names = [name for name in os.environ.get("PROPS", "").split(",") if name]
    return [model for model in MODELS if not names or model[0] in names]


def key(name):
    """Имя материала или части для сравнения: движок заменяет точки и пробелы в именах слотов и ассетов."""
    return re.sub(r"[^a-z0-9]", "", name.lower())


def safe(name):
    """Имя, годное для ассета движка."""
    return re.sub(r"[^A-Za-z0-9_]", "_", name)


def materials(source):
    """Материалы модели по картам Sketchfab: textures/<материал>_baseColor.*, _normal.*, _metallicRoughness.*."""
    found = {}
    for path in sorted(glob.glob(os.path.join(source, "textures", "*"))):
        stem = os.path.splitext(os.path.basename(path))[0]
        for kind in KINDS:
            if stem.endswith("_" + kind):
                found.setdefault(stem[:-len(kind) - 1], {})[kind] = path
    return found


def unpacked(name):
    """Куда распаковать скачанное: в отдельную папку рядом с файлом (раздел 7 docs/bridge-redesign.md)."""
    return os.path.join(MODEL_SOURCE, name, "unpacked")


def model_file(source):
    """Модель в распакованном: scene.gltf из архива или model.glb."""
    for name in ("scene.gltf", "model.glb"):
        if os.path.exists(os.path.join(source, name)):
            return os.path.join(source, name)
    return None


def unpack_glb(path, source):
    """.glb: кладёт в source как model.glb и достаёт встроенные картинки материалов в source\\textures. Возвращает описание glTF."""
    data = open(path, "rb").read()
    json_length = struct.unpack_from("<I", data, 12)[0]
    doc = json.loads(data[20:20 + json_length])
    binary = data[20 + json_length + 8:]
    os.makedirs(os.path.join(source, "textures"), exist_ok=True)
    shutil.copyfile(path, os.path.join(source, "model.glb"))
    for material in doc.get("materials", []):
        slots = {"baseColor": material.get("pbrMetallicRoughness", {}).get("baseColorTexture"),
                 "metallicRoughness": material.get("pbrMetallicRoughness", {}).get("metallicRoughnessTexture"),
                 "normal": material.get("normalTexture")}
        for kind, texture in slots.items():
            if texture is None:
                continue
            image = doc["images"][doc["textures"][texture["index"]]["source"]]
            view = doc["bufferViews"][image["bufferView"]]
            start = view.get("byteOffset", 0)
            extension = ".jpg" if image.get("mimeType") == "image/jpeg" else ".png"
            with open(os.path.join(source, "textures", "%s_%s%s" % (material["name"], kind, extension)), "wb") as out:
                out.write(binary[start:start + view["byteLength"]])
    return doc


def prepare():
    from PIL import Image

    sys.stdout.reconfigure(errors="replace")  # имена авторов бывают с буквами, которых нет в кодировке консоли

    for name, folder, tint, size, skipped in chosen():
        files = glob.glob(os.path.join(MODEL_SOURCE, name, "*.zip")) + glob.glob(os.path.join(MODEL_SOURCE, name, "*.glb"))
        source = unpacked(name)
        if not files:
            print("Нет файла модели, пропускаю: " + os.path.join(MODEL_SOURCE, name))
            continue
        if os.path.isdir(source):
            shutil.rmtree(source)  # всегда заново: файл модели могли заменить
        if files[0].endswith(".zip"):
            # Архив — чужой файл: zipfile сам отбрасывает абсолютные пути и «..», всё ложится внутрь source.
            with zipfile.ZipFile(files[0]) as archive:
                archive.extractall(source)
            doc = json.load(open(os.path.join(source, "scene.gltf"), encoding="utf-8"))
        else:
            doc = unpack_glb(files[0], source)
        credits = doc.get("asset", {}).get("extras", {})
        print("Для README (%s): %s; автор %s; %s; %s" % (name, credits.get("title"), credits.get("author"), credits.get("source"), credits.get("license")))

        shutil.rmtree(os.path.join(PREPARED, folder), ignore_errors=True)
        os.makedirs(os.path.join(PREPARED, folder))
        skip = {key(part) for part in skipped}
        for material, maps in materials(source).items():
            if key(material) in skip:
                continue

            def load(kind, mode, empty):
                if kind not in maps:
                    return Image.new(mode, (size, size), empty)
                picture = Image.open(maps[kind]).convert(mode)
                return picture.resize((size, size), Image.LANCZOS) if max(picture.size) > size else picture

            # Карта glTF metallicRoughness: шероховатость — зелёный канал, металл — синий; нет карты — матовое, не металл.
            surface = load("metallicRoughness", "RGB", (0, 200, 0))
            masks = Image.merge("RGB", (Image.new("L", surface.size, 255), surface.getchannel("G"), surface.getchannel("B")))
            for image, kind in ((load("baseColor", "RGB", (128, 128, 128)), "BaseColor"), (load("normal", "RGB", (128, 128, 255)), "Normal"), (masks, "ORM")):
                path = os.path.join(PREPARED, folder, "%s_%s_%s.png" % (folder, safe(material), kind))
                image.save(path)
                print("Готово: " + path)


def import_models():
    sys.dont_write_bytecode = True  # Tools/__pycache__ в репозитории не нужен
    sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
    from import_fab_props import import_file

    library = unreal.EditorAssetLibrary
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    for name, folder, tint, size, skipped in chosen():
        model = model_file(unpacked(name))
        if not model:
            unreal.log_warning("SEA PROP %s skipped: no model in %s (run step 1 first)" % (name, unpacked(name)))
            continue
        destination = "/Game/Fab/" + folder
        if library.does_directory_exist(destination):
            library.delete_directory(destination)  # прежний импорт: части модели называются по номерам, старые мешали бы

        # Материалы: на каждый — экземпляр M_Prop со своими картами.
        instances = {}
        prepared = os.path.join(PREPARED, folder)
        for path in sorted(glob.glob(os.path.join(prepared, "*_BaseColor.png"))):
            material = os.path.basename(path)[len(folder) + 1:-len("_BaseColor.png")]
            textures = {}
            for kind in ("BaseColor", "Normal", "ORM"):
                import_file(os.path.join(prepared, "%s_%s_%s.png" % (folder, material, kind)), destination)
                texture = unreal.load_asset("%s/%s_%s_%s" % (destination, folder, material, kind))
                if kind != "BaseColor":
                    texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP if kind == "Normal" else unreal.TextureCompressionSettings.TC_MASKS)
                    texture.set_editor_property("srgb", False)
                library.save_loaded_asset(texture)
                textures[kind] = texture
            instance = tools.create_asset("MI_%s_%s" % (folder, material), destination, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
            instance.set_editor_property("parent", unreal.load_asset("/Game/Surfaces/M_Prop"))
            unreal.MaterialEditingLibrary.set_material_instance_texture_parameter_value(instance, "Texture", textures["BaseColor"])
            unreal.MaterialEditingLibrary.set_material_instance_texture_parameter_value(instance, "Normal", textures["Normal"])
            unreal.MaterialEditingLibrary.set_material_instance_texture_parameter_value(instance, "Masks", textures["ORM"])
            unreal.MaterialEditingLibrary.set_material_instance_vector_parameter_value(instance, "Tint", unreal.LinearColor(tint[0], tint[1], tint[2], 1))
            library.save_loaded_asset(instance)
            instances[key(material)] = instance

        # Модель. Материалы и картинки, которые импорт создал сам, не нужны: у частей — свои экземпляры M_Prop выше.
        # Часть не берётся, если её имя или все её материалы — в списке skipped.
        skip = {key(part) for part in skipped}
        before = set(library.list_assets(destination, recursive=True))
        import_file(model, destination)
        meshes = []
        for path in sorted(library.list_assets(destination, recursive=True)):
            asset = unreal.load_asset(path)
            if isinstance(asset, unreal.StaticMesh):
                slots = [key(str(slot.material_slot_name)) for slot in asset.static_materials]
                if key(asset.get_name()) in skip or (slots and all(slot in skip for slot in slots)):
                    library.delete_asset(path)
                else:
                    meshes.append(asset)
            elif path not in before:
                library.delete_asset(path)
        if not meshes:
            raise RuntimeError("В модели не нашлось частей: " + model)

        for index, mesh in enumerate(meshes):
            for slot, slot_material in enumerate(mesh.static_materials):
                slot_name = key(str(slot_material.material_slot_name))
                # Слот называется как материал glTF; не нашёлся — первый материал модели.
                instance = instances.get(slot_name) or next((value for name_key, value in instances.items() if slot_name.startswith(name_key)), None)
                instance = instance or (next(iter(instances.values())) if instances else None)
                if instance:
                    mesh.set_material(slot, instance)
            library.save_loaded_asset(mesh)
            box = mesh.get_bounding_box()
            unreal.log_warning("PROP %s (%s): %d triangles, box min %s max %s" % (mesh.get_name(), name, mesh.get_num_triangles(0), box.min, box.max))
            library.rename_asset(mesh.get_path_name(), "%s/SM_%s_%d" % (destination, folder, index))


try:
    import unreal
except ImportError:
    unreal = None

if __name__ == "__main__":
    if unreal:
        import_models()
    else:
        prepare()
