# Готовит и кладёт в проект модели переделки рубки (docs/bridge-redesign.md, раздел 7; источники — в README.md).
#
# Работает в два приёма, как Tools/import_fab_props.py, но у модели может быть несколько материалов.
#   1. Blender 5.2 открывает исходник из Saved\ModelSource\<папка>\ (архивы распакованы в unpacked\ рядом с архивом),
#      оставляет нужные части, переносит их так, чтобы ось подвижной части (рычажок тумблера, петли дверцы) была
#      в нуле, пишет FBX и карты каждого материала 1K в Saved\FabPreparedProps\<папка в Content>\: цвет, нормали
#      и маски (красный канал белый, зелёный — шероховатость, синий — металл, как у поверхностей).
#      "C:\Program Files\Blender Foundation\Blender 5.2\blender.exe" -b --factory-startup --python Tools\import_bridge_models.py
#   2. Тот же скрипт из движка импортирует FBX и карты в Content\Fab\<папка>\, создаёт на каждый материал экземпляр
#      M_Prop (MI_<папка>_<материал>), ставит их на модели по имени слота и пишет в лог размеры каждой части.
#      "C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%CD%\Unmoored.uproject" ^
#          -EnablePlugins=PythonScriptPlugin -run=pythonscript -script="%CD%/Tools/import_bridge_models.py"
# M_Prop создаёт Tools/create_materials.py. Переменная окружения MODELS (папки в Content через запятую) ограничивает
# оба приёма этими моделями. В рабочем дереве git (git worktree) папки Saved\ModelSource нет: на время создать ссылку
# cmd /c mklink /J Saved\ModelSource D:\Unmoored\Saved\ModelSource и потом убрать её (cmd /c rmdir Saved\ModelSource).

import os

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
SOURCE = os.path.join(ROOT, "Saved", "ModelSource")
PREPARED = os.path.join(ROOT, "Saved", "FabPreparedProps")
SIZE = 1024

# Папка в Content, исходник, оттенок M_Prop (тёмная кабина: светлое притемнено) и что сделать с моделью в Blender.
# Части: имя меша в Content -> куски исходника (начала имён объектов). Ось — точка исходника (метры Blender),
# которая станет нулём модели; у подвижной части это её ось вращения или хода.
MODELS = [
    # Тумблеры, кнопки, рычаг (Sketchfab, CC BY 4.0). Четыре узла, у каждого своя ось — начало его подвижной части.
    {"folder": "Bumstrum_Switchers", "source": "switchers/unpacked/scene.gltf", "tint": (0.85, 0.85, 0.85),
     "groups": [
         {"pivot": "switch", "parts": {"ToggleBase": ["switchsmall_"], "ToggleLever": ["switch_"]}},
         {"pivot": "handle", "parts": {"KnifeBase": ["lever_"], "KnifeHandle": ["handle_"]}},
         {"pivot": "button", "parts": {"BigButtonBase": ["bigbutton_"], "BigButtonCap": ["button_"]}},
         {"pivot": "buttonswitch", "parts": {"TwoButtonBase": ["buttonswitch_"], "TwoButtonRed": ["button1_"], "TwoButtonBlue": ["button2_"]}},
     ]},
    # Щиток (Sketchfab, CC BY 4.0): из набора взят только главный шкаф с проводкой внутри и его дверца; второй шкаф,
    # трубы, табличка и стекло — нет. Дверца в модели открыта на 90°: здесь она закрыта, а её ось — петли.
    {"folder": "Zhecheva_Breaker_Panel", "source": "breaker-panel-box/unpacked/scene.gltf", "tint": (0.80, 0.80, 0.80),
     "breaker": True},
    # Экран радара из набора (Sketchfab, CC BY 4.0): только «Radar Ekran», ноль — середина низа подставки. Грани в наборе
    # вывернуты наружу изнанкой (на Sketchfab это не видно: там обе стороны): здесь они развёрнуты (flip).
    {"folder": "FevziBeydili_Radar_Screen", "source": "radar-sonar-screens/radar_sonar_screens_1k.glb", "tint": (0.55, 0.55, 0.52), "flip": True,
     "groups": [{"pivot": "bottom", "parts": {"RadarScreen": ["Radar Ekran"]}}]},
    # Пост «Эфир» (Sketchfab, CC BY 4.0). Ноль большого монитора — середина нижней кромки переда («front»): так его ставит
    # прибор. Модель из одной части движок называет по папке, из нескольких — по частям. Экран с нарисованным в текстуре
    # текстом не взят (у терминала это отдельный кусок): его рисует игра.
    # Терминал: корпус с рамкой экрана — большой монитор, клавиатура — отдельно (на столешнице); витой шнур не взят.
    {"folder": "NoMoreFeelings_Vintage_Terminal", "source": "vintage-terminal/unpacked/scene.gltf", "tint": (0.75, 0.74, 0.70),
     "groups": [{"pivot": "front", "parts": {"TaskTerminal": ["Object_6", "Object_4"]}},
                {"pivot": "bottom", "parts": {"TaskKeyboard": ["Object_2", "Object_7"]}}]},
    # Декор «Эфира»: военный терминал Ericsson, радиостанция Ra 801 MT и телеграфный ключ (все куски ключа — одна модель).
    {"folder": "LuddePudde_Ericsson_Terminal", "source": "ericsson-terminal/unpacked/scene.gltf", "tint": (0.55, 0.55, 0.55),
     "groups": [{"pivot": "bottom", "parts": {"EricssonTerminal": ["defaultMaterial"]}}]},
    {"folder": "LuddePudde_Ra801", "source": "ra-801-mt/unpacked/scene.gltf", "tint": (1.0, 1.0, 1.0),
     "groups": [{"pivot": "bottom", "parts": {"Ra801": ["Box001"]}}]},
    {"folder": "GRPM_Telegraph_Key", "source": "telegraph-key/unpacked/scene.gltf", "tint": (0.85, 0.85, 0.85),
     "groups": [{"pivot": "bottom", "parts": {"TelegraphKey": [""]}}]},
]

