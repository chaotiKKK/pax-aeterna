"""Validate fresh 0.5.0 Shipping benchmark CSV/native/runner evidence, without a baseline."""
import argparse
import csv
import datetime
import json
import math
from pathlib import Path
import re
import runpy
import statistics
import struct


TOOLS = Path(__file__).resolve().parent
UTILITIES = runpy.run_path(str(TOOLS / "summarize_quality.py"))
EXPECTED_SETTINGS = UTILITIES["EXPECTED_SETTINGS"]
percentile = UTILITIES["percentile"]
file_sha256 = UTILITIES["file_sha256"]
PHYSICAL = "Pax.Campaign.PhysicalHome.v2"
SYSTEM = "Pax.Campaign.System64.v2"
FRAME_TARGET = 1000 / 60
PROTOCOL = {"runs": 3, "warmupSeconds": 10, "measurementSeconds": 30,
            "frameP95TargetMs": FRAME_TARGET}
SUFFIXES = (".json", ".csv", ".png", ".PSScriptRunner.log")
RECIPE = TOOLS.parents[1] / "Docs/quality/PhysicalWorld1-rules.json"
METRICS = ("totalSamples", "pooledFrameP50Ms", "pooledFrameP95Ms", "pooledFrameP99Ms",
           "medianMeanFps", "medianGameP95Ms", "medianRenderP95Ms", "medianGpuP95Ms",
           "medianProcessUsedMiB", "allRunsMeetFrameP95_60fps")


def require(condition, message):
    if not condition:
        raise ValueError(message)


def read_json(path):
    def unique(pairs):
        result = {}
        for key, value in pairs:
            require(key not in result, "Duplicate JSON field: " + key)
            result[key] = value
        return result

    def invalid(value):
        raise ValueError("Nonfinite JSON value: " + value)

    data = json.loads(path.read_text(encoding="utf-8-sig"), object_pairs_hook=unique,
                      parse_constant=invalid)
    require(type(data) is dict, "Expected a JSON object: " + str(path))
    return data


def exact(data, key, expected):
    def same(actual, reference):
        if type(actual) is not type(reference):
            return False
        if type(reference) is list:
            return len(actual) == len(reference) and all(same(a, b) for a, b in zip(actual, reference))
        if type(reference) is dict:
            return actual.keys() == reference.keys() and all(same(actual[k], v) for k, v in reference.items())
        return actual == reference
    require(same(data.get(key), expected), "Native fixture mismatch: " + key)


def number(data, key, minimum=0):
    value = data.get(key)
    require(type(value) in (int, float) and math.isfinite(value) and value >= minimum,
            "Invalid finite number: " + key)
    return value


def absolute_path(value):
    require(type(value) is str and Path(value).is_absolute(), "Expected an absolute path")
    return Path(value).resolve()


