"""Campaign hulls, equipment and local hardpoints. Root owns Blender invocation.

Preserves the original ten FBX/.blend assets and existing textures. Outputs only
new names and a measured modular recipe manifest. All geometry is original/local.
"""
from pathlib import Path
import json
import math
import sys
sys.path.insert(0,str(Path(__file__).resolve().parent))
import bpy
import build_ships as legacy
from pax_asset_common import *

HULL_NAMES={1:"ARK_01",2:"CRV_Lance_Hull_01",3:"CRL_Vigil_Hull_01",4:"LNS_Vigil_Hull_01",5:"FLG_Aegis_01"}
MODULE_NAMES={1:"MOD_Kinetic_01",2:"MOD_Ion_01",3:"MOD_Missile_01",4:"MOD_Shield_01",
              5:"MOD_Armour_01",7:"MOD_CommandArray_01",8:"MOD_Sensor_01",9:"MOD_Engine_01"}
CORE_NAMES={6:"MOD_Core_Fusion_01",10:"MOD_Core_Advanced_01",11:"MOD_Core_Command_01"}
SLOT_POSITIONS={
    1:[],
    2:[(1.8,0,1.06),(-5.4,0,1.0)],
    3:[(3.4,0,1.73),(-8.1,0,1.88),(-.4,2.6,1.07),(-.4,-2.6,1.07)],
    4:[(-6,2.65,1.68),(-6,-2.65,1.68),(0,2.65,1.68),(0,-2.65,1.68),(6,2.65,1.68),(6,-2.65,1.68)],
    5:[(-8,3.4,1.5),(-8,-3.4,1.5),(-2,3.4,1.5),(-2,-3.4,1.5),(4,3.4,1.5),(4,-3.4,1.5),(9,3.4,1.5),(9,-3.4,1.5)],
}
CORE_POSITIONS={1:(2,0,-.82),2:(0,0,-1.4),3:(0,0,-1.9),4:(0,0,-2.1),5:(0,0,-2.25)}
MUZZLES={1:(1.45,0,.36),2:(2.0,0,.42),3:(.70,0,.48)}


def unarmed(builder,lod):
    original_join,original_turret=legacy.join,legacy.turret
    def filtered_join(name,objects):
        keep=[]
        for obj in objects:
            if obj.name.startswith(("ForwardBattery","HeavyLance")):
                bpy.data.objects.remove(obj,do_unlink=True)
            else:keep.append(obj)
        return original_join(name,keep)
    try:
        legacy.turret=lambda *args,**kwargs:None
        legacy.join=filtered_join
        hull=builder(lod)
        hull_id=2 if builder is legacy.build_corvette else 3
        supports=[hull]
        for point in SLOT_POSITIONS[hull_id]:
            height=.28 if hull_id==2 else .42
            supports.append(box("EquipmentSupport",(1.35,1.15,height),
                (point[0],point[1],point[2]-height*.5),armour=True,
                bevel=(.035,.02,0)[lod],segments=(2,1,1)[lod]))
        core=CORE_POSITIONS[hull_id]
        supports.append(box("CoreServiceBracket",(1.7,1.2,.5),(core[0],core[1],core[2]+.25),
                            armour=False,bevel=(.035,.02,0)[lod],segments=(2,1,1)[lod]))
        return join("UnarmedHull",supports)
    finally:
        legacy.join,legacy.turret=original_join,original_turret


