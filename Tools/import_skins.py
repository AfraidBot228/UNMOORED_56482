# Кожа существ: материал M_Monster, родные карты монстра, кракена и щупальца и глаза монстра.
# Сами модели кладут Tools/import_whisper.py и Tools/import_kraken.py — их нужно запустить раньше.
#
#   Монстр   — карты набора Whisper (Leks, Fab): цвет, нормали, затенение, шероховатость. У автора они 4096x4096.
#   Кракен   — карты набора Kraken (PROTOFACTOR INC, Fab): тело с раковиной и щупальца с клешнями, у автора до 8192x8192.
#   Щупальце — карты модели Creepy Tentacle (barbodoji, Sketchfab): цвет и шероховатость, у автора 2048x2048.
#   Глаза    — своя фотография глаза, её снял участник команды (Saved\ModelSource\MonsterEye\eye.jpg): из неё
#              вырезается сам глаз.
# Все карты уменьшаются до 1024x1024 (требование задачи — не больше 2K); затенение и шероховатость сводятся в одну
# картинку масок, как у поверхностей рубки: красный канал — затенение в щелях, зелёный — шероховатость.
# Существо и огромная ладонь остаются тёмными: им достаётся M_Monster без карт (Maps = 0).
# Глаза монстра проходят мимо постобработки PSX и «страха»: в оба материала добавляется маска глаз (трафарет).
# Поэтому после Tools/import_psx_shader.py и Tools/import_scare.py этот скрипт нужно запустить снова.
# Источники и лицензии — в README.md, «Источники».
#
# Работает в два приёма.
#   1. Обычный Python собирает исходники: копирует карты наборов Fab из кэша Epic Games Launcher в Content\ (на время:
#      второй приём их удалит), достаёт карты щупальца из архива и берёт фото глаза — всё в Saved\SkinSource\.
#      python -I Tools\import_skins.py [папка с архивами и фото, по умолчанию Saved\ModelSource]
#   2. Тот же скрипт из движка выгружает карты наборов в PNG, запускает обычный Python с библиотекой Pillow
#      (уменьшить, свести маски, вырезать глаз), импортирует готовые картинки, собирает M_Monster и M_MonsterEye,
#      создаёт экземпляры MI_<кожа> с картами, добавляет маску глаз в постобработку и удаляет большие карты наборов.
#      "C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%CD%\Unmoored.uproject" ^
#          -EnablePlugins=PythonScriptPlugin -run=pythonscript -script="%CD%/Tools/import_skins.py"
#   Только пересобрать M_Monster (рассыпание, задача 33), без исходников: тот же второй приём с переменной окружения
#      SKINS=material — карты и экземпляры уже в проекте.
# Какой экземпляр на каком теле — в коде: Bridge/MonsterBody.cpp и Bridge/KrakenParts.cpp.

import os
import shutil
import subprocess
import sys
import zipfile

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
VAULT = r"C:\ProgramData\Epic\EpicGamesLauncher\VaultCache"
MODELS = os.path.join(ROOT, "Saved", "ModelSource")  # скачанные архивы и фото глаза (в репозиторий не входят)
SOURCE = os.path.join(ROOT, "Saved", "SkinSource")
SIZE = 1024
EYE_SIZE = 512

# Карты наборов Fab: папка набора в кэше, папка в Content, файлы карт.
PACKS = [
    (r"Whisperfe9aed4d434bV2\data\Content\Whisper", "Whisper", [
        "T_Whisper_Body_Albedo", "T_Whisper_Body_Normal", "T_Whisper_Body_Occlusion", "T_Whisper_Body_Metallness+rougness"]),
    (r"Kraken\data\Content\Kraken", "Kraken", [
        "Tex_KRAKEN_BODY_BaseColor", "Tex_KRAKEN_BODY_NRM", "Tex_KRAKEN_BODY_AO", "Tex_KRAKEN_BODY_RoughnessMetallicSpecular",
        "Tex_KRAKEN_LEG_TENTACLE_BaseColor", "Tex_KRAKEN_LEG_TENTACLE_CLAW_NRM", "Tex_KRAKEN_LEG_TENTACLE_CLAW_AO",
        "Tex_KRAKEN_LEG_TENTACLE_CLAW_RoughnessMetallicSpecular"]),
]
TENTACLE_ARCHIVE = "Sketchfab_CreepyTentacle/creepy-tentacle.zip"
EYE_PHOTO = "MonsterEye/eye.jpg"