def validate_runner(stem, data, scenario, identity):
    path = stem.with_suffix(".PSScriptRunner.log")
    record = read_json(path)
    for key, value in {"schema": 1, "kind": "PowerShellScriptRunner", "engineLog": False,
                       "completed": True, "exitCode": 0, "failure": None}.items():
        exact(record, key, value)
        require(key in record, "Runner field missing: " + key)
    require(type(record.get("runnerPid")) is int and record["runnerPid"] > 0,
            "Runner identity lacks an actual process ID")
    require(absolute_path(record.get("callerScript")).name.casefold() == "benchmark_campaign.ps1"
            and type(record.get("powershell")) is str
            and re.fullmatch(r"\d+(?:\.\d+){1,3}", record["powershell"]),
            "Runner is not the campaign benchmark wrapper")
    require(absolute_path(record.get("executable")) == Path(identity["executable"])
            and record.get("executableSha256") == identity["sha256"],
            "Runner executable/SHA256 differs from the requested Shipping candidate")
    require(record.get("timedOut", False) is False and not record.get("forcedCleanup")
            and not record.get("cleanupFailure"), "Runner timed out or required cleanup")

    def utc(value):
        require(type(value) is str, "Runner timestamps must be UTC strings")
        stamp = datetime.datetime.fromisoformat(value)
        require(stamp.tzinfo is not None and stamp.utcoffset() == datetime.timedelta(0),
                "Runner timestamp is not timezone-aware UTC")
        return stamp

    start, finish = utc(record.get("startedUtc")), utc(record.get("finishedUtc"))
    require(finish > start and (finish - start).total_seconds() >= 10 + data["measuredSeconds"] - .5
            and finish <= datetime.datetime.now(datetime.timezone.utc) + datetime.timedelta(seconds=5),
            "Runner time window cannot contain the recorded measurement")
    for suffix in SUFFIXES:
        require(start.timestamp() - 2 <= stem.with_suffix(suffix).stat().st_mtime <= finish.timestamp() + 2,
                "Raw artifact falls outside its recorded process window: " + suffix)

    arguments = record.get("arguments")
    require(type(arguments) is list and arguments
            and all(type(a) is str and a and "\0" not in a for a in arguments),
            "Runner arguments must be a structured nonempty string array")
    values = {"culture", "resx", "resy", "abslog", "execcmds", "paxcampaignbenchmarkwarmup",
              "paxcampaignbenchmarkseconds", "paxcampaignbenchmarkoutput"}
    flags = {"renderoffscreen", "windowed", "forceres", "unattended", "nosplash", "nosound",
             "nop4", "nolivecoding", "paxcampaignbenchmark", "paxcampaignphysicalhome",
             "paxcampaigncombatfeedback"}
    switches = {}
    require([a.casefold() for a in arguments if a.casefold().startswith("/game/")]
            == ["/game/pax/maps/galaxy"], "Runner did not start the actual Galaxy map exactly once")
    for argument in arguments:
        if argument.casefold() == "/game/pax/maps/galaxy":
            continue
        require(argument.startswith("-"), "Unexpected runner token: " + argument)
        key, separator, value = argument[1:].partition("=")
        key = key.casefold()
        require(key in values | flags and key not in switches,
                "Unknown or duplicate runner switch: " + key)
        require((key in values and separator and value) or (key in flags and not separator),
                "Runner value/flag form mismatch: " + key)
        for protected in values:
            matches = re.finditer(r"(?<![a-z0-9])" + re.escape(protected) + "=", argument, re.IGNORECASE)
            require(all(m.start() == 1 and key == protected for m in matches),
                    "Embedded Unreal value switch: " + protected)
        switches[key] = value if separator else None
    expected_flags = flags - {"paxcampaignbenchmark", "paxcampaignphysicalhome", "paxcampaigncombatfeedback"}
    expected_flags |= {"paxcampaignphysicalhome", "paxcampaigncombatfeedback"} if scenario == PHYSICAL else {"paxcampaignbenchmark"}
    require(set(switches) == values | expected_flags, "Runner scenario/profile switches differ from the exact wrapper")
    for key, value in {"culture": "en", "resx": "1920", "resy": "1080",
                       "execcmds": "t.IdleWhenNotForeground 0", "paxcampaignbenchmarkwarmup": "10",
                       "paxcampaignbenchmarkseconds": "30"}.items():
        require(switches[key] == value, "Runner protocol/profile mismatch: " + key)
    for key, expected in (("paxcampaignbenchmarkoutput", stem), ("abslog", stem.with_suffix(".log"))):
        require(absolute_path(switches[key]) == expected, "Runner output does not belong to this run: " + key)
    return {"path": str(path), "sha256": file_sha256(path), "kind": record["kind"], "engineLog": False,
            "executable": identity["executable"], "executableSha256": identity["sha256"],
            "startedUtc": record["startedUtc"], "finishedUtc": record["finishedUtc"], "exitCode": 0}


