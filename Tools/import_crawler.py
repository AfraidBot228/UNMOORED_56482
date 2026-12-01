# Кладёт в проект ползуна — монстра финальной стадии (ночи 4–5, задача 29). Модель — Creature.blend пользователя
# (сделал Codex: сетка собрана кодом, своя текстура), доработанная под присланные пользователем скриншоты: голова ниже,
# под краем спины; торс, спина, руки и ноги тоньше; пасть клином книзу; когти длиннее; тело грубее (грани PSX);
# точки кожи крупнее, кожа темнее и контрастнее, в неё запечено затенение складок. И скелет: кости по осям частей тела,
# которые Codex сохранил рядом с моделью (bake_geometry.json); тело привязано весами автоматически, череп, челюсть,
# зубы и когти — целиком к своим костям. Анимаций нет: позу считает код (Bridge/CrawlerBody).
#
# Работает в три приёма — по тому, откуда запущен.
#   1. Обычный Python: копирует Creature.blend и bake_geometry.json из папки Codex (если есть) в Saved\ModelSource\crawler
#      и запускает этот же скрипт в Blender 5.2.
#      python -I Tools\import_crawler.py
#   2. Blender (его запускает шаг 1): доработка, скелет, веса; кладёт Saved\CrawlerSource\Crawler.fbx, кожу и маски.
#   3. Движок: импортирует их в Content\Crawler\ (SK_Crawler со скелетом, T_Crawler_BaseColor без сглаживания — точки
#      крупные, T_Crawler_ORM, MI_Crawler_Body — экземпляр M_Monster с картами).
#      "C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe" "%CD%\Unmoored.uproject" ^
#          -EnablePlugins=PythonScriptPlugin -run=pythonscript -script="%CD%/Tools/import_crawler.py"
#      Печатает в лог (строки «Crawler:») кости, их положение и границы сетки — по ним настроен Bridge/CrawlerBody.cpp.
import json
import math
import os
import shutil
import subprocess
import sys

ROOT = os.path.dirname(os.path.dirname(os.path.abspath(__file__)))
CODEX = os.path.join(os.path.expanduser("~"), "Documents", "Codex", "2026-11-28", "new-chat-2")
SOURCE = os.path.join(ROOT, "Saved", "ModelSource", "crawler")  # исходники (в репозиторий не входят)
PREPARED = os.path.join(ROOT, "Saved", "CrawlerSource")
BLENDER = r"C:\Program Files\Blender Foundation\Blender 5.2\blender.exe"
DESTINATION = "/Game/Crawler"
MONSTER_MATERIAL = "/Game/Surfaces/M_Monster"
FLAT_NORMAL = "/Engine/EngineMaterials/DefaultNormal"

# Сколько сантиметров в единице модели Codex: в позе броска (покой скелета) голова — около 110 см над палубой,
# размах рук — 2,7 м.
UNIT_CM = 40.0
# Ткани граней в модели Codex (атрибут Tissue).
SKIN, FACE, SOCKET, GUM, THROAT, TOOTH, CLAW, EYE_VOID = range(8)

# Доработка (числа подобраны по кадрам рядом со скриншотами, 28.11.2026).
HEAD_DROP = (0.0, 0.08, -0.22)   # голова ниже и чуть назад, под край спины
HEAD_SCALE = 0.9
HOOD_RISE = 0.14                 # верх спины — плоская полка чуть выше черепа
HOOD_FORWARD = 0.10              # и едва нависает над ним
SHOULDER_LIFT = 0.09             # углы плеч
BACK_SLIM = 0.84                 # спина уже к хребту
TORSO_SLIM = 0.82
LIMB_SLIM = 0.84                 # руки и ноги тоньше, костлявее
JAW_TAPER = 0.32                 # пасть книзу сужается клином
JAW_STRETCH = 0.14               # и вытягивается вниз
CLAW_SCALE = 1.35
BODY_TRIANGLES = 1150            # тело было 1634 — грубее грани
SHARP_DEGREES = 32
TEXTURE_CELL = 6                 # точка кожи тела — 6×6 точек картинки Codex (1536 → 256)
FACE_CELL = 3                    # у головы, зубов и когтей мельче
AO_SHARE, AO_DISTANCE, AO_POWER = 0.8, 0.9, 1.6


