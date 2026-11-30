"""Deterministic local asset construction, PBR textures and verified FBX export.

Units are metres in Blender. FBX declares centimetres with scale baked to 100.
UV0 is used by the shared panel atlas; the R vertex channel is the accent mask.
Normal textures are OpenGL (+Y). ORM channels are AO/roughness/metallic.
"""
from pathlib import Path
import hashlib
import json
import math
import os
import sys

import bpy
import numpy as np
from mathutils import Vector

ROOT = Path(__file__).resolve().parent
OUT = ROOT / "out"
SOURCE = ROOT / "source"
TEXTURES = OUT / "Textures"
PREVIEW = OUT / "Previews"
for directory in (OUT, SOURCE, TEXTURES, PREVIEW, OUT / "Manifests"):
    directory.mkdir(parents=True, exist_ok=True)


def log(message):
    print("[PaxAssets] " + str(message), flush=True)


def reset():
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.unit_settings.system = "METRIC"
    bpy.context.scene.unit_settings.scale_length = 1.0


def save_image(name, array, color=True):
    path = TEXTURES / (name + ".png")
    height, width = array.shape[:2]
    image = bpy.data.images.new(name, width=width, height=height, alpha=False, float_buffer=False)
    image.colorspace_settings.name = "sRGB" if color else "Non-Color"
    rgba = np.ones((height, width, 4), dtype=np.float32)
    rgba[:, :, :3] = np.clip(array, 0.0, 1.0)
    image.pixels.foreach_set(rgba.ravel())
    image.filepath_raw = str(path)
    image.file_format = "PNG"
    image.save()
    bpy.data.images.remove(image)
    return str(path)


def normal_from_height(height, strength=5.0):
    # Periodic derivatives prevent seams in the shared tiling atlas.
    dx = (np.roll(height, -1, axis=1) - np.roll(height, 1, axis=1)) * strength
    dy = (np.roll(height, -1, axis=0) - np.roll(height, 1, axis=0)) * strength
    normal = np.dstack((-dx, -dy, np.ones_like(height)))
    normal /= np.linalg.norm(normal, axis=2, keepdims=True)
    return normal * 0.5 + 0.5


def build_hull_textures():
    n = 2048
    y, x = np.mgrid[0:n, 0:n].astype(np.float32) / n
    rng = np.random.default_rng(472901)
    # Upper/lower half are a shared graphite / ceramic armour atlas.
    columns = 8; rows = 8
    cell_x = np.floor(x * columns).astype(int)
    cell_y = np.floor(y * rows).astype(int)
    panel = rng.uniform(-0.035, 0.035, (rows, columns))[cell_y, cell_x]
    fx = np.mod(x * columns, 1.0); fy = np.mod(y * rows, 1.0)
    edge = np.minimum(np.minimum(fx, 1-fx), np.minimum(fy, 1-fy))
    seam = np.exp(-np.square(edge / 0.014))
    brushed = 0.004 * np.sin(y * n * 1.4) + rng.normal(0, 0.002, (n, n))
    pale = y >= 0.5
    tone = np.where(pale, 0.72, 0.22) + panel + brushed - seam * 0.09
    base = np.stack((tone * 0.95, tone * 0.99, tone * 1.04), axis=2)
    # Small restrained fasteners and heat-dissipation strips, built as texture detail.
    bolt = ((fx-0.065)**2 + (fy-0.065)**2 < 0.00012) | ((fx-0.935)**2 + (fy-0.935)**2 < 0.00012)
    vent = (fx > 0.74) & (fx < 0.91) & (fy > 0.64) & (fy < 0.85) & (np.mod(fy*95, 1) < 0.45)
    base[bolt] *= 0.65; base[vent] *= 0.60
    height = (1-seam)*0.5 - vent.astype(float)*0.04 - bolt.astype(float)*0.04
    orm = np.stack((1-seam*0.18-vent*0.2,
                    np.where(pale, 0.48, 0.34) + panel*0.8 + seam*0.1,
                    np.where(pale, 0.55, 0.88) + np.zeros_like(x)), axis=2)
    save_image("T_PaxHull_BaseColor", base)
    save_image("T_PaxHull_Normal", normal_from_height(height, 4.5), False)
    save_image("T_PaxHull_ORM", orm, False)
    log("Shared 2048px hull BaseColor/Normal/ORM saved")