def validate_native(data, scenario, identity, recipe_hash):
    physical = scenario == PHYSICAL
    expected = {"valid": True, "scenario": scenario, "seed": 42, "systems": 32,
                "liveShips": 4 if physical else 64, "perEmpireShips": [2, 2] if physical else [32, 32],
                "focusedSystemId": 1, "focusedSystemShips": 2 if physical else 32,
                "selectedShips": 2 if physical else 32, "shipVisualAssemblies": 4 if physical else 64,
                "aiEnabled": [False, False], "autopauseSuppressedInMemory": True, "speed": 1,
                "domainFormatVersion": 5 if physical else 3, "domainRulesVersion": 2 if physical else 1,
                "expandedCatalog": physical, "cameraYaw": 0, "cameraPitch": -35 if physical else -55,
                "perEmpireHulls": {"racialCombatHull": 1, "racialColonyHull": 1} if physical else
                    {"ark": 1, "corvette": 16, "cruiser": 8, "lineShip": 4, "flagship": 3}}
    if physical:
        expected.update(physicalWorldVersion=1, physicalWorldHash=recipe_hash, homePlanetCount=6,
                        homePlanetIds=[11, 12, 13, 14, 15, 16], homeColonyId=12,
                        astronomicalDaysPerSimSecondMillionths=10000, projectionMode="PhysicalScale",
                        viewContext="System", visibleOwnShips=2, visibleForeignShips=0, decorativeAsteroids=True,
                        playerRacePreset=2, playerRaceKey="terran", physicalViewPreferenceOverriddenInMemory=True,
                        focusedCompletedBuildings=2, renderedBuildings=[2, 0, 0], combatFeedbackVersion=1,
                        combatPerformanceEvidence=False, actualCombatShots=0, shipping=True, requiresCookedData=True,
                        comparisonScope="peaceful PhysicalWorld1 home orbit with CombatFeedback1; no active-combat performance claim")
    else:
        expected.update(catalogHash="", focusedCompletedBuildings=8, renderedBuildings=[0, 0, 0],
                        comparisonScope="standalone campaign candidate stress probe; no legacy baseline equivalence")
        require(data.get("combatFeedbackVersion", 0) == 0 and data.get("actualCombatShots", 0) == 0
                and data.get("combatPerformanceEvidence", False) is False,
                "System64.v2 must retain its legacy peaceful scenario")
    for key, value in expected.items():
        exact(data, key, value)
    for key, value in (("warmupSeconds", 10), ("requestedMeasureSeconds", 30), ("cameraFovDegrees", 90)):
        require(number(data, key) == value, "Native protocol/camera mismatch: " + key)
    profile = data.get("profile")
    require(type(profile) is dict and type(profile.get("settings")) is dict, "Missing native render profile")
    exact(profile, "viewportWidth", 1920)
    exact(profile, "viewportHeight", 1080)
    require(all(profile["settings"].get(k) == v for k, v in EXPECTED_SETTINGS.items()),
            "Expected Epic/native1080/TSR/Nanite/noVSync/noFPSCap render profile")
    require(all(type(profile.get(k)) is str and profile[k].strip() for k in ("engine", "cpu", "gpu")),
            "Render profile lacks actual engine/hardware identities")
    if physical:
        require(absolute_path(data.get("executable")) == Path(identity["executable"]),
                "Native PhysicalHome.v2 belongs to another executable")
        require(type(data.get("catalogHash")) is str and re.fullmatch(r"[0-9a-f]{64}", data["catalogHash"]),
                "Missing physical research catalogue identity")
        require(type(data.get("totalPlanets")) is int and 128 <= data["totalPlanets"] <= 256,
                "Physical planet count is outside the fixed recipe")
        holo = data.get("hologram")
        require(type(holo) is dict, "Missing actual physical hologram")
        for key, value in {"asteroids": 72, "planetPins": 6, "shipPins": 2, "gasRings": 2}.items():
            exact(holo, key, value)
        require(type(holo.get("gridLines")) is int and 50 <= holo["gridLines"] <= 180,
                "Invalid actual hologram grid")
        require(number(data, "worldUnitsPerAU", 1) == 100000, "Physical projection scale mismatch")
        number(data, "navigationUnitsPerAU", 1)
        radius = number(data, "systemViewRadiusCm", 1)
        distance = number(data, "cameraDistanceCm", 1)
        reference = number(data, "cameraFramingReferenceCm", 1)
        maximum = number(data, "cameraMaximumDistanceCm", 1)
        require(distance > 150000 and abs(distance - reference) <= 1
                and math.isclose(reference, 2.4 * radius, rel_tol=0, abs_tol=1)
                and maximum >= max(150000, 8 * radius) - 1, "Physical camera framing/bounds mismatch")
    else:
        distance = number(data, "cameraDistanceCm", 1)
        require(distance == 12500, "System64 camera distance mismatch")
    for key in ("cameraLocation", "cameraFocus"):
        vector = data.get(key)
        require(type(vector) is list and len(vector) == 3
                and all(type(v) in (int, float) and math.isfinite(v) for v in vector), "Invalid camera vector")
    relative = [a - b for a, b in zip(data["cameraLocation"], data["cameraFocus"])]
    pitch = math.radians(35 if physical else 55)
    pose = [math.cos(pitch) * distance, 0, math.sin(pitch) * distance]
    require(all(math.isclose(a, b, rel_tol=0, abs_tol=1) for a, b in zip(relative, pose)),
            "Actual native camera pose differs from the fixed fixture")
    for key in ("fixtureTick", "measurementStartTick", "finalTick"):
        require(type(data.get(key)) is int and data[key] >= 0, "Invalid fixed campaign tick: " + key)
    tolerance = 1 if physical else 0
    require(abs(data["measurementStartTick"] - data["fixtureTick"] - 40) <= tolerance
            and abs(data["finalTick"] - data["measurementStartTick"] - 120) <= tolerance,
            "Campaign clock does not cover the fixed warmup/measurement intervals")
    for key in ("fixtureStateHash", "finalStateHash"):
        require(type(data.get(key)) is str and re.fullmatch(r"[0-9]{1,20}", data[key]), "Invalid state identity: " + key)
    require(type(data.get("actors")) is int and data["actors"] > 0, "Missing actual actor count")
    number(data, "preparationWallSeconds", .000001)
    number(data, "processUsedMiB", 1)
    require(29.5 <= number(data, "measuredSeconds", 1) <= 30.5, "Incomplete native measurement window")


