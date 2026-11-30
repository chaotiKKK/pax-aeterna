import json
import re
import unittest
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

    def test_the_menu_loop_is_the_only_cue_on_the_music_group(self):
        buses = {name: bus for name, bus, _ in definitions()}
        self.assertEqual(buses["TitleSpace"], "Music")
        music = sorted(name for name, bus in buses.items() if bus == "Music")
        self.assertEqual(music, ["TitleSpace"])
        for ambience in ("QuietSpace", "CombatSpace"):
            self.assertEqual(buses[ambience], "SFX", ambience)
        self.assertEqual(buses["OrderAccepted"], "SFX")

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

    def test_ability_and_both_campaign_outcomes_have_distinct_files(self):
        clips = {clip["cue"]: clip for clip in json.loads(MANIFEST.read_text(encoding="utf-8"))["clips"]}
        for name in ("Ability", "Victory", "Defeat"):
            self.assertIn(name, clips)
            self.assertEqual(clips[name]["channels"], 1)
            self.assertFalse(clips[name]["loop"])
        self.assertEqual(len({clips[name]["sha256"] for name in ("Ability", "Victory", "Defeat")}), 3)

    def test_unreal_import_roster_is_the_manifest_roster(self):
        import_source = (ROOT / "Tools/unreal/Import/import_studio_audio.py").read_text(encoding="utf-8")
        roster = set(re.findall(r'"([A-Z][A-Za-z]+)"', import_source.split("CUES = frozenset((", 1)[1].split("))", 1)[0]))
        manifest = {clip["cue"] for clip in json.loads(MANIFEST.read_text(encoding="utf-8"))["clips"]}
        self.assertEqual(roster, manifest)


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