def line_ship(lod):
    p=[];bevel=(.10,.045,0)[lod];segments=(3,2,1)[lod]
    p.append(loft("LineBattleshipHull",[(-13,1.8,1.0),(-9,3.7,1.4),(0,3.2,1.2),(8,2.8,1.0),(14,.7,.45)],bevel=bevel,segments=segments))
    p.append(loft("LineArmouredDeck",[(-10,2.1,.22),(-4,2.4,.38),(7,1.9,.26),(12,.7,.13)],(0,0,1.35),bevel=bevel,segments=segments))
    p.append(loft("LineReactorKeel",[(-9,1,.3),(-3,1.4,.5),(8,.8,.3),(12,.2,.1)],(0,0,-1.5),False,bevel,segments))
    p.append(loft("LineBridge",[(-10.8,.8,.2),(-9,.9,.6),(-7.1,.6,.3)],(0,0,2.0),False,bevel,segments))
    p.append(box("LineBridgeWindows",(2.1,.055,.13),(-8.9,-.80,2.37),1,bevel=.02 if lod<2 else 0))
    for side in (-1,1):
        p.append(loft("LineBatterySponson",[(-9.5,.7,.35),(-4,.9,.4),(7,.7,.35),(10,.3,.15)],(0,side*3.0,1.0),True,bevel,segments))
        p.append(loft("LineDriveWing",[(-11,1.3,.2),(-6,1.8,.3),(-3,.8,.12)],(0,side*4,-.3),True,bevel,segments))
        for index,y in enumerate((1.4,3.2,5.0)):
            legacy.engine(p,"LineDrive",-10.1+index*.6,side*y,-.45,.64+index*.09,4.6,lod)
        p.append(box("LineRecognition",(5,.09,.1),(-2,side*3.73,1.34),1,bevel=.02 if lod<2 else 0))
        if lod<2:
            count=(18,6)[lod]
            for i in range(count):
                x=-8+i*16/(count-1)
                p.append(box("LinePanel",(.62 if lod==0 else 1.2,.65,.035),(x,side*1.2,1.70),armour=True,bevel=.015,segments=(2,1)[lod]))
    for point in SLOT_POSITIONS[4]:
        p.append(box("LineEquipmentSupport",(1.6,1.5,.55),(point[0],point[1],point[2]-.275),
                     armour=True,bevel=(.04,.025,0)[lod],segments=(2,1,1)[lod]))
    p.append(box("LineCoreServiceBracket",(1.7,1.2,.4),(0,0,-1.9),bevel=(.035,.02,0)[lod],segments=(2,1,1)[lod]))
    return join("LineHull",p)


def flagship(lod):
    p=[];bevel=(.11,.05,0)[lod];segments=(3,2,1)[lod]
    p.append(loft("CommandCitadel",[(-14,2.3,1.05),(-10,4.2,1.5),(-1,3.7,1.4),(8,2.8,1.05),(15,.85,.48)],bevel=bevel,segments=segments))
    p.append(loft("CommandArmour",[(-11,2.1,.25),(-5,2.7,.42),(3,2.2,.34),(12,.7,.15)],(0,0,1.5),True,bevel,segments))
    p.append(loft("CommandKeel",[(-10,1.1,.35),(-3,1.5,.55),(9,.9,.3),(13,.2,.1)],(0,0,-1.65),False,bevel,segments))
    p.append(loft("CommandBridgeTower",[(-7.2,1.1,.25),(-5.8,1.25,.85),(-2.2,.85,.85),(-.8,.6,.24)],(0,0,2.25),False,bevel,segments))
    p.append(loft("CommandBridgeCrown",[(-6.5,.7,.16),(-4.7,.8,.27),(-2.2,.5,.2)],(0,0,3.12),True,bevel*.5,segments))
    for side in (-1,1):
        p.append(box("CommandBridgeWindows",(2.65,.055,.2),(-4.6,side*1.07,2.80),1,bevel=.025 if lod<2 else 0))
        p.append(loft("CommandSideDeck",[(-10,.75,.25),(-4,1.1,.35),(6,.9,.32),(11,.5,.22)],(0,side*3.4,1.1),True,bevel,segments))
        p.append(loft("CommandDriveArm",[(-12,1.3,.22),(-8,1.8,.3),(-4,.8,.12)],(0,side*4.3,-.15),True,bevel,segments))
        legacy.engine(p,"CommandOuterDrive",-10.8,side*5.2,-.2,.88,5.7,lod)
        legacy.engine(p,"CommandInnerDrive",-12.1,side*1.5,-.55,.76,4.5,lod)
        p.append(box("CommandRecognition",(6,.085,.1),(-1,side*4.35,1.23),1,bevel=.02 if lod<2 else 0))
        if lod<2:
            count=(18,6)[lod]
            for i in range(count):
                x=-9.5+i*18/(count-1)
                w,h=legacy.section(x,[(-11,2.1,.25),(-5,2.7,.42),(3,2.2,.34),(12,.7,.15)])
                p.append(box("CommandArmourPanel",(.7 if lod==0 else 1.3,w*.35,.04),(x,side*w*.25,1.5+h+.022),armour=True,bevel=.017,segments=(2,1)[lod]))
            for i in range((22,6)[lod]):
                p.append(box("CommandRadiator",(.06,.9,.18),(-10.5+i*.16,side*5.2,.59),bevel=.008,segments=(2,1)[lod]))
    # A low, broad sensor frame is intrinsic to the command hull, not a gameplay bonus.
    p.append(box("CommandSensorSpine",(.24,.3,1.05),(-5.7,0,3.75),bevel=.02 if lod<2 else 0))
    p.append(box("CommandSensorCross",(.25,1.55,.20),(-5.7,0,4.22),armour=True,bevel=.02 if lod<2 else 0))
    for point in SLOT_POSITIONS[5]:
        p.append(box("CommandEquipmentSupport",(1.6,1.4,.28),(point[0],point[1],point[2]-.14),
                     armour=True,bevel=(.035,.02,0)[lod],segments=(2,1,1)[lod]))
    p.append(box("CommandCoreServiceBracket",(1.7,1.2,.4),(0,0,-2.05),bevel=(.035,.02,0)[lod],segments=(2,1,1)[lod]))
    return join("FlagshipHull",p)