def spherical_noise(x, y, z, seed):
    # Hashed trilinear value noise avoids visible intersecting sinusoid/plaid bands.
    # Sampling a 3D field on the unit sphere makes longitude seams agree exactly.
    value=np.zeros_like(x,dtype=np.float32);amplitude=.75
    qx=.80*x+.36*y+.48*z;qy=-.60*x+.48*y+.64*z;qz=-.80*y+.60*z
    for octave,frequency in enumerate((1.4,2.9,5.7,11.3,23.1)):
        px=qx*frequency+seed*.013;py=qy*frequency+seed*.017;pz=qz*frequency+seed*.019
        ix=np.floor(px).astype(np.int32);iy=np.floor(py).astype(np.int32);iz=np.floor(pz).astype(np.int32)
        tx=px-ix;ty=py-iy;tz=pz-iz
        tx=tx*tx*tx*(tx*(tx*6-15)+10);ty=ty*ty*ty*(ty*(ty*6-15)+10);tz=tz*tz*tz*(tz*(tz*6-15)+10)
        layer=np.zeros_like(x,dtype=np.float32)
        for a in (0,1):
            for b in (0,1):
                for c in (0,1):
                    h=(ix+a).astype(np.uint32)*np.uint32(374761393)
                    h+=(iy+b).astype(np.uint32)*np.uint32(668265263)
                    h+=(iz+c).astype(np.uint32)*np.uint32(2147483647)
                    h+=np.uint32((seed+octave*101)*1274126177 % (2**32))
                    h=(h^(h>>np.uint32(13)))*np.uint32(1274126177)
                    h=h^(h>>np.uint32(16))
                    random=(h & np.uint32(0xffffff)).astype(np.float32)/8388607.5-1
                    layer+=random*(tx if a else 1-tx)*(ty if b else 1-ty)*(tz if c else 1-tz)
        value+=layer*amplitude;amplitude*=.52
    return value


def build_planet_textures():
    n = 2048
    v, u = np.mgrid[0:n, 0:n].astype(np.float32) / n
    longitude = u*2*math.pi; latitude = (v-0.5)*math.pi
    x = np.cos(latitude)*np.cos(longitude)
    y = np.cos(latitude)*np.sin(longitude)
    z = np.sin(latitude)
    for kind, seed in (("Rock", 1931), ("Ocean", 4723), ("Gas", 8811)):
        field = spherical_noise(x*2.6, y*2.6, z*2.6, seed)
        fine = spherical_noise(x*5, y*5, z*5, seed+9)
        micro = spherical_noise(x*24, y*24, z*24, seed+19)
        field += fine*.17
        if kind == "Ocean":
            land = np.clip((field-0.01)*36+0.5, 0, 1)
            high = np.clip((field-0.35)*5, 0, 1)
            dry = np.clip(0.8-np.abs(z)*2 + fine*0.7, 0, 1)
            green = np.stack((0.12+dry*0.28+high*0.2+fine*.10, 0.22+dry*0.15+high*0.2+fine*.14,
                              0.12+dry*0.1+high*0.19+fine*.09), axis=2)
            green += micro[:, :, None]*.045
            sea = np.stack((0.025+fine*0.008, 0.085+fine*0.025, 0.15+fine*0.045), axis=2)
            coast = np.exp(-np.square((field-0.01)/0.018))
            sea += coast[:, :, None] * np.array([0.015, 0.10, 0.10])
            base = sea*(1-land[:, :, None]) + green*land[:, :, None]
            ice = np.clip((np.abs(z)-0.85)*12+field, 0, 1)
            base = base*(1-ice[:, :, None]) + np.array([0.82, 0.89, 0.92])*ice[:, :, None]
            rough = 0.17*(1-land)+0.78*land
        elif kind == "Rock":
            strata = np.clip((field+0.8)*0.55, 0, 1)
            base = np.array([0.10, 0.07, 0.055]) + strata[:, :, None]*np.array([0.42, 0.30, 0.20])
            base += fine[:, :, None]*.12 + micro[:, :, None]*.045
            # Deterministic spherical crater bowls, independent of texture seams.
            rng = np.random.default_rng(seed)
            for _ in range(70):
                center = rng.normal(size=3); center /= np.linalg.norm(center)
                radius = rng.uniform(0.012, 0.09)
                distance = np.sqrt(np.maximum(0, 2-2*(x*center[0]+y*center[1]+z*center[2])))
                crater = np.exp(-np.square(distance/(radius*0.75)))
                rim = np.exp(-np.square((distance-radius)/(radius*0.065)))
                base *= (1-crater*0.28+rim*0.14)[:, :, None]
            rough = 0.83+fine*0.07
        else:
            bands = np.sin(z*46 + np.sin(longitude*4+z*8)*0.25 + field*2.5)
            swirl = np.sin(z*180+field*10+fine)*0.22
            blend = np.clip((bands+swirl+1)*0.5, 0, 1)
            base = np.array([0.20, 0.13, 0.085]) + blend[:, :, None]*np.array([0.52, 0.42, 0.31])
            base += fine[:, :, None]*.045+micro[:, :, None]*.025
            storm = np.exp(-(((x-0.52)/0.18)**2+((y+0.71)/0.20)**2+((z+0.35)/0.11)**2))
            base = base*(1-storm[:, :, None]*0.45)
            rough = np.ones_like(x)*0.74
        orm = np.stack((np.clip(0.94+fine*0.03,0,1), rough, np.zeros_like(x)), axis=2)
        save_image("T_PaxPlanet_"+kind+"_BaseColor", base)
        save_image("T_PaxPlanet_"+kind+"_ORM", orm, False)
    save_image("T_PaxPlanet_Normal", normal_from_height(fine*0.04, 2.0), False)
    cloudfield=spherical_noise(x*2.2+np.sin(z*24)*.10,y*2.2,z*2.8,5371)
    cloudfine=spherical_noise(x*8,y*8,z*8,5379)
    clouds=np.clip((cloudfield*.8+cloudfine*.4-.12)*3.8,0,1)
    save_image("T_PaxPlanet_Clouds",np.repeat(clouds[:, :, None],3,axis=2),False)
    log("Three seamless equirectangular 2048px planet texture sets saved")


