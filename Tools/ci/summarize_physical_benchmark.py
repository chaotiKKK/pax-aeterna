"""Validate three PhysicalHome1 runs; absolute metrics, no historical comparison."""
import argparse
import csv
import datetime
import hashlib
import json
import math
import os
import re
import runpy
import statistics
from pathlib import Path

SCENARIO="Pax.Campaign.PhysicalHome.v1"
TOOLS=Path(__file__).resolve().parent
UTILITIES=runpy.run_path(str(TOOLS/"summarize_quality.py"))
EXPECTED_SETTINGS=UTILITIES["EXPECTED_SETTINGS"]
percentile=UTILITIES["percentile"]
file_sha256=UTILITIES["file_sha256"]
RECIPE=TOOLS.parents[1]/"Docs/quality/PhysicalWorld1-rules.json"

def unique_fields(pairs):
    result={}
    for key,value in pairs:
        if key in result:raise ValueError("Duplicate JSON field: "+key)
        result[key]=value
    return result

def read_json(path):
    def invalid(value):raise ValueError("Nonfinite JSON value: "+value)
    return json.loads(path.read_text(encoding="utf-8-sig"),object_pairs_hook=unique_fields,parse_constant=invalid)

def number(data,key,minimum=0):
    value=data.get(key)
    if type(value) not in (int,float) or not math.isfinite(value) or value<minimum:
        raise ValueError("Invalid finite number: "+key)
    return value

def exact(data,key,expected):
    value=data.get(key)
    def typed_equal(actual,reference):
        if type(actual) is not type(reference):return False
        if type(reference) is list:return len(actual)==len(reference) and all(typed_equal(a,b) for a,b in zip(actual,reference))
        return actual==reference
    if not typed_equal(value,expected):raise ValueError("Physical fixture mismatch: "+key)

