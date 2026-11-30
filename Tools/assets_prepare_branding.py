"""Preserve the explicitly supplied studio screen as an unchanged PNG source."""
import argparse
import hashlib
import json
import struct
from datetime import datetime, timezone
from pathlib import Path

parser = argparse.ArgumentParser(description=__doc__)
parser.add_argument('--source', type=Path, required=True)
parser.add_argument('--output', type=Path, required=True)
args = parser.parse_args()
raw = args.source.read_bytes()
if raw[:8] != b'\x89PNG\r\n\x1a\n' or raw[12:16] != b'IHDR':
    raise SystemExit('The supplied file is not the inspected PNG.')
width, height = struct.unpack_from('>II', raw, 16)
digest = hashlib.sha256(raw).hexdigest()
if (width, height) != (2560, 1440) or digest != '980c3f40982e4872ed77d5dee3e068f2abae677d31020a901fddb04691db352c':
    raise SystemExit('Source identity differs from the user-supplied and visually inspected logo.')
args.output.mkdir(parents=True, exist_ok=False)
destination = args.output / 'chaotiKKK_logo.png'
with destination.open('xb') as stream:
    stream.write(raw)
if hashlib.sha256(destination.read_bytes()).hexdigest() != digest or hashlib.sha256(args.source.read_bytes()).hexdigest() != digest:
    raise SystemExit('Original or copied logo changed during preservation.')
receipt = dict(schema=1, capturedUTC=datetime.now(timezone.utc).isoformat(),
    source=str(args.source.resolve()), originalFilename=args.source.name,
    payload='chaotiKKK_logo.png', bytes=len(raw), sha256=digest, width=width, height=height,
    format='PNG', pixelsModified=False, originalUnchanged=True,
    authorization='User explicitly requested this supplied branding screen as the first screen for three seconds, then the main menu.',
    licenseStatus='User-supplied branding; no CC0 or independently verified public redistribution license is asserted.',
    intendedObjectPath='/Game/Pax/UserAssets/20261117/UI/T_ChaotiKKK_StudioLogo.T_ChaotiKKK_StudioLogo')
with (args.output / 'branding-provenance.json').open('x', encoding='utf-8', newline='\n') as stream:
    json.dump(receipt, stream, indent=2, ensure_ascii=False)
    stream.write('\n')
print(json.dumps(receipt))
