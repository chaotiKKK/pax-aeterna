"""Validate and compare three recorded benchmark runs and retain evidence hashes."""
import argparse
import csv
import datetime
import hashlib
import json
import math
import os
import re
import statistics
from pathlib import Path


EXPECTED_SETTINGS = {
    **{f"sg.{name}Quality": "3" for name in (
        "ViewDistance", "AntiAliasing", "Shadow", "GlobalIllumination", "Reflection",
        "PostProcess", "Texture", "Effects", "Foliage", "Shading")},
    "r.AntiAliasingMethod": "4", "r.Nanite": "1", "r.ScreenPercentage": "100",
    "r.SecondaryScreenPercentage.GameViewport": "100", "r.DynamicRes.OperationMode": "0",
    "r.VSync": "0", "t.MaxFPS": "0",
}
CAMPAIGN_CONTRACTS = {
    "Pax.Campaign.System64.v1": (64,32,2),
    "Pax.Campaign.System64.v2": (64,32,3),
    "Pax.Campaign.ResearchHome.v1": (4,2,3),
}


def percentile(values, fraction):
    ordered = sorted(values)
    return ordered[math.ceil((len(ordered) - 1) * fraction)]


def file_sha256(path):
    digest = hashlib.sha256()
    with path.open("rb") as stream:
        for block in iter(lambda: stream.read(1024 * 1024), b""):
            digest.update(block)
    return digest.hexdigest()


def process_evidence(stem, scenario, seconds, data):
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
        campaign = scenario in CAMPAIGN_CONTRACTS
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
                     "paxbenchmark","paxcampaignbenchmark","paxcampaignresearchhome"}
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
        expected_probe = ("paxcampaignresearchhome" if scenario == "Pax.Campaign.ResearchHome.v1"
                          else "paxcampaignbenchmark" if campaign else "paxbenchmark")
        probes = {"paxbenchmark","paxcampaignbenchmark","paxcampaignresearchhome","paxlantest","paxruntimeassetaudit"}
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