def process_evidence(stem, seconds, data):
    """Prefer historical UE logs; verify genuine Shipping runner fallback strictly."""
    log = stem.with_suffix(".log")
    if log.exists():
        return {"path":str(log),"sha256":file_sha256(log),"kind":"UnrealEngineLog","engineLog":True}
    proof = stem.with_suffix(".PSScriptRunner.log")
    try:
        raw = proof.read_bytes()
        def unique_fields(pairs):
            result = {}
            for key,value in pairs:
                if key in result: raise ValueError("Duplicate runner JSON field: "+key)
                result[key] = value
            return result
        record = json.loads(raw.decode("utf-8-sig"),object_pairs_hook=unique_fields)
        required = {"schema","kind","engineLog","callerScript","runnerPid","powershell","executable",
                    "executableSha256","arguments","startedUtc","finishedUtc","completed","exitCode","failure"}
        if not isinstance(record,dict) or not required <= record.keys():
            raise ValueError("Incomplete runner schema")
        if (type(record["schema"]) is not int or record["schema"] != 1 or record["kind"] != "PowerShellScriptRunner"
                or record["engineLog"] is not False or record["completed"] is not True
                or type(record["exitCode"]) is not int or record["exitCode"] != 0 or record["failure"] is not None
                or type(record["runnerPid"]) is not int or record["runnerPid"] <= 0):
            raise ValueError("Runner did not record an exact successful process completion")
        campaign = True
        caller = record["callerScript"]
        if (not isinstance(caller,str) or not Path(caller).is_absolute()
                or Path(caller).name.casefold() != ("benchmark_campaign.ps1" if campaign else "benchmark_quality.ps1")
                or not isinstance(record["powershell"],str) or not re.fullmatch(r"\d+(?:\.\d+){1,3}",record["powershell"])):
            raise ValueError("Runner identity is not a supported benchmark wrapper")
        executable = record["executable"]
        if not isinstance(executable,str) or not Path(executable).is_absolute():
            raise ValueError("Runner executable must be an absolute existing Shipping binary")
        executable = Path(executable).resolve(strict=True)
        if not executable.is_file() or executable.name.casefold() != "paxaeterna-win64-shipping.exe":
            raise ValueError("Runner fallback is reserved for the actual Shipping game binary")
        digest = record["executableSha256"]
        if not isinstance(digest,str) or not re.fullmatch(r"[0-9a-fA-F]{64}",digest) or file_sha256(executable) != digest.lower():
            raise ValueError("Runner executable SHA256 does not match the actual binary")
        def utc(value):
            if not isinstance(value,str): raise ValueError("Runner timestamps must be UTC strings")
            stamp = datetime.datetime.fromisoformat(value)
            if stamp.tzinfo is None or stamp.utcoffset() != datetime.timedelta(0):
                raise ValueError("Runner timestamp is not timezone-aware UTC")
            return stamp
        start, finish = utc(record["startedUtc"]),utc(record["finishedUtc"])
        if (finish <= start or (finish-start).total_seconds() < data["warmupSeconds"]+data["measuredSeconds"]-.5
                or finish > datetime.datetime.now(datetime.timezone.utc)+datetime.timedelta(seconds=5)):
            raise ValueError("Runner time window cannot contain the benchmark")
        for suffix in (".json",".csv",".png"):
            timestamp = stem.with_suffix(suffix).stat().st_mtime
            if not start.timestamp()-2 <= timestamp <= finish.timestamp()+2:
                raise ValueError("Benchmark artifact falls outside the recorded process window: "+suffix)
        arguments = record["arguments"]
        if type(arguments) is not list or not arguments or any(type(arg) is not str or not arg or "\0" in arg for arg in arguments):
            raise ValueError("Runner arguments must be a structured nonempty string array")
        expected_map = "/game/pax/maps/galaxy" if campaign else "/game/pax/demo/demoround"
        prefix = "paxcampaignbenchmark" if campaign else "paxbenchmark"
        value_keys = {"culture","resx","resy","abslog","execcmds",prefix+"warmup",prefix+"seconds",prefix+"output"}
        flag_keys = {"renderoffscreen","windowed","forceres","unattended","nosplash","nosound","nop4","nolivecoding",
                     "paxbenchmark","paxcampaignbenchmark","paxcampaignresearchhome","paxcampaignphysicalhome"}
        switches = {}
        for arg in arguments:
            if arg.casefold() == expected_map: continue
            # FParse accepts slash/bare/embedded Value keys too. This fallback is
            # the exact structured wrapper contract, so reject alternate token
            # forms rather than pretending Python's parser reproduces all of UE.
            if not arg.startswith("-"): raise ValueError("Unexpected runner token: "+arg)
            key,separator,value = arg[1:].partition("=")
            key = key.casefold()
            if key not in value_keys|flag_keys: raise ValueError("Unknown runner switch: "+key)
            if key in flag_keys and separator: raise ValueError("Runner flag unexpectedly carries a value: "+key)
            for protected in value_keys:
                matches = list(re.finditer(r"(?<![a-z0-9])"+re.escape(protected)+"=",arg,re.IGNORECASE))
                if any(match.start()!=1 or key!=protected for match in matches):
                    raise ValueError("Embedded Unreal value switch: "+protected)
            if key in switches: raise ValueError("Duplicate runner switch: "+key)
            switches[key] = value if separator else None
        expected_probe = "paxcampaignphysicalhome"
        probes = {"paxbenchmark","paxcampaignbenchmark","paxcampaignresearchhome","paxcampaignphysicalhome","paxlantest","paxruntimeassetaudit"}
        if probes.intersection(switches) != {expected_probe} or switches[expected_probe] is not None:
            raise ValueError("Conflicting or wrong benchmark scenario switches")
        if [arg.casefold() for arg in arguments if arg.casefold().startswith("/game/")] != [expected_map]:
            raise ValueError("Runner does not start the scenario's actual map")
        for key in ("renderoffscreen","windowed","forceres","unattended"):
            if key not in switches or switches[key] is not None: raise ValueError("Missing render-profile runner switch: "+key)
        if switches.get("resx") != "1920" or switches.get("resy") != "1080":
            raise ValueError("Runner viewport does not match the measured native profile")
        for key,expected in ((prefix+"warmup",10),(prefix+"seconds",seconds)):
            if switches.get(key) != str(expected): raise ValueError("Runner duration switch mismatch: "+key)
        if "execcmds" in switches and switches["execcmds"] != "t.IdleWhenNotForeground 0":
            raise ValueError("Unexpected wrapper console command")
        if "culture" in switches and switches["culture"] != "en":
            raise ValueError("Unexpected wrapper culture")
        for key,expected in ((prefix+"output",stem),("abslog",log)):
            value = switches.get(key)
            if (not isinstance(value,str) or not Path(value).is_absolute()
                    or os.path.normcase(str(Path(value).resolve())) != os.path.normcase(str(expected.resolve()))):
                raise ValueError("Runner output prefix does not belong to this run: "+key)
        return {"path":str(proof),"sha256":hashlib.sha256(raw).hexdigest(),"kind":"PowerShellScriptRunner","engineLog":False,
                "executable":str(executable),"executableSha256":digest.lower(),"startedUtc":record["startedUtc"],
                "finishedUtc":record["finishedUtc"],"exitCode":0}
    except (OSError,ValueError,TypeError) as error:
        raise ValueError(f"Invalid Shipping runner evidence for {stem}: {error}") from error


