"""Run inside Unreal to prove rejected sources preserve canonical asset bytes.

No engine processes are launched here. The caller owns the Editor process and
must serialize it with production import/build operations.
"""
from pathlib import Path
import datetime
import hashlib
import json
import sys
import uuid
import unreal

SCRIPT_DIR = Path(__file__).resolve().parent
if str(SCRIPT_DIR) not in sys.path:
    sys.path.insert(0, str(SCRIPT_DIR))
import import_assets
from import_contract import ImportValidationError


def content_hashes(directory):
    return {str(path.relative_to(directory)): hashlib.sha256(path.read_bytes()).hexdigest()
            for path in sorted(directory.rglob("*")) if path.is_file()}


def main():
    project = SCRIPT_DIR.parents[2]
    content = project / "Content/Pax"
    original = content_hashes(content)
    if not original:
        raise RuntimeError("No canonical Content/Pax assets available for failure trial")
    run_id = datetime.datetime.now(datetime.timezone.utc).strftime("%Y%m%dT%H%M%S") + "_" + uuid.uuid4().hex[:8]
    output = project / "Saved/PaxImport" / ("failure-proof-" + run_id)
    output.mkdir(parents=True)
    trials = []
    for kind in ("missing", "broken"):
        source = output / kind
        source.mkdir()
        if kind == "broken":
            (source / "CRV_Lance_01.fbx").write_bytes(b"deliberately invalid FBX for preflight regression")
        import_assets.ROOT = source
        try:
            import_assets.main()
        except ImportValidationError as error:
            if not str(error).startswith("Source preflight failed before asset writes:"):
                raise
        else:
            raise RuntimeError("Invalid {} source was incorrectly accepted".format(kind))
        after = content_hashes(content)
        if after != original:
            raise RuntimeError("Canonical asset bytes changed during {} failure trial".format(kind))
        trials.append(dict(case=kind, rejected=True, canonical_files_unchanged=len(original)))
    receipt = dict(success=True, canonical_hashes=original, trials=trials)
    (output / "proof.json").write_text(json.dumps(receipt, indent=2), encoding="utf8")
    unreal.log("[PaxImportFailure] PASS: missing and broken FBX rejected; {} canonical files byte-identical; proof {}".format(
        len(original), output / "proof.json"))


if __name__ == "__main__":
    main()
