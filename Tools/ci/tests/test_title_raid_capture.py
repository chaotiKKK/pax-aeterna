#!/usr/bin/env python3
"""Validate visible title-raid evidence against the intended combat beats."""

from __future__ import annotations

import json
import sys
from pathlib import Path


def validate(path: Path) -> list[str]:
    report = json.loads(path.read_text(encoding="utf-8"))
    raid = report.get("titleRaid")
    if not isinstance(raid, dict):
        return [f"{path}: missing titleRaid evidence"]

    phase = raid.get("requestedPhase")
    errors: list[str] = []
    if phase == "RaidCrossfire":
        cores = (
            "defenseCoreVisible",
            "secondDefenseCoreVisible",
            "raiderCoreVisible",
        )
        if not all(raid.get(name) is True for name in cores):
            errors.append(f"{path}: crossfire must show all three laser cores")
        muzzles = (
            "defenseMuzzleVisible",
            "secondDefenseMuzzleVisible",
            "raiderMuzzleVisible",
        )
        if not any(raid.get(name) is True for name in muzzles):
            errors.append(f"{path}: crossfire must show at least one muzzle flash")
    elif phase == "RaidFirstBreak":
        if raid.get("terranFragmentCount") != 12 or raid.get("crystallineFragmentCount") != 0:
            errors.append(
                f"{path}: first breakup must report 12 Terran fragments and 0 crystalline; "
                f"got {raid.get('terranFragmentCount')} and {raid.get('crystallineFragmentCount')}"
            )
    elif phase == "RaidSecondBreak":
        if raid.get("terranFragmentCount") != 0 or raid.get("crystallineFragmentCount") != 12:
            errors.append(
                f"{path}: second breakup must report 0 Terran and 12 crystalline fragments; "
                f"got {raid.get('terranFragmentCount')} and {raid.get('crystallineFragmentCount')}"
            )
    else:
        errors.append(f"{path}: unsupported title-raid phase {phase!r}")
    return errors


def main(argv: list[str]) -> int:
    if not argv:
        print("usage: test_title_raid_capture.py FRAME.json [FRAME.json ...]", file=sys.stderr)
        return 2
    errors = [error for arg in argv for error in validate(Path(arg))]
    if errors:
        print("\n".join(errors), file=sys.stderr)
        return 1
    print(f"PASS: {len(argv)} title-raid capture(s) show the expected beat")
    return 0


if __name__ == "__main__":
    raise SystemExit(main(sys.argv[1:]))