def read_group(directory,seconds=30):
    directory=Path(directory).resolve()
    if type(seconds) is not int or seconds not in (30,60):raise ValueError("Only 30/60-second runs are supported")
    model=file_sha256(RECIPE)
    runs=[];frames=[];evidence=[];processes=[]
    expected={"scenario":SCENARIO,"valid":True,"seed":42,"systems":32,"liveShips":4,
        "perEmpireShips":[2,2],"focusedSystemId":1,"focusedSystemShips":2,"selectedShips":2,
        "shipVisualAssemblies":4,"aiEnabled":[False,False],"autopauseSuppressedInMemory":True,
        "speed":1,"domainFormatVersion":4,"domainRulesVersion":2,"expandedCatalog":True,
        "physicalWorldVersion":1,"physicalWorldHash":model,"homePlanetCount":6,
        "homePlanetIds":[11,12,13,14,15,16],"homeColonyId":12,
        "astronomicalDaysPerSimSecondMillionths":10000,"projectionMode":"PhysicalScale",
        "viewContext":"System","visibleOwnShips":2,"visibleForeignShips":0,"decorativeAsteroids":True,
        "playerRacePreset":2,"playerRaceKey":"terran","physicalViewPreferenceOverriddenInMemory":True,
        "focusedCompletedBuildings":2,"renderedBuildings":[2,0,0],"cameraPitch":-35,"cameraYaw":0,
        "warmupSeconds":10,"requestedMeasureSeconds":seconds}
    for index in range(1,4):
        stem=directory/f"run-{index}";data=read_json(stem.with_suffix(".json"))
        if type(data) is not dict:raise ValueError("Run must be a JSON object")
        # Native printf stores warmup/request as floating JSON numbers; all fixture IDs remain strict integers.
        for key,value in expected.items():
            if key in ("warmupSeconds","requestedMeasureSeconds"):
                if number(data,key)!=value:raise ValueError("Measurement protocol mismatch: "+key)
            else:exact(data,key,value)
        catalog=data.get("catalogHash")
        if not isinstance(catalog,str) or not re.fullmatch(r"[0-9a-f]{64}",catalog):raise ValueError("Missing research catalogue identity")
        total=data.get("totalPlanets")
        if type(total) is not int or not 128<=total<=256:raise ValueError("Invalid physical planet count")
        profile=data.get("profile",{})
        if profile.get("viewportWidth")!=1920 or profile.get("viewportHeight")!=1080 or any(profile.get("settings",{}).get(k)!=v for k,v in EXPECTED_SETTINGS.items()):
            raise ValueError("Expected Epic/native1080/noVsync/noCap profile")
        holo=data.get("hologram",{})
        for key,value in {"asteroids":72,"planetPins":6,"shipPins":2,"gasRings":2}.items():exact(holo,key,value)
        if type(holo.get("gridLines")) is not int or not 50<=holo["gridLines"]<=180:raise ValueError("Invalid hologram grid")
        if number(data,"worldUnitsPerAU",1)!=100000:raise ValueError("Strict projection must use100000 world units/AU")
        number(data,"navigationUnitsPerAU",1)
        radius=number(data,"systemViewRadiusCm",1);distance=number(data,"cameraDistanceCm",1)
        reference=number(data,"cameraFramingReferenceCm",1);maximum=number(data,"cameraMaximumDistanceCm",1)
        if distance<=150000 or abs(distance-reference)>1 or not math.isclose(reference,2.4*radius,rel_tol=0,abs_tol=1) or maximum<max(150000,8*radius)-1:
            raise ValueError("Dynamic physical camera framing/bounds mismatch")
        for key in ("cameraLocation","cameraFocus"):
            vector=data.get(key)
            if type(vector) is not list or len(vector)!=3 or any(type(v) not in(int,float) or not math.isfinite(v) for v in vector):raise ValueError("Invalid camera vector")
        relative=[a-b for a,b in zip(data["cameraLocation"],data["cameraFocus"])]
        if not math.isclose(math.sqrt(sum(v*v for v in relative)),distance,rel_tol=0,abs_tol=1):raise ValueError("Actual camera location does not match recorded distance")
        pose=[math.cos(math.radians(35))*distance,0,math.sin(math.radians(35))*distance]
        if any(not math.isclose(a,b,rel_tol=0,abs_tol=1) for a,b in zip(relative,pose)):raise ValueError("Actual camera pose differs from the declared35-degree view")
        if number(data,"cameraFovDegrees",1)!=90:raise ValueError("Expected90-degree camera FOV")
        for key in ("fixtureTick","measurementStartTick","finalTick"):
            if type(data.get(key)) is not int or data[key]<0:raise ValueError("Invalid fixed clock: "+key)
        # Native Tick samples the first engine frame at/after each wall-clock
        # boundary; the fixed .25s campaign clock can cross one tick during
        # that frame. Actual Editor80/121/241 and Shipping80/120/240 timelines
        # demonstrate this quantization. Keep each interval bounded separately.
        if (abs(data["measurementStartTick"]-data["fixtureTick"]-40)>1
                or abs(data["finalTick"]-data["measurementStartTick"]-seconds*4)>1):
            raise ValueError("Simulation clock differs by more than one boundary tick")
        for key in ("fixtureStateHash","finalStateHash"):
            if not isinstance(data.get(key),str) or not re.fullmatch(r"[0-9]{1,20}",data[key]):raise ValueError("Invalid state identity")
        elapsed=number(data,"measuredSeconds",1)
        if not seconds-.5<=elapsed<=seconds+.5:raise ValueError("Incomplete measurement window")
        with stem.with_suffix(".csv").open(encoding="utf-8-sig",newline="") as stream:
            reader=csv.DictReader(stream)
            if reader.fieldnames!=["FrameMs","GameThreadMs","RenderThreadMs","GPUFrameMs"]:raise ValueError("Wrong timing CSV schema")
            samples=list(reader)
        if type(data.get("samples")) is not int or len(samples)!=data["samples"] or len(samples)<10:raise ValueError("Sample count mismatch")
        columns={name:[float(row[name]) for row in samples] for name in ("FrameMs","GameThreadMs","RenderThreadMs","GPUFrameMs")}
        for key,values in columns.items():
            if any(not math.isfinite(v) or v<0 or(key!="GPUFrameMs" and v==0) for v in values):raise ValueError("Invalid timing samples: "+key)
        gpu=[v for v in columns["GPUFrameMs"] if v>0]
        if type(data.get("gpuValidSamples")) is not int or len(gpu)!=data["gpuValidSamples"] or not gpu:raise ValueError("GPU sample count mismatch")
        total_ms=sum(columns["FrameMs"])
        recalculated={"measuredSeconds":total_ms/1000,"meanFps":len(samples)*1000/total_ms,
            "frameP50Ms":percentile(columns["FrameMs"],.5),"frameP95Ms":percentile(columns["FrameMs"],.95),
            "frameP99Ms":percentile(columns["FrameMs"],.99),"gameP95Ms":percentile(columns["GameThreadMs"],.95),
            "renderP95Ms":percentile(columns["RenderThreadMs"],.95),"gpuP95Ms":percentile(gpu,.95)}
        for key,value in recalculated.items():
            if not math.isclose(number(data,key),value,rel_tol=0,abs_tol=.001):raise ValueError("JSON/CSV arithmetic mismatch: "+key)
        number(data,"processUsedMiB",1)
        for suffix in (".json",".csv",".png"):
            path=stem.with_suffix(suffix)
            if not path.is_file() or path.stat().st_size==0:raise ValueError("Missing evidence: "+str(path))
            evidence.append({"path":str(path),"sha256":file_sha256(path)})
        proof=process_evidence(stem,seconds,data);processes.append(proof);evidence.append(proof)
        frames.extend(columns["FrameMs"]);runs.append(data)
    invariant=("profile","cameraLocation","cameraFocus","cameraFovDegrees","cameraDistanceCm","cameraFramingReferenceCm", "cameraMaximumDistanceCm",
        "systemViewRadiusCm","navigationUnitsPerAU","fixtureTick","fixtureStateHash","physicalWorldHash","catalogHash","totalPlanets","homePlanetIds","hologram")
    for run in runs[1:]:
        if any(run[k]!=runs[0][k] for k in invariant):raise ValueError("Different physical fixture/profile within group")
    if len({p["kind"] for p in processes})!=1:raise ValueError("Mixed process evidence kinds")
    if processes[0]["kind"]=="PowerShellScriptRunner" and len({(os.path.normcase(p["executable"]),p["executableSha256"]) for p in processes})!=1:
        raise ValueError("Different actual Shipping binary identities")
    return {"scenario":SCENARIO,"baseline":None,"improvementClaim":False,
        "boundary":"Absolute offscreen physical-home engine frame intervals; asynchronous CPU/GPU samples, not display presentation latency. Four logical ships, two visible local ships, six physical home planets, two starter buildings; not a64-ship scenario.",
        "clockBoundary":"Fixed .25-second campaign ticks sampled at engine-frame wall-clock boundaries; each warmup/measurement interval permits at most one tick of quantization. Preparation fixture hashes must match; final ticks/hashes are retained per run, not asserted equal.",
        "profile":runs[0]["profile"],"runs":runs,"totalSamples":len(frames),
        "pooledFrameP50Ms":percentile(frames,.5),"pooledFrameP95Ms":percentile(frames,.95),"pooledFrameP99Ms":percentile(frames,.99),
        "medianMeanFps":statistics.median(r["meanFps"] for r in runs),
        "medianGameP95Ms":statistics.median(r["gameP95Ms"] for r in runs),"medianRenderP95Ms":statistics.median(r["renderP95Ms"] for r in runs),
        "medianGpuP95Ms":statistics.median(r["gpuP95Ms"] for r in runs),"allRunsMeetFrameP95_60fps":all(r["frameP95Ms"]<=1000/60 for r in runs),
        "physicalRecipe":{"path":str(RECIPE),"sha256":model},"validatorSha256":file_sha256(Path(__file__).resolve()),
        "timingUtilitySha256":file_sha256(TOOLS/"summarize_quality.py"),"processEvidence":processes,"evidence":evidence}

def main():
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument("directory",type=Path);parser.add_argument("output",type=Path)
    parser.add_argument("--seconds",type=int,choices=(30,60),default=30);args=parser.parse_args()
    result=read_group(args.directory,args.seconds);args.output.parent.mkdir(parents=True,exist_ok=True)
    args.output.write_text(json.dumps(result,indent=2,ensure_ascii=False,allow_nan=False)+"\n",encoding="utf-8")
    print(json.dumps({k:v for k,v in result.items() if k.startswith(("median","pooled","allRuns","totalSamples"))},indent=2))

if __name__=="__main__":main()