# Щиток: куски внутри шкафа (метры исходника) и дверца; петли — у левой передней кромки шкафа.
BREAKER_CABINET = ((-0.245, -0.07, 0.685), (0.07, 0.095, 1.2))
BREAKER_DOOR = ((-0.285, -0.37, 0.685), (-0.255, -0.05, 1.18))
BREAKER_HINGE = (-0.27, -0.063, 0.693)


def chosen():
    names = [name for name in os.environ.get("MODELS", "").split(",") if name]
    return [model for model in MODELS if not names or model["folder"] in names]


# ---------- 1. Blender ----------

def prepare_all():
    import math
    import bpy
    from mathutils import Matrix

    for model in chosen():
        bpy.ops.wm.read_factory_settings(use_empty=True)
        source = os.path.join(SOURCE, model["source"])
        if source.lower().endswith(".fbx"):
            bpy.ops.import_scene.fbx(filepath=source)
        else:
            bpy.ops.import_scene.gltf(filepath=source)
        # Все трансформации — в вершины, иерархии нет: дальше всё в метрах исходника.
        meshes = [obj for obj in bpy.data.objects if obj.type == "MESH"]
        turn = Matrix.Rotation(math.radians(model.get("turn", 0)), 4, "Z")
        for obj in meshes:
            obj.data = obj.data.copy()
            obj.data.transform(turn @ obj.matrix_world)
            obj.parent = None
            obj.matrix_world.identity()
        result = prepare_breaker(meshes) if model.get("breaker") else prepare_groups(model, meshes)
        for obj in [obj for obj in bpy.data.objects if obj not in result]:
            bpy.data.objects.remove(obj)
        folder = os.path.join(PREPARED, model["folder"])
        os.makedirs(folder, exist_ok=True)
        save_maps(result, model["folder"], folder)
        bpy.ops.object.select_all(action="DESELECT")
        for obj in result:
            obj.select_set(True)
        bpy.ops.export_scene.fbx(filepath=os.path.join(folder, model["folder"] + ".fbx"), use_selection=True,
                                 object_types={"MESH"}, mesh_smooth_type="FACE", add_leaf_bones=False, path_mode="STRIP")
        print("Готово: %s, части %s" % (model["folder"], [obj.name for obj in result]))