def smooth(a, b, x):
    t = max(0.0, min(1.0, (x - a) / (b - a)))
    return t * t * (3 - 2 * t)


# ------------------------------------------------------------------------------------------------ шаг 1: обычный Python
def prepare():
    os.makedirs(SOURCE, exist_ok=True)
    for name, folder in (("Creature.blend", "outputs"), ("bake_geometry.json", "work")):
        codex = os.path.join(CODEX, folder, name)
        if os.path.exists(codex):
            shutil.copyfile(codex, os.path.join(SOURCE, name))
            print("Скопирован " + name)
    shutil.rmtree(PREPARED, ignore_errors=True)
    os.makedirs(PREPARED)
    subprocess.run([BLENDER, "-b", "--factory-startup", "--python", os.path.abspath(__file__), "--", SOURCE, PREPARED], check=True)
    print("Готово: " + PREPARED)


# ------------------------------------------------------------------------------------------------ шаг 2: Blender
def blender_main(source, out):
    import bpy
    import numpy as np
    from collections import defaultdict
    from mathutils import Vector
    from mathutils.kdtree import KDTree

    bpy.ops.wm.open_mainfile(filepath=os.path.join(source, "Creature.blend"))
    guides = json.load(open(os.path.join(source, "bake_geometry.json"), encoding="utf-8"))["guides"]
    obj = bpy.data.objects["Creature"]
    mesh = obj.data
    for other in [o for o in bpy.data.objects if o is not obj]:
        bpy.data.objects.remove(other)

    # Острова сетки: тело, голова (маска с глазницами и пастью), зубы, когти.
    tissue = [t.value for t in mesh.attributes["Tissue"].data]
    parent = list(range(len(mesh.vertices)))

    def find(a):
        while parent[a] != a:
            parent[a] = parent[parent[a]]
            a = parent[a]
        return a

    for p in mesh.polygons:
        for k in range(1, len(p.vertices)):
            ra, rb = find(p.vertices[0]), find(p.vertices[k])
            if ra != rb:
                parent[ra] = rb
    groups = defaultdict(set)
    for v in range(len(mesh.vertices)):
        groups[find(v)].add(v)
    vertex_tissue = {}
    for p in mesh.polygons:
        for v in p.vertices:
            vertex_tissue.setdefault(v, tissue[p.index])
    parts = list(groups.values())
    body = max(parts, key=len)
    head = max((p for p in parts if p is not body), key=len)
    teeth = [p for p in parts if vertex_tissue[next(iter(p))] == TOOTH]
    claws = [p for p in parts if vertex_tissue[next(iter(p))] == CLAW]
    co = [v.co.copy() for v in mesh.vertices]
    drop = Vector(HEAD_DROP)

    # --- доработка сетки
    head_points = [co[v] for v in head]
    pivot = Vector((sum(p.x for p in head_points) / len(head_points), max(p.y for p in head_points), min(p.z for p in head_points) + 0.35))
    for group in [head, *teeth]:
        for v in group:
            co[v] = pivot + (co[v] - pivot) * HEAD_SCALE + drop
    for v in body:  # шея тянется за головой
        p = co[v]
        near = smooth(-0.15, -0.55, p.y) * smooth(2.35, 2.7, p.z) * (1 - smooth(0.55, 0.9, abs(p.x - pivot.x)))
        co[v] = p + drop * near
    for v in body:  # верх спины — полка чуть выше черепа
        p = co[v]
        w = smooth(-0.55, 0.0, p.y) * (1 - smooth(0.55, 0.95, p.y)) * smooth(2.55, 2.95, p.z) * (1 - smooth(3.4, 3.7, p.z)) * (1 - smooth(0.55, 1.0, abs(p.x + 0.1)))
        crest = 1 - smooth(0.0, 0.32, abs(p.x + 0.12))
        co[v] = p + Vector((0, -HOOD_FORWARD * w, HOOD_RISE * w * (0.75 + 0.25 * crest)))
    for v in body:  # спина уже, углы плеч
        p = co[v]
        back = smooth(0.1, 0.35, p.y) * smooth(1.95, 2.2, p.z) * (1 - smooth(2.85, 3.05, p.z)) * (1 - smooth(0.5, 0.7, abs(p.x + 0.12)))
        co[v] = Vector((-0.12 + (p.x + 0.12) * (1 - (1 - BACK_SLIM) * back), p.y, p.z))
        corner = smooth(0.35, 0.55, abs(p.x + 0.1)) * (1 - smooth(0.75, 0.95, abs(p.x + 0.1))) * smooth(2.7, 2.9, p.z) * (1 - smooth(3.15, 3.35, p.z)) * smooth(-0.3, 0.0, p.y)
        co[v] = co[v] + Vector((0.08 * corner * (1 if p.x > -0.1 else -1), 0, SHOULDER_LIFT * corner))
    axis_a, axis_b = Vector((-0.12, 0.54, 1.69)), Vector((-0.16, 0.16, 2.89))
    axis = axis_b - axis_a
    for v in body:  # торс худее
        p = co[v]
        t = (p - axis_a).dot(axis) / axis.length_squared
        if 0.15 < t < 1.0:
            on = axis_a + axis * t
            offset = p - on
            if offset.length < 0.62:
                w = smooth(0.15, 0.35, t) * (1 - smooth(0.8, 1.0, t)) * (1 - smooth(0.45, 0.62, offset.length))
                co[v] = on + offset * (1 - (1 - TORSO_SLIM) * w)
    segments = []
    for name, nodes in guides:
        if name.startswith(("arm", "leg")):
            for k in range(len(nodes) - 1):
                segments.append((Vector(nodes[k][:3]), Vector(nodes[k + 1][:3]), max(nodes[k][3:5]), max(nodes[k + 1][3:5]), k))
    for v in body:  # руки и ноги тоньше: к оси части тела, у плеча и бедра — плавно в ноль
        p = co[v]
        best = None
        for a, b, ra, rb, k in segments:
            ab = b - a
            t = max(0.0, min(1.0, (p - a).dot(ab) / ab.length_squared))
            on = a + ab * t
            limit = (ra + (rb - ra) * t) * 1.7
            d = (p - on).length
            if d < limit and (best is None or d / limit < best[0]):
                best = (d / limit, on, k + t)
        if best:
            co[v] = best[1] + (p - best[1]) * (1 - (1 - LIMB_SLIM) * smooth(0.6, 2.0, best[2]))
    head_now = [co[v] for v in head]
    centre_x = sum(q.x for q in head_now) / len(head_now)
    top, bottom = max(q.z for q in head_now), min(q.z for q in head_now)
    eyes = bottom + (top - bottom) * 0.62
    for group in [head, *teeth]:  # пасть клином книзу
        for v in group:
            q = co[v]
            below = max(0.0, min(1.0, (eyes - q.z) / max(eyes - bottom, 1e-6)))
            co[v] = Vector((centre_x + (q.x - centre_x) * (1 - JAW_TAPER * below), q.y, q.z - JAW_STRETCH * (top - bottom) * below * below))
    body_points = [co[v] for v in list(body)[::7]]
    for group in claws:  # когти длиннее: от основания
        root = co[min(group, key=lambda v: min((co[v] - b).length_squared for b in body_points))]
        for v in group:
            co[v] = root + (co[v] - root) * CLAW_SCALE
    for v, p in zip(mesh.vertices, co):
        v.co = p
    mesh.update()

    # Прореживание только тела. Чтобы потом знать, где что, у вершин — свой атрибут острова.
    island = mesh.attributes.new("Island", "INT", "POINT")
    kind = {}
    for v in body:
        kind[v] = 0
    for v in head:
        kind[v] = 1
    for index, group in enumerate(teeth):
        for v in group:
            kind[v] = 100 + index
    for index, group in enumerate(claws):
        for v in group:
            kind[v] = 200 + index
    island.data.foreach_set("value", [kind[v] for v in range(len(mesh.vertices))])
    import bmesh
    bm = bmesh.new()
    bm.from_mesh(mesh)
    layer = bm.verts.layers.int["Island"]
    for f in bm.faces:
        f.select = all(v[layer] == 0 for v in f.verts)
    bm.to_mesh(mesh)
    bm.free()
    bpy.context.view_layer.objects.active = obj
    obj.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    bpy.ops.mesh.select_mode(type="FACE")
    bpy.ops.mesh.hide(unselected=True)
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.mesh.decimate(ratio=BODY_TRIANGLES / 1634)
    bpy.ops.mesh.reveal(select=False)
    bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.mesh.quads_convert_to_tris(quad_method="BEAUTY", ngon_method="BEAUTY")
    bpy.ops.object.mode_set(mode="OBJECT")
    for poly in mesh.polygons:
        poly.use_smooth = True
    mesh.set_sharp_from_angle(angle=math.radians(SHARP_DEGREES))
    tissue = [t.value for t in mesh.attributes["Tissue"].data]
    kinds = [a.value for a in mesh.attributes["Island"].data]

    # --- кожа: затенение складок с новой сетки, крупные точки, темнее и контрастнее
    node = next(n for n in mesh.materials[0].node_tree.nodes if n.type == "TEX_IMAGE")
    image = node.image
    size = image.size[0]
    pixels = np.array(image.pixels[:], dtype=np.float32).reshape(size, size, 4)
    nodes = mesh.materials[0].node_tree.nodes
    ao_image = bpy.data.images.new("ao bake", size, size)
    ao_image.pixels = [1.0] * (size * size * 4)
    ao_node = nodes.new("ShaderNodeTexImage")
    ao_node.image = ao_image
    nodes.active = ao_node
    scene = bpy.context.scene
    scene.render.engine = "CYCLES"
    scene.cycles.samples = 64
    scene.world.light_settings.distance = AO_DISTANCE
    scene.render.bake.margin = 16
    scene.render.bake.use_clear = False  # вне островов — без затенения: иначе крупные точки у швов темнеют
    bpy.ops.object.bake(type="AO")
    ao = np.array(ao_image.pixels[:], dtype=np.float32).reshape(size, size, 4)[..., :1]
    nodes.remove(ao_node)
    nodes.active = node
    pixels[..., :3] *= (1 - AO_SHARE) + AO_SHARE * ao ** AO_POWER

    def blocky(cell):
        cells = size // cell
        small = pixels[:cells * cell, :cells * cell].reshape(cells, cell, cells, cell, 4).mean(axis=(1, 3))
        big = np.repeat(np.repeat(small, cell, axis=0), cell, axis=1)
        result = pixels.copy()
        result[:big.shape[0], :big.shape[1]] = big
        return result

    fine = np.zeros((size, size, 1), dtype=np.float32)  # где на развёртке голова, зубы и когти — там точки мельче
    uv = mesh.uv_layers.active.data
    for p in mesh.polygons:
        if tissue[p.index] == SKIN:
            continue
        tri = np.array([[uv[i].uv.x * size, uv[i].uv.y * size] for i in p.loop_indices], dtype=np.float32)
        x0, y0 = np.maximum(0, np.floor(tri.min(axis=0)).astype(int) - 2)
        x1, y1 = np.minimum(size - 1, np.ceil(tri.max(axis=0)).astype(int) + 2)
        ys, xs = np.mgrid[y0:y1 + 1, x0:x1 + 1]
        a, b, c = tri[0], tri[1], tri[2]
        det = (b[0] - a[0]) * (c[1] - a[1]) - (b[1] - a[1]) * (c[0] - a[0])
        if abs(det) < 1e-6:
            continue
        u = ((xs + 0.5 - a[0]) * (c[1] - a[1]) - (ys + 0.5 - a[1]) * (c[0] - a[0])) / det
        w = ((b[0] - a[0]) * (ys + 0.5 - a[1]) - (b[1] - a[1]) * (xs + 0.5 - a[0])) / det
        inside = (u > -0.3) & (w > -0.3) & (u + w < 1.3)
        fine[ys[inside], xs[inside], 0] = 1.0
    result = blocky(TEXTURE_CELL) * (1 - fine) + blocky(FACE_CELL) * fine
    rgb = (result[..., :3] - 0.4) * 1.3 + 0.4
    result[..., :3] = np.clip(rgb * np.array([0.88, 0.80, 0.76], dtype=np.float32), 0, 1)
    image.pixels = result.ravel()
    image.filepath_raw = os.path.join(out, "T_Crawler_BaseColor.png")
    image.file_format = "PNG"
    image.save()
    masks = bpy.data.images.new("masks", 16, 16)
    masks.pixels = [1.0, 0.78, 0.0, 1.0] * 256  # затенение уже в коже; шероховатость — матовая кожа
    masks.filepath_raw = os.path.join(out, "T_Crawler_ORM.png")
    masks.file_format = "PNG"
    masks.save()

    # --- скелет по осям частей тела Codex
    named = defaultdict(list)
    for name, guide_nodes in guides:
        named[name].append([Vector(n[:3]) for n in guide_nodes])
    first = {name: lists[0] for name, lists in named.items()}
    digits = named["digit"]

    def at(points, share):
        """Точка ломаной на доле её длины."""
        lengths = [(points[i + 1] - points[i]).length for i in range(len(points) - 1)]
        goal = share * sum(lengths)
        for i, length in enumerate(lengths):
            if goal <= length:
                return points[i].lerp(points[i + 1], goal / max(length, 1e-9))
            goal -= length
        return points[-1]

    torso, neck = first["torso"], first["neck"]
    head_now = [co_v for co_v in (mesh.vertices[v].co for v in range(len(mesh.vertices)) if kinds[v] == 1)]
    head_centre = sum(head_now, Vector()) / len(head_now)
    attach = neck[4] + drop
    face = Vector((head_centre.x, min(q.y for q in head_now) + 0.12, head_centre.z))
    gum = [mesh.vertices[v].co for p in mesh.polygons if tissue[p.index] == GUM for v in p.vertices]
    mouth = sum(gum, Vector()) / len(gum)
    chin = min(head_now, key=lambda q: q.z + 0.3 * q.y)
    bones = [
        ("root", None, Vector((torso[0].x, torso[0].y, 0.25)), Vector((torso[0].x, torso[0].y - 0.3, 0.25))),
        ("pelvis", "root", torso[0], torso[3]),
        ("spine_01", "pelvis", torso[3], torso[6]),
        ("spine_02", "spine_01", torso[6], torso[9]),
        ("spine_03", "spine_02", torso[9], torso[12]),
        ("neck", "spine_03", neck[0], attach),
        ("head", "neck", attach, face),
        ("jaw", "head", Vector((mouth.x, mouth.y + 0.2, mouth.z + 0.04)), chin),
    ]
    arms = {"l": (first["arm_high"], first["palm_high"], (6, 7), digits[4:8]), "r": (first["arm_low"], first["palm_low"], (8, 9), digits[0:4])}
    for side, (arm, palm, (ea, eb), fingers) in arms.items():
        elbow = arm[ea].lerp(arm[eb], 0.5)
        bones += [(f"clavicle_{side}", "spine_03", torso[8], arm[1]),
                  (f"upperarm_{side}", f"clavicle_{side}", arm[1], elbow),
                  (f"lowerarm_{side}", f"upperarm_{side}", elbow, arm[13]),
                  (f"hand_{side}", f"lowerarm_{side}", palm[0], palm[4])]
        for index, finger in enumerate(fingers):
            middle = at(finger, 0.5)
            bones += [(f"finger{index + 1}_1_{side}", f"hand_{side}", finger[0], middle),
                      (f"finger{index + 1}_2_{side}", f"finger{index + 1}_1_{side}", middle, finger[-1])]
    legs = {"l": (first["leg_high"], first["foot_high"], 6, digits[11:14]), "r": (first["leg_low"], first["foot_low"], 5, digits[8:11])}
    for side, (leg, foot, knee, toes) in legs.items():
        bones += [(f"thigh_{side}", "pelvis", leg[0], leg[knee]),
                  (f"calf_{side}", f"thigh_{side}", leg[knee], foot[0]),
                  (f"foot_{side}", f"calf_{side}", foot[0], foot[4])]
        for index, toe in enumerate(toes):
            bones.append((f"toe{index + 1}_{side}", f"foot_{side}", toe[0], toe[-1]))

    armature = bpy.data.armatures.new("Crawler skeleton")
    rig = bpy.data.objects.new("Crawler", armature)
    bpy.context.collection.objects.link(rig)
    bpy.ops.object.select_all(action="DESELECT")
    bpy.context.view_layer.objects.active = rig
    rig.select_set(True)
    bpy.ops.object.mode_set(mode="EDIT")
    for name, owner, head_point, tail_point in bones:
        bone = armature.edit_bones.new(name)
        bone.head, bone.tail = head_point, tail_point
        if owner:
            bone.parent = armature.edit_bones[owner]
    bpy.ops.object.mode_set(mode="OBJECT")
    obj.name = "Crawler body"

    # --- веса: тело — автоматически (по отдельной копии, только тело), остальное — целиком к своей кости
    bpy.ops.object.select_all(action="DESELECT")
    obj.select_set(True)
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.duplicate()
    copy = bpy.context.object
    bm = bmesh.new()
    bm.from_mesh(copy.data)
    layer = bm.verts.layers.int["Island"]
    bmesh.ops.delete(bm, geom=[v for v in bm.verts if v[layer] != 0], context="VERTS")
    bm.to_mesh(copy.data)
    bm.free()
    bpy.ops.object.select_all(action="DESELECT")
    copy.select_set(True)
    rig.select_set(True)
    bpy.context.view_layer.objects.active = rig
    bpy.ops.object.parent_set(type="ARMATURE_AUTO")
    tree = KDTree(len(copy.data.vertices))
    for v in copy.data.vertices:
        tree.insert(v.co, v.index)
    tree.balance()
    group_names = {g.index: g.name for g in copy.vertex_groups}
    for name, *_ in bones:
        obj.vertex_groups.new(name=name)
    bone_of = {name: (Vector(h), Vector(t)) for name, _, h, t in bones}

    def nearest(point, names):
        def distance(name):
            a, b = bone_of[name]
            ab = b - a
            t = max(0.0, min(1.0, (point - a).dot(ab) / max(ab.length_squared, 1e-9)))
            return (a + ab * t - point).length
        return min(names, key=distance)

    tips = [n for n, *_ in bones if n.startswith(("finger", "toe")) and (n.endswith(("_l", "_r"))) and ("_2_" in n or n.startswith("toe"))]
    for v in mesh.vertices:
        k = kinds[v.index]
        if k == 0:
            _, index, _ = tree.find(v.co)
            for g in copy.data.vertices[index].groups:
                obj.vertex_groups[group_names[g.group]].add([v.index], g.weight, "REPLACE")
        elif k == 1 or 100 <= k < 200:
            # Череп — к голове; низ пасти (ниже середины дёсен) — к челюсти, плавно.
            jaw = smooth(mouth.z + 0.06, mouth.z - 0.12, v.co.z) * smooth(mouth.y + 0.25, mouth.y + 0.05, v.co.y)
            if jaw < 0.999:
                obj.vertex_groups["head"].add([v.index], 1 - jaw, "REPLACE")
            if jaw > 0.001:
                obj.vertex_groups["jaw"].add([v.index], jaw, "REPLACE")
        else:
            obj.vertex_groups[nearest(v.co, tips)].add([v.index], 1.0, "REPLACE")
    bpy.data.objects.remove(copy)
    # Зуб целиком к одной кости: к той, что держит его основание (вершину зуба ближе всех к маске головы).
    skull = KDTree(len(head_now))
    for index, point in enumerate(head_now):
        skull.insert(point, index)
    skull.balance()
    for index in range(len(teeth)):
        members = [v.index for v in mesh.vertices if kinds[v.index] == 100 + index]
        if not members:
            continue
        base = min(members, key=lambda i: skull.find(mesh.vertices[i].co)[2])
        owner = "jaw" if mesh.vertices[base].co.z < mouth.z else "head"
        for name in ("head", "jaw"):
            obj.vertex_groups[name].remove(members)
        obj.vertex_groups[owner].add(members, 1.0, "REPLACE")
    modifier = obj.modifiers.new("Skeleton", "ARMATURE")
    modifier.object = rig
    obj.parent = rig

    # --- в FBX: единица модели — UNIT_CM сантиметров движка (масштаб выгрузки)
    for name, *_ in bones:
        b = rig.data.bones[name]
        print("CRAWLER bone %-14s head %s tail %s" % (name, tuple(round(c * UNIT_CM, 1) for c in b.head_local), tuple(round(c * UNIT_CM, 1) for c in b.tail_local)), flush=True)
    obj.data.calc_loop_triangles()
    print("CRAWLER triangles", len(obj.data.loop_triangles), "vertices", len(obj.data.vertices), flush=True)
    bpy.ops.object.select_all(action="SELECT")
    bpy.ops.export_scene.fbx(filepath=os.path.join(out, "Crawler.fbx"), use_selection=True, object_types={"ARMATURE", "MESH"},
                             add_leaf_bones=False, bake_anim=False, use_armature_deform_only=True, mesh_smooth_type="FACE",
                             primary_bone_axis="Y", secondary_bone_axis="X", global_scale=UNIT_CM / 100.0)
    bpy.ops.wm.save_as_mainfile(filepath=os.path.join(out, "Crawler.blend"))


