"""Import and verify the original Pax SoundWaves in a dedicated content folder."""

import hashlib
import json
import os
from pathlib import Path
import wave

import unreal


CUES = frozenset((
    "Hover", "Click", "Selection", "OrderAccepted", "OrderRejected", "Focus", "Close",
    "Research", "Building", "Ship", "Refit", "Colony", "BattleStart", "BattleEnd",
    "FireKinetic", "FireEnergy", "FirePlasma", "FireTorpedo", "ShieldImpact", "ShieldBreak",
    "HullImpact", "ShipExplosion", "EnginePulse", "JumpTransit", "QuietSpace",
    "CombatSpace", "TitleSpace", "TitleDefenseLaser", "TitleRaiderLaser", "TitleHullRupture",
    "TacticHold", "TacticBreakthrough", "TacticShield", "TacticKeepRange", "Ability", "Victory", "Defeat",
    "Confirm", "Cancel", "Error", "Warning", "RaceSelect", "RoundStart",
    "TacticClashCounter", "TacticClashBreakthrough", "TacticClashStalemate", "TacticClashDistance",
    "MusicGalaxy", "MusicTension",
    "IncomingShield", "IncomingHull", "IncomingCritical",
    "ShieldRecharge", "DotTick", "EmptyMagazine", "CrewLoss", "MoraleShift",
    "BattleVictory", "BattleDefeat",
    "Miss", "ShieldAdaptation", "AmmoLow",
    "ReportOpen", "ReportPage", "ReportReveal", "ReportClose",
))
LOOPS = frozenset(("QuietSpace", "CombatSpace", "TitleSpace", "MusicGalaxy", "MusicTension"))
# The tactical stance acknowledgements are intentionally replaceable when their
# source changes. All other studio cues remain immutable: a changed hash there
# means an unrelated or hand-edited package and must fail the import.
REPLACEABLE_CUES = frozenset(("TacticHold", "TacticBreakthrough", "TacticShield", "TacticKeepRange"))
CONTENT = "/Game/Pax/Audio/Studio"
ASSETS = unreal.EditorAssetLibrary


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def sha(path):
    return hashlib.sha256(path.read_bytes()).hexdigest()


def import_clip(path, name, replace_existing=False):
    task = unreal.AssetImportTask()
    factory = unreal.SoundFactory()
    factory.set_editor_property("auto_create_cue", False)
    for setting, value in {
        "filename": str(path), "destination_path": CONTENT, "destination_name": name,
        "factory": factory, "replace_existing": replace_existing, "automated": True, "save": False,
    }.items():
        task.set_editor_property(setting, value)
    unreal.AssetToolsHelpers.get_asset_tools().import_asset_tasks([task])
    expected = f"{CONTENT}/{name}.{name}"
    require(list(task.get_editor_property("imported_object_paths")) == [expected],
            f"Unexpected Unreal import output for {name}.")
    return ASSETS.load_asset(expected)


def main():
    project = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())).resolve()
    source = project / "Assets" / "Audio" / "Studio"
    manifest_path = source / "manifest.json"
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    output = Path(os.environ["PAX_STUDIO_AUDIO_IMPORT_OUTPUT"])
    require(output.is_absolute() and output.suffix == ".json" and not output.exists(),
            "PAX_STUDIO_AUDIO_IMPORT_OUTPUT must identify a new absolute JSON receipt.")
    require(manifest["schema"] == "pax-studio-audio-v1" and manifest["sampleRate"] == 48000,
            "Unexpected studio audio source format.")
    clips = manifest["clips"]
    require(len(clips) == len(CUES) and {clip["cue"] for clip in clips} == CUES,
            "The studio manifest has missing, extra, or repeated cues.")

    # Inspect every source and existing target before changing any package.
    prepared = []
    for clip in clips:
        cue = clip["cue"]
        name = f"S_{cue}"
        path = source / f"{name}.wav"
        object_path = f"{CONTENT}/{name}.{name}"
        loop = cue in LOOPS
        require(clip["name"] == name and clip["file"] == path.name and clip["assetPath"] == object_path
                and clip["loop"] is loop and path.is_file() and not path.is_symlink()
                and sha(path) == clip["sha256"], f"Unexpected source or hash for {cue}.")
        with wave.open(str(path), "rb") as wav:
            channels = 2 if loop else 1
            rate = wav.getframerate()
            frames = wav.getnframes()
            require(rate == clip["sampleRate"] == 48000 and wav.getsampwidth() == 2
                    and wav.getnchannels() == channels == clip["channels"] and frames == clip["frames"]
                    and abs(frames / rate - clip["durationSeconds"]) < 0.00001,
                    f"Source WAV format differs for {cue}.")
        existing = ASSETS.load_asset(object_path) if ASSETS.does_asset_exist(object_path) else None
        replace_existing = False
        if existing is not None:
            require(isinstance(existing, unreal.SoundWave), f"An unrelated package already occupies {object_path}.")
            current_hash = ASSETS.get_metadata_tag(existing, "PaxSourceSHA256")
            if current_hash != clip["sha256"]:
                require(cue in REPLACEABLE_CUES,
                        f"An unrelated or changed package already occupies {object_path}.")
                replace_existing = True
        prepared.append((clip, name, path, object_path, existing, replace_existing))

    records = []
    for clip, name, path, object_path, existing, replace_existing in prepared:
        asset = existing if existing is not None and not replace_existing else import_clip(path, name, replace_existing)
        require(isinstance(asset, unreal.SoundWave) and asset.get_path_name() == object_path,
                f"Expected a SoundWave at {object_path}.")
        if existing is None or replace_existing:
            asset.set_editor_property("looping", clip["loop"])
            if clip["loop"]:
                asset.set_editor_property("virtualization_mode", unreal.VirtualizationMode.PLAY_WHEN_SILENT)
            ASSETS.set_metadata_tag(asset, "PaxSourceSHA256", clip["sha256"])
            require(ASSETS.save_loaded_asset(asset, only_if_is_dirty=False), f"Could not save {object_path}.")
        duration = float(asset.get_editor_property("duration"))
        require(abs(duration - clip["durationSeconds"]) < 0.002
                and bool(asset.get_editor_property("looping")) == clip["loop"],
                f"Imported duration or loop settings differ for {object_path}.")
        if clip["loop"]:
            require(asset.get_editor_property("virtualization_mode") == unreal.VirtualizationMode.PLAY_WHEN_SILENT,
                    f"Loop cannot crossfade from silence for {object_path}.")
        package = project / "Content" / "Pax" / "Audio" / "Studio" / f"{name}.uasset"
        require(package.is_file() and package.stat().st_size > 0, f"Package was not saved for {object_path}.")
        records.append({"assetPath": object_path, "loop": clip["loop"], "durationSeconds": duration,
                        "sourceSHA256": clip["sha256"], "packageSHA256": sha(package),
                        "packageBytes": package.stat().st_size})

    output.parent.mkdir(parents=True, exist_ok=True)
    with output.open("x", encoding="utf-8") as stream:
        json.dump({"schema": 1, "valid": True, "sourceManifestSHA256": sha(manifest_path),
                   "waves": records}, stream, indent=2)
    unreal.log(f"Pax studio audio imported and verified {len(records)} SoundWaves.")


main()
