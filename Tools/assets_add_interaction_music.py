"""Add interaction, round, tactic-clash and second music-layer cues.

The additions are generated from seeded synthesis, checked against the delivered
manifest, and appended in runtime enum order. Existing clips are never rewritten.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import sys
import wave
from dataclasses import dataclass
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[1]
sys.path.insert(0, str(ROOT / "Tools"))
from assets_generate_studio_audio import (  # noqa: E402
    RATE, Patch, amp, band_noise, db, edge, pcm, save_wav,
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
    loop: bool = False
    seed: int = 0


CUES = (
    Cue("Confirm", "ui", 0.22, -12.0, False, 920_001),
    Cue("Cancel", "ui", 0.18, -14.0, False, 920_002),
    Cue("Error", "ui", 0.34, -10.0, False, 920_003),
    Cue("Warning", "ui", 0.28, -12.0, False, 920_004),
    Cue("RaceSelect", "ui", 0.58, -12.0, False, 920_005),
    Cue("RoundStart", "notification", 0.54, -9.0, False, 920_006),
    Cue("TacticClashCounter", "tactical-clash", 0.64, -9.5, False, 920_007),
    Cue("TacticClashBreakthrough", "tactical-clash", 0.62, -8.5, False, 920_008),
    Cue("TacticClashStalemate", "tactical-clash", 0.66, -10.0, False, 920_009),
    Cue("TacticClashDistance", "tactical-clash", 0.60, -10.5, False, 920_010),
    Cue("MusicGalaxy", "music", 20.0, -20.0, True, 920_011),
    Cue("MusicTension", "music", 20.0, -19.0, True, 920_012),
)


def render_confirm(p: Patch) -> None:
    p.air(0, 0.12, 900, 6200, 0.002, 0.020, 0.11)
    p.notes("glass", 0, 0.064, [0, 7], 0.32)
    p.gliss(0.070, 0.14, 392, 523, 0.008, 0.050, 0.18, harmonics=0.13)


def render_cancel(p: Patch) -> None:
    p.air(0, 0.14, 180, 2100, 0.004, 0.035, 0.16)
    p.gliss(0, 0.16, 523, 294, 0.006, 0.055, 0.34, tau=0.05, harmonics=0.10)
    p.strike(0.080, 0.10, 147, 0.040, 0.18)


def render_error(p: Patch) -> None:
    p.air(0, 0.28, 90, 1300, 0.005, 0.070, 0.18)
    p.gliss(0, 0.30, 147, 110, 0.008, 0.105, 0.40, tau=0.07, harmonics=0.34)
    p.gliss(0.014, 0.30, 156, 116, 0.008, 0.105, 0.30, tau=0.07, harmonics=0.28)
    p.strike(0.080, 0.22, 82, 0.060, 0.24, ratios=(1, 1.37, 2.13))


def render_warning(p: Patch) -> None:
    p.air(0, 0.22, 400, 4200, 0.004, 0.040, 0.14)
    p.gliss(0, 0.12, 740, 760, 0.008, 0.040, 0.31, harmonics=0.12)
    p.gliss(0.135, 0.12, 740, 760, 0.008, 0.040, 0.31, harmonics=0.12)


def render_race_select(p: Patch) -> None:
    p.air(0, 0.48, 280, 5600, 0.018, 0.110, 0.11)
    p.notes("glass", 0.018, 0.072, [0, 5, 9, 12], 0.22)
    p.notes("brass", 0.080, 0.090, [0, 7, 12], 0.16)
    p.gliss(0.250, 0.30, 98, 147, 0.018, 0.110, 0.22, harmonics=0.20)


def render_round_start(p: Patch) -> None:
    p.air(0, 0.44, 75, 3300, 0.006, 0.090, 0.23)
    p.strike(0, 0.36, 82, 0.085, 0.52, ratios=(1, 1.45, 2.18))
    p.gliss(0.070, 0.34, 294, 440, 0.020, 0.100, 0.20, harmonics=0.17)
    p.gliss(0.240, 0.24, 587, 440, 0.008, 0.070, 0.12, harmonics=0.10)


def render_counter(p: Patch) -> None:
    p.air(0, 0.24, 210, 5200, 0.010, 0.055, 0.25)
    p.gliss(0, 0.34, 620, 155, 0.006, 0.110, 0.43, tau=0.055, harmonics=0.26)
    p.strike(0.105, 0.36, 220, 0.095, 0.35, ratios=(1, 1.51, 2.37, 3.11))
    p.gliss(0.180, 0.30, 330, 294, 0.010, 0.100, 0.18, harmonics=0.12)


def render_breakthrough_clash(p: Patch) -> None:
    p.air(0, 0.48, 95, 6500, 0.008, 0.075, 0.31)
    p.gliss(0, 0.52, 73, 294, 0.015, 0.120, 0.48, tau=0.13, harmonics=0.34)
    p.strike(0.176, 0.30, 110, 0.070, 0.42)
    p.gliss(0.205, 0.34, 440, 174, 0.008, 0.090, 0.22, harmonics=0.20)


def render_stalemate(p: Patch) -> None:
    p.air(0, 0.54, 55, 950, 0.020, 0.180, 0.24)
    p.gliss(0, 0.60, 98, 98, 0.050, 0.220, 0.35, harmonics=0.26)
    p.gliss(0.012, 0.57, 104, 102, 0.040, 0.200, 0.22, harmonics=0.19)
    p.strike(0.150, 0.32, 65, 0.080, 0.20, ratios=(1, 1.31, 1.94))


def render_distance(p: Patch) -> None:
    p.air(0, 0.50, 540, 7600, 0.010, 0.090, 0.20)
    p.gliss(0, 0.44, 1760, 1320, 0.006, 0.100, 0.39, tau=0.055, harmonics=0.10)
    p.strike(0.046, 0.28, 880, 0.065, 0.16)
    p.gliss(0.205, 0.32, 880, 659, 0.015, 0.090, 0.17, harmonics=0.08)


def loop_music(cue: Cue) -> np.ndarray:
    count = round(cue.seconds * RATE)
    cycle = np.arange(count) / count
    rng = np.random.default_rng(cue.seed)

    def tone(hz: float, phase: float = 0.0) -> np.ndarray:
        return np.sin(2 * np.pi * round(hz * cue.seconds) * cycle + phase)

    if cue.name == "MusicGalaxy":
        # A slow, wide travel bed with a pentatonic upper layer. Every oscillator
        # completes an integer number of cycles over the loop, so the seam is real.
        breathe = 0.68 + 0.18 * np.cos(2 * np.pi * cycle) + 0.06 * np.sin(4 * np.pi * cycle)
        low = 0.18 * tone(49.0, 0.4) + 0.10 * tone(73.5, 1.6) + 0.07 * tone(98.0, 2.1)
        mid = 0.065 * tone(196.0, 0.2) + 0.050 * tone(220.0, 1.7) + 0.038 * tone(293.66, 2.8)
        high = 0.028 * tone(392.0, 0.9) + 0.022 * tone(440.0, 2.2) + 0.016 * tone(587.33, 1.4)
        body = band_noise(count, 42, 760, rng) * 0.20 * breathe + low + mid * breathe + high * (0.7 + 0.3 * breathe)
        side = band_noise(count, 130, 2200, rng) * 0.065 + 0.052 * tone(196.0, 2.4) * breathe
        gate = edge((cycle - 0.004) / 0.012) * edge((1.0 - cycle) / 0.012)
        return np.column_stack((body + side, body - side)) * gate[:, None]
    elif cue.name == "MusicTension":
        # A deliberate 1.5 Hz pulse with low brass and a metallic upper edge. The
        # pulse count is integral (30 over 20 s), preserving the loop seam.
        pulse = (0.55 + 0.45 * np.cos(2 * np.pi * 30 * cycle)) ** 2
        low = 0.22 * tone(55.0, 0.2) + 0.14 * tone(82.5, 1.2) + 0.10 * tone(110.0, 2.0)
        stab = 0.10 * tone(220.0, 0.7) * (0.35 + 0.65 * pulse)
        metal = band_noise(count, 900, 5200, rng) * 0.045 * pulse
        body = (low + stab) * (0.72 + 0.28 * pulse) + band_noise(count, 60, 900, rng) * 0.13
        side = metal + band_noise(count, 160, 1800, rng) * 0.055 + 0.040 * tone(330.0, 1.8) * pulse
        gate = edge((cycle - 0.002) / 0.010) * edge((1.0 - cycle) / 0.010)
        return np.column_stack((body + side, body - side * 0.82)) * gate[:, None]
    raise ValueError(cue.name)


def render(cue: Cue) -> np.ndarray:
    if cue.loop:
        samples = loop_music(cue)
    else:
        patch = Patch(cue.seconds, cue.seed)
        builders = {
            "Confirm": render_confirm,
            "Cancel": render_cancel,
            "Error": render_error,
            "Warning": render_warning,
            "RaceSelect": render_race_select,
            "RoundStart": render_round_start,
            "TacticClashCounter": render_counter,
            "TacticClashBreakthrough": render_breakthrough_clash,
            "TacticClashStalemate": render_stalemate,
            "TacticClashDistance": render_distance,
        }
        builders[cue.name](patch)
        samples = patch.samples
        t = np.arange(len(samples)) / RATE
        samples *= edge(t / 0.0025) * edge((cue.seconds - 1 / RATE - t) / 0.019)
    peak = float(np.max(np.abs(samples)))
    if not np.isfinite(samples).all() or peak < 0.01:
        raise ValueError(f"Silent or invalid cue: {cue.name}")
    if not cue.loop:
        samples = np.tanh(samples / peak * 0.60)
    return samples * (amp(cue.peak) / np.max(np.abs(samples)))


def inspect(cue: Cue, path: Path) -> dict:
    with wave.open(str(path), "rb") as source:
        channels = source.getnchannels()
        frames = source.getnframes()
        if channels != (2 if cue.loop else 1) or source.getsampwidth() != 2 or source.getframerate() != RATE:
            raise ValueError(f"Unexpected PCM parameters: {path}")
        if frames != round(cue.seconds * RATE):
            raise ValueError(f"Unexpected frame length: {path}")
        decoded = np.frombuffer(source.readframes(frames), dtype="<i2").reshape(-1, channels)
    values = decoded.astype(np.float64) / 32768
    peak = db(float(np.max(np.abs(values))))
    rms = db(float(np.sqrt(np.mean(values ** 2))))
    if abs(peak - cue.peak) > 0.015 or not -46 < rms <= peak - 3:
        raise ValueError(f"Out-of-policy level ({peak:.2f}, RMS {rms:.2f}): {path}")
    if np.max(np.abs(np.mean(values, axis=0))) > 0.009:
        raise ValueError(f"DC offset exceeds policy: {path}")
    if not cue.loop and (np.any(values[0]) or np.any(values[-1])):
        raise ValueError(f"One-shot boundary is not silent: {path}")
    name = f"S_{cue.name}"
    row = {
        "cue": cue.name, "name": name, "file": path.name, "group": cue.group,
        "assetPath": f"{ASSET_ROOT}/{name}.{name}",
        "sha256": hashlib.sha256(path.read_bytes()).hexdigest(),
        "sampleRate": RATE, "channels": channels, "frames": frames,
        "durationSeconds": frames / RATE, "peakDbfs": round(peak, 5),
        "rmsDbfs": round(rms, 5), "loop": cue.loop,
    }
    if cue.loop:
        seam = float(np.max(np.abs(values[0] - values[-1])))
        continuity = float(np.max(np.abs((values[0] - values[-1]) - (values[1] - values[-2]) / 3)))
        if seam > 0.008 or continuity > 0.00045:
            raise ValueError(f"Loop seam exceeds policy ({seam:.6f}, {continuity:.6f}): {path}")
        row["seamDelta"] = round(seam, 7)
        row["seamSlopeDifference"] = round(continuity, 7)
    return row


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
    old_names = {clip["cue"] for clip in old}
    if len(names) != len(CUES):
        raise ValueError("The additive cue roster has duplicate names")
    if not args.verify_only and names & old_names:
        raise ValueError("A new cue name already exists in the delivered manifest")

    rows = []
    for cue in CUES:
        path = SOURCE / f"S_{cue.name}.wav"
        if not args.verify_only:
            save_wav(path, render(cue))
        row = inspect(cue, path)
        existing = next((clip for clip in old if clip["cue"] == cue.name), None)
        if existing is not None and existing != row:
            raise ValueError(f"Delivered additive cue differs from manifest: {cue.name}")
        rows.append(row)

    if args.verify_only:
        if len(rows) != len(CUES):
            raise ValueError("Verification roster differs")
        print(f"Verified {len(rows)} additive cues against their manifest rows")
        return

    manifest["clips"] = old + rows
    total = sum((SOURCE / clip["file"]).stat().st_size for clip in manifest["clips"])
    if total > MAX_SOURCE_BYTES:
        raise ValueError("Source WAV payload exceeds the shipping budget")
    manifest["bytes"] = total
    manifest["numpyVersion"] = np.__version__
    provenance = manifest.get("provenance", "")
    addition = "interaction, race, round and tactic-clash signatures plus two music layers are original, sample-free procedural synthesis"
    if "two music layers" not in provenance:
        manifest["provenance"] = f"{provenance}; {addition}"
    MANIFEST.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(f"Added {len(rows)} cues; verified {len(old)} delivered cues; {total:,} bytes")


if __name__ == "__main__":
    main()
