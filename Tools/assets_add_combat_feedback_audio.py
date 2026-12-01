"""Add the three missing in-combat answer cues.

The roster is append-only: every already delivered clip is verified by SHA-256
and never rewritten. The new signatures are original, sample-free synthesis and
are appended after the existing manifest rows so the runtime enum stays stable.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import sys
from dataclasses import dataclass
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "Tools"))
from assets_generate_studio_audio import (  # noqa: E402
    RATE, Patch, amp, edge, save_wav,
)

SOURCE = ROOT / "Assets" / "Audio" / "Studio"
MANIFEST = SOURCE / "manifest.json"
ASSET_ROOT = "/Game/Pax/Audio/Studio"
MAX_SOURCE_BYTES = 24 * 1024 * 1024


@dataclass(frozen=True)
class Cue:
    name: str
    group: str
    seconds: float
    peak: float
    seed: int


CUES = (
    Cue("Miss", "combat", 0.24, -8.5, 942_001),
    Cue("ShieldAdaptation", "combat", 0.62, -8.0, 942_002),
    Cue("AmmoLow", "combat", 0.36, -8.5, 942_003),
)


def render_miss(p: Patch) -> None:
    # A shot that passes by: air and a falling band, but no impact body. This
    # must not borrow the hull thud or the dry magazine mechanism.
    p.air(0, 0.20, 1200, 6400, 0.010, 0.040, 0.22)
    p.gliss(0, 0.23, 920, 240, 0.012, 0.055, 0.20, tau=0.035, harmonics=0.10)
    p.gliss(0.045, 0.18, 360, 120, 0.008, 0.040, 0.14, tau=0.03, harmonics=0.18)


def render_shield_adaptation(p: Patch) -> None:
    # A short learning motif: the barrier's answer rises and resolves upward.
    # It is deliberately different from ShieldRecharge, which restores a barrier.
    p.air(0, 0.56, 520, 9000, 0.010, 0.11, 0.10)
    p.gliss(0, 0.58, 196, 392, 0.020, 0.16, 0.26, tau=0.12, harmonics=0.16)
    p.gliss(0.10, 0.50, 392, 588, 0.018, 0.14, 0.20, tau=0.10, harmonics=0.14)
    p.notes("glass", 0.12, 0.075, [7, 12], 0.14)
    p.strike(0.30, 0.20, 880, 0.045, 0.12, ratios=(1, 1.5, 2.2))


def render_ammo_low(p: Patch) -> None:
    # A low-feed warning: one metallic clack, a descending answer and a second
    # smaller mechanism tick. EmptyMagazine stays the final, harsher dry clack.
    p.air(0, 0.24, 300, 4400, 0.0015, 0.020, 0.25)
    p.strike(0, 0.28, 190, 0.040, 0.36, ratios=(1, 1.6, 2.4))
    p.gliss(0.02, 0.30, 280, 130, 0.004, 0.070, 0.22, tau=0.04, harmonics=0.20)
    p.strike(0.15, 0.18, 140, 0.030, 0.20, ratios=(1, 1.4, 2.1))


def render(cue: Cue) -> np.ndarray:
    patch = Patch(cue.seconds, cue.seed)
    builders = {
        "Miss": render_miss,
        "ShieldAdaptation": render_shield_adaptation,
        "AmmoLow": render_ammo_low,
    }
    builders[cue.name](patch)
    samples = patch.samples
    t = np.arange(len(samples)) / RATE
    samples *= edge(t / 0.0025) * edge((cue.seconds - 1 / RATE - t) / 0.019)
    peak = float(np.max(np.abs(samples)))
    if not np.isfinite(samples).all() or peak < 0.01:
        raise ValueError(f"Silent or invalid cue: {cue.name}")
    samples = np.tanh(samples / peak * 0.60)
    return samples * (amp(cue.peak) / np.max(np.abs(samples)))


def inspect(cue: Cue, path: Path) -> dict:
    import wave

    with wave.open(str(path), "rb") as source:
        channels = source.getnchannels()
        frames = source.getnframes()
        if channels != 1 or source.getsampwidth() != 2 or source.getframerate() != RATE:
            raise ValueError(f"Unexpected PCM parameters: {path}")
        if frames != round(cue.seconds * RATE):
            raise ValueError(f"Unexpected frame length: {path}")
        decoded = np.frombuffer(source.readframes(frames), dtype="<i2").reshape(-1, channels)
    values = decoded.astype(np.float64) / 32768
    peak = 20 * np.log10(max(float(np.max(np.abs(values))), 1e-12))
    rms = 20 * np.log10(max(float(np.sqrt(np.mean(values ** 2))), 1e-12))
    if abs(peak - cue.peak) > 0.015 or not -46 < rms <= peak - 3:
        raise ValueError(f"Out-of-policy level ({peak:.2f}, RMS {rms:.2f}): {path}")
    if np.max(np.abs(np.mean(values, axis=0))) > 0.009:
        raise ValueError(f"DC offset exceeds policy: {path}")
    if np.any(values[0]) or np.any(values[-1]):
        raise ValueError(f"One-shot boundary is not silent: {path}")
    name = f"S_{cue.name}"
    return {
        "cue": cue.name, "name": name, "file": path.name, "group": cue.group,
        "assetPath": f"{ASSET_ROOT}/{name}.{name}",
        "sha256": hashlib.sha256(path.read_bytes()).hexdigest(),
        "sampleRate": RATE, "channels": channels, "frames": frames,
        "durationSeconds": frames / RATE, "peakDbfs": round(float(peak), 5),
        "rmsDbfs": round(float(rms), 5), "loop": False,
    }


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--verify-only", action="store_true")
    args = parser.parse_args()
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
        raise ValueError("The additive cue roster has duplicate names")
    old_by_name = {clip["cue"]: clip for clip in old}
    if args.verify_only:
        missing = names - set(old_by_name)
        if missing:
            raise ValueError(f"New cues are absent from the manifest: {sorted(missing)}")
    elif names & set(old_by_name):
        raise ValueError("A new cue name already exists in the delivered manifest")

    rows = []
    for cue in CUES:
        path = SOURCE / f"S_{cue.name}.wav"
        if not args.verify_only:
            save_wav(path, render(cue))
        row = inspect(cue, path)
        existing = old_by_name.get(cue.name)
        if existing is not None and existing != row:
            raise ValueError(f"Delivered additive cue differs from manifest: {cue.name}")
        rows.append(row)

    if args.verify_only:
        print(f"Verified {len(rows)} in-combat answer cues against their manifest rows")
        return

    manifest["clips"] = old + rows
    total = sum((SOURCE / clip["file"]).stat().st_size for clip in manifest["clips"])
    if total > MAX_SOURCE_BYTES:
        raise ValueError("Source WAV payload exceeds the shipping budget")
    manifest["bytes"] = total
    manifest["numpyVersion"] = np.__version__
    provenance = manifest.get("provenance", "")
    addition = "miss, shield-adaptation and low-ammo answers are original, sample-free procedural synthesis"
    if "low-ammo answers" not in provenance:
        manifest["provenance"] = f"{provenance}; {addition}"
    MANIFEST.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(f"Added {len(rows)} in-combat answer cues; verified {len(old)} delivered cues; {total:,} bytes")


if __name__ == "__main__":
    main()