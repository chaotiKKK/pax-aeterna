"""Physical-world evidence gates; fixture data are never represented as engine runs."""
import datetime
import hashlib
import json
import math
import os
from pathlib import Path
import runpy
import unittest
import test_summarize_quality as previous

SCRIPT=Path(__file__).parents[1]/"ci/summarize_physical_benchmark.py"
read_group=runpy.run_path(str(SCRIPT))["read_group"]
SCENARIO="Pax.Campaign.PhysicalHome.v1"
MODEL="c32999e4d802f2608effe4fca267df5234638e1fdf718c998ef29ac87e90127c"

class PhysicalBenchmarkTests(unittest.TestCase):
    setUp=previous.BenchmarkGateTests.setUp
    def write(self,shipping=False):
        def physical(data):
            data.update(liveShips=4,focusedSystemShips=2,selectedShips=2,shipVisualAssemblies=4,
                domainFormatVersion=4,domainRulesVersion=2,expandedCatalog=True,catalogHash="f"*64,
                physicalWorldVersion=1,physicalWorldHash=MODEL,totalPlanets=192,homePlanetCount=6,
                homePlanetIds=[11,12,13,14,15,16],homeColonyId=12,astronomicalDaysPerSimSecondMillionths=10000,
                projectionMode="PhysicalScale",viewContext="System",worldUnitsPerAU=100000,
                navigationUnitsPerAU=1600,systemViewRadiusCm=700000,cameraDistanceCm=1680000,
                cameraFramingReferenceCm=1680000,cameraMaximumDistanceCm=5600000,
                cameraLocation=[math.cos(math.radians(35))*1680000,0,math.sin(math.radians(35))*1680000],
                fixtureTick=80,measurementStartTick=120,finalTick=240,fixtureStateHash="12345",finalStateHash="67890",cameraYaw=0,
                visibleOwnShips=2,visibleForeignShips=0,decorativeAsteroids=True,
                playerRacePreset=2,playerRaceKey="terran",physicalViewPreferenceOverriddenInMemory=True,
                hologram=dict(gridLines=62,asteroids=72,planetPins=6,shipPins=2,gasRings=2),
                cameraPitch=-35,seed=42,systems=32,speed=1,aiEnabled=[False,False],
                autopauseSuppressedInMemory=True,perEmpireShips=[2,2],focusedSystemId=1,
                focusedCompletedBuildings=2,renderedBuildings=[2,0,0])
        previous.BenchmarkGateTests.write_group(self,scenario=SCENARIO,edit=physical)
        if not shipping:return
        executable=self.directory/"Windows/PaxAeterna/Binaries/Win64/PaxAeterna-Win64-Shipping.exe"
        executable.parent.mkdir(parents=True,exist_ok=True);executable.write_bytes(b"MZ physical test fixture; not executed")
        now=datetime.datetime.now(datetime.timezone.utc);finish=now+datetime.timedelta(seconds=1);start=now-datetime.timedelta(seconds=45)
        for index in range(1,4):
            stem=self.directory/f"run-{index}";stem.with_suffix(".log").unlink()
            record=dict(schema=1,kind="PowerShellScriptRunner",engineLog=False,completed=True,exitCode=0,failure=None,
                runnerPid=100,powershell="7.6.9",callerScript=str(SCRIPT.with_name("benchmark_campaign.ps1")),
                executable=str(executable),executableSha256=hashlib.sha256(executable.read_bytes()).hexdigest(),
                startedUtc=start.isoformat(),finishedUtc=finish.isoformat(),arguments=["/Game/Pax/Maps/Galaxy",
                "-RenderOffscreen","-windowed","-ForceRes","-ResX=1920","-ResY=1080","-unattended",
                "-PaxCampaignPhysicalHome","-PaxCampaignBenchmarkWarmup=10","-PaxCampaignBenchmarkSeconds=30",
                f"-PaxCampaignBenchmarkOutput={stem}",f"-abslog={stem}.log"])
            stem.with_suffix(".PSScriptRunner.log").write_text(json.dumps(record),encoding="utf8")
    def mutate(self,key,value,index=2):
        p=self.directory/f"run-{index}.json";d=json.loads(p.read_text());d[key]=value;p.write_text(json.dumps(d))
    def proof(self,edit,index=2):
        p=self.directory/f"run-{index}.PSScriptRunner.log";d=json.loads(p.read_text());edit(d);p.write_text(json.dumps(d))
    def reject(self):
        with self.assertRaises((ValueError,FileNotFoundError)):read_group(self.directory,30)
    def test_accepts_valid_editor_and_shipping_and_reports_absolute_metrics(self):
        for shipping in (False,True):
            self.write(shipping);result=read_group(self.directory,30)
            self.assertEqual(result["totalSamples"],90);self.assertEqual(result["medianMeanFps"],1)
            self.assertFalse(result["allRunsMeetFrameP95_60fps"])
            self.assertEqual(result["runs"][0]["homePlanetIds"],[11,12,13,14,15,16])
            self.assertTrue(all(x["engineLog"] is not shipping for x in result["processEvidence"]))
    def test_rejects_legacy_world_false_types_and_fixture_drift(self):
        for key,value in (("scenario","Pax.Campaign.ResearchHome.v1"),("domainFormatVersion",3),
            ("domainRulesVersion",1),("physicalWorldVersion",0),("physicalWorldVersion",True),
            ("physicalWorldHash","f"*64),("homePlanetCount",3),("homePlanetIds",[11,12,13]),
            ("homeColonyId",11),("totalPlanets",96),("visibleForeignShips",2),("shipVisualAssemblies",2),
            ("projectionMode","TacticalOverview"),("viewContext","Galaxy"),("worldUnitsPerAU",1000),
            ("astronomicalDaysPerSimSecondMillionths",1000000),("focusedCompletedBuildings",0),
            ("renderedBuildings",[0,0,0]),("aiEnabled",[False,True]),("speed",4)):
            with self.subTest(key=key,value=value):self.write();self.mutate(key,value);self.reject()
    def test_rejects_hologram_and_dynamic_camera_mismatches(self):
        for key,value in (("hologram",dict(gridLines=62,asteroids=72,planetPins=3,shipPins=2,gasRings=1)),
            ("cameraDistanceCm",12500),("cameraFramingReferenceCm",12000),("cameraMaximumDistanceCm",150000),
            ("systemViewRadiusCm",float("nan")),("cameraPitch",-55)):
            self.write();self.mutate(key,value);self.reject()
    def test_rejects_profile_tick_math_and_nonfinite_csv(self):
        for key,value in (("finalTick",9999),("fixtureStateHash","different"),("gpuValidSamples",0),
                          ("measuredSeconds",60),("meanFps",2),("frameP95Ms",float("inf"))):
            self.write();self.mutate(key,value);self.reject()
        self.write();p=self.directory/"run-2.csv";p.write_text(p.read_text().replace("1000.0","nan"));self.reject()
        self.write();d=json.loads((self.directory/"run-2.json").read_text());d["profile"]["settings"]["r.ScreenPercentage"]="50";(self.directory/"run-2.json").write_text(json.dumps(d));self.reject()
    def test_accepts_observed_editor_frame_quantization_and_distinct_end_states(self):
        # Actual physical-editor-smoke-v1/run-1.json: fixture80/start121/end241.
        # Shipping has independently observed80/120/240. The native ticker
        # samples the first frame beyond each wall-clock boundary.
        self.write()
        self.mutate("measurementStartTick",121)
        self.mutate("finalTick",241)
        self.mutate("finalStateHash","67891")
        result=read_group(self.directory,30)
        self.assertEqual(result["runs"][1]["measurementStartTick"],121)
        self.assertEqual(result["runs"][1]["finalTick"],241)
        self.assertEqual(result["runs"][1]["finalStateHash"],"67891")
        self.assertEqual(result["runs"][1]["fixtureStateHash"],result["runs"][0]["fixtureStateHash"])
    def test_accepts_only_one_tick_at_each_native_clock_boundary(self):
        for warmup_delta in (-1,0,1):
            for measure_delta in (-1,0,1):
                with self.subTest(warmup_delta=warmup_delta,measure_delta=measure_delta):
                    self.write()
                    start=120+warmup_delta
                    self.mutate("measurementStartTick",start)
                    self.mutate("finalTick",start+120+measure_delta)
                    self.mutate("finalStateHash",str(67890+warmup_delta+measure_delta))
                    read_group(self.directory,30)
        for start,finish in ((118,238),(122,242),(120,238),(120,242)):
            with self.subTest(start=start,finish=finish):
                self.write();self.mutate("measurementStartTick",start);self.mutate("finalTick",finish);self.reject()
    def test_still_rejects_changed_preparation_fixture_hash_or_tick(self):
        for key,value in (("fixtureStateHash","12346"),("fixtureTick",81)):
            self.write();self.mutate(key,value);self.reject()
    def test_rejects_runner_wrong_status_binary_window_and_output(self):
        for edit in (lambda r:r.update(schema=True),lambda r:r.update(engineLog=True),lambda r:r.update(exitCode=False),
            lambda r:r.update(completed=False),lambda r:r.update(executableSha256="0"*64),
            lambda r:r.update(startedUtc=r["finishedUtc"]),
            lambda r:r["arguments"].__setitem__(-2,"-PaxCampaignBenchmarkOutput="+str(self.directory/"run-1"))):
            self.write(True);self.proof(edit);self.reject()
    def test_rejects_unreal_parser_aliases_embedded_values_and_extra_probes(self):
        for token in ("-PaxCampaignResearchHome","/PaxBenchmark","PaxCampaignBenchmarkSeconds=60",
            "--PaxCampaignBenchmarkSeconds=60","-unknown=PaxCampaignBenchmarkSeconds=60",
            "-ExecCmds=PaxCampaignBenchmarkSeconds=60","-paxcampaignbenchmarkseconds=30"):
            self.write(True);self.proof(lambda r:r["arguments"].insert(0,token));self.reject()
        for old,new in (("-PaxCampaignBenchmarkSeconds=30","-PaxCampaignBenchmarkSeconds=3_0"),
                        ("-PaxCampaignBenchmarkWarmup=10","-PaxCampaignBenchmarkWarmup=1_0")):
            self.write(True);self.proof(lambda r:r["arguments"].__setitem__(r["arguments"].index(old),new));self.reject()
    def test_rejects_mixed_proofs_and_changed_binary(self):
        self.write(True);(self.directory/"run-2.log").write_text("actual different log evidence");self.reject()
        self.write(True);p=json.loads((self.directory/"run-1.PSScriptRunner.log").read_text())["executable"];Path(p).write_bytes(b"changed");self.reject()

if __name__=="__main__":unittest.main()