def material(name="M_PaxHull", accent=(0.12, 0.8, 1.0, 1.0), planet=None):
    existing = bpy.data.materials.get(name)
    if existing:
        return existing
    mat = bpy.data.materials.new(name)
    mat.use_nodes = True
    nodes = mat.node_tree.nodes; links = mat.node_tree.links
    bsdf = nodes.get("Principled BSDF")
    prefix = "T_PaxPlanet_"+planet if planet else "T_PaxHull"
    def texture(suffix, color):
        node = nodes.new("ShaderNodeTexImage")
        node.image = bpy.data.images.load(str(TEXTURES/(prefix+suffix+".png")), check_existing=True)
        node.image.colorspace_settings.name = "sRGB" if color else "Non-Color"
        return node
    tex = texture("_BaseColor", True)
    links.new(tex.outputs["Color"], bsdf.inputs["Base Color"])
    orm = texture("_ORM", False)
    sep = nodes.new("ShaderNodeSeparateColor")
    links.new(orm.outputs["Color"], sep.inputs["Color"])
    links.new(sep.outputs["Green"], bsdf.inputs["Roughness"])
    links.new(sep.outputs["Blue"], bsdf.inputs["Metallic"])
    if not planet:
        norm = texture("_Normal", False)
        normal = nodes.new("ShaderNodeNormalMap")
        links.new(norm.outputs["Color"], normal.inputs["Color"])
        links.new(normal.outputs["Normal"], bsdf.inputs["Normal"])
        color = nodes.new("ShaderNodeVertexColor"); color.layer_name = "Accent"
        separate = nodes.new("ShaderNodeSeparateColor")
        links.new(color.outputs["Color"], separate.inputs["Color"])
        bsdf.inputs["Emission Color"].default_value = accent
        multiply = nodes.new("ShaderNodeMath"); multiply.operation="MULTIPLY"
        multiply.inputs[1].default_value=2.8
        links.new(separate.outputs["Red"], multiply.inputs[0])
        links.new(multiply.outputs[0], bsdf.inputs["Emission Strength"])
    return mat


