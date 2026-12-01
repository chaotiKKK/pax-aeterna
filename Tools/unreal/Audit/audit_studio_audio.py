"""Load every authored studio cue in Unreal and record the engine-visible result.

This is the loader half of the audio audit. Tools/ci/audio_audit.py owns the source
reference and waveform half. Running both is required by Tools/ci/audit_audio.ps1.
"""

import hashlib
import json
import os
from pathlib import Path

import unreal

ROOT = Path(unreal.Paths.convert_relative_path_to_full(unreal.Paths.project_dir())).resolve()
MANIFEST = ROOT / "Assets/Audio/Studio/manifest.json"
ASSETS = unreal.EditorAssetLibrary


def require(condition, message):
    if not condition:
        raise RuntimeError(message)


def main():
    output_value = os.environ.get("PAX_STUDIO_AUDIO_AUDIT_OUTPUT", "")
    require(output_value, "PAX_STUDIO_AUDIO_AUDIT_OUTPUT is required")
    output = Path(output_value)
    require(output.is_absolute() and output.suffix == ".json" and not output.exists(),
            "PAX_STUDIO_AUDIO_AUDIT_OUTPUT must be a new absolute JSON path")
    manifest = json.loads(MANIFEST.read_text(encoding="utf-8"))
    require(manifest.get("schema") == "pax-studio-audio-v1" and manifest.get("sampleRate") == 48000,
            "Unexpected studio audio manifest")
    clips = manifest.get("clips", [])
    require(clips and len({clip.get("cue") for clip in clips}) == len(clips),
            "The manifest roster is empty or contains duplicate cues")

    records = []
    for clip in clips:
        cue = clip["cue"]
        object_path = clip["assetPath"]
        require(ASSETS.does_asset_exist(object_path), f"MISSING CUE {cue}: Unreal cannot find {object_path}")
        asset = ASSETS.load_asset(object_path)
        require(isinstance(asset, unreal.SoundWave), f"WRONG TYPE {cue}: {object_path} is not a SoundWave")
        require(asset.get_path_name() == object_path, f"MISMATCHED CUE {cue}: loaded path differs")
        duration = float(asset.get_editor_property("duration"))
        looping = bool(asset.get_editor_property("looping"))
        require(abs(duration - float(clip["durationSeconds"])) <= 0.002,
                f"MISMATCHED CUE {cue}: loaded duration {duration} differs from source")
        require(looping == bool(clip["loop"]), f"MISMATCHED CUE {cue}: loop setting differs")
        records.append({
            "cue": cue,
            "assetPath": object_path,
            "loaded": True,
            "class": "SoundWave",
            "durationSeconds": round(duration, 6),
            "loop": looping,
        })

    output.parent.mkdir(parents=True, exist_ok=True)
    payload = {
        "schema": 1,
        "kind": "PaxStudioAudioUnrealLoadAudit",
        "valid": True,
        "loadedCount": len(records),
        "records": records,
    }
    output.write_text(json.dumps(payload, indent=2) + "\n", encoding="utf-8")
    unreal.log(f"Pax studio audio loader audit PASS cues={len(records)}")


main()
