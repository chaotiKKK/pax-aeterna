"""Modern Pax naval silhouettes; explicit close/medium/far construction, local only."""
from pathlib import Path
import math
import sys
sys.path.insert(0,str(Path(__file__).resolve().parent))
from pax_asset_common import *


def section(x,sections):
    for left,right in zip(sections,sections[1:]):
        if left[0]<=x<=right[0]:
            t=(x-left[0])/(right[0]-left[0])
            return (left[1]*(1-t)+right[1]*t,left[2]*(1-t)+right[2]*t)
    return sections[0][1:] if x<sections[0][0] else sections[-1][1:]


def engine(parts,label,x,y,z,radius,length,lod):
    n=(48,24,12)[lod]
    parts.append(loft(label+"Pod",[(x-length*.5,radius*.82,radius*.8),(x-length*.36,radius,radius),
        (x+length*.35,radius*.9,radius*.85),(x+length*.5,radius*.55,radius*.55)],(0,y,z),False,
        (.05,.025,0)[lod],(3,2,1)[lod]))
    rear=x-length*.5
    parts.append(cylinder(label+"Nozzle",radius*.78,.32,(rear-.08,y,z),n,bevel=.03 if lod<2 else 0))
    parts.append(cylinder(label+"Thrust",radius*.58,.025,(rear-.26,y,z),n,accent=1,bevel=0))
    parts.append(torus(label+"Lip",radius*.71,.075,(rear-.27,y,z),segments=(48,24,12)[lod]))
    if lod<2:
        for i in range((3,2)[lod]):
            parts.append(torus(label+"ThermalRing",radius*(.93-i*.015),.035,(x-length*.27+i*.19,y,z),segments=(48,24)[lod]))
        for side in (-1,1):
            parts.append(box(label+"Status",(length*.38,.035,.055),(x+length*.1,y+side*radius,z+radius*.3),1,bevel=0))


def turret(parts,label,x,y,z,lod,s=1):
    parts.append(cylinder(label+"Base",.43*s,.17*s,(x,y,z),(32,16,8)[lod],bevel=.025 if lod<2 else 0,axis="Z"))
    parts.append(loft(label+"Housing",[(x-.45*s,.31*s,.18*s),(x+.35*s,.23*s,.14*s)],(0,y,z+.2*s),bevel=.035 if lod<2 else 0))
    for side in (-1,1):
        parts.append(cylinder(label+"Barrel",.055*s,.9*s,(x+.6*s,y+side*.14*s,z+.2*s),(16,8,6)[lod],bevel=.01 if lod<2 else 0))