def prepare(obj, accent=0.0, armour=False, bevel=0.0, segments=2, planet=None):
    bpy.context.view_layer.objects.active = obj
    bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
    if bevel > 0:
        modifier=obj.modifiers.new("ManufacturedEdge", "BEVEL")
        modifier.width=bevel; modifier.segments=segments
        modifier.affect="EDGES"; modifier.limit_method="ANGLE"; modifier.harden_normals=True
        bpy.ops.object.modifier_apply(modifier=modifier.name)
    obj.data.materials.clear()
    obj.data.materials.append(material("M_PaxPlanet" if planet else ("M_PaxAccent" if accent else "M_PaxHull"), planet=planet))
    color=obj.data.color_attributes.get("Accent") or obj.data.color_attributes.new(name="Accent",type="BYTE_COLOR",domain="CORNER")
    for entry in color.data:
        entry.color=(accent,accent,accent,1)
    obj.data.color_attributes.active_color=color
    if not planet:
        uv=obj.data.uv_layers.active or obj.data.uv_layers.new(name="UVMap")
        coords=[v.co for v in obj.data.vertices]
        limits=[(min(v[i] for v in coords),max(v[i] for v in coords)) for i in range(3)]
        for poly in obj.data.polygons:
            axis=max(range(3),key=lambda i:abs(poly.normal[i])); axes=[i for i in range(3) if i!=axis]
            for loop_index in poly.loop_indices:
                point=coords[obj.data.loops[loop_index].vertex_index]
                u=(point[axes[0]]-limits[axes[0]][0])/max(limits[axes[0]][1]-limits[axes[0]][0],0.001)
                v=(point[axes[1]]-limits[axes[1]][0])/max(limits[axes[1]][1]-limits[axes[1]][0],0.001)
                uv.data[loop_index].uv=(u*0.98+0.01,(0.52 if armour else 0.02)+v*0.46)
        for poly in obj.data.polygons:
            poly.use_smooth=True
        weighted=obj.modifiers.new("WeightedPanelNormals", "WEIGHTED_NORMAL")
        weighted.keep_sharp=True; weighted.weight=50
        bpy.ops.object.modifier_apply(modifier=weighted.name)
    else:
        for poly in obj.data.polygons:
            poly.use_smooth=True
    return obj


def box(name, size, location, accent=0, armour=False, bevel=0.04, segments=2, rotation=None):
    bpy.ops.mesh.primitive_cube_add(size=1, location=location)
    obj=bpy.context.object;obj.name=name;obj.scale=size
    if rotation:
        obj.rotation_euler=rotation
    return prepare(obj,accent,armour,bevel,segments)


def cylinder(name, radius, depth, location, vertices=24, accent=0, armour=False, bevel=0.025, axis="X"):
    rotation=(0,math.pi/2,0) if axis=="X" else (0,0,0)
    bpy.ops.mesh.primitive_cylinder_add(vertices=vertices,radius=radius,depth=depth,location=location,rotation=rotation)
    obj=bpy.context.object;obj.name=name
    return prepare(obj,accent,armour,bevel,2)


def torus(name, major, minor, location, accent=0, segments=40, axis="X"):
    bpy.ops.mesh.primitive_torus_add(major_radius=major,minor_radius=minor,major_segments=segments,
                                    minor_segments=8,location=location,
                                    rotation=(0,math.pi/2,0) if axis=="X" else (0,0,0))
    obj=bpy.context.object;obj.name=name
    return prepare(obj,accent,False)


def loft(name, sections, location=(0,0,0), armour=True, bevel=0.06, segments=2):
    # Eight-sided chamfered sections make a deliberate armoured hull silhouette.
    profile=((1,.45),(.65,1),(-.65,1),(-1,.45),(-1,-.45),(-.65,-1),(.65,-1),(1,-.45))
    vertices=[(x+location[0],y*w+location[1],z*h+location[2]) for x,w,h in sections for y,z in profile]
    faces=[]
    for section in range(len(sections)-1):
        for i in range(8):
            faces.append((section*8+i,section*8+(i+1)%8,(section+1)*8+(i+1)%8,(section+1)*8+i))
    faces.append(tuple(reversed(range(8))))
    faces.append(tuple((len(sections)-1)*8+i for i in range(8)))
    mesh=bpy.data.meshes.new(name);mesh.from_pydata(vertices,[],faces);mesh.update()
    obj=bpy.data.objects.new(name,mesh);bpy.context.collection.objects.link(obj)
    # The ring profile is counterclockwise viewed from +X; recalculate explicitly.
    bpy.ops.object.select_all(action="DESELECT");obj.select_set(True);bpy.context.view_layer.objects.active=obj
    bpy.ops.object.mode_set(mode="EDIT");bpy.ops.mesh.select_all(action="SELECT")
    bpy.ops.mesh.normals_make_consistent(inside=False);bpy.ops.object.mode_set(mode="OBJECT")
    return prepare(obj,0,armour,bevel,segments)


