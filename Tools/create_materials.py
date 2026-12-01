# Создаёт десять материалов в Content/Surfaces/. Материалы собираются этим скриптом, чтобы их можно было пересоздать
# и объяснить: каждый узел подписан ниже.
#
#   M_Surface  — поверхность кабины с текстурой. Параметры: Texture (цвет), Tint (оттенок), TileCm (ширина повтора, см),
#                Aspect (во сколько раз картинка шире, чем выше); карты скана — Normal и Masks (затенение,
#                шероховатость, металл в одной картинке), Maps (0 — без карт, 1 — с картами), Metal (доля металла);
#                царапины поверх краски — Scratches, ScratchScale, ScratchAmount; Wet (0..1) — мокрая: темнее и глаже.
#                Карты по умолчанию взяты из Content/Fab: сначала Tools/import_fab_surfaces.py, потом этот скрипт.
#   M_Prop     — готовая модель (предмет обстановки) со своей развёрткой. Параметры: Texture, Normal, Masks, Tint.
#   M_Shape    — однотонная деталь кабины или прибора. Параметры: Color, Roughness и Glow: яркий цвет светится
#                сам (лампы, шкалы, горящие кнопки), Glow — во сколько раз свечение сильнее цвета.
#   M_Ocean    — вода за окнами на кольцевой сетке AOcean: волны поднимают сетку, свет неба и луны отражается.
#                Параметры: Wave0..Wave3 (направление, длина, высота, острота), Ripple (размер и сила ряби,
#                где волны сглаживаются, барашки), Travel (путь судна, см), Wake (0..1 — на ходу: пена от носа),
#                WakeSlope, WaterColor, CrestColor, FoamColor, MoonGlint, Noise и параметры неба, как у M_Sky.
#   M_Sky      — небо на сфере вокруг моря: светится само. Параметры: SkyZenith, SkyHorizon, Clouds, MoonDirection,
#                MoonColor, Brightness, Noise. Картинку шума Noise рисует Tools/create_surface_textures.py —
#                сначала он, потом этот скрипт.
#   M_Glass    — стёкла окон (ABridgeWindow): полупрозрачное стекло с грязью, солью, конденсатом и каплями.
#                Параметры: Half (половины сторон стекла, см), Tint, BaseOpacity, SkyColor, Dirt, DirtColor, Salt,
#                SaltColor, EdgeCm, ScratchAmount, Haze, Bend, DropTileCm, RunWidthCm, RunSpeedCm, Fog и Spray
#                (0..1: запотело в тумане, забрызгано на ходу); картинки Stains, Scratches, Drops, Noise.
#                Карту грязи и соли кладёт в проект Tools/import_fab_surfaces.py, картинку капель —
#                Tools/create_surface_textures.py: сначала они, потом этот скрипт.
#   M_Highlight — постобработка: обводка и лёгкая заливка деталей прибора, отмеченных в трафарете
#                (APanelInstrument::ShowHighlight). Параметры: Press, Locked, Guide (цвета трафарета 2, 3 и 4),
#                Width (толщина обводки в долях высоты кадра), Fill (доля цвета на самой детали).
#   M_Rain     — дождь главного меню (AMenuStage): струи падают сами. Параметры: Color, Glow, Roughness, Speed,
#                Height, Fall, Density.
#   M_PauseGrey — постобработка меню паузы: серость расходится от прибора волной по замершему миру (APauseDevice,
#                ABridgePawn::ShowPause). Параметры: Center, Radius, Edge, Amount, Tone, Dim, Crest, Phase, Veil.
#   M_Device   — корпус прибора паузы: краска скана по развёртке детали и царапины до металла поверх.
#                Параметры: Texture, Normal, Masks, Tint, Scratches, ScratchScale, ScratchAmount.
#
# Числа материалов моря задаёт sea.json; формулы волн и неба — код HLSL ниже.
#
# M_Surface кладёт текстуру не по развёртке фигуры, а по координатам точки в кабине. Причина: стена — это куб,
# растянутый в 40 раз в одну сторону, и по развёртке текстура растянулась бы вместе с ним. По координатам
# повтор одинаков на любой детали, а рисунок соседних деталей стены совпадает без шва.
#
# Запуск из корня репозитория (Python-плагин включается только на этот запуск, в проект он не входит):
#   "C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%CD%\Unmoored.uproject" ^
#       -EnablePlugins=PythonScriptPlugin -run=pythonscript -script="%CD%\Tools\create_materials.py"

import unreal

FOLDER = "/Game/Surfaces"
lib = unreal.MaterialEditingLibrary
material = None  # материал, который собирается сейчас


def begin(name):
    global material
    if unreal.EditorAssetLibrary.does_asset_exist(FOLDER + "/" + name):
        unreal.EditorAssetLibrary.delete_asset(FOLDER + "/" + name)
    material = unreal.AssetToolsHelpers.get_asset_tools().create_asset(name, FOLDER, unreal.Material, unreal.MaterialFactoryNew())


def finish():
    lib.recompile_material(material)
    if not unreal.EditorAssetLibrary.save_loaded_asset(material):
        raise RuntimeError("Не удалось сохранить материал " + material.get_name())
    unreal.log("Материал создан: " + material.get_name())


def node(node_class, **properties):
    result = lib.create_material_expression(material, node_class, -900, 0)
    for name, value in properties.items():
        result.set_editor_property(name, value)
    return result


def link(source, target, target_input):
    if not lib.connect_material_expressions(source, "", target, target_input):
        raise RuntimeError("Не удалось соединить узлы: вход " + target_input)


def output(source, material_property):
    if not lib.connect_material_property(source, "", material_property):
        raise RuntimeError("Не удалось подключить выход материала")


def math(node_class, a, b):
    # Сложение, вычитание, умножение или деление. Число вместо узла становится постоянной прямо в узле.
    result = node(node_class)
    for value, pin in ((a, "A"), (b, "B")):
        if isinstance(value, (int, float)):
            result.set_editor_property("const_" + pin.lower(), float(value))
        else:
            link(value, result, pin)
    return result


def channels(source, r=False, g=False, b=False):
    result = node(unreal.MaterialExpressionComponentMask, r=r, g=g, b=b, a=False)
    link(source, result, "")
    return result


def blend(a, b, alpha):
    # Плавный переход от a к b: alpha = 0 — это a, alpha = 1 — это b. Число вместо узла становится постоянной в узле.
    result = node(unreal.MaterialExpressionLinearInterpolate)
    for value, pin in ((a, "A"), (b, "B")):
        if isinstance(value, (int, float)):
            result.set_editor_property("const_" + pin.lower(), float(value))
        else:
            link(value, result, pin)
    link(alpha, result, "Alpha")
    return result


def scalar(name, default):
    return node(unreal.MaterialExpressionScalarParameter, parameter_name=name, default_value=default)


def color(name):
    return node(unreal.MaterialExpressionVectorParameter, parameter_name=name, default_value=unreal.LinearColor(1, 1, 1, 1))


def hidden(name):
    # Четыре числа, по умолчанию нули: пока код их не задал, того, что они включают, нет.
    return node(unreal.MaterialExpressionVectorParameter, parameter_name=name, default_value=unreal.LinearColor(0, 0, 0, 0))


