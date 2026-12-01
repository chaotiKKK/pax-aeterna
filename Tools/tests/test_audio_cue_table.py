import json
import re
import unittest
import wave
from array import array
from pathlib import Path

ROOT = Path(__file__).resolve().parents[2]
CPP = ROOT / "Source/PaxGame/Private/PaxGameAudioSubsystem.cpp"
HEADER = ROOT / "Source/PaxGame/Public/PaxGameAudioSubsystem.h"
MANIFEST = ROOT / "Assets/Audio/Studio/manifest.json"
MOTION = ROOT / "Source/PaxGame/Private/PaxUiMotion.cpp"


def cue_order():
    """The enum order is the only thing that maps a cue index to a delivered file."""
    body = HEADER.read_text(encoding="utf-8").split("enum class EPaxAudioCue : uint8", 1)[1]
    body = body.split("};", 1)[0]
    return [name for name in re.findall(r"\w+", body[body.index("{") + 1:]) if name != "Count"]


def definitions():
    body = CPP.read_text(encoding="utf-8").split("constexpr FDefinition Definitions[] = {", 1)[1]
    rows = []
    for line in body.split("};", 1)[0].splitlines():
        line = line.split("//", 1)[0].strip()
        if not line.startswith("{"):
            continue
        fields = [field.strip() for field in line.strip("{},").split(",")]
        rows.append((fields[0].split('"')[1], fields[1].removeprefix("EBus::"), float(fields[4])))
    return rows


class StudioAudioCueTableTests(unittest.TestCase):
    def test_manifest_and_runtime_table_describe_the_same_delivery(self):
        clips = json.loads(MANIFEST.read_text(encoding="utf-8"))["clips"]
        rows = definitions()
        self.assertEqual([clip["cue"] for clip in clips], cue_order())
        self.assertEqual([row[0] for row in rows], cue_order())
        for clip, (name, _, duration) in zip(clips, rows):
            self.assertEqual(clip["assetPath"], f"/Game/Pax/Audio/Studio/S_{name}.S_{name}")
            self.assertEqual(duration, clip["durationSeconds"], name)
        self.assertIn('"/Game/Pax/Audio/Studio/S_%s.S_%s"', CPP.read_text(encoding="utf-8"))

    def test_every_delivered_clip_is_mono_48k_except_the_seamless_beds(self):
        manifest = json.loads(MANIFEST.read_text(encoding="utf-8"))
        self.assertEqual(manifest["sampleRate"], 48000)
        for clip in manifest["clips"]:
            self.assertEqual(clip["sampleRate"], 48000)
            self.assertEqual(clip["channels"], 2 if clip["loop"] else 1, clip["cue"])
            self.assertLessEqual(clip["durationSeconds"], 30.0, clip["cue"])
            self.assertFalse(clip["file"].startswith("/") or ".." in Path(clip["file"]).parts)


class NavigationCueTests(unittest.TestCase):
    """Focus and close are distinct, short interface cues with their own files."""

    def test_focus_is_shorter_than_hover_and_both_navigation_cues_have_assets(self):
        manifest = json.loads(MANIFEST.read_text(encoding="utf-8"))
        clips = {clip["cue"]: clip for clip in manifest["clips"]}
        self.assertLess(clips["Focus"]["durationSeconds"], clips["Hover"]["durationSeconds"])
        self.assertNotEqual(clips["Focus"]["assetPath"], clips["Close"]["assetPath"])
        self.assertEqual(clips["Focus"]["channels"], 1)
        self.assertEqual(clips["Close"]["channels"], 1)

    def test_both_navigation_cues_stay_on_the_interface_bus(self):
        buses = {name: bus for name, bus, _ in definitions()}
        self.assertEqual(buses["Focus"], "UI")
        self.assertEqual(buses["Close"], "UI")


class MusicBusTests(unittest.TestCase):
    """The music bed lives on its own mix group; only that column may move."""

    def test_the_music_group_owns_two_layers_and_the_menu_loop(self):
        buses = {name: bus for name, bus, _ in definitions()}
        music = sorted(name for name, bus in buses.items() if bus == "Music")
        self.assertEqual(music, ["MusicGalaxy", "MusicTension", "TitleSpace"])
        for ambience in ("QuietSpace", "CombatSpace"):
            self.assertEqual(buses[ambience], "SFX", ambience)
        self.assertEqual(buses["OrderAccepted"], "SFX")

    def test_battle_bed_plan_has_two_music_layers(self):
        cpp = CPP.read_text(encoding="utf-8")
        plan = cpp.split("void UPaxGameAudioSubsystem::GetBedPlan", 1)[1].split("}\r\n", 1)[0]
        self.assertIn("Add(EPaxAudioCue::CombatSpace,1.f);", plan)
        self.assertIn("Add(EPaxAudioCue::MusicGalaxy,.45f);", plan)
        self.assertIn("Add(EPaxAudioCue::MusicTension,1.f);", plan)
        self.assertIn("Add(EPaxAudioCue::QuietSpace,.70f);", plan)
        self.assertIn("Add(EPaxAudioCue::MusicGalaxy,1.f);", plan)

    def test_the_music_group_has_its_own_user_regulator(self):
        header = (ROOT / "Source/PaxGame/Public/PaxGameUserSettings.h").read_text(encoding="utf-8")
        self.assertIn("AudioMusicDb", header)
        bus = (ROOT / "Source/PaxGame/Public/PaxGameAudioSubsystem.h").read_text(encoding="utf-8")
        self.assertRegex(bus, r"enum class EPaxAudioBus : uint8 \{[^}]*\bMusic\b[^}]*\}")

    def test_title_lasers_and_hull_rupture_use_separate_sfx_files(self):
        manifest = json.loads(MANIFEST.read_text(encoding="utf-8"))
        title = [clip for clip in manifest["clips"] if clip["group"] == "combat-title"]
        self.assertEqual([clip["cue"] for clip in title],
                         ["TitleDefenseLaser", "TitleRaiderLaser", "TitleHullRupture"])
        self.assertEqual(len({clip["sha256"] for clip in title}), 3)
        self.assertTrue(all(not clip["loop"] and clip["channels"] == 1 for clip in title))
        buses = {name: bus for name, bus, _ in definitions()}
        self.assertTrue(all(buses[clip["cue"]] == "SFX" for clip in title))