# Кожа: имя, папка в проекте, карты цвета, нормалей, затенения и шероховатости, и кожа, под цвет которой она красится.
# «Файл#A» — один канал картинки; None — карты нет: нормаль плоская, затенения нет. У Whisper шероховатость лежит
# в альфа-канале карты металла, у кракена — в красном канале. Карту нормалей щупальца не берём: в какую сторону смотрит
# её зелёный канал, не проверено. Щупальце другого автора тёмно-красное, а щупальца самого кракена — бледно-розовые:
# от его карты цвета берётся рисунок (светлота), а цвет — средний цвет кожи щупалец кракена.
SKINS = [
    ("Whisper_Body", "/Game/Whisper", "T_Whisper_Body_Albedo", "T_Whisper_Body_Normal", "T_Whisper_Body_Occlusion",
     "T_Whisper_Body_Metallness+rougness#A", None),
    ("Kraken_Body", "/Game/Kraken", "Tex_KRAKEN_BODY_BaseColor", "Tex_KRAKEN_BODY_NRM", "Tex_KRAKEN_BODY_AO",
     "Tex_KRAKEN_BODY_RoughnessMetallicSpecular#R", None),
    ("Kraken_Limbs", "/Game/Kraken", "Tex_KRAKEN_LEG_TENTACLE_BaseColor", "Tex_KRAKEN_LEG_TENTACLE_CLAW_NRM",
     "Tex_KRAKEN_LEG_TENTACLE_CLAW_AO", "Tex_KRAKEN_LEG_TENTACLE_CLAW_RoughnessMetallicSpecular#R", None),
    ("Tentacle", "/Game/Sketchfab/Tentacle", "Tenteckes_PM3D_Sphere3D_BaseColor", None, None, "Tenteckes_PM3D_Sphere3D_Roughness",
     "Kraken_Limbs"),
]
MATERIAL = "/Game/Surfaces/M_Monster"
EYE_MATERIAL = "/Game/Surfaces/M_MonsterEye"
EYE_TEXTURE = "T_MonsterEye"
EYE_STENCIL = 5  # то же число, что EyeStencil в Bridge/MonsterBody.cpp (1 — надписи панелей, 2–4 — обводка приборов)
# Постобработка, мимо которой проходят глаза: PSX (квадраты, меньше оттенков) и «страх» (каналы цвета расходятся).
POST = ["/Game/MR_PSX_Shader/Materials/Base/M_PSX_Shader", "/Game/PostProcess_FX/Hallucination/Material/M_PP_Hallucination"]
DITHER = "/Engine/Functions/Engine_MaterialFunctions02/Utility/DitherTemporalAA"  # растворение сеткой точек, её сглаживает TAA
FLAT_NORMAL = "/Engine/EngineMaterials/DefaultNormal"


def gather():
    models = sys.argv[1] if len(sys.argv) > 1 else MODELS
    os.makedirs(SOURCE, exist_ok=True)
    for pack, folder, names in PACKS:
        for name in names:
            target = os.path.join(ROOT, "Content", folder, "Textures", name + ".uasset")
            os.makedirs(os.path.dirname(target), exist_ok=True)
            shutil.copyfile(os.path.join(VAULT, pack, "Textures", name + ".uasset"), target)
            print("Скопирован " + target)
    with zipfile.ZipFile(os.path.join(models, *TENTACLE_ARCHIVE.split("/"))) as packed:
        for name in packed.namelist():
            if name.startswith("textures/") and name.endswith(".png"):
                with packed.open(name) as source, open(os.path.join(SOURCE, os.path.basename(name)), "wb") as target:
                    shutil.copyfileobj(source, target)
    shutil.copyfile(os.path.join(models, *EYE_PHOTO.split("/")), os.path.join(SOURCE, "eye.jpg"))
    print("Готово: " + SOURCE)