# ---------- M_Surface ----------
GREEN = -1.0             # знак зелёного канала карты нормалей: у сканов Megascans он смотрит вверх по картинке
PLAIN_ROUGHNESS = 0.85   # поверхность без карт матовая: лампа кабины не даёт на ней яркого блика
SCRATCH_COLOR = unreal.LinearColor(0.30, 0.31, 0.33, 0)  # голый металл в царапине
SCRATCH_ROUGHNESS = 0.45
WET_DARKEN = 0.6         # мокрое темнее сухого: цвет умножается на это число
WET_ROUGHNESS = 0.3      # и глаже: шероховатость скана умножается на это число

begin("M_Surface")
material.set_editor_property("tangent_space_normal", False)  # нормаль ниже собирается сразу в осях кабины

# Координаты точки в сантиметрах, делённые на размер повтора: целая часть — номер плитки, дробная — место в ней.
tiles = math(unreal.MaterialExpressionDivide, node(unreal.MaterialExpressionWorldPosition), scalar("TileCm", 100.0))

# Нормаль грани: у грани, которая смотрит вдоль оси, эта координата нормали равна 1 или -1, остальные — 0.
# Модуль и округление дают ровно 0 или 1 — этим числом выбирается, по каким двум координатам из трёх класть картинку:
# грань смотрит вдоль X — по Y и Z, вдоль Y — по X и Z, вверх или вниз — по X и Y.
face_normal = node(unreal.MaterialExpressionVertexNormalWS)
facing = node(unreal.MaterialExpressionAbs)
link(face_normal, facing, "")
chosen = node(unreal.MaterialExpressionRound)
link(facing, chosen, "")
along_x = channels(chosen, r=True)
along_z = channels(chosen, b=True)
on_wall = blend(channels(tiles, r=True, b=True), channels(tiles, g=True, b=True), along_x)
place = blend(on_wall, channels(tiles, r=True, g=True), along_z)

# Картинка может быть не квадратной (доски — 2 на 1 метр). TileCm — ширина повтора; высота повтора меньше
# во столько раз, во сколько картинка шире, чем выше. Это число (Aspect) задаёт код по размеру текстуры.
stretch = node(unreal.MaterialExpressionAppendVector)
link(node(unreal.MaterialExpressionConstant, r=1.0), stretch, "A")
link(scalar("Aspect", 1.0), stretch, "B")
uv = math(unreal.MaterialExpressionMultiply, place, stretch)

# Maps: 0 — карт нет, поверхность плоская и матовая, как однотонная; 1 — нормали, шероховатость и затенение из карт.
maps = scalar("Maps", 0.0)
fab = "/Game/Fab/Megascans/"  # карты по умолчанию нужны только для типа узла: при Maps = 0 они не видны


def sample(name, default, sampler_type):
    result = node(unreal.MaterialExpressionTextureSampleParameter2D, parameter_name=name,
                  texture=unreal.load_asset(default), sampler_type=sampler_type)
    return result


base = node(unreal.MaterialExpressionTextureSample)
link(uv, base, "UVs")
link(node(unreal.MaterialExpressionTextureObjectParameter, parameter_name="Texture"), base, "Tex")