class TacticalAndOutcomeCueTests(unittest.TestCase):
    """Every stance owns a distinct quiet cue; ability and campaign outcomes are delivered."""

    TACTICS = ("TacticHold", "TacticBreakthrough", "TacticShield", "TacticKeepRange")

    @staticmethod
    def attack_seconds(name):
        path = ROOT / "Assets/Audio/Studio" / f"S_{name}.wav"
        with wave.open(str(path), "rb") as source:
            samples = array("h", source.readframes(source.getnframes()))
            rate = source.getframerate()
        peak = max(abs(sample) for sample in samples)
        threshold = peak * 0.5
        first = next(index for index, sample in enumerate(samples) if abs(sample) >= threshold)
        return first / rate

    def test_each_stance_has_its_own_quiet_delivered_signature(self):
        clips = {clip["cue"]: clip for clip in json.loads(MANIFEST.read_text(encoding="utf-8"))["clips"]}
        self.assertTrue(set(self.TACTICS).issubset(clips))
        self.assertEqual(len({clips[name]["sha256"] for name in self.TACTICS}), 4)
        for name in self.TACTICS:
            clip = clips[name]
            self.assertEqual(clip["channels"], 1, name)
            self.assertFalse(clip["loop"], name)
            self.assertGreaterEqual(clip["durationSeconds"], 0.30, name)
            self.assertLessEqual(clip["durationSeconds"], 0.80, name)
            self.assertLessEqual(clip["peakDbfs"], -14.0, name)
        buses = {name: bus for name, bus, _ in definitions()}
        self.assertTrue(all(buses[name] == "UI" for name in self.TACTICS))

    def test_stances_are_confirmations_not_remapped_impacts(self):
        clips = {clip["cue"]: clip for clip in json.loads(MANIFEST.read_text(encoding="utf-8"))["clips"]}
        impacts = {"ShieldImpact", "HullImpact", "ShipExplosion", "FireKinetic", "FireEnergy", "FirePlasma", "FireTorpedo"}
        self.assertTrue(impacts.issubset(clips))
        self.assertTrue(all(clips[name]["sha256"] not in {clips[impact]["sha256"] for impact in impacts}
                            for name in self.TACTICS))
        self.assertTrue(all(clips[name].get("role") == "confirmation" for name in self.TACTICS))
        # A confirmation has a rounded attack. Shield is intentionally the
        # slowest of the four and may not be a struck impact transient.
        self.assertGreater(self.attack_seconds("TacticShield"), 0.030)
        self.assertGreater(self.attack_seconds("TacticShield"),
                           5.0 * self.attack_seconds("ShieldImpact"))
        for name in self.TACTICS:
            self.assertGreaterEqual(self.attack_seconds(name), 0.008, name)
            self.assertNotEqual(clips[name]["sha256"], clips["ShieldImpact"]["sha256"], name)

    def test_ability_and_both_campaign_outcomes_have_distinct_files(self):
        clips = {clip["cue"]: clip for clip in json.loads(MANIFEST.read_text(encoding="utf-8"))["clips"]}
        for name in ("Ability", "Victory", "Defeat"):
            self.assertIn(name, clips)
            self.assertEqual(clips[name]["channels"], 1)
            self.assertFalse(clips[name]["loop"])
        self.assertEqual(len({clips[name]["sha256"] for name in ("Ability", "Victory", "Defeat")}), 3)

    def test_interaction_clash_and_music_cues_are_delivered(self):
        clips = {clip["cue"]: clip for clip in json.loads(MANIFEST.read_text(encoding="utf-8"))["clips"]}
        expected = ("Confirm", "Cancel", "Error", "Warning", "RaceSelect", "RoundStart",
                    "TacticClashCounter", "TacticClashBreakthrough", "TacticClashStalemate", "TacticClashDistance")
        self.assertTrue(set(expected).issubset(clips))
        self.assertEqual(len({clips[name]["sha256"] for name in expected}), len(expected))
        for name in ("MusicGalaxy", "MusicTension"):
            self.assertTrue(clips[name]["loop"], name)
            self.assertEqual(clips[name]["channels"], 2, name)
        cpp = CPP.read_text(encoding="utf-8")
        for cue in ("Counter", "Breakthrough", "Stalemate", "Distance"):
            self.assertIn(f"EPaxAudioCue::TacticClash{cue}", cpp)

    def test_unreal_import_roster_is_the_manifest_roster(self):
        import_source = (ROOT / "Tools/unreal/Import/import_studio_audio.py").read_text(encoding="utf-8")
        roster = set(re.findall(r'"([A-Z][A-Za-z]+)"', import_source.split("CUES = frozenset((", 1)[1].split("))", 1)[0]))
        manifest = {clip["cue"] for clip in json.loads(MANIFEST.read_text(encoding="utf-8"))["clips"]}
        self.assertEqual(roster, manifest)
        self.assertIn('REPLACEABLE_CUES = frozenset(("TacticHold", "TacticBreakthrough", "TacticShield", "TacticKeepRange"))', import_source)