def prepare():
    from PIL import Image, ImageDraw, ImageFilter, ImageStat

    Image.MAX_IMAGE_PIXELS = None  # карты кракена 8192x8192 — больше, чем Pillow открывает без спроса

    def load(name, mode, missing):
        if name is None:
            return Image.new(mode, (SIZE, SIZE), missing)
        name, _, channel = name.partition("#")
        image = Image.open(os.path.join(SOURCE, name + ".png"))
        image = image.getchannel(channel) if channel else image.convert(mode)
        return image.resize((SIZE, SIZE), Image.LANCZOS)

    colors = {}
    for skin, _, color, normal, occlusion, roughness, like in SKINS:
        colors[skin] = load(color, "RGB", 0)
        if like:
            # Средний цвет кожи-образца — без чёрного фона её развёртки; светлота этой кожи в среднем становится им.
            used = colors[like].convert("L").point(lambda value: 255 if value > 8 else 0)
            gray = colors[skin].convert("L")
            level = ImageStat.Stat(gray).mean[0]
            colors[skin] = Image.merge("RGB", [gray.point(lambda value, gain=channel / level: min(255, round(value * gain)))
                                               for channel in ImageStat.Stat(colors[like], used).mean])
        masks = Image.merge("RGB", (load(occlusion, "L", 255), load(roughness, "L", 255), Image.new("L", (SIZE, SIZE), 0)))
        maps = [(colors[skin], "BaseColor"), (masks, "ORM")] + ([(load(normal, "RGB", 0), "Normal")] if normal else [])
        for image, kind in maps:
            path = os.path.join(SOURCE, "T_%s_1K_%s.png" % (skin, kind))
            image.save(path)
            print("Готово: " + path)

    # Глаз: цвет — само фото, альфа — форма глаза вместе со зрачком, с мягким краем. Светлое на фото — белок и веки;
    # зрачок чёрный, но он внутри: заливаем всё, что снаружи, от угла кадра. Блики в уголке глаза — отдельные
    # островки: остаётся только то, что связано с серединой кадра.
    photo = Image.open(os.path.join(SOURCE, "eye.jpg")).convert("L").resize((EYE_SIZE, EYE_SIZE), Image.BICUBIC)
    bright = photo.filter(ImageFilter.GaussianBlur(EYE_SIZE / 128)).point(lambda value: 255 if value > 20 else 0)
    ImageDraw.floodfill(bright, (0, 0), 128)
    inside = bright.point(lambda value: 0 if value == 128 else 255)
    ImageDraw.floodfill(inside, (EYE_SIZE // 2, EYE_SIZE // 2), 200)
    alpha = inside.point(lambda value: 255 if value == 200 else 0).filter(ImageFilter.GaussianBlur(EYE_SIZE / 100))
    path = os.path.join(SOURCE, EYE_TEXTURE + ".png")
    Image.merge("RGBA", (photo, photo, photo, alpha)).save(path)
    print("Готово: " + path)


def export_packs():
    # Карты наборов — ассеты движка: в PNG их выгружает только он.
    for _, folder, names in PACKS:
        for name in names:
            task = unreal.AssetExportTask()
            task.set_editor_property("object", unreal.load_asset("/Game/%s/Textures/%s" % (folder, name)))
            task.set_editor_property("filename", os.path.join(SOURCE, name + ".png"))
            task.set_editor_property("automated", True)
            task.set_editor_property("prompt", False)
            task.set_editor_property("replace_identical", True)
            task.set_editor_property("exporter", unreal.TextureExporterPNG())
            if not unreal.Exporter.run_asset_export_task(task):
                raise RuntimeError("Не удалось выгрузить карту " + name)


def import_texture(name, destination, kind):
    # Цвет — sRGB, нормали — карта нормалей, маски — линейные; глаз — без блочного сжатия: он не укрупняется PSX.
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", os.path.join(SOURCE, name + ".png"))
    task.set_editor_property("destination_path", destination)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    texture = unreal.load_asset(destination + "/" + name)
    if kind == "Normal":
        texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP)
        texture.set_editor_property("srgb", False)
    elif kind == "ORM":
        texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
        texture.set_editor_property("srgb", False)
    elif kind == "Eye":
        texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_BC7)
    unreal.EditorAssetLibrary.save_loaded_asset(texture)
    return texture


