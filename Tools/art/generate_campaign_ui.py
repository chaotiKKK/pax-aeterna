"""Original deterministic vector/raster UI art. No external images or provider calls."""
import argparse
import hashlib
import json
import math
from pathlib import Path
import random
from PIL import Image, ImageDraw, ImageFilter, __version__ as PIL_VERSION

ROOT=Path(__file__).resolve().parents[2]
CONTROL_KEYS=("Galaxy","Planet","Research","Shipyard","Fleet","Battle","Empire","Menu","Pause","Play","Save","Load","Plus","Minus","Focus","Orbit")
RESEARCH_GRID=32
RESEARCH_CELL=128
IVORY=(233,226,207,255);CYAN=(105,214,231,255);AMBER=(213,172,98,255);STEEL=(51,76,96,255)
CATEGORY_COLORS={"energie":(239,199,108,255),"antrieb":(165,166,237,255),"konstruktion":(191,204,213,255),
 "waffen":(226,133,111,255),"schilde":(105,188,231,255),"elektronik":(105,214,231,255),
 "industrie":(213,172,98,255),"biologie":(135,211,162,255),"sozial":(224,198,155,255),"rassen":(200,177,235,255)}

def _entry(index,key,columns,cell):
    x,y=(index%columns)*cell,(index//columns)*cell
    return {"index":index,"key":key,"pixel_rect":[x,y,cell,cell],"uv_min":[x/(columns*cell),y/(columns*cell)],
        "uv_max":[(x+cell)/(columns*cell),(y+cell)/(columns*cell)]}

def research_entries():
    data=ROOT/"Data/ResearchCatalog"
    rows=json.loads((data/"data/research.json").read_text(encoding="utf8"))
    ids=json.loads((data/"id-lock.json").read_text(encoding="utf8"))["ids"]["technologies"]
    result=[]
    for row in sorted(rows,key=lambda r:ids[r["id"]]):
        index=ids[row["id"]]-1000
        if not 0<=index<RESEARCH_GRID**2:raise ValueError("Research atlas exhausted; explicit versioned expansion required")
        result.append(dict(_entry(index,row["id"],RESEARCH_GRID,RESEARCH_CELL),tech_id=ids[row["id"]],name=row["name"],tier=row["tier"],category=row["cat"],line=row["line"]))
    return result

def control_entries():return [_entry(i,key,4,128) for i,key in enumerate(CONTROL_KEYS)]

class Painter:
    def __init__(self,size):
        self.size=size;self.factor=2;self.image=Image.new("RGBA",(size*2,size*2));self.draw=ImageDraw.Draw(self.image)
    def p(self,point):return tuple(round(v*self.factor) for v in point)
    def line(self,points,color=IVORY,width=3):self.draw.line([self.p(p) for p in points],fill=color,width=max(1,round(width*self.factor)),joint="curve")
    def ellipse(self,box,color=IVORY,width=3,fill=None):self.draw.ellipse(tuple(round(v*self.factor) for v in box),outline=color,width=max(1,round(width*self.factor)),fill=fill)
    def rect(self,box,color=IVORY,width=3,fill=None,radius=0):self.draw.rounded_rectangle(tuple(round(v*self.factor) for v in box),radius=radius*self.factor,outline=color,width=max(1,round(width*self.factor)),fill=fill)
    def poly(self,points,color=IVORY,fill=None,width=3):
        if fill is not None:self.draw.polygon([self.p(p) for p in points],fill=fill)
        self.line(points+[points[0]],color,width)
    def arc(self,box,start,end,color=IVORY,width=3):self.draw.arc(tuple(round(v*self.factor) for v in box),start,end,fill=color,width=max(1,round(width*self.factor)))
    def finish(self):return self.image.resize((self.size,self.size),Image.Resampling.LANCZOS)

def glyph(p,key,cx,cy,r,color=IVORY,accent=CYAN):
    def pts(values):return [(cx+x*r,cy+y*r) for x,y in values]
    def line(values,c=color,w=3):p.line(pts(values),c,w)
    def poly(values,c=color,fill=None):p.poly(pts(values),c,fill)
    def ellipse(x,y,rx,ry=None,c=color,w=3,fill=None):
        ry=rx if ry is None else ry;p.ellipse((cx+(x-rx)*r,cy+(y-ry)*r,cx+(x+rx)*r,cy+(y+ry)*r),c,w,fill)
    def ring(rad,c=color):ellipse(0,0,rad,c=c)
    def box(x,y,w,h,c=color,fill=None):p.rect((cx+(x-w*.5)*r,cy+(y-h*.5)*r,cx+(x+w*.5)*r,cy+(y+h*.5)*r),c,3,fill,2)
    if key in ("reaktoren","Research"):
        ring(.33,accent);ellipse(0,0,.94,.34);ellipse(0,0,.34,.94);ellipse(.72,.20,.10,c=accent,fill=accent)
        poly([(0,-.15),(.13,.08),(-.13,.08)],accent,accent)
    elif key=="verteilung":
        ring(.25)
        for a in (-90,30,150):
            x,y=math.cos(math.radians(a)),math.sin(math.radians(a));line([(x*.3,y*.3),(x*.85,y*.85)],accent);ellipse(x*.85,y*.85,.13)
    elif key=="Play":poly([(-.55,-.8),(.80,0),(-.55,.8)],color,color)
    elif key=="unterlicht":
        poly([(-.42,.62),(-.31,-.18),(0,-.90),(.31,-.18),(.42,.62),(0,.40)])
        for x in (-.18,.18):line([(x,.65),(x,.95)],accent)
    elif key in ("ueberlicht","Orbit"):
        ellipse(0,0,.98,.46);ellipse(0,0,.64,.88,c=accent);poly([(-.15,.18),(.66,-.35),(.22,.42)],accent,accent)
    elif key in ("manoever","Focus"):
        for side in (-1,1):
            line([(side*.8,-.3),(side*.8,-.8),(side*.3,-.8)]);line([(side*.8,.3),(side*.8,.8),(side*.3,.8)])
        ring(.28,accent);line([(-.55,0),(.55,0)],accent);line([(0,-.55),(0,.55)],accent)
    elif key in ("huelle","Shipyard"):
        poly([(0,-.96),(.35,-.3),(.42,.72),(.16,.5),(0,.78),(-.16,.5),(-.42,.72),(-.35,-.3)])
        line([(-.27,-.12),(.27,-.12)],accent);line([(-.26,.24),(.26,.24)],accent)
        if key=="Shipyard":line([(-.75,-.6),(-.75,.85),(.75,.85),(.75,-.6)],accent)
    elif key in ("panzerung","deflektor","planetar"):
        poly([(-.7,-.72),(0,-.93),(.7,-.72),(.63,.32),(0,.94),(-.63,.32)])
        if key=="planetar":ellipse(0,-.03,.40,c=accent);line([(-.35,.12),(.31,-.18)],accent)
        elif key=="panzerung":line([(-.6,-.2),(.58,-.2)],accent);line([(0,-.88),(0,.72)],accent)
        else:p.arc((cx-r*.46,cy-r*.46,cx+r*.46,cy+r*.46),210,340,accent,4)
    elif key=="module":
        for x in (-.43,.43):
            for y in (-.43,.43):box(x,y,.65,.65,c=accent if x*y>0 else color)
    elif key in ("laser","maser","kinetik","torpedo","plasma","ion","graviton","jaeger","bomber","bombardement","Battle"):
        if key in ("laser","kinetik"):
            for x in (-.22,.22):line([(x-.25,.8),(x+.25,-.75)],accent,4)
            poly([(-.60,.75),(-.15,.90),(.05,.30),(-.40,.15)])
        elif key=="maser":
            for offset in (-.4,0,.4):line([(x/12,offset+math.sin(x*.8)*.18) for x in range(-10,11)],accent)
        elif key in ("torpedo","Battle"):
            poly([(-.25,.60),(-.25,-.40),(0,-.90),(.25,-.40),(.25,.60)])
            line([(-.25,.35),(-.50,.75),(.50,.75),(.25,.35)],accent);line([(0,.70),(0,.98)],accent)
        elif key in ("plasma","graviton"):
            ring(.62,accent);ellipse(0,0,.25,c=color,fill=color)
            if key=="plasma":
                for a in range(0,360,60):
                    x,y=math.cos(math.radians(a)),math.sin(math.radians(a));line([(x*.72,y*.72),(x*.94,y*.94)],accent)
            else:ellipse(0,0,.92,.32);ellipse(0,0,.35,.92)
        elif key=="ion":line([(.3,-.92),(-.26,-.1),(.25,-.1),(-.3,.92)],accent,6)
        elif key in ("jaeger","bomber"):
            for x,y in ((0,-.38),(-.52,.38),(.52,.38)):poly([(x,y-.3),(x+.28,y+.25),(x,y+.1),(x-.28,y+.25)],accent)
            if key=="bomber":
                for x in (-.45,0,.45):line([(x,.64),(x,.95)],color,4)
        else:
            ellipse(0,.35,.53,c=accent);line([(-.36,.35),(.36,.35)],accent)
            for x in (-.4,0,.4):line([(x,-.9),(x+.22,-.25)]);poly([(x+.1,-.25),(x+.26,-.18),(x+.25,-.42)],color,color)
    elif key=="tarnung":
        poly([(0,-.85),(.55,.65),(0,.35),(-.55,.65)],accent)
        for x in (-.9,-.6,.6,.9):line([(x,-.6),(x+.2,-.3)],color,2)
    elif key in ("punktverteidigung","feuerleitung"):
        ring(.65);ring(.24,accent)
        for a in (0,90,180,270):
            x,y=math.cos(math.radians(a)),math.sin(math.radians(a));line([(x*.4,y*.4),(x*.95,y*.95)],accent)
        if key=="punktverteidigung":poly([(-.12,-.12),(.10,-.12),(.10,.10),(-.12,.10)],accent,accent)
    elif key in ("sensoren","kommunikation","ecm"):
        line([(0,.95),(0,-.22)],color,4);ellipse(0,-.30,.10,c=accent,fill=accent)
        for rad in (.40,.66,.92):p.arc((cx-r*rad,cy-r*(rad+.3),cx+r*rad,cy+r*(rad-.3)),205,335,accent,3)
        if key=="ecm":line([(-.8,.45),(-.5,.1),(-.2,.45),(.1,.1),(.4,.45),(.7,.1)],accent)
    elif key in ("spionage","psyche"):
        poly([(-.95,0),(-.45,-.5),(.45,-.5),(.95,0),(.45,.5),(-.45,.5)])
        ring(.3,accent);ellipse(0,0,.10,c=accent,fill=accent)
        if key=="psyche":line([(-.3,-.5),(-.3,-.85),(.2,-.85),(.2,-.5)],accent)
    elif key=="ki":
        box(0,0,1.18,1.18);ring(.25,accent)
        for v in (-.4,0,.4):
            line([(v,-.6),(v,-.95)],accent);line([(v,.6),(v,.95)],accent);line([(-.6,v),(-.95,v)],accent);line([(.6,v),(.95,v)],accent)
    elif key=="bergbau":
        poly([(-.70,.65),(-.30,-.10),(.5,.15),(.80,.75)],accent)
        line([(-.70,-.58),(.58,.62)],color,6);line([(-.85,-.35),(-.55,-.72),(.30,-.63)],color,5)
    elif key in ("fertigung","materialien"):
        if key=="fertigung":
            poly([(-.85,.75),(-.85,-.1),(-.3,-.45),(-.3,-.1),(.2,-.45),(.2,-.1),(.75,-.1),(.75,.75)])
            line([(.4,-.1),(.4,-.85),(.7,-.85),(.7,-.1)],accent)
        else:
            for x,y in ((-.43,.25),(.43,.25),(0,-.49)):poly([(x+math.cos(a*math.pi/3)*.42,y+math.sin(a*math.pi/3)*.42) for a in range(6)],accent)
    elif key in ("logistik","Fleet"):
        for x,y in ((-.45,-.4),(.45,-.4),(0,.5)):
            if key=="logistik":box(x,y,.60,.60,c=accent)
            else:poly([(x,y-.35),(x+.22,y+.25),(x,y+.1),(x-.22,y+.25)],accent)
        line([(-.45,0),(0,.15),(.45,0)])
    elif key in ("bevoelkerung","terraforming","medizin"):
        if key=="medizin":
            poly([(-.23,-.85),(.23,-.85),(.23,-.23),(.85,-.23),(.85,.23),(.23,.23),(.23,.85),(-.23,.85),(-.23,.23),(-.85,.23),(-.85,-.23),(-.23,-.23)],accent)
        elif key=="terraforming":
            ring(.8);line([(-.65,.4),(-.15,-.25),(.1,.05),(.35,-.48),(.7,.4)],accent)
            ellipse(.1,-.4,.14,c=accent)
        else:
            for x,y in ((-.45,-.35),(.45,-.35),(0,.2)):ellipse(x,y,.18,c=accent);line([(x,y+.2),(x,y+.65)],color,5)
    elif key in ("verwaltung","Empire"):
        poly([(-.9,-.4),(0,-.95),(.9,-.4)],accent);line([(-.85,.75),(.85,.75)],accent,5)
        for x in (-.6,0,.6):line([(x,-.35),(x,.7)],color,5)
    elif key=="wirtschaft":
        ellipse(-.25,-.1,.60,c=accent);line([(-.25,-.5),(-.25,.3)],accent);line([(.1,.7),(.4,.25),(.65,.45),(.9,-.2)],color,4)
    elif key=="diplomatie":
        ellipse(-.33,0,.5,.7);ellipse(.33,0,.5,.7,c=accent);line([(-.2,.1),(.2,-.1)],accent,7)
    elif key=="militaer":
        poly([(-.8,-.8),(-.5,-.85),(.7,.6),(.5,.8)]);poly([(.8,-.8),(.5,-.85),(-.7,.6),(-.5,.8)],accent)
        ring(.25)
    elif key=="serie":
        for x,y in ((-.48,-.48),(.48,-.48),(-.48,.48),(.48,.48)):box(x,y,.62,.62,c=accent)
        line([(-.42,0),(.42,0)]);line([(0,-.42),(0,.42)])
    elif key=="brut":
        ellipse(0,0,.50,.82,c=accent)
        for x,y in ((-.68,.30),(.68,.30)):ellipse(x,y,.23,.36)
        line([(-.3,.12),(0,-.3),(.3,.12)],accent,4)
    elif key=="resonanz":
        for arm in range(6):
            a=arm*math.pi/3;ux,uy=math.cos(a),math.sin(a);vx,vy=-uy,ux
            poly([(ux*.25,uy*.25),(ux*.56+vx*.13,uy*.56+vy*.13),(ux*.95,uy*.95),(ux*.56-vx*.13,uy*.56-vy*.13)],accent)
    elif key in ("Planet","Galaxy"):
        if key=="Planet":ring(.65);ellipse(0,0,1,.25,c=accent);line([(-.45,-.45),(-.10,-.3),(.1,-.5)],accent)
        else:
            for arm in range(3):
                line([(math.cos(t*.23+arm*2*math.pi/3)*t/20,math.sin(t*.23+arm*2*math.pi/3)*t/20) for t in range(2,20)],accent)
            ellipse(0,0,.12,c=color,fill=color)
    elif key=="Menu":
        for y in (-.55,0,.55):line([(-.75,y),(.75,y)],color,5)
    elif key=="Pause":box(-.35,0,.35,1.5,fill=color);box(.35,0,.35,1.5,fill=color)
    elif key in ("Save","Load"):
        line([(-.8,.22),(-.8,.80),(.8,.8),(.8,.22)],color,4)
        direction=1 if key=="Save" else -1
        line([(0,-direction*.85),(0,direction*.30)],accent,5)
        poly([(-.3,direction*.04),(0,direction*.38),(.3,direction*.04)],accent,accent)
    elif key in ("Plus","Minus"):
        line([(-.8,0),(.8,0)],color,5)
        if key=="Plus":line([(0,-.8),(0,.8)],color,5)
    else:raise ValueError("Missing authored glyph: "+key)

def render_research_icon(entry):
    p=Painter(256);accent=CATEGORY_COLORS[entry["category"]]
    p.rect((10,10,246,246),(55,77,94,255),2,(7,17,31,248),20)
    p.line([(28,54),(54,28),(104,28)],accent,2);p.line([(152,228),(202,228),(228,202)],accent,2)
    p.ellipse((36,36,220,220),(35,54,72,255),1)
    glyph(p,entry["line"],128,128,55,IVORY,accent)
    for tier in range(10):
        a=math.radians(130+tier*28);rad=103
        x,y=128+math.cos(a)*rad,128+math.sin(a)*rad
        p.line([(x,y),(128+math.cos(a)*(rad+7),128+math.sin(a)*(rad+7))],accent if tier<entry["tier"] else (46,62,78,255),3)
    # Every project has its own small deterministic constellation as well as tier geometry.
    bits=hashlib.sha256(entry["key"].encode()).digest()
    points=[(51+(bits[i]%155),203+(bits[i+5]%10)) for i in range(5)]
    p.line(points,(65,93,111,255),1)
    for x,y in points:p.ellipse((x-1.3,y-1.3,x+1.3,y+1.3),accent,1,accent)
    return p.image.resize((RESEARCH_CELL,RESEARCH_CELL),Image.Resampling.LANCZOS)

def render_control_icon(key):
    p=Painter(128);glyph(p,key,64,64,39,IVORY,CYAN);return p.finish()

def render_panel_frame():
    p=Painter(256)
    p.rect((7,7,249,249),(43,66,85,235),2,radius=15)
    for x,y,sx,sy in ((14,14,1,1),(242,14,-1,1),(14,242,1,-1),(242,242,-1,-1)):
        p.line([(x,y+sy*18),(x,y),(x+sx*18,y)],AMBER,3)
        p.line([(x+sx*6,y+sy*22),(x+sx*6,y+sy*6),(x+sx*22,y+sy*6)],STEEL,1)
    return p.finish()

def render_title():
    image=Image.new("RGBA",(1920,1080));draw=ImageDraw.Draw(image)
    for y in range(1080):
        amount=math.sin(y/1080*math.pi);draw.line((0,y,1919,y),fill=(5+round(amount*3),11+round(amount*8),22+round(amount*14),255))
    haze=Image.new("RGBA",image.size);d=ImageDraw.Draw(haze)
    d.ellipse((900,-400,2100,1200),fill=(21,66,91,125));d.ellipse((1150,180,1950,900),fill=(38,58,98,85))
    image=Image.alpha_composite(image,haze.filter(ImageFilter.GaussianBlur(100)));draw=ImageDraw.Draw(image)
    rng=random.Random(23813826)
    for _ in range(1800):
        x,y=rng.randrange(1920),rng.randrange(1080);alpha=int(rng.uniform(45,160)*(1 if x>700 else .30))
        color=(110+alpha//2,130+alpha//3,160+alpha//4,255);radius=rng.choice((0,0,0,1))
        draw.ellipse((x-radius,y-radius,x+radius,y+radius),fill=color)
    # A cartographic astrolabe leaves the left menu column quiet.
    for radius in (180,280,410,570):draw.arc((1390-radius,490-radius,1390+radius,490+radius),25,328,fill=(63,104,123,255),width=2)
    for index in range(48):
        a=index*math.pi/24;rad=410
        draw.line((1390+math.cos(a)*rad,490+math.sin(a)*rad,1390+math.cos(a)*(rad+9),490+math.sin(a)*(rad+9)),fill=(117,142,151,255),width=2)
    draw.ellipse((1510,390,1925,805),fill=(19,36,50,255),outline=(99,146,159,255),width=3)
    draw.arc((1490,370,1945,825),190,280,fill=CYAN,width=5)
    for index in range(3):
        x,y=1040+index*150,570+index*84
        draw.polygon([(x+145,y-26),(x-55,y-48),(x-112,y-20),(x-75,y+6),(x-55,y+40),(x+85,y+25)],fill=(128+index*9,145+index*9,151+index*10,255),outline=(202,208,199,255))
        draw.line([(x-65,y-22),(x+90,y-9)],fill=CYAN,width=3)
        draw.ellipse((x-116,y-25,x-105,y-14),fill=(99,225,240,255))
    return image

def main(argv=None):
    parser=argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--icons",action="store_true");parser.add_argument("--controls",action="store_true");parser.add_argument("--title",action="store_true")
    parser.add_argument("--check-plan",action="store_true");parser.add_argument("--overwrite",action="store_true")
    parser.add_argument("--output-dir",type=Path,default=ROOT/"Tools/blender/campaign-out/UI")
    args=parser.parse_args(argv)
    research=research_entries();controls=control_entries()
    if args.check_plan:
        print(json.dumps({"research":len(research),"controls":len(controls),"research_size":[4096,4096],"control_size":[512,512],"valid":True}));return 0
    if not(args.icons or args.controls or args.title):parser.error("Select --icons, --controls or --title; no implicit writes")
    output=args.output_dir.resolve();output.mkdir(parents=True,exist_ok=True)
    paths=[]
    if args.icons:paths.append("T_ResearchAtlas")
    if args.controls:paths.extend(("T_ControlAtlas","T_PanelFrame"))
    if args.title:paths.append("T_TitlePanorama")
    if not args.overwrite and any((output/(name+".png")).exists() for name in paths):raise RuntimeError("Output exists; explicit --overwrite required")
    images={}
    if args.icons:
        atlas=Image.new("RGBA",(4096,4096))
        for entry in research:atlas.paste(render_research_icon(entry),tuple(entry["pixel_rect"][:2]))
        images["T_ResearchAtlas"]=atlas
    if args.controls:
        atlas=Image.new("RGBA",(512,512))
        for entry in controls:atlas.paste(render_control_icon(entry["key"]),tuple(entry["pixel_rect"][:2]))
        images.update(T_ControlAtlas=atlas,T_PanelFrame=render_panel_frame())
    if args.title:images["T_TitlePanorama"]=render_title()
    receipt_path=output/"atlas-manifest.json"
    receipt=json.loads(receipt_path.read_text(encoding="utf8")) if receipt_path.exists() else {"schema":1,"files":{}}
    for name,image in images.items():
        path=output/(name+".png");image.save(path,optimize=True)
        receipt["files"][name]={"file":str(path),"sha256":hashlib.sha256(path.read_bytes()).hexdigest(),"pixels_sha256":hashlib.sha256(image.tobytes()).hexdigest(),"size":list(image.size),"mode":image.mode,"asset_path":"/Game/Pax/UI/"+name,"srgb":True,"texture_group":"UI","mipmaps":"NoMipmaps","address":"Clamp","generator_sha256":hashlib.sha256(Path(__file__).read_bytes()).hexdigest()}
    receipt.update(provenance="Original local procedural vector/raster art; no external images/provider calls",license="LicenseRef-ProjectOriginal",pillow_version=PIL_VERSION,
        generator_sha256=hashlib.sha256(Path(__file__).read_bytes()).hexdigest(),id_lock_sha256=hashlib.sha256((ROOT/"Data/ResearchCatalog/id-lock.json").read_bytes()).hexdigest(),
        researchAtlas={"columns":RESEARCH_GRID,"rows":RESEARCH_GRID,"cellPixels":RESEARCH_CELL,"indexFormula":"TechId - 1000","paddingPixels":5,"entries":research},
        controlAtlas={"columns":4,"rows":4,"cellPixels":128,"entries":controls},panelFrame={"size":[256,256],"sliceMarginPixels":40,"sliceMarginNormalized":40/256,"center":"transparent","states":"Tint normal/hover/pressed/focused in the UI without resampling the frame"})
    receipt_path.write_text(json.dumps(receipt,indent=2,ensure_ascii=False)+"\n",encoding="utf8")
    print(json.dumps({"valid":True,"created":paths,"receipt":str(receipt_path)},sort_keys=True));return 0

if __name__=="__main__":raise SystemExit(main())
