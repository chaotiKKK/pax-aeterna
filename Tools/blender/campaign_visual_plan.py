"""Engine-free original geometry recipes; the Blender adapter writes approved batches."""
from pathlib import Path
import hashlib
import json
import math

STYLES=("Industrial","Organic","Crystalline")
BUDGETS={"hull":(10000,4500,1200),"building":(3500,1200,400),"module":(600,250,80)}
MODULES=("laser","maser","kinetik","plasma","ion","graviton","torpedo","jaeger","bomber","Shield","Armour","Command","Sensor","Engine","Core")

ROOT=Path(__file__).resolve().parents[2]
STYLE_MATERIALS={"Industrial":"M_PaxHull","Organic":"M_PaxOrganic","Crystalline":"M_PaxCrystal"}
RACE_STYLES={"terran":"Industrial","organisch":"Organic","kristallin":"Crystalline"}
SCOPE_NAMES={"planet":"Planet","orbital":"Orbital","system":"System"}
# L/W/H, architecture: each canonical role has a deliberate primary silhouette.
HULL_PROFILES={
 "sh_sonde":(.65,.55,.6,"probe"),"sh_jaeger":(.75,1.2,.7,"fighter"),"sh_bomber":(.9,1.05,.85,"fighter"),
 "sh_korvette":(1,.75,.7,"line"),"sh_fregatte":(1.1,.85,.85,"line"),"sh_zerstoerer":(1.2,.75,.85,"line"),
 "sh_kreuzer":(1.1,1,1,"line"),"sh_schwerer_kreuzer":(1.15,1.2,1.05,"line"),"sh_traeger":(1.15,1.5,.9,"carrier"),
 "sh_schlachtschiff":(1.15,1.2,1.1,"capital"),"sh_titan":(1.1,1.35,1.3,"capital"),"sh_leviathan":(1.1,1.6,1.4,"capital"),
 "sh_dreadnought":(1.25,1.45,1.2,"capital"),"sh_festung":(.95,2,1.6,"capital"),"sh_kolonie":(.9,1.35,1.6,"habitat"),
 "sh_transporter":(1.1,1,.9,"cargo"),"sh_grossfrachter":(1.3,1.3,1,"cargo"),"sh_tanker":(1.15,1.3,1.2,"tanker"),
 "sh_versorger":(1.1,1.15,1.05,"tanker"),"sh_reparatur":(1,1.65,.9,"repair"),"sh_minenleger":(.85,1.4,1,"mines"),
 "sh_spaeher":(1.2,.65,.55,"stealth"),"sh_kommandoschiff":(1,1.35,1.5,"command"),"sh_belagerung":(1.35,1,.85,"siege"),
 "sh_superwaffe":(1.5,1.3,1.3,"siege"),"sh_landungsschiff":(.85,1.65,.8,"lander")}
HULL_PROFILES.update({
 "sh_org_brut":(.9,1.2,1.2,"carrier"),"sh_org_fresser":(1.1,1.3,1.1,"capital"),"sh_org_herz":(.9,1.15,1.35,"command"),
 "sh_org_kokon":(.9,1.3,1.3,"habitat"),"sh_org_lebensraum":(.95,1.4,1.4,"habitat"),"sh_org_mutter":(1.05,1.6,1.3,"carrier"),
 "sh_org_ranke":(1.3,.8,.65,"probe"),"sh_org_regenerator":(1.1,1.2,1.2,"repair"),"sh_org_saeure":(1.2,1.2,1,"siege"),
 "sh_org_samenkapsel":(.9,1.5,1.4,"habitat"),"sh_org_schwarm":(.7,1.3,.7,"fighter"),"sh_org_spore":(.65,.75,.7,"probe"),
 "sh_org_symbiose":(1.2,1,1,"tanker"),"sh_org_verdauer":(1.2,1.3,1,"cargo"),"sh_org_weltfresser":(1.4,1.7,1.4,"siege"),
 "sh_org_weltkoerper":(1,2,1.7,"capital"),
 "sh_kri_achat":(.85,1,.85,"line"),"sh_kri_ader":(1.2,1,1,"cargo"),"sh_kri_druse":(1,1.4,1.5,"capital"),
 "sh_kri_facette":(.9,1.2,1.2,"line"),"sh_kri_garten":(.9,1.3,1.4,"habitat"),"sh_kri_kathedrale":(1.05,1.5,1.5,"capital"),
 "sh_kri_monolith":(1.2,1.2,1.4,"capital"),"sh_kri_nadel":(.7,.65,.7,"probe"),"sh_kri_prisma":(1.15,1.1,1.1,"line"),
 "sh_kri_resonanz":(1,1.35,1.5,"command"),"sh_kri_schwarmkuppel":(1.1,1.6,1.2,"carrier"),
 "sh_kri_singular":(1.5,1.1,1.3,"siege"),"sh_kri_speer":(1.25,.9,.8,"line"),"sh_kri_splitter":(.75,1.1,.7,"fighter"),
 "sh_kri_urkristall":(1,1.9,1.7,"capital")})