def join(name, objects):
    bpy.ops.object.select_all(action="DESELECT")
    for obj in objects:
        obj.select_set(True)
    bpy.context.view_layer.objects.active=objects[0]
    if len(objects)>1:
        bpy.ops.object.join()
    obj=bpy.context.object;obj.name=name
    bpy.context.scene.cursor.location=(0,0,0)
    bpy.ops.object.origin_set(type="ORIGIN_CURSOR")
    # Explicit triangles eliminate exporter-dependent n-gon/modifier budget drift.
    triangulate=obj.modifiers.new("ExportTriangles","TRIANGULATE")
    bpy.ops.object.modifier_apply(modifier=triangulate.name)
    return obj


def triangles(obj):
    obj.data.calc_loop_triangles()
    return len(obj.data.loop_triangles)


def stats(obj):
    coords=[obj.matrix_world@v.co for v in obj.data.vertices]
    bounds=[[min(v[i] for v in coords) for i in range(3)],[max(v[i] for v in coords) for i in range(3)]]
    colors=obj.data.color_attributes.get("Accent")
    red=[entry.color[0] for entry in colors.data] if colors else []
    return {"name":obj.name,"triangles":triangles(obj),"vertices":len(obj.data.vertices),
            "material_slots":[slot.material.name for slot in obj.material_slots],
            "uv_layers":[uv.name for uv in obj.data.uv_layers],
            "bounds_metres":bounds,"dimensions_metres":[bounds[1][i]-bounds[0][i] for i in range(3)],
            "accent_range":[min(red),max(red)] if red else None,
            "negative_scale":any(v<0 for v in obj.scale),"pending_modifiers":len(obj.modifiers)}


def sha(path):
    return hashlib.sha256(Path(path).read_bytes()).hexdigest()


def export_asset(name,lods,ship=False):
    for i,obj in enumerate(lods):
        obj.name=name+"_LOD"+str(i)
    measures=[stats(obj) for obj in lods]
    assert len(lods)==3 and all(item["uv_layers"] for item in measures)
    assert all(len(item["material_slots"])<=2 for item in measures)
    assert all(not item["negative_scale"] and item["pending_modifiers"]==0 for item in measures)
    assert all(item["accent_range"] is not None for item in measures)
    if ship:
        assert measures[0]["triangles"]<=70000, measures
        assert measures[2]["triangles"]<=5000, measures
        assert measures[0]["accent_range"]==[0.0,1.0], measures
    path=OUT/(name+".fbx")
    bpy.ops.object.select_all(action="DESELECT")
    for obj in lods:
        obj.select_set(True)
    bpy.context.view_layer.objects.active=lods[0]
    bpy.ops.export_scene.fbx(filepath=str(path),use_selection=True,object_types={"MESH"},
        global_scale=1.0,apply_unit_scale=True,apply_scale_options="FBX_SCALE_ALL",
        axis_forward="-Y",axis_up="Z",mesh_smooth_type="FACE",colors_type="LINEAR",
        use_mesh_modifiers=False,add_leaf_bones=False,bake_anim=False,path_mode="STRIP")
    for obj in lods[1:]:
        obj.hide_render=True;obj.hide_set(True)
    # Save editable DCC source with image paths relative to the project source file.
    source_path=SOURCE/(name+".blend")
    bpy.ops.wm.save_as_mainfile(filepath=str(source_path),relative_remap=True)
    result={"name":name,"fbx":str(path),"fbx_sha256":sha(path),"source_blend":str(source_path),
            "source_sha256":sha(source_path),"lods":measures,
            "coordinate_contract":{"blender_units":"metres","forward":"+X","up":"+Z",
                                   "fbx_axis_forward":"-Y","fbx_axis_up":"Z","fbx_unit_scale":100},
            "texture_contract":{"normal":"OpenGL +Y; Unreal importer flips green", "orm":"R=AO,G=roughness,B=metallic","uv":"UV0"},
            "generator":"build_ships.py" if ship else "build_planets.py",
            "blender":bpy.app.version_string,"provenance":"Original deterministic procedural project asset; no external asset/provider inputs",
            "license":"LicenseRef-ProjectOriginal","validated":True}
    (OUT/"Manifests"/(name+".json")).write_text(json.dumps(result,indent=2),encoding="utf8")
    log(name+" triangles "+" / ".join(str(m["triangles"]) for m in measures))
    return result


