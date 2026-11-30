"""Real geometry contracts without importing bpy or writing asset output."""
import collections
import importlib.util
import math
from pathlib import Path
import unittest

ROOT=Path(__file__).resolve().parents[2]
SPEC=importlib.util.spec_from_file_location("campaign_visual_plan",ROOT/"Tools/blender/campaign_visual_plan.py")
PLAN=importlib.util.module_from_spec(SPEC);SPEC.loader.exec_module(PLAN)

class VisualPlanTests(unittest.TestCase):
    def test_bomber_has_real_mounts_for_current_equipment_without_rescaling_original_hull(self):
        record=next(r for r in PLAN.asset_plan() if r["kind"]=="hull" and r["key"]=="sh_bomber")
        self.assertEqual(record["module_slots"],1)  # Captured catalogue, not the current rule override.
        for actual,want in zip(record["dimensions_m"],[11.862,2.989224,.8570295]):
            self.assertAlmostEqual(actual,want,places=9)
        self.assertEqual(record["hardpoint_capacity"],7)
        self.assertEqual([p["slot"] for p in record["hardpoints_m"]],list(range(7)))
        self.assertEqual(len({tuple(p["position_m"]) for p in record["hardpoints_m"]}),7)
        # One extra physical six-face pedestal contributes twelve triangles in
        # each LOD; this catches a metadata-only seventh attachment point.
        self.assertEqual([PLAN.triangle_count(PLAN.geometry(record,lod)) for lod in range(3)],[776,560,400])

    def test_complete_unique_canonical_mapping_and_slot_mounts(self):
        records=PLAN.asset_plan()
        self.assertEqual(collections.Counter(r["kind"] for r in records),{"hull":57,"building":147,"module":45})
        self.assertEqual(len({r["asset_path"] for r in records}),249)
        for record in records:
            self.assertTrue(record["asset_path"].startswith("/Game/Pax/"))
            self.assertEqual(len(record["lod_triangle_limits"]),3)
            if record["kind"]=="hull":
                self.assertEqual(len(record["hardpoints_cm"]),record["hardpoint_capacity"])
                self.assertEqual([p["slot"] for p in record["hardpoints_cm"]],list(range(record["hardpoint_capacity"])))

    def test_actual_meshes_are_closed_finite_and_within_lod_budgets(self):
        records=PLAN.asset_plan(all_hull_styles=True);self.assertTrue(records)
        for record in records:
            counts=[]
            for lod in range(3):
                with self.subTest(key=record.get("key"),style=record.get("style"),lod=lod):
                    mesh=PLAN.geometry(record,lod)
                    self.assertTrue(mesh["vertices"] and mesh["faces"])
                    self.assertTrue(all(len(p)==3 and all(math.isfinite(x) for x in p) for p in mesh["vertices"]))
                    self.assertEqual(len(mesh["faces"]),len(mesh["face_accent"]))
                    self.assertEqual(len(mesh["faces"]),len(mesh["face_armour"]))
                    edges=collections.Counter()
                    for face in mesh["faces"]:
                        self.assertGreaterEqual(len(set(face)),3)
                        self.assertTrue(all(0<=i<len(mesh["vertices"]) for i in face))
                        for a,b in zip(face,face[1:]+face[:1]):edges[tuple(sorted((a,b)))]+=1
                    self.assertTrue(all(n==2 for n in edges.values()),"closed authored components")
                    counts.append(PLAN.triangle_count(mesh))
                    self.assertLessEqual(counts[-1],record["lod_triangle_limits"][lod])
            self.assertGreater(counts[0],counts[1]);self.assertGreater(counts[1],counts[2])

    def test_style_difference_is_geometry_and_every_building_is_distinct(self):
        records=PLAN.asset_plan(all_hull_styles=True);self.assertTrue(records)
        hulls=collections.defaultdict(list);buildings=[]
        for record in records:
            mesh=PLAN.geometry(record,0)
            digest=PLAN.geometry_hash(mesh)
            self.assertEqual(digest,PLAN.geometry_hash(PLAN.geometry(record,0)))
            if record["kind"]=="hull":hulls[record["key"]].append(digest)
            elif record["kind"]=="building":buildings.append(digest)
        self.assertEqual(len(hulls),57)
        self.assertTrue(all(len(set(values))==3 for values in hulls.values()),"three authored geometries per hull")
        self.assertEqual(len(set(buildings)),147)

    def test_module_families_have_distinct_geometries_in_every_style(self):
        records=PLAN.asset_plan();self.assertTrue(records)
        for style in PLAN.STYLES:
            with self.subTest(style=style):
                modules=[r for r in records if r["kind"]=="module" and r["style"]==style]
                self.assertEqual(len({PLAN.geometry_hash(PLAN.geometry(r,0)) for r in modules}),15)

    def test_organic_manta_span_and_crystal_open_center_are_structural(self):
        records={r["style"]:r for r in PLAN.asset_plan(all_hull_styles=True) if r["kind"]=="hull" and r["key"]=="sh_festung"}
        def aspect(record):
            vertices=PLAN.geometry(record,0)["vertices"]
            lengths=[max(p[i] for p in vertices)-min(p[i] for p in vertices) for i in (0,1)]
            return lengths[1]/lengths[0]
        self.assertGreater(aspect(records["Organic"]),aspect(records["Industrial"])*1.6,"manta silhouette is broader than industrial keel")
        mesh=PLAN.geometry(records["Crystalline"],0)
        # Every surface triangle must leave a genuine open centre in the XY plane.
        def covers_origin(points):
            a,b,c=points
            signs=[a[0]*b[1]-a[1]*b[0],b[0]*c[1]-b[1]*c[0],c[0]*a[1]-c[1]*a[0]]
            area=(b[0]-a[0])*(c[1]-a[1])-(b[1]-a[1])*(c[0]-a[0])
            return abs(area)>1e-8 and (all(v>=-1e-8 for v in signs) or all(v<=1e-8 for v in signs))
        for face in mesh["faces"]:
            for i in range(1,len(face)-1):self.assertFalse(covers_origin([mesh["vertices"][k] for k in (face[0],face[i],face[i+1])]),"crystal cluster has no solid central deck")

    def test_mount_recipes_include_metres_and_explicit_core_transform(self):
        for record in PLAN.asset_plan():
            if record["kind"]!="hull":continue
            self.assertIn("hardpoints_m",record);self.assertIn("core_transform",record)
            self.assertEqual(len(record["hardpoints_m"]),record["hardpoint_capacity"])
            self.assertEqual(record["core_transform"]["rotation_euler_degrees"],[180,0,0])
            for point,compat in zip(record["hardpoints_m"],record["hardpoints_cm"]):
                self.assertEqual(point["slot"],compat["slot"])
                for metres,cm in zip(point["position_m"],compat["position"]):self.assertAlmostEqual(metres*100,cm,places=3)

    def test_organic_euler_pose_aligns_local_up_with_actual_surface_normal(self):
        tilted=0
        for record in PLAN.asset_plan():
            if record["kind"]!="hull" or record["style"]!="Organic":continue
            L,W,H=record["dimensions_m"]
            for point in record["hardpoints_m"]:
                x,y,_=point["position_m"];dx=L*.00001;dy=W*.00001
                gx=(PLAN.organic_surface(x+dx,y,L,W,H)-PLAN.organic_surface(x-dx,y,L,W,H))/(2*dx)
                gy=(PLAN.organic_surface(x,y+dy,L,W,H)-PLAN.organic_surface(x,y-dy,L,W,H))/(2*dy)
                length=math.sqrt(1+gx*gx+gy*gy);expected=(-gx/length,-gy/length,1/length)
                roll,pitch,_=[math.radians(a) for a in point["rotation_euler_degrees"]]
                actual=(math.sin(pitch)*math.cos(roll),-math.sin(roll),math.cos(pitch)*math.cos(roll))
                self.assertGreater(sum(a*b for a,b in zip(actual,expected)),.99999)
                tilted+=abs(roll)+abs(pitch)>.001
        self.assertGreater(tilted,0)

if __name__=="__main__":unittest.main()
