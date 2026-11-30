"""Read-only comparison for the final package handoff; never refreshes canonical data."""
import argparse
from datetime import datetime, timezone
import hashlib
import json
from pathlib import Path

ROOT=Path(__file__).resolve().parents[2]

def inspect_original(original,canonical=ROOT/"Data/ResearchCatalog"):
    original=Path(original);canonical=Path(canonical)
    if not original.is_dir():raise ValueError("Original project directory is unavailable")
    manifest=json.loads((canonical/"manifest.json").read_text(encoding="utf8"))
    def names():return sorted(["README.md"]+[p.relative_to(original).as_posix() for d in ("data","design","tools") for p in (original/d).rglob("*") if p.is_file()])
    before_names=names();raw={name:(original/name).read_bytes() for name in before_names}
    hashes={name:hashlib.sha256(data).hexdigest() for name,data in raw.items()}
    expected=manifest["files"]
    after_names=names();after={name:hashlib.sha256((original/name).read_bytes()).hexdigest() for name in after_names}
    added=sorted(set(hashes)-set(expected));removed=sorted(set(expected)-set(hashes))
    changed=sorted(name for name in set(hashes)&set(expected) if hashes[name]!=expected[name]["sha256"])
    counts={}
    for filename,label in (("research","technologies"),("buildings","buildings"),("ships","hulls"),("stats","stats"),("modules","modules"),("races","races")):
        key="data/"+filename+".json"
        if key in raw:
            try:counts[label]=len(json.loads(raw[key]))
            except (ValueError,TypeError):counts[label]=None
    return {"checkedUTC":datetime.now(timezone.utc).isoformat(),"stableRead":hashes==after,"hasDrift":bool(added or removed or changed),
        "added":added,"removed":removed,"changed":changed,"currentCounts":counts,"capturedCounts":manifest.get("expectedCounts",{}),
        "canonicalDataUnchanged":True,"action":"Read-only report; no source copying or regeneration"}

def main(argv=None):
    parser=argparse.ArgumentParser(description=__doc__);parser.add_argument("--original",type=Path,required=True)
    args=parser.parse_args(argv);report=inspect_original(args.original)
    print(json.dumps(report,ensure_ascii=False,indent=2));return 0 if report["stableRead"] else 2

if __name__=="__main__":raise SystemExit(main())
