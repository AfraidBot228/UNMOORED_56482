# Готовит и кладёт в проект предметы обстановки, скачанные с Fab (источники и лицензии — в README.md).
#
# Работает в два приёма, как Tools/import_fab_surfaces.py.
#   1. Обычный Python с библиотекой Pillow читает распакованный архив из Saved\FabSource\<имя архива>\, уменьшает
#      карты предмета до 1K и пишет PNG в Saved\FabPreparedProps\<папка>\: цвет, нормали и маски (красный канал
#      белый, зелёный — шероховатость, синий — металл: тот же порядок, что у поверхностей).
#      python -I Tools\import_fab_props.py
#   2. Тот же скрипт из движка импортирует модель и карты в Content\Fab\<автор>_<название>\, создаёт материал предмета
#      (экземпляр M_Prop с этими картами), ставит его на модель и пишет в лог число треугольников и размеры модели.
#      "C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%CD%\Unmoored.uproject" ^
#          -EnablePlugins=PythonScriptPlugin -run=pythonscript -script="%CD%/Tools/import_fab_props.py"
# M_Prop создаёт Tools/create_materials.py: его нужно запустить раньше.
# Переменная окружения PROPS (папки архивов через запятую) ограничивает оба приёма этими предметами: set PROPS=coat,lifebuoy.
# Карта может быть одним каналом картинки: «файл#G» — зелёный канал, «файл#!R» — красный наоборот; None — чёрная карта.
# Куртку перед этим готовит Tools/bend_coat_sleeves.py (опускает рукава), снимок в рамке рисует faded_photo ниже.

import glob
import os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SOURCE = os.path.join(ROOT, "Saved", "FabSource")
PREPARED = os.path.join(ROOT, "Saved", "FabPreparedProps")
SIZE = 1024

# Папка архива, папка в Content, модель в архиве, карты цвета, нормалей, шероховатости и металла в архиве,
# части модели, которые не берём (стекло барометра: ему нужен прозрачный материал), оттенок (белый циферблат
# в тёмной кабине слишком яркий, поэтому притемнён и утеплён).
PROPS = [
    ("barometer-gauge", "Pixol3d_Barometer_Gauge", "source/MEDIDOR BASE2.fbx",
     "textures/base_de_medidor_1001_BaseColor3.png", "textures/base_de_medidor_1001_Normal.png",
     "textures/base_de_medidor_1001_Roughness.png", "textures/base_de_medidor_1001_Metallic.png", ("CRISTAL1",),
     (0.55, 0.50, 0.42)),
    # Обстановка рубки с Sketchfab (glTF: в карте metallicRoughness шероховатость — зелёный канал, металл — синий)
    # и Fab. Куртка — с опущенными рукавами (Tools/bend_coat_sleeves.py); шероховатость ткани — светлота её карты
    # блеска наоборот. У тетради два набора одной модели: взята обложка набора без надписей; второй набор и вырванный
    # лист (он лежит в модели в 18 см от тетради и не помещается на полку) не взяты.
    ("coat", "Lovric_Coat", "coat_hanging.fbx", "textures/coat_diffuse.png", "textures/coat_normal.png",
     "textures/coat_specularGlossiness.png#!R", None, (), (0.80, 0.80, 0.80)),
    ("soviet-enamel-mug", "RustyExe_Soviet_Enamel_Mug", "scene.gltf", "textures/material_baseColor.jpeg",
     "textures/material_normal.png", "textures/material_metallicRoughness.png#G",
     "textures/material_metallicRoughness.png#B", (), (0.70, 0.66, 0.60)),
    ("picture-frame", "Wyme_Picture_Frame", "scene.gltf", "textures/defaultMaterial_baseColor.jpeg",
     "textures/defaultMaterial_normal.png", "textures/defaultMaterial_metallicRoughness.png#G",
     "textures/defaultMaterial_metallicRoughness.png#B", (), (0.80, 0.78, 0.74)),
    ("notebook-torn-page", "FrodoUndead_Notebook_Torn_Page", "scene.gltf", "textures/Material_baseColor.png",
     "textures/Material_normal.png", "textures/Material_metallicRoughness.png#G",
     "textures/Material_metallicRoughness.png#B", ("Object_4", "Object_6", "Object_10"), (0.75, 0.72, 0.66)),
    ("lifebuoy", "Megascans_Lifebuoy", "Lifebuoy_vkoqbcrfa_Mid.fbx", "Lifebuoy_vkoqbcrfa_Mid_2K_BaseColor.jpg",
     "Lifebuoy_vkoqbcrfa_Mid_2K_Normal.jpg", "Lifebuoy_vkoqbcrfa_Mid_2K_Roughness.jpg", None, (), (0.85, 0.85, 0.85)),
    ("rope-coil", "Megascans_Rope_Coil", "Rope_Coil_vcsoddfs_Mid.fbx", "Rope_Coil_vcsoddfs_Mid_2K_BaseColor.jpg",
     "Rope_Coil_vcsoddfs_Mid_2K_Normal.jpg", "Rope_Coil_vcsoddfs_Mid_2K_Roughness.jpg", None, (), (0.85, 0.85, 0.85)),
    ("fire-extinguisher", "3DNik_Fire_Extinguisher", "fire_extinguisher.fbx", "textures/fire_extinguisher_Base color.jpg",
     "textures/fire_extinguisher_Normal.jpg", "textures/fire_extinguisher_Roughness.jpg",
     "textures/fire_extinguisher_Metalic.jpg", (), (0.75, 0.75, 0.75)),
]
# Рамка, в которую вклеивается свой снимок: белое место под фото в её карте цвета.
PHOTO_FRAME = "picture-frame"


