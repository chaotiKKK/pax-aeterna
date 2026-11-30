"""Render the original ISS raid sounds without replacing existing studio cues."""

import argparse
import hashlib
import json
from pathlib import Path
import wave

import numpy as np

from assets_generate_studio_audio import Cue, Patch, RATE, ROOT, amp, edge, inspect_cue, save_wav


def defense_laser(patch):
    patch.air(0.000, 0.123, 2100, 8700, 0.002, 0.021, 0.35)
    patch.gliss(0.003, 0.293, 3040, 710, 0.004, 0.062, 0.38, tau=0.028, harmonics=0.13)
    patch.gliss(0.009, 0.327, 283, 79, 0.006, 0.085, 0.56, tau=0.048, harmonics=0.25)
    patch.strike(0.012, 0.203, 456, 0.042, 0.23, ratios=(1., 1.52, 2.29, 4.05))
    patch.gliss(0.109, 0.320, 1060, 303, 0.011, 0.064, 0.14, tau=0.041)


def raider_laser(patch):
    patch.gliss(0.000, 0.203, 410, 1670, 0.005, 0.045, 0.27, tau=0.024, harmonics=0.25)
    patch.air(0.017, 0.151, 1040, 6900, 0.004, 0.033, 0.38)
    patch.gliss(0.023, 0.243, 2270, 406, 0.006, 0.061, 0.43, tau=0.039, harmonics=0.31)
    patch.strike(0.035, 0.221, 234, 0.063, 0.41, ratios=(1., 1.92, 3.07, 5.31))
    patch.air(0.097, 0.210, 600, 3150, 0.015, 0.052, 0.13)


def hull_rupture(patch):
    patch.air(0.000, 0.442, 480, 8700, 0.002, 0.056, 0.47)
    patch.gliss(0.013, 1.255, 174, 36, 0.006, 0.29, 0.73, tau=0.081, harmonics=0.34)
    patch.air(0.024, 1.560, 53, 510, 0.031, 0.315, 0.42)
    for at, frequency, gain in ((0.049, 320, 0.34), (0.120, 237, 0.27),
                                (0.231, 586, 0.20), (0.370, 415, 0.14)):
        patch.strike(at, 0.43, frequency, 0.071, gain)
        patch.air(at, 0.34, 690, 6450, 0.003, 0.059, gain * 0.53)
    patch.air(0.363, 1.280, 220, 3150, 0.051, 0.29, 0.16)


SOUNDS = (
    (Cue("TitleDefenseLaser", "combat-title", 0.44, -7.9), defense_laser),
    (Cue("TitleRaiderLaser", "combat-title", 0.32, -10.0), raider_laser),
    (Cue("TitleHullRupture", "combat-title", 1.68, -5.5), hull_rupture),
)


def render(cue, builder, seed):
    patch = Patch(cue.seconds, seed)
    builder(patch)
    time = np.arange(len(patch.samples)) / RATE
    samples = patch.samples * edge(time / 0.0017) * edge((cue.seconds - 1 / RATE - time) / 0.018)
    peak = np.max(np.abs(samples))
    if not np.isfinite(peak) or peak < 0.01:
        raise ValueError(f"Invalid synthesized title sound: {cue.name}")
    rounded = np.tanh(0.68 * samples / peak)
    return rounded * (amp(cue.peak) / np.max(np.abs(rounded)))


def audition(path, folder, recordings):
    with wave.open(str(folder / "S_TitleSpace.wav"), "rb") as bed:
        frames = bed.readframes(round(7.6 * RATE))
    mix = np.frombuffer(frames, dtype="<i2").astype(np.float64).reshape(-1, 2) / 32768
    mix *= 0.46
    placements = (
        ("TitleRaiderLaser", 0.72, 0.69, 0.52),
        ("TitleDefenseLaser", 1.00, 0.72, -0.46),
        ("TitleDefenseLaser", 1.19, 0.65, -0.39),
        ("TitleHullRupture", 1.46, 0.87, 0.42),
        ("TitleRaiderLaser", 3.02, 0.73, 0.26),
        ("TitleDefenseLaser", 3.34, 0.69, -0.46),
        ("TitleDefenseLaser", 3.62, 0.61, -0.39),
        ("TitleHullRupture", 3.83, 0.81, -0.18),
    )
    for name, seconds, gain, pan in placements:
        offset = round(seconds * RATE)
        clip = recordings[name]
        mix[offset:offset + len(clip)] += gain * clip[:, None] * np.sqrt([1.0 - pan, 1.0 + pan])
    time = np.arange(len(mix)) / RATE
    mix *= (edge(time / 0.095) * edge((len(mix) / RATE - time) / 1.15))[:, None]
    save_wav(path, mix * (amp(-3) / np.max(np.abs(mix))))


def main():
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--source", type=Path, default=ROOT / "Assets/Audio/Studio")
    parser.add_argument("--preview", type=Path)
    args = parser.parse_args()
    source = args.source.resolve(strict=True)
    manifest_path = source / "manifest.json"
    manifest = json.loads(manifest_path.read_text(encoding="utf-8"))
    if manifest["schema"] != "pax-studio-audio-v1" or manifest["sampleRate"] != RATE:
        raise ValueError("Unexpected studio audio manifest")
    if args.preview and (args.preview.exists() or args.preview.suffix.lower() != ".wav"):
        raise ValueError("Choose a new preview WAV path")

    names = {cue.name for cue, _ in SOUNDS}
    old = [clip for clip in manifest["clips"] if clip["cue"] not in names]
    previous = {clip["cue"]: clip for clip in manifest["clips"] if clip["cue"] in names}
    for clip in old:
        existing = source / f"S_{clip['cue']}.wav"
        if existing.name != clip["file"] or existing.is_symlink():
            raise ValueError(f"Unexpected studio source path: {clip['cue']}")
        if hashlib.sha256(existing.read_bytes()).hexdigest() != clip["sha256"]:
            raise ValueError(f"Changed studio source: {clip['cue']}")

    recordings = {}
    additions = []
    for index, (cue, builder) in enumerate(SOUNDS):
        samples = render(cue, builder, 1_087_024 + index)
        recordings[cue.name] = samples
        path = source / f"S_{cue.name}.wav"
        if path.exists():
            receipt = inspect_cue(cue, path)
            if previous.get(cue.name) != receipt:
                raise ValueError(f"An unverified sound already occupies {path}")
        else:
            save_wav(path, samples)
            receipt = inspect_cue(cue, path)
        additions.append(receipt)

    manifest["clips"] = old + additions
    manifest["bytes"] = sum((source / clip["file"]).stat().st_size for clip in manifest["clips"])
    temporary = source / "manifest.title-cues.pending"
    with temporary.open("x", encoding="utf-8") as handle:
        json.dump(manifest, handle, indent=2)
        handle.write("\n")
    temporary.replace(manifest_path)
    if args.preview:
        args.preview.parent.mkdir(parents=True, exist_ok=True)
        audition(args.preview, source, recordings)
    print(json.dumps(additions, indent=2))


if __name__ == "__main__":
    main()