def build_corvette(lod):
    p=[];b=(.075,.045,.015)[lod];bs=(3,2,1)[lod]
    p.append(loft("LanceHull",[(-7,1.05,.65),(-4.7,1.7,.85),(0,1.5,.7),(4.5,.8,.45),(8,.12,.16)],bevel=b,segments=bs))
    p.append(loft("VentralKeel",[(-6,.75,.35),(-2,.9,.5),(4,.44,.23),(7,.08,.09)],(0,0,-.85),False,b,bs))
    p.append(loft("DorsalArmour",[(-5,.9,.18),(-1.5,1.12,.3),(3.5,.57,.17),(6.4,.12,.08)],(0,0,.86),True,b,bs))
    p.append(loft("Bridge",[(-4,.52,.14),(-3.3,.62,.38),(-1.5,.4,.3),(-.8,.25,.09)],(0,0,1.35),False,b,bs))
    p.append(box("BridgeWindow",(1.25,.055,.085),(-2.3,-.46,1.53),1,bevel=.015 if lod<2 else 0))
    for side in (-1,1):
        p.append(loft("DrivePylon",[(-5.8,1.25,.18),(-2.6,1.8,.23),(-1.0,1.4,.10)],(0,side*1.8,-.17),True,b,bs))
        engine(p,"LanceDrive",-4.4,side*2.65,-.1,.68,5.6,lod)
        p.append(loft("Shoulder",[(-3.8,.3,.24),(-.6,.38,.30),(1.9,.10,.16)],(0,side*1.55,.45),True,b,bs))
        p.append(box("Recognition",(2.2,.07,.07),(-.65,side*1.57,.81),1,bevel=.015 if lod<2 else 0))
        p.append(cylinder("ForwardBattery",.12,2.8,(3.3,side*.72,.30),(24,12,8)[lod],bevel=.015 if lod<2 else 0))
    turret(p,"ForeTurret",1.8,0,1.06,lod,.85);turret(p,"AftTurret",-5.4,0,1.0,lod,.8)
    if lod<2:
        count=(20,8)[lod]
        for side in (-1,1):
            for i in range(count):
                x=-4.8+i*8.2/(count-1)
                w,h=section(x,[(-5,.9,.18),(-1.5,1.12,.3),(3.5,.57,.17),(6.4,.12,.08)])
                p.append(box("DorsalPanel",(.32 if lod==0 else .65,w*.40,.035),(x,side*w*.23,.86+h+.019),armour=True,bevel=.012,segments=(2,1)[lod]))
                hullw,_=section(x,[(-7,1.05,.65),(-4.7,1.7,.85),(0,1.5,.7),(4.5,.8,.45),(8,.12,.16)])
                p.append(box("FlankPanel",(.32 if lod==0 else .65,.035,.27),(x,side*(hullw+.014),.0),armour=True,bevel=.012,segments=(2,1)[lod]))
            for i in range((28,8)[lod]):
                x=-5.4+i*3.2/((28,8)[lod]-1)
                p.append(box("DriveHeatFin",(.045,.57,.09),(x,side*2.65,.49),bevel=.008,segments=(2,1)[lod]))
            if lod==0:
                for i in range(24):
                    x=-5.8+i*.23
                    p.append(box("Fastener",(.07,.10,.018),(x,side*.72,1.01),bevel=.012,segments=2))
                    p.append(box("EdgePanel",(.17,.13,.04),(x,side*1.12,-.48),armour=True,bevel=.018,segments=2))
        for i in range((18,5)[lod]):
            p.append(box("KeelRadiator",(.10,.72,.09),(-4+i*.23,0,-1.27),bevel=.008,segments=(2,1)[lod]))
    return join("CRV_Lance_01_LOD"+str(lod),p)