def equipment(kind,lod):
    p=[];n=(24,12,6)[lod];b=(.045,.025,0)[lod];s=(2,1,1)[lod]
    def base():p.append(box("MountBase",(1.25,1.1,.20),(0,0,.1),armour=False,bevel=b,segments=s))
    base()
    if kind=="kinetic":
        p.append(loft("KineticTurret",[(-.65,.46,.25),(.45,.38,.20)],(0,0,.43),True,b,s))
        for side in (-1,1):p.append(cylinder("KineticBarrel",.075,1.55,(.70,side*.20,.36),n,bevel=b*.3))
        p.append(box("KineticStatus",(.35,.03,.06),(-.2,-.47,.48),1,bevel=0))
    elif kind=="ion":
        p.append(loft("IonHousing",[(-.65,.42,.23),(.5,.28,.20)],(0,0,.42),False,b,s))
        p.append(cylinder("IonAccelerator",.14,2.5,(.75,0,.42),n,armour=True,bevel=b*.5))
        p.append(cylinder("IonAperture",.145,.045,(2,0,.42),n,accent=1,bevel=0))
        if lod<2:
            for x in (.1,.4,.7):p.append(torus("IonCoil",.17,.035,(x,0,.42),accent=1,segments=(24,12)[lod]))
    elif kind=="missile":
        p.append(loft("MissileHousing",[(-.65,.54,.28),(.7,.54,.28)],(0,0,.45),True,b,s))
        for y in (-.32,0,.32):
            p.append(cylinder("MissilePort",.12,.035,(.71,y,.48),n,bevel=0))
        p.append(box("MissileStatus",(.5,.035,.07),(-.2,-.55,.48),1,bevel=0))
    elif kind=="shield":
        p.append(cylinder("ShieldEmitterBase",.48,.15,(0,0,.3),n,armour=True,bevel=b*.5,axis="Z"))
        p.append(torus("ShieldEmitterRing",.38,.055,(0,0,.43),accent=1,segments=(32,16,6)[lod],axis="Z"))
        p.append(cylinder("ShieldLens",.26,.08,(0,0,.44),n,bevel=0,axis="Z"))
    elif kind=="armour":
        for i in range(3):
            p.append(box("ArmourTile",(.50,1.2,.20),(-.5+i*.5,0,.31+i*.025),armour=True,bevel=b,segments=s))
        p.append(box("ArmourMark",(.20,.025,.04),(.30,-.61,.34),1,bevel=0))
    elif kind=="command":
        p.append(loft("CommandConsole",[(-.55,.44,.2),(.5,.32,.16)],(0,0,.40),False,b,s))
        p.append(cylinder("CommandMast",.09,1.55,(-.1,0,1.05),n,bevel=0,axis="Z"))
        for z,w in ((1.65,1.4),(1.25,1.0)):
            p.append(box("CommandAntenna",(.12,w,.12),(-.1,0,z),armour=True,bevel=b*.5,segments=s))
        p.append(box("CommandSignal",(.07,.4,.09),(-.02,0,1.65),1,bevel=0))
    elif kind=="sensor":
        p.append(cylinder("SensorMast",.08,.55,(0,0,.55),n,bevel=0,axis="Z"))
        p.append(cylinder("SensorDish",.47,.10,(0,0,.88),n,armour=True,bevel=b*.5,axis="Z"))
        p.append(box("SensorWaveguide",(.07,.07,.32),(0,0,1.08),1,bevel=0))
    elif kind=="engine":
        p.append(cylinder("AuxiliaryDrive",.31,1.7,(0,0,.5),n,bevel=b*.5))
        p.append(cylinder("AuxiliaryThrust",.24,.025,(-.88,0,.5),n,accent=1,bevel=0))
        if lod<2:p.append(torus("AuxiliaryLip",.28,.045,(-.88,0,.5),segments=(24,12)[lod]))
    elif kind.startswith("core"):
        # Core's local mount origin sits at the hull's ventral service recess.
        for obj in p:bpy.data.objects.remove(obj,do_unlink=True)
        p=[]
        count={"core_fusion":1,"core_advanced":2,"core_command":3}[kind]
        p.append(box("CoreArmour",(1.8,1.25,.22),(0,0,-.12),armour=True,bevel=b,segments=s))
        for i in range(count):
            y=(i-(count-1)*.5)*.37
            p.append(cylinder("CoreChamber",.16 if count>1 else .32,1.4,(0,y,-.44),n,bevel=b*.5))
            p.append(box("CoreFluxStrip",(.9,.05,.05),(0,y,-.61 if count>1 else -.76),1,bevel=0))
        if lod<2:
            for x in (-.4,0,.4):p.append(box("CoreRadiator",(.06,1.3,.12),(x,0,-.32),bevel=b*.25,segments=s))
    else:raise ValueError(kind)
    return join("Equipment",p)


