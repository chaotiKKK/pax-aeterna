import json
import unittest
import wave
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
REPORT = ROOT / "Docs/quality/audio-capture/capture-report.json"
WAV = ROOT / "Docs/quality/audio-capture/pax-battle-capture-60s.wav"
MIX = ROOT / "Data/AudioMix/mix-settings.json"


class AudioCaptureReportTests(unittest.TestCase):
    def setUp(self):
        self.report = json.loads(REPORT.read_text(encoding="utf-8"))
        self.mix = json.loads(MIX.read_text(encoding="utf-8"))

    def test_capture_report_is_a_passing_measurement(self):
        self.assertTrue(self.report["passed"], self.report["checks"])
        self.assertTrue(all(self.report["checks"].values()), self.report["checks"])

    def test_no_critical_cue_is_lost(self):
        metrics = self.report["metrics"]
        self.assertEqual(metrics["criticalDropouts"], 0)
        self.assertEqual(metrics["criticalPlayed"], metrics["criticalRequested"])
        self.assertGreater(metrics["criticalRequested"], 0)

    def test_master_and_bus_targets_are_measured_not_assumed(self):
        metrics = self.report["metrics"]
        targets = self.report["targets"]
        self.assertLessEqual(abs(metrics["masterLufs"] - targets["masterLufs"]),
                             targets["masterLufsTolerance"])
        self.assertLessEqual(metrics["masterTruePeakDbtp"], targets["truePeakMaxDbtp"])
        for name, bus in self.report["perBus"].items():
            self.assertLessEqual(bus["peakDbfs"], bus["peakCeilingDb"] + 0.01, name)
            self.assertGreaterEqual(bus["lufs"], bus["loudnessMinDb"], name)
            self.assertLessEqual(bus["lufs"], bus["loudnessMaxDb"], name)

    def test_density_caps_and_ducking_are_measured(self):
        metrics = self.report["metrics"]
        targets = self.report["targets"]
        self.assertLessEqual(metrics["peakCueDensityGlobal"], targets["globalDensityLimit"])
        for family, cap in targets["familyDensityCaps"].items():
            self.assertLessEqual(metrics["peakCueDensityPerFamily"][family], cap, family)
        self.assertGreaterEqual(metrics["duckDepthDb"], targets["minDuckDepthDb"])
        self.assertGreater(metrics["duckWindows"], 0)

    def test_displacements_are_named(self):
        for row in self.report["metrics"]["displacedCues"]:
            self.assertTrue(row["cue"])
            self.assertTrue(row["replacedCue"])
            self.assertTrue(row["reason"])

    def test_rendered_capture_is_a_real_60_second_wav(self):
        with wave.open(str(WAV), "rb") as handle:
            self.assertEqual(handle.getnchannels(), 2)
            self.assertEqual(handle.getframerate(), 48000)
            self.assertAlmostEqual(handle.getnframes() / 48000.0, 60.0, places=2)

    def test_report_bus_roster_matches_the_authored_mix(self):
        authored = {row["name"]: row["trimDb"] for row in self.mix["buses"]}
        self.assertEqual(set(authored), {"Master", "UI", "SFX", "Notifications", "Music", "Report"})
        self.assertEqual(set(self.report["perBus"]), {"UI", "SFX", "Notifications", "Music", "Report"})


if __name__ == "__main__":
    unittest.main()