# ------------------------------------------------------------------------------------------------ шаг 3: движок
def unreal_main():
    library = unreal.EditorAssetLibrary
    if library.does_directory_exist(DESTINATION):
        library.delete_directory(DESTINATION)
    tools = unreal.AssetToolsHelpers.get_asset_tools()

    def task_for(path, name=None):
        task = unreal.AssetImportTask()
        task.set_editor_property("filename", path)
        task.set_editor_property("destination_path", DESTINATION)
        task.set_editor_property("automated", True)
        task.set_editor_property("replace_existing", True)
        task.set_editor_property("save", True)
        if name:
            task.set_editor_property("destination_name", name)
        return task

    tools.import_asset_tasks([task_for(os.path.join(PREPARED, "Crawler.fbx"), "SK_Crawler")])
    # Материалы и картинки из FBX не нужны: материал ставит код (экземпляр M_Monster с картами ниже).
    for asset in library.list_assets(DESTINATION, recursive=True):
        loaded = library.load_asset(asset)
        if isinstance(loaded, (unreal.MaterialInterface, unreal.Texture)):
            library.delete_asset(asset)
    tools.import_asset_tasks([task_for(os.path.join(PREPARED, "T_Crawler_BaseColor.png")), task_for(os.path.join(PREPARED, "T_Crawler_ORM.png"))])
    colour = unreal.load_asset(DESTINATION + "/T_Crawler_BaseColor")
    colour.set_editor_property("filter", unreal.TextureFilter.TF_NEAREST)  # точки кожи крупные, как у PSX
    masks = unreal.load_asset(DESTINATION + "/T_Crawler_ORM")
    masks.set_editor_property("srgb", False)
    masks.set_editor_property("compression_settings", unreal.TextureCompressionSettings.TC_MASKS)
    for texture in (colour, masks):
        library.save_loaded_asset(texture, False)
    factory = unreal.MaterialInstanceConstantFactoryNew()
    instance = tools.create_asset("MI_Crawler_Body", DESTINATION, unreal.MaterialInstanceConstant, factory)
    lib = unreal.MaterialEditingLibrary
    instance.set_editor_property("parent", unreal.load_asset(MONSTER_MATERIAL))
    lib.set_material_instance_scalar_parameter_value(instance, "Maps", 1.0)
    lib.set_material_instance_texture_parameter_value(instance, "Texture", colour)
    lib.set_material_instance_texture_parameter_value(instance, "Masks", masks)
    lib.set_material_instance_texture_parameter_value(instance, "Normal", unreal.load_asset(FLAT_NORMAL))
    library.save_loaded_asset(instance, False)
    mesh = unreal.load_asset(DESTINATION + "/SK_Crawler")
    bounds = mesh.get_bounds()
    unreal.log("Crawler: SK_Crawler — центр %s, полуразмер %s" % (bounds.origin, bounds.box_extent))
    skeleton = mesh.get_editor_property("skeleton")
    pose = unreal.AnimPoseExtensions.get_reference_pose(skeleton)
    for name in unreal.AnimPoseExtensions.get_bone_names(pose):
        t = unreal.AnimPoseExtensions.get_bone_pose(pose, name, unreal.AnimPoseSpaces.WORLD).translation
        unreal.log("Crawler: кость %s (%.1f, %.1f, %.1f)" % (name, t.x, t.y, t.z))


try:
    import unreal
except ImportError:
    unreal = None
try:
    import bpy  # noqa: F401
    IN_BLENDER = True
except ImportError:
    IN_BLENDER = False

if unreal:
    unreal_main()
elif IN_BLENDER:
    blender_main(*sys.argv[sys.argv.index("--") + 1:])
else:
    prepare()
