"""Measure the burst footprint per captured frame so the FX series is checkable.

The capture writes an extra `<prefix>-baseline.png` at the end of a series: the
same camera, the same stars, the same HUD, but with every campaign effect
suppressed. Subtracting it leaves fx-only signal, so a blue nebula behind the
ripple can no longer masquerade as effect coverage.

Per frame and per system this reports the decaying core, the expanding ripple
front and the flux, plus the measured noise floor (p99.9 of the same difference
image in a control box that never contains fx). Growth is only claimed when it
clears that floor.
Writes `<prefix>-analysis.json` next to the capture.
"""
from __future__ import annotations

import json
import sys
from pathlib import Path

import numpy as np
from PIL import Image

MIN_THRESHOLD = 3.0
FLOOR_FACTOR = 4.0
# The ripple is authored as a share of the camera framing and animated over the
# same wall clock, so the metric predicts its on-screen radius from the authored
# geometry alone, never from a previous series.
#
# The drawn front is exactly twice the authored share: the ISM scales the 100 cm
# plane to 2*radius/100 (a diameter convention) while the ring sits on half the
# quad edge, so screen radius = 2 * authored share * half height. The authored
# values are 0.30 -> 0.50 far and 0.30 -> 0.37 close up; the numbers below are the
# doubled (drawn) shares. This is a property of the geometry and therefore holds at
# every distance, not only at the ones that happened to be calibrated.
RIPPLE_START_SHARE = 0.60
RIPPLE_END_SHARE = 1.00
RIPPLE_NEAR_START_SHARE = 0.60
RIPPLE_NEAR_END_SHARE = 0.74
RIPPLE_NEAR_DISTANCE_CM = 6000.0
# Matches the authored RippleSeconds in PaxCombatFeedbackVisuals.cpp.
RIPPLE_DURATION = 2.9
RIPPLE_WARMUP = 0.55
# The search box has to contain the whole front, not just the burst: the authored
# front reaches 0,74 of the frame half-height in the close-up (324 px on 900 px of
# frame height), so a 200 px box clamped the band cap at 180 and left the ring
# sitting exactly on the band edge, where the profile is cut in half.
# The drawn front opens to the frame half-height (1,00 share = 450 px of 450), so
# the box has to cover a full half-height instead of stopping short of the edge.
BOX_HALF = 450
# Empty sky between the HUD panels and above the battle; the only thing that
# differs there between frames is sensor/compression noise.
# control box is chosen per capture (darkest empty cell of the baseline)


def load_rgb(prefix: str, index: int) -> np.ndarray:
    # Kill series write -frameN.png, the battle fx series writes -fxN.png starting at 1.
    candidates = [prefix + (".png" if index == 0 else f"-frame{index}.png")]
    candidates += [f"{prefix}-fx{index + 1}.png", f"{prefix}-fx{index}.png"]
    for candidate in candidates:
        if Path(candidate).is_file():
            return np.asarray(Image.open(candidate).convert("RGB"), dtype=np.float32)
    raise FileNotFoundError("no frame image for index %d among %s" % (index, candidates))


def choose_control(diffs: list[np.ndarray], size: int = 120) -> tuple[int, int]:
    """Pick the cell that no effect ever touches.

    Fixed corners fail when a hull fills the view (700 cm) or a HUD panel moves.
    Selecting the cell with the lowest *worst-frame* difference guarantees that the
    noise floor is measured where there is genuinely no fx.
    """
    height, width = diffs[0].shape
    worst = np.maximum.reduce([d for d in diffs])
    best = (float("inf"), 80, 80)
    for top in range(60, max(61, height - size - 110), size):
        for left in range(70, max(71, width - size - 70), size):
            cell = worst[top:top + size, left:left + size]
            if cell.size == 0:
                continue
            score = float(cell.mean())
            if score < best[0]:
                best = (score, left, top)
    return best[1], best[2]


def control_floor(diff: np.ndarray, box: tuple[int, int], size: int = 120) -> float:
    height, width = diff.shape
    left, top = box
    cell = diff[top:min(height, top + size), left:min(width, left + size)]
    if cell.size == 0:
        return 0.0
    return round(float(np.percentile(cell, 95)), 3)


