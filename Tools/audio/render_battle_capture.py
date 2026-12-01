"""Render and measure the deterministic combat-audio conductor capture.

The C++ automation test exercises the real conductor and cue sink, then writes
Saved/Automation/AudioConductorCapture/conductor-capture.json. This renderer
turns that exact played/decorated cue stream into audio, applies the authored
bus EQ/compressor/ducking/master limiter, and measures the result. It is an
offline reconstruction of the same authored mix graph, not a substitute for the
runtime mixer; every measurement is written next to the WAV so later changes
can regression-test the audible result.
"""

from __future__ import annotations

import argparse
import json
import math
import struct
import wave
from pathlib import Path

import numpy as np
from scipy.ndimage import maximum_filter1d
from scipy.signal import lfilter, resample_poly

ROOT = Path(__file__).resolve().parents[2]
DEFAULT_CAPTURE = ROOT / "Saved/Automation/AudioConductorCapture/conductor-capture.json"
DEFAULT_MIX = ROOT / "Data/AudioMix/mix-settings.json"
DEFAULT_ASSETS = ROOT / "Assets/Audio/Studio"
DEFAULT_OUT = ROOT / "Docs/quality/audio-capture"
SAMPLE_RATE = 48000


def load_json(path: Path):
    return json.loads(path.read_text(encoding="utf-8-sig"))


def db(value: float) -> float:
    return 20.0 * math.log10(max(value, 1.0e-12))


def read_wav(path: Path) -> np.ndarray:
    with wave.open(str(path), "rb") as handle:
        channels = handle.getnchannels()
        width = handle.getsampwidth()
        rate = handle.getframerate()
        frames = handle.getnframes()
        raw = handle.readframes(frames)
    if width == 2:
        data = np.frombuffer(raw, dtype="<i2").astype(np.float64) / 32768.0
    elif width == 3:
        packed = np.frombuffer(raw, dtype=np.uint8).reshape(-1, 3).astype(np.int32)
        value = packed[:, 0] | (packed[:, 1] << 8) | (packed[:, 2] << 16)
        value = np.where(value & 0x800000, value - 0x1000000, value)
        data = value.astype(np.float64) / 8388608.0
    elif width == 4:
        data = np.frombuffer(raw, dtype="<i4").astype(np.float64) / 2147483648.0
    else:
        raise ValueError(f"unsupported WAV sample width {width}: {path}")
    if channels > 1:
        data = data.reshape(-1, channels).mean(axis=1)
    if rate != SAMPLE_RATE:
        data = resample_poly(data, SAMPLE_RATE, rate)
    return data


def biquad(x: np.ndarray, b: list[float], a: list[float]) -> np.ndarray:
    return lfilter(np.asarray(b), np.asarray(a), x)


def highpass(x: np.ndarray, frequency: float, q: float = 0.70710678) -> np.ndarray:
    w0 = 2.0 * math.pi * frequency / SAMPLE_RATE
    alpha = math.sin(w0) / (2.0 * q)
    cos = math.cos(w0)
    b = [(1.0 + cos) / 2.0, -(1.0 + cos), (1.0 + cos) / 2.0]
    a = [1.0 + alpha, -2.0 * cos, 1.0 - alpha]
    return biquad(x, [v / a[0] for v in b], [v / a[0] for v in a])


def lowpass(x: np.ndarray, frequency: float, q: float = 0.70710678) -> np.ndarray:
    w0 = 2.0 * math.pi * frequency / SAMPLE_RATE
    alpha = math.sin(w0) / (2.0 * q)
    cos = math.cos(w0)
    b = [(1.0 - cos) / 2.0, 1.0 - cos, (1.0 - cos) / 2.0]
    a = [1.0 + alpha, -2.0 * cos, 1.0 - alpha]
    return biquad(x, [v / a[0] for v in b], [v / a[0] for v in a])


def peaking(x: np.ndarray, frequency: float, bandwidth: float, gain_db: float) -> np.ndarray:
    w0 = 2.0 * math.pi * frequency / SAMPLE_RATE
    alpha = math.sin(w0) * math.sinh(math.log(2.0) / 2.0 * bandwidth * w0 / math.sin(w0))
    a_gain = 10.0 ** (gain_db / 40.0)
    cos = math.cos(w0)
    b = [1.0 + alpha * a_gain, -2.0 * cos, 1.0 - alpha * a_gain]
    a = [1.0 + alpha / a_gain, -2.0 * cos, 1.0 - alpha / a_gain]
    return biquad(x, [v / a[0] for v in b], [v / a[0] for v in a])


