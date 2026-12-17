"""Render and verify the original, sample-free Pax Aeterna sound set.

Requires NumPy. Synthesis uses seeded band-limited noise, damped resonances
and continuous oscillator sweeps. No recordings, external samples or paid
services are used.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import math
import wave
from dataclasses import dataclass
from pathlib import Path

import numpy as np


RATE = 48_000
ROOT = Path(__file__).resolve().parents[1]
ASSET_ROOT = "/Game/Pax/Audio/Studio"
SCHEMA = "pax-studio-audio-v1"
MAX_SOURCE_BYTES = 16 * 1024 * 1024


@dataclass(frozen=True)
class Cue:
    name: str
    group: str
    seconds: float
    peak: float
    loop: bool = False


CUES = (
    Cue("Hover", "ui", 0.055167, -19),
    Cue("Click", "ui", 0.097125, -15),
    Cue("Selection", "ui", 0.379875, -14),
    Cue("OrderAccepted", "ui", 0.289854, -13),
    Cue("OrderRejected", "ui", 0.1045, -13),
    Cue("Research", "notification", 0.850, -11),
    Cue("Building", "notification", 0.680, -11),
    Cue("Ship", "notification", 0.920, -10.5),
    Cue("Refit", "notification", 0.660, -11.5),
    Cue("Colony", "notification", 1.180, -10),
    Cue("BattleStart", "notification", 0.840, -9),
    Cue("BattleEnd", "notification", 1.050, -10.5),
    Cue("FireKinetic", "combat", 0.284, -8),
    Cue("FireEnergy", "combat", 0.380, -8.5),
    Cue("FirePlasma", "combat", 0.568, -7),
    Cue("FireTorpedo", "combat", 0.660, -7),
    Cue("ShieldImpact", "combat", 0.462, -8.5),
    Cue("HullImpact", "combat", 0.428, -8),
    Cue("ShipExplosion", "combat", 1.840, -5.5),
    Cue("EnginePulse", "travel", 0.630, -10),
    Cue("JumpTransit", "travel", 1.400, -9),
    Cue("QuietSpace", "ambience", 20.0, -20, True),
    Cue("CombatSpace", "ambience", 20.0, -19, True),
    Cue("TitleSpace", "ambience", 12.215, -20, True),
    # Appended instead of inserted: the per-cue render seed is the tuple index, so
    # inserting would silently change every later clip. Delivery order lives in
    # the manifest, which follows the runtime enum.
    Cue("ShieldBreak", "combat", 0.56, -7.5),
    # Appended after the established roster so every earlier render seed remains
    # bit-identical. These three answer the player's own incoming hit.
    Cue("IncomingShield", "combat", 0.34, -9.5),
    Cue("IncomingHull", "combat", 0.62, -7.5),
    Cue("IncomingCritical", "combat", 0.95, -5.5),
    Cue("Focus", "ui", 0.045, -20),
    Cue("Close", "ui", 0.089979, -14),
)


def db(value: float) -> float:
    return 20.0 * math.log10(max(value, 1e-12))


def amp(dbfs: float) -> float:
    return 10.0 ** (dbfs / 20.0)


def edge(value: np.ndarray) -> np.ndarray:
    return np.sin(np.pi * 0.5 * np.clip(value, 0.0, 1.0)) ** 2


def envelope(t: np.ndarray, attack: float, decay: float) -> np.ndarray:
    return edge(t / attack) * np.exp(-t / decay)


def sweep(t: np.ndarray, start: float, end: float, tau: float, harmonics=0.08) -> np.ndarray:
    phase = 2 * np.pi * (end * t - (start - end) * tau * np.expm1(-t / tau))
    return np.sin(phase) + harmonics * np.sin(2 * phase + 0.22 * np.sin(phase))


class Patch:
    """A mono one-shot assembled from individually enveloped layers."""

    def __init__(self, seconds: float, seed: int):
        self.samples = np.zeros(round(seconds * RATE))
        self.random = np.random.default_rng(seed)

    def insert(self, at: float, seconds: float, renderer) -> None:
        first = round(RATE * at)
        stop = min(len(self.samples), first + round(RATE * seconds))
        if stop <= first:
            return
        length = (stop - first) / RATE
        t = np.arange(stop - first) / RATE
        # Each layer ends quietly even if a parent patch crops its decay.
        release = edge((length - 1 / RATE - t) / min(0.022, length * 0.24))
        self.samples[first:stop] += renderer(t) * release

    def gliss(self, at, seconds, start, end, attack, decay, amount, tau=0.05, harmonics=0.08):
        self.insert(at, seconds, lambda t: amount * envelope(t, attack, decay)
                    * sweep(t, start, end, tau, harmonics))

    def air(self, at, seconds, low, high, attack, decay, amount):
        self.insert(at, seconds, lambda t: amount * envelope(t, attack, decay)
                    * band_noise(len(t), low, high, self.random))

    def strike(self, at, seconds, base, decay, amount, ratios=(1.0, 1.72, 2.63, 4.37)):
        def render(t):
            result = np.zeros(len(t))
            for index, ratio in enumerate(ratios):
                lifetime = decay / (1.0 + 0.55 * index)
                result += (0.53 ** index) * envelope(t, 0.0012, lifetime) * np.sin(2 * np.pi * base * ratio * t)
            return amount * result

        self.insert(at, seconds, render)

    def notes(self, voice, at, spacing, pitches, amount):
        for step, semitones in enumerate(pitches):
            hz = 196.0 * 2 ** (semitones / 12)
            start = at + step * spacing
            if voice == "glass":
                self.gliss(start, 0.55, hz * 1.008, hz, 0.018, 0.14, amount, harmonics=0.14)
                self.strike(start, 0.33, hz * 2.0, 0.085, amount * 0.19)
            else:
                self.gliss(start, 0.63, hz * 0.99, hz, 0.028, 0.19, amount, harmonics=0.19)
                self.gliss(start + 0.015, 0.52, hz * 2.002, hz * 2, 0.030, 0.14, amount * 0.14)


def band_noise(count: int, low: float, high: float, random: np.random.Generator) -> np.ndarray:
    """A precisely periodic random waveform with a soft bandpass."""
    bins = np.fft.rfftfreq(count, d=1 / RATE)
    low_weight = bins ** 2 / (bins ** 2 + low ** 2)
    high_weight = 1.0 / np.sqrt(1.0 + (bins / high) ** 6)
    spectrum = np.fft.rfft(random.standard_normal(count)) * low_weight * high_weight
    samples = np.fft.irfft(spectrum, n=count)
    return samples / max(np.sqrt(np.mean(samples ** 2)), 1e-8)


def controls(p: Patch, name: str) -> None:
    if name == "Hover":
        p.air(0, 0.044, 390, 2600, 0.003, 0.009, 0.17)
        p.strike(0, 0.057, 610, 0.011, 0.24)
    elif name == "Click":
        p.air(0, 0.055, 430, 4300, 0.0015, 0.010, 0.23)
        p.strike(0, 0.102, 310, 0.023, 0.46)
        p.strike(0.012, 0.077, 575, 0.016, 0.16)
    elif name == "Selection":
        p.air(0, 0.105, 240, 1550, 0.003, 0.021, 0.15)
        p.strike(0, 0.150, 185, 0.034, 0.52)
        p.gliss(0.027, 0.117, 387, 392, 0.012, 0.046, 0.24)
    elif name == "OrderAccepted":
        p.strike(0, 0.146, 244, 0.037, 0.27)
        p.gliss(0.006, 0.144, 290, 294, 0.008, 0.052, 0.27)
        p.gliss(0.069, 0.155, 379, 392, 0.012, 0.050, 0.30)
    elif name == "Focus":
        p.air(0, 0.030, 520, 3600, 0.0015, 0.008, 0.20)
        p.strike(0, 0.036, 860, 0.010, 0.20)
    elif name == "Close":
        p.air(0, 0.060, 300, 1700, 0.002, 0.017, 0.20)
        p.strike(0.010, 0.074, 210, 0.024, 0.36, ratios=(1, 1.4, 2.2))
    else:
        p.air(0, 0.092, 230, 1250, 0.005, 0.027, 0.17)
        p.gliss(0.008, 0.151, 198, 158, 0.008, 0.057, 0.40)
        p.strike(0.061, 0.152, 161, 0.033, 0.27, ratios=(1, 1.38, 2.39))


def notifications(p: Patch, name: str) -> None:
    if name == "Research":
        p.air(0.024, 0.49, 980, 3400, 0.026, 0.15, 0.055)
        p.notes("glass", 0.045, 0.094, [0, 7, 12, 16], 0.27)
        p.gliss(0.100, 0.70, 97, 98, 0.11, 0.27, 0.16)
    elif name == "Building":
        p.air(0, 0.36, 160, 2100, 0.003, 0.055, 0.15)
        p.strike(0.046, 0.59, 128, 0.13, 0.44)
        p.notes("brass", 0.134, 0.12, [0, 7], 0.23)
    elif name == "Ship":
        p.gliss(0, 0.73, 72, 96, 0.065, 0.23, 0.29, tau=0.19, harmonics=0.31)
        p.air(0, 0.58, 150, 2900, 0.086, 0.14, 0.12)
        p.notes("brass", 0.113, 0.107, [0, 3, 7, 12], 0.23)
    elif name == "Refit":
        for at, hz, weight in [(0.005, 451, 0.20), (0.058, 285, 0.23), (0.112, 318, 0.39)]:
            p.strike(at, 0.25, hz, 0.041, weight)
        p.notes("glass", 0.177, 0.090, [2, 7], 0.24)
    elif name == "Colony":
        p.gliss(0, 1.15, 105, 98, 0.18, 0.40, 0.26)
        p.air(0.03, 0.78, 450, 1950, 0.15, 0.25, 0.095)
        p.notes("brass", 0.075, 0.138, [0, 7, 12, 16], 0.30)
        p.notes("glass", 0.49, 0.11, [19, 24], 0.15)
    elif name == "BattleStart":
        p.air(0, 0.69, 68, 960, 0.025, 0.22, 0.21)
        p.gliss(0, 0.75, 62, 86, 0.05, 0.26, 0.41, tau=0.23, harmonics=0.37)
        p.strike(0.196, 0.57, 156, 0.14, 0.38)
        p.strike(0.403, 0.42, 131, 0.12, 0.28)
    else:
        p.air(0.01, 0.66, 185, 1580, 0.033, 0.21, 0.07)
        p.gliss(0.02, 0.82, 110, 98, 0.055, 0.33, 0.29, harmonics=0.22)
        p.notes("brass", 0.09, 0.162, [7, 2, 0], 0.27)
        p.notes("glass", 0.43, 0.1, [12, 7], 0.10)


def combat(p: Patch, name: str) -> None:
    if name == "FireKinetic":
        p.air(0, 0.216, 420, 6900, 0.0018, 0.024, 0.45)
        p.strike(0, 0.220, 139, 0.046, 0.54)
        p.gliss(0.006, 0.225, 123, 58, 0.0025, 0.054, 0.30, tau=0.025, harmonics=0.30)
        p.strike(0.044, 0.150, 395, 0.035, 0.11)
    elif name == "FireEnergy":
        p.air(0, 0.312, 810, 4900, 0.007, 0.062, 0.26)
        p.gliss(0, 0.338, 1120, 384, 0.012, 0.084, 0.44, tau=0.045, harmonics=0.19)
        p.gliss(0.016, 0.320, 267, 130, 0.007, 0.080, 0.37, harmonics=0.24)
        p.strike(0.036, 0.323, 540, 0.065, 0.16)
    elif name == "FirePlasma":
        p.air(0, 0.461, 210, 1690, 0.049, 0.104, 0.35)
        p.gliss(0, 0.190, 344, 547, 0.032, 0.093, 0.20, tau=0.08, harmonics=0.20)
        p.air(0.062, 0.495, 540, 5200, 0.007, 0.092, 0.31)
        p.gliss(0.070, 0.481, 126, 68, 0.006, 0.128, 0.57, tau=0.15, harmonics=0.30)
    elif name == "FireTorpedo":
        p.air(0, 0.61, 90, 870, 0.070, 0.19, 0.29)
        p.gliss(0, 0.51, 62, 114, 0.062, 0.19, 0.26, tau=0.16)
        p.air(0.106, 0.545, 390, 4000, 0.004, 0.087, 0.33)
        p.strike(0.107, 0.410, 103, 0.079, 0.45)
        p.gliss(0.115, 0.530, 256, 91, 0.016, 0.15, 0.33, tau=0.10, harmonics=0.3)
    elif name == "IncomingShield":
        # A tight barrier tick: bright transient, quick elastic fall, no hull body.
        p.air(0, 0.18, 900, 7800, 0.0015, 0.018, 0.24)
        p.strike(0, 0.20, 690, 0.028, 0.38, ratios=(1, 1.52, 2.11))
        p.gliss(0.006, 0.22, 1280, 520, 0.003, 0.045, 0.30, tau=0.025, harmonics=0.12)
        p.gliss(0.03, 0.26, 240, 190, 0.008, 0.07, 0.18)
    elif name == "IncomingHull":
        # A body hit: low thud, one frame crack, short structural tail.
        p.air(0, 0.34, 180, 3600, 0.002, 0.045, 0.40)
        p.strike(0, 0.42, 88, 0.075, 0.55)
        p.strike(0.018, 0.34, 210, 0.058, 0.25)
        p.gliss(0.05, 0.40, 170, 70, 0.006, 0.10, 0.28, tau=0.06, harmonics=0.28)
        p.air(0.10, 0.30, 500, 2800, 0.01, 0.07, 0.12)
    elif name == "IncomingCritical":
        # The longest and lowest answer: structural failure plus a descending
        # alarm band, distinct from both the shield tick and the hull thud.
        p.air(0, 0.52, 70, 2400, 0.002, 0.08, 0.45)
        p.strike(0, 0.62, 62, 0.10, 0.52, ratios=(1, 1.41, 2.03))
        p.gliss(0.012, 0.70, 420, 58, 0.006, 0.18, 0.34, tau=0.10, harmonics=0.30)
        p.gliss(0.10, 0.80, 980, 190, 0.012, 0.22, 0.20, tau=0.16, harmonics=0.18)
        p.strike(0.13, 0.55, 130, 0.12, 0.30)
        p.air(0.18, 0.68, 240, 1800, 0.03, 0.16, 0.18)
    elif name == "ShieldImpact":
        p.air(0, 0.418, 770, 6250, 0.006, 0.094, 0.30)
        p.gliss(0.005, 0.420, 1441, 341, 0.009, 0.126, 0.39, tau=0.039, harmonics=0.16)
        p.strike(0.017, 0.438, 480, 0.085, 0.26, ratios=(1, 1.5, 2.02, 3.18))
        p.gliss(0.03, 0.38, 143, 118, 0.010, 0.11, 0.26)
    elif name == "ShieldBreak":
        # The barrier hum loses its top, cracks once and falls away: a failure
        # rather than another deflection, with no shared transient with ShieldImpact.
        p.air(0, 0.52, 420, 7400, 0.002, 0.048, 0.30)
        p.gliss(0, 0.55, 1720, 236, 0.0035, 0.105, 0.48, tau=0.052, harmonics=0.24)
        p.strike(0.012, 0.50, 372, 0.066, 0.31, ratios=(1, 1.46, 2.08, 3.01))
        p.gliss(0.045, 0.50, 122, 38, 0.010, 0.150, 0.42, tau=0.115, harmonics=0.38)
        p.air(0.075, 0.44, 150, 2400, 0.005, 0.055, 0.17)
    elif name == "HullImpact":
        p.air(0, 0.323, 230, 3900, 0.0025, 0.047, 0.39)
        p.strike(0, 0.400, 92, 0.080, 0.55)
        p.strike(0.022, 0.298, 294, 0.064, 0.23)
        p.air(0.067, 0.291, 675, 2700, 0.009, 0.060, 0.18)
    else:
        p.air(0, 1.72, 40, 1180, 0.026, 0.34, 0.38)
        p.air(0, 0.880, 440, 6200, 0.006, 0.090, 0.39)
        p.gliss(0.008, 1.71, 131, 46, 0.010, 0.404, 0.53, tau=0.11, harmonics=0.35)
        for at, hz, weight in [(0.09, 207, 0.26), (0.207, 147, 0.30), (0.313, 97, 0.24)]:
            p.strike(at, 0.862, hz, 0.17, weight)
        p.air(0.314, 1.41, 65, 340, 0.07, 0.29, 0.29)


def travel(p: Patch, name: str) -> None:
    if name == "EnginePulse":
        p.air(0, 0.630, 60, 1400, 0.052, 0.17, 0.26)
        p.gliss(0, 0.617, 75, 119, 0.062, 0.24, 0.52, tau=0.18, harmonics=0.45)
        p.gliss(0.055, 0.556, 311, 490, 0.061, 0.16, 0.12, tau=0.19)
    else:
        p.air(0, 1.29, 125, 4900, 0.37, 0.27, 0.20)
        p.gliss(0, 0.462, 110, 249, 0.118, 0.23, 0.24, tau=0.17)
        p.gliss(0.331, 1.0, 177, 48, 0.024, 0.32, 0.52, tau=0.13, harmonics=0.3)
        p.air(0.341, 0.97, 225, 4000, 0.008, 0.16, 0.23)
        p.strike(0.353, 0.9, 139, 0.18, 0.43)
        p.gliss(0.42, 0.95, 875, 172, 0.027, 0.25, 0.15, tau=0.21)


def ambient(cue: Cue, seed: int) -> np.ndarray:
    count = round(RATE * cue.seconds)
    cycle = np.arange(count) / count
    rng = np.random.default_rng(seed)

    def tone(hz, phase=0.0):
        # Every frequency is an integer number of periods over the full buffer.
        return np.sin(2 * np.pi * round(hz * cue.seconds) * cycle + phase)

    if cue.name == "QuietSpace":
        breathing = 0.72 + 0.13 * np.cos(4 * np.pi * cycle) + 0.11 * np.sin(6 * np.pi * cycle)
        drone = 0.23 * tone(49) + 0.08 * tone(73.5, 0.7) + 0.07 * tone(98.08, 2.0)
        body = band_noise(count, 43, 560, rng) * 0.32 * breathing + drone
        side = band_noise(count, 145, 1910, rng) * 0.085 + 0.033 * tone(146.9, 0.2)
    elif cue.name == "CombatSpace":
        breathing = (0.73 + 0.23 * np.cos(2 * np.pi * 21 * cycle)) ** 2
        drone = 0.24 * tone(55) + 0.13 * tone(82.4, 0.5) + 0.09 * tone(110.12, 1.4)
        body = (band_noise(count, 51, 960, rng) * 0.33 + drone) * breathing
        side = band_noise(count, 140, 1950, rng) * 0.098 + 0.026 * tone(164.81, 1.0)
    else:
        drift = 0.73 + 0.15 * np.cos(2 * np.pi * cycle) + 0.07 * np.sin(4 * np.pi * cycle)
        drone = 0.23 * tone(49, 0.8) + 0.088 * tone(73.5, 1.9) + 0.11 * tone(98.0)
        upper = 0.096 * tone(146.83, 0.8) + 0.052 * tone(196.0, 1.2) + 0.030 * tone(246.94, 2.4)
        body = band_noise(count, 46, 800, rng) * 0.26 * drift + drone + upper * drift
        side = band_noise(count, 160, 1850, rng) * 0.079 + 0.063 * tone(147.03, 0.5) * drift
    return np.column_stack((body + side, body - side))


def render(cue: Cue, seed: int) -> np.ndarray:
    if cue.loop:
        samples = ambient(cue, seed)
    else:
        patch = Patch(cue.seconds, seed)
        builders = {"ui": controls, "notification": notifications, "combat": combat, "travel": travel}
        builders[cue.group](patch, cue.name)
        samples = patch.samples
        t = np.arange(len(samples)) / RATE
        samples *= edge(t / 0.0025) * edge((len(samples) / RATE - 1 / RATE - t) / 0.019)
    peak = np.max(np.abs(samples))
    if not np.isfinite(samples).all() or peak < 0.01:
        raise ValueError(f"Silent or invalid cue: {cue.name}")
    if not cue.loop:
        # Light peak rounding gives transients weight while keeping headroom.
        samples = np.tanh(samples / peak * 0.60)
    return samples * (amp(cue.peak) / np.max(np.abs(samples)))


def pcm(samples: np.ndarray) -> np.ndarray:
    if not np.isfinite(samples).all() or np.max(np.abs(samples)) >= 1.0:
        raise ValueError("Clipped or non-finite render")
    return np.rint(samples * 32767).astype("<i2")


def save_wav(path: Path, samples: np.ndarray) -> None:
    channels = 1 if samples.ndim == 1 else samples.shape[1]
    with wave.open(str(path), "wb") as output:
        output.setnchannels(channels)
        output.setsampwidth(2)
        output.setframerate(RATE)
        output.writeframes(pcm(samples).tobytes())


def inspect_cue(cue: Cue, path: Path) -> dict:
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
    first = values[0]
    last = values[-1]
    if not cue.loop and (np.any(first) or np.any(last)):
        raise ValueError(f"One-shot boundary is not silent: {path}")
    name = f"S_{cue.name}"
    row = {
        "cue": cue.name, "name": name, "file": path.name, "group": cue.group,
        "assetPath": f"{ASSET_ROOT}/{name}.{name}",
        "sha256": hashlib.sha256(path.read_bytes()).hexdigest(),
        "sampleRate": RATE, "channels": channels, "frames": frames,
        "durationSeconds": round(frames / RATE, 6), "peakDbfs": round(peak, 5),
        "rmsDbfs": round(rms, 5), "loop": cue.loop,
    }
    if cue.loop:
        seam = float(np.max(np.abs(first - last)))
        continuity = float(np.max(np.abs((first - last) - (values[1] - values[-2]) / 3)))
        if seam > 0.008 or continuity > 0.00045:
            raise ValueError(f"Ambience seam exceeds policy ({seam:.6f}, {continuity:.6f}): {path}")
        row["seamDelta"] = round(seam, 7)
        row["seamSlopeDifference"] = round(continuity, 7)
    return row


def listening_preview(path: Path, sounds: dict[str, np.ndarray]) -> None:
    """Mix a short listening example with clearly spaced actions and combat."""
    seconds = 18.2
    mix = np.zeros((round(seconds * RATE), 2))

    def place(name: str, when: float, gain: float, pan: float = 0) -> None:
        start = round(when * RATE)
        clip = sounds[name]
        count = min(len(clip), len(mix) - start)
        if clip.ndim == 1:
            clip = clip[:, None] * np.sqrt([1.0 - pan, 1.0 + pan])
        mix[start:start + count] += gain * clip[:count]

    place("TitleSpace", 0, 0.55)
    t = np.arange(len(mix)) / RATE
    mix *= (1.0 - 0.55 * edge((t - 6.35) / 0.75))[:, None]
    combat_bed = sounds["CombatSpace"].copy()
    bed_time = np.arange(len(combat_bed)) / RATE
    combat_bed *= edge(bed_time[:, None] / 0.8)
    span = len(mix) - round(6.7 * RATE)
    mix[-span:] += combat_bed[:span] * 0.49
    placements = (
        ("Hover", 0.4, .7, -.3), ("Click", .8, .9, -.1), ("Selection", 1.28, .86, .13),
        ("OrderAccepted", 1.9, .86, 0), ("OrderRejected", 2.44, .65, 0),
        ("Research", 3.15, .94, 0), ("Building", 4.13, .84, -.08),
        ("Colony", 4.96, .95, .09), ("EnginePulse", 6.25, .64, -.22),
        ("JumpTransit", 7.0, .80, 0), ("BattleStart", 8.4, .91, 0),
        ("FireKinetic", 9.54, .80, -.43), ("ShieldImpact", 9.82, .80, .34),
        ("FireEnergy", 10.43, .80, .38), ("HullImpact", 10.75, .78, -.30),
        ("FirePlasma", 11.49, .80, -.38), ("FireTorpedo", 12.52, .80, .34),
        ("ShipExplosion", 13.12, .95, -.07), ("BattleEnd", 15.45, .87, 0),
    )
    for name, when, gain, pan in placements:
        place(name, when, gain, pan)
    mix *= (edge(t / 0.15) * edge((seconds - t) / 1.2))[:, None]
    peak = np.max(np.abs(mix))
    save_wav(path, mix * (amp(-3) / peak))


def main() -> None:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--output", type=Path, default=ROOT / "Assets" / "Audio" / "Studio")
    parser.add_argument("--preview", type=Path)
    parser.add_argument("--verify-only", action="store_true")
    args = parser.parse_args()
    output = args.output.resolve()
    expected = {f"S_{cue.name}.wav" for cue in CUES}
    sounds = {}
    if args.verify_only:
        if args.preview is not None:
            parser.error("--preview requires a render")
    else:
        if output.exists() and any(output.iterdir()):
            parser.error(f"Choose an empty output directory: {output}")
        if args.preview is not None and (
            args.preview.suffix.lower() != ".wav"
            or args.preview.exists() or args.preview.resolve().is_relative_to(output)
        ):
            parser.error("Choose a new .wav preview file outside the WAV source directory")
        output.mkdir(parents=True, exist_ok=True)
        for index, cue in enumerate(CUES):
            samples = render(cue, 742_000 + index)
            save_wav(output / f"S_{cue.name}.wav", samples)
            if args.preview is not None:
                sounds[cue.name] = samples

    if {path.name for path in output.glob("*.wav")} != expected:
        raise ValueError("Unexpected WAV roster")
    total = sum((output / name).stat().st_size for name in expected)
    if total > MAX_SOURCE_BYTES:
        raise ValueError("Source WAV payload exceeds the shipping budget")
    clips = [inspect_cue(cue, output / f"S_{cue.name}.wav") for cue in CUES]
    manifest = {
        "schema": SCHEMA, "sampleRate": RATE, "bytes": total,
        "provenance": "Original, sample-free procedural synthesis for Pax Aeterna",
        "numpyVersion": np.__version__, "clips": clips,
    }
    manifest_path = output / "manifest.json"
    if args.verify_only:
        original = json.loads(manifest_path.read_text(encoding="utf8"))
        # The verifier itself need not use the generator's NumPy version.
        manifest["numpyVersion"] = original.get("numpyVersion")
        if original != manifest:
            raise ValueError("WAV metadata or SHA-256 differs from manifest")
    else:
        manifest_path.write_text(json.dumps(manifest, indent=2) + "\n", encoding="utf8")
        if args.preview is not None:
            args.preview.parent.mkdir(parents=True, exist_ok=True)
            listening_preview(args.preview, sounds)

    print(f"Verified {len(clips)} studio cues, {sum(cue.loop for cue in CUES)} loops, {total:,} bytes")


if __name__ == "__main__":
    main()
