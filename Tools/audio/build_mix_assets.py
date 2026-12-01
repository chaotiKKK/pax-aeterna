"""Build the authored Pax mix graph from Data/AudioMix/mix-settings.json.

Run once with UnrealEditor-Cmd -ExecutePythonScript. The script is idempotent:
it updates existing assets in place, preserves the authored cue trim table in
C++, and only writes the routing/DSP assets. The runtime still applies the
per-cue trim; this graph owns bus loudness, compression, limiting and EQ.
"""

import json
import os
from pathlib import Path

import unreal

ROOT = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())).resolve()
SETTINGS_PATH = ROOT / "Data" / "AudioMix" / "mix-settings.json"
SETTINGS = json.loads(SETTINGS_PATH.read_text(encoding="utf-8"))
MIX = "/Game/Pax/Audio/Mix"
STUDIO = "/Game/Pax/Audio/Studio"
ASSETS = unreal.EditorAssetLibrary
TOOLS = unreal.AssetToolsHelpers.get_asset_tools()

BUS_TO_CUES = {
    "UI": {
        "Hover", "Click", "Selection", "Focus", "Close", "TacticHold", "TacticBreakthrough",
        "TacticShield", "TacticKeepRange", "Confirm", "Cancel", "Error", "Warning", "RaceSelect",
    },
    "SFX": {
        "OrderAccepted", "OrderRejected", "FireKinetic", "FireEnergy", "FirePlasma", "FireTorpedo",
        "ShieldImpact", "ShieldBreak", "HullImpact", "ShipExplosion", "EnginePulse", "JumpTransit",
        "QuietSpace", "CombatSpace", "TitleDefenseLaser", "TitleRaiderLaser", "TitleHullRupture",
        "TacticClashCounter", "TacticClashBreakthrough", "TacticClashStalemate", "TacticClashDistance",
        "IncomingShield", "IncomingHull", "IncomingCritical", "ShieldRecharge", "DotTick",
        "EmptyMagazine", "CrewLoss", "MoraleShift", "BattleVictory", "BattleDefeat",
        "Miss", "ShieldAdaptation", "AmmoLow",
    },
    "Notifications": {
        "Research", "Building", "Ship", "Refit", "Colony", "BattleStart", "BattleEnd", "Ability",
        "Victory", "Defeat", "RoundStart",
    },
    "Music": {"TitleSpace", "MusicGalaxy", "MusicTension"},
    "Report": {"ReportOpen", "ReportPage", "ReportReveal", "ReportClose"},
}


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def load_or_create(name, asset_class, factory):
    path = f"{MIX}/{name}"
    if ASSETS.does_asset_exist(path):
        return ASSETS.load_asset(path)
    asset = TOOLS.create_asset(name, MIX, asset_class, factory)
    require(asset is not None, f"could not create {path}")
    return asset


def effect_factory(preset_class):
    factory = unreal.SoundSubmixEffectFactory()
    factory.set_editor_property("sound_effect_submix_preset_class", preset_class)
    return factory


def save(asset):
    require(ASSETS.save_loaded_asset(asset, False), f"could not save {asset.get_path_name()}")


def dynamics(name, config, limiter=False):
    preset = load_or_create(name, unreal.SoundEffectSubmixPreset,
                            effect_factory(unreal.SubmixEffectDynamicsProcessorPreset))
    settings = unreal.SubmixEffectDynamicsProcessorSettings()
    settings.set_editor_property(
        "dynamics_processor_type",
        unreal.SubmixEffectDynamicsProcessorType.LIMITER if limiter
        else unreal.SubmixEffectDynamicsProcessorType.COMPRESSOR,
    )
    settings.set_editor_property("threshold_db", float(config["thresholdDb"]))
    settings.set_editor_property("ratio", float(config["ratio"]))
    settings.set_editor_property("knee_bandwidth_db", float(config.get("kneeDb", 0.0)))
    settings.set_editor_property("look_ahead_msec", float(config.get("lookAheadMs", 3.0)))
    settings.set_editor_property("attack_time_msec", float(config.get("attackMs", 10.0)))
    settings.set_editor_property("release_time_msec", float(config.get("releaseMs", 100.0)))
    settings.set_editor_property("output_gain_db", float(config.get("outputGainDb", 0.0)))
    preset.set_editor_property("settings", settings)
    save(preset)
    return preset


def eq(name, bands):
    preset = load_or_create(name, unreal.SoundEffectSubmixPreset,
                            effect_factory(unreal.SubmixEffectSubmixEQPreset))
    eq_bands = []
    for row in bands:
        band = unreal.SubmixEffectEQBand()
        band.set_editor_property("enabled", True)
        band.set_editor_property("frequency", float(row["frequency"]))
        band.set_editor_property("bandwidth", float(row["bandwidth"]))
        band.set_editor_property("gain_db", float(row["gainDb"]))
        eq_bands.append(band)
    settings = unreal.SubmixEffectSubmixEQSettings()
    settings.set_editor_property("eq_bands", eq_bands)
    preset.set_editor_property("settings", settings)
    save(preset)
    return preset


def main():
    buses = {row["name"]: row for row in SETTINGS["buses"]}
    require(set(buses) == {"Master", "UI", "SFX", "Notifications", "Music", "Report"}, "bus roster changed")

    master_row = buses["Master"]
    master = load_or_create("SM_PaxMaster", unreal.SoundSubmix, unreal.SoundSubmixFactory())
    master.set_editor_property("submix_effect_chain", [
        dynamics("SMFX_PaxMasterLimiter", master_row["limiter"], limiter=True)
    ])
    save(master)

    bus_assets = {}
    for name in ("UI", "SFX", "Notifications", "Music", "Report"):
        row = buses[name]
        submix = load_or_create(f"SM_Pax{name}", unreal.SoundSubmix, unreal.SoundSubmixFactory())
        chain = []
        if row.get("compressor"):
            chain.append(dynamics(f"SMFX_Pax{name}Compressor", row["compressor"]))
        if row.get("eq"):
            chain.append(eq(f"SMFX_Pax{name}EQ", row["eq"]))
        submix.set_editor_property("submix_effect_chain", chain)
        save(submix)
        bus_assets[name] = submix

    manifest = json.loads((ROOT / "Assets/Audio/Studio/manifest.json").read_text(encoding="utf-8"))
    clips = {clip["cue"] for clip in manifest["clips"]}
    routed = set()
    for bus, cues in BUS_TO_CUES.items():
        for cue in sorted(cues):
            path = f"{STUDIO}/S_{cue}"
            require(ASSETS.does_asset_exist(path), f"missing cue package {path}")
            wave = ASSETS.load_asset(path)
            require(wave is not None, f"could not load {path}")
            wave.set_editor_property("sound_submix_object", bus_assets[bus])
            save(wave)
            routed.add(cue)
    require(clips == routed, f"routing roster mismatch: missing={sorted(clips-routed)} extra={sorted(routed-clips)}")

    report = {
        "schema": "pax-audio-mix-build-v1",
        "mixSettingsSha256": __import__("hashlib").sha256(SETTINGS_PATH.read_bytes()).hexdigest(),
        "master": master.get_path_name(),
        "buses": {name: asset.get_path_name() for name, asset in bus_assets.items()},
        "routedCues": len(routed),
    }
    output = os.environ.get("PAX_AUDIO_MIX_OUTPUT")
    if output:
        Path(output).write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print("PAX_AUDIO_MIX_BUILD", json.dumps(report, sort_keys=True))


if __name__ == "__main__":
    main()
