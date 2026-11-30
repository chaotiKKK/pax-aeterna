"""Regression tests for benchmark duration, render profile and simulation gates."""
import csv
import json
import math
from pathlib import Path
import runpy
import tempfile
import unittest


read_group = runpy.run_path(str(Path(__file__).parents[1] / "ci" / "summarize_quality.py"))["read_group"]
CAMPAIGN = "Pax.Campaign.System64.v1"
LEGACY = "Pax.Demo.FixedBattle.v2"
SETTINGS = {
    **{f"sg.{name}Quality": "3" for name in (
        "ViewDistance", "AntiAliasing", "Shadow", "GlobalIllumination", "Reflection",
        "PostProcess", "Texture", "Effects", "Foliage", "Shading")},
    "r.AntiAliasingMethod": "4", "r.Nanite": "1", "r.ScreenPercentage": "100",
    "r.SecondaryScreenPercentage.GameViewport": "100", "r.DynamicRes.OperationMode": "0",
    "r.VSync": "0", "t.MaxFPS": "0",
}


class BenchmarkGateTests(unittest.TestCase):
    def setUp(self):
        self.temp = tempfile.TemporaryDirectory()
        self.addCleanup(self.temp.cleanup)
        self.directory = Path(self.temp.name)

    def write_group(self, seconds=30, measured=None, scenario=CAMPAIGN, edit=None):
        """Write complete evidence with hand-checkable, constant CSV intervals."""
        measured = seconds if measured is None else measured
        frame_ms = measured * 1000 / 30
        data = {
            "scenario": scenario, "valid": True, "warmupSeconds": 10,
            "requestedMeasureSeconds": seconds, "measuredSeconds": measured,
            "samples": 30, "gpuValidSamples": 30, "meanFps": 30 / measured,
            "frameP50Ms": frame_ms, "frameP95Ms": frame_ms, "frameP99Ms": frame_ms,
            "gameP95Ms": 1, "renderP95Ms": 2, "gpuP95Ms": 3, "processUsedMiB": 2000,
            "profile": {"viewportWidth": 1920, "viewportHeight": 1080, "engine": "fixture",
                        "cpu": "fixture", "gpu": "fixture", "settings": dict(SETTINGS)},
            "cameraLocation": [0, 0, 12500], "cameraFocus": [0, 0, 0], "cameraFovDegrees": 90,
            "liveShips": 64, "focusedSystemShips": 32, "selectedShips": 32,
            "shipVisualAssemblies": 64, "domainFormatVersion": 2,
            "fixtureTick": 3040, "fixtureStateHash": "fixture", "measurementStartTick": 3080,
            "finalTick": 3080 + seconds * 4,
        }
        if scenario == LEGACY:
            del data["requestedMeasureSeconds"]  # Historical v2 evidence has no request field.
        if scenario == "Pax.Campaign.ResearchHome.v1":
            data.update(focusedCompletedBuildings=2,renderedBuildings=[2,0,0],cameraPitch=-35,
                        hologram={"gridLines":62,"asteroids":72,"planetPins":3,"shipPins":2,"gasRings":1})
        if edit:
            edit(data)
        for index in range(1, 4):
            stem = self.directory / f"run-{index}"
            stem.with_suffix(".json").write_text(json.dumps(data), encoding="utf-8")
            with stem.with_suffix(".csv").open("w", encoding="utf-8", newline="") as stream:
                writer = csv.writer(stream)
                writer.writerow(("FrameMs", "GameThreadMs", "RenderThreadMs", "GPUFrameMs"))
                writer.writerows((frame_ms, 1, 2, 3) for _ in range(30))
            stem.with_suffix(".png").write_bytes(b"fixture-image")
            stem.with_suffix(".log").write_text("fixture-log", encoding="utf-8")

    def test_accepts_matching_30_and_60_second_campaigns(self):
        for seconds, expected_final in ((30, 3200), (60, 3320)):
            with self.subTest(seconds=seconds):
                self.write_group(seconds=seconds)
                group = read_group(self.directory, CAMPAIGN, seconds)
                self.assertEqual(group["runs"][0]["finalTick"], expected_final)

    def test_rejects_60_second_group_when_30_seconds_requested(self):
        self.write_group(seconds=60)
        with self.assertRaises(ValueError):
            read_group(self.directory, CAMPAIGN, 30)

    def test_rejects_mismatched_or_missing_campaign_request_metadata(self):
        for edit in (lambda data: data.update(requestedMeasureSeconds=60),
                     lambda data: data.pop("requestedMeasureSeconds")):
            with self.subTest(edit=edit):
                self.write_group(edit=edit)
                with self.assertRaises(ValueError):
                    read_group(self.directory, CAMPAIGN, 30)

    def test_requires_finite_measurement_within_both_duration_limits(self):
        for measured in (29.4, 30.6, math.inf, math.nan):
            with self.subTest(measured=measured):
                self.write_group(measured=measured)
                with self.assertRaises(ValueError):
                    read_group(self.directory, CAMPAIGN, 30)

    def test_accepts_duration_tolerance_endpoints(self):
        for measured in (29.5, 30.5):
            with self.subTest(measured=measured):
                self.write_group(measured=measured)
                self.assertEqual(read_group(self.directory, CAMPAIGN, 30)["runs"][0]["measuredSeconds"], measured)

    def test_rejects_consistently_wrong_render_settings(self):
        for name in SETTINGS:
            with self.subTest(setting=name):
                self.write_group(edit=lambda data: data["profile"]["settings"].update({name: "2"}))
                with self.assertRaises(ValueError):
                    read_group(self.directory, CAMPAIGN, 30)

    def test_rejects_consistently_wrong_viewport(self):
        for name, value in (("viewportWidth", 1280), ("viewportHeight", 720)):
            with self.subTest(dimension=name):
                self.write_group(edit=lambda data: data["profile"].update({name: value}))
                with self.assertRaises(ValueError):
                    read_group(self.directory, CAMPAIGN, 30)

    def test_rejects_incorrect_warmup_or_measurement_tick_progress(self):
        for edit in (lambda data: data.update(measurementStartTick=3079),
                     lambda data: data.update(measurementStartTick=3081),
                     lambda data: data.update(finalTick=3199),
                     lambda data: data.update(finalTick=3201),
                     lambda data: data.update(finalTick=3080)):
            with self.subTest(edit=edit):
                self.write_group(edit=edit)
                with self.assertRaises(ValueError):
                    read_group(self.directory, CAMPAIGN, 30)

    def test_uses_fixture_tick_instead_of_hardcoded_start(self):
        self.write_group(edit=lambda data: data.update(fixtureTick=1000, measurementStartTick=1040, finalTick=1160))
        self.assertEqual(read_group(self.directory, CAMPAIGN, 30)["runs"][0]["measurementStartTick"], 1040)

    def test_accepts_legacy_without_new_request_metadata(self):
        self.write_group(seconds=60, scenario=LEGACY)
        self.assertEqual(read_group(self.directory, LEGACY, 60)["totalSamples"], 90)

    def test_applies_upper_duration_limit_to_legacy(self):
        self.write_group(seconds=60, measured=60.6, scenario=LEGACY)
        with self.assertRaises(ValueError):
            read_group(self.directory, LEGACY, 60)

    def test_accepts_format_three_system64_without_relabelling_historical_v1(self):
        self.write_group(scenario="Pax.Campaign.System64.v2",edit=lambda data:data.update(domainFormatVersion=3))
        self.assertEqual(read_group(self.directory,"Pax.Campaign.System64.v2",30)["totalSamples"],90)
        self.write_group(scenario="Pax.Campaign.System64.v2",edit=lambda data:data.update(domainFormatVersion=2))
        with self.assertRaises(ValueError):read_group(self.directory,"Pax.Campaign.System64.v2",30)

    def test_rejects_wrong_counts_and_missing_hash_in_expanded_home(self):
        valid=dict(liveShips=4,focusedSystemShips=2,selectedShips=2,shipVisualAssemblies=4,
                   domainFormatVersion=3,expandedCatalog=True,catalogHash="f"*64)
        for key,bad in (("liveShips",64),("focusedSystemShips",32),("selectedShips",32),
                        ("shipVisualAssemblies",64),("expandedCatalog",False),("catalogHash",""),("domainFormatVersion",2),
                        ("focusedCompletedBuildings",0),("renderedBuildings",[0,0,0])):
            with self.subTest(key=key):
                self.write_group(scenario="Pax.Campaign.ResearchHome.v1",edit=lambda data:data.update(valid|{key:bad}))
                with self.assertRaises(ValueError):read_group(self.directory,"Pax.Campaign.ResearchHome.v1",30)

    def test_accepts_real_expanded_home_contract(self):
        self.write_group(scenario="Pax.Campaign.ResearchHome.v1",edit=lambda data:data.update(liveShips=4,
            focusedSystemShips=2,selectedShips=2,shipVisualAssemblies=4,domainFormatVersion=3,expandedCatalog=True,catalogHash="f"*64))
        self.assertEqual(read_group(self.directory,"Pax.Campaign.ResearchHome.v1",30)["totalSamples"],90)

    def test_checks_simulation_progress_for_both_new_campaign_probes(self):
        for scenario in ("Pax.Campaign.System64.v2","Pax.Campaign.ResearchHome.v1"):
            self.write_group(scenario=scenario,edit=lambda data:data.update(domainFormatVersion=3,liveShips=4 if "Home" in scenario else 64,
                focusedSystemShips=2 if "Home" in scenario else 32,selectedShips=2 if "Home" in scenario else 32,
                shipVisualAssemblies=4 if "Home" in scenario else 64,expandedCatalog=True,catalogHash="f"*64,finalTick=3080))
            with self.assertRaises(ValueError):read_group(self.directory,scenario,30)

    def write_home(self,edit=None):
        def prepare(data):
            data.update(liveShips=4,focusedSystemShips=2,selectedShips=2,shipVisualAssemblies=4,
                        domainFormatVersion=3,expandedCatalog=True,catalogHash="f"*64)
            if edit:edit(data)
        self.write_group(scenario="Pax.Campaign.ResearchHome.v1",edit=prepare)

    def test_rejects_missing_actual_hologram_proof_or_reference_pitch(self):
        for key in ("hologram","cameraPitch"):
            with self.subTest(key=key):
                self.write_home(lambda data:data.pop(key))
                with self.assertRaisesRegex(ValueError,"hologram|perspective"):
                    read_group(self.directory,"Pax.Campaign.ResearchHome.v1",30)

    def test_rejects_invalid_actual_hologram_counts(self):
        bad_counts={"gridLines":[None,True,"62",49,181],"asteroids":[None,True,0,71,73],
                    "planetPins":[None,True,0,2,4],"shipPins":[None,True,0,1,3],"gasRings":[None,True,0,2]}
        for key,values in bad_counts.items():
            for value in values:
                with self.subTest(key=key,value=value):
                    self.write_home(lambda data:data["hologram"].update({key:value}))
                    with self.assertRaisesRegex(ValueError,"hologram"):
                        read_group(self.directory,"Pax.Campaign.ResearchHome.v1",30)

    def test_rejects_incorrect_hologram_perspective(self):
        self.write_home(lambda data:data.update(cameraPitch=-55))
        with self.assertRaisesRegex(ValueError,"perspective"):
            read_group(self.directory,"Pax.Campaign.ResearchHome.v1",30)

    def test_accepts_bounded_grid_with_exact_required_hologram_objects(self):
        for count in (50,62,180):
            with self.subTest(count=count):
                self.write_home(lambda data:data["hologram"].update(gridLines=count))
                self.assertEqual(read_group(self.directory,"Pax.Campaign.ResearchHome.v1",30)["runs"][0]["hologram"]["gridLines"],count)

    def test_rejects_changed_hologram_fixture_between_runs(self):
        self.write_home()
        path=self.directory/"run-2.json"
        data=json.loads(path.read_text(encoding="utf-8"));data["hologram"]["gridLines"]=63
        path.write_text(json.dumps(data),encoding="utf-8")
        with self.assertRaisesRegex(ValueError,"hologram"):
            read_group(self.directory,"Pax.Campaign.ResearchHome.v1",30)


if __name__ == "__main__":
    unittest.main()