def prepare_groups(model, meshes):
    import bpy
    from mathutils import Matrix, Vector

    # Узлы без сетки (оси) живут дольше сеток: начала берём до склейки.
    empties = {obj.name.split(".")[0]: obj.matrix_world.translation.copy() for obj in bpy.data.objects if obj.type == "EMPTY"}
    result = []
    for group in model["groups"]:
        joined = {}
        for name, prefixes in group["parts"].items():
            pieces = [obj for obj in bpy.data.objects if obj.type == "MESH" and any(obj.name.startswith(prefix) for prefix in prefixes)]
            if not pieces:
                raise RuntimeError("Нет частей %s для %s" % (prefixes, name))
            joined[name] = join(pieces, name)
            if model.get("flip"):
                joined[name].data.flip_normals()
            if model.get("decimate"):
                modifier = joined[name].modifiers.new("Decimate", "DECIMATE")
                modifier.ratio = model["decimate"]
                bpy.context.view_layer.objects.active = joined[name]
                bpy.ops.object.modifier_apply(modifier=modifier.name)
        if group["pivot"] == "origin":
            pivot = Vector()
        elif group["pivot"] == "bottom":
            box = bounds(list(joined.values()))
            pivot = Vector(((box[0].x + box[1].x) / 2, (box[0].y + box[1].y) / 2, box[0].z))
        elif group["pivot"] == "front":
            # Перед модели в Blender смотрит вдоль -Y: ноль — середина нижней кромки переда.
            box = bounds(list(joined.values()))
            pivot = Vector(((box[0].x + box[1].x) / 2, box[0].y, box[0].z))
        else:
            pivot = empties[group["pivot"]]
        for obj in joined.values():
            obj.data.transform(Matrix.Translation(-pivot))
            result.append(obj)
    return result


def prepare_breaker(meshes):
    from mathutils import Matrix, Vector

    # Дверца — копия общего меша шкафов, обрезанная до неё; копию берём до обрезки шкафа.
    door_source = [obj for obj in meshes if obj.name.startswith("UnicueTexture_tile")][0]
    door = crop(door_source.copy(), BREAKER_DOOR, door_source.data.copy())
    cabinet = [crop(obj, BREAKER_CABINET) for obj in meshes if not obj.name.startswith("UnicueTexture_Glass")]
    cabinet = [obj for obj in cabinet if obj]
    hinge = Vector(BREAKER_HINGE)
    # Дверца закрыта: поворот на 90° вокруг вертикали через петли.
    door.data.transform(Matrix.Translation(hinge) @ Matrix.Rotation(1.5707963, 4, "Z") @ Matrix.Translation(-hinge))
    body = join(cabinet, "BreakerCabinet")
    door.name = "BreakerDoor"
    for obj in (body, door):
        obj.data.transform(Matrix.Translation(-hinge))
    return [body, door]


def crop(obj, box, data=None):
    """Оставляет грани, середины которых внутри коробки box (метры). Пусто — None."""
    import bmesh
    import bpy
    if data is not None:
        obj.data = data
        bpy.context.scene.collection.objects.link(obj)
    lo, hi = box
    bm = bmesh.new()
    bm.from_mesh(obj.data)
    outside = [face for face in bm.faces if not all(lo[k] <= face.calc_center_median()[k] <= hi[k] for k in range(3))]
    bmesh.ops.delete(bm, geom=outside, context="FACES")
    empty = len(bm.faces) == 0
    bm.to_mesh(obj.data)
    bm.free()
    return None if empty else obj


def join(pieces, name):
    import bpy
    bpy.ops.object.select_all(action="DESELECT")
    for obj in pieces:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = pieces[0]
    if len(pieces) > 1:
        bpy.ops.object.join()
    obj = bpy.context.view_layer.objects.active
    obj.name = name
    obj.data.name = name
    return obj