def recompute_csv(stem, data):
    names = ["FrameMs", "GameThreadMs", "RenderThreadMs", "GPUFrameMs"]
    with stem.with_suffix(".csv").open(encoding="utf-8-sig", newline="") as stream:
        reader = csv.DictReader(stream)
        require(reader.fieldnames == names, "Wrong raw timing CSV schema")
        rows = list(reader)
    require(type(data.get("samples")) is int and len(rows) == data["samples"] and len(rows) >= 10,
            "Native/CSV sample count mismatch")
    require(all(set(row) == set(names) and all(row[k] is not None for k in names) for row in rows),
            "Malformed timing CSV row")
    columns = {name: [float(row[name]) for row in rows] for name in names}
    for name, values in columns.items():
        require(all(math.isfinite(v) and (v >= 0 if name == "GPUFrameMs" else v > 0) for v in values),
                "Invalid raw timing samples: " + name)
    gpu = [v for v in columns["GPUFrameMs"] if v > 0]
    require(type(data.get("gpuValidSamples")) is int and gpu and len(gpu) == data["gpuValidSamples"],
            "Native/CSV GPU sample count mismatch")
    total = sum(columns["FrameMs"])
    values = {"measuredSeconds": total / 1000, "meanFps": len(rows) * 1000 / total,
              "frameP50Ms": percentile(columns["FrameMs"], .5), "frameP95Ms": percentile(columns["FrameMs"], .95),
              "frameP99Ms": percentile(columns["FrameMs"], .99), "gameP95Ms": percentile(columns["GameThreadMs"], .95),
              "renderP95Ms": percentile(columns["RenderThreadMs"], .95), "gpuP95Ms": percentile(gpu, .95)}
    for key, value in values.items():
        require(math.isclose(number(data, key), value, rel_tol=0, abs_tol=.001), "Native/CSV arithmetic mismatch: " + key)
    require(29.5 <= values["measuredSeconds"] <= 30.5, "CSV does not cover the actual measurement window")
    require(values["frameP95Ms"] <= FRAME_TARGET and data["frameP95Ms"] <= FRAME_TARGET,
            "An individual run exceeds the 60fps frame-p95 budget")
    with stem.with_suffix(".png").open("rb") as stream:
        header = stream.read(24)
    require(len(header) == 24 and header[:8] == b"\x89PNG\r\n\x1a\n" and header[12:16] == b"IHDR"
            and struct.unpack(">II", header[16:24]) == (1920, 1080), "Actual screenshot is not native 1920x1080 PNG")
    return columns["FrameMs"], values