def export_modular(name,lods,kind):
    hull_id=next((key for key,value in HULL_NAMES.items() if value==name),None)
    # Hull budgets reserve room for every equipment slot plus the separate core.
    far_hull_limit=5000-len(SLOT_POSITIONS[hull_id])*240-240 if hull_id is not None else 0
    maximum=(70000,25000,far_hull_limit) if kind=="hull" else (4000,1200,240)
    actual=[triangles(obj) for obj in lods]
    assert all(count<=limit for count,limit in zip(actual,maximum)),(name,actual,maximum)
    result=export_asset(name,lods,ship=False)
    result.update(generator="build_modular_ships.py",asset_kind=kind,triangle_limits=list(maximum))
    (OUT/"Manifests"/(name+".json")).write_text(json.dumps(result,indent=2),encoding="utf8")
    return result


def recipes(records):
    hulls=[]
    for hull_id,name in HULL_NAMES.items():
        hardpoints=[dict(id="Slot%02d"%i,design_slot_index=i,translation_cm=[v*100 for v in point],rotation_degrees=[0,0,0])
                    for i,point in enumerate(SLOT_POSITIONS[hull_id])]
        hulls.append(dict(hull_id=hull_id,name=name,asset_path=("/Game/Pax/Ships/" if hull_id==1 else "/Game/Pax/Ships/Hulls/")+name,
            hardpoints=hardpoints,core=dict(id="Core",translation_cm=[v*100 for v in CORE_POSITIONS[hull_id]],rotation_degrees=[0,0,0])))
    modules=[dict(module_id=i,name=name,asset_path="/Game/Pax/Ships/Modules/"+name,
                  muzzle_offset_cm=[v*100 for v in MUZZLES.get(i,(0,0,0))],weapon=i in MUZZLES,flagship_only=i==7)
             for i,name in MODULE_NAMES.items()]
    cores=[dict(core_id=i,name=name,asset_path="/Game/Pax/Ships/Modules/"+name) for i,name in CORE_NAMES.items()]
    all_records={r["name"]:r for r in records}
    old_ark=json.loads((OUT/"Manifests/ARK_01.json").read_text(encoding="utf8"));all_records["ARK_01"]=old_ark
    budgets=[]
    for hull in hulls:
        base=all_records[hull["name"]]
        budget=[]
        for lod in range(3):
            max_part=max(all_records[n]["lods"][lod]["triangles"] for i,n in MODULE_NAMES.items() if hull["hull_id"]==5 or i!=7)
            max_core=max(all_records[n]["lods"][lod]["triangles"] for n in CORE_NAMES.values())
            budget.append(base["lods"][lod]["triangles"]+len(hull["hardpoints"])*max_part+max_core)
        assert budget[2]<=5000,(hull["name"],budget)
        assert budget[0]<=70000,(hull["name"],budget)
        budgets.append(dict(hull_id=hull["hull_id"],maximum_assembled_triangles=budget,module_slots=len(hull["hardpoints"]),validated=True))
    return dict(schema=1,coordinate_space="HullLocal",units="Unreal centimetres",source_forward="+X",source_up="+Z",
                hulls=hulls,modules=modules,cores=cores,measured_assembly_budgets=budgets)