# Картинка масок: красный канал — затенение в щелях, зелёный — шероховатость, синий — металл.
masks = sample("Masks", fab + "Painted_Metal_Sheet/xeutbhl_2K_ORM", unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
link(uv, masks, "UVs")
occlusion = blend(1.0, channels(masks, r=True), maps)
roughness = blend(PLAIN_ROUGHNESS, channels(masks, g=True), maps)
metal = math(unreal.MaterialExpressionMultiply, channels(masks, b=True), scalar("Metal", 0.0))

# Царапины поверх краски: своя картинка со своим повтором. ScratchAmount = 0 — царапин нет.
scratch_map = sample("Scratches", fab + "Densely_Scratched_Metal/slnoebac_2K_Mask", unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
link(math(unreal.MaterialExpressionMultiply, place, scalar("ScratchScale", 1.0)), scratch_map, "UVs")
scratch = math(unreal.MaterialExpressionMultiply, channels(scratch_map, r=True), scalar("ScratchAmount", 0.0))

# Цвет: картинка, умноженная на оттенок и на затенение (рассеянного света в кабине нет, поэтому щели темнит сам цвет).
paint = math(unreal.MaterialExpressionMultiply, math(unreal.MaterialExpressionMultiply, base, color("Tint")), occlusion)
painted = blend(paint, node(unreal.MaterialExpressionConstant3Vector, constant=SCRATCH_COLOR), scratch)
rough = blend(roughness, SCRATCH_ROUGHNESS, scratch)

# Мокрая поверхность (Wet от 0 до 1 — палуба и железо снаружи): вода темнит цвет и сглаживает поверхность, рисунок
# шероховатости скана остаётся — палубный огонь даёт на ней пятна бликов, как на мокром железе.
wet = scalar("Wet", 0.0)
output(blend(painted, math(unreal.MaterialExpressionMultiply, painted, WET_DARKEN), wet), unreal.MaterialProperty.MP_BASE_COLOR)
output(math(unreal.MaterialExpressionMultiply, rough, blend(1.0, WET_ROUGHNESS, wet)), unreal.MaterialProperty.MP_ROUGHNESS)
output(metal, unreal.MaterialProperty.MP_METALLIC)
output(occlusion, unreal.MaterialProperty.MP_AMBIENT_OCCLUSION)

# Нормаль из карты задана относительно картинки: красный канал — наклон вдоль её ширины, зелёный — вдоль высоты,
# синий — от поверхности. Картинка лежит по осям кабины, поэтому и нормаль собирается из этих осей:
# ширина картинки идёт вдоль X (у грани, смотрящей вдоль X, — вдоль Y), высота — вдоль Z (на полу — вдоль Y).
axis_x = node(unreal.MaterialExpressionConstant3Vector, constant=unreal.LinearColor(1, 0, 0, 0))
axis_y = node(unreal.MaterialExpressionConstant3Vector, constant=unreal.LinearColor(0, 1, 0, 0))
axis_z = node(unreal.MaterialExpressionConstant3Vector, constant=unreal.LinearColor(0, 0, 1, 0))
width_axis = blend(blend(axis_x, axis_y, along_x), axis_x, along_z)
height_axis = blend(axis_z, axis_y, along_z)
normal_map = sample("Normal", fab + "Painted_Metal_Sheet/xeutbhl_1K_Normal", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
link(uv, normal_map, "UVs")
bump = blend(axis_z, normal_map, maps)  # без карт — ровно «от поверхности»
tilted = math(unreal.MaterialExpressionAdd,
              math(unreal.MaterialExpressionAdd,
                   math(unreal.MaterialExpressionMultiply, width_axis, channels(bump, r=True)),
                   math(unreal.MaterialExpressionMultiply, height_axis, math(unreal.MaterialExpressionMultiply, channels(bump, g=True), GREEN))),
              math(unreal.MaterialExpressionMultiply, face_normal, channels(bump, b=True)))
normal = node(unreal.MaterialExpressionNormalize)
link(tilted, normal, "")
output(normal, unreal.MaterialProperty.MP_NORMAL)
finish()

# ---------- M_Prop ----------
# Материал готовой модели (предмета обстановки): карты лежат по развёртке самой модели.
begin("M_Prop")
prop_color = node(unreal.MaterialExpressionTextureSampleParameter2D, parameter_name="Texture")
prop_normal = sample("Normal", fab + "Painted_Metal_Sheet/xeutbhl_1K_Normal", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
prop_masks = sample("Masks", fab + "Painted_Metal_Sheet/xeutbhl_2K_ORM", unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
output(math(unreal.MaterialExpressionMultiply, prop_color, color("Tint")), unreal.MaterialProperty.MP_BASE_COLOR)
output(prop_normal, unreal.MaterialProperty.MP_NORMAL)
output(channels(prop_masks, g=True), unreal.MaterialProperty.MP_ROUGHNESS)
output(channels(prop_masks, b=True), unreal.MaterialProperty.MP_METALLIC)
finish()

# ---------- M_Shape ----------
GLOW_FROM = 0.7   # цвет, у которого самая яркая составляющая ниже этого, не светится совсем
GLOW_FULL = 0.9   # а выше этого — светится в полную силу

begin("M_Shape")
shape_color = color("Color")
output(shape_color, unreal.MaterialProperty.MP_BASE_COLOR)
output(scalar("Roughness", 0.6), unreal.MaterialProperty.MP_ROUGHNESS)

# Самая яркая из трёх составляющих цвета. Горящие лампы, шкалы и кнопки в коде приборов заданы яркими цветами
# (0.9 и выше), корпуса и рычажки — тёмными. Поэтому отдельного признака «светится» нет: яркий цвет светится сам,
# а погасшая или мигающая лампа — это просто тёмный цвет.
brightest = node(unreal.MaterialExpressionMax)
red_or_green = node(unreal.MaterialExpressionMax)
link(channels(shape_color, r=True), red_or_green, "A")
link(channels(shape_color, g=True), red_or_green, "B")
link(red_or_green, brightest, "A")
link(channels(shape_color, b=True), brightest, "B")
share = node(unreal.MaterialExpressionSaturate)
link(math(unreal.MaterialExpressionDivide, math(unreal.MaterialExpressionSubtract, brightest, GLOW_FROM), GLOW_FULL - GLOW_FROM), share, "")
glow = math(unreal.MaterialExpressionMultiply, math(unreal.MaterialExpressionMultiply, shape_color, share), scalar("Glow", 3.0))
output(glow, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
finish()

# ---------- Море: M_Ocean и M_Sky ----------
# Числа волн, цвета и луна приходят параметрами из sea.json (их задаёт AOcean в Bridge/Ocean.cpp).
# Формулы написаны на HLSL в узлах Custom: одна волна — одна строка цикла, а не два десятка узлов.
# Всё считается в осях моря: море качается (AOcean поворачивает его), и волны, небо и луна качаются вместе с ним.
NOISE = "/Game/Surfaces/T_SeaNoise"  # рябь, пена и тучи; её рисует Tools/create_surface_textures.py
LOCAL = unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_LOCAL
WORLD = unreal.MaterialVectorCoordTransformSource.TRANSFORMSOURCE_WORLD


def custom(name, code, output_type, inputs):
    # Узел с кодом HLSL. inputs — пары (имя переменной в коде, узел, который её даёт).
    result = node(unreal.MaterialExpressionCustom, code=code, output_type=output_type, description=name)
    pins = []
    for pin_name, _ in inputs:
        pin = unreal.CustomInput()
        pin.set_editor_property("input_name", pin_name)
        pins.append(pin)
    result.set_editor_property("inputs", pins)
    for pin_name, source in inputs:
        # Цвет приходит тремя числами (RGB), а волна, рябь, курс и круг на карте, завеса паузы — четырьмя (RGBA):
        # им нужен и четвёртый.
        output_name = "RGBA" if pin_name.startswith(("Wave", "Ripple", "Course", "Loop", "Veil")) else ""
        if not lib.connect_material_expressions(source, output_name, result, pin_name):
            raise RuntimeError("Не удалось соединить узлы: вход " + pin_name + " узла " + name)
    return result


def transform(source, from_space, to_space):
    # Перевод направления из одних осей в другие: из осей моря в оси мира или обратно.
    result = node(unreal.MaterialExpressionTransform, transform_source_type=from_space,
                  transform_type=unreal.MaterialVectorCoordTransform.TRANSFORM_WORLD if to_space == WORLD else unreal.MaterialVectorCoordTransform.TRANSFORM_LOCAL)
    link(source, result, "")
    return result


# Волны Герстнера: каждая волна — бегущий синус. Точка воды ходит по кругу: поднимается на гребень и сдвигается
# к нему, поэтому гребни острые, а ложбины пологие. Wave0..Wave3: направление (градусы), длина, высота (см), острота.
WAVES = """
float4 W[4] = { Wave0, Wave1, Wave2, Wave3 };
// Точка в осях моря: судно прошло путь (Travel вдоль пути, TravelSide поперёк) и повёрнуто на курс Heading.
// В игре курс и TravelSide — ноль: вода просто сдвинута назад на путь судна. В главном меню судно идёт по кривой.
float hs, hc;
sincos(radians(Heading), hs, hc);
float2 p = float2(Position.x * hc - Position.y * hs, Position.x * hs + Position.y * hc) + float2(Travel, TravelSide);
float fade = saturate(1 - length(Position.xy) / Ripple.z);  // к горизонту волны сглаживаются: там сетка редкая
float3 offset = 0;   // сдвиг точки воды
float2 slope = 0;    // наклон воды вдоль X и Y
float pinch = 0;     // сжатие у гребня: где точки сходятся, гребень острый
float height = 0;    // высота над средним уровнем
float total = 0;     // сумма амплитуд: выше подняться вода не может
for (int i = 0; i < 4; i++)
{
    float k = 6.2831853 / W[i].y;                  // волновое число: 2 пи на длину волны
    float speed = sqrt(980.0 / k);                 // глубокая вода: длинная волна бежит быстрее короткой
    float2 ds = float2(cos(radians(W[i].x)), sin(radians(W[i].x)));    // куда бежит волна в осях моря
    float2 d = float2(ds.x * hc + ds.y * hs, ds.y * hc - ds.x * hs);  // и в осях судна: в них сдвиг и наклон воды
    float f = k * (dot(ds, p) - speed * Time);     // фаза волны в этой точке
    float a = W[i].z * 0.5 * fade;                 // амплитуда — половина высоты
    float q = W[i].w * fade / 4;                   // острота, делённая на четыре волны: гребни не перехлёстываются
    offset += float3(d * (q / k) * cos(f), a * sin(f));
    slope += d * (k * a * cos(f));
    pinch += q * sin(f);
    height += a * sin(f);
    total += a;
}
"""

# Поверхность в точке: нормаль (x и y; z восстанавливается), пена и высота гребня от 0 до 1.
SURFACE = WAVES + """
// Рябь: два слоя одной картинки, крупный и мелкий, бегут в разные стороны. Наклоны — в красном и зелёном канале.
float3 fine = Texture2DSample(Noise, NoiseSampler, p / Ripple.x + Time * float2(0.020, 0.008)).rgb;
float2 ripple = fine.rg + Texture2DSample(Noise, NoiseSampler, float2(p.y, -p.x) / (Ripple.x * 2.3) - Time * 0.013).rg - 1;
ripple = float2(ripple.x * hc + ripple.y * hs, ripple.y * hc - ripple.x * hs);  // из осей моря — в оси судна
float3 n = normalize(float3(-slope - ripple * Ripple.y, 1 - pinch));

// Пена. Пятна — синий канал той же картинки; они привязаны к воде и плывут вместе с ней.
float spots = Texture2DSample(Noise, NoiseSampler, p / (Ripple.x * 6)).b;
float crest = total > 0 ? 0.5 + 0.5 * height / total : 0.5;  // 0 — дно самой глубокой ложбины, 1 — вершина гребня
// Барашки — пятнами на высоких гребнях; вдали их нет: там пена сливалась бы в полосы.
float foam = smoothstep(0.80, 0.97, crest) * smoothstep(0.45, 0.75, spots) * saturate(Ripple.w * 3)
           * saturate(1 - length(Position.xy) / 20000);

// След на ходу: от носа (510 см впереди центра кабины) под углом расходятся два вала, вдоль борта бурлит полоса.
float behind = 510 - Position.x;
float side = abs(Position.y);
float vee = abs(side - (120 + behind * WakeSlope));
float wake = saturate(1 - vee / (60 + behind * 0.08)) * exp(-behind / 4000)
           + saturate(1 - (side - 350) / 300) * saturate(behind / 200);
float lather = 0.4 + spots;
if (Chart > 0.001)
{
    // Вид снаружи (главное меню): из рубки пену у борта видно только рядом, а с высоты она залила бы море до горизонта.
    // Здесь носовые валы короткие, у бортов — тонкая кайма, за кормой (она в 1390 см за носом) — кильватерная струя
    // уже корпуса: тает и сужается за двадцать метров. Рисунок пены мелкий — тот же, что у ряби.
    float astern = max(behind - 1390, 0);
    wake = saturate(1 - vee / (35 + behind * 0.04)) * exp(-behind / 1300) * 0.9
         + saturate(1 - abs(side - 300) / 60) * saturate(behind / 200) * step(astern, 0.5) * 0.75
         + saturate(1 - side / max(230 - astern * 0.06, 70)) * saturate(astern / 80) * exp(-astern / 1000) * 0.85;
    lather = 0.05 + lerp(spots, fine.b, 0.65) * 1.05;
}
foam = max(foam, smoothstep(0.35, 0.8, saturate(wake) * Wake * lather) * (behind > 0));
return float4(n.xy, foam, crest);
"""

# Небо в направлении dir: у горизонта светлее (мгла), к зениту темнее; тучи — пятна шума на плоскости над морем;
# вокруг луны ореол, сама луна — диск около градуса.
SKY = """
float3 sky = lerp(SkyHorizon, SkyZenith, sqrt(saturate(dir.z)));
float cloud = smoothstep(0.45, 0.8, Texture2DSample(Noise, NoiseSampler, dir.xy / (abs(dir.z) + 0.12) * 0.3 + Time * 0.002).b)
            * Clouds * saturate(dir.z * 10);
float moon = saturate(dot(dir, normalize(MoonDirection)));
sky = lerp(sky, SkyHorizon * 0.5, cloud) + MoonColor * (pow(moon, 24) * 0.3 + pow(moon, 300) * 1.5) * (1 - cloud * 0.6);
sky += MoonColor * smoothstep(0.99984, 0.99990, moon) * 4 * (1 - cloud);
"""

# Свет воды, который не зависит от ламп: отражённое небо, лунная дорожка, просвет гребней, пена.
# Лампы (палубный огонь, прожектор) освещают воду обычным светом движка: у воды гладкая поверхность и блик.
LIGHT = """
float3 n = float3(Surface.xy, sqrt(saturate(1 - dot(Surface.xy, Surface.xy))));
float3 v = normalize(View);                       // от воды к глазу, в осях моря
float3 dir = reflect(-v, n);
dir.z = abs(dir.z);                               // отражённый луч не уходит под воду
""" + SKY + """
float fresnel = 0.03 + 0.97 * pow(1 - saturate(dot(n, v)), 4);  // под острым углом вода отражает больше
float3 color = sky * fresnel + MoonColor * MoonGlint * (pow(moon, 250) * 1.5 + pow(moon, 40) * 0.03);  // лунная дорожка
float3 toMoon = normalize(MoonDirection);
color += MoonColor * 0.04 * saturate(dot(n, toMoon) * 2 + 0.1);  // склон, повёрнутый к луне, светлее: видна форма волны
color += CrestColor * pow(Surface.w, 3) * (1.5 - abs(v.z));      // верх волны просвечивает бирюзой, ложбины тёмные
color += CrestColor * 3 * pow(saturate(dot(-v, toMoon)), 6) * Surface.w * Surface.w;  // против луны гребни светятся насквозь
color = lerp(color, FoamColor * (SkyHorizon * 4 + MoonColor * 0.1), Surface.z);  // пена светлеет в свете неба
return color * Brightness;
"""

# Морская карта на воде (главное меню, Chart > 0; в игре Chart = 0 — узел сразу возвращает ноль). Всё нарисовано
# в осях моря и лежит на самой воде: качается с волной, уходит назад вместе с ней, тонет в мгле вдали, пена её закрывает.
#   изобаты — линии уровня выдуманного «дна» (плавное поле из синусов), через 5 м, каждая четвёртая жирнее;
#   глубины — цифры курсивом из картинки знаков (T_ChartMarks): число в клетке — глубина «дна» под ним;
#   роза ветров — оттуда же, изредка;
#   курс — золотой пунктир: та же кривая из двух синусоид, по которой идёт судно (UMenuVoyage::GetCourseSide),
#          или круг (Loop); впереди судна нарисован на AheadCm, позади бледнеет.
# Подписи повёрнуты «верхом» по ChartUp — от камеры меню, она в осях моря не вертится.
MARKS = "/Game/Surfaces/T_ChartMarks"   # её рисует Tools/create_menu_assets.py: клетка цифры 96 x 160, роза 512 x 512 с (0, 256)
CHART = """
if (Chart <= 0.001)
{
    return float3(0, 0, 0);
}
#define ChartDepth(q) (30 + 11 * sin((q).x * 0.0113 + 2.1 * sin((q).y * 0.0071)) + 7 * sin((q).y * 0.0167 + 1.3 * sin((q).x * 0.0093 + 1.7)) + 3 * sin(((q).x + (q).y) * 0.031))
float hs, hc;
sincos(radians(Heading), hs, hc);
float2 p = float2(Position.x * hc - Position.y * hs, Position.x * hs + Position.y * hc) + float2(Travel, TravelSide);  // оси моря, см
float2 m = p * 0.01;                                   // они же в метрах
float foot = max(length(ddx(p)), length(ddy(p)));      // сколько сантиметров воды в одной точке кадра
float range = length(Position.xy);                     // до судна
float close = saturate(1 - (range - 7000) / 9000);      // чернила карты видны вокруг судна и тают вдали

// Изобаты: расстояние до ближайшей линии уровня — по наклону «дна» (разностями).
float d0 = ChartDepth(m);
float2 grad = float2(ChartDepth(m + float2(0.5, 0)) - d0, ChartDepth(m + float2(0, 0.5)) - d0) * 2;
float c = d0 / 5;
float away = abs(frac(c + 0.5) - 0.5) * 5 / max(length(grad), 0.03);               // метров до изобаты
float bold = step(abs(frac(floor(c + 0.5) * 0.25 + 0.5) - 0.5), 0.1);              // каждая четвёртая
float thick = max(0.07 + 0.07 * bold, foot * 0.011);                                 // полуширина линии, м: не тоньше точки кадра
float iso = (1 - smoothstep(thick * 0.5, thick, away)) * (0.55 + 0.45 * bold);

// Глубины: клетка 26 м, в половине клеток — число; цифра 3 x 6,9 м (вытянута от камеры: с её высоты вода сжата).
float2 up = normalize(ChartUp.xy);
float2 right = float2(-up.y, up.x);
float2 cell = floor(p / 2600);
float3 rnd = frac(sin(dot(cell, float2(127.1, 311.7)) + float3(0, 1.3, 2.7)) * 43758.5453);
float2 centre = (cell + 0.3 + 0.4 * rnd.xy) * 2600;
float2 local = float2(dot(p - centre, right), dot(p - centre, up));
float value = clamp(round(ChartDepth(centre * 0.01)), 1, 99);
float tens = floor(value / 10);
float two = step(0.5, tens);                                                        // двузначная глубина — две клетки цифр
float across = local.x / 300 + lerp(0.5, 1, two);
float slot = floor(across);
float digit = two > 0.5 ? (slot < 0.5 ? tens : value - tens * 10) : value;
float2 glyph = float2(frac(across), 0.5 - local.y / 690);
float inside = step(0, slot) * step(slot, two) * step(0, glyph.y) * step(glyph.y, 1) * step(rnd.z, 0.5);
float number = Texture2DSampleLevel(Marks, MarksSampler, (float2(digit, 0) + glyph) * float2(96.0, 160.0) / 1024.0, max(0, log2(foot / 4.35))).r * inside;

// Роза ветров: клетка 240 м, в каждой второй; поперечник 28 м.
float2 big = floor(p / 24000);
float3 rr = frac(sin(dot(big, float2(269.5, 183.3)) + float3(0, 1.7, 3.1)) * 43758.5453);
float2 rc = (big + 0.3 + 0.4 * rr.xy) * 24000;
float2 rl = float2(dot(p - rc, right), dot(p - rc, up)) / 2800;                     // от -0,5 до 0,5 внутри розы
float rose = Texture2DSampleLevel(Marks, MarksSampler, (float2(0, 256) + float2(0.5 + rl.x, 0.5 - rl.y) * 512) / 1024.0, max(0, log2(foot / 5.5))).r
           * step(abs(rl.x), 0.5) * step(abs(rl.y), 0.5) * step(rr.z, 0.5);

// Курс: пунктир 4 м через 3; по кривой — впереди судна на AheadCm, позади бледнеет за 70 м; по кругу — весь.
float cd;
float dash;
float drawn;
if (Loop.w > 0.5)
{
    float2 r = p - Loop.xy;
    cd = abs(length(r) - Loop.z);
    dash = step(frac(atan2(r.y, r.x) * Loop.z / 700), 0.57);
    drawn = 1;
}
else
{
    float w1 = 6.2831853 / CourseA.y;
    float w2 = 6.2831853 / CourseA.w;
    float tilt = CourseA.x * w1 * cos(p.x * w1) + CourseA.z * w2 * cos(p.x * w2);
    cd = abs(p.y - CourseA.x * sin(p.x * w1) - CourseA.z * sin(p.x * w2)) / sqrt(1 + tilt * tilt);
    dash = step(frac(p.x / 700), 0.57);
    float ahead = p.x - Travel;
    drawn = saturate((AheadCm - ahead) / 500) * (ahead > 0 ? 1 : 0.4 * saturate(1 + ahead / 7000));
}
float wide = max(24, foot * 1.5);
float course = (1 - smoothstep(wide * 0.6, wide, cd)) * dash * drawn * saturate(1 - (range - 18000) / 12000) * CourseColor.a;

float3 ink = ChartInk * (iso * 0.55 + number + rose * 0.8) * close;  // крестов сетки на карте нет: так решено в задаче
return (ink + CourseColor.rgb * course) * Chart * (1 - Surface.z);
"""

FLOAT3 = unreal.CustomMaterialOutputType.CMOT_FLOAT3
FLOAT4 = unreal.CustomMaterialOutputType.CMOT_FLOAT4


def sky_inputs(view):
    return [("View", view), ("Time", node(unreal.MaterialExpressionTime)),
            ("Noise", node(unreal.MaterialExpressionTextureObjectParameter, parameter_name="Noise", texture=unreal.load_asset(NOISE))),
            ("SkyZenith", color("SkyZenith")), ("SkyHorizon", color("SkyHorizon")), ("Clouds", scalar("Clouds", 0.5)),
            ("MoonDirection", color("MoonDirection")), ("MoonColor", color("MoonColor")), ("Brightness", scalar("Brightness", 1.0))]


begin("M_Ocean")
material.set_editor_property("tangent_space_normal", False)  # нормаль собирается в осях мира
position = node(unreal.MaterialExpressionLocalPosition, included_offsets=unreal.PositionIncludedOffsets.EXCLUDE_OFFSETS)
course = [("Position", position), ("Travel", scalar("Travel", 0.0)), ("TravelSide", scalar("TravelSide", 0.0)), ("Heading", scalar("Heading", 0.0))]
waves = course + [("Time", node(unreal.MaterialExpressionTime)),
                  ("Wave0", color("Wave0")), ("Wave1", color("Wave1")), ("Wave2", color("Wave2")), ("Wave3", color("Wave3")),
                  ("Ripple", color("Ripple"))]
output(transform(custom("SeaWaves", WAVES + "return offset;", FLOAT3, waves), LOCAL, WORLD), unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)

noise = node(unreal.MaterialExpressionTextureObjectParameter, parameter_name="Noise", texture=unreal.load_asset(NOISE))
chart_share = scalar("Chart", 0.0)  # главное меню: морская карта на воде; по нему же след на ходу — для вида снаружи
surface = custom("SeaSurface", SURFACE, FLOAT4, waves + [("Noise", noise), ("Wake", scalar("Wake", 0.0)), ("WakeSlope", scalar("WakeSlope", 0.7)),
                                                         ("Chart", chart_share)])
normal = custom("SeaNormal", "return float3(Surface.xy, sqrt(saturate(1 - dot(Surface.xy, Surface.xy))));", FLOAT3, [("Surface", surface)])
output(transform(normal, LOCAL, WORLD), unreal.MaterialProperty.MP_NORMAL)

view = transform(node(unreal.MaterialExpressionCameraVectorWS), WORLD, LOCAL)
foam_color = color("FoamColor")
light = custom("SeaLight", LIGHT, FLOAT3, sky_inputs(view) + [("Surface", surface), ("MoonGlint", scalar("MoonGlint", 1.0)),
                                                             ("CrestColor", color("CrestColor")), ("FoamColor", foam_color)])
# Морская карта главного меню — поверх света воды. Chart, ChartInk, CourseColor (альфа — виден ли курс), CourseA (размах
# и длина двух синусоид курса), AheadCm, Loop (середина и радиус круга, 1 — курс по кругу), ChartUp задаёт AOcean.
chart = custom("SeaChart", CHART, FLOAT3, course + [
    ("Surface", surface), ("Marks", node(unreal.MaterialExpressionTextureObjectParameter, parameter_name="Marks", texture=unreal.load_asset(MARKS))),
    ("Chart", chart_share), ("ChartInk", color("ChartInk")), ("CourseColor", color("CourseColor")),
    ("CourseA", color("CourseA")), ("AheadCm", scalar("AheadCm", 0.0)), ("Loop", hidden("Loop")), ("ChartUp", color("ChartUp"))])
output(math(unreal.MaterialExpressionAdd, light, chart), unreal.MaterialProperty.MP_EMISSIVE_COLOR)
foam = channels(surface, b=True)
output(blend(color("WaterColor"), foam_color, foam), unreal.MaterialProperty.MP_BASE_COLOR)
output(blend(0.06, 0.8, foam), unreal.MaterialProperty.MP_ROUGHNESS)  # вода гладкая — лампы дают на ней блик; пена матовая
finish()

begin("M_Sky")
material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_UNLIT)
material.set_editor_property("two_sided", True)  # небо видно изнутри сферы
sky_view = transform(node(unreal.MaterialExpressionCameraVectorWS), WORLD, LOCAL)
output(custom("Sky", "float3 dir = -normalize(View);\n" + SKY + "return sky * Brightness;", FLOAT3, sky_inputs(sky_view)),
       unreal.MaterialProperty.MP_EMISSIVE_COLOR)
finish()

# ---------- M_Glass ----------
# Стекло окна. Затенение «тонкое прозрачное» (Thin Translucent): свет из-за стекла проходит с цветом Tint, а блик лампы
# кабины ложится поверх в полную силу — у обычного полупрозрачного материала блик гас бы вместе с прозрачностью.
# Освещение — в каждой точке (Surface ForwardShading): блик и свет ламп на грязи точные.
# Грязь, соль, конденсат и капли считаются в узле Custom ниже; Fog и Spray каждый кадр задаёт ABridgeWindow.
STAINS = "/Game/Fab/Megascans/Window_Stains/tjrjdgoc_tjzndjzc_1K_Stains"  # красный — потёки, зелёный — кольца высохших брызг
SCRATCHES = "/Game/Fab/Megascans/Densely_Scratched_Metal/slnoebac_2K_Mask"
DROPS = "/Game/Surfaces/T_GlassDrops"
STAIN_TILE_CM = 70     # скан Window Stains — 0,5 x 0,5 м; кладётся крупнее: после PSX мелкие кольца рассыпались бы в шум
SCRATCH_TILE_CM = 100

GLASS = """
// Где точка на стекле: Pane — см от середины стекла (x вправо, y вниз), Pattern — см по всему окну (узоры не повторяются).
float2 edge = max(Half.xy - abs(Pane), 0);  // до боковой кромки и до верхней или нижней, см

// Грязь и соль. Карта скана: красный — потёки грязи, зелёный — кольца соли от высохших брызг. У рамы их больше,
// в углах — ещё больше (складываются обе кромки), у нижней кромки — больше всего: туда стекает вода.
float3 stains = Texture2DSample(Stains, StainsSampler, Pattern / StainTileCm).rgb;
float rim = exp(-edge.x / EdgeCm) + exp(-edge.y / EdgeCm) * (Pane.y > 0 ? 1.5 : 1.0);
float dirt = saturate(stains.r * (0.12 + rim)) * Dirt;  // посередине стекла почти чисто: его протирают
float salt = saturate(stains.g * (0.05 + rim)) * Salt;
float scratch = Texture2DSample(Scratches, ScratchesSampler, Pattern / ScratchTileCm).r * ScratchAmount;

// Капли тумана и брызг — одна картинка в двух размерах: красный и зелёный — наклон поверхности капли,
// синий — с какой влажности она появляется (мелкие раньше крупных), альфа — сама капля.
float4 mist = Texture2DSample(Drops, DropsSampler, Pattern / DropTileCm);
float4 spray = Texture2DSample(Drops, DropsSampler, Pattern / (DropTileCm * 0.8) + 0.37);
float mistDrop = mist.a * smoothstep(mist.b, mist.b + 0.1, Fog * 0.4);  // туман садит только мелкие капли
float sprayDrop = spray.a * smoothstep(spray.b, spray.b + 0.1, Spray * 0.5);  // брызги — капли помельче и пореже: сквозь них видно море
float2 slope = (mist.rg * 2 - 1) * mistDrop + (spray.rg * 2 - 1) * sprayDrop;
float drop = max(mistDrop, sprayDrop);

// Стекающие капли. Стекло поделено на полосы шириной RunWidthCm; в части полос вниз ползёт капля со своей скоростью,
// за ней тянется мокрый след. Чем мокрее стекло, тем больше полос; новая капля проступает плавно.
float2 run = Pattern / RunWidthCm;  // в ширинах полосы, y — вниз
float3 r = frac(sin(floor(run.x) * float3(12.9898, 78.233, 37.719)) * 43758.5453);  // три случайных числа полосы
float flowing = saturate((saturate(Fog * 1.5 - 0.5) + Spray * 0.5 - r.x) * 8);
float lane = frac(run.x) - 0.5 + (r.x - 0.5) * 0.3 + sin(run.y * 1.3 + r.y * 6.3) * 0.08;  // поперёк полосы; путь виляет
float behind = frac((Time * RunSpeedCm / RunWidthCm * (0.5 + r.y) - run.y) / 12 + r.z) * 12;  // вверх от низа капли
float2 body = float2(lane / 0.2, (0.35 - behind) / 0.35);  // капля — эллипс внизу участка, след — выше неё
float head = saturate(1 - dot(body, body)) * flowing;
float trail = saturate(1 - abs(lane) / 0.12) * saturate(1 - (behind - 0.7) / 7) * (behind > 0.7) * flowing;
slope -= body * 0.8 * (head > 0);
drop = max(drop, head);

// Конденсат: в тумане стекло белеет неровно — гуще у нижней кромки и в углах, реже посередине;
// капли и следы стекающих капель его стирают.
float low = saturate(0.5 + Pane.y / (2 * Half.y));                            // 0 — верх стекла, 1 — низ
float corner = saturate(exp(-edge.x / (EdgeCm * 3)) + exp(-edge.y / (EdgeCm * 3)));
float patches = 0.5 + 0.5 * Texture2DSample(Noise, NoiseSampler, Pattern / 70).b;
float haze = Fog * Haze * (0.25 + 0.5 * low + 0.5 * corner) * patches * (1 - drop * 0.8) * (1 - trail);

// Как это видно. Грязь, соль и конденсат — матовая плёнка: её освещают лампы кабины, снаружи подсвечивает небо.
// Капля — линза: в ней перевёрнутый вид из-за стекла (светлое небо — внизу капли), к краю она темнее, а верх капли,
// повёрнутый к лампе кабины, — светлая вода, которую эта лампа освещает: свет погас — погас и он.
// Refract — куда смотрит капля, в долях экрана; Lens — какая часть цвета покрытой точки взята из этого вида.
float bend = saturate(length(slope));
float film = dirt + salt + haze;
float lens = drop * 0.9;
float top = drop * saturate(slope.y * 1.5);
Opacity = saturate(lerp(BaseOpacity + dirt * 0.8 + salt * 0.6 + haze, 1, lens));
float share = lens / max(Opacity, 0.001);
Lens = share * (1 - bend * 0.6);
Refract = slope * Bend * 0.04;
Roughness = lerp(lerp(0.1, 0.6, saturate(film * 2)) + scratch * 0.3, 0.06, drop);  // блики ламп мягкие: не похожи на огни в море
Normal = normalize(float3(-slope * Bend, 1));
Emissive = SkyColor * film * (1 - share);
float3 filmColor = (DirtColor * dirt + SaltColor * (salt + haze)) / max(film, 0.001);
return lerp(filmColor, SaltColor * top * 1.5, share);
"""


def texture(name, path):
    return node(unreal.MaterialExpressionTextureObjectParameter, parameter_name=name, texture=unreal.load_asset(path))


begin("M_Glass")
material.set_editor_property("two_sided", True)  # из рубки видна лицевая сторона, а в главном меню стекло видно и снаружи
material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_TRANSLUCENT)
material.set_editor_property("shading_model", unreal.MaterialShadingModel.MSM_THIN_TRANSLUCENT)
material.set_editor_property("translucency_lighting_mode", unreal.TranslucencyLightingMode.TLM_SURFACE_PER_PIXEL_LIGHTING)
glass = custom("Glass", GLASS, FLOAT3, [
    ("Pane", node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=0)),
    ("Pattern", node(unreal.MaterialExpressionTextureCoordinate, coordinate_index=1)),
    ("Half", color("Half")), ("Time", node(unreal.MaterialExpressionTime)),
    ("Stains", texture("Stains", STAINS)), ("StainTileCm", node(unreal.MaterialExpressionConstant, r=STAIN_TILE_CM)),
    ("Scratches", texture("Scratches", SCRATCHES)), ("ScratchTileCm", node(unreal.MaterialExpressionConstant, r=SCRATCH_TILE_CM)),
    ("Drops", texture("Drops", DROPS)), ("Noise", texture("Noise", NOISE)),
    ("Fog", scalar("Fog", 0.0)), ("Spray", scalar("Spray", 0.0)),
    ("Dirt", scalar("Dirt", 0.5)), ("DirtColor", color("DirtColor")), ("Salt", scalar("Salt", 0.5)), ("SaltColor", color("SaltColor")),
    ("EdgeCm", scalar("EdgeCm", 8.0)), ("ScratchAmount", scalar("ScratchAmount", 0.3)), ("Haze", scalar("Haze", 0.5)),
    ("Bend", scalar("Bend", 1.0)), ("DropTileCm", scalar("DropTileCm", 24.0)), ("RunWidthCm", scalar("RunWidthCm", 3.0)),
    ("RunSpeedCm", scalar("RunSpeedCm", 4.0)), ("BaseOpacity", scalar("BaseOpacity", 0.03)), ("SkyColor", color("SkyColor"))])

# Кроме цвета, узел отдаёт ещё шесть значений — каждое своим выходом с тем же именем, что и в коде выше.
extra = []
for name, kind in (("Opacity", unreal.CustomMaterialOutputType.CMOT_FLOAT1), ("Roughness", unreal.CustomMaterialOutputType.CMOT_FLOAT1),
                   ("Normal", FLOAT3), ("Emissive", FLOAT3), ("Refract", unreal.CustomMaterialOutputType.CMOT_FLOAT2),
                   ("Lens", unreal.CustomMaterialOutputType.CMOT_FLOAT1)):
    pin = unreal.CustomOutput()
    pin.set_editor_property("output_name", name)
    pin.set_editor_property("output_type", kind)
    extra.append(pin)
glass.set_editor_property("additional_outputs", extra)
output(glass, unreal.MaterialProperty.MP_BASE_COLOR)
for name, material_property in (("Opacity", unreal.MaterialProperty.MP_OPACITY), ("Roughness", unreal.MaterialProperty.MP_ROUGHNESS),
                                ("Normal", unreal.MaterialProperty.MP_NORMAL)):
    if not lib.connect_material_property(glass, name, material_property):
        raise RuntimeError("Не удалось подключить выход " + name)

# Вид сквозь каплю: кадр за стеклом, взятый со сдвигом Refract, в доле Lens, плюс свечение плёнки.
behind = node(unreal.MaterialExpressionSceneColor, input_mode=unreal.MaterialSceneAttributeInputMode.OFFSET_FRACTION)
through = node(unreal.MaterialExpressionMultiply)
glow = node(unreal.MaterialExpressionAdd)
for source, source_pin, target, target_pin in ((glass, "Refract", behind, "OffsetFraction"), (behind, "RGB", through, "A"),
                                               (glass, "Lens", through, "B"), (glass, "Emissive", glow, "A"), (through, "", glow, "B")):
    if not lib.connect_material_expressions(source, source_pin, target, target_pin):
        raise RuntimeError("Не удалось соединить узлы: " + source_pin + " -> " + target_pin)
output(glow, unreal.MaterialProperty.MP_EMISSIVE_COLOR)

# Цвет чистого стекла на просвет — в особый выход тонкого прозрачного затенения.
thin = node(unreal.MaterialExpressionThinTranslucentMaterialOutput)
link(color("Tint"), thin, "TransmittanceColor")
finish()


# ---------- M_Highlight ----------
# Числа трафарета: 2 — прибор под курсором можно нажать (Press), 3 — сейчас нельзя или щелчок не прошёл (Locked),
# 4 — подсказка, куда идти (Guide); 1 занят надписями (UPanelText). Те же числа — EHighlight в Instruments/PanelInstrument.h.
# Цвет каждого числа — параметр того же имени, его каждый кадр задаёт ABridgePawn: чёрный — не видно.
# Стоит после тонмаппинга, перед PSX (приоритет -1, PSX — 0): обводку укрупняет та же пикселизация, что и весь кадр.
HIGHLIGHT = """
// Входы Stencil, CustomDepth и SceneDepth — эти картинки в самой точке; соседние точки берёт SceneTextureFetch.
float3 Colors[3] = { Press, Locked, Guide };
int Own = (int)round(Stencil.r) - 2;
if (Own >= 0 && Own < 3 && CustomDepth.r <= SceneDepth.r + 1)
{
    // Сама деталь, и её ничто не закрывает: лёгкая заливка её цветом.
    return Scene.rgb + Colors[Own] * Fill;
}
// Рядом с деталью — обводка: 8 точек по кругу. Это весь расход прохода (8 чтений трафарета на точку кадра), поэтому точек мало.
// Обводка видна, только если деталь ближе того, что в этой точке кадра: что закрывает деталь, закрывает и её обводку.
float Radius = max(1.0, Width * View.ViewSizeAndInvSize.y);
float3 Edge = 0;
for (int Step = 0; Step < 8; Step++)
{
    float2 Offset = float2(cos(Step * 0.7854), sin(Step * 0.7854)) * Radius;
    int Index = (int)round(SceneTextureFetch(PPI_CustomStencil, Offset).r) - 2;
    if (Index >= 0 && Index < 3 && SceneTextureFetch(PPI_CustomDepth, Offset).r < SceneDepth.r + 1)
    {
        Edge = max(Edge, Colors[Index]);
    }
}
return Scene.rgb + Edge;
"""

begin("M_Highlight")
material.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
material.set_editor_property("blendable_location", unreal.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)
material.set_editor_property("blendable_priority", -1)


def scene_texture(texture_id):
    return node(unreal.MaterialExpressionSceneTexture, scene_texture_id=texture_id)


def hidden_color(name):
    # Цвет обводки по умолчанию чёрный: пока код не задал цвет, обводки нет.
    return node(unreal.MaterialExpressionVectorParameter, parameter_name=name, default_value=unreal.LinearColor(0, 0, 0, 1))


frame = custom("Highlight", HIGHLIGHT, FLOAT3, [
    ("Scene", scene_texture(unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0)),
    ("Stencil", scene_texture(unreal.SceneTextureId.PPI_CUSTOM_STENCIL)),
    ("CustomDepth", scene_texture(unreal.SceneTextureId.PPI_CUSTOM_DEPTH)),
    ("SceneDepth", scene_texture(unreal.SceneTextureId.PPI_SCENE_DEPTH)),
    ("Press", hidden_color("Press")), ("Locked", hidden_color("Locked")), ("Guide", hidden_color("Guide")),
    ("Width", scalar("Width", 0.004)), ("Fill", scalar("Fill", 0.1))])
output(frame, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
finish()


# ---------- M_Rain ----------
# Дождь главного меню: тонкие струи, все — один UInstancedStaticMeshComponent (AMenuStage). Струя падает сама: её место
# вдоль Fall — время плюс случайное число экземпляра, по кругу в пределах Height. Освещается, как любая фигура (огни
# судна выхватывают струи из темноты), и чуть светится сама: пелену видно везде.
# Параметры: Color, Glow, Roughness, Speed (см/с), Height (см), Fall (куда падает: наклон от ветра и хода, z = -1),
# Density (0..1: какая доля струй видна).
FLOAT1 = unreal.CustomMaterialOutputType.CMOT_FLOAT1

begin("M_Rain")
material.set_editor_property("used_with_instanced_static_meshes", True)
material.set_editor_property("two_sided", True)
material.set_editor_property("blend_mode", unreal.BlendMode.BLEND_MASKED)
rain_color = color("Color")
output(rain_color, unreal.MaterialProperty.MP_BASE_COLOR)
output(scalar("Roughness", 0.25), unreal.MaterialProperty.MP_ROUGHNESS)
output(math(unreal.MaterialExpressionMultiply, rain_color, scalar("Glow", 0.02)), unreal.MaterialProperty.MP_EMISSIVE_COLOR)
streak = node(unreal.MaterialExpressionPerInstanceRandom)
fall = custom("RainFall", "return Fall * (frac(Time * Speed / Height + Random) * Height);", FLOAT3,
              [("Time", node(unreal.MaterialExpressionTime)), ("Speed", scalar("Speed", 900.0)), ("Height", scalar("Height", 2400.0)),
               ("Fall", color("Fall")), ("Random", streak)])
output(fall, unreal.MaterialProperty.MP_WORLD_POSITION_OFFSET)
seen = custom("RainDensity", "return step(frac(Random * 7.31), Density);", FLOAT1, [("Random", streak), ("Density", scalar("Density", 1.0))])
output(seen, unreal.MaterialProperty.MP_OPACITY_MASK)
finish()


# ---------- M_PauseGrey ----------
# Меню паузы: когда ЖК прибора включается, от него волной расходится серость — замерший мир вокруг сереет
# (радиус каждый кадр ставит ABridgePawn::ShowPause по APauseDevice). Сам прибор (трафарет DEVICE_STENCIL) и его ЖК
# (карточка надписи, трафарет 1, у самой камеры) остаются цветными. Стоит первым после тонмаппинга (приоритет -3):
# PSX и обводка приборов ложатся поверх серого мира, как обычно.
# Параметры: Center (где прибор в кадре, UV), Radius и Edge (в высотах кадра), Amount (0..1), Tone (оттенок серого),
# Dim (насколько серый мир темнее), Crest (светлое кольцо на фронте волны), Phase (фронт чуть гуляет),
# Veil (цвет и доля): чем закрыт мир вместо затемнения камеры и век сцены — затемнение камеры закрыло бы и прибор.
DEVICE_STENCIL = 6   # то же число — DeviceStencil в Menu/PauseDevice.cpp (1 — надписи панелей, 2-4 — обводка, 5 — глаза)
DEVICE_NEAR_CM = 14  # ЖК прибора — надпись (трафарет 1) ближе этого к камере: надписи кабины дальше
GREY = """
bool own = abs(Stencil.r - %d) < 0.5 || (abs(Stencil.r - 1) < 0.5 && CustomDepth.r < %d);
if (own && CustomDepth.r <= SceneDepth.r + 1)
{
    return Scene.rgb;
}
float2 size = View.ViewSizeAndInvSize.xy;
float2 from = (UV - Center.xy) * float2(size.x / size.y, 1);
float away = length(from);
float turn = atan2(from.y, from.x);
float front = Radius * (1 + 0.02 * sin(turn * 5 + Phase) + 0.012 * sin(turn * 11 - Phase * 1.7));
float grey = smoothstep(front, front - Edge, away) * Amount;
float ring = exp(-pow((away - front) / max(Edge * 0.5, 0.001), 2)) * step(0.001, Radius) * Crest * Amount;
float luma = dot(Scene.rgb, float3(0.299, 0.587, 0.114));
float3 world = lerp(Scene.rgb, luma * Tone, grey) * (1 - Dim * grey) + luma * ring;
return lerp(world, Veil.rgb, Veil.a);
""" % (DEVICE_STENCIL, DEVICE_NEAR_CM)

begin("M_PauseGrey")
material.set_editor_property("material_domain", unreal.MaterialDomain.MD_POST_PROCESS)
material.set_editor_property("blendable_location", unreal.BlendableLocation.BL_SCENE_COLOR_AFTER_TONEMAPPING)
material.set_editor_property("blendable_priority", -3)
grey = custom("PauseGrey", GREY, FLOAT3, [
    ("Scene", scene_texture(unreal.SceneTextureId.PPI_POST_PROCESS_INPUT0)),
    ("Stencil", scene_texture(unreal.SceneTextureId.PPI_CUSTOM_STENCIL)),
    ("CustomDepth", scene_texture(unreal.SceneTextureId.PPI_CUSTOM_DEPTH)),
    ("SceneDepth", scene_texture(unreal.SceneTextureId.PPI_SCENE_DEPTH)),
    ("UV", node(unreal.MaterialExpressionScreenPosition)),
    ("Center", color("Center")), ("Radius", scalar("Radius", 0.0)), ("Edge", scalar("Edge", 0.12)), ("Amount", scalar("Amount", 1.0)),
    ("Tone", color("Tone")), ("Dim", scalar("Dim", 0.25)), ("Crest", scalar("Crest", 0.2)), ("Phase", scalar("Phase", 0.0)),
    ("Veil", hidden("Veil"))])
output(grey, unreal.MaterialProperty.MP_EMISSIVE_COLOR)
finish()


# ---------- M_Device ----------
# Корпус прибора паузы (APauseDevice). Прибор ходит перед камерой и поворачивается, поэтому карты лежат по развёртке
# самой детали (её считает код прибора), а не по координатам кабины, как у M_Surface: там рисунок поплыл бы по корпусу.
# Краска — скан с оттенком, затенённый в щелях; поверх — царапины до голого металла, своя картинка со своим повтором.
begin("M_Device")
device_uv = node(unreal.MaterialExpressionTextureCoordinate)
device_color = node(unreal.MaterialExpressionTextureSampleParameter2D, parameter_name="Texture")
device_normal = sample("Normal", fab + "Painted_Metal_Sheet/xeutbhl_1K_Normal", unreal.MaterialSamplerType.SAMPLERTYPE_NORMAL)
device_masks = sample("Masks", fab + "Painted_Metal_Sheet/xeutbhl_2K_ORM", unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
device_scratch_map = sample("Scratches", fab + "Densely_Scratched_Metal/slnoebac_2K_Mask", unreal.MaterialSamplerType.SAMPLERTYPE_MASKS)
link(math(unreal.MaterialExpressionMultiply, device_uv, scalar("ScratchScale", 1.0)), device_scratch_map, "UVs")
device_scratch = math(unreal.MaterialExpressionMultiply, channels(device_scratch_map, r=True), scalar("ScratchAmount", 0.0))
device_paint = math(unreal.MaterialExpressionMultiply, math(unreal.MaterialExpressionMultiply, device_color, color("Tint")), channels(device_masks, r=True))
output(blend(device_paint, node(unreal.MaterialExpressionConstant3Vector, constant=SCRATCH_COLOR), device_scratch), unreal.MaterialProperty.MP_BASE_COLOR)
output(blend(channels(device_masks, g=True), SCRATCH_ROUGHNESS, device_scratch), unreal.MaterialProperty.MP_ROUGHNESS)
output(device_normal, unreal.MaterialProperty.MP_NORMAL)
finish()