def read_group(directory, scenario, identity, recipe_hash):
    directory = directory.resolve(strict=True)
    require(directory.is_dir(), "Benchmark input is not a directory")
    expected_paths = {directory / (f"run-{i}" + suffix) for i in range(1, 4) for suffix in SUFFIXES}
    observed = {p for p in directory.glob("run-*") if any(p.name.endswith(s) for s in SUFFIXES)}
    require(observed == expected_paths, "Provide exactly run-1 through run-3 JSON/CSV/PNG/runner artifacts")
    require(all(p.is_file() and p.stat().st_size > 0 and p.resolve().parent == directory for p in expected_paths),
            "Raw artifact is missing, empty, or outside its run directory")
    evidence = [{"path": str(p), "sha256": file_sha256(p)} for p in sorted(expected_paths)]
    runs, frames, individual, processes = [], [], [], []
    for index in range(1, 4):
        stem = directory / f"run-{index}"
        data = read_json(stem.with_suffix(".json"))
        validate_native(data, scenario, identity, recipe_hash)
        run_frames, recomputed = recompute_csv(stem, data)
        process = validate_runner(stem, data, scenario, identity)
        require(next(r["sha256"] for r in evidence if r["path"] == process["path"]) == process["sha256"],
                "Runner evidence changed during validation")
        processes.append(process)
        individual.append({"run": index, "samples": len(run_frames), "frameP95Ms": recomputed["frameP95Ms"],
                           "meanFpsRecomputed": recomputed["meanFps"], "measuredSecondsRecomputed": recomputed["measuredSeconds"],
                           "frameP95AtMost60fpsBudget": True, "actualPngDimensions": [1920, 1080],
                           "csvRecomputed": recomputed})
        runs.append(data)
        frames.extend(run_frames)
    invariant = ("profile", "cameraLocation", "cameraFocus", "cameraFovDegrees", "cameraDistanceCm", "fixtureTick",
                 "fixtureStateHash", "domainFormatVersion", "domainRulesVersion", "catalogHash")
    if scenario == PHYSICAL:
        invariant += ("physicalWorldHash", "totalPlanets", "homePlanetIds", "hologram", "systemViewRadiusCm",
                      "navigationUnitsPerAU", "cameraFramingReferenceCm", "cameraMaximumDistanceCm")
    require(all(all(run[k] == runs[0][k] for k in invariant) for run in runs[1:]),
            "Different fixed fixture/profile within one scenario group")
    result = {"schema": "pax-0.5-absolute-benchmark-group-v1", "valid": True, "releaseVersion": "0.5.0",
              "scenario": scenario, "buildIdentity": identity, "closedRawArtifactCount": 12,
              "protocol": dict(PROTOCOL), "baseline": None, "improvementClaim": False,
              "combatPerformanceEvidence": False, "profile": runs[0]["profile"], "runs": runs,
              "independentCsvRecompute": 3, "individualRuns": individual, "processEvidence": processes,
              "totalSamples": len(frames), "pooledFrameP50Ms": percentile(frames, .5),
              "pooledFrameP95Ms": percentile(frames, .95), "pooledFrameP99Ms": percentile(frames, .99),
              "medianMeanFps": statistics.median(r["meanFpsRecomputed"] for r in individual),
              "medianGameP95Ms": statistics.median(r["csvRecomputed"]["gameP95Ms"] for r in individual),
              "medianRenderP95Ms": statistics.median(r["csvRecomputed"]["renderP95Ms"] for r in individual),
              "medianGpuP95Ms": statistics.median(r["csvRecomputed"]["gpuP95Ms"] for r in individual),
              "medianProcessUsedMiB": statistics.median(r["processUsedMiB"] for r in runs),
              "allRunsMeetFrameP95_60fps": True, "evidence": evidence,
              "validator": {"path": str(Path(__file__).resolve()), "sha256": file_sha256(Path(__file__).resolve())},
              "timingUtility": {"path": str(TOOLS / "summarize_quality.py"), "sha256": file_sha256(TOOLS / "summarize_quality.py")},
              "measurementBoundary": "Absolute offscreen engine frame intervals and asynchronous CPU/GPU samples; no display presentation latency or active-combat performance claim."}
    if scenario == PHYSICAL:
        result["physicalRecipe"] = {"path": str(RECIPE), "sha256": recipe_hash}
    return result


