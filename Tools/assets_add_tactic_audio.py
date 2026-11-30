"""Add the tactical, ability and campaign-outcome one-shots to the studio set.

This is deliberately additive: every existing clip is hash-checked against the
manifest but never rewritten. The four stance signatures are short, quiet and
mono so they can sit under combat; victory/defeat are longer notifications.
No recordings or external samples are used.
"""

from __future__ import annotations

import hashlib
import json
import math
import sys
import wave
from dataclasses import dataclass
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "Tools"))
from assets_generate_studio_audio import Patch, RATE, amp, db, edge, pcm, save_wav  # noqa: E402

SOURCE = ROOT / "Assets" / "Audio" / "Studio"
MANIFEST = SOURCE / "manifest.json"
ASSET_ROOT = "/Game/Pax/Audio/Studio"
MAX_SOURCE_BYTES = 16 * 1024 * 1024


@dataclass(frozen=True)
class Cue:
    name: str
    group: str
    seconds: float
    peak: float
    seed: int


CUES = (
    Cue("TacticHold", "tactical", 0.42, -16.0, 910_001),
    Cue("TacticBreakthrough", "tactical", 0.52, -15.5, 910_002),
    Cue("TacticShield", "tactical", 0.50, -16.0, 910_003),
    Cue("TacticKeepRange", "tactical", 0.48, -17.0, 910_004),
    Cue("Ability", "ability", 0.72, -13.0, 910_005),
    Cue("Victory", "outcome", 1.25, -11.0, 910_006),
    Cue("Defeat", "outcome", 1.20, -12.0, 910_007),
)


def render_hold(p: Patch) -> None:
    p.air(0, 0.30, 120, 1200, 0.004, 0.055, 0.12)
    p.strike(0, 0.36, 146, 0.075, 0.55, ratios=(1, 1.48, 2.06))
    p.strike(0.018, 0.32, 219, 0.060, 0.24)
    p.gliss(0.012, 0.30, 98, 92, 0.012, 0.08, 0.18)


def render_breakthrough(p: Patch) -> None:
    p.air(0, 0.46, 120, 5200, 0.012, 0.09, 0.24)
    p.gliss(0, 0.48, 120, 540, 0.028, 0.12, 0.52, tau=0.13, harmonics=0.28)
    p.gliss(0.060, 0.40, 240, 780, 0.010, 0.10, 0.18, tau=0.09)
    p.strike(0, 0.28, 92, 0.060, 0.26)


def render_shield(p: Patch) -> None:
    p.air(0, 0.42, 600, 7000, 0.004, 0.080, 0.20)
    p.gliss(0, 0.44, 520, 880, 0.018, 0.14, 0.32, tau=0.10, harmonics=0.22)
    p.strike(0.020, 0.40, 660, 0.12, 0.18, ratios=(1, 1.5, 2.01, 3.0))
    p.gliss(0.080, 0.34, 1760, 1320, 0.020, 0.09, 0.10)


def render_keep_range(p: Patch) -> None:
    p.air(0, 0.055, 900, 6500, 0.002, 0.010, 0.16)
    p.gliss(0, 0.22, 1180, 620, 0.003, 0.060, 0.42, tau=0.03, harmonics=0.12)
    p.strike(0, 0.18, 930, 0.050, 0.20)
    p.gliss(0.160, 0.28, 880, 660, 0.010, 0.070, 0.14)


def render_ability(p: Patch) -> None:
    p.air(0, 0.55, 300, 6000, 0.010, 0.10, 0.12)
    p.gliss(0, 0.60, 110, 130, 0.020, 0.18, 0.29, harmonics=0.18)
    p.notes("glass", 0.035, 0.110, [0, 7, 12, 16], 0.25)
    p.gliss(0.300, 0.38, 392, 523, 0.018, 0.13, 0.16)


def render_victory(p: Patch) -> None:
    p.air(0, 0.95, 180, 5200, 0.020, 0.26, 0.10)
    p.gliss(0, 1.18, 98, 98, 0.090, 0.40, 0.22, harmonics=0.18)
    p.notes("brass", 0, 0.160, [0, 4, 7, 12], 0.30)
    p.notes("glass", 0.36, 0.140, [16, 19, 24], 0.18)
    p.strike(0.60, 0.60, 196, 0.18, 0.20, ratios=(1, 1.5, 2.0))


def render_defeat(p: Patch) -> None:
    p.air(0, 0.90, 75, 2100, 0.025, 0.30, 0.14)
    p.gliss(0, 1.10, 220, 110, 0.050, 0.40, 0.35, harmonics=0.22)
    p.notes("brass", 0.08, 0.180, [7, 3, 0, -5], 0.25)
    p.strike(0.58, 0.52, 82, 0.18, 0.28, ratios=(1, 1.31, 2.07))


BUILDERS = {
    "TacticHold": render_hold,
    "TacticBreakthrough": render_breakthrough,
    "TacticShield": render_shield,
    "TacticKeepRange": render_keep_range,
    "Ability": render_ability,
    "Victory": render_victory,
    "Defeat": render_defeat,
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
    name = f"S_{cue.name}"
    return {
        "cue": cue.name,
        "name": name,
        "file": path.name,
        "group": cue.group,
        "assetPath": f"{ASSET_ROOT}/{name}.{name}",
        "sha256": hashlib.sha256(path.read_bytes()).hexdigest(),
        "sampleRate": RATE,
        "channels": 1,
        "frames": frames,
        "durationSeconds": frames / RATE,
        "peakDbfs": round(peak, 5),
        "rmsDbfs": round(rms, 5),
        "loop": False,
    }


def main() -> None:
    manifest = json.loads(MANIFEST.read_text(encoding="utf-8"))
    if manifest.get("schema") != "pax-studio-audio-v1" or manifest.get("sampleRate") != RATE:
        raise ValueError("Unexpected studio manifest")
    old = manifest["clips"]
    for clip in old:
        path = SOURCE / clip["file"]
        if not path.is_file() or hashlib.sha256(path.read_bytes()).hexdigest() != clip["sha256"]:
            raise ValueError(f"Existing delivered cue changed: {clip['cue']}")

    names = {cue.name for cue in CUES}
    if len(names) != len(CUES):
        raise ValueError("Duplicate new cue name")
    if names & {clip["cue"] for clip in old}:
        raise ValueError("A new cue name already exists in the delivered manifest")

    rows = []
    for cue in CUES:
        samples = render(cue)
        path = SOURCE / f"S_{cue.name}.wav"
        save_wav(path, samples)
        rows.append(inspect(cue, path))

    manifest["clips"] = old + rows
    total = sum((SOURCE / clip["file"]).stat().st_size for clip in manifest["clips"])
    if total > MAX_SOURCE_BYTES:
        raise ValueError("Source WAV payload exceeds the shipping budget")
    manifest["bytes"] = total
    manifest["numpyVersion"] = np.__version__
    provenance = manifest.get("provenance", "")
    if "tactical, ability and outcome" not in provenance:
        manifest["provenance"] = provenance + (
            "; tactical, ability and outcome signatures are original, sample-free procedural synthesis"
        )
    MANIFEST.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(f"Added {len(rows)} cues; verified {len(old)} delivered cues; {total:,} bytes")


if __name__ == "__main__":
    main()
