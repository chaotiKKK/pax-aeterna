"""Replace the four tactical stance cues with original confirmation signatures.

The four stance sounds are acknowledgements, not combat impacts. They are
deliberately tonal, have a soft attack and contain no noise burst or struck
transient. This matters most for ``TacticShield``: activating the formation
must read as a calm, luminous confirmation instead of a projectile hit.

Only the four tactical WAVs and their manifest rows change. Every other
delivered studio clip is hash-checked and left untouched. No recordings or
external samples are used.
"""

from __future__ import annotations

import hashlib
import json
import sys
import wave
from dataclasses import dataclass
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "Tools"))
from assets_generate_studio_audio import Patch, RATE, amp, db, edge, save_wav  # noqa: E402

SOURCE = ROOT / "Assets" / "Audio" / "Studio"
MANIFEST = SOURCE / "manifest.json"
ASSET_ROOT = "/Game/Pax/Audio/Studio"


@dataclass(frozen=True)
class Cue:
    name: str
    seconds: float
    peak: float
    seed: int


CUES = (
    # Low, settled fifth: the line is planted, not struck.
    Cue("TacticHold", 0.42, -16.0, 920_001),
    # Rising third and fifth: forward intent expressed as a short motif.
    Cue("TacticBreakthrough", 0.52, -15.5, 920_002),
    # Wide, slowly swelling major triad: protection coming up, never an impact.
    Cue("TacticShield", 0.50, -16.0, 920_003),
    # A light descending sonar figure: distance kept, no weapon discharge.
    Cue("TacticKeepRange", 0.48, -17.0, 920_004),
)


def render_hold(p: Patch) -> None:
    # Three soft, stable voices with a long attack. Deliberately no air/strike
    # layer, so the cue cannot be mistaken for a hull or shield hit.
    p.gliss(0.000, 0.34, 174.61, 174.61, 0.030, 0.20, 0.34, tau=0.18, harmonics=0.035)
    p.gliss(0.075, 0.31, 261.63, 261.63, 0.034, 0.18, 0.22, tau=0.18, harmonics=0.025)
    p.gliss(0.150, 0.28, 349.23, 349.23, 0.038, 0.16, 0.14, tau=0.18, harmonics=0.020)


def render_breakthrough(p: Patch) -> None:
    # Three rounded rising notes, legato enough to be a confirmation and not a
    # weapon report. No struck transient and no broadband noise.
    p.gliss(0.000, 0.30, 196.00, 196.00, 0.016, 0.14, 0.34, tau=0.12, harmonics=0.045)
    p.gliss(0.105, 0.29, 246.94, 246.94, 0.016, 0.13, 0.28, tau=0.12, harmonics=0.040)
    p.gliss(0.210, 0.31, 329.63, 329.63, 0.018, 0.15, 0.22, tau=0.14, harmonics=0.035)


def render_shield(p: Patch) -> None:
    # A slowly opening major triad. The first 50% of the peak is reached only
    # after the slow attacks, which is the audible opposite of an impact.
    p.gliss(0.000, 0.48, 392.00, 392.00, 0.070, 0.28, 0.22, tau=0.22, harmonics=0.030)
    p.gliss(0.030, 0.46, 493.88, 493.88, 0.078, 0.26, 0.18, tau=0.22, harmonics=0.025)
    p.gliss(0.060, 0.44, 587.33, 587.33, 0.086, 0.24, 0.14, tau=0.22, harmonics=0.020)
    p.gliss(0.120, 0.34, 783.99, 783.99, 0.095, 0.18, 0.08, tau=0.24, harmonics=0.015)


def render_keep_range(p: Patch) -> None:
    # A soft descending two-note sonar: spatial intent, not a projectile.
    p.gliss(0.000, 0.26, 659.25, 587.33, 0.024, 0.13, 0.28, tau=0.10, harmonics=0.030)
    p.gliss(0.115, 0.27, 493.88, 440.00, 0.026, 0.13, 0.22, tau=0.10, harmonics=0.025)
    p.gliss(0.230, 0.25, 392.00, 349.23, 0.030, 0.12, 0.13, tau=0.10, harmonics=0.020)


BUILDERS = {
    "TacticHold": render_hold,
    "TacticBreakthrough": render_breakthrough,
    "TacticShield": render_shield,
    "TacticKeepRange": render_keep_range,
}