def chosen():
    """Предметы, которые обрабатывать: все или перечисленные в PROPS."""
    names = [name for name in os.environ.get("PROPS", "").split(",") if name]
    return [prop for prop in PROPS if not names or prop[0] in names]


def faded_photo(size):
    """Свой снимок в рамку: выцветшее фото у моря — небо, горизонт и две размытые фигуры без лиц."""
    from PIL import Image, ImageDraw, ImageFilter

    width, height = size
    photo = Image.new("RGB", size, (196, 180, 150))
    draw = ImageDraw.Draw(photo)
    draw.rectangle((0, int(height * 0.55), width, height), fill=(118, 108, 92))
    for left, top, right in ((0.38, 0.30, 0.48), (0.50, 0.36, 0.59)):
        draw.ellipse((width * left, height * top, width * right, height * 1.1), fill=(70, 62, 54))
    photo = photo.filter(ImageFilter.GaussianBlur(width / 30))
    # Снимок выцвел: светлеет к краю, как будто его долго держали на свету.
    fade = Image.radial_gradient("L").resize(size).point(lambda v: int(v * 0.8))
    return Image.composite(Image.new("RGB", size, (226, 214, 188)), photo, fade)


def prepare():
    from PIL import Image, ImageChops

    for archive, folder, model, color, normal, roughness, metal, skipped, tint in chosen():
        os.makedirs(os.path.join(PREPARED, folder), exist_ok=True)

        def load(name, mode):
            if name is None:
                return Image.new(mode, (SIZE, SIZE), 0)
            name, _, channel = name.partition("#")
            image = Image.open(os.path.join(SOURCE, archive, name)).convert("RGBA" if channel else mode)
            if channel:
                image = image.getchannel(channel.lstrip("!"))
                image = ImageChops.invert(image) if channel.startswith("!") else image
            return image.resize((SIZE, SIZE), Image.LANCZOS)

        base = load(color, "RGB")
        if archive == PHOTO_FRAME:
            white = base.convert("L").point(lambda v: 255 if v > 235 else 0)
            box = white.getbbox()
            base.paste(faded_photo((box[2] - box[0], box[3] - box[1])), box, white.crop(box))
        gray = load(roughness, "L")
        masks = Image.merge("RGB", (Image.new("L", gray.size, 255), gray, load(metal, "L")))
        for image, kind in ((base, "BaseColor"), (load(normal, "RGB"), "Normal"), (masks, "ORM")):
            path = os.path.join(PREPARED, folder, "%s_1K_%s.png" % (folder, kind))
            image.save(path)
            print("Готово: " + path)


def import_file(path, destination):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", path)
    task.set_editor_property("destination_path", destination)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    return [str(p) for p in task.get_editor_property("imported_object_paths")]


def import_props():
    library = unreal.EditorAssetLibrary
    for archive, folder, model, color, normal, roughness, metal, skipped, tint in chosen():
        destination = "/Game/Fab/" + folder

        # Карты: цвет — sRGB, нормали — карта нормалей, маски — линейные.
        textures = {}
        for kind in ("BaseColor", "Normal", "ORM"):
            import_file(os.path.join(PREPARED, folder, "%s_1K_%s.png" % (folder, kind)), destination)
            texture = unreal.load_asset("%s/%s_1K_%s" % (destination, folder, kind))
            if kind == "Normal":
                texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
                texture.set_editor_property("srgb", False)
            elif kind == "ORM":
                texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
                texture.set_editor_property("srgb", False)
            library.save_loaded_asset(texture)
            textures[kind] = texture

        # Модель. Материалы и картинки, которые импорт создал сам, не нужны: у предмета свой материал ниже.
        before = set(library.list_assets(destination, recursive=True))
        import_file(os.path.join(SOURCE, archive, model), destination)
        meshes = []
        for path in sorted(library.list_assets(destination, recursive=True)):
            asset = unreal.load_asset(path)
            if isinstance(asset, unreal.StaticMesh) and asset.get_name() not in skipped:
                meshes.append(asset)
            elif isinstance(asset, unreal.StaticMesh) or path not in before:
                library.delete_asset(path)
        if not meshes:
            raise RuntimeError("В архиве не нашлось модели: " + model)

        name = "MI_" + folder
        if library.does_asset_exist(destination + "/" + name):
            library.delete_asset(destination + "/" + name)
        instance = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, destination, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        instance.set_editor_property("parent", unreal.load_asset("/Game/Surfaces/M_Prop"))
        unreal.MaterialEditingLibrary.set_material_instance_texture_parameter_value(instance, "Texture", textures["BaseColor"])
        unreal.MaterialEditingLibrary.set_material_instance_texture_parameter_value(instance, "Normal", textures["Normal"])
        unreal.MaterialEditingLibrary.set_material_instance_texture_parameter_value(instance, "Masks", textures["ORM"])
        unreal.MaterialEditingLibrary.set_material_instance_vector_parameter_value(instance, "Tint", unreal.LinearColor(tint[0], tint[1], tint[2], 1))
        library.save_loaded_asset(instance)

        for mesh in meshes:
            for slot in range(len(mesh.static_materials)):
                mesh.set_material(slot, instance)
            library.save_loaded_asset(mesh)
            box = mesh.get_bounding_box()
            unreal.log_warning("PROP %s: %d triangles, box min %s max %s" % (mesh.get_path_name(), mesh.get_num_triangles(0), box.min, box.max))


try:
    import unreal
except ImportError:
    unreal = None

# Только при запуске самого скрипта: Tools/import_sea_props.py берёт у него import_file.
if __name__ == "__main__":
    if unreal:
        import_props()
    else:
        prepare()
