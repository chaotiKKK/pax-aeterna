"""Add the remaining combat and after-action-report cues.

The roster is append-only: existing delivered cues are verified by SHA-256 and
never rewritten, while the new signatures are original, sample-free synthesis.
Use ``--replace`` only while iterating on this file's own roster.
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
    Cue("ShieldRecharge", "combat", 0.72, -8.5, 941_001),
    Cue("DotTick", "combat", 0.26, -9.5, 941_002),
    Cue("EmptyMagazine", "combat", 0.34, -8.0, 941_003),
    Cue("CrewLoss", "combat", 0.58, -7.5, 941_004),
    Cue("MoraleShift", "combat", 0.48, -8.5, 941_005),
    Cue("BattleVictory", "combat", 1.40, -5.0, 941_006),
    Cue("BattleDefeat", "combat", 1.35, -5.5, 941_007),
    Cue("ReportOpen", "report", 0.52, -9.0, 941_008),
    Cue("ReportPage", "report", 0.22, -11.0, 941_009),
    Cue("ReportReveal", "report", 0.31, -10.0, 941_010),
    Cue("ReportClose", "report", 0.26, -11.5, 941_011),
)


def render_shield_recharge(p: Patch) -> None:
    # A rising, glassy breath: the barrier returning is a positive state, not
    # another impact. It opens slowly so it cannot be mistaken for ShieldImpact.
    p.air(0, 0.66, 420, 8200, 0.090, 0.220, 0.10)
    p.gliss(0, 0.70, 174, 348, 0.080, 0.280, 0.31, tau=0.24, harmonics=0.12)
    p.notes("glass", 0.070, 0.086, [0, 7, 12], 0.20)
    p.gliss(0.380, 0.31, 696, 1044, 0.050, 0.110, 0.13, harmonics=0.08)


def render_dot_tick(p: Patch) -> None:
    # Damage over time is a small, repeated internal rupture: two dry ticks with
    # no launch transient and no hull-sized thud.
    for at in (0.0, 0.100):
        p.air(at, 0.11, 160, 2700, 0.0015, 0.018, 0.24)
        p.strike(at, 0.10, 94, 0.026, 0.36, ratios=(1, 1.47, 2.21))
        p.gliss(at + 0.004, 0.12, 330, 118, 0.003, 0.038, 0.27, tau=0.025, harmonics=0.16)


def render_empty_magazine(p: Patch) -> None:
    # A dry feed mechanism: one metallic clack, then the descending empty answer.
    p.air(0, 0.22, 360, 5200, 0.0015, 0.028, 0.31)
    p.strike(0, 0.24, 172, 0.042, 0.47, ratios=(1, 1.63, 2.48, 3.77))
    p.gliss(0.018, 0.28, 224, 74, 0.004, 0.080, 0.28, tau=0.055, harmonics=0.21)
    p.strike(0.128, 0.16, 108, 0.030, 0.20, ratios=(1, 1.39, 2.14))


def render_crew_loss(p: Patch) -> None:
    # A somber low report with a short descending alarm band. Distinct from a
    # hull hit: no crack, no debris, only the human cost.
    p.air(0, 0.48, 80, 2100, 0.012, 0.090, 0.25)
    p.strike(0, 0.42, 76, 0.075, 0.36, ratios=(1, 1.41, 2.03))
    p.gliss(0.006, 0.50, 392, 147, 0.020, 0.150, 0.28, tau=0.11, harmonics=0.19)
    p.notes("brass", 0.180, 0.120, [0, -3], 0.17)


def render_morale_shift(p: Patch) -> None:
    # A taut two-note question that resolves downward: the crew's conviction
    # moved, without an explosion or a casualty sound.
    p.air(0, 0.40, 220, 4400, 0.020, 0.070, 0.12)
    p.gliss(0, 0.30, 220, 196, 0.025, 0.090, 0.27, harmonics=0.14)
    p.gliss(0.145, 0.30, 196, 165, 0.018, 0.105, 0.35, tau=0.075, harmonics=0.20)
    p.strike(0.140, 0.20, 110, 0.042, 0.19, ratios=(1, 1.51, 2.32))


def render_battle_victory(p: Patch) -> None:
    # A compact brass fanfare over a rising body. Long enough to own the result,
    # short enough not to become a second music cue.
    p.air(0, 1.20, 70, 5400, 0.030, 0.220, 0.17)
    p.gliss(0, 1.28, 55, 110, 0.050, 0.350, 0.31, tau=0.20, harmonics=0.34)
    p.notes("brass", 0.060, 0.120, [0, 7, 12, 16], 0.30)
    p.notes("glass", 0.420, 0.095, [19, 24], 0.14)
    p.strike(0.060, 0.54, 98, 0.130, 0.30, ratios=(1, 1.44, 2.06))


def render_battle_defeat(p: Patch) -> None:
    # The same low body as victory, but falling: a minor descent and a long,
    # unresolved tail. It cannot be confused with a hull explosion.
    p.air(0, 1.20, 55, 3000, 0.040, 0.300, 0.22)
    p.gliss(0, 1.30, 110, 49, 0.060, 0.400, 0.39, tau=0.26, harmonics=0.31)
    p.notes("brass", 0.075, 0.140, [0, -3, -7, -12], 0.25)
    p.notes("glass", 0.460, 0.115, [-5, -12], 0.11)
    p.strike(0.190, 0.62, 62, 0.160, 0.27, ratios=(1, 1.38, 1.97))


def render_report_open(p: Patch) -> None:
    # A holographic page unfolding: air travels outward and a quiet two-note
    # confirmation says the report is ready to read.
    p.air(0, 0.44, 130, 5200, 0.018, 0.095, 0.22)
    p.gliss(0, 0.46, 147, 294, 0.018, 0.125, 0.24, tau=0.10, harmonics=0.13)
    p.notes("glass", 0.100, 0.090, [0, 7], 0.20)


def render_report_page(p: Patch) -> None:
    p.air(0, 0.16, 620, 6800, 0.0015, 0.025, 0.28)
    p.strike(0, 0.15, 420, 0.032, 0.34, ratios=(1, 1.58, 2.37))
    p.gliss(0.030, 0.15, 880, 590, 0.004, 0.044, 0.18, harmonics=0.09)


def render_report_reveal(p: Patch) -> None:
    p.air(0, 0.24, 300, 7000, 0.006, 0.055, 0.22)
    p.gliss(0, 0.27, 330, 660, 0.010, 0.075, 0.27, tau=0.08, harmonics=0.12)
    p.notes("glass", 0.065, 0.070, [7, 12], 0.18)


def render_report_close(p: Patch) -> None:
    p.air(0, 0.20, 180, 3600, 0.004, 0.040, 0.19)
    p.gliss(0, 0.22, 440, 196, 0.006, 0.065, 0.28, tau=0.045, harmonics=0.14)
    p.strike(0.060, 0.12, 152, 0.030, 0.20, ratios=(1, 1.43, 2.16))


def render(cue: Cue) -> np.ndarray:
    patch = Patch(cue.seconds, cue.seed)
    builders = {
        "ShieldRecharge": render_shield_recharge,
        "DotTick": render_dot_tick,
        "EmptyMagazine": render_empty_magazine,
        "CrewLoss": render_crew_loss,
        "MoraleShift": render_morale_shift,
        "BattleVictory": render_battle_victory,
        "BattleDefeat": render_battle_defeat,
        "ReportOpen": render_report_open,
        "ReportPage": render_report_page,
        "ReportReveal": render_report_reveal,
        "ReportClose": render_report_close,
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
    parser.add_argument("--replace", action="store_true",
                        help="Rewrite only this script's own cues while iterating.")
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
    else:
        if names & set(old_by_name) and not args.replace:
            raise ValueError("A new cue name already exists in the delivered manifest")
        if not args.replace:
            old = [clip for clip in old if clip["cue"] not in names]

    rows = []
    for cue in CUES:
        path = SOURCE / f"S_{cue.name}.wav"
        if not args.verify_only:
            save_wav(path, render(cue))
        row = inspect(cue, path)
        existing = old_by_name.get(cue.name)
        if existing is not None and existing != row and not args.replace:
            raise ValueError(f"Delivered additive cue differs from manifest: {cue.name}")
        rows.append(row)

    if args.verify_only:
        for row in rows:
            if old_by_name.get(row["cue"]) != row:
                raise ValueError(f"Delivered additive cue differs from manifest: {row['cue']}")
        print(f"Verified {len(rows)} combat/report cues against their manifest rows")
        return

    if args.replace:
        old = [clip for clip in old if clip["cue"] not in names]
    manifest["clips"] = old + rows
    total = sum((SOURCE / clip["file"]).stat().st_size for clip in manifest["clips"])
    if total > MAX_SOURCE_BYTES:
        raise ValueError("Source WAV payload exceeds the shipping budget")
    manifest["bytes"] = total
    manifest["numpyVersion"] = np.__version__
    provenance = manifest.get("provenance", "")
    addition = "combat telemetry and after-action-report signatures are original, sample-free procedural synthesis"
    if "after-action-report" not in provenance:
        manifest["provenance"] = f"{provenance}; {addition}"
    MANIFEST.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf-8")
    print(f"Added {len(rows)} combat/report cues; verified {len(old)} delivered cues; {total:,} bytes")


if __name__ == "__main__":
    main()