def render(cue: Cue) -> np.ndarray:
    patch = Patch(cue.seconds, cue.seed)
    BUILDERS[cue.name](patch)
    samples = patch.samples
    t = np.arange(len(samples)) / RATE
    samples *= edge(t / 0.0025) * edge((cue.seconds - 1 / RATE - t) / 0.019)
    peak = float(np.max(np.abs(samples)))
    if not np.isfinite(samples).all() or peak < 0.01:
        raise ValueError(f"Silent or invalid cue: {cue.name}")
    samples = np.tanh(samples / peak * 0.60)
    return samples * (amp(cue.peak) / np.max(np.abs(samples)))


def inspect(cue: Cue, path: Path) -> dict:
    with wave.open(str(path), "rb") as source:
        channels = source.getnchannels()
        frames = source.getnframes()
        if channels != 1 or source.getsampwidth() != 2 or source.getframerate() != RATE:
            raise ValueError(f"Unexpected PCM parameters: {path}")
        if frames != round(cue.seconds * RATE):
            raise ValueError(f"Unexpected frame length: {path}")
        decoded = np.frombuffer(source.readframes(frames), dtype="<i2").reshape(-1, 1)
    values = decoded.astype(np.float64) / 32768
    peak = db(float(np.max(np.abs(values))))
    rms = db(float(np.sqrt(np.mean(values ** 2))))
    if abs(peak - cue.peak) > 0.015 or not -46 < rms <= peak - 3:
        raise ValueError(f"Out-of-policy level ({peak:.2f}, RMS {rms:.2f}): {path}")
    if np.max(np.abs(np.mean(values, axis=0))) > 0.009:
        raise ValueError(f"DC offset exceeds policy: {path}")
    if np.any(values[0]) or np.any(values[-1]):
        raise ValueError(f"One-shot boundary is not silent: {path}")
    envelope = np.abs(values[:, 0])
    threshold = float(np.max(envelope)) * 0.5
    attack_frames = int(np.argmax(envelope >= threshold))
    name = f"S_{cue.name}"
    return {
        "cue": cue.name,
        "name": name,
        "file": path.name,
        "group": "tactical",
        "role": "confirmation",
        "assetPath": f"{ASSET_ROOT}/{name}.{name}",
        "sha256": hashlib.sha256(path.read_bytes()).hexdigest(),
        "sampleRate": RATE,
        "channels": 1,
        "frames": frames,
        "durationSeconds": frames / RATE,
        "peakDbfs": round(peak, 5),
        "rmsDbfs": round(rms, 5),
        "attackMilliseconds": round(attack_frames / RATE * 1000.0, 3),
        "loop": False,
    }


def main() -> None:
    manifest = json.loads(MANIFEST.read_text(encoding="utf-8"))
    if manifest.get("schema") != "pax-studio-audio-v1" or manifest.get("sampleRate") != RATE:
        raise ValueError("Unexpected studio manifest")
    clips = manifest["clips"]
    old_by_name = {clip["cue"]: clip for clip in clips}
    names = {cue.name for cue in CUES}
    if len(names) != len(CUES) or not names.issubset(old_by_name):
        raise ValueError("The four tactical cues are not all present in the studio manifest")

    # Every untouched delivered clip stays byte-identical.
    for clip in clips:
        if clip["cue"] in names:
            continue
        path = SOURCE / clip["file"]
        if not path.is_file() or hashlib.sha256(path.read_bytes()).hexdigest() != clip["sha256"]:
            raise ValueError(f"Existing delivered cue changed: {clip['cue']}")

    replacements = {}
    for cue in CUES:
        old = old_by_name[cue.name]
        old_path = SOURCE / old["file"]
        if not old_path.is_file():
            raise ValueError(f"Tactical source is missing: {cue.name}")
        samples = render(cue)
        path = SOURCE / f"S_{cue.name}.wav"
        save_wav(path, samples)
        replacements[cue.name] = inspect(cue, path)

    for index, clip in enumerate(clips):
        if clip["cue"] in replacements:
            clips[index] = replacements[clip["cue"]]
    total = sum((SOURCE / clip["file"]).stat().st_size for clip in clips)
    manifest["bytes"] = total
    manifest["numpyVersion"] = np.__version__
    provenance = manifest.get("provenance", "")
    if "tactical confirmation" not in provenance:
        manifest["provenance"] = provenance + (
            "; tactical stance sounds are original sample-free confirmation cues, not impact remaps"
        )
    MANIFEST.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(f"Replaced {len(replacements)} tactical confirmation cues; {total:,} bytes")


if __name__ == "__main__":
    main()