def render_assembly(name,recipe,records):
    reset()
    by_name={r["name"]:r for r in records}
    def append_part(asset,location=(0,0,0)):
        source=SOURCE/(asset+".blend")
        with bpy.data.libraries.load(str(source),link=False) as (available,loaded):
            loaded.objects=[asset+"_LOD0"]
        obj=loaded.objects[0];bpy.context.collection.objects.link(obj);obj.hide_render=False;obj.hide_set(False);obj.location=location
        return obj
    hull=append_part(name)
    points=SLOT_POSITIONS[5]
    for i,point in enumerate(points):
        module=("MOD_CommandArray_01" if i==0 else "MOD_Sensor_01" if i==1 else
                "MOD_Missile_01" if i in (2,3) else "MOD_Ion_01" if i in (4,5) else "MOD_Kinetic_01")
        append_part(module,point)
    append_part("MOD_Core_Command_01",CORE_POSITIONS[5])
    render_preview("FLG_Aegis_Assembled",hull)


def main():
    # Existing PBR sources are required; do not silently overwrite/regenerate them.
    for name in ("T_PaxHull_BaseColor","T_PaxHull_Normal","T_PaxHull_ORM"):
        assert (TEXTURES/(name+".png")).is_file(),name
    new_names={name for hull_id,name in HULL_NAMES.items() if hull_id!=1}|set(MODULE_NAMES.values())|set(CORE_NAMES.values())
    preserved={p:sha(p) for p in OUT.glob("*.fbx") if p.stem not in new_names}
    preserved_sources={p:sha(p) for p in SOURCE.glob("*.blend") if p.stem not in new_names}
    records=[]
    for name,builder in ((HULL_NAMES[2],lambda lod:unarmed(legacy.build_corvette,lod)),
                         (HULL_NAMES[3],lambda lod:unarmed(legacy.build_cruiser,lod)),
                         (HULL_NAMES[4],line_ship),(HULL_NAMES[5],flagship)):
        reset();lods=[builder(lod) for lod in range(3)]
        records.append(export_modular(name,lods,"hull"))
        if name in (HULL_NAMES[4],HULL_NAMES[5]):render_preview(name,lods[0])
    for module_id,name in MODULE_NAMES.items():
        kind={1:"kinetic",2:"ion",3:"missile",4:"shield",5:"armour",7:"command",8:"sensor",9:"engine"}[module_id]
        reset();records.append(export_modular(name,[equipment(kind,lod) for lod in range(3)],"module"))
    for core_id,name in CORE_NAMES.items():
        kind={6:"core_fusion",10:"core_advanced",11:"core_command"}[core_id]
        reset();records.append(export_modular(name,[equipment(kind,lod) for lod in range(3)],"core"))
    result=recipes(records)
    assert all(sha(p)==digest for p,digest in preserved.items()),"Legacy FBX was modified"
    assert all(sha(p)==digest for p,digest in preserved_sources.items()),"Legacy Blender source was modified"
    result["preserved_existing_fbx"]={str(p):digest for p,digest in preserved.items()}
    result["preserved_existing_blend"]={str(p):digest for p,digest in preserved_sources.items()}
    (OUT/"modular-visual-recipes.json").write_text(json.dumps(result,indent=2),encoding="utf8")
    render_assembly(HULL_NAMES[5],result,records)
    write_manifest()
    log("MODULAR SUCCESS: "+json.dumps(result["measured_assembly_budgets"]))


if __name__=="__main__":main()