def dimensions(row,style):
    a,b,c,_=HULL_PROFILES[row["id"]]
    length=(7+row["tier"]*2.8+row["slots"]*.58)*a
    if style=="Organic":return (length*.76,length*(.82+b*.15),length*.075*c)
    if style=="Crystalline":return (length,length,length*.095*c)
    return (length,length*.24*b,length*.085*c)

def organic_surface(x,y,L,W,H):
    body=H*.54*math.sqrt(max(0,1-((x+L*.05)/(L*.41))**2-(y/(W*.22))**2))
    wing=H*.10*max(0,1-abs(y)/(W*.65))
    return max(body,wing)

def asset_plan(all_hull_styles=False):
    data=ROOT/"Data/ResearchCatalog"
    hulls=json.loads((data/"data/ships.json").read_text(encoding="utf8"))
    buildings=json.loads((data/"data/buildings.json").read_text(encoding="utf8"))
    ids=json.loads((data/"id-lock.json").read_text(encoding="utf8"))["ids"]
    result=[]
    for style in STYLES:
        for row in sorted(hulls,key=lambda r:ids["hulls"][r["id"]]):
            if not all_hull_styles and RACE_STYLES[row["race"]]!=style:continue
            length,width,height=dimensions(row,style);slots=row["slots"]
            # Current bomber rules fit a two-slot bomb bay. Preserve the original
            # dimensions/catalogue slots while authoring enough physical mounts.
            visual_slots=max(slots,2 if row["id"]=="sh_bomber" else 0)
            capacity=min(64,visual_slots+5) # Four researched system slots plus one documented superstructure slot.
            columns=4 if capacity>16 else 2 if capacity>1 else 1
            rows=max(1,math.ceil(capacity/columns));mounts=[];mounts_m=[]
            for index in range(capacity):
                x=-length*.32+(length*.56)*(index//columns)/max(1,rows-1)
                y=(index%columns-(columns-1)*.5)*width*.18
                z=height*.82;yaw=0;roll=0;pitch=0
                if style=="Organic":
                    z=organic_surface(x,y,length,width,height)+height*.07
                    dx=length*.00001;dy=width*.00001
                    gx=(organic_surface(x+dx,y,length,width,height)-organic_surface(x-dx,y,length,width,height))/(2*dx)
                    gy=(organic_surface(x,y+dy,length,width,height)-organic_surface(x,y-dy,length,width,height))/(2*dy)
                    size=math.sqrt(gx*gx+gy*gy+1);nx,ny,nz=-gx/size,-gy/size,1/size
                    roll=math.degrees(-math.asin(ny));pitch=math.degrees(math.atan2(nx,nz))
                elif style=="Crystalline":
                    arm=index%6;step=index//6;steps=max(1,math.ceil(capacity/6));yaw=arm*60
                    radius=length*(.19+.20*step/max(1,steps-1));angle=math.radians(yaw)
                    x,y=math.cos(angle)*radius,math.sin(angle)*radius;z=height*.38
                position=[round(x,7),round(y,7),round(z,7)]
                mounts.append({"slot":index,"position":[round(v*100,4) for v in position]})
                mounts_m.append({"slot":index,"position_m":position,"rotation_euler_degrees":[round(roll,5),round(pitch,5),yaw],"scale":[1,1,1]})
            core=[0,0,-height*.58]
            if style=="Organic":core=[-length*.12,0,-height*.48]
            elif style=="Crystalline":core=[-length*.20,0,-height*.18]
            result.append({"kind":"hull","key":row["id"],"id":ids["hulls"][row["id"]],"style":style,"tier":row["tier"],
                "architecture":HULL_PROFILES[row["id"]][3],"dimensions_m":[length,width,height],"module_slots":slots,"hardpoint_capacity":capacity,"race":row["race"],
                "hardpoints_cm":mounts,"hardpoints_m":mounts_m,"core_cm":[v*100 for v in core],
                "core_transform":{"position_m":core,"rotation_euler_degrees":[180,0,0],"scale":[1,1,1]},"source_name":row["name"],
                "asset_path":f"/Game/Pax/Ships/Styles/{style}/SM_{row['id']}","relative_file":f"Styles/{style}/{row['id']}.fbx",
                "material":"/Game/Pax/Materials/"+STYLE_MATERIALS[style],"lod_triangle_limits":BUDGETS["hull"]})
        for index,key in enumerate(MODULES):
            result.append({"kind":"module","key":"mod_"+key.lower(),"family":key,"style":style,"id":index,"tier":1,
                "asset_path":f"/Game/Pax/Ships/Modules/{style}/SM_mod_{key.lower()}","relative_file":f"Modules/{style}/mod_{key.lower()}.fbx",
                "material":"/Game/Pax/Materials/"+STYLE_MATERIALS[style],"lod_triangle_limits":BUDGETS["module"]})
    for row in sorted(buildings,key=lambda r:ids["buildings"][r["id"]]):
        scope=SCOPE_NAMES[row["cat"]];style=RACE_STYLES.get(row.get("race"),"Industrial")
        family=row["id"].rsplit("_",1)[0] if row["id"].rsplit("_",1)[-1].isdigit() else row["id"]
        result.append({"kind":"building","key":row["id"],"id":ids["buildings"][row["id"]],"scope":scope,"style":style,"tier":row["tier"],"race":row.get("race",""),
            "family":family,"source_name":row["name"],"asset_path":f"/Game/Pax/Buildings/{scope}/SM_{row['id']}",
            "relative_file":f"Buildings/{scope}/{row['id']}.fbx","material":"/Game/Pax/Materials/"+STYLE_MATERIALS[style],"lod_triangle_limits":BUDGETS["building"]})
    return result

class Mesh:
    def __init__(self): self.data={"vertices":[],"faces":[],"face_accent":[],"face_armour":[]}
    def add(self,vertices,faces,accent=0,armour=False):
        start=len(self.data["vertices"]);self.data["vertices"].extend(tuple(round(v,7) for v in p) for p in vertices)
        self.data["faces"].extend(tuple(start+i for i in f) for f in faces)
        self.data["face_accent"].extend([accent]*len(faces));self.data["face_armour"].extend([armour]*len(faces))
    def box(self,size,at=(0,0,0),accent=0,armour=False):
        x,y,z=[v*.5 for v in size]
        points=[(-x,-y,-z),(x,-y,-z),(x,y,-z),(-x,y,-z),(-x,-y,z),(x,-y,z),(x,y,z),(-x,y,z)]
        self.add([(p[0]+at[0],p[1]+at[1],p[2]+at[2]) for p in points],[(3,2,1,0),(4,5,6,7),(0,1,5,4),(1,2,6,5),(2,3,7,6),(3,0,4,7)],accent,armour)
    def loft(self,sections,n=8,at=(0,0,0),accent=0,armour=False,yaw=0,axis="X"):
        points=[];faces=[]
        for x,cy,cz,ry,rz in sections:
            for i in range(n):
                angle=2*math.pi*i/n
                p=(x,cy+ry*math.cos(angle),cz+rz*math.sin(angle))
                if axis=="Z":p=(p[1],p[2],p[0])
                points.append((p[0]*math.cos(yaw)-p[1]*math.sin(yaw)+at[0],p[0]*math.sin(yaw)+p[1]*math.cos(yaw)+at[1],p[2]+at[2]))
        for j in range(len(sections)-1):
            for i in range(n):faces.append((j*n+i,j*n+(i+1)%n,(j+1)*n+(i+1)%n,(j+1)*n+i))
        faces.extend([tuple(reversed(range(n))),tuple((len(sections)-1)*n+i for i in range(n))]);self.add(points,faces,accent,armour)
    def ellipsoid(self,size,at=(0,0,0),n=12,rings=7,accent=0,armour=False,yaw=0):
        sections=[]
        for j in range(rings):
            angle=.08+(math.pi-.16)*j/(rings-1)
            sections.append((-math.cos(angle)*size[0]*.5,0,0,math.sin(angle)*size[1]*.5,math.sin(angle)*size[2]*.5))
        self.loft(sections,n,at,accent,armour,yaw)
    def cylinder(self,radius,depth,at=(0,0,0),n=12,accent=0,armour=False,axis="Z"):
        self.loft([(-depth*.5,0,0,radius,radius),(depth*.5,0,0,radius,radius)],n,at,accent,armour,axis=axis)
    def torus(self,radius,tube,at=(0,0,0),n=16,m=5,accent=0,axis="Z"):
        points=[];faces=[]
        for i in range(n):
            a=2*math.pi*i/n
            for j in range(m):
                b=2*math.pi*j/m;r=radius+tube*math.cos(b)
                p=(r*math.cos(a),r*math.sin(a),tube*math.sin(b))
                if axis=="X":p=(p[2],p[0],p[1])
                points.append(tuple(p[k]+at[k] for k in range(3)))
                faces.append((i*m+j,((i+1)%n)*m+j,((i+1)%n)*m+(j+1)%m,i*m+(j+1)%m))
        self.add(points,faces,accent)
    def tube(self,path,radius,n=6,accent=0):
        vertices=[];faces=[]
        def unit(v):
            length=math.sqrt(sum(x*x for x in v));return tuple(x/length for x in v)
        def cross(a,b):return (a[1]*b[2]-a[2]*b[1],a[2]*b[0]-a[0]*b[2],a[0]*b[1]-a[1]*b[0])
        for index,point in enumerate(path):
            previous=path[max(0,index-1)];following=path[min(len(path)-1,index+1)]
            tangent=unit(tuple(following[k]-previous[k] for k in range(3)))
            normal=unit(cross(tangent,(0,0,1) if abs(tangent[2])<.9 else (0,1,0)));binormal=cross(tangent,normal)
            for j in range(n):
                angle=2*math.pi*j/n
                vertices.append(tuple(point[k]+radius*(normal[k]*math.cos(angle)+binormal[k]*math.sin(angle)) for k in range(3)))
        for i in range(len(path)-1):
            for j in range(n):faces.append((i*n+j,i*n+(j+1)%n,(i+1)*n+(j+1)%n,(i+1)*n+j))
        faces.extend([tuple(reversed(range(n))),tuple((len(path)-1)*n+j for j in range(n))]);self.add(vertices,faces,accent)

def _organic_hull(record,lod):
    mesh=Mesh();L,W,H=record["dimensions_m"];kind=record["architecture"]
    n=(20,12,6)[lod]
    mesh.ellipsoid((L*.82,W*.44,H*1.08),(-L*.05,0,0),n=n,rings=(11,7,5)[lod],armour=False)
    # The pectoral lobes grow from the body into a broad swept manta silhouette.
    for side in (-1,1):
        mesh.loft([(-L*.43,side*W*.05,0,W*.08,H*.10),(-L*.20,side*W*.25,-H*.04,W*.31,H*.12),
                   (L*.05,side*W*.30,H*.02,W*.29,H*.08),(L*.29,side*W*.09,H*.12,W*.08,H*.05),
                   (L*.38,side*W*.04,H*.18,W*.02,H*.025)],n,armour=False)
        # Smooth separate carapace lobes and gill openings replace all deck plates.
        for j in range((5,3,1)[lod]):
            x=-L*.28+j*L*.34/max(1,(5,3,1)[lod]-1)
            mesh.ellipsoid((L*.18,W*.11,H*.23),(x,side*W*.18,H*.32),n=(12,8,4)[lod],rings=(5,5,3)[lod])
        veins=(4,2,1)[lod]
        for j in range(veins):
            path=[]
            for step in range((7,5,3)[lod]):
                t=step/max(1,(7,5,3)[lod]-1)
                x=L*(-.31+t*.49)+j*L*.025;y=side*W*(.19+j*.065+math.sin(t*math.pi)*.09)
                path.append((x,y,H*(.09+math.sin(t*math.pi)*.045)))
            mesh.tube(path,H*.014,n=(6,5,3)[lod],accent=1)
    # A slender caudal fin/tail reads as grown propulsion rather than metal nacelles.
    tail=[(-L*.30,0,-H*.1),(-L*.48,0,-H*.20),(-L*.65,W*.035,-H*.05),(-L*.80,W*.08,H*.10)]
    mesh.tube(tail,H*.095,n=(12,8,4)[lod])
    mesh.ellipsoid((L*.18,W*.12,H*.25),(L*.32,0,H*.1),n=n,rings=(7,5,3)[lod],accent=1)
    if kind in ("habitat","cargo","tanker","mines"):
        for side in (-1,1):mesh.ellipsoid((L*.34,W*.17,H*.62),(-L*.15,side*W*.25,-H*.2),n=n,rings=(7,5,3)[lod])
    elif kind in ("command","capital","probe"):
        mesh.ellipsoid((L*.24,W*.20,H*.46),(-L*.20,0,H*.45),n=n,rings=(7,5,3)[lod])
    elif kind in ("repair","siege"):
        for side in (-1,1):mesh.tube([(L*.1,side*W*.15,0),(L*.32,side*W*.25,H*.1),(L*.50,side*W*.22,H*.2)],H*.08,n=(10,6,3)[lod])
    for point in record["hardpoints_m"]:
        x,y,z=point["position_m"]
        mesh.ellipsoid((L*.042,W*.04,H*.14),(x,y,z-H*.07),n=(8,6,3)[lod],rings=(5,5,3)[lod])
    x,y,z=record["core_transform"]["position_m"]
    mesh.ellipsoid((L*.10,W*.09,H*.22),(x,y,z+H*.11),n=(12,8,4)[lod],rings=(7,5,3)[lod])
    return mesh.data

def _crystal_hull(record,lod):
    mesh=Mesh();L,W,H=record["dimensions_m"];kind=record["architecture"]
    # An open hexagonal nexus with six independent outward-pointing prism arms.
    mesh.torus(L*.13,L*.024,n=(18,12,6)[lod],m=(5,4,3)[lod])
    for arm in range(6):
        angle=arm*math.pi/3
        length=L*(.48 if arm in (0,3) else .40)
        distance=L*.32
        at=(math.cos(angle)*distance,math.sin(angle)*distance,0)
        mesh.loft([(-length*.50,0,0,H*.025,H*.025),(-length*.12,0,0,L*.05,H*.36),
                   (length*.23,0,H*.10,L*.033,H*.23),(length*.50,0,H*.14,H*.014,H*.018)],(6,5,4)[lod],at,armour=False,yaw=angle)
        mesh.loft([(-L*.13,0,0,H*.018,H*.018),(L*.13,0,0,H*.014,H*.014)],(6,4,3)[lod],
            (math.cos(angle)*L*.31,math.sin(angle)*L*.31,H*.24),1,yaw=angle)
        if lod<2:
            offset=angle+math.pi/6
            radius=L*(.30 if kind in ("capital","command") else .24)
            mesh.loft([(-L*.06,0,0,H*.02,H*.02),(0,0,0,L*.024,H*.27),(L*.06,0,0,H*.01,H*.01)],(5,4)[lod],
                (math.cos(offset)*radius,math.sin(offset)*radius,H*.45),armour=False,yaw=offset)
    for point in record["hardpoints_m"]:
        x,y,z=point["position_m"]
        mesh.loft([(-H*.13,0,0,H*.025,H*.025),(0,0,0,H*.13,H*.11),(H*.13,0,0,H*.025,H*.025)],(5,4,3)[lod],(x,y,z-H*.11),yaw=math.radians(point["rotation_euler_degrees"][2]))
    # Ventral core socket sits on the rear spoke and preserves the empty nexus.
    x,y,z=record["core_transform"]["position_m"]
    mesh.ellipsoid((H*.35,H*.35,H*.25),(x,y,z),n=(6,5,3)[lod],rings=(5,3,3)[lod])
    return mesh.data

def _hull(record,lod):
    if record["style"]=="Organic":return _organic_hull(record,lod)
    if record["style"]=="Crystalline":return _crystal_hull(record,lod)
    mesh=Mesh();L,W,H=record["dimensions_m"];style=record["style"];tier=record["tier"];kind=record["architecture"]
    n=(16,10,6)[lod];detail=(8,4,1)[lod]
    if style=="Industrial":
        mesh.loft([(-L*.48,0,0,W*.30,H*.38),(-L*.32,0,0,W*.48,H*.50),(L*.20,0,0,W*.36,H*.40),(L*.50,0,0,W*.06,H*.13)],8,armour=True)
        mesh.box((L*.24,W*.27,H*.33),(-L*.19,0,H*.58),armour=True)
        for side in (-1,1):
            mesh.loft([(-L*.42,0,0,W*.10,H*.19),(-L*.14,0,0,W*.18,H*.23),(L*.08,0,0,W*.03,H*.06)],8,(0,side*W*.45,-H*.06),armour=True)
            mesh.cylinder(H*.28,L*.22,(-L*.40,side*W*.30,-H*.10),n,axis="X")
            mesh.cylinder(H*.20,L*.015,(-L*.515,side*W*.30,-H*.10),n,1,axis="X")
            for j in range(detail):mesh.box((L*.045,W*.13,H*.035),(-L*.30+j*L*.54/max(1,detail-1),side*W*.18,H*.48),armour=True)
    # Industrial-only architecture. Other styles never reuse these deck components.
    if kind in ("carrier","repair"):
        for side in (-1,1):mesh.box((L*.55,W*.10,H*.16),(L*.02,side*W*.61,-H*.15),armour=True)
    elif kind in ("fighter","stealth","lander"):
        for side in (-1,1):mesh.loft([(-L*.28,0,0,W*.04,H*.08),(L*.1,0,0,W*.30,H*.04),(L*.2,0,0,W*.02,H*.03)],(8,6,4)[lod],(0,side*W*.40,0),armour=True,yaw=side*.35)
    elif kind in ("habitat","tanker","cargo","mines"):
        for side in (-1,1):
            for j in range((3,2,1)[lod]):
                at=(-L*.23+j*L*.44/max(1,(3,2,1)[lod]-1),side*W*.46,H*.08)
                if kind=="cargo":mesh.box((L*.16,W*.23,H*.8),at,armour=True)
                else:mesh.ellipsoid((L*.18,W*.22,H*.9),at,n=(12,8,4)[lod],rings=(7,5,3)[lod],armour=True)
    elif kind=="siege":
        mesh.cylinder(H*.20,L*.65,(L*.22,0,H*.14),(16,10,4)[lod],armour=True,axis="X")
        mesh.cylinder(H*.14,L*.016,(L*.55,0,H*.14),(16,10,4)[lod],1,axis="X")
    elif kind in ("command","probe"):
        mesh.box((L*.08,W*.08,H*1.2),(-L*.25,0,H*.8),armour=True)
        mesh.torus(W*.24,H*.04,(-L*.25,0,H*1.35),n=(20,12,6)[lod],m=(5,4,3)[lod],accent=1)
    elif kind=="capital":
        mesh.box((L*.16,W*.2,H*.36),(-L*.26,0,H*.75),armour=True)
        if lod<2:
            for j in range(2+tier//2):mesh.box((L*.035,W*.16,H*.08),(-L*.35+j*L*.06,0,-H*.56),armour=True)
    mesh.box((L*.10,W*.12,H*.13),(0,0,-H*.51),armour=True)
    for point in record["hardpoints_cm"]:
        x,y,z=[v/100 for v in point["position"]]
        mesh.box((L*.035,W*.10,H*.07),(x,y,z-H*.035),armour=True)
    return mesh.data

def _module(record,lod):
    if record["style"]=="Crystalline":return _crystal_module(record,lod)
    mesh=Mesh();style=record["style"];key=record["family"];index=MODULES.index(key);n=(12,8,4)[lod]
    if style=="Industrial":mesh.box((1.0,.80,.18),(0,0,.09),armour=True)
    elif style=="Organic":mesh.ellipsoid((1.2,.8,.28),(0,0,.14),n=n,rings=(7,5,3)[lod],armour=True)
    if key in MODULES[:9]:
        length=1.1+index*.07
        if style=="Industrial":
            mesh.box((.7,.55,.34),(0,0,.34),armour=True)
            mesh.cylinder(.09,length,(.5,0,.38),n,axis="X")
            mesh.box((.25,.045,.06),(-.14,-.29,.42),1)
            if lod<2:
                for j in range((4,2)[lod]):mesh.box((.05,.30,.04),(.15+j*.18,0,.50),armour=True)
        elif style=="Organic":
            mesh.ellipsoid((length,.48,.40),(.25,0,.39),n=n,rings=(7,5,3)[lod],armour=True)
            mesh.torus(.18,.035,(.3+length*.5,0,.39),n=(12,8,4)[lod],m=(4,3,3)[lod],accent=1,axis="X")
        if lod==2:
            mesh.box((.16+index*.025,.28+index*.02,.08),(-.20,.16,.68),accent=1 if key in ("laser","ion","plasma") else 0,armour=True)
        elif key in ("laser","plasma"):
            mesh.torus(.22,.035,(.7,0,.40),n=(12,8)[lod],m=(4,3)[lod],accent=1,axis="X")
        elif key in ("maser","torpedo"):
            for side in (-1,1):mesh.cylinder(.13,.55,(.20,side*.37,.44),(8,4)[lod],armour=True,axis="X")
        elif key in ("kinetik","ion"):
            for side in (-1,1):mesh.box((1.05,.07,.13),(.4,side*.24,.47),armour=True)
        elif key=="graviton":
            for j in range((3,1)[lod]):mesh.loft([(-.15,0,0,.03,.03),(0,0,0,.10,.17),(.15,0,0,.03,.03)],4,(j*.30-.15,0,.80),1)
        else:
            mesh.box((.9,1.0,.25),(-.08,0,.43),armour=True)
            mesh.box((.04,.78,.09),(.39,0,.48),1)
    elif key=="Armour":
        for j in range((5,3,2)[lod]):mesh.box((.22,1.0,.17),(-.48+j*.24,0,.26+j*.02),armour=True)
    elif key in ("Shield","Sensor","Command"):
        height={"Shield":.42,"Sensor":.70,"Command":.95}[key]
        mesh.cylinder(.07,height,(0,0,.20+height*.5),n,axis="Z",armour=True)
        if lod<2:mesh.torus(.40,.05,(0,0,height+.20),n=(16,10)[lod],m=(5,4)[lod],accent=1)
        else:mesh.cylinder(.32,.07,(0,0,height+.20),4,1)
        if key=="Command":
            for z,width in ((height+.2,.90),(height*.65,.62)):mesh.box((.08,width,.08),(0,0,z),armour=True)
        elif key=="Sensor":mesh.box((.055,.055,.32),(0,0,height+.34),1)
    else:
        axis="Z" if key=="Core" else "X"
        at=(0,0,.70) if key=="Core" else (0,0,.4)
        mesh.cylinder(.28,1.2,at,n,axis=axis,armour=True)
        mesh.cylinder(.20,.05,(0,0,1.32) if key=="Core" else (-.63,0,.4),n,1,axis=axis)
        if lod<2:
            for x in ((-.3,0,.3) if lod==0 else (-.25,.25)):mesh.torus(.3,.025,(0,0,.7+x) if key=="Core" else (x,0,.4),n=(12,8)[lod],m=(4,3)[lod],accent=1,axis=axis)
    return mesh.data

def _crystal_module(record,lod):
    mesh=Mesh();index=MODULES.index(record["family"]);key=record["family"]
    height=.6+index*.027;radius=.19+(index%4)*.025;n=(6,5,3)[lod]
    mesh.cylinder(.32,.12,(0,0,.06),n,armour=False)
    mesh.loft([(-height*.5,0,0,.015,.015),(-height*.18,0,0,radius,radius),(height*.2,0,0,radius*.6,radius*.6),(height*.5,0,0,.012,.012)],n,(0,0,.18+height*.5),axis="Z")
    count=(5,3,1)[lod]
    for j in range(count):
        a=2*math.pi*j/count+index*.17
        mesh.loft([(-.22,0,0,.012,.012),(0,0,0,.075,.10),(.22,0,0,.01,.01)],(5,4,3)[lod],(.31*math.cos(a),.31*math.sin(a),.3+index*.01),1,yaw=a)
    if key in ("Shield","Core","Command") and lod<2:mesh.torus(.38,.025,(0,0,.42),n=(12,8)[lod],m=(4,3)[lod],accent=1)
    return mesh.data

def _building(record,lod):
    if record["style"]!="Industrial":return _racial_building(record,lod)
    mesh=Mesh();tier=record["tier"];scope=record["scope"];family=record["family"].split("_",1)[1]
    seed=int(hashlib.sha256(record["key"].encode()).hexdigest()[:8],16)
    size=3+tier*.65;height=1.4+tier*.6;n=(16,10,6)[lod];detail=(5,3,1)[lod]
    if scope=="Planet":
        mesh.box((size*1.8,size*1.5,.32),(0,0,.16),armour=True)
        if family in ("wohn","verw","handel","polizei","med","rech","spion"):
            towers=2+(seed%3) if lod==0 else 2 if lod==1 else 1
            for j in range(towers):
                x=(j-(towers-1)*.5)*size*.46;z=height*(1-j*.12)
                mesh.box((size*.37,size*.48,z),(x,0,.32+z*.5),armour=True)
                for k in range(detail):mesh.box((size*.32,.035,.055),(x,-size*.246,.6+k*z/max(1,detail)),1)
        elif family in ("farm","gen","labor","terra","unter"):
            mesh.box((size*1.3,size*.8,height*.35),(0,0,.32+height*.175),armour=True)
            for j in range((3,2,1)[lod]):mesh.ellipsoid((size*.48,size*.65,height*.7),((j-1)*size*.48,0,.32+height*.40),n=n,rings=(7,5,3)[lod],armour=True)
            if lod<2:mesh.torus(size*.42,.06,(0,0,.5+height*.7),n=n,m=(5,4)[lod],accent=1)
        elif family in ("kraft","schild","abwehr"):
            mesh.cylinder(size*.44,height,(0,0,.32+height*.5),n,armour=True)
            mesh.torus(size*.47,.07,(0,0,.32+height*.78),n=n,m=(5,4,3)[lod],accent=1)
            for j in range(detail):mesh.box((.18,size*.44,height*.4),(-size*.6+j*size*1.2/max(1,detail-1),0,.32+height*.2),armour=True)
        else:
            mesh.box((size*1.3,size*.75,height*.55),(0,0,.32+height*.275),armour=True)
            for j in range(detail):
                x=-size*.55+j*size*1.1/max(1,detail-1)
                if family in ("mine","raffinerie","fabrik"):mesh.cylinder(size*.09,height*.95,(x,size*.2,.32+height*.475),n,armour=True)
                else:mesh.box((size*.20,size*.60,height*.35),(x,0,.32+height*.72),armour=True)
            mesh.box((size*.7,.04,.07),(0,-size*.38,.32+height*.40),1)
    else:
        radius=size*(1.35 if scope=="System" else .85)
        if family in ("werft","dock","hafen","logistik"):
            for side in (-1,1):
                mesh.box((radius*2.4,.32,.38),(0,side*radius*.68,0),armour=True)
                for j in range(detail):mesh.box((.28,radius*.60,.25),(-radius+j*radius*2/max(1,detail-1),side*radius*.42,0),armour=True)
            mesh.box((.45,radius*1.7,height*.45),(-radius,0,0),armour=True)
        else:
            mesh.torus(radius,.14+tier*.015,n=(24,14,8)[lod],m=(7,4,3)[lod],accent=1 if family in ("tor","schild","energie") else 0)
            mesh.cylinder(radius*.24,height*.6,n=n,armour=True)
            count=(6,4,2)[lod]
            for j in range(count):
                a=2*math.pi*j/count+(seed%13)*.025;x=math.cos(a)*radius*.78;y=math.sin(a)*radius*.78
                mesh.box((radius*.8,.15,.18),(x*.5,y*.5,0),armour=True)
                if family in ("hab","forsch","station","forsch"):mesh.ellipsoid((radius*.47,radius*.35,height*.6),(x,y,0),n=n,rings=(7,5,3)[lod],armour=True)
                else:mesh.cylinder(radius*.14,height*.65,(x,y,0),n,armour=True)
            if lod<2:
                for j in range(detail):mesh.cylinder(.05,height*.4,(radius*.16*j/detail,0,height*.55),n,1)
    # Family-coded antenna and footprint proportions distinguish equal-tier families.
    mesh.box((.10+(seed%65521)/65521*.30,.12,height*.48),(size*.33,size*.28,height*(.62 if scope=="Planet" else .2)),armour=True)
    if lod<2:
        for j in range(detail):mesh.box((.10,.25,.08),(size*.3+j*.14,-size*.2,height*(.65 if scope=="Planet" else .3)),1)
        if scope=="Planet":
            if family=="mine":
                mesh.torus(size*.43,.12,(-size*.40,0,.42),n=n,m=(5,4)[lod])
                mesh.box((size*.10,size*.9,height*.65),(-size*.4,0,height*.33+.32),armour=True)
            elif family in ("gen","labor","med"):
                mesh.box((size*.10,size*.75,.12),(0,0,height*.85+.32),1)
                mesh.box((size*.75,size*.10,.12),(0,0,height*.85+.32),1)
                for side in (-1,1):mesh.cylinder(size*.12,height*.7,(side*size*.65,0,.32+height*.35),n,armour=True)
            elif family in ("schild","spion","rech"):
                mesh.torus(size*.40,.08,(0,0,height*.85+.32),n=n,m=(5,4)[lod],accent=1)
                mesh.cylinder(size*.28,.08,(0,0,height*.85+.32),n,armour=True)
            elif family in ("abwehr","polizei","kaserne"):
                for side in (-1,1):mesh.cylinder(.10,size*.8,(size*.45,side*size*.4,height*.65+.32),n,armour=True,axis="X")
            elif family in ("fabrik","raffinerie","unter"):
                for side in (-1,1):mesh.cylinder(size*.15,size*1.1,(0,side*size*.48,.8),n,armour=True,axis="X")
            elif family in ("handel","werft","lager"):
                for side in (-1,1):mesh.box((size*.8,.20,.24),(size*.5,side*size*.45,.5),armour=True)
            elif family in ("wohn","verw","farm","kraft","terra"):
                mesh.torus(size*.36,.08,(0,0,height*.55+.32),n=n,m=(5,4)[lod],accent=1)
    return mesh.data

def _racial_building(record,lod):
    mesh=Mesh();tier=record["tier"];size=3+tier*.7;n=(16,10,6)[lod]
    seed=int(hashlib.sha256(record["key"].encode()).hexdigest()[:4],16);height=size*(.7+seed%13*.025)
    if record["style"]=="Organic":
        mesh.ellipsoid((size*1.8,size*1.5,size*.45),(0,0,size*.17),n=n,rings=(9,5,3)[lod])
        for j in range((5,3,1)[lod]):
            angle=2*math.pi*j/(5,3,1)[lod];x=math.cos(angle)*size*.38;y=math.sin(angle)*size*.38
            mesh.ellipsoid((size*.65,size*.55,height),(x,y,height*.5+size*.12),n=n,rings=(9,5,3)[lod])
            if lod<2:mesh.tube([(x,y,size*.3),(x*.8,y*.8,height*.75),(x*.6,y*.6,height)],size*.022,n=(6,4)[lod],accent=1)
    else:
        mesh.cylinder(size*.72,size*.18,(0,0,size*.09),n=(6,6,3)[lod])
        for j in range((7,4,2)[lod]):
            angle=2*math.pi*j/(7,4,2)[lod];radius=0 if j==0 else size*.48
            x,y=math.cos(angle)*radius,math.sin(angle)*radius;h=height*(1 if j==0 else .68)
            mesh.loft([(-h*.5,0,0,size*.04,size*.04),(-h*.25,0,0,size*.20,size*.20),(h*.22,0,0,size*.15,size*.15),(h*.5,0,0,size*.015,size*.015)],n=(6,5,3)[lod],at=(x,y,h*.5+size*.1),accent=1 if j==0 else 0,axis="Z")
    return mesh.data

def geometry(record,lod):
    if lod not in (0,1,2):raise ValueError("LOD must be 0,1,2")
    return {"hull":_hull,"building":_building,"module":_module}[record["kind"]](record,lod)
def triangle_count(mesh): return sum(len(f)-2 for f in mesh["faces"])
def geometry_hash(mesh):
    return hashlib.sha256(json.dumps({"vertices":mesh["vertices"],"faces":mesh["faces"]},sort_keys=True,separators=(",",":"),allow_nan=False).encode()).hexdigest()