def bounds(objs):
    from mathutils import Vector
    points = [v.co for obj in objs for v in obj.data.vertices]
    return (Vector((min(p.x for p in points), min(p.y for p in points), min(p.z for p in points))),
            Vector((max(p.x for p in points), max(p.y for p in points), max(p.z for p in points))))


def save_maps(objs, prefix, folder):
    """Карты каждого материала частей: цвет, нормали и маски 1K."""
    import numpy

    done = set()
    for obj in objs:
        for material in obj.data.materials:
            if not material or material.name in done or not material.use_nodes:
                continue
            done.add(material.name)
            bsdf = next((node for node in material.node_tree.nodes if node.type == "BSDF_PRINCIPLED"), None)
            if bsdf is None:
                continue
            color = image_of(bsdf.inputs["Base Color"])
            normal = image_of(bsdf.inputs["Normal"])
            rough = image_of(bsdf.inputs["Roughness"]) or named(material, "Roughness")
            metal = image_of(bsdf.inputs["Metallic"]) or named(material, "Metallic")
            base = pixels(color, bsdf.inputs["Base Color"].default_value[:3])
            masks = numpy.ones((SIZE, SIZE, 3), numpy.float32)
            masks[..., 1] = channel(rough, bsdf.inputs["Roughness"].default_value)
            masks[..., 2] = channel(metal, bsdf.inputs["Metallic"].default_value)
            flat = numpy.zeros((SIZE, SIZE, 3), numpy.float32)
            flat[...] = (0.5, 0.5, 1.0)
            for image, kind in ((base, "BaseColor"), (pixels(normal, None) if normal else flat, "Normal"), (masks, "ORM")):
                write(image, os.path.join(folder, "%s_%s_1K_%s.png" % (prefix, safe(material.name), kind)))


def safe(name):
    return "".join(c if c.isalnum() else "_" for c in name)


def image_of(socket):
    """Картинка, из которой берётся вход, и её канал: через «Separate Color» и «Normal Map»."""
    if not socket.is_linked:
        return None
    link = socket.links[0]
    node = link.from_node
    if node.type == "TEX_IMAGE":
        return (node.image, None) if node.image else None
    if node.type in ("SEPARATE_COLOR", "SEPRGB"):
        found = image_of(node.inputs[0])
        return (found[0], {"Red": 0, "Green": 1, "Blue": 2, "R": 0, "G": 1, "B": 2}[link.from_socket.name]) if found else None
    for entry in node.inputs:
        if entry.is_linked:
            return image_of(entry)
    return None


def named(material, word):
    """В FBX набора карта металла подключена не к «Metallic»: ищем её по имени файла."""
    for node in material.node_tree.nodes:
        if node.type == "TEX_IMAGE" and node.image and word.lower() in (node.image.filepath + node.image.name).lower():
            return (node.image, 0)
    return None


def pixels(found, fallback):
    import numpy
    if not found:
        image = numpy.zeros((SIZE, SIZE, 3), numpy.float32)
        image[...] = fallback
        return image
    image = found[0]
    if image.size[0] != SIZE or image.size[1] != SIZE:
        image.scale(SIZE, SIZE)
    data = numpy.empty(SIZE * SIZE * 4, numpy.float32)
    image.pixels.foreach_get(data)
    return data.reshape(SIZE, SIZE, 4)[..., :3].copy()


def channel(found, constant):
    import numpy
    if not found:
        return numpy.full((SIZE, SIZE), constant, numpy.float32)
    image = pixels(found, None)
    return image[..., found[1] or 0]


def write(image, path):
    import bpy
    import numpy
    out = bpy.data.images.new(os.path.basename(path), SIZE, SIZE, alpha=False)
    rgba = numpy.ones((SIZE, SIZE, 4), numpy.float32)
    rgba[..., :3] = image
    out.pixels.foreach_set(rgba.ravel())
    out.filepath_raw = path
    out.file_format = "PNG"
    out.save()
    bpy.data.images.remove(out)
    print("Готово: " + path)


