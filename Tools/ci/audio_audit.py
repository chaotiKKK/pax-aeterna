"""Fail-closed audit for every cue referenced by the Pax audio code.

The audit combines the three independently checkable facts:

1. every EPaxAudioCue::Name in the C++/header sources exists in the runtime table
   and in the authored manifest,
2. every manifest clip has a real package under Content and a matching 48 kHz WAV,
3. every WAV decodes to a non-silent waveform with the authored metadata.

The Unreal loader half is deliberately separate (Tools/unreal/Audit/audit_studio_audio.py)
and is required by Tools/ci/audit_audio.ps1. This module never pretends that looking
at a .uasset file proves the engine can load it.
"""

from __future__ import annotations

import argparse
import hashlib
import json
import re
import sys
import wave
from pathlib import Path

import numpy as np

ROOT = Path(__file__).resolve().parents[2]
HEADER = ROOT / "Source/PaxGame/Public/PaxGameAudioSubsystem.h"
CPP = ROOT / "Source/PaxGame/Private/PaxGameAudioSubsystem.cpp"
MANIFEST_PATH = ROOT / "Assets/Audio/Studio/manifest.json"
WAV_ROOT = ROOT / "Assets/Audio/Studio"
PACKAGE_ROOT = ROOT / "Content/Pax/Audio/Studio"
SOURCE_ROOT = ROOT / "Source"
ASSET_TEMPLATE = "/Game/Pax/Audio/Studio/S_{name}.S_{name}"
RATE = 48_000
SILENCE_FLOOR = 1e-5
MIN_ACTIVE_FRACTION = 0.005


class AuditFailure(RuntimeError):
    pass


def require(condition: bool, message: str) -> None:
    if not condition:
        raise AuditFailure(message)


def cue_order() -> list[str]:
    body = HEADER.read_text(encoding="utf-8").split("enum class EPaxAudioCue : uint8", 1)[1]
    body = body.split("};", 1)[0]
    names = re.findall(r"\w+", body[body.index("{") + 1:])
    return [name for name in names if name != "Count"]


def definitions() -> list[tuple[str, str, float]]:
    body = CPP.read_text(encoding="utf-8").split("constexpr FDefinition Definitions[] = {", 1)[1]
    rows: list[tuple[str, str, float]] = []
    for line in body.split("};", 1)[0].splitlines():
        line = line.split("//", 1)[0].strip()
        if not line.startswith("{"):
            continue
        fields = [field.strip() for field in line.strip("{}, ").split(",")]
        require(len(fields) >= 5, f"Malformed FDefinition row: {line}")
        name = fields[0].split('"')[1]
        bus = fields[1].removeprefix("EBus::")
        rows.append((name, bus, float(fields[4])))
    return rows


def referenced_cues() -> dict[str, list[str]]:
    references: dict[str, list[str]] = {}
    for path in sorted(SOURCE_ROOT.rglob("*")):
        if path.suffix.lower() not in {".h", ".cpp", ".inl"}:
            continue
        text = path.read_text(encoding="utf-8", errors="replace")
        for name in re.findall(r"EPaxAudioCue::(\w+)", text):
            if name == "Count":
                continue
            references.setdefault(name, []).append(path.relative_to(ROOT).as_posix())
    return references


def db(value: float) -> float:
    return 20.0 * np.log10(max(value, 1e-12))


def inspect_clip(clip: dict, cue: str) -> dict:
    name = f"S_{cue}"
    path = WAV_ROOT / clip.get("file", "")
    require(path.is_file(), f"MISSING CUE {cue}: source WAV {path.relative_to(ROOT)} does not exist")
    require(not path.is_symlink(), f"UNSAFE CUE {cue}: source WAV is a symlink")
    require(clip.get("name") == name, f"MISMATCHED CUE {cue}: manifest name is not {name}")
    require(clip.get("assetPath") == ASSET_TEMPLATE.format(name=cue),
            f"MISMATCHED CUE {cue}: asset path is not {ASSET_TEMPLATE.format(name=cue)}")
    require(hashlib.sha256(path.read_bytes()).hexdigest() == clip.get("sha256"),
            f"MISMATCHED CUE {cue}: source WAV SHA-256 differs from the manifest")

    with wave.open(str(path), "rb") as source:
        channels = source.getnchannels()
        frames = source.getnframes()
        rate = source.getframerate()
        width = source.getsampwidth()
        decoded = np.frombuffer(source.readframes(frames), dtype="<i2")
    require(width == 2 and rate == RATE == clip.get("sampleRate"),
            f"FORMAT CUE {cue}: expected 16-bit PCM at {RATE} Hz")
    require(channels == clip.get("channels"), f"FORMAT CUE {cue}: channel count differs")
    require(frames == clip.get("frames") and frames > 0,
            f"FORMAT CUE {cue}: frame count differs or is empty")
    samples = decoded.astype(np.float64).reshape(-1, channels) / 32768.0
    peak = float(np.max(np.abs(samples)))
    rms = float(np.sqrt(np.mean(samples * samples)))
    active = float(np.mean(np.abs(samples) > SILENCE_FLOOR))
    require(np.isfinite(samples).all(), f"INVALID CUE {cue}: non-finite samples")
    require(peak >= 1e-3 and rms >= 1e-4 and active >= MIN_ACTIVE_FRACTION,
            f"SILENT CUE {cue}: peak={peak:.8f} rms={rms:.8f} active={active:.6f}")
    require(peak < 1.0, f"CLIPPED CUE {cue}: peak reached full scale")
    require(abs(db(peak) - clip.get("peakDbfs", 0.0)) <= 0.02,
            f"MISMATCHED CUE {cue}: peak differs from the manifest")
    require(abs(db(rms) - clip.get("rmsDbfs", 0.0)) <= 0.02,
            f"MISMATCHED CUE {cue}: RMS differs from the manifest")
    require(float(np.max(np.abs(np.mean(samples, axis=0)))) <= 0.009,
            f"OFFSET CUE {cue}: DC offset exceeds policy")
    if not clip.get("loop"):
        require(not np.any(samples[0]) and not np.any(samples[-1]),
                f"EDGE CUE {cue}: one-shot boundary is not silent")
    else:
        seam = float(np.max(np.abs(samples[0] - samples[-1])))
        require(seam <= 0.008, f"SEAM CUE {cue}: loop boundary discontinuity {seam:.7f}")

    package = PACKAGE_ROOT / f"{name}.uasset"
    require(package.is_file() and package.stat().st_size > 0,
            f"MISSING CUE {cue}: Unreal package {package.relative_to(ROOT)} is absent or empty")
    return {
        "cue": cue,
        "assetPath": clip["assetPath"],
        "source": path.relative_to(ROOT).as_posix(),
        "package": package.relative_to(ROOT).as_posix(),
        "durationSeconds": round(frames / rate, 6),
        "peakDbfs": round(db(peak), 5),
        "rmsDbfs": round(db(rms), 5),
        "activeFraction": round(active, 6),
        "nonSilent": True,
        "packagePresent": True,
    }


