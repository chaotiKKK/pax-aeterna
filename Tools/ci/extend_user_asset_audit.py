"""Extend the typed runtime roster only from an actual successful admission."""
import argparse
from collections import Counter
import hashlib
import json
from pathlib import Path
import re

ROOT=Path(__file__).resolve().parents[2]
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--admission',type=Path,required=True)
parser.add_argument('--admission-sha256',required=True)
parser.add_argument('--output-receipt',type=Path,required=True)
args=parser.parse_args()

def sha(path):
    with path.open('rb') as stream:
        return hashlib.file_digest(stream,'sha256').hexdigest()

def require(condition,message):
    if not condition:
        raise SystemExit(message)

require(sha(args.admission)==args.admission_sha256,'Admission receipt identity changed')
data=json.loads(args.admission.read_text(encoding='utf-8'))
require(data.get('success') is True and data.get('canonical_admission_completed') is True
        and data.get('all_input_hashes_unchanged') is True,'Canonical admission has not actually succeeded')
require(not args.output_receipt.exists(),'Audit extension receipt already exists')
canonical=(ROOT/'Content/Pax/UserAssets/20261117').resolve()
files=data['canonical_file_sha256']
require(files and {str(p.resolve()) for p in canonical.rglob('*') if p.is_file()}==set(files),
        'Canonical file membership differs from the actual admission')
for path,record in files.items():
    path=Path(path)
    require(path.resolve().is_relative_to(canonical) and path.stat().st_size==record['size']
            and sha(path)==record['sha256'],'A canonical admitted file changed: '+str(path))
roster=data['canonicalRoster']
require(Counter(r['kind'] for r in roster)=={'Mesh':9,'Material':48,'Texture':40,'SoundWave':173},
        'Unexpected actual admitted asset counts')
target=ROOT/'Source/PaxGame/Private/PaxRuntimeAssetAudit.generated.inl'
old=target.read_text(encoding='utf-8')
pattern=r'^\s*\{TEXT\("([^"\n]+)"\),EAuditKind::(\w+),(\d+),(\d+),(\d+)\},\s*$'
entries=[(p,k,int(l),int(w),int(h)) for p,k,l,w,h in re.findall(pattern,old,re.M)]
require(len(entries)==260 and len({e[0] for e in entries})==260,'Unexpected baseline roster')
require(not any('/UserAssets/20261117/' in e[0] for e in entries),'User roster is already extended')
baseline=re.search(r'ManifestSHA256=TEXT\("([a-f0-9]{64})"\)',old)
require(baseline is not None,'Missing baseline manifest identity')
for row in roster:
    path=row['objectPath'];kind=row['kind']
    require(path.startswith('/Game/Pax/UserAssets/20261117/') and '"' not in path and '\\' not in path,
            'Unexpected admitted object path')
    lods=int(row['lods']) if kind=='Mesh' else 0
    width=int(row['nativeWidth']) if kind=='Texture' else 0
    height=int(row['nativeHeight']) if kind=='Texture' else 0
    require((kind!='Mesh' or lods==3) and (kind!='Texture' or width>0 and height>0),
            'Actual LOD/texture dimensions are absent')
    entries.append((path,kind,lods,width,height))
entries.sort()
require(len(entries)==530 and len({e[0] for e in entries})==530,'Combined runtime roster is not unique')
payload=dict(baselineManifestSHA256=baseline.group(1),admissionSHA256=args.admission_sha256,assets=entries)
manifest=hashlib.sha256(json.dumps(payload,sort_keys=True,separators=(',',':')).encode('utf-8')).hexdigest()
backup=ROOT/'Saved/QualityUpgrade/runtime-asset-audit-before-user-assets.inl'
require(not backup.exists(),'The original roster backup already exists')
backup.write_bytes(target.read_bytes())
lines=['// Generated from the existing260-asset roster and actual canonical user-asset admission.',
       '// Admission receipt SHA256 '+args.admission_sha256,
       '// Baseline manifest SHA256 '+baseline.group(1),
       'static const TCHAR* ManifestSHA256=TEXT("'+manifest+'");',
       'static const FExpectedAsset ExpectedAssets[]={']
lines.extend('    {TEXT("%s"),EAuditKind::%s,%d,%d,%d},'%entry for entry in entries)
lines.append('};')
target.write_text('\n'.join(lines)+'\n',encoding='utf-8')
result=dict(valid=True,admission=str(args.admission.resolve()),admissionSHA256=args.admission_sha256,
            baselineBackup=str(backup),baselineFileSHA256=sha(backup),runtimeManifestSHA256=manifest,
            expectedAssets=len(entries),counts=dict(Counter(e[1] for e in entries)),
            generatedFile=str(target),generatedFileSHA256=sha(target),nativeRebuildAndCookStillRequired=True)
args.output_receipt.parent.mkdir(parents=True,exist_ok=True)
with args.output_receipt.open('x',encoding='utf-8') as stream:
    json.dump(result,stream,indent=2);stream.write('\n')
print(json.dumps(result))