# ---------- 2. Движок ----------

def import_file(path, destination):
    task = unreal.AssetImportTask()
    task.set_editor_property("filename", path)
    task.set_editor_property("destination_path", destination)
    task.set_editor_property("automated", True)
    task.set_editor_property("replace_existing", True)
    task.set_editor_property("save", True)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    return [str(p) for p in task.get_editor_property("imported_object_paths")]


def import_models():
    library = unreal.EditorAssetLibrary
    tools = unreal.AssetToolsHelpers.get_asset_tools()
    for model in chosen():
        folder = model["folder"]
        destination = "/Game/Fab/" + folder
        prepared = os.path.join(PREPARED, folder)

        # Карты и экземпляр M_Prop на каждый материал. Цвет — sRGB, нормали — карта нормалей, маски — линейные.
        instances = {}
        for name in sorted(os.listdir(prepared)):
            if not name.endswith("_1K_BaseColor.png"):
                continue
            material = name[len(folder) + 1:-len("_1K_BaseColor.png")]
            textures = {}
            for kind in ("BaseColor", "Normal", "ORM"):
                base = "%s_%s_1K_%s" % (folder, material, kind)
                import_file(os.path.join(prepared, base + ".png"), destination)
                texture = unreal.load_asset("%s/%s" % (destination, base))
                if kind != "BaseColor":
                    texture.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_NORMALMAP if kind == "Normal" else unreal.TextureCompressionSettings.TC_MASKS)
                    texture.set_editor_property("srgb", False)
                library.save_loaded_asset(texture)
                textures[kind] = texture
            instance_name = "MI_%s_%s" % (folder, material)
            if library.does_asset_exist(destination + "/" + instance_name):
                library.delete_asset(destination + "/" + instance_name)
            instance = tools.create_asset(instance_name, destination, unreal.MaterialInstanceConstant, unreal.MaterialInstanceConstantFactoryNew())
            instance.set_editor_property("parent", unreal.load_asset("/Game/Surfaces/M_Prop"))
            unreal.MaterialEditingLibrary.set_material_instance_texture_parameter_value(instance, "Texture", textures["BaseColor"])
            unreal.MaterialEditingLibrary.set_material_instance_texture_parameter_value(instance, "Normal", textures["Normal"])
            unreal.MaterialEditingLibrary.set_material_instance_texture_parameter_value(instance, "Masks", textures["ORM"])
            tint = model["tint"]
            unreal.MaterialEditingLibrary.set_material_instance_vector_parameter_value(instance, "Tint", unreal.LinearColor(tint[0], tint[1], tint[2], 1))
            library.save_loaded_asset(instance)
            instances[material.lower()] = instance

        # Модель. Материалы и картинки, которые импорт создал сам, не нужны: у частей свои экземпляры M_Prop и карты 1K.
        before = set(library.list_assets(destination, recursive=True))
        import_file(os.path.join(prepared, folder + ".fbx"), destination)
        for path in sorted(library.list_assets(destination, recursive=True)):
            asset = unreal.load_asset(path)
            if isinstance(asset, unreal.StaticMesh):
                for slot, entry in enumerate(asset.static_materials):
                    key = "".join(c if c.isalnum() else "_" for c in str(entry.material_slot_name)).lower()
                    found = instances.get(key) or next((value for name, value in instances.items() if key.startswith(name)), None)
                    if found:
                        asset.set_material(slot, found)
                    else:
                        unreal.log_warning("MODEL %s: no material for slot %s" % (asset.get_name(), entry.material_slot_name))
                library.save_loaded_asset(asset)
                box = asset.get_bounding_box()
                unreal.log_warning("MODEL %s: %d triangles, box min %s max %s" % (asset.get_path_name(), asset.get_num_triangles(0), box.min, box.max))
            elif path not in before and not asset.get_name().startswith((folder + "_", "MI_" + folder + "_")):
                library.delete_asset(path)


try:
    import unreal
except ImportError:
    unreal = None

if unreal:
    import_models()
else:
    prepare_all()