def render_preview(name,obj,top=False,planet=False):
    scene=bpy.context.scene
    scene.render.engine="CYCLES"
    scene.cycles.samples=32
    scene.cycles.use_denoising=True
    scene.render.resolution_x=1280;scene.render.resolution_y=800;scene.render.resolution_percentage=100
    scene.render.image_settings.file_format="PNG"
    scene.view_settings.view_transform="AgX"
    scene.world=bpy.data.worlds.new("DeepSpaceReview")
    scene.world.use_nodes=True
    scene.world.node_tree.nodes.clear()
    background=scene.world.node_tree.nodes.new("ShaderNodeBackground")
    world_output=scene.world.node_tree.nodes.new("ShaderNodeOutputWorld")
    scene.world.node_tree.links.new(background.outputs["Background"],world_output.inputs["Surface"])
    background.inputs[0].default_value=(0.012,0.018,0.035,1)
    background.inputs[1].default_value=0.35
    center=(Vector(stats(obj)["bounds_metres"][0])+Vector(stats(obj)["bounds_metres"][1]))*.5
    dimension=max(obj.dimensions)
    camera_data=bpy.data.cameras.new("ReviewCamera");camera=bpy.data.objects.new("ReviewCamera",camera_data)
    scene.collection.objects.link(camera);scene.camera=camera
    camera.location=center+Vector((dimension*.95,-dimension*1.12,dimension*.9) if not top else (0,0,dimension*2))
    camera.rotation_euler=(center-camera.location).to_track_quat("-Z","Y").to_euler()
    camera_data.type="ORTHO";camera_data.ortho_scale=dimension*(1.9 if planet else 1.18)
    if planet:
        background.inputs[1].default_value=0.08
        sun_data=bpy.data.lights.new("PlanetSun","SUN");sun_data.energy=3.2;sun_data.angle=.008
        sun=bpy.data.objects.new("PlanetSun",sun_data);scene.collection.objects.link(sun)
        sun.rotation_euler=(.45,-.6,-.5)
    for label,offset,energy,color in (("Key",(.1,-.6,1.2),1600,(1,.91,.78)),
                                     ("Rim",(-.3,.7,.6),2200,(.35,.62,1)),
                                     ("Fill",(.9,-.3,-.05),450,(.55,.7,1))):
        light_data=bpy.data.lights.new(label,"AREA");light_data.energy=energy*(dimension/15)**2*(.08 if planet else 1.0)
        light_data.shape="DISK";light_data.size=dimension*.7;light_data.color=color
        light=bpy.data.objects.new(label,light_data);scene.collection.objects.link(light)
        light.location=center+Vector(offset)*dimension
        light.rotation_euler=(center-light.location).to_track_quat("-Z","Y").to_euler()
    path=PREVIEW/(name+("_top" if top else "_hero")+".png")
    scene.render.filepath=str(path)
    bpy.ops.render.render(write_still=True)
    bpy.data.objects.remove(camera,do_unlink=True)
    for obj_light in list(scene.objects):
        if obj_light.type=="LIGHT":
            bpy.data.objects.remove(obj_light,do_unlink=True)
    log("Preview "+str(path))


def write_manifest():
    assets=[json.loads(p.read_text(encoding="utf8")) for p in sorted((OUT/"Manifests").glob("*.json"))]
    textures=[]
    for path in sorted(TEXTURES.glob("*.png")):
        image=bpy.data.images.load(str(path),check_existing=True)
        textures.append({"file":str(path),"sha256":sha(path),"size":list(image.size),
                         "srgb":"BaseColor" in path.name,"normal_convention":"OpenGL +Y" if "Normal" in path.name else None})
    manifest={"schema":1,"project":"PaxAeterna","production":"2026-11-16 Modern Pax approved slice",
        "assets":assets,"textures":textures,"required_ship_lod2_max":5000,
        "tool":"Blender "+bpy.app.version_string,"local_only":True,"paid_provider_jobs":[],
        "provenance":"Original local Python/Numpy geometry and texture generation; no external image/model data",
        "generator_sources":[{"file":str(p),"sha256":sha(p)} for p in sorted(ROOT.glob("*.py"))]}
    (OUT/"asset-manifest.json").write_text(json.dumps(manifest,indent=2),encoding="utf8")
