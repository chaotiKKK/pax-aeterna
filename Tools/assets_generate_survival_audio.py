"""Build original Sector Survival fire/hit PCM and verify the published source roster."""
from __future__ import annotations

import argparse
from dataclasses import dataclass
import json
from pathlib import Path

import numpy as np

import assets_generate_studio_audio as studio

ROOT = Path(__file__).resolve().parents[1] / 'Assets/Survival'


@dataclass(frozen=True)
class Voice:
    key: str
    fundamental: float
    end_frequency: float
    noise: tuple[float, float]
    pulses: tuple[float, ...]
    fire_length: float
    hit_length: float
    ringing: tuple[float, ...]
    reverse: bool = False


VOICES = (
    Voice('coil_lance', 184, 64, (260, 3900), (0., .035), .24, .25, (1., 1.67, 2.97)),
    Voice('fusillade', 102, 72, (450, 6800), (0., .027, .054, .081), .21, .17, (1., 1.44, 2.58, 4.1)),
    Voice('ion_fan', 930, 213, (1450, 9500), (0., .018, .037), .27, .23, (1., 1.18, 1.53)),
    Voice('prism_beam', 620, 1270, (1050, 6600), (.028, .098), .40, .31, (1., 1.5, 2.02, 3.12), True),
    Voice('arc_relay', 520, 96, (1050, 11300), (0., .014, .041, .083), .28, .25, (1., 1.33, 2.61)),
    Voice('grav_torpedo', 92, 37, (85, 2250), (0., .074), .46, .51, (1., 1.84, 2.28)),
    Voice('proxy_mine', 400, 130, (950, 7800), (0., .072, .145), .28, .36, (1., 1.91, 2.27)),
    Voice('drone_ring', 330, 690, (500, 5300), (0., .033, .066, .099, .132), .30, .21, (1., 1.335, 1.88), True),
    Voice('plasma_bloom', 126, 188, (175, 4500), (0., .11, .22), .52, .41, (1., 1.82, 2.43), True),
    Voice('cryo_pulse', 1010, 184, (1650, 9700), (0., .054, .12), .38, .31, (1., 1.384, 2.93, 4.09)),
    Voice('shard_accelerator', 710, 440, (1800, 10300), (0., .048), .23, .29, (1., 1.225, 1.73, 2.18)),
    Voice('gravity_well', 158, 42, (75, 1600), (.135, .235), .66, .48, (1., 1.30, 2.18), True),
    Voice('sunburst', 272, 510, (330, 6600), (0., .048, .079, .115, .147), .40, .35, (1., 1.49, 1.98)),
    Voice('disruptor_needle', 1700, 395, (3550, 14200), (0., .021, .046), .18, .20, (1., 1.38, 1.63)),
    Voice('aegis_nova', 340, 960, (360, 5100), (.044, .14, .22), .55, .43, (1., 1.50, 2.005, 2.98), True),
)


def patch_for(voice: Voice, index: int, is_hit: bool) -> tuple[studio.Cue, np.ndarray]:
    seconds = voice.hit_length if is_hit else voice.fire_length
    # Hits carry the mix during rapid fire. Continuous sources retain extra headroom.
    peak = -12 if is_hit else (-16 if len(voice.pulses) >= 4 else -14)
    cue = studio.Cue(f'Survival_{voice.key}_{"Hit" if is_hit else "Fire"}', 'survival_sfx', seconds, peak)
    patch = studio.Patch(seconds, 33001 + 971 * index + int(is_hit) * 10_037)
    low, high = voice.noise
    base = voice.fundamental
    tail = voice.end_frequency
    if is_hit:
        patch.air(0., seconds * .58, max(90., low * .70), high * .72, .0015, .031, .54)
        patch.strike(.004, seconds * .84, base * (.38 if index == 5 else .71), seconds * .20,
                     .65, voice.ringing)
        patch.gliss(.012, seconds * .81, base * .68, max(31., tail * .65), .004, seconds * .17, .32,
                    tau=.075 if voice.reverse else .036)
        if len(voice.pulses) >= 3:
            for offset in voice.pulses[1:]:
                patch.air(.018 + offset * .5, .058, min(900., max(70., low)), min(8500., high), .005, .017, .13)
        if index in (5, 11, 14):
            patch.gliss(.049, seconds * .84, (85., 62., 119.)[(5, 11, 14).index(index)], 39., .015, seconds * .27, .36)
    else:
        for pulse, start in enumerate(voice.pulses):
            bend = 1. + .08 * (pulse % 3)
            length = min(.32, seconds * (.57 if len(voice.pulses) < 4 else .27))
            patch.gliss(start, length, base * bend, tail / bend, .0035 if not voice.reverse else .019,
                        length * .22, .70, tau=.056 if voice.reverse else .023, harmonics=.09 + .03 * (index % 3))
            patch.air(start, length * .75, low, high, .0015, length * .15, .48)
            patch.strike(start + .003, length * .80, max(45., base * .48), length * .12, .26, voice.ringing)
        if voice.reverse:
            patch.gliss(0., seconds * .50, max(45., base * .48), base, .035,
                        seconds * .31, .23, tau=.097, harmonics=.13)
    samples = patch.samples
    samples -= np.mean(samples)
    time = np.arange(len(samples)) / studio.RATE
    samples *= studio.edge(time / .0025) * studio.edge((time[-1] - time) / .019)
    if np.max(np.abs(samples)) <= .001:
        raise ValueError(f'Silent design: {cue.name}')
    samples = np.tanh(samples / np.max(np.abs(samples)) * .65)
    return cue, samples * (studio.amp(peak) / np.max(np.abs(samples)))


def export() -> None:
    catalog = json.loads((ROOT/'catalog.json').read_text(encoding='utf-8-sig'))
    if [voice.key for voice in VOICES] != [row['key'] for row in catalog['weapons']]:
        raise ValueError('Weapon IDs and the sound list do not agree')
    output = ROOT/'Audio'
    output.mkdir(exist_ok=True)
    clips = []
    for index, voice in enumerate(VOICES):
        for is_hit in (False, True):
            cue, samples = patch_for(voice, index, is_hit)
            field = 'Hit' if is_hit else 'Fire'
            name = 'S_' + cue.name
            source = output/(name+'.wav')
            studio.save_wav(source, samples)
            metadata = studio.inspect_cue(cue, source)
            metadata['assetPath'] = f"{catalog['contentRoot']}/Audio/{name}.{name}"
            metadata.update(weaponId=index+1, weaponKey=voice.key, phase=field)
            clips.append(metadata)
    if len({cue['sha256'] for cue in clips}) != 30:
        raise ValueError('Expected 30 independently rendered PCM tracks')
    manifest = {'schema': 'pax-survival-audio-v1', 'sampleRate': studio.RATE,
                'provenance': catalog['provenance'], 'audioPolicy': catalog['audioPolicy'], 'clips': clips}
    (output/'manifest.json').write_text(json.dumps(manifest, indent=2)+'\n', encoding='utf-8')
    print(f"Validated {len(clips)} distinct mono PCM tracks, peak {max(c['peakDbfs'] for c in clips):.2f} dBFS")


if __name__ == '__main__':
    argparse.ArgumentParser(description=__doc__).parse_args()
    export()