def begin(path, blend_mode):
    # Материал пересобирается на месте: экземпляры и код ссылаются на него по пути.
    lib = unreal.MaterialEditingLibrary
    material = unreal.load_asset(path) if unreal.EditorAssetLibrary.does_asset_exist(path) else \
        unreal.AssetToolsHelpers.get_asset_tools().create_asset(path.split("/")[-1], path.rsplit("/", 1)[0], unreal.Material, unreal.MaterialFactoryNew())
    lib.delete_all_material_expressions(material)
    material.set_editor_property("blend_mode", blend_mode)
    return material


def create_monster_material(defaults):
    # Тело существ. Без карт (Maps = 0) — однотонное: цвет, блеск и шероховатость задаёт код, у существа и ладони они
    # почти чёрные. С картами (Maps = 1) — кожа автора: цвет карты, затенённый в щелях, шероховатость и нормали из карт,
    # Color — оттенок. Ambient — своя слабая подсветка кожи: ночью за окном тело не освещает ничто, и без неё любая
    # карта осталась бы чёрной; свет идёт как бы от игрока — грани, повёрнутые к камере, светлее. Rim — холодный
    # ободок по контуру, Fade — проявление и растворение сеткой точек (1 — виден весь, 0 — нет).
    lib = unreal.MaterialEditingLibrary
    material = begin(MATERIAL, unreal.BlendMode.BLEND_MASKED)
    lib.set_material_usage(material, unreal.MaterialUsage.MATUSAGE_SKELETAL_MESH)
    made = []

    def node(kind, **properties):
        result = lib.create_material_expression(material, kind, -400 - 200 * (len(made) % 5), 120 * (len(made) // 5))
        for name, value in properties.items():
            result.set_editor_property(name, value)
        made.append(result)
        return result

    def link(source, target, pin, output=""):
        if not lib.connect_material_expressions(source, output, target, pin):
            raise RuntimeError("M_Monster: не соединился вход " + pin)

    def join(kind, a, b):
        # Умножение или сложение; число вместо узла становится постоянной прямо в узле.
        result = node(kind)
        for value, pin in ((a, "A"), (b, "B")):
            if isinstance(value, (int, float)):
                result.set_editor_property("const_" + pin.lower(), float(value))
            else:
                link(value, result, pin)
        return result

    def blend(a, b, alpha):
        result = node(unreal.MaterialExpressionLinearInterpolate)
        for value, pin in ((a, "A"), (b, "B")):
            if isinstance(value, (int, float)):
                result.set_editor_property("const_" + pin.lower(), float(value))
            else:
                link(value, result, pin)
        link(alpha, result, "Alpha")
        return result

    def channel(source, **which):
        result = node(unreal.MaterialExpressionComponentMask, **dict({"r": False, "g": False, "b": False, "a": False}, **which))
        link(source, result, "")
        return result

    def sample(name, texture, sampler):
        return node(unreal.MaterialExpressionTextureSampleParameter2D, parameter_name=name, texture=texture, sampler_type=sampler)

    def scalar(name, value):
        return node(unreal.MaterialExpressionScalarParameter, parameter_name=name, default_value=value)

    def vector(name, value):
        return node(unreal.MaterialExpressionVectorParameter, parameter_name=name, default_value=value)

    multiply, add = unreal.MaterialExpressionMultiply, unreal.MaterialExpressionAdd
    maps = scalar("Maps", 0.0)
    # Карты цвета и масок по умолчанию нужны только для типа узла: при Maps = 0 они не видны. Нормаль по умолчанию плоская.
    texture = sample("Texture", defaults["BaseColor"], unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    normal = sample("Normal", unreal.load_asset(FLAT_NORMAL), unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
    masks = sample("Masks", defaults["ORM"], unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)

    painted = join(multiply, texture, channel(masks, r=True))
    skin = join(multiply, blend(1.0, painted, maps), vector("Color", unreal.LinearColor(0.02, 0.02, 0.025, 1)))
    roughness = join(multiply, blend(1.0, channel(masks, g=True), maps), scalar("Roughness", 0.9))

    facing = node(unreal.MaterialExpressionDotProduct)
    link(node(unreal.MaterialExpressionPixelNormalWS), facing, "A")
    link(node(unreal.MaterialExpressionCameraVectorWS), facing, "B")
    lit = node(unreal.MaterialExpressionSaturate)
    link(facing, lit, "")
    ambient = join(multiply, join(multiply, skin, scalar("Ambient", 0.0)), lit)
    rim = join(multiply, vector("Rim", unreal.LinearColor(0, 0, 0, 1)), node(unreal.MaterialExpressionFresnel, exponent=3.0))
    dither = node(unreal.MaterialExpressionMaterialFunctionCall, material_function=unreal.load_asset(DITHER))
    fade = scalar("Fade", 1.0)
    if not (lib.connect_material_expressions(fade, "", dither, "Alpha Threshold") or lib.connect_material_expressions(fade, "", dither, "AlphaThreshold")):
        raise RuntimeError("M_Monster: не соединилось растворение")
    # Рассыпание (задача 33, существо): Crumble — от 0 (целое) до 1 (его нет). Модель поделена на кубики CrumbleVoxel см
    # в позе модели (до скелета: куски держатся за тело, как бы оно ни двигалось); у каждого кубика свой шум. Пропадают
    # сверху вниз (от CrumbleTop см над ступнями), с рваной кромкой: доля CrumbleRagged — шум. Числа ставит код тела
    # (Bridge/KrakenParts.cpp); у остальных тел Crumble 0 — ничего не пропадает.
    crumble = node(unreal.MaterialExpressionCustom, description="Crumble", output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT1,
                   code="float3 Cell = floor(Pos / max(Voxel, 0.1));\n"
                        "float Noise = frac(sin(dot(Cell, float3(12.9898, 78.233, 37.719))) * 43758.5453);\n"
                        "float Down = saturate(1 - Pos.z / max(Top, 1));\n"
                        "return lerp(Down, Noise, Ragged) >= Crumble ? 1 : 0;")
    pins = []
    for name in ("Pos", "Crumble", "Top", "Ragged", "Voxel"):
        pin = unreal.CustomInput()
        pin.set_editor_property("input_name", name)
        pins.append(pin)
    crumble.set_editor_property("inputs", pins)
    # Положение в позе модели есть только в вершинном шейдере: в пиксельный его несёт свой интерполятор.
    carried = node(unreal.MaterialExpressionVertexInterpolator)
    link(node(unreal.MaterialExpressionPreSkinnedPosition), carried, "VS")
    link(carried, crumble, "Pos")
    for name, pin, value in (("Crumble", "Crumble", 0.0), ("CrumbleTop", "Top", 195.0), ("CrumbleRagged", "Ragged", 0.6), ("CrumbleVoxel", "Voxel", 7.0)):
        link(scalar(name, value), crumble, pin)
    opacity = join(multiply, dither, crumble)

    for source, pin in ((skin, unreal.MaterialProperty.MP_BASE_COLOR), (roughness, unreal.MaterialProperty.MP_ROUGHNESS),
                        (scalar("Specular", 0.2), unreal.MaterialProperty.MP_SPECULAR), (normal, unreal.MaterialProperty.MP_NORMAL),
                        (join(add, rim, ambient), unreal.MaterialProperty.MP_EMISSIVE_COLOR), (opacity, unreal.MaterialProperty.MP_OPACITY_MASK)):
        if not lib.connect_material_property(source, "", pin):
            raise RuntimeError("M_Monster: не подключился выход")
    lib.recompile_material(material)
    unreal.EditorAssetLibrary.save_loaded_asset(material, False)
    return material


def create_eye_material(texture):
    # Глаз монстра: фото светится само (свет сцены на него не действует), Glow — сила свечения. Вне формы глаза
    # карточка прозрачна (альфа картинки), Fade растворяет её вместе с телом. Двусторонний: второй глаз — зеркальный.
    lib = unreal.MaterialEditingLibrary
    material = begin(EYE_MATERIAL, unreal.BlendMode.BLEND_MASKED)
    material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
    material.set_editor_property("two_sided", True)

    def node(kind, y, **properties):
        result = lib.create_material_expression(material, kind, -500, y)
        for name, value in properties.items():
            result.set_editor_property(name, value)
        return result

    picture = node(unreal.MaterialExpressionTextureSampleParameter2D, 0, parameter_name="Texture", texture=texture,
                   sampler_type=unreal.MaterialSamplerType.SAMPLERTYPE_COLOR)
    glow = node(unreal.MaterialExpressionMultiply, 0)
    seen = node(unreal.MaterialExpressionMultiply, 200)
    dither = node(unreal.MaterialExpressionMaterialFunctionCall, 300, material_function=unreal.load_asset(DITHER))
    ok = lib.connect_material_expressions(picture, "RGB", glow, "A")
    ok &= lib.connect_material_expressions(node(unreal.MaterialExpressionScalarParameter, 100, parameter_name="Glow", default_value=1.0), "", glow, "B")
    ok &= lib.connect_material_expressions(picture, "A", seen, "A")
    ok &= lib.connect_material_expressions(node(unreal.MaterialExpressionScalarParameter, 400, parameter_name="Fade", default_value=1.0), "", seen, "B")
    ok &= lib.connect_material_expressions(seen, "", dither, "Alpha Threshold") or lib.connect_material_expressions(seen, "", dither, "AlphaThreshold")
    ok &= lib.connect_material_property(glow, "", unreal.MaterialProperty.MP_EMISSIVE_COLOR)
    ok &= lib.connect_material_property(dither, "", unreal.MaterialProperty.MP_OPACITY_MASK)
    if not ok:
        raise RuntimeError("Не удалось собрать M_MonsterEye")
    lib.recompile_material(material)
    unreal.EditorAssetLibrary.save_loaded_asset(material, False)


def keep_eyes(path):
    # Глаза монстра проходят мимо материала постобработки. Где на кадре глаз (в трафарете EYE_STENCIL, и его карточка
    # не закрыта ничем ближе), материал отдаёт сам кадр, каким получил: глаз остаётся чистым фото. А там, где материал
    # читает кадр со сдвигом (PSX — из угла своего квадрата, «страх» — красный и зелёный каналы в стороне), точка,
    # попавшая при этом на глаз, читается на своём месте: иначе рядом с маленьким глазом встают его цветные призраки.
    # Маска уже есть — ничего не меняется.
    lib = unreal.MaterialEditingLibrary
    material = unreal.load_asset(path)
    emissive = unreal.MaterialProperty.MP_EMISSIVE_COLOR
    result = lib.get_material_property_input_node(material, emissive)
    if any(isinstance(item, unreal.MaterialExpressionCustom) and item.get_editor_property("description") == "EyeMask"
           for item in lib.get_inputs_for_material_expression(material, result) if item):
        return
    links = []

    def node(kind, **properties):
        made = lib.create_material_expression(material, kind, 600, 0)
        for name, value in properties.items():
            made.set_editor_property(name, value)
        return made

    def link(source, output, target, pin):
        links.append(lib.connect_material_expressions(source, output, target, pin))

    def eye_mask(place=None):
        # 1 — на кадре глаз. place — узел с координатой кадра и его выход: смотреть там, а не в самой точке.
        sources = (("Stencil", unreal.SceneTextureId.PPI_CUSTOM_STENCIL), ("CustomDepth", unreal.SceneTextureId.PPI_CUSTOM_DEPTH),
                   ("SceneDepth", unreal.SceneTextureId.PPI_SCENE_DEPTH))
        pins = []
        for name, _ in sources:
            pin = unreal.CustomInput()
            pin.set_editor_property("input_name", name)
            pins.append(pin)
        mask = node(unreal.MaterialExpressionCustom, description="EyeMask", output_type=unreal.CustomMaterialOutputType.CMOT_FLOAT1,
                    code="return (abs(Stencil.r - %d) < 0.5 && CustomDepth.r < SceneDepth.r + 5) ? 1 : 0;" % EYE_STENCIL, inputs=pins)
        for name, texture_id in sources:
            source = node(unreal.MaterialExpressionSceneTexture, scene_texture_id=texture_id)
            if place:
                link(place[0], place[1], source, "UVs")
            link(source, "", mask, name)
        return mask

    # Чтения кадра со сдвигом: все узлы кадра в графе, у которых координата — не сама точка.
    here = node(unreal.MaterialExpressionScreenPosition)
    seen, queue = set(), [result]
    while queue:
        each = queue.pop()
        if each in seen:
            continue
        seen.add(each)
        inputs = [item for item in lib.get_inputs_for_material_expression(material, each) if item]
        queue.extend(inputs)
        if isinstance(each, unreal.MaterialExpressionSceneTexture) and inputs and                 each.get_editor_property("scene_texture_id") == unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0 and                 not isinstance(inputs[0], (unreal.MaterialExpressionTextureCoordinate, unreal.MaterialExpressionScreenPosition)):
            moved = (inputs[0], lib.get_input_node_output_name_for_material_expression(each, inputs[0]))
            fixed = node(unreal.MaterialExpressionLinearInterpolate)
            link(moved[0], moved[1], fixed, "A")
            link(here, "ViewportUV", fixed, "B")
            link(eye_mask(moved), "", fixed, "Alpha")
            link(fixed, "", each, "UVs")

    # Сам глаз: на выход идёт кадр. Оба входа — три канала цвета: у кадра их четыре, у результата — три или четыре.
    changed = node(unreal.MaterialExpressionComponentMask, r=True, g=True, b=True, a=False)
    link(result, lib.get_material_property_input_node_output_name(material, emissive), changed, "")
    frame = node(unreal.MaterialExpressionComponentMask, r=True, g=True, b=True, a=False)
    link(node(unreal.MaterialExpressionSceneTexture, scene_texture_id=unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0), "Color", frame, "")
    eyes = node(unreal.MaterialExpressionLinearInterpolate)
    link(changed, "", eyes, "A")
    link(frame, "", eyes, "B")
    link(eye_mask(), "", eyes, "Alpha")
    if not all(links) or not lib.connect_material_property(eyes, "", emissive):
        raise RuntimeError("Не удалось вставить маску глаз в " + path)
    lib.recompile_material(material)
    if not unreal.EditorAssetLibrary.save_loaded_asset(material):
        raise RuntimeError("Не удалось сохранить " + path)


def setup():
    library = unreal.EditorAssetLibrary
    lib = unreal.MaterialEditingLibrary
    export_packs()
    subprocess.run(["python", "-I", os.path.abspath(__file__), "prepare"], check=True)

    textures = {}
    for skin, destination, _, normal, _, _, _ in SKINS:
        for kind in ("BaseColor", "ORM") + (("Normal",) if normal else ()):
            textures[skin, kind] = import_texture("T_%s_1K_%s" % (skin, kind), destination + "/Textures", kind)
    first = SKINS[0][0]
    material = create_monster_material({kind: textures[first, kind] for kind in ("BaseColor", "ORM")})

    for skin, destination, _, normal, _, _, _ in SKINS:
        path = "%s/MI_%s" % (destination, skin)
        if library.does_asset_exist(path):
            library.delete_asset(path)
        instance = unreal.AssetToolsHelpers.get_asset_tools().create_asset("MI_" + skin, destination, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
        instance.set_editor_property("parent", material)
        lib.set_material_instance_scalar_parameter_value(instance, "Maps", 1.0)
        lib.set_material_instance_texture_parameter_value(instance, "Texture", textures[skin, "BaseColor"])
        lib.set_material_instance_texture_parameter_value(instance, "Masks", textures[skin, "ORM"])
        if normal:
            lib.set_material_instance_texture_parameter_value(instance, "Normal", textures[skin, "Normal"])
        library.save_loaded_asset(instance)
        unreal.log("Skins: " + path)

    create_eye_material(import_texture(EYE_TEXTURE, "/Game/Surfaces", "Eye"))
    for path in POST:
        keep_eyes(path)

    # Большие карты наборов больше не нужны: в проекте остаются только уменьшенные. Удаляются в самом конце:
    # сразу после выгрузки движок ещё держит их файлы открытыми и убирает карту только из памяти.
    for _, folder, names in PACKS:
        for name in names:
            library.delete_asset("/Game/%s/Textures/%s" % (folder, name))


try:
    import unreal
except ImportError:
    unreal = None

if unreal and os.environ.get("SKINS") == "material":
    # Только M_Monster, на месте (SKINS=material): карты уже в проекте, экземпляры и код ссылаются на материал по пути.
    create_monster_material({kind: unreal.load_asset("/Game/Whisper/Textures/T_Whisper_Body_1K_" + kind) for kind in ("BaseColor", "ORM")})
elif unreal:
    setup()
elif sys.argv[1:2] == ["prepare"]:
    prepare()
else:
    gather()
