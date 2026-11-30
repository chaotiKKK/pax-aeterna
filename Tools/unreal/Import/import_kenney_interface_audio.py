"""Replace the interface cues of the Pax studio set with the Kenney interface sounds.

The studio set is imported from mono 48 kHz 16-bit WAVs described by
Assets/Audio/Studio/manifest.json (hash, frame count, peak/RMS per clip). This tool
converts the selected Kenney OGGs (CC0) to that format, normalises each one to the peak
level the synthesised cue it replaces used, and rewrites the matching manifest entries.
Combat and ambience cues are untouched.
"""
from __future__ import annotations

import hashlib
import json
import subprocess
import sys
import wave
from pathlib import Path

import numpy as np

PROJECT = Path(__file__).resolve().parents[3]
SOURCE = PROJECT / "Assets" / "Audio" / "Studio"
MANIFEST = SOURCE / "manifest.json"
RATE = 48000

# cue -> (Kenney stem, target peak dBFS of the cue it replaces)
REPLACEMENTS = {
    "Hover": ("tick_004", -19.0),
    "Click": ("click_001", -10.0),
    "Selection": ("select_003", -12.0),
    "OrderAccepted": ("confirmation_001", -10.0),
    "OrderRejected": ("error_004", -8.0),
    "Focus": ("tick_001", -20.0),
    "Close": ("back_003", -14.0),
}


def convert(ogg: Path, out: Path, peak_dbfs: float) -> tuple[int, float, float]:
    # Decode straight into the delivered file, then rewrite it from memory.
    subprocess.run(
        ["ffmpeg", "-v", "error", "-y", "-i", str(ogg), "-ac", "1", "-ar", str(RATE),
         "-c:a", "pcm_s16le", str(out)],
        check=True,
    )
    with wave.open(str(out), "rb") as wav:
        samples = np.frombuffer(wav.readframes(wav.getnframes()), dtype="<i2").astype(np.float64)
    # 3 ms raised-cosine edges first: a hard start on a one-shot clicks in the mix.
    # Normalising afterwards keeps the requested peak exact, even when the loudest
    # sample sits in the first millisecond of the file.
    edge = min(int(RATE * 0.003), samples.size // 2)
    ramp = 0.5 - 0.5 * np.cos(np.linspace(0.0, np.pi, edge))
    samples[:edge] *= ramp
    samples[-edge:] *= ramp[::-1]
    peak = float(np.max(np.abs(samples))) if samples.size else 0.0
    if peak < 1.0:
        raise RuntimeError(f"{out.name} is silent")
    samples *= 32767.0 * (10.0 ** (peak_dbfs / 20.0)) / peak
    pcm = np.clip(np.rint(samples), -32768, 32767).astype("<i2")
    with wave.open(str(out), "wb") as wav:
        wav.setnchannels(1)
        wav.setsampwidth(2)
        wav.setframerate(RATE)
        wav.writeframes(pcm.tobytes())
    values = pcm.astype(np.float64) / 32768.0
    peak_db = 20.0 * np.log10(max(float(np.max(np.abs(values))), 1e-9))
    rms_db = 20.0 * np.log10(max(float(np.sqrt(np.mean(values ** 2))), 1e-9))
    return int(pcm.size), round(peak_db, 5), round(rms_db, 5)


def main() -> None:
    kenney = Path(sys.argv[1]) if len(sys.argv) > 1 else Path(
        r"C:\Users\HP\Downloads\kenney_interface-sounds\Audio")
    manifest = json.loads(MANIFEST.read_text(encoding="utf-8"))
    clips = {clip["cue"]: clip for clip in manifest["clips"]}
    order = list(REPLACEMENTS)
    for cue, (stem, peak_dbfs) in REPLACEMENTS.items():
        ogg = kenney / f"{stem}.ogg"
        if not ogg.is_file():
            raise RuntimeError(f"missing source {ogg}")
        clip = clips.get(cue)
        if clip is None:
            # A newly introduced interface cue is inserted where it sits in the enum
            # order, so the manifest stays a one-to-one description of the cue table.
            name = f"S_{cue}"
            clip = {
                "cue": cue, "name": name, "file": f"{name}.wav", "group": "ui",
                "assetPath": f"/Game/Pax/Audio/Studio/{name}.{name}", "loop": False,
            }
            earlier = order[:order.index(cue)]
            position = max((index for index, row in enumerate(manifest["clips"])
                            if row["cue"] in earlier), default=-1) + 1
            manifest["clips"].insert(position, clip)
            clips[cue] = clip
        target = SOURCE / clip["file"]
        if (clip.get("source") == f"kenney_interface-sounds/{stem}.ogg" and target.is_file()
                and clip.get("sha256") == hashlib.sha256(target.read_bytes()).hexdigest()):
            print(f"{cue:14s} {clip['durationSeconds']:.3f}s (unchanged)")
            continue
        frames, peak, rms = convert(ogg, target, peak_dbfs)
        clip.update({
            "sha256": hashlib.sha256(target.read_bytes()).hexdigest(),
            "sampleRate": RATE,
            "channels": 1,
            "frames": frames,
            "durationSeconds": round(frames / RATE, 6),
            "peakDbfs": peak,
            "rmsDbfs": rms,
            "source": f"kenney_interface-sounds/{stem}.ogg",
            "license": "CC0 1.0 (Kenney, Interface Sounds)",
        })
        print(f"{cue:14s} {clip['durationSeconds']:.3f}s")
    manifest["bytes"] = sum(clip["frames"] * clip["channels"] * 2 for clip in manifest["clips"])
    manifest["provenance"] = (
        "Original, sample-free procedural synthesis for Pax Aeterna, except the seven interface "
        "cues (Hover, Click, Selection, OrderAccepted, OrderRejected, Focus, Close), which are "
        "Kenney Interface Sounds (CC0 1.0), re-normalised to the level of the cue they replace; "
        "S_TitleSpace is the user-provided main menu loop, seam-crossfaded to 12.215 s")
    MANIFEST.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")


if __name__ == "__main__":
    main()