def build_cruiser(lod):
    p=[];b=(.10,.055,.015)[lod];bs=(3,2,1)[lod]
    p.append(loft("VigilCitadel",[(-11,1.35,.95),(-8,2.5,1.3),(-1,2.25,1.1),(5,1.5,.72),(11,.38,.35)],bevel=b,segments=bs))
    p.append(loft("ArmourDeck",[(-9,1.75,.25),(-4,2.0,.4),(2,1.5,.26),(8,.65,.13)],(0,0,1.28),True,b,bs))
    p.append(loft("Keel",[(-9,.8,.4),(-3,1.1,.58),(5,.6,.30),(10,.12,.09)],(0,0,-1.25),False,b,bs))
    p.append(loft("CommandIsland",[(-6.5,.8,.25),(-5.5,.85,.65),(-2.5,.6,.6),(-1.2,.4,.15)],(0,0,2.05),False,b,bs))
    p.append(box("BridgeCanopy",(2.0,.07,.13),(-3.7,-.69,2.51),1,bevel=.02 if lod<2 else 0))
    for side in (-1,1):
        p.append(loft("Shoulder",[(-8,.9,.47),(-4,1.08,.65),(1,.82,.52),(4,.3,.2)],(0,side*2.55,.4),True,b,bs))
        p.append(loft("Hammerhead",[(4,.52,.28),(6.5,1.10,.48),(8.4,.82,.38),(9,.15,.16)],(0,side*1.6,.28),True,b,bs))
        p.append(loft("DriveWing",[(-9,1.5,.17),(-4,1.85,.3),(-2,1.2,.10)],(0,side*3.5,-.25),True,b,bs))
        engine(p,"OuterDrive",-7.8,side*4.2,-.3,.90,6.0,lod)
        engine(p,"InnerDrive",-8.8,side*1.45,-.48,.65,4.6,lod)
        p.append(box("Recognition",(4.4,.09,.10),(-3.2,side*3.35,.95),1,bevel=.02 if lod<2 else 0))
        turret(p,"BroadsideTurret",-.4,side*2.6,1.07,lod,1.25)
        p.append(cylinder("HeavyLance",.18,5.3,(8.1,side*.8,.55),(32,16,8)[lod],bevel=.025 if lod<2 else 0))
    turret(p,"DorsalFore",3.4,0,1.73,lod,1.4);turret(p,"DorsalAft",-8.1,0,1.88,lod,1.15)
    p.append(box("Mast",(.22,.18,1.0),(-5.8,0,3.0),bevel=.02 if lod<2 else 0))
    p.append(box("Sensor",(.19,1.15,.19),(-5.8,0,3.48),bevel=.02 if lod<2 else 0))
    if lod<2:
        count=(20,9)[lod]
        for side in (-1,1):
            for i in range(count):
                x=-8.7+i*14.8/(count-1)
                w,h=section(x,[(-9,1.75,.25),(-4,2.0,.4),(2,1.5,.26),(8,.65,.13)])
                p.append(box("DeckPanel",(.48 if lod==0 else .9,w*.40,.05),(x,side*w*.23,1.28+h+.027),armour=True,bevel=.02,segments=(2,1)[lod]))
                shoulderx=-7.7+i*10.7/(count-1)
                shoulderw,_=section(shoulderx,[(-8,.9,.47),(-4,1.08,.65),(1,.82,.52),(4,.3,.2)])
                p.append(box("ShoulderPlate",(.44 if lod==0 else .8,.045,.35),(shoulderx,side*(2.55+shoulderw+.018),.4),armour=True,bevel=.018,segments=(2,1)[lod]))
            for i in range((30,9)[lod]):
                x=-9.3+i*3.1/((30,9)[lod]-1)
                p.append(box("HeatFin",(.06,.75,.14),(x,side*4.2,.47),bevel=.01,segments=(2,1)[lod]))
            if lod==0:
                for i in range(28):
                    x=-8.8+i*.28
                    w,h=section(x,[(-9,1.75,.25),(-4,2.0,.4),(2,1.5,.26),(8,.65,.13)])
                    p.append(box("CitadelFastener",(.1,.13,.025),(x,side*w*.58,1.28+h+.014),bevel=.01,segments=2))
                    p.append(box("KeelTile",(.22,.25,.055),(x,side*.65,-1.79),armour=True,bevel=.023,segments=2))
        for i in range((22,6)[lod]):
            p.append(box("AftLouvre",(.12,1.2,.08),(-8.9+i*.17,0,1.88),bevel=.01,segments=(2,1)[lod]))
    return join("CRL_Vigil_01_LOD"+str(lod),p)


def build_ark(lod):
    p=[];n=(72,40,16)[lod]
    p.append(loft("ArkSpine",[(-9,.7,.7),(-6,.9,.9),(5,.8,.8),(9,.2,.2)],armour=False,bevel=(.08,.04,.01)[lod]))
    p.append(torus("Habitat",3.5,.52,(0,0,0),segments=n))
    p.append(torus("LightBand",3.52,.065,(.50,0,0),accent=1,segments=n))
    p.append(torus("ArmouredRim",3.5,.18,(-.5,0,0),segments=n))
    for i in range(6):
        a=i*math.pi/3
        p.append(box("Spoke",(.28,3.0,.25),(0,math.cos(a)*1.8,math.sin(a)*1.8),armour=True,bevel=.03 if lod<2 else 0,rotation=(a,0,0)))
    for side in (-1,1):
        engine(p,"ArkDrive",-6.5,side*1.6,0,.7,4,lod)
        p.append(box("Cargo",(4,.8,.8),(2,side*1.15,-.2),armour=True,bevel=.1 if lod<2 else .02))
    return join("ARK_01_LOD"+str(lod),p)


def main():
    reset();build_hull_textures()
    for name,builder in (("CRV_Lance_01",build_corvette),("CRL_Vigil_01",build_cruiser),("ARK_01",build_ark)):
        reset();lods=[builder(i) for i in range(3)]
        export_asset(name,lods,ship=True);render_preview(name,lods[0])
        if name!="ARK_01":render_preview(name,lods[0],top=True)
    write_manifest();log("Ship generation complete")


if __name__=="__main__":main()