class CombatTelemetryAndReportCueTests(unittest.TestCase):
    """Every combat transition and report interaction owns a dedicated signature."""

    CUES = ("ShieldRecharge", "DotTick", "EmptyMagazine", "CrewLoss", "MoraleShift",
            "BattleVictory", "BattleDefeat", "Miss", "ShieldAdaptation", "AmmoLow",
            "ReportOpen", "ReportPage", "ReportReveal", "ReportClose")

    def test_every_new_cue_is_delivered_as_a_distinct_mono_one_shot(self):
        clips = {clip["cue"]: clip for clip in json.loads(MANIFEST.read_text(encoding="utf-8"))["clips"]}
        self.assertTrue(set(self.CUES).issubset(clips))
        self.assertEqual(len({clips[name]["sha256"] for name in self.CUES}), len(self.CUES))
        for name in self.CUES:
            clip = clips[name]
            self.assertEqual(clip["channels"], 1, name)
            self.assertFalse(clip["loop"], name)
            self.assertGreaterEqual(clip["durationSeconds"], 0.20, name)
            self.assertLessEqual(clip["durationSeconds"], 1.40, name)
            self.assertEqual(clip["assetPath"], f"/Game/Pax/Audio/Studio/S_{name}.S_{name}")

    def test_every_new_cue_stays_on_its_calibrated_combat_bus(self):
        buses = {name: bus for name, bus, _ in definitions()}
        for name in self.CUES:
            expected = "Report" if name.startswith("Report") else "SFX"
            self.assertEqual(buses[name], expected, name)

    def test_the_semantic_runtime_routes_exist(self):
        cpp = CPP.read_text(encoding="utf-8")
        for method in ("BattleOutcomeCue", "NotifyBattleOutcome", "ReportCue", "NotifyReportInteraction"):
            self.assertIn(f"UPaxGameAudioSubsystem::{method}", cpp)
        sources = "\n".join(path.read_text(encoding="utf-8", errors="replace")
                            for path in (ROOT / "Source").rglob("*.cpp"))
        for cue in self.CUES:
            self.assertIn(f"EPaxAudioCue::{cue}", sources)

    def test_generator_import_and_stage_rosters_agree(self):
        generator = "\n".join((ROOT / path).read_text(encoding="utf-8") for path in (
            "Tools/assets_add_combat_audio.py",
            "Tools/assets_add_combat_feedback_audio.py",
        ))
        importer = (ROOT / "Tools/unreal/Import/import_studio_audio.py").read_text(encoding="utf-8")
        staging = (ROOT / "Tools/ci/stage_public_project.py").read_text(encoding="utf-8")
        for name in self.CUES:
            self.assertIn(f'Cue("{name}"', generator, name)
            self.assertIn(f'"{name}"', importer, name)
            self.assertIn(f'"{name}"', staging, name)


class UiMotionCueTimingTests(unittest.TestCase):
    """Sight may not keep its own copy of a cue length."""

    def test_motion_layer_reads_the_result_lengths_from_the_cue_table(self):
        body = MOTION.read_text(encoding="utf-8")
        self.assertIn("PaxAudioCueTiming::OrderResultSeconds", body)
        # The seam exists so the motion layer never depends on the audio subsystem.
        self.assertNotIn("PaxGameAudioSubsystem.h", body)
        for literal in (".29f", ".290f", ".289854f", ".105f", ".1045f"):
            self.assertNotIn(literal, body, literal)
        for shadowed in ("constexpr float OrderAcceptedSeconds", "constexpr float OrderRejectedSeconds"):
            self.assertNotIn(shadowed, body, shadowed)

    def test_the_query_reads_the_same_table_the_audio_plays(self):
        body = CPP.read_text(encoding="utf-8")
        for cue in ("OrderAccepted", "OrderRejected"):
            self.assertIn(f"Definition(EPaxAudioCue::{cue}).Duration", body, cue)


if __name__ == "__main__":
    unittest.main()
