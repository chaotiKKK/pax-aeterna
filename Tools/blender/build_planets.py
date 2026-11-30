"""Three modern Pax worlds and compatible station/asteroids, deterministic local sources."""
from pathlib import Path
import math
import sys
sys.path.insert(0,str(Path(__file__).resolve().parent))
from mathutils import noise, Vector
from pax_asset_common import *


def planet(kind,radius,lod):
    segments=(128,64,32)[lod];rings=(80,48,24)[lod]
    bpy.ops.mesh.primitive_uv_sphere_add(segments=segments,ring_count=rings,radius=radius)
    obj=bpy.context.object;obj.name="PLN_"+kind+"_01_LOD"+str(lod)
    # Geological relief belongs in the material. Keep the orbital limb spherical.
    prepare(obj,planet=kind)
    modifier=obj.modifiers.new("ExportTriangles","TRIANGULATE")
    bpy.ops.object.modifier_apply(modifier=modifier.name)
    return obj


def station(lod):
    p=[];n=(96,48,24)[lod]
    p.append(torus("HabitatRing",5.6,.48,(0,0,0),segments=n,axis="Z"))
    p.append(torus("RingLight",5.63,.055,(0,0,.46),accent=1,segments=n,axis="Z"))
    p.append(cylinder("StationCore",1.1,6.8,(0,0,0),vertices=(48,24,12)[lod],armour=True,axis="Z"))
    p.append(cylinder("StationCap",1.4,.5,(0,0,3.1),vertices=(48,24,12)[lod],axis="Z"))
    for i in range(6):
        a=i*math.pi/3
        p.append(box("Spoke",(5.3,.24,.24),(math.cos(a)*2.6,math.sin(a)*2.6,0),
                     armour=True,bevel=.04 if lod<2 else 0,rotation=(0,0,a)))
        p.append(box("DockModule",(1.0,.8,1.0),(math.cos(a)*5.7,math.sin(a)*5.7,.4),
                     armour=True,bevel=.10 if lod<2 else .02,rotation=(0,0,a)))
    return join("STN_Ring_01_LOD"+str(lod),p)


def asteroid(index,lod):
    bpy.ops.mesh.primitive_ico_sphere_add(subdivisions=(4,3,2)[lod],radius=.8+index*.3)
    obj=bpy.context.object
    offset=Vector((index*5.3,7.1,3.7))
    for vertex in obj.data.vertices:
        point=vertex.co.copy()
        vertex.co=point*(1+.23*noise.noise(point*2.5+offset))
        vertex.co.x*=1.3;vertex.co.z*=.78
    prepare(obj,planet="Rock")
    return join("AST_0"+str(index+1)+"_LOD"+str(lod),[obj])


def main():
    reset();build_planet_textures()
    for kind,radius in (("Rock",3.0),("Ocean",3.0),("Gas",3.6)):
        reset();name="PLN_"+kind+"_01"
        lods=[planet(kind,radius,i) for i in range(3)]
        export_asset(name,lods);render_preview(name,lods[0],planet=True)
    reset();lods=[station(i) for i in range(3)]
    export_asset("STN_Ring_01",lods);render_preview("STN_Ring_01",lods[0])
    for index in range(3):
        reset();export_asset("AST_0"+str(index+1),[asteroid(index,i) for i in range(3)])
    write_manifest();log("Planet/station/asteroid generation complete")


if __name__=="__main__":main()