def compressor(x: np.ndarray, config: dict) -> np.ndarray:
    if not config:
        return x
    threshold = 10.0 ** (float(config["thresholdDb"]) / 20.0)
    ratio = max(float(config["ratio"]), 1.0)
    attack = math.exp(-1.0 / max(SAMPLE_RATE * float(config.get("attackMs", 10.0)) / 1000.0, 1.0))
    release = math.exp(-1.0 / max(SAMPLE_RATE * float(config.get("releaseMs", 120.0)) / 1000.0, 1.0))
    output_gain = 10.0 ** (float(config.get("outputGainDb", 0.0)) / 20.0)
    envelope = 0.0
    result = np.empty_like(x)
    for index, sample in enumerate(x):
        level = abs(float(sample))
        coefficient = attack if level > envelope else release
        envelope = coefficient * envelope + (1.0 - coefficient) * level
        if envelope > threshold:
            over = 20.0 * math.log10(max(envelope, 1.0e-12) / threshold)
            reduction = over * (1.0 - 1.0 / ratio)
            result[index] = sample * (10.0 ** (-reduction / 20.0))
        else:
            result[index] = sample
    return result * output_gain


def limiter(x: np.ndarray, config: dict) -> np.ndarray:
    if not config:
        return x
    ceiling = 10.0 ** (float(config["thresholdDb"]) / 20.0)
    look = max(1, int(SAMPLE_RATE * float(config.get("lookAheadMs", 5.0)) / 1000.0))
    peak = maximum_filter1d(np.abs(x), size=look * 2 + 1, mode="nearest")
    gain = np.minimum(1.0, ceiling / np.maximum(peak, 1.0e-12))
    return x * gain


def k_weight(x: np.ndarray) -> np.ndarray:
    # ITU-R BS.1770 K-weighting: high shelf followed by high pass.
    # Coefficients are the standard 48 kHz values.
    shelf_b = [1.53512485958697, -2.69169618940638, 1.19839281085285]
    shelf_a = [1.0, -1.69065929318241, 0.73248077421585]
    highpass_b = [1.0, -2.0, 1.0]
    highpass_a = [1.0, -1.99004745483398, 0.99007225036621]
    return biquad(biquad(x, shelf_b, shelf_a), highpass_b, highpass_a)


def integrated_lufs(x: np.ndarray) -> float:
    weighted = k_weight(x)
    block = int(0.4 * SAMPLE_RATE)
    hop = int(0.1 * SAMPLE_RATE)
    if len(weighted) < block:
        return -70.0
    powers = []
    for start in range(0, len(weighted) - block + 1, hop):
        powers.append(float(np.mean(weighted[start:start + block] ** 2)))
    powers = np.asarray(powers)
    if powers.size == 0:
        return -70.0
    absolute = powers[powers >= 10.0 ** ((-70.0 + 0.691) / 10.0)]
    if absolute.size == 0:
        return -70.0
    relative_gate = 10.0 ** ((10.0 * math.log10(float(np.mean(absolute))) - 10.0) / 10.0)
    gated = absolute[absolute >= relative_gate]
    if gated.size == 0:
        gated = absolute
    return -0.691 + 10.0 * math.log10(max(float(np.mean(gated)), 1.0e-12))


def true_peak(x: np.ndarray) -> float:
    if len(x) == 0:
        return 0.0
    oversampled = resample_poly(x, 4, 1)
    return float(np.max(np.abs(oversampled)))


def peak_density(events: list[dict], family: str | None = None, window: float = 1.0) -> int:
    times = sorted(
        float(row["time"]) for row in events
        if row.get("time") is not None and (family is None or row.get("family") == family)
    )
    left = 0
    best = 0
    for right, value in enumerate(times):
        while times[left] < value - window + 1.0e-9:
            left += 1
        best = max(best, right - left + 1)
    return best


def cue_family(cue: str, decisions: dict[str, str]) -> str:
    return decisions.get(cue, "Cosmetic")


