# Опускает рукава куртки и делает её площе (модель Coat со Sketchfab, источник — в README.md): у автора она надета на невидимого
# человека, руки в стороны, а в кабине куртка висит на крючке. Рукав поворачивается вниз вокруг плеча; вершины у
# бока поворачиваются частично, поэтому шов не рвётся. Результат — FBX рядом с исходником, его берёт
# Tools/import_fab_props.py.
#   "C:\Program Files\Blender Foundation\Blender 5.2\blender.exe" -b --factory-startup --python Tools\bend_coat_sleeves.py ^
#       -- Saved\FabSource\coat\scene.gltf Saved\FabSource\coat\coat_hanging.fbx
import math
import sys

import bpy
from mathutils import Vector

# Числа в единицах модели (сантиметры у автора): Z — вверх, X — вбок, середина спины — X = 0.
SHOULDER = Vector((15.0, 0.0, 152.0))  # ось поворота рукава (для левого — с минусом по X)
SIDE_HALF_WIDTH = 17.0                 # полуширина корпуса у подмышки
SIDE_FLARE = 0.137                     # ниже подмышки (Z = 135) полы расходятся на столько на сантиметр
ARMPIT_Z = 135.0
BLEND_CM = 6.0                         # за столько сантиметров от бока рукав поворачивается полностью
CUFF_Z = 100.0                         # ниже манжет рукавов нет: полы не трогаем
TURN_DEGREES = 32.0
DEPTH_SHARE = 0.6                      # без человека внутри куртка висит площе

source, target = sys.argv[sys.argv.index("--") + 1:][:2]
bpy.ops.wm.read_factory_settings(use_empty=True)
bpy.ops.import_scene.gltf(filepath=source)
for item in [o for o in bpy.context.scene.objects if o.type == "MESH"]:
    bpy.context.view_layer.objects.active = item
    item.select_set(True)
    bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
    for vertex in item.data.vertices:
        point = vertex.co
        point.y *= DEPTH_SHARE
        side = 1.0 if point.x > 0 else -1.0
        half = SIDE_HALF_WIDTH + max(0.0, ARMPIT_Z - point.z) * SIDE_FLARE
        weight = min(1.0, max(0.0, (abs(point.x) - half) / BLEND_CM)) * min(1.0, max(0.0, (point.z - CUFF_Z) / BLEND_CM))
        if weight == 0:
            continue
        # Поворот в плоскости XZ вокруг плеча своей стороны: рукав опускается к боку.
        angle = math.radians(TURN_DEGREES) * weight * side
        pivot = Vector((SHOULDER.x * side, point.y, SHOULDER.z))
        offset = point - pivot
        point.x = pivot.x + offset.x * math.cos(angle) + offset.z * math.sin(angle)
        point.z = pivot.z - offset.x * math.sin(angle) + offset.z * math.cos(angle)
bpy.ops.export_scene.fbx(filepath=target, use_selection=False, mesh_smooth_type="FACE")
print("Готово: " + target)
