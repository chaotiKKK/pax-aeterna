"""Task 4 (M7): Planeten, Station und Asteroiden in Blender bauen (headless).

Aufruf:
  "C:\\Program Files\\Blender Foundation\\Blender 5.2\\blender.exe" --background \
      --python F:\\PaxAeterna\\Tools\\blender\\build_planets.py

Erzeugt FBX unter Tools\\blender\\out\\ :
  PLN_Rock_01 / PLN_Ocean_01 / PLN_Gas_01, STN_Ring_01, AST_01..03

Budgets (Spec 4.3): Planeten 20-50k Tris (LOD0), Station 10k, Asteroiden 1-2k.
Jede Datei enthaelt <Name>_LOD0..2.
"""

import math
import os
import random

import bpy
from mathutils import Vector, noise

OUT_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "out")
LOD_RATIOS = (0.35, 0.10)


def log(msg):
    print("[PaxBlender] " + str(msg))


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def material(name):
    mat = bpy.data.materials.get(name)
    if mat is None:
        mat = bpy.data.materials.new(name)
    return mat


def assign(obj, name):
    obj.data.materials.clear()
    obj.data.materials.append(material(name))


def tri_count(obj):
    return sum(max(1, len(poly.vertices) - 2) for poly in obj.data.polygons)


def planet(name, radius, subdiv, strength, freq, seed, mat):
    bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=subdiv, radius=radius, location=(0, 0, 0))
    obj = bpy.context.object
    obj.name = name
    random.seed(seed)
    offset = Vector((random.random() * 10.0, random.random() * 10.0, random.random() * 10.0))
    for vertex in obj.data.vertices:
        point = vertex.co.copy()
        value = noise.noise(point * freq + offset)
        vertex.co = point * (1.0 + value * strength)
    bpy.ops.object.shade_smooth()
    assign(obj, mat)
    return obj


def station():
    parts = []
    bpy.ops.mesh.primitive_torus_add(major_radius=6.0, minor_radius=0.7,
                                     major_segments=64, minor_segments=16, location=(0, 0, 0))
    ring = bpy.context.object
    ring.name = "Ring"
    assign(ring, "M_PaxHull")
    parts.append(ring)

    bpy.ops.mesh.primitive_cylinder_add(vertices=32, radius=1.2, depth=8.0,
                                        end_fill_type="NGON", location=(0, 0, 0))
    core = bpy.context.object
    core.name = "Core"
    assign(core, "M_PaxHull")
    parts.append(core)

    bpy.ops.mesh.primitive_torus_add(major_radius=1.35, minor_radius=0.2,
                                     major_segments=48, minor_segments=12, location=(0, 0, 3.6))
    band = bpy.context.object
    band.name = "AccentBand"
    assign(band, "M_PaxAccent")
    parts.append(band)

    for spoke in range(6):
        angle = spoke * math.pi / 3.0
        bpy.ops.mesh.primitive_cube_add(size=1.0, location=(math.cos(angle) * 3.0, math.sin(angle) * 3.0, 0.0))
        bar = bpy.context.object
        bar.scale = (6.0, 0.25, 0.25)
        bar.rotation_euler = (0.0, 0.0, angle)
        bpy.ops.object.transform_apply(location=False, rotation=True, scale=True)
        bar.name = "Spoke{}".format(spoke)
        assign(bar, "M_PaxHull")
        parts.append(bar)

    bpy.ops.object.select_all(action="DESELECT")
    for obj in parts:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = ring
    bpy.ops.object.join()
    obj = bpy.context.object
    obj.name = "STN_Ring_01"
    bpy.ops.object.shade_smooth()
    return obj


def decimate_copy(obj, name, ratio):
    copy = obj.copy()
    copy.data = obj.data.copy()
    copy.name = name
    bpy.context.collection.objects.link(copy)
    bpy.context.view_layer.objects.active = copy
    mod = copy.modifiers.new("Decimate", "DECIMATE")
    mod.ratio = ratio
    bpy.ops.object.modifier_apply(modifier=mod.name)
    return copy


def export(name, obj):
    os.makedirs(OUT_DIR, exist_ok=True)
    obj.name = name + "_LOD0"
    lod_objects = [obj]
    for index, ratio in enumerate(LOD_RATIOS, start=1):
        lod_objects.append(decimate_copy(obj, "{}_LOD{}".format(name, index), ratio))

    bpy.ops.object.select_all(action="DESELECT")
    for lod in lod_objects:
        lod.select_set(True)
    bpy.context.view_layer.objects.active = obj

    path = os.path.join(OUT_DIR, name + ".fbx")
    bpy.ops.export_scene.fbx(
        filepath=path,
        use_selection=True,
        object_types={"MESH"},
        apply_scale_options="FBX_SCALE_ALL",
        mesh_smooth_type="FACE",
        colors_type="LINEAR",
        use_mesh_modifiers=True,
        add_leaf_bones=False,
        bake_anim=False,
    )
    counts = " / ".join(str(tri_count(lod)) for lod in lod_objects)
    log("exported {} (tris LOD0/1/2: {})".format(path, counts))


def main():
    reset()
    export("PLN_Rock_01", planet("PLN_Rock_01", 3.0, 6, 0.12, 1.6, 11, "M_PaxPlanet"))
    export("PLN_Ocean_01", planet("PLN_Ocean_01", 3.0, 6, 0.05, 1.2, 22, "M_PaxPlanet"))
    export("PLN_Gas_01", planet("PLN_Gas_01", 3.6, 6, 0.03, 2.4, 33, "M_PaxPlanet"))
    export("STN_Ring_01", station())
    for index in range(3):
        name = "AST_0{}".format(index + 1)
        export(name, planet(name, 0.8 + index * 0.3, 4, 0.35, 2.5, 50 + index, "M_PaxPlanet"))
    log("done")


main()