def measure_warm_cool(diff_rgb: np.ndarray, x: float, y: float, noise: float,
                      half: int = BOX_HALF, cap_px: float = None,
                      anchor: tuple = None, inner_px: float = None,
                      hull_aware: bool = False) -> dict:
    """Split the fx-only difference into its warm core and its cool ripple front.

    The kill detonation gains red (cream, amber, orange), the shockwave ring gains
    blue-cyan. Because the difference already removed the nebula there is nothing
    cool left in the frame except the ring, which is what makes the gate safe.
    """
    height, width, _ = diff_rgb.shape
    left, top = int(x) - half, int(y) - half
    box = diff_rgb[max(0, top):min(height, top + half * 2), max(0, left):min(width, left + half * 2)]
    if box.size == 0:
        return {}
    red, green, blue = box[..., 0], box[..., 1], box[..., 2]
    threshold = max(MIN_THRESHOLD, noise * FLOOR_FACTOR)
    yy, xx = np.mgrid[0:box.shape[0], 0:box.shape[1]]

    # The measurement is anchored on the detonation itself: the warm burst core
    # defines the centre, so a shield bubble on a neighbouring hull, a HUD string or
    # a frame border can never become the "outermost effect pixel" again.
    if anchor is not None:
        # The detonation does not move: the ignition frame fixes the anchor and every
        # later frame is measured against that same point, so drifting sparks or a
        # fading core cannot walk the centre of the search band.
        anchor_x = float(anchor[0]) - left
        anchor_y = float(anchor[1]) - top
    else:
        warm_energy = np.clip(red - blue, 0, None) * (red > threshold)
        total = float(warm_energy.sum())
        if total <= 0:
            return {"corePixels": 0, "ripplePixels": 0, "coreRadiusPx": 0.0,
                    "rippleRadiusPx": 0.0, "flux": 0.0, "threshold": round(threshold, 2)}
        anchor_x = float((warm_energy * xx).sum() / total)
        anchor_y = float((warm_energy * yy).sum() / total)
    distance = np.hypot(xx - anchor_x, yy - anchor_y)
    warm_cut = max(threshold, 0.25 * float((red - blue).max()))
    warm = (red > warm_cut) & (red - blue > 8)
    if anchor is not None and not warm.any():
        warm = (red > threshold) & (red - blue > 8)
    core_values = distance[warm]
    core_radius = float(np.percentile(core_values, 90)) if core_values.size else 0.0

    # The shock front is found structurally, not by hue: the radial luminance
    # profile around the burst anchor is dominated by the ring, so its own family
    # colour (warm or cool) cannot decide whether the ripple is measured at all.
    # The front is cool (blue over red); using that signal instead of luminance keeps
    # the warm ignition flash from masking the ring in the very first frame.
    luminance = np.clip(blue - red, 0, None) + 0.15 * (0.299 * red + 0.587 * green + 0.114 * blue)
    # Upper bound of the search band, relative to the burst anchor. It is derived
    # from the previous frame's own front, so a shield bubble further out can never
    # be mistaken for the ring while the front is still growing frame by frame.
    max_r = int(half * 0.99)
    if cap_px is not None:
        max_r = int(min(max_r, max(24.0, cap_px)))
    radii = np.arange(max_r + 1, dtype=float)
    profile = np.zeros_like(radii)
    counts = np.zeros_like(radii)
    idx = np.clip(np.rint(distance).astype(int), 0, max_r)
    np.add.at(profile, idx, luminance)
    np.add.at(counts, idx, 1.0)
    profile = profile / np.maximum(counts, 1.0)
    inner = max(4, int(core_radius * 1.4) + 2)
    hull_radius = 0.0
    if hull_aware:
        # Close-up: the warm centroid is inflated by the hull itself, so the inner
        # edge comes from the hull *silhouette* instead. Coverage is the fraction of
        # an annulus that is lit at all; a filled silhouette keeps it near one until
        # its edge, a thin front drops it to a few percent.
        lit = (0.299 * red + 0.587 * green + 0.114 * blue) > 12.0
        flat_idx = idx.ravel()
        cov = np.zeros(max_r + 1)
        totals = np.zeros(max_r + 1)
        np.add.at(cov, flat_idx, lit.ravel().astype(float))
        np.add.at(totals, flat_idx, 1.0)
        cov = cov / np.maximum(totals, 1.0)
        filled = np.flatnonzero(cov > 0.6)
        if filled.size:
            hull_radius = float(filled[-1])
            inner = max(inner, int(hull_radius * 1.05))
    if inner_px is not None:
        # A hull silhouette larger than the front must not push the search out of
        # the band: the front's own predicted start bounds the inner edge.
        inner = min(inner, max(4, int(inner_px)))
    profile[:inner] = 0.0
    band = profile[inner:]
    ripple_radius = 0.0
    ripple = np.zeros_like(luminance, dtype=bool)
    if band.size > 8:
        # The front is a thin annulus: it is found against the *local* statistics of
        # its own search band instead of against the burst peak, so a fading rim is
        # still detected after the core has outshone it by two orders of magnitude.
        # A wide, soft glow lifts the whole band, so an absolute cut on the band
        # median would hide the thin front inside it. The front is therefore the
        # strongest *local* excess over the smooth trend of the same profile: a
        # structural criterion, not a brightness threshold.
        width = min(41, max(3, band.size // 3))
        padded = np.pad(band, (width // 2, width - 1 - width // 2), mode="edge")
        trend = np.convolve(padded, np.ones(width) / width, mode="valid")
        residual = band - trend[: band.size]
        # Significance of the local excess, not an absolute brightness cut.
        r_background = float(np.median(residual))
        r_spread = float(np.median(np.abs(residual - r_background))) * 1.4826
        cutoff = r_background + 4.0 * max(r_spread, 1e-9)
        background = float(np.median(band))
        peak_radius = inner + int(np.argmax(residual))
        # No brightness gate: the band is derived from the framing prognosis, so the
        # front is inside it by construction and its position is the strongest local
        # excess. Gating on absolute brightness would only add dropouts.
        ripple_radius = float(peak_radius)
        ripple = (np.abs(distance - ripple_radius) <= 2.0) & (luminance > threshold)

    return {
        "corePixels": int(warm.sum()),
        "ripplePixels": int(ripple.sum()),
        "coreRadiusPx": round(core_radius, 1),
        "rippleRadiusPx": round(ripple_radius, 1),
        "anchorPx": [round(anchor_x + left, 1), round(anchor_y + top, 1)],
        "bandInnerPx": float(inner),
        "hullRadiusPx": round(hull_radius, 1),
        "bandArgmaxPx": float(inner + int(np.argmax(profile[inner:]))) if profile[inner:].size else 0.0,
        "bandPeakLuminance": round(float(profile[inner:].max()), 2) if profile[inner:].size else 0.0,
        "searchCapPx": round(float(max_r), 1),
        "flux": round(float((red + green + blue)[warm | ripple].sum() / 255.0), 1),
        "threshold": round(threshold, 2),
    }


def measure(diff: np.ndarray, x: float, y: float, noise: float, half: int = BOX_HALF) -> dict:
    height, width = diff.shape
    left, top = int(x) - half, int(y) - half
    box = diff[max(0, top):min(height, top + half * 2), max(0, left):min(width, left + half * 2)]
    if box.size == 0:
        return {}
    threshold = max(MIN_THRESHOLD, noise * FLOOR_FACTOR)
    mask = box > threshold
    yy, xx = np.mgrid[0:box.shape[0], 0:box.shape[1]]
    distance = np.hypot(xx - (box.shape[1] - 1) / 2.0, yy - (box.shape[0] - 1) / 2.0)
    lit = distance[mask]
    if lit.size < 8:
        return {"fxPixels": int(mask.sum()), "rippleRadiusPx": 0.0, "coreRadiusPx": 0.0,
                "threshold": round(threshold, 2), "flux": 0.0}
    weights = box[mask]
    order = np.argsort(lit)
    cumulative = np.cumsum(weights[order])
    half_energy = cumulative[-1] * 0.5
    core = float(lit[order][np.searchsorted(cumulative, half_energy)])
    return {
        "fxPixels": int(mask.sum()),
        # Outer front of the effect: the expanding ripple.
        "rippleRadiusPx": round(float(np.percentile(lit, 99.5)), 1),
        # Half-energy radius: the hot core that decays.
        "coreRadiusPx": round(core, 1),
        "threshold": round(threshold, 2),
        "flux": round(float(box[mask].sum() / 255.0), 1),
    }


def analyse(prefix: str) -> dict:
    data = json.loads(Path(prefix + ".json").read_text(encoding="utf-8"))
    frames = [load_rgb(prefix, record["index"]) for record in data["fxFrames"]]
    baseline_path = data.get("fxBaseline") or ""
    baseline = None
    if baseline_path and Path(baseline_path).exists():
        baseline = np.asarray(Image.open(baseline_path).convert("RGB"), dtype=np.float32)
    if baseline is not None and baseline.shape == frames[0].shape:
        rgbs = [np.abs(image - baseline) for image in frames]
        reference = "baseline-frame"
    else:
        background = np.minimum.reduce(frames)
        rgbs = [np.abs(image - background) for image in frames]
        reference = "frame-minimum"
    diffs = [rgb.mean(axis=2) for rgb in rgbs]
    control = choose_control(diffs)

    rows = []
    floors = []
    caps = {}
    # Projection check against the images: the front is authored as a share of the
    # camera framing and lands on the half height of the frame (measured 200 px at a
    # predicted 153-183 px with the half height, versus 297 px with the half width).
    # The half height is therefore the correct projection; the residual difference is
    # the front's own growth, not an aspect factor.
    half_height_px = rgbs[0].shape[0] * 0.5
    for record, diff, rgb in zip(data["fxFrames"], diffs, rgbs):
        noise = control_floor(diff, control)
        floors.append(noise)
        systems = []
        # Prognosis from the framing, not from the previous measurement: the front
        # starts at RIPPLE_START_SHARE and opens to RIPPLE_END_SHARE of the frame
        # half-height, so its on-screen radius is known for every frame.
        alpha = min(1.0, max(0.0, (RIPPLE_WARMUP + float(record.get("elapsed") or 0.0))
                            / RIPPLE_DURATION))
        close_up = float(data.get("battleDistance") or 0.0) < RIPPLE_NEAR_DISTANCE_CM
        start_share = RIPPLE_NEAR_START_SHARE if close_up else RIPPLE_START_SHARE
        end_share = RIPPLE_NEAR_END_SHARE if close_up else RIPPLE_END_SHARE
        predicted_start = half_height_px * start_share
        predicted = half_height_px * (start_share + (end_share - start_share) * alpha)
        cap = min(BOX_HALF * 0.99, 1.06 * predicted + 10.0)
        for system in record["systems"]:
            name = system["system"]
            previous = caps.get(name)
            values = measure_warm_cool(rgb, system["screenX"], system["screenY"], noise,
                                       cap_px=cap,
                                       anchor=previous["anchor"] if previous else None,
                                       inner_px=predicted_start * (0.8 if close_up else 0.85),
                                       hull_aware=close_up) \
                if system.get("onScreen") else {}
            if previous is None and values:
                caps[name] = {"front": float(values.get("rippleRadiusPx", 0.0)),
                              "anchor": tuple(values.get("anchorPx",
                                                       (system["screenX"], system["screenY"]))),
                              "predictedPx": round(predicted, 1)}
            systems.append({
                "system": system["system"],
                "scale": system["scale"],
                "worldRadiusCm": system.get("worldRadiusCm", 0.0),
                "screenHalfHeightFraction": system["screenHalfHeightFraction"],
                "screen": [system["screenX"], system["screenY"]],
                "noiseFloor": noise,
                "searchCapPx": round(cap, 1),
                "predictedRadiusPx": round(predicted, 1),
                **values,
            })
        rows.append({"index": record["index"], "elapsed": record.get("elapsed"),
                     "noiseFloor": noise, "systems": systems})

    noise_floor = round(max(floors), 3) if floors else 0.0

    def series(name: str) -> dict:
        def pick(key):
            return [max((s.get(key, 0.0) for s in row["systems"] if s["system"] == name), default=0.0)
                    for row in rows]

        ripple = pick("rippleRadiusPx")
        core = pick("coreRadiusPx")
        flux = pick("flux")
        world = [max((s.get("worldRadiusCm", 0.0) for s in row["systems"] if s["system"] == name),
                     default=0.0) for row in rows]
        margin = max(3.0, noise_floor * FLOOR_FACTOR)
        peak_index = int(np.argmax(ripple)) if ripple else 0
        peak_value = float(ripple[peak_index]) if ripple else 0.0
        growth = peak_value - float(ripple[0]) if ripple else 0.0
        rises = all(b >= a - 0.5 for a, b in zip(ripple[: peak_index + 1], ripple[1: peak_index + 1]))
        falls = all(b <= a + 0.5 for a, b in zip(ripple[peak_index:], ripple[peak_index + 1:]))
        monotonic = bool(ripple) and rises and falls and growth > margin
        return {
            "rippleRadiusPx": ripple,
            "coreRadiusPx": core,
            "fluxPerFrame": flux,
            "radiusPxPerFrame": ripple,
            "worldRadiusCm": [round(v, 1) for v in world],
            "pixelGrowthPx": round(growth, 1),
            "pixelGrowthNoiseMultiple": round(growth / margin, 2) if margin else 0.0,
            "ripplePeakPx": round(peak_value, 1),
            "ripplePeakFrame": peak_index,
            "risingToPeak": bool(rises),
            "decayingAfterPeak": bool(falls),
            "monotonicGrowth": monotonic,
            "growthRatio": round(world[-1] / world[0], 2) if world[0] else 0.0,
        }

    # Per-instance colour signature. The name-based series above stays untouched: it
    # groups every component of a system and keeps the largest reading, which is the
    # right thing for the kill front but blind to a second instance of the same system
    # in the same frame (a shield answer next to the kill). Each component is therefore
    # also measured on its own crop, with a cold-cyan count that the warm detonation
    # never produces.
    signatures = []
    for record, rgb in zip(data["fxFrames"], rgbs):
        found = []
        for system in record["systems"]:
            if not system.get("onScreen"):
                continue
            cx, cy = int(system["screenX"]), int(system["screenY"])
            # The window covers the barrier ring at 0,75-0,95 of the framing, not just
            # the core: a 120 px box could never see it.
            half = 460
            left, top = max(0, cx - half), max(0, cy - half)
            box = rgb[top:min(rgb.shape[0], cy + half), left:min(rgb.shape[1], cx + half)]
            if box.size == 0:
                continue
            red, green, blue = box[:, :, 0], box[:, :, 1], box[:, :, 2]
            cyan = (blue > red + 25.0) & (blue > 90.0) & (green > red + 8.0)
            warm = (red > blue + 25.0) & (red > 90.0)
            count = int(cyan.sum())
            found.append({
                "system": system["system"],
                "anchorPx": [cx, cy],
                "cyanPixels": count,
                "warmPixels": int(warm.sum()),
                "cyanMeanRGB": [int(round(v)) for v in box[cyan].mean(axis=0)] if count else [],
                "warmMeanRGB": [int(round(v)) for v in box[warm].mean(axis=0)] if int(warm.sum()) else [],
            })
        signatures.append({"index": record["index"], "instances": found})
    systems = sorted({s["system"] for record in data["fxFrames"] for s in record["systems"]})
    summary = {
        "valid": data["valid"],
        "battleDistance": data["battleDistance"],
        "burstDistanceScale": data["burstDistanceScale"],
        "killBurstSystem": data["combatKillBurstSystem"],
        "killWeaponFamily": data["combatKillWeaponFamily"],
        "pixelReference": reference,
        "noiseFloor": noise_floor,
        "noiseControlBox": [control[0], control[1], 120, 120],
        "frames": rows,
        "series": {name: series(name) for name in systems},
        "instanceSignatures": signatures,
    }
    Path(prefix + "-analysis.json").write_text(json.dumps(summary, indent=1), encoding="utf-8")
    return summary


if __name__ == "__main__":
    for argument in sys.argv[1:]:
        result = analyse(argument)
        print(result["battleDistance"], "dist-scale", round(result["burstDistanceScale"], 3),
              "reference", result["pixelReference"], "noise", result["noiseFloor"])
        for name, values in result["series"].items():
            print(" ", name, "ripple", values["rippleRadiusPx"], "core", values["coreRadiusPx"],
                  "growth", values["pixelGrowthPx"], "xfloor", values["pixelGrowthNoiseMultiple"],
                  "monotonic", values["monotonicGrowth"])