def main() -> int:
    parser = argparse.ArgumentParser(description=__doc__)
    parser.add_argument("--json", type=Path, help="Write a fresh JSON evidence file.")
    parser.add_argument("--manifest", type=Path, default=MANIFEST_PATH)
    args = parser.parse_args()
    if args.json:
        args.json = args.json.resolve()
        require(not args.json.exists(), f"Evidence file already exists: {args.json}")
        args.json.parent.mkdir(parents=True, exist_ok=True)

    enum = cue_order()
    table = definitions()
    refs = referenced_cues()
    require(len(enum) == len(set(enum)), "AUDIT FAIL: duplicate cue names in the enum")
    require([name for name, _, _ in table] == enum,
            "AUDIT FAIL: the runtime definition table does not match the enum order")
    unknown = sorted(set(refs) - set(enum))
    require(not unknown, f"UNKNOWN CUE REFERENCE: {', '.join(unknown)}")
    missing_definitions = sorted(set(enum) - {name for name, _, _ in table})
    require(not missing_definitions, f"MISSING CUE DEFINITION: {', '.join(missing_definitions)}")

    manifest = json.loads(args.manifest.read_text(encoding="utf-8"))
    require(manifest.get("schema") == "pax-studio-audio-v1", "AUDIT FAIL: wrong manifest schema")
    require(manifest.get("sampleRate") == RATE, "AUDIT FAIL: wrong manifest sample rate")
    clips = manifest.get("clips", [])
    require([clip.get("cue") for clip in clips] == enum,
            "AUDIT FAIL: manifest cue order or roster differs from the runtime enum")

    records = []
    for (cue, bus, duration), clip in zip(table, clips):
        require(abs(duration - clip.get("durationSeconds", -1.0)) <= 0.00001,
                f"MISMATCHED CUE {cue}: runtime duration {duration} differs from manifest")
        records.append(inspect_clip(clip, cue) | {"bus": bus})

    # A reference is only accepted when it names a manifest-backed cue. This catches
    # the exact class of silent failure where a new PlayCue target has no row.
    for cue in sorted(refs):
        require(cue in enum, f"MISSING CUE {cue}: referenced by {refs[cue][0]}")
    print(f"AUDIO CUE AUDIT PASS cues={len(records)} referenced={len(refs)} "
          f"packages={sum(record['packagePresent'] for record in records)} "
          f"nonSilent={sum(record['nonSilent'] for record in records)}")
    for record in records:
        print(f"  {record['cue']:<26} bus={record['bus']:<13} "
              f"duration={record['durationSeconds']:.6f}s "
              f"peak={record['peakDbfs']:.2f}dBFS rms={record['rmsDbfs']:.2f}dBFS "
              f"active={record['activeFraction']:.3f} package=yes nonSilent=yes")
    if args.json:
        payload = {
            "schema": 1,
            "kind": "PaxAudioCueAudit",
            "valid": True,
            "runtimeCueCount": len(enum),
            "referencedCueCount": len(refs),
            "sampleRate": RATE,
            "minimumActiveFraction": MIN_ACTIVE_FRACTION,
            "records": records,
        }
        args.json.write_text(json.dumps(payload, indent=2) + "\n", encoding="utf-8")
    return 0


if __name__ == "__main__":
    try:
        raise SystemExit(main())
    except AuditFailure as failure:
        print(f"AUDIT FAIL: {failure}", file=sys.stderr)
        raise SystemExit(1)
