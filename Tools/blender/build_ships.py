"""Task 4 (M7): Schiff-Ruempfe als Kitbash in Blender bauen (headless).

Aufruf:
  "C:\\Program Files\\Blender Foundation\\Blender 5.2\\blender.exe" --background \
      --python F:\\PaxAeterna\\Tools\\blender\\build_ships.py

Erzeugt FBX-Dateien unter F:\\PaxAeterna\\Tools\\blender\\out\\ :
  CRV_Lance_01.fbx (Korvette), CRL_Vigil_01.fbx (Kreuzer), ARK_01.fbx (Arche)

Jede Datei enthaelt LOD0/LOD1/LOD2 als Objekte <Name>_LOD0..2 (UE-Namenskonvention
fuer Static-Mesh-LOD-Gruppen). Material-Slots: "M_PaxHull" (Slot 0),
"M_PaxAccent" (Slot 1). Vertex-Farbe "Accent" (R = 1 auf Akzentteilen) steuert
im Master-Material den Emissive-Streifen.

Budgets (Spec 4.3): LOD0 30-80k Tris, LOD2 ~5k.
"""

import math
import os
import random

import bpy
from mathutils import Vector

OUT_DIR = os.path.join(os.path.dirname(os.path.abspath(__file__)), "out")
HULL = "M_PaxHull"
ACCENT = "M_PaxAccent"

SUBSURF_LEVEL = 3
LOD_RATIOS = (0.40, 0.12)


def log(msg):
    print("[PaxBlender] " + str(msg))


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)


def material(name):
    mat = bpy.data.materials.get(name)
    if mat is None:
        mat = bpy.data.materials.new(name)
    return mat


def set_accent(obj, value):
    """Vertex-Farbe 'Accent': R = 1 fuer Emissive-Akzentteile."""
    mesh = obj.data
    attr = mesh.color_attributes.get("Accent")
    if attr is None:
        attr = mesh.color_attributes.new(name="Accent", type="BYTE_COLOR", domain="POINT")
    color = (value, value, value, 1.0)
    for index in range(len(attr.data)):
        attr.data[index].color = color


def assign(obj, mat_name):
    obj.data.materials.clear()
    obj.data.materials.append(material(mat_name))
    set_accent(obj, 1.0 if mat_name == ACCENT else 0.0)


def add_cube(name, size, loc, mat, bevel=0.04):
    bpy.ops.mesh.primitive_cube_add(size=1.0, location=loc)
    obj = bpy.context.object
    obj.name = name
    obj.scale = (size[0] / 2.0, size[1] / 2.0, size[2] / 2.0)
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    if bevel > 0.0:
        mod = obj.modifiers.new("Bevel", "BEVEL")
        mod.width = bevel
        mod.segments = 2
        mod.limit_method = "ANGLE"
    assign(obj, mat)
    return obj


def add_cylinder(name, radius, depth, loc, rot, mat, vertices=20):
    bpy.ops.mesh.primitive_cylinder_add(vertices=vertices, radius=radius, depth=depth,
                                        end_fill_type="NGON", location=loc, rotation=rot)
    obj = bpy.context.object
    obj.name = name
    mod = obj.modifiers.new("Bevel", "BEVEL")
    mod.width = radius * 0.15
    mod.segments = 2
    assign(obj, mat)
    return obj


def add_cone(name, r1, r2, depth, loc, rot, mat, vertices=20):
    bpy.ops.mesh.primitive_cone_add(vertices=vertices, radius1=r1, radius2=r2,
                                    depth=depth, end_fill_type="NGON", location=loc, rotation=rot)
    obj = bpy.context.object
    obj.name = name
    assign(obj, mat)
    return obj


def add_torus(name, major, minor, loc, rot, mat):
    bpy.ops.mesh.primitive_torus_add(major_radius=major, minor_radius=minor,
                                     major_segments=32, minor_segments=10, location=loc, rotation=rot)
    obj = bpy.context.object
    obj.name = name
    assign(obj, mat)
    return obj


def add_greebles(prefix, count, extent, seed, mat=HULL):
    """Kleine Platten/Bolzen als Oberflaechen-Detail (Silhouette + Panellines)."""
    random.seed(seed)
    parts = []
    for index in range(count):
        x = random.uniform(-extent[0], extent[0])
        y = random.uniform(-extent[1], extent[1])
        z = random.choice((-1.0, 1.0)) * extent[2]
        sx = random.uniform(0.25, 0.9)
        sy = random.uniform(0.12, 0.35)
        sz = random.uniform(0.06, 0.18)
        parts.append(add_cube("{}_{}".format(prefix, index), (sx, sy, sz),
                              (x, y, z), mat, bevel=0.012))
    return parts


def join(name, objects, subsurf_level=SUBSURF_LEVEL):
    bpy.ops.object.select_all(action="DESELECT")
    for obj in objects:
        obj.select_set(True)
    bpy.context.view_layer.objects.active = objects[0]
    bpy.ops.object.join()
    obj = bpy.context.object
    obj.name = name
    bpy.ops.object.shade_smooth()

    # Subdivision: glatte, dichte Rumpfformen (AAA-Silhouette) statt Klotz-Optik.
    sub = obj.modifiers.new("Subdiv", "SUBSURF")
    sub.levels = subsurf_level
    sub.render_levels = subsurf_level
    bpy.ops.object.modifier_apply(modifier=sub.name)

    # Harte Kanten erhalten, Flaechen glatt.
    wn = obj.modifiers.new("WeightedNormal", "WEIGHTED_NORMAL")
    wn.keep_sharp = True
    return obj


