"""Build original Sector Survival rigid rigs, LOD meshes, and a checked FBX manifest in Blender."""
from __future__ import annotations

import argparse
import hashlib
import json
import math
from pathlib import Path
import sys

import bpy
from mathutils import Matrix, Vector

PROJECT = Path(__file__).resolve().parents[2]
SOURCE = PROJECT / 'Assets/Survival'
DEFAULT_DESTINATION = SOURCE / 'Models'

# linear RGB, metallic, roughness, emissive strength
PALETTE = {
    'Frame': ([.028, .046, .061], .78, .37, 0.),
    'Steel': ([.24, .34, .42], .73, .34, 0.),
    'Ceramic': ([.70, .79, .78], .13, .32, 0.),
    'Amber': ([1., .51, .13], .24, .29, 1.8),
    'Ion': ([.17, .72, 1.], .27, .26, 1.9),
    'Mycelium': ([.095, .27, .15], .06, .37, 0.),
    'Chitin': ([.44, .61, .39], .06, .30, 0.),
    'Venom': ([.56, 1., .31], .14, .30, 1.65),
    'Violet': ([.40, .20, .69], .46, .21, 0.),
    'Prism': ([.78, .55, 1.], .30, .20, .95),
    'Salt': ([.56, .76, .88], .33, .20, .18),
    'Ember': ([.92, .12, .082], .32, .32, 1.4),
    'Rust': ([.38, .12, .073], .46, .53, 0.),
}


def digest(path: Path) -> str:
    with path.open('rb') as stream:
        return hashlib.file_digest(stream, 'sha256').hexdigest()


def reset() -> None:
    bpy.ops.wm.read_factory_settings(use_empty=True)
    bpy.context.scene.unit_settings.system = 'METRIC'
    bpy.context.scene.unit_settings.scale_length = 1.0
    bpy.context.scene.render.fps = 30
    bpy.context.preferences.filepaths.save_version = 0


def material(key: str):
    name = 'M_Survival_' + key
    existing = bpy.data.materials.get(name)
    if existing:
        return existing
    color, metal, roughness, emission = PALETTE[key]
    mat = bpy.data.materials.new(name)
    mat.diffuse_color = (*color, 1.)
    mat.use_nodes = True
    node = mat.node_tree.nodes.get('Principled BSDF')
    node.inputs['Base Color'].default_value = (*color, 1.)
    node.inputs['Metallic'].default_value = metal
    node.inputs['Roughness'].default_value = roughness
    node.inputs['Emission Color'].default_value = (*color, 1.)
    node.inputs['Emission Strength'].default_value = emission
    return mat


class Assembly:
    def __init__(self, lod: int):
        self.lod = lod
        self.parts = []
        self.segments = (18, 12, 6)[lod]

    def part(self, label, mat, bone, size=None, rotation=None):
        obj = bpy.context.object
        obj.name = label
        if size is not None:
            obj.scale = size
        if rotation is not None:
            obj.rotation_euler = rotation
        obj.data.materials.append(material(mat))
        if bone:
            obj.vertex_groups.new(name=bone).add(list(range(len(obj.data.vertices))), 1., 'REPLACE')
        self.parts.append(obj)
        return obj

    def box(self, label, at, dimensions, mat='Steel', bone=None, angle=0., bevel=.028):
        bpy.ops.mesh.primitive_cube_add(size=1., location=at)
        obj = self.part(label, mat, bone, dimensions, (0., 0., angle))
        bpy.ops.object.transform_apply(location=False, rotation=False, scale=True)
        if bevel and self.lod == 0:
            mod = obj.modifiers.new(name='Cast edge', type='BEVEL')
            mod.width = min(bevel, min(dimensions)*.19)
            mod.segments = 1
            bpy.ops.object.modifier_apply(modifier=mod.name)
        return obj

    def sphere(self, label, at, dimensions, mat='Steel', bone=None):
        bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=2 if self.lod < 2 else 1, radius=1., location=at)
        return self.part(label, mat, bone, dimensions)

    def barrel(self, label, at, radius, length, mat='Steel', bone=None, axis='X', tip=None):
        bpy.ops.mesh.primitive_cone_add(vertices=self.segments, radius1=radius, radius2=radius if tip is None else tip,
                                        depth=length, location=at)
        turn = (0., math.pi/2, 0.) if axis == 'X' else (math.pi/2, 0., 0.) if axis == 'Y' else (0., 0., 0.)
        return self.part(label, mat, bone, rotation=turn)

    def ring(self, label, at, radius, thickness, mat='Ion', bone=None, axis='Z'):
        turn = (0., math.pi/2, 0.) if axis == 'X' else (math.pi/2, 0., 0.) if axis == 'Y' else (0., 0., 0.)
        bpy.ops.mesh.primitive_torus_add(major_segments=self.segments, minor_segments=(6, 4, 3)[self.lod],
                                         major_radius=radius, minor_radius=thickness, location=at, rotation=turn)
        return self.part(label, mat, bone)

    def slab(self, label, xy, low, high, mat='Steel', bone=None):
        count = len(xy)
        winding = sum(xy[i][0] * xy[(i+1) % count][1] - xy[(i+1) % count][0] * xy[i][1] for i in range(count))
        if winding < 0:
            xy = list(reversed(xy))
        vertices = [(x,y,z) for z in (low, high) for x,y in xy]
        faces = [tuple(reversed(range(count))), tuple(range(count, 2*count))]
        for i in range(count):
            nxt = (i+1) % count
            faces.append((i, nxt, count+nxt, count+i))
        mesh = bpy.data.meshes.new(label)
        mesh.from_pydata(vertices, [], faces)
        mesh.update()
        obj = bpy.data.objects.new(label, mesh)
        bpy.context.collection.objects.link(obj)
        if not bpy.context.object:
            bpy.context.view_layer.objects.active = obj
        mesh.materials.append(material(mat))
        if bone:
            obj.vertex_groups.new(name=bone).add(list(range(len(mesh.vertices))), 1., 'REPLACE')
        self.parts.append(obj)

    def connect(self, name):
        bpy.ops.object.select_all(action='DESELECT')
        for obj in self.parts:
            obj.select_set(True)
        bpy.context.view_layer.objects.active = self.parts[0]
        bpy.ops.object.join()
        obj = bpy.context.object
        bpy.ops.object.transform_apply(location=True, rotation=True, scale=True)
        obj.name = name
        obj.data.name = name
        add_atlas_uv(obj.data)
        return obj