def read_group(directory, scenario="Pax.Demo.FixedBattle.v2", seconds=60):
    if scenario not in CAMPAIGN_CONTRACTS and scenario != "Pax.Demo.FixedBattle.v2":
        raise ValueError("Unknown benchmark contract: "+scenario)
    campaign = scenario in CAMPAIGN_CONTRACTS
    runs = []
    frames = []
    evidence = []
    process_records = []
    for index in range(1, 4):
        stem = directory / f"run-{index}"
        data = json.loads(stem.with_suffix(".json").read_text(encoding="utf-8-sig"))
        if data["scenario"] != scenario:
            raise ValueError(f"Wrong scenario: {stem}")
        if (data["warmupSeconds"] != 10 or not math.isfinite(data["measuredSeconds"])
                or not seconds - 0.5 <= data["measuredSeconds"] <= seconds + 0.5):
            raise ValueError(f"Incomplete measurement: {stem}")
        # Historical legacy-v2 records have no request field; campaign records must.
        if ((campaign or "requestedMeasureSeconds" in data)
                and data.get("requestedMeasureSeconds") != seconds):
            raise ValueError(f"Wrong requested measurement duration: {stem}")
        profile = data.get("profile", {})
        if profile.get("viewportWidth") != 1920 or profile.get("viewportHeight") != 1080:
            raise ValueError(f"Expected 1920x1080 viewport: {stem}")
        settings = profile.get("settings", {})
        if any(settings.get(name) != value for name, value in EXPECTED_SETTINGS.items()):
            raise ValueError(f"Expected Epic/native/no-vsync/no-cap render profile: {stem}")
        if campaign:
            ships,focused,version=CAMPAIGN_CONTRACTS[scenario]
            if (not data.get("valid") or data.get("liveShips")!=ships or data.get("focusedSystemShips")!=focused
                    or data.get("shipVisualAssemblies")!=ships or data.get("selectedShips")!=focused or data.get("domainFormatVersion")!=version):
                raise ValueError(f"Campaign fixture drift: {stem}")
            if scenario=="Pax.Campaign.ResearchHome.v1":
                catalog=data.get("catalogHash","")
                if not data.get("expandedCatalog") or len(catalog)!=64 or any(c not in "0123456789abcdef" for c in catalog):
                    raise ValueError(f"Expanded catalogue identity missing: {stem}")
                if data.get("focusedCompletedBuildings")!=2 or data.get("renderedBuildings")!=[2,0,0]:
                    raise ValueError(f"Expanded home construction is not actually rendered: {stem}")
                if data.get("cameraPitch")!=-35:
                    raise ValueError(f"Expanded home perspective must be 35 degrees: {stem}")
                hologram=data.get("hologram")
                required_counts={"asteroids":72,"planetPins":3,"shipPins":2,"gasRings":1}
                if (not isinstance(hologram,dict)
                        or type(hologram.get("gridLines")) is not int
                        or not 50<=hologram["gridLines"]<=180
                        or any(type(hologram.get(key)) is not int or hologram[key]!=value
                               for key,value in required_counts.items())):
                    raise ValueError(f"Expanded home hologram is not actually rendered: {stem}")
        if campaign:
            # The domain advances at four ticks per second during warmup and measurement.
            expected_start = data["fixtureTick"] + data["warmupSeconds"] * 4
            expected_final = expected_start + seconds * 4
            if data.get("measurementStartTick") != expected_start or data.get("finalTick") != expected_final:
                raise ValueError(f"Campaign simulation did not advance through the expected window: {stem}")
        with stem.with_suffix(".csv").open(encoding="utf-8-sig", newline="") as stream:
            samples = list(csv.DictReader(stream))
        if len(samples) != data["samples"] or data["gpuValidSamples"] < 1:
            raise ValueError(f"Invalid sample count: {stem}")
        columns = {name: [float(sample[name]) for sample in samples]
                   for name in ("FrameMs", "GameThreadMs", "RenderThreadMs", "GPUFrameMs")}
        for name, values in columns.items():
            if not all(math.isfinite(value) and value >= 0 for value in values):
                raise ValueError(f"Invalid {name} samples: {stem}")
        if not all(value > 0 for value in columns["FrameMs"]):
            raise ValueError(f"Nonpositive frame interval: {stem}")
        gpu = [value for value in columns["GPUFrameMs"] if value > 0]
        if len(gpu) != data["gpuValidSamples"]:
            raise ValueError(f"GPU count does not match CSV: {stem}")
        total_ms = sum(columns["FrameMs"])
        recomputed = {
            "measuredSeconds": total_ms / 1000,
            "meanFps": len(samples) * 1000 / total_ms,
            "frameP50Ms": percentile(columns["FrameMs"], 0.5),
            "frameP95Ms": percentile(columns["FrameMs"], 0.95),
            "frameP99Ms": percentile(columns["FrameMs"], 0.99),
            "gameP95Ms": percentile(columns["GameThreadMs"], 0.95),
            "renderP95Ms": percentile(columns["RenderThreadMs"], 0.95),
            "gpuP95Ms": percentile(gpu, 0.95),
        }
        for key, value in recomputed.items():
            if not math.isfinite(data[key]) or not math.isclose(data[key], value, rel_tol=0, abs_tol=0.001):
                raise ValueError(f"JSON/CSV {key} mismatch: {stem}")
        frames.extend(columns["FrameMs"])
        runs.append(data)
        for suffix in (".json", ".csv", ".png"):
            path = stem.with_suffix(suffix)
            evidence.append({"path": str(path), "sha256": hashlib.sha256(path.read_bytes()).hexdigest()})
        process = process_evidence(stem,scenario,seconds,data)
        process_records.append(process)
        evidence.append(process)
    if any(record["kind"] != process_records[0]["kind"] for record in process_records):
        raise ValueError("Mixed engine-log and Shipping-runner evidence within one group")
    if process_records[0]["kind"] == "PowerShellScriptRunner":
        identities = {(os.path.normcase(record["executable"]),record["executableSha256"]) for record in process_records}
        if len(identities) != 1: raise ValueError("Different actual Shipping executable identities within the group")
    profile = runs[0]["profile"]
    fixture_keys = ("fixtureTick", "fixtureStateHash", "liveShips", "focusedSystemShips", "selectedShips",
                    "shipVisualAssemblies", "domainFormatVersion") if campaign else ()
    if scenario=="Pax.Campaign.ResearchHome.v1":fixture_keys+=("catalogHash","expandedCatalog","cameraPitch","hologram")
    for run in runs:
        for key in ("profile", "cameraLocation", "cameraFocus", "cameraFovDegrees") + fixture_keys:
            if run[key] != runs[0][key]:
                raise ValueError(f"Different {key} within {directory}")
    return {
        "profile": profile,
        "cameraLocation": runs[0]["cameraLocation"],
        "cameraFocus": runs[0]["cameraFocus"],
        "cameraFovDegrees": runs[0]["cameraFovDegrees"],
        "runs": runs,
        "totalSamples": len(frames),
        "pooledFrameP50Ms": percentile(frames, 0.5),
        "pooledFrameP95Ms": percentile(frames, 0.95),
        "pooledFrameP99Ms": percentile(frames, 0.99),
        "medianMeanFps": statistics.median(run["meanFps"] for run in runs),
        "medianGameP95Ms": statistics.median(run["gameP95Ms"] for run in runs),
        "medianRenderP95Ms": statistics.median(run["renderP95Ms"] for run in runs),
        "medianGpuP95Ms": statistics.median(run["gpuP95Ms"] for run in runs),
        "medianProcessUsedMiB": statistics.median(run["processUsedMiB"] for run in runs),
        "allRunsMeetFrameP95_60fps": all(run["frameP95Ms"] <= 1000 / 60 for run in runs),
        "evidence": evidence,
    }


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("baseline", type=Path)
    parser.add_argument("candidate", type=Path)
    parser.add_argument("output", type=Path)
    parser.add_argument("--scenario", choices=("Pax.Demo.FixedBattle.v2",*CAMPAIGN_CONTRACTS), default="Pax.Demo.FixedBattle.v2")
    parser.add_argument("--seconds", type=int, choices=(30, 60), default=60)
    args = parser.parse_args()
    baseline, candidate = read_group(args.baseline, args.scenario, args.seconds), read_group(args.candidate, args.scenario, args.seconds)
    for key in ("profile", "cameraLocation", "cameraFocus", "cameraFovDegrees"):
        if baseline[key] != candidate[key]:
            raise ValueError(f"Baseline/candidate {key} differs; do not report an improvement")
    if args.scenario in CAMPAIGN_CONTRACTS:
        for key in ("fixtureTick", "fixtureStateHash", "liveShips", "focusedSystemShips", "selectedShips", "shipVisualAssemblies", "domainFormatVersion"):
            if baseline["runs"][0][key] != candidate["runs"][0][key]:
                raise ValueError(f"Baseline/candidate campaign {key} differs")
        if args.scenario=="Pax.Campaign.ResearchHome.v1":
            for key in ("catalogHash","cameraPitch","hologram"):
                if baseline["runs"][0][key]!=candidate["runs"][0][key]:
                    raise ValueError(f"Baseline/candidate research home {key} differs")
    result = {
        "scenario": args.scenario,
        "comparisonValid": True,
        "boundary": "Offscreen engine frame intervals and asynchronous CPU/GPU timings; not display presentation latency.",
        "baseline": baseline,
        "candidate": candidate,
        "medianMeanFpsChangePercent": (candidate["medianMeanFps"] / baseline["medianMeanFps"] - 1) * 100,
        "pooledFrameP95ChangePercent": (candidate["pooledFrameP95Ms"] / baseline["pooledFrameP95Ms"] - 1) * 100,
    }
    args.output.parent.mkdir(parents=True, exist_ok=True)
    args.output.write_text(json.dumps(result, indent=2, ensure_ascii=False) + "\n", encoding="utf-8")
    print(json.dumps({key: value for key, value in result.items() if key not in ("baseline", "candidate")}, indent=2))
    for name, group in (("baseline", baseline), ("candidate", candidate)):
        print(name, {key: value for key, value in group.items() if key.startswith(("median", "pooled", "allRuns", "totalSamples"))})


if __name__ == "__main__":
    main()