def tri_count(obj):
    return sum(max(1, len(poly.vertices) - 2) for poly in obj.data.polygons)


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
        path_mode="AUTO",
    )
    counts = " / ".join(str(tri_count(lod)) for lod in lod_objects)
    log("exported {} (tris LOD0/1/2: {})".format(path, counts))


def build_corvette():
    parts = []
    parts.append(add_cube("Hull", (7.0, 1.8, 1.4), (0.0, 0.0, 0.0), HULL))
    parts.append(add_cone("Nose", 0.9, 0.15, 2.0, (4.2, 0.0, 0.0), (0.0, math.radians(90), 0.0), HULL))
    parts.append(add_cylinder("NacelleL", 0.45, 3.0, (-1.0, 1.1, 0.1), (0.0, math.radians(90), 0.0), HULL, 16))
    parts.append(add_cylinder("NacelleR", 0.45, 3.0, (-1.0, -1.1, 0.1), (0.0, math.radians(90), 0.0), HULL, 16))
    parts.append(add_cylinder("RingL", 0.5, 0.25, (0.3, 1.1, 0.1), (0.0, math.radians(90), 0.0), ACCENT, 16))
    parts.append(add_cylinder("RingR", 0.5, 0.25, (0.3, -1.1, 0.1), (0.0, math.radians(90), 0.0), ACCENT, 16))
    parts.append(add_cube("Spine", (3.0, 0.5, 0.35), (-0.5, 0.0, 0.85), ACCENT, 0.02))
    parts.append(add_cube("Bridge", (1.4, 1.0, 0.6), (1.2, 0.0, 0.85), HULL, 0.03))
    parts.extend(add_greebles("Greeble", 34, (2.6, 0.75, 0.72), 101))
    return join("CRV_Lance_01", parts)


def build_cruiser():
    parts = []
    parts.append(add_cube("Hull", (13.0, 3.2, 2.2), (0.0, 0.0, 0.0), HULL))
    parts.append(add_cone("Nose", 1.6, 0.3, 3.0, (7.6, 0.0, 0.0), (0.0, math.radians(90), 0.0), HULL, 24))
    for index, y in enumerate((2.0, 0.7, -0.7, -2.0)):
        parts.append(add_cylinder("Nacelle{}".format(index), 0.6, 5.0, (-2.0, y, 0.2),
                                  (0.0, math.radians(90), 0.0), HULL, 16))
    parts.append(add_cube("Bridge", (3.0, 1.6, 0.9), (-1.5, 0.0, 1.5), HULL, 0.03))
    parts.append(add_cube("AccentBar", (6.0, 0.3, 0.2), (0.0, 0.0, 1.25), ACCENT, 0.01))
    parts.append(add_cube("AccentBar2", (4.0, 0.25, 0.18), (-3.5, 0.0, 1.15), ACCENT, 0.01))
    parts.append(add_cylinder("Hangar", 1.0, 0.4, (1.0, 0.0, -1.2), (0.0, 0.0, 0.0), ACCENT, 20))
    parts.extend(add_greebles("Greeble", 48, (5.2, 1.35, 1.12), 202))
    return join("CRL_Vigil_01", parts)


def build_ark():
    parts = []
    parts.append(add_cylinder("Spine", 0.9, 16.0, (0.0, 0.0, 0.0), (0.0, math.radians(90), 0.0), HULL, 24))
    parts.append(add_torus("Habitat", 3.4, 0.7, (0.0, 0.0, 0.0), (0.0, math.radians(90), 0.0), HULL))
    parts.append(add_torus("Accent", 3.45, 0.18, (0.2, 0.0, 0.0), (0.0, math.radians(90), 0.0), ACCENT))
    parts.append(add_cone("Prow", 0.9, 0.2, 2.0, (8.8, 0.0, 0.0), (0.0, math.radians(90), 0.0), HULL, 24))
    for index, y in enumerate((1.4, -1.4)):
        parts.append(add_cylinder("Nacelle{}".format(index), 0.7, 4.0, (-6.0, y, 0.0),
                                  (0.0, math.radians(90), 0.0), HULL, 16))
    for index in range(6):
        angle = index * math.pi / 3.0
        parts.append(add_cube("Spoke{}".format(index), (0.4, 3.0, 0.4),
                              (0.0, math.cos(angle) * 3.0, math.sin(angle) * 3.0), HULL, 0.02))
    parts.extend(add_greebles("Greeble", 40, (6.5, 2.2, 2.2), 303))
    return join("ARK_01", parts, subsurf_level=2)


def main():
    reset()
    export("CRV_Lance_01", build_corvette())
    export("CRL_Vigil_01", build_cruiser())
    export("ARK_01", build_ark())
    log("done")


main()