def add_atlas_uv(mesh) -> None:
    """Independent normalized planar islands in a deterministic padded grid."""
    for layer in list(mesh.uv_layers):
        mesh.uv_layers.remove(layer)
    target = mesh.uv_layers.new(name='UV0')
    count = math.ceil(math.sqrt(len(mesh.polygons)))
    if count == 0:
        raise ValueError('Cannot export geometry with no faces')
    for index, polygon in enumerate(mesh.polygons):
        drop = max(range(3), key=lambda axis: abs(polygon.normal[axis]))
        u, v = [axis for axis in range(3) if axis != drop]
        coordinates = [(mesh.vertices[mesh.loops[loop].vertex_index].co[u],
                        mesh.vertices[mesh.loops[loop].vertex_index].co[v]) for loop in polygon.loop_indices]
        u0, v0 = (min(pair[i] for pair in coordinates) for i in (0, 1))
        span_u = max(pair[0] for pair in coordinates) - u0
        span_v = max(pair[1] for pair in coordinates) - v0
        scale = max(span_u, span_v)
        if scale < 1.e-7:
            raise ValueError('Zero-area face in the atlas')
        for loop, (a, b) in zip(polygon.loop_indices, coordinates):
            target.data[loop].uv = (((index % count) + .07 + .86 * (a-u0)/scale)/count,
                                    ((index // count) + .07 + .86 * (b-v0)/scale)/count)


def terran(a):
    a.slab('Wedge chamfered chest', [(-.43,-.38),(.33,-.48),(.54,-.23),(.55,.23),(.32,.48),(-.44,.38)],
           .86, 1.42, 'Steel', 'Torso')
    a.box('Pilot pressure helmet', (.22, .02, 1.58), (.49, .50, .40), 'Ceramic', 'Torso')
    a.box('Polarized visor', (.477, .02, 1.63), (.047, .36, .12), 'Ion', 'Torso')
    a.box('Reactor pack', (-.52, .02, 1.14), (.26, .56, .53), 'Frame', 'Torso')
    a.box('Hip servo core', (-.02, 0., .77), (.46, .58, .24), 'Frame', 'Torso')
    for index, sign in enumerate((-1, 1)):
        arm, leg = f'Arm{index}', f'Leg{index}'
        a.box('Shoulder armor', (-.09, sign*.57, 1.35), (.50, .35, .27), 'Ceramic', arm)
        a.box('Forearm plate', (.23, sign*.61, 1.02), (.57, .27, .32), 'Steel', arm)
        a.box('Arm identification stripe', (.34, sign*.754, 1.04), (.22, .042, .15), 'Amber', arm)
        a.box('Piston thigh', (-.03, sign*.27, .52), (.33, .32, .40), 'Frame', leg)
        a.box('Angular shin', (.075, sign*.27, .24), (.41, .29, .43), 'Steel', leg)
        a.box('Mineral foot', (.20, sign*.27, .09), (.58, .34, .18), 'Frame', leg)
        if a.lod < 2:
            a.barrel('Coupled hip piston', (.04, sign*.38, .66), .095, .20, 'Amber', leg, axis='Z')
        if a.lod == 0:
            for rib in range(3):
                a.box('Rounded pack grille', (-.665, sign*.09, 1.16+rib*.09), (.058, .13, .031), 'Ion', 'Torso')
            a.barrel('Radio mast', (-.44, sign*.27, 1.61), .027, .34, 'Frame', 'Torso', axis='Z')
    return [('Torso',(0,0,.76),'root'), ('Arm0',(-.08,-.56,1.41),'Torso'), ('Arm1',(-.08,.56,1.41),'Torso'),
            ('Leg0',(-.02,-.27,.75),'Torso'), ('Leg1',(-.02,.27,.75),'Torso')]


def organic(a):
    a.sphere('Chitin mantle', (0,0,1.05), (.73,.67,.36), 'Mycelium', 'Torso')
    a.sphere('Suspended drive bulb', (.30,0,.91), (.61,.43,.31), 'Venom', 'Torso')
    a.sphere('Sensing node', (.61,0,1.23), (.25,.31,.23), 'Chitin', 'Torso')
    a.sphere('Forward aperture', (.81,0,1.31), (.09,.14,.10), 'Venom', 'Torso')
    bones=[('Torso',(0,0,.92),'root')]
    for index in range(6):
        angle=(index+.5)*math.tau/6
        x,y=math.cos(angle),math.sin(angle)
        name=f'Cilium{index}'
        bones.append((name,(.44*x,.39*y,1.07),'Torso'))
        a.sphere('Chitin petal', (.62*x,.62*y,1.08), (.32,.23,.18), 'Chitin', name)
        a.slab('Curled pointed fin', [(.69*x-.10*y,.68*y+.10*x),(1.18*x,1.06*y),(.71*x+.13*y,.71*y-.13*x)],
               .66, 1.00, 'Mycelium', name)
        if a.lod < 2:
            a.sphere('Luminous organ',(.76*x,.72*y,1.19), (.11,.12,.054), 'Venom', name)
        if a.lod == 0:
            a.sphere('Mantle nodule',(.40*x,.39*y,1.37), (.12,.09,.05), 'Chitin', 'Torso')
    a.ring('Lower drive diaphragm', (0,0,.62), .40, .075, 'Ion','Torso')
    return bones


def prism(a, label, at, r, length, mat, bone=None):
    center = Vector(at)
    for sign in (-1,1):
        a.barrel(label, center+Vector((0,0,length*.22*sign)), r if sign==1 else .025, length*.6,
                 mat,bone,axis='Z',tip=.025 if sign==1 else r)


def crystal(a):
    prism(a,'Faceted convergence heart',(0,0,1.22),.46,1.01,'Violet','Torso')
    prism(a,'Exposed luminous spindle',(.37,0,1.27),.22,.77,'Prism','Torso')
    a.ring('Counterspinning gravity halo',(0,0,.67),.64,.052,'Salt','Halo')
    prism(a,'Floating crown',(.015,0,1.9),.23,.50,'Prism','Crown')
    bones=[('Torso',(0,0,1.0),'root'),('Crown',(0,0,1.8),'Torso'),('Halo',(0,0,.67),'Torso')]
    for index, sign in enumerate((-1,1)):
        bone=f'Shard{index}'
        bones.append((bone,(.015,sign*.64,1.32),'Torso'))
        prism(a,'Paired shoulder blade',(.02,sign*.66,1.29),.23,.86,'Violet',bone)
        prism(a,'Disjoint secondary shard',(-.29,sign*.82,1.17),.145,.53,'Prism',bone)
        if a.lod < 2:
            prism(a,'Aperture shard',(.28,sign*.65,1.18),.115,.40,'Salt',bone)
    if a.lod < 2:
        for index in range(5):
            angle=index*math.tau/5
            prism(a,'Halo focal facet',(.62*math.cos(angle),.62*math.sin(angle),.64),.09,.22,'Ion','Halo')
    return bones


ENEMY_SPAN = {'scrapper':(.32,.44),'rift_runner':(.31,.46),'corsair':(.31,.46),'spore_bastion':(.55,.62),
              'siege_brute':(.55,.68),'prism_sentinel':(.68,.62),'relay_warden':(.50,.44),'signal_wraith':(.31,.46)}


def enemy_bones(key):
    """Four rigid bones: body, two side appendages and a sensor head."""
    height, span = ENEMY_SPAN[key]
    return [('Core',(0,0,height),'root'), ('Limb0',(.10,-span,height),'Core'),
            ('Limb1',(.10,span,height),'Core'), ('Sensor',(.42,0,height+.30),'Core')]


def enemy_pose(rig, key, motion, length):
    """Rigid-bone clips shared by every enemy hull; death ends at rest."""
    heavy = key in ('siege_brute','spore_bastion','relay_warden')
    for frame in range(1, length+2):
        angle = math.tau*(frame-1)/length
        progress = (frame-1)/length
        for bone in rig.pose.bones:
            bone.rotation_mode = 'XYZ'
            bone.rotation_euler = (0., 0., 0.)
            bone.location = (0., 0., 0.)
            name = bone.name
            if name == 'Core':
                if motion == 'Idle':
                    bone.location.z = (.012 if heavy else .022)*math.sin(2*angle)
                    bone.rotation_euler.x = .012*math.sin(angle)
                elif motion == 'Move':
                    bone.location.z = (.030 if heavy else .045)*math.sin(2*angle)
                    bone.rotation_euler.z = (.045 if heavy else .075)*math.sin(angle)
                elif motion == 'Attack':
                    bone.rotation_euler.x = (.16 if heavy else .28)*math.sin(angle)
                    bone.location.x = (.035 if heavy else .060)*math.sin(angle)
                elif motion == 'Hit':
                    bone.rotation_euler.z = .085*math.sin(angle)
                    bone.location.z = -.022*math.sin(angle)
                elif motion == 'Death':
                    bone.rotation_euler.y = .9*progress
                    bone.location.z = -.55*progress*progress
            elif name in ('Limb0','Limb1'):
                sign = -1 if name.endswith('0') else 1
                if motion == 'Idle':
                    bone.rotation_euler.z = (.05 if heavy else .09)*sign*math.sin(angle)
                elif motion == 'Move':
                    bone.rotation_euler.z = (.16 if heavy else .26)*sign*math.sin(angle)
                    bone.rotation_euler.x = .06*math.cos(angle)
                elif motion == 'Attack':
                    bone.rotation_euler.z = .22*sign*math.sin(angle)
                    bone.location.x = .09*math.sin(angle)
                elif motion == 'Hit':
                    bone.rotation_euler.z = -.12*sign*math.sin(angle)
                elif motion == 'Death':
                    bone.rotation_euler.z = .35*sign*progress
                    bone.rotation_euler.x = .22*progress
            elif name == 'Sensor':
                if motion == 'Idle':
                    bone.rotation_euler.z = .06*math.sin(angle)
                elif motion == 'Move':
                    bone.rotation_euler.z = .12*math.sin(angle)
                    bone.rotation_euler.x = .05*math.sin(2*angle)
                elif motion == 'Attack':
                    bone.rotation_euler.x = -.18*math.sin(angle)
                elif motion == 'Hit':
                    bone.rotation_euler.x = .16*math.sin(angle)
                elif motion == 'Death':
                    bone.rotation_euler.x = -.30*progress
            bone.keyframe_insert(data_path='location', frame=frame, group=name)
            bone.keyframe_insert(data_path='rotation_euler', frame=frame, group=name)


def enemy(a, key):
    colors = {'scrapper':('Rust','Ember'), 'rift_runner':('Frame','Amber'), 'corsair':('Steel','Ember'),
              'spore_bastion':('Mycelium','Venom'), 'siege_brute':('Frame','Ember'),
              'prism_sentinel':('Violet','Prism'), 'relay_warden':('Steel','Ion'), 'signal_wraith':('Salt','Prism')}
    shell, light=colors[key]
    if key == 'scrapper':
        a.box('Uneven scrap shell',(0,0,.40),(.98,.67,.45),shell,'Core',angle=.11)
        a.box('Visor',(.49,0,.48),(.07,.43,.15),light,'Sensor')
        for index, sign in enumerate((-1,1)):
            bone=f'Limb{index}'
            a.box('Bent pincer',(.16,sign*.43,.29),(.63,.17,.18),'Steel',bone,angle=.28*sign)
            a.barrel('Cast rotor',(-.40,sign*.28,.21),.21,.17,'Frame',bone,axis='Y')
    elif key in ('rift_runner','corsair','signal_wraith'):
        thin=key=='rift_runner'; scale=1.11 if thin else .86
        a.slab('Forward knife hull',[(-.68,-.31*scale),(.46,-.33*scale),(1.10,0),(.46,.33*scale),(-.68,.31*scale)],.22,.48,shell,'Core')
        for index, sign in enumerate((-1,1)):
            bone=f'Limb{index}'
            a.slab('Swept afterplane',[(-.54,sign*.16),(.38,sign*.22),(-.54,sign*.94),(-.87,sign*.63)],.18,.36,
                   'Salt' if key=='signal_wraith' else 'Frame',bone)
            a.barrel('Directional emitter',(-.26,sign*.46,.31),.099,.67,light,bone)
        a.sphere('Opaque cockpit',(.26,0,.51),(.32,.18,.14),light,'Sensor')
        if key=='corsair':
            a.box('Port asymmetric package',(-.40,.49,.50),(.61,.27,.28),shell,'Limb1',angle=-.12)
            a.barrel('Starboard lance',(.28,-.53,.30),.12,.95,'Steel','Limb0')
        elif key=='signal_wraith':
            a.ring('Phasing sensor torus',(-.13,0,.46),.46,.046,light,'Core')
    elif key == 'spore_bastion':
        a.sphere('Fungal shielding cap',(0,0,.64),(.86,.84,.58),shell,'Core')
        for index in range(5):
            angle=index*math.tau/5
            x,y=math.cos(angle),math.sin(angle)
            a.sphere('Brood sac',(.62*x,.62*y,.55),(.37,.28,.43),'Chitin','Limb0' if y<0 else 'Limb1')
            a.sphere('Irradiated porthole',(.93*x,.87*y,.76),(.13,.10,.12),light,'Core')
        a.ring('Flaring hard edge',(0,0,.34),.65,.08,light,'Core')
    elif key == 'siege_brute':
        a.box('Tracked siege block',(0,0,.55),(1.27,1.17,.75),shell,'Core')
        for index, sign in enumerate((-1,1)):
            bone=f'Limb{index}'
            a.box('Broad metal tread',(-.08,sign*.67,.24),(1.36,.47,.46),'Steel',bone)
            a.barrel('Wide grav tube',(.43,sign*.35,.85),.26,1.07,'Rust',bone)
            a.ring('Pressure warning rim',(.985,sign*.35,.85),.22,.04,light,bone,axis='X')
        a.box('Commander cap',(-.27,0,1.03),(.66,.68,.36),'Rust','Sensor')
    elif key == 'prism_sentinel':
        prism(a,'Standing beam concentrate',(0,0,.93),.58,1.64,shell,'Core')
        a.ring('Sentinel lattice',(0,0,.68),.77,.084,light,'Core')
        for index, sign in enumerate((-1,1)):
            prism(a,'Floating mirror slice',(.20,sign*.88,.96),.26,.88,'Salt',f'Limb{index}')
        prism(a,'Blazing forward lens',(.49,0,.93),.31,.84,light,'Sensor')
    elif key == 'relay_warden':
        a.box('Avionics base',(0,0,.50),(1.12,.83,.41),shell,'Core')
        a.ring('Drone return guide',(0,0,.55),.65,.066,light,'Core')
        a.barrel('Radar stem',(0,0,.80),.13,.47,'Frame','Sensor',axis='Z')
        for index, sign in enumerate((-1,1)):
            bone=f'Limb{index}'
            a.box('Paired directional panels',(.10,sign*.44,1.04),(.72,.34,.12),shell,bone,angle=sign*.25)
            a.barrel('Broad-spectrum sensor',(.29,sign*.42,1.16),.13,.36,light,bone)
    if a.lod == 0:
        for index in range(3):
            a.box('Maintenance status marker',(-.32+index*.12,.05,.67),(.052,.065,.040),light,'Core')
        for index in range(6):
            side=-1 if index%2 else 1
            a.box('Hull armour seam',(-.30+.14*index,side*.22,.52),(.085,.30,.028),'Frame','Core')
        for index in range(4):
            a.box('Deep vent port',(-.44,.18-.12*index,.44),(.14,.052,.075),'Ember','Core')
    return enemy_bones(key)


WEAPON_TINTS = ('Amber','Ember','Ion','Prism','Ion','Ember','Amber','Ion','Venom','Salt','Prism','Violet','Amber','Prism','Ion')


def weapon(a, index):
    tint=WEAPON_TINTS[index]
    length=(1.04,.76,.68,1.02,.61,1.12,.54,.69,.82,.63,.90,.81,.74,.91,.75)[index]
    a.box('Common mounting tongue', (-.29,0,.015),(.26,.26,.22),'Frame')
    if index in (0,1,5,10,13):
        a.box('Reinforced breech',(-.06,0,.17),(.55,.42,.31),'Steel')
        offsets=(0.,) if index in (0,5) else (-.15,0,.15) if index==1 else (-.12,.12)
        for y in offsets:
            radius=.22 if index==5 else .073 if index==13 else .115
            a.barrel('Firing bore',(.30+length*.26,y,.18),radius,length,tint if index==10 else 'Frame',tip=radius*.82)
            a.ring('Mechanism collar',(.30+length*.74,y,.18),radius,.022,tint,axis='X')
        if index==0:
            for i in range(4 if a.lod<2 else 2): a.ring('Induction winding',(.05+i*.17,0,.18),.15,.024,'Amber',axis='X')
        if index==5:
            a.box('Torpedo saddle',(.05,0,-.02),(.76,.47,.18),'Rust')
    elif index in (2,4,8,12):
        a.sphere('Emitter mantle',(.04,0,.16),(.44,.37,.23),'Steel')
        count={2:3,4:2,8:4,12:5}[index]
        for i in range(count):
            y=(i-(count-1)/2)*.24
            a.box('Divergent concentrating fork',(.34,y,.16),(.48,.14,.15),'Frame',angle=y*.8)
            a.sphere('Terminating lens',(.59,y*1.36,.22),(.10,.105,.10),tint)
        if index in (8,12):
            a.ring('Swarm feed loop',(.17,0,.27),.36,.055,tint)
        if index==4:
            a.ring('Raised arc induction shunt',(-.21,0,.37),.24,.052,'Ion',axis='Y')
        if index==8:
            prism(a,'Open plasma focal cage',(.17,0,.29),.19,.53,'Venom')
        if index==12:
            a.barrel('Homing cartridge pedestal',(-.28,0,.36),.19,.35,'Amber',axis='Z')
    elif index in (3,9,11,14):
        a.box('Field generator cage',(-.04,0,.135),(.62,.46,.29),'Frame')
        prism(a,'Exposed precision core',(.37,0,.17),.19,.49,tint)
        for i in range(3 if a.lod==0 else 2):
            radius=.21 if index==3 else .30+i*.051
            a.ring('Diffraction waveguide',(.28+i*.16,0,.17),radius,.036,'Violet' if index==11 else tint,axis='X')
        a.box('Shield bus line',(-.08,0,.32),(.43,.09,.053),tint)
        if index==9:
            for sign in (-1,1): a.box('Frost condenser fin',(.045,.33*sign,.18),(.60,.17,.13),'Salt',angle=sign*.25)
        if index==11:
            a.sphere('Encapsulated gravity throat',(.58,0,.16),(.21,.28,.27),'Frame')
        if index==14:
            a.slab('Aegis shield wing',[(-.39,-.45),(.08,-.55),(.30,-.27),(.25,.27),(.08,.55),(-.39,.45)],.10,.23,'Salt')
    else:
        a.barrel('Rotary communications hub',(.13,0,.16),.34,.29,'Frame',axis='Z')
        a.ring('Control loop',(.15,0,.30),.35,.056,tint)
        for i in range(3 if index==6 else 4):
            direction=i*math.tau/(3 if index==6 else 4)
            a.box('Release cam',(.12+.37*math.cos(direction),.40*math.sin(direction),.19),(.21,.105,.15),'Steel',angle=direction)
        if index==7:
            a.barrel('Twin antenna',(.14,0,.48),.064,.31,tint,axis='Z')
    if a.lod == 0:
        for i in range(4): a.box('Machined identification notch',(-.23+i*.115,-.179,.355),(.041,.056,.032),tint)


def prop(a, key):
    if key=='cargo_vault':
        a.box('Sealed reinforced vault',(0,0,.53),(2.21,1.70,1.05),'Steel')
        for sign in (-1,1): a.box('Armored transport runner',(0,sign*.70,.38),(2.34,.39,.64),'Frame')
        for i in range(3): a.box('Cargo retainer',(-.64+i*.64,0,1.12),(.11,1.53,.13),'Amber')
    elif key=='power_relay':
        a.barrel('Generator foot',(0,0,.16),.60,.32,'Frame',axis='Z')
        a.barrel('Triplex transmission tower',(0,0,.95),.16,1.60,'Steel',axis='Z')
        for z in (.53,.82,1.27): a.ring('Ion coil',(0,0,z),.42,.085,'Ion')
        a.sphere('Vented transmitter',(0,0,1.79),(.24,.24,.23),'Ion')
    elif key=='broken_bulkhead':
        a.slab('Cutout bulkhead',[(-1.40,-.51),(.71,-.67),(1.24,-.36),(.60,.01),(1.35,.62),(-1.19,.75)],.10,.70,'Steel')
        a.box('Cracked reinforcement',(-.27,.16,.45),(1.76,.145,.61),'Rust',angle=-.31)
        a.box('Hazard wear edge',(-.69,-.41,.78),(.91,.13,.12),'Amber',angle=.101)
    elif key=='crystal_spire':
        a.sphere('Fractured mineral base',(0,0,.32),(.89,.66,.33),'Frame')
        for i,(x,y,h) in enumerate(((0,0,1.65),(.47,.13,1.03),(-.33,.48,.88),(-.58,-.22,.68))):
            prism(a,'Mineral shard',(x,y,.36+h*.47),.28 if not i else .19,h,'Prism' if not i else 'Violet')
    elif key=='mycelium_vent':
        a.sphere('Grafted foundation',(0,0,.19),(.81,.75,.20),'Mycelium')
        for i in range(5):
            angle=i*math.tau/5
            x,y=.49*math.cos(angle),.49*math.sin(angle)
            a.sphere('Spore cavity',(x,y,.38),(.29,.26,.35),'Chitin')
            a.ring('Vent collar',(x,y,.60),.175,.036,'Venom')
    elif key=='repair_anchor':
        a.barrel('Fastening substrate',(0,0,.13),.62,.26,'Steel',axis='Z')
        a.barrel('Dock actuator',(0,0,.42),.42,.50,'Frame',axis='Z')
        a.ring('Repair alignment light',(0,0,.69),.43,.055,'Ion')
        for sign in (-1,1): a.box('Clamp footing',(.12,sign*.61,.37),(.61,.20,.22),'Ceramic')


def create_rig(mesh,bones):
    rig=bpy.data.objects.new('Armature',bpy.data.armatures.new('SurvivalRig'))
    bpy.context.collection.objects.link(rig)
    bpy.context.view_layer.objects.active=rig
    rig.select_set(True)
    bpy.ops.object.mode_set(mode='EDIT')
    for name, head, parent in [('root',(0,0,0),None),*bones]:
        edit=rig.data.edit_bones.new(name)
        edit.head=head
        edit.tail=Vector(head)+Vector((0,0,.22))
        if parent:
            edit.parent=rig.data.edit_bones[parent]
    bpy.ops.object.mode_set(mode='OBJECT')
    mesh.parent=rig
    mod=mesh.modifiers.new('Rigid bone weights','ARMATURE')
    mod.object=rig
    return rig


def pose(rig, race, motion, length):
    for frame in range(1,length+2):
        angle=math.tau*(frame-1)/length
        moving=motion=='Move'
        for bone in rig.pose.bones:
            bone.rotation_mode='XYZ'
            bone.rotation_euler=(0.,0.,0.)
            bone.location=(0.,0.,0.)
            name=bone.name
            if name=='Torso':
                beat = math.cos(2*angle) if race=='Terran' else math.sin(angle)
                bone.location.y=(.035 if motion=='Idle' else .07)*beat
                bone.rotation_euler.x=(.027 if not moving else .15)*math.sin(angle)
                if moving and race!='Terran': bone.rotation_euler.z=.145+.035*math.cos(angle)
            elif name.startswith(('Arm','Leg','Cilium','Shard')):
                index=int(name[-1]); sign=-1 if index%2 else 1
                if race=='Terran':
                    weight=(.44 if name.startswith('Leg') else .35) if moving else .017
                    bone.rotation_euler.z=weight*sign*math.sin(angle)
                    if name.startswith('Leg') and moving:
                        bone.location.y=.11*max(0.,sign*math.sin(angle))
                elif race=='Organic':
                    bone.rotation_euler.z=(.31 if moving else .105)*math.sin(angle+index*math.pi/3)
                    bone.location.y=(.055 if moving else .025)*math.cos(angle+index*math.pi/3)
                else:
                    bone.rotation_euler.z=(.19 if moving else .075)*sign*math.sin(angle)
                    bone.location.y=(.095 if moving else .055)*sign*math.cos(angle)
            elif name=='Halo':
                bone.rotation_euler.y=(.25 if moving else .10)*math.sin(angle)
            elif name=='Crown':
                bone.location.y=(.05 if moving else .09)*math.sin(angle+.58)
            bone.keyframe_insert(data_path='location',frame=frame,group=name)
            bone.keyframe_insert(data_path='rotation_euler',frame=frame,group=name)


def fbx(path, objects, *, animation=False):
    bpy.ops.object.select_all(action='DESELECT')
    for obj in objects: obj.select_set(True)
    bpy.context.view_layer.objects.active=objects[0]
    result=bpy.ops.export_scene.fbx(filepath=str(path), use_selection=True,
        object_types={'ARMATURE','MESH'}, global_scale=1., apply_unit_scale=True, apply_scale_options='FBX_SCALE_ALL',
        axis_forward='-Y', axis_up='Z', mesh_smooth_type='FACE', add_leaf_bones=False, use_mesh_modifiers=not animation,
        bake_anim=animation, bake_anim_use_all_actions=False, bake_anim_use_nla_strips=False,
        bake_anim_simplify_factor=0.0, use_custom_props=False)
    if 'FINISHED' not in result or not path.is_file():
        raise RuntimeError(f'FBX export failed: {path}')


def static_record(folder, name, category, builder, budget, *, rigid=False):
    static=[]
    skeletal=[]
    for lod in range(3):
        reset(); a=Assembly(lod); bones=builder(a); obj=a.connect(name)
        obj.data.calc_loop_triangles()
        tris=len(obj.data.loop_triangles)
        if tris>budget[lod] or (static and tris>static[-1]['triangles']):
            raise ValueError(f'{name} LOD {lod} is over its triangle policy: {tris}')
        dimensions=[round(float(x),5) for x in obj.dimensions]
        materials=[slot.material.name for slot in obj.material_slots]
        filepath=folder/f'{name}_LOD{lod}.fbx'
        fbx(filepath, [obj])
        static.append(dict(file=filepath.name,sha256=digest(filepath),triangles=tris,dimensionsMetres=dimensions,materials=materials,uv=['UV0']))
        if rigid:
            key=name.removeprefix('SM_'); rig=create_rig(obj,bones)
            obj.name='SK_'+key
            filepath=folder/f'SK_{key}_LOD{lod}.fbx'
            fbx(filepath,[obj,rig]); skeletal.append(dict(static[-1],file=filepath.name,sha256=digest(filepath)))
    return dict(name=name,category=category,lods=static,skeletalLods=skeletal)


def build(args):
    catalog_path=SOURCE/'catalog.json'
    catalog=json.loads(catalog_path.read_text(encoding='utf-8-sig'))
    folder=args.out.resolve()
    folder.mkdir(exist_ok=False,parents=True)
    records=[]
    policy=catalog['meshPolicy']
    for unit,builder in zip(catalog['players'],(terran,organic,crystal)):
        race=unit['key']; name='SM_Survival_'+race
        print('Building',name,flush=True)
        record=static_record(folder,name,'Players',builder,policy['playerLodTriangles'],rigid=True)
        reset(); assembly=Assembly(0); bones=builder(assembly); obj=assembly.connect('SK_Survival_'+race)
        rig=create_rig(obj,bones)
        animations=[]
        for motion in ('Idle','Move'):
            frames=round(unit[motion.lower()+'Seconds']*30)
            bpy.context.scene.frame_start=1
            bpy.context.scene.frame_end=frames+1
            if rig.animation_data: rig.animation_data.action=None
            pose(rig,race,motion,frames)
            cue='AN_Survival_'+race+'_'+motion
            rig.animation_data.action.name=cue
            rig.animation_data.action.use_fake_user=True
            path=folder/(cue+'.fbx'); fbx(path,[rig],animation=True)
            animations.append(dict(name=cue,file=path.name,sha256=digest(path),seconds=frames/30,frames=frames+1))
        source=folder/f'Survival_{race}.blend'
        bpy.ops.wm.save_as_mainfile(filepath=str(source))
        record.update(animations=animations,skeletalName='SK_Survival_'+race,source=source.name,sourceSha256=digest(source),
                      bones=['root',*[name for name,_,_ in bones]])
        records.append(record)
    for specification in catalog['enemies']:
        key=specification['key']; name=f'SM_Survival_Enemy_{key}'
        print('Building',name,flush=True)
        record=static_record(folder,name,'Enemies',lambda a,key=key:enemy(a,key),policy['enemyLodTriangles'],rigid=True)
        record['id']=specification['id']
        reset(); assembly=Assembly(0); enemy(assembly,key); obj=assembly.connect('SK_Survival_Enemy_'+key)
        rig=create_rig(obj,enemy_bones(key))
        animations=[]
        for motion,frames in (('Idle',48),('Move',24),('Attack',18),('Hit',12),('Death',36)):
            bpy.context.scene.frame_start=1
            bpy.context.scene.frame_end=frames+1
            if rig.animation_data: rig.animation_data.action=None
            enemy_pose(rig,key,motion,frames)
            cue='AN_Survival_Enemy_'+key+'_'+motion
            rig.animation_data.action.name=cue
            rig.animation_data.action.use_fake_user=True
            path=folder/(cue+'.fbx'); fbx(path,[rig],animation=True)
            animations.append(dict(name=cue,file=path.name,sha256=digest(path),seconds=frames/30,frames=frames+1))
        source=folder/f'Survival_Enemy_{key}.blend'
        bpy.ops.wm.save_as_mainfile(filepath=str(source))
        record.update(animations=animations,skeletalName='SK_Survival_Enemy_'+key,source=source.name,sourceSha256=digest(source),
                      bones=['root',*[bone for bone,_,_ in enemy_bones(key)]])
        records.append(record)
    for category,prefix,table,build_mesh,budget in (
            ('Weapons','Weapon',catalog['weapons'],lambda a,row:weapon(a,row['id']-1),policy['weaponLodTriangles']),
            ('Props','Prop',catalog['props'],lambda a,row:prop(a,row['key']),policy['propLodTriangles'])):
        for specification in table:
            name=f'SM_Survival_{prefix}_{specification["key"]}'
            print('Building',name,flush=True)
            record=static_record(folder,name,category,lambda a:build_mesh(a,specification),budget)
            record['id']=specification['id']
            records.append(record)
    manifest={'schema':'pax-survival-geometry-v1','catalogSha256':digest(catalog_path),'provenance':catalog['provenance'],
              'engineUnits':'cm','forward':'+X','up':'+Z','meshCount':len(records),'palette':PALETTE,'meshes':records}
    (folder/'manifest.json').write_text(json.dumps(manifest,indent=2)+'\n',encoding='utf-8')
    print(f'Exported {len(records)} LOD sets; 11 rigs, 46 animation clips',flush=True)


if __name__=='__main__':
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument('--out',type=Path,default=DEFAULT_DESTINATION,help='new generated asset folder')
    cli=sys.argv[sys.argv.index('--')+1:] if '--' in sys.argv else []
    build(parser.parse_args(cli))