def write_new(path, data):
    with path.open("x", encoding="utf-8") as stream:
        json.dump(data, stream, indent=2, ensure_ascii=False, allow_nan=False)
        stream.write("\n")


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--physical-home", type=Path, required=True)
    parser.add_argument("--system64", type=Path, required=True)
    parser.add_argument("--executable", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    args = parser.parse_args()
    binary = args.executable.resolve(strict=True)
    require(binary.is_file() and binary.stat().st_size > 0 and binary.name.casefold() == "paxaeterna-win64-shipping.exe",
            "Provide the actual nonempty Shipping game executable")
    identity = {"executable": str(binary), "sha256": file_sha256(binary), "bytes": binary.stat().st_size,
                "shipping": True, "editorMetricsSubstituted": False}
    output = args.output.resolve()
    reports = [output.parent / "physical-home-summary.json", output.parent / "system64-summary.json"]
    require(len({output, *reports}) == 3 and not any(p.exists() for p in [output, *reports]),
            "An output report already exists or output names collide; choose a fresh output directory")
    recipe_hash = file_sha256(RECIPE)
    groups = [read_group(args.physical_home, PHYSICAL, identity, recipe_hash),
              read_group(args.system64, SYSTEM, identity, recipe_hash)]
    require(groups[0]["profile"] == groups[1]["profile"], "Scenario groups used different engine/hardware/render profiles")
    evidence = [row for group in groups for row in group["evidence"]]
    require(len(evidence) == len({r["path"] for r in evidence}) == 24, "The six runs must have 24 distinct raw artifacts")
    for row in evidence + [{"path": str(binary), "sha256": identity["sha256"]}]:
        require(file_sha256(Path(row["path"])) == row["sha256"], "Raw evidence/candidate changed during validation")
    output.parent.mkdir(parents=True, exist_ok=True)
    summaries = []
    for path, group in zip(reports, groups):
        write_new(path, group)
        summaries.append({"scenario": group["scenario"], "report": str(path), "reportSha256": file_sha256(path),
                          "runs": 3, "profile": group["profile"], "individualRuns": group["individualRuns"],
                          **{key: group[key] for key in METRICS}})
    result = {"schema": "pax-0.5-absolute-performance-v1", "valid": True, "releaseVersion": "0.5.0",
              "createdUtc": datetime.datetime.now(datetime.timezone.utc).isoformat(), "buildIdentity": identity,
              "rawRuns": 6, "rawArtifacts": 24, "baseline": None, "improvementClaim": False,
              "scenarioGroupsCompared": False, "combatPerformanceEvidence": False,
              "frameP95TargetMs": FRAME_TARGET, "allSixRunsMeetFrameP95_60fps": True,
              "groups": summaries, "evidence": evidence,
              "measurementBoundary": "Two separate three-run absolute scenarios at native1920x1080/Epic/TSR/Nanite/noVSync/noFPSCap; no pooled cross-scenario metric, baseline comparison, improvement claim, or active-combat performance evidence."}
    write_new(output, result)
    print(json.dumps({"valid": True, "rawRuns": 6, "rawArtifacts": 24, "output": str(output)}))


if __name__ == "__main__":
    try:
        main()
    except (OSError, ValueError, TypeError, KeyError, OverflowError) as error:
        raise SystemExit("Combat/UI benchmark evidence rejected: " + str(error)) from error
