"""Archive a local beta and verify every archived byte against its source file."""
import argparse
import hashlib
import json
from pathlib import Path
from zipfile import ZipFile, ZIP_DEFLATED


def sha(stream):
    result = hashlib.sha256()
    for block in iter(lambda: stream.read(1024 * 1024), b""):
        result.update(block)
    return result.hexdigest()


def main():
    parser = argparse.ArgumentParser()
    parser.add_argument("--package", type=Path, required=True)
    parser.add_argument("--output", type=Path, required=True)
    parser.add_argument("--receipt", type=Path, required=True)
    args = parser.parse_args()
    root = args.package.resolve(strict=True)
    output = args.output.resolve()
    assert not output.is_relative_to(root), "Archive must be outside its input"
    assert not output.exists() and not args.receipt.exists(), "Refusing overwrite"
    assert (root / "PaxAeterna.exe").is_file()
    assert (root / "PaxAeterna/Binaries/Win64/PaxAeterna.exe").is_file()
    files = sorted(p for p in root.rglob("*") if p.is_file()
                   and not set(p.relative_to(root).parts).intersection(("Saved", "BetaLogs", "BetaUserData")))
    prefix = output.stem
    records = []
    with ZipFile(output, "x", compression=ZIP_DEFLATED, compresslevel=5) as archive:
        for path in files:
            assert path.resolve(strict=True).is_relative_to(root), "External link in package"
            relative = path.relative_to(root).as_posix()
            with path.open("rb") as stream:
                digest = sha(stream)
            archive.write(path, f"{prefix}/{relative}")
            records.append({"path": relative, "bytes": path.stat().st_size, "sha256": digest})
    with ZipFile(output) as archive:
        assert len(archive.namelist()) == len(records)
        for record in records:
            name = f"{prefix}/{record['path']}"
            assert archive.getinfo(name).file_size == record["bytes"]
            with archive.open(name) as stream:
                assert sha(stream) == record["sha256"], f"Archive content mismatch: {name}"
    with output.open("rb") as stream:
        archive_digest = sha(stream)
    receipt = {"purpose": "local Development beta, not public-release acceptance",
               "package": str(root), "archive": str(output), "verified": True,
               "fileCount": len(records), "archiveBytes": output.stat().st_size,
               "archiveSHA256": archive_digest, "files": records}
    with args.receipt.open("x", encoding="utf-8") as stream:
        json.dump(receipt, stream, indent=2)
    print(json.dumps({key: receipt[key] for key in ("archive", "verified", "fileCount", "archiveBytes", "archiveSHA256")}))


if __name__ == "__main__":
    main()