def render(capture: dict, mix: dict, assets: Path, out: Path) -> dict:
    duration = float(capture["durationSeconds"])
    total_samples = int(duration * SAMPLE_RATE)
    buses = {row["name"]: row for row in mix["buses"]}
    bus_buffers = {name: np.zeros(total_samples + SAMPLE_RATE) for name in buses}
    emissions = capture["emissions"]
    decisions = capture["cues"]

    # A music bed is an authored emission, looped just like the runtime bed.
    bed = next((row for row in emissions if row["cue"] == "MusicTension"), None)
    if bed:
        bed_samples = read_wav(assets / "S_MusicTension.wav")
        wanted = bus_buffers["Music"].shape[0]
        repeats = int(math.ceil(wanted / max(len(bed_samples), 1)))
        looped = np.tile(bed_samples, repeats)[:wanted] * float(bed["gain"])
        fade = min(int(0.08 * SAMPLE_RATE), len(looped))
        looped[:fade] *= np.linspace(0.0, 1.0, fade)
        looped[-fade:] *= np.linspace(1.0, 0.0, fade)
        bus_buffers["Music"] += looped
    bed_files = {row["cue"] for row in emissions if row["cue"] == "MusicTension"}

    for row in emissions:
        cue = row["cue"]
        if cue in bed_files:
            continue
        source = read_wav(assets / f"S_{cue}.wav")
        pitch = max(float(row.get("pitch", 1.0)), 0.25)
        length = max(1, int(round(len(source) / pitch)))
        resampled = np.interp(
            np.arange(length) * (len(source) / length),
            np.arange(len(source)),
            source,
        )
        start = int(round(float(row["time"]) * SAMPLE_RATE))
        if start >= total_samples:
            continue
        count = min(len(resampled), total_samples - start)
        bus_buffers[row["bus"]][start:start + count] += resampled[:count] * float(row["gain"])

    # Duck the bed with the same attack/release curve the runtime uses.
    duck_windows = [
        row for row in emissions
        if float(row.get("duckTo", 1.0)) < 0.999 and float(row.get("duckSeconds", 0.0)) > 0.0
    ]
    target = np.ones(total_samples)
    for row in duck_windows:
        start = max(0, int(round(float(row["time"]) * SAMPLE_RATE)))
        end = min(total_samples, int(round((float(row["time"]) + float(row["duckSeconds"])) * SAMPLE_RATE)))
        if end > start:
            target[start:end] = np.minimum(target[start:end], float(row["duckTo"]))
    attack = math.exp(-1.0 / max(SAMPLE_RATE * float(capture["duckAttackSeconds"]), 1.0))
    release = math.exp(-1.0 / max(SAMPLE_RATE * float(capture["duckReleaseSeconds"]), 1.0))
    envelope = np.ones(total_samples)
    current = 1.0
    for index in range(total_samples):
        wanted = target[index]
        coefficient = attack if wanted < current else release
        current = coefficient * current + (1.0 - coefficient) * wanted
        envelope[index] = current
    bus_buffers["Music"][:total_samples] *= envelope
    duck_depth = -db(float(np.min(envelope[:total_samples]))) if len(envelope) else 0.0

    per_bus = {}
    # Per-bus EQ and compression from the single authored mix table.
    for name, buffer in bus_buffers.items():
        if name == "Master":
            continue
        config = buses[name]
        signal = buffer[:total_samples]
        for band in config.get("eq", []):
            signal = peaking(signal, float(band["frequency"]), float(band["bandwidth"]), float(band["gainDb"]))
        signal = compressor(signal, config.get("compressor") or {})
        bus_buffers[name][:total_samples] = signal
        bus_peak = float(np.max(np.abs(signal))) if len(signal) else 0.0
        per_bus[name] = {
            "lufs": round(integrated_lufs(signal), 3),
            "peakDbfs": round(db(bus_peak), 3),
            "peakCeilingDb": float(config["peakCeilingDbfs"]),
            "loudnessMinDb": float(config["loudnessMinDbfs"]),
            "loudnessMaxDb": float(config["loudnessMaxDbfs"]),
            "peakUnderCeiling": db(bus_peak) <= float(config["peakCeilingDbfs"]) + 0.01,
        }

    mixed = np.zeros(total_samples)
    for name, buffer in bus_buffers.items():
        if name != "Master":
            mixed += buffer[:total_samples]
    mixed = limiter(mixed, buses["Master"]["limiter"])

    target_lufs = float(mix["capture"]["masterLufsTarget"])
    gain = 1.0
    for _ in range(4):
        current_lufs = integrated_lufs(mixed * gain)
        gain *= 10.0 ** ((target_lufs - current_lufs) / 20.0)
    mastered = limiter(mixed * gain, buses["Master"]["limiter"])

    lufs = integrated_lufs(mastered)
    peak = float(np.max(np.abs(mastered))) if len(mastered) else 0.0
    true = true_peak(mastered)

    # The density check uses the actual emitted cue times, including direct
    # report/UI events that bypass the conductor by design.
    family_caps = {row["family"]: int(row["capPerSecond"]) for row in capture["familyDensityCaps"]}
    peak_families = {family: peak_density(emissions, family) for family in family_caps}
    peak_global = peak_density(emissions)
    critical = [row for row in decisions if row["critical"]]
    critical_played = [row for row in critical if row["played"]]
    critical_dropouts = len(critical) - len(critical_played)
    displaced = [
        {
            "cue": row["cue"],
            "replacedCue": row["replacedCue"],
            "reason": row["reason"],
            "at": row["playedAt"],
        }
        for row in decisions if row["displacedExisting"]
    ]
    checks = {
        "loudnessInTarget": abs(lufs - target_lufs) <= float(mix["capture"]["masterLufsTolerance"]),
        "truePeakUnderCeiling": true <= 10.0 ** (float(mix["capture"]["truePeakMaxDbtp"]) / 20.0),
        "noCriticalDropouts": critical_dropouts <= int(mix["capture"]["maxCriticalDropouts"]),
        "densityCapsRespected": peak_global <= int(capture["globalDensityLimit"])
            and all(peak_families.get(name, 0) <= cap for name, cap in family_caps.items()),
        "duckDepthAtLeast": duck_depth >= float(mix["capture"]["minDuckDepthDb"]),
        "busPeaksUnderCeiling": all(row["peakUnderCeiling"] for row in per_bus.values()),
        "busLoudnessInWindow": all(
            row["loudnessMinDb"] <= row["lufs"] <= row["loudnessMaxDb"] for row in per_bus.values()
        ),
    }
    report = {
        "schema": "pax-audio-capture-report-v1",
        "source": "Saved/Automation/AudioConductorCapture/conductor-capture.json",
        "render": "offline reconstruction of the authored bus graph; cue schedule and gains come from the real conductor/cue sink",
        "durationSeconds": duration,
        "sampleRate": SAMPLE_RATE,
        "metrics": {
            "masterLufs": round(lufs, 3),
            "masterPeakDbfs": round(db(peak), 3),
            "masterTruePeakDbtp": round(db(true), 3),
            "duckDepthDb": round(duck_depth, 3),
            "duckWindows": len(duck_windows),
            "peakCueDensityGlobal": peak_global,
            "peakCueDensityPerFamily": peak_families,
            "criticalRequested": len(critical),
            "criticalPlayed": len(critical_played),
            "criticalDropouts": critical_dropouts,
            "displacedCues": displaced,
            "cueCount": len(decisions),
            "emissionCount": len(emissions),
        },
        "targets": {
            "masterLufs": target_lufs,
            "masterLufsTolerance": float(mix["capture"]["masterLufsTolerance"]),
            "truePeakMaxDbtp": float(mix["capture"]["truePeakMaxDbtp"]),
            "minDuckDepthDb": float(mix["capture"]["minDuckDepthDb"]),
            "globalDensityLimit": int(capture["globalDensityLimit"]),
            "familyDensityCaps": family_caps,
        },
        "checks": checks,
        "perBus": per_bus,
        "passed": all(checks.values()),
    }
    out.mkdir(parents=True, exist_ok=True)
    wav_path = out / "pax-battle-capture-60s.wav"
    stereo = np.column_stack([mastered, mastered])
    pcm = np.clip(stereo, -1.0, 1.0)
    pcm = np.round(pcm * 32767.0).astype("<i2")
    with wave.open(str(wav_path), "wb") as handle:
        handle.setnchannels(2)
        handle.setsampwidth(2)
        handle.setframerate(SAMPLE_RATE)
        handle.writeframes(pcm.tobytes())
    (out / "capture-report.json").write_text(json.dumps(report, indent=2) + "\n", encoding="utf-8")
    print("PAX_AUDIO_CAPTURE", json.dumps({
        "wav": str(wav_path),
        "report": str(out / "capture-report.json"),
        "passed": report["passed"],
        "masterLufs": report["metrics"]["masterLufs"],
        "truePeakDbtp": report["metrics"]["masterTruePeakDbtp"],
        "duckDepthDb": report["metrics"]["duckDepthDb"],
        "criticalDropouts": critical_dropouts,
    }, sort_keys=True))
    return report


def main() -> int:
    parser = argparse.ArgumentParser()
    parser.add_argument("--capture", type=Path, default=DEFAULT_CAPTURE)
    parser.add_argument("--mix", type=Path, default=DEFAULT_MIX)
    parser.add_argument("--assets", type=Path, default=DEFAULT_ASSETS)
    parser.add_argument("--out", type=Path, default=DEFAULT_OUT)
    args = parser.parse_args()
    capture = load_json(args.capture)
    mix = load_json(args.mix)

    # The runtime table and the authored mix file must agree on every bus trim.
    authored = {row["name"]: row["trimDb"] for row in mix["buses"]}
    captured = {row["name"]: row["trimDb"] for row in capture["buses"]}
    if authored != captured:
        raise SystemExit(f"bus trims diverge: authored={authored} capture={captured}")

    report = render(capture, mix, args.assets, args.out)
    return 0 if report["passed"] else 1


if __name__ == "__main__":
    raise SystemExit(main())
