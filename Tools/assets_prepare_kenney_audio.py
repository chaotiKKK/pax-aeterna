"""Decode the two approved local CC0 packs into measured PCM import sources."""
import array
import concurrent.futures
import hashlib
import json
import math
import re
import shutil
import subprocess
import wave
from datetime import datetime,timezone
from pathlib import Path

ROOT=Path('F:/PaxAeterna')
PACKAGE=ROOT/'Assets/UserImports/2026-11-17'
OUTPUT=ROOT/'Saved/QualityUpgrade/user-assets-20261117/audio-v1'
FFMPEG=Path(shutil.which('ffmpeg') or '')
FFPROBE=FFMPEG.with_name('ffprobe.exe')

def sha(path):
    with path.open('rb') as stream:return hashlib.file_digest(stream,'sha256').hexdigest()

def convert(source):
    source_hash=sha(source)
    group='Interface' if 'interface-sounds' in str(source).lower() else 'SciFi'
    name='S_'+re.sub('[^A-Za-z0-9_]','_',source.stem)
    destination=OUTPUT/group/(name+'.wav')
    info=json.loads(subprocess.check_output([str(FFPROBE),'-v','error','-select_streams','a:0','-show_entries','stream=channels,sample_rate,codec_name:format=duration','-of','json',str(source)]))
    stream=info['streams'][0];channels=int(stream['channels']);duration=float(info['format']['duration'])
    if channels not in (1,2) or not 0<duration<=30:raise ValueError('Unsupported clip envelope: '+str(source))
    raw=subprocess.check_output([str(FFMPEG),'-nostdin','-hide_banner','-loglevel','error','-threads','1','-i',str(source),'-ar','48000','-f','f32le','-acodec','pcm_f32le','pipe:1'])
    samples=array.array('f');samples.frombytes(raw)
    if not samples or len(samples)%channels or any(not math.isfinite(x) for x in samples):raise ValueError('Invalid decoded PCM')
    peak=max(abs(x) for x in samples)
    gain=min(1.,.98/peak) if peak else 1.
    pcm=array.array('h',(max(-32768,min(32767,round(float(x)*gain*32767))) for x in samples))
    destination.parent.mkdir(parents=True,exist_ok=True)
    with wave.open(str(destination),'wb') as output:
        output.setnchannels(channels);output.setsampwidth(2);output.setframerate(48000);output.writeframes(pcm.tobytes())
    if sha(source)!=source_hash:raise ValueError('Source drift during conversion')
    return dict(source=str(source),sourceSHA256=source_hash,output=str(destination),outputSHA256=sha(destination),
                assetPath=f'/Game/Pax/UserAssets/20261117/Audio/{group}/{name}.{name}',group=group,
                channels=channels,sampleRate=48000,frames=len(samples)//channels,durationSeconds=len(samples)/channels/48000,
                originalSampleRate=int(stream['sample_rate']),decodedFloatPeak=peak,staticGain=gain,
                gainDb=20*math.log10(gain),pcmPeak=max(abs(x) for x in pcm)/32768,license='CC0-1.0')

def main():
    receipt=json.loads((PACKAGE/'package-verification-receipt.json').read_text(encoding='utf-8-sig'))
    if not receipt['verified'] or sha(PACKAGE/'manifest.json')!=receipt['manifest_sha256']:raise ValueError('Source package identity mismatch')
    if OUTPUT.exists():raise ValueError('Audio derivation destination already exists')
    if not FFMPEG.is_file() or not FFPROBE.is_file():raise ValueError('Installed FFmpeg tools missing')
    sources=sorted((PACKAGE/'workspace/filtered').rglob('*.ogg'))
    if len(sources)!=173:raise ValueError('Expected the actual 100+73 source clips')
    identities=[('Interface' if 'interface-sounds' in str(p).lower() else 'SciFi',re.sub('[^A-Za-z0-9_]','_',p.stem)) for p in sources]
    if len(set(identities))!=len(identities):raise ValueError('Sanitized audio names collide')
    OUTPUT.mkdir(parents=True)
    started=datetime.now(timezone.utc).isoformat()
    with concurrent.futures.ThreadPoolExecutor(max_workers=4) as executor:rows=list(executor.map(convert,sources))
    report=dict(schema='pax-kenney-pcm-derivation-v1',startedUtc=started,completedUtc=datetime.now(timezone.utc).isoformat(),
                sourcePackageManifestSHA256=receipt['manifest_sha256'],converter=str(FFMPEG),converterSHA256=sha(FFMPEG),
                converterVersion=subprocess.check_output([str(FFMPEG),'-version'],text=True).splitlines()[0],
                policy='48kHz PCM16, original mono/stereo; only attenuate decoded peaks above0.98, no amplification or dynamic limiter',
                clips=rows,counts={g:sum(row['group']==g for row in rows) for g in ('Interface','SciFi')})
    (OUTPUT/'audio-derivation.json').write_text(json.dumps(report,indent=2)+'\n',encoding='utf-8')
    print(json.dumps(dict(valid=True,counts=report['counts'],manifest=str(OUTPUT/'audio-derivation.json'),attenuated=sum(r['staticGain']<1 for r in rows))))

if __name__=='__main__':main()
