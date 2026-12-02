"""Bind completed local acceptance evidence to every byte of the tested package."""
import argparse
from datetime import datetime,timezone
import hashlib
import json
from pathlib import Path
import re
import struct

LEGACY_REQUIRED={'native-tests','asset-audit','audio-device','audio-disabled','shipping-soak',
                 'lan','performance','intro-capture','visible-gameplay','source-seal'}
LEGACY_NATIVE_TESTS=(
    'Pax.Campaign.UI.StudioFrontEnd','Pax.Campaign.Physical.ImportedSunAppearance',
    'Pax.Campaign.Physical.LavaAppearance','Pax.Campaign.UI.TextLeafSlateLifetime',
    'Pax.Campaign.UI.ComboGeneratedRowLifetime','Pax.Campaign.FrontEnd.LayerGeometryClearance')
COMBAT_NATIVE_TESTS=(
    'Pax.Campaign.Feedback.Visual.MovementFacing',
    'Pax.Campaign.Feedback.Visual.SelectedBattleBudget',
    'Pax.Campaign.Feedback.Visual.AmmoFilteredSlot',
    'Pax.Campaign.Feedback.Visual.LifecycleAndLegacyFallback',
    'Pax.Campaign.Feedback.Audio.Families',
    'Pax.Campaign.Feedback.Audio.EffectsMute',
    'Pax.Campaign.Feedback.Audio.BoundedBurst',
    'Pax.Campaign.UI.UnlockNavigation.HullPreservesDraft',
    'Pax.Campaign.UI.UnlockNavigation.OrbitalBuildingContext',
    'Pax.Campaign.UI.UnlockNavigation.EquipmentContext',
    'Pax.Campaign.UI.UnlockNavigation.RejectedApplyPreservesDraft',
    'Pax.Campaign.Feedback.UI.DesignComparisonBaseline',
    'Pax.Campaign.Feedback.UI.ActualBuildingEvent',
    'Pax.Campaign.Feedback.UI.LegacyBuildingLocation',
    'Pax.Campaign.Feedback.UI.ResearchedModuleCapacity',
    'Pax.Campaign.Feedback.UI.ExplicitHullCopy',
    'Pax.Campaign.Feedback.UI.ActualBattleReportRouting',
    'Pax.Campaign.Feedback.UI.ForeignHullNavigation',
    'Pax.Campaign.Feedback.UI.PausedOrderStatus',
    'Pax.Campaign.Feedback.UI.RailLayoutAndLifecycle',
    'Pax.Campaign.Battle.Legibility.DefaultExpandedFraming.Industrial',
    'Pax.Campaign.Battle.Legibility.DefaultExpandedFraming.Organic',
    'Pax.Campaign.Battle.Legibility.DefaultExpandedFraming.Crystalline',
    'Pax.Campaign.Battle.Legibility.RetreatedHullLeavesStage')
# Finalize from the actual complete green native index, never from an estimate.
COMBAT_NATIVE_SUITE_COUNT=185
parser=argparse.ArgumentParser(description=__doc__)
parser.add_argument('--release-version',choices=('0.4.0','0.5.0'),default='0.4.0')
parser.add_argument('--package-windows',type=Path,required=True)
parser.add_argument('--report',type=Path,required=True)
parser.add_argument('--evidence-plan',type=Path,required=True)
parser.add_argument('--output',type=Path,required=True)
args=parser.parse_args()
combat_release=args.release_version=='0.5.0'
REQUIRED=LEGACY_REQUIRED|({'candidate-build','combat-captures'} if combat_release else set())

def require(ok,message):
    if not ok:
        raise SystemExit(message)

def sha(path):
    with Path(path).open('rb') as stream:
        return hashlib.file_digest(stream,'sha256').hexdigest()

def read(path):
    return json.loads(Path(path).read_text(encoding='utf-8-sig'))

def natural(value):
    return type(value) is int and value>=0

def validate_combat_performance(performance,binary,binary_sha):
    require(performance.get('baseline') is None and performance.get('improvementClaim') is False
            and performance.get('scenarioGroupsCompared') is False
            and performance.get('combatPerformanceEvidence') is False,
            'The 0.5.0 performance report must keep its two peaceful scenarios and combat evidence separate')
    scenarios={'Pax.Campaign.PhysicalHome.v2','Pax.Campaign.System64.v2'}
    groups=performance.get('groups',[])
    require(type(groups) is list and len(groups)==2 and {g.get('scenario') for g in groups}==scenarios,
            'The 0.5.0 performance report lacks its two exact fresh scenario groups')
    artifacts=[]
    all_raw=[]
    for group in groups:
        path=Path(group['report']).resolve(strict=True)
        require(sha(path)==group.get('reportSha256') and group.get('runs')==3
                and group.get('allRunsMeetFrameP95_60fps') is True,
                'A 0.5.0 performance group lacks its exact three-run summary')
        summary=read(path)
        identity=summary.get('buildIdentity',{})
        protocol=summary.get('protocol',{})
        require(summary.get('schema')=='pax-0.5-absolute-benchmark-group-v1' and summary.get('valid') is True
                and summary.get('scenario')==group['scenario'] and summary.get('closedRawArtifactCount')==12
                and summary.get('allRunsMeetFrameP95_60fps') is True
                and protocol.get('runs')==3 and protocol.get('warmupSeconds')==10
                and protocol.get('measurementSeconds')==30
                and identity.get('shipping') is True and identity.get('sha256')==binary_sha
                and identity.get('bytes')==binary.stat().st_size
                and Path(identity['executable']).resolve()==binary.resolve(),
                'A 0.5.0 benchmark summary is incomplete or belongs to another candidate')
        raw=summary.get('evidence',[])
        require(type(raw) is list and len(raw)==12 and len({r.get('path') for r in raw})==12,
                'A 0.5.0 benchmark summary must close twelve distinct raw artifacts')
        raw_paths={Path(r['path']).resolve(strict=True) for r in raw}
        for row in raw:
            p=Path(row['path']).resolve(strict=True)
            require(p.is_file() and sha(p)==row.get('sha256'),'A 0.5.0 raw benchmark artifact changed')
            artifacts.append(dict(path=str(p),sha256=sha(p)))
        native_paths=sorted(p for p in raw_paths if p.suffix=='.json')
        require(len(native_paths)==3 and {p.stem for p in native_paths}=={'run-1','run-2','run-3'},
                'A 0.5.0 benchmark summary lacks all three native run outputs')
        native_runs=[]
        for native_path in native_paths:
            require({native_path.with_suffix(s) for s in ('.json','.csv','.png','.PSScriptRunner.log')}<=raw_paths,
                    'A 0.5.0 native benchmark lacks its own CSV, screenshot or runner')
            data=read(native_path);native_runs.append(data)
            require(data.get('valid') is True and data.get('scenario')==group['scenario']
                    and data.get('warmupSeconds')==10 and data.get('requestedMeasureSeconds')==30
                    and 29.5<=data.get('measuredSeconds',0)<=30.5
                    and 0<data.get('frameP95Ms',0)<=1000/60,
                    'A 0.5.0 native benchmark did not meet its exact scenario/duration/frame budget')
            physical=group['scenario']=='Pax.Campaign.PhysicalHome.v2'
            if physical:
                require(data.get('combatFeedbackVersion')==1 and data.get('domainFormatVersion')==5
                        and data.get('domainRulesVersion')==2 and data.get('physicalWorldVersion')==1
                        and data.get('actualCombatShots')==0 and data.get('combatPerformanceEvidence') is False
                        and data.get('shipping') is True and data.get('requiresCookedData') is True
                        and Path(data['executable']).resolve()==binary.resolve(),
                        'PhysicalHome.v2 lacks actual peaceful cooked feedback1/format5 metadata')
            else:
                require(data.get('domainFormatVersion')==3 and data.get('domainRulesVersion')==1
                        and data.get('liveShips')==64 and data.get('focusedSystemShips')==32
                        and data.get('selectedShips')==32,
                        'System64.v2 is not the separate peaceful legacy fallback fixture')
            runner=read(native_path.with_suffix('.PSScriptRunner.log'))
            arguments=runner.get('arguments',[])
            require(runner.get('kind')=='PowerShellScriptRunner' and runner.get('engineLog') is False
                    and runner.get('completed') is True and type(runner.get('exitCode')) is int and runner['exitCode']==0
                    and not runner.get('failure') and Path(runner['executable']).resolve()==binary.resolve()
                    and runner.get('executableSha256')==binary_sha and type(arguments) is list
                    and all(type(a) is str for a in arguments),
                    'A 0.5.0 benchmark runner does not bind a successful actual Shipping process')
            flags={a for a in arguments if a in ('-PaxCampaignBenchmark','-PaxCampaignPhysicalHome','-PaxCampaignCombatFeedback')}
            require(flags==({'-PaxCampaignPhysicalHome','-PaxCampaignCombatFeedback'} if physical else {'-PaxCampaignBenchmark'})
                    and [a[len('-PaxCampaignBenchmarkOutput='):] for a in arguments
                         if a.startswith('-PaxCampaignBenchmarkOutput=')]==[str(native_path.with_suffix(''))],
                    'A 0.5.0 benchmark runner requested a different scenario/output')
        require(summary.get('runs')==native_runs,'A 0.5.0 benchmark summary does not preserve its actual native run data')
        artifacts.append(dict(path=str(path),sha256=sha(path)))
        all_raw.extend(raw)
    require(len({a['path'] for a in artifacts})==26,'The two performance groups must close 24 distinct raw artifacts and two summaries')
    require({(str(Path(r['path']).resolve()),r['sha256']) for r in performance.get('evidence',[])}
            =={(str(Path(r['path']).resolve()),r['sha256']) for r in all_raw}
            and len(performance.get('evidence',[]))==24,
            'The 0.5.0 aggregate performance inventory does not match all six fresh runs')
    return artifacts

def validate_combat_captures(bundle,binary,binary_sha):
    require(bundle.get('schema')==1 and bundle.get('kind')=='PaxCombatCaptureBundle'
            and bundle.get('valid') is True and bundle.get('releaseVersion')=='0.5.0'
            and bundle.get('shippingSHA256')==binary_sha
            and Path(bundle['executable']).resolve()==binary.resolve(),
            'The combat capture bundle does not target this 0.5.0 Shipping executable')
    expected={(mode,theme,width,height) for mode in ('Battle','Report') for theme in (0,1)
              for width,height in ((1280,720),(1920,1080))}
    captures=bundle.get('captures',[])
    require(type(captures) is list and len(captures)==len(expected),
            'Provide all eight combat/report captures across both themes and viewport sizes')
    seen=set()
    artifacts=[]
    for item in captures:
        viewport=item.get('viewport',[])
        require(type(viewport) is list and len(viewport)==2 and all(type(v) is int for v in viewport)
                and type(item.get('theme')) is int,'A combat capture descriptor has invalid dimensions/theme')
        key=(item.get('mode'),item['theme'],*viewport)
        require(key in expected and key not in seen,'A combat capture combination is missing or duplicated')
        seen.add(key)
        path=Path(item['path']).resolve(strict=True)
        image=Path(item['image']).resolve(strict=True)
        runner_path=Path(item['runner']).resolve(strict=True)
        require(image==path.with_suffix('.png'),'The combat screenshot does not belong to this capture output')
        capture=read(path)
        runner=read(runner_path)
        require(capture.get('valid') is True and capture.get('shipping') is True
                and capture.get('requiresCookedData') is True
                and Path(capture['executable']).resolve()==binary.resolve()
                and (capture.get('mode'),capture.get('theme'),*capture.get('viewport',[]))==key
                and capture.get('physicalWorldVersion')==1
                and capture.get('combatScenario')=='Pax.Campaign.CombatFeedback.v1'
                and capture.get('combatFixture')=='new campaign, authority commands, exact simulation ticks'
                and capture.get('combatValid') is True and capture.get('combatFailure')==''
                and capture.get('combatFeedbackVersion')==1 and capture.get('domainFormatVersion')==5
                and capture.get('domainRulesVersion')==2,
                'A combat capture lacks the actual cooked feedback1/format5 scenario')
        require(runner.get('kind')=='PowerShellScriptRunner' and runner.get('engineLog') is False
                and runner.get('completed') is True and type(runner.get('exitCode')) is int
                and runner['exitCode']==0 and runner.get('timedOut',False) is False
                and not runner.get('failure') and not runner.get('forcedCleanup') and not runner.get('cleanupFailure')
                and Path(runner['executable']).resolve()==binary.resolve()
                and runner.get('executableSha256',runner.get('executableSHA256'))==binary_sha,
                'A combat capture lacks a successful runner bound to this Shipping executable')
        arguments=runner.get('arguments',[])
        require(type(arguments) is list and all(type(a) is str for a in arguments),
                'Combat capture runner arguments must be a structured string array')
        for flag,value in (('-PaxPresentationCapture=',key[0]),('-PaxPresentationCaptureTheme=',str(key[1])),
                           ('-ResX=',str(key[2])),('-ResY=',str(key[3]))):
            require([a[len(flag):] for a in arguments if a.startswith(flag)]==[value],
                    'The combat capture runner did not request its exact mode/theme/viewport')
        outputs=[a[len('-PaxPresentationCaptureOutput='):] for a in arguments
                 if a.startswith('-PaxPresentationCaptureOutput=')]
        require(len(outputs)==1 and Path(outputs[0]).resolve()==path.with_suffix(''),
                'The combat capture runner output is not this evidence file')
        with image.open('rb') as stream:
            header=stream.read(24)
        require(len(header)==24 and header[:8]==b'\x89PNG\r\n\x1a\n' and header[12:16]==b'IHDR'
                and struct.unpack('>II',header[16:24])==tuple(viewport),
                'The actual combat screenshot dimensions differ from its native capture')
        for field in ('combatTick','combatPreparationTicks','combatCommandsApplied','combatSourceShipId','combatBattleId'):
            require(natural(capture.get(field)) and capture[field]>0,'A combat capture lacks an actual positive '+field)
        require(capture.get('actualSelectedBattleId')==capture['combatBattleId']
                and capture.get('actualBattleScreen') is True and capture.get('actualPaused') is True
                and natural(capture.get('combatWarmRenderedFrames')) and capture['combatWarmRenderedFrames']>=60
                and natural(capture.get('shotSequenceAtCameraWarm')) and natural(capture.get('lastShotSequence'))
                and capture['lastShotSequence']>capture['shotSequenceAtCameraWarm']
                and natural(capture.get('combatPeakEffects')) and 1<=capture['combatPeakEffects']<=200
                and natural(capture.get('combatStoredEffectInstances')) and capture['combatStoredEffectInstances']<=200,
                'A combat capture lacks actual post-warmup shots, selection, pause or bounded effects')
        shots=capture.get('shots',[])
        require(type(shots) is list and 0<len(shots)<=512
                and len({s.get('sequence') for s in shots})==len(shots),
                'A combat capture lacks a bounded unique actual shot journal')
        for shot in shots:
            require(all(natural(shot.get(f)) and shot[f]>0 for f in
                        ('sequence','sourceShipId','targetShipId','weaponModuleId'))
                    and all(natural(shot.get(f)) for f in ('fireTick','slotIndex','salvoIndex','shieldDamage','hullDamage'))
                    and shot.get('battleId')==capture['combatBattleId']
                    and shot['fireTick']<=capture['combatTick']
                    and shot['sequence']<=capture['lastShotSequence']
                    and type(shot.get('hit')) is bool and type(shot.get('intercepted')) is bool,
                    'A combat capture contains an invalid or unrelated shot')
            require((shot['hit'] and not shot['intercepted']) or (shot['shieldDamage']==0 and shot['hullDamage']==0),
                    'A missed/intercepted combat shot cannot claim actual damage')
        for field,value in (('recordedShots',len(shots)),
                            ('recordedHits',sum(s['hit'] and not s['intercepted'] for s in shots)),
                            ('recordedMisses',sum(not s['hit'] and not s['intercepted'] for s in shots)),
                            ('recordedIntercepted',sum(s['intercepted'] for s in shots)),
                            ('recordedShieldDamage',sum(s['shieldDamage'] for s in shots)),
                            ('recordedHullDamage',sum(s['hullDamage'] for s in shots))):
            require(natural(capture.get(field)) and capture[field]==value,
                    'A combat capture summary disagrees with its actual journal: '+field)
        if key[0]=='Battle':
            require(capture.get('actualBattleActive') is True and capture.get('actualBattleCamera') is True
                    and capture.get('actualBattleViewTarget') is True
                    and natural(capture.get('combatEffects')) and 1<=capture['combatEffects']<=200,
                    'The Battle capture does not show the actual active battle and effects')
        else:
            require(capture.get('actualBattleActive') is False and capture.get('actualBattleCamera') is False
                    and capture.get('actualBattleViewTarget') is False and capture.get('reportPresent') is True
                    and natural(capture.get('reportStartedTick')) and natural(capture.get('reportEndedTick'))
                    and capture['reportStartedTick']<=capture['reportEndedTick']<=capture['combatTick']
                    and type(capture.get('reportEndReason')) is int and 1<=capture['reportEndReason']<=5
                    and type(capture.get('reportWinnerEmpireId')) is int
                    and type(capture.get('reportSummary')) is str and capture['reportSummary'].strip(),
                    'The Report capture lacks an actual completed report or still uses the live battle camera')
            sides=capture.get('reportSides',[])
            participants=capture.get('reportParticipants',[])
            require(type(sides) is list and len(sides)>=2 and type(participants) is list
                    and 1<=len(participants)<=4096
                    and len({s.get('empireId') for s in sides})==len(sides)
                    and len({p.get('shipId') for p in participants})==len(participants),
                    'The completed report lacks distinct actual sides/participants')
            for side in sides:
                require(natural(side.get('empireId')) and all(natural(side.get(f)) for f in
                        ('joined','surviving','destroyed','retreated','captured','shots','hits','misses',
                         'intercepted','shieldDamage','hullDamage'))
                        and side['shots']==side['hits']+side['misses']+side['intercepted'],
                        'The completed report has invalid side aggregates')
            require(sum(s['shots'] for s in sides)>0,'The completed report contains no actual shots')
            for side_field,journal_field in (('shots','recordedShots'),('hits','recordedHits'),('misses','recordedMisses'),
                                            ('intercepted','recordedIntercepted'),('shieldDamage','recordedShieldDamage'),
                                            ('hullDamage','recordedHullDamage')):
                require(sum(s[side_field] for s in sides)==capture[journal_field],
                        'The frozen report side totals contradict its actual shot journal: '+side_field)
            for participant in participants:
                require(all(natural(participant.get(f)) and participant[f]>0 for f in
                            ('shipId','designId','designRevision','hullId'))
                        and natural(participant.get('ownerEmpireId'))
                        and all(natural(participant.get(f)) for f in ('hullStart','hullEnd','shieldStart','shieldEnd'))
                        and all(type(participant.get(f)) is bool for f in ('destroyed','retreated','captured')),
                        'The completed report lacks frozen participant identities/state')
        artifacts.extend(dict(path=str(p),sha256=sha(p)) for p in (path,image,runner_path))
    require(seen==expected and len({a['path'] for a in artifacts})==24,
            'The eight combat captures must use distinct native outputs, screenshots and runners')
    return artifacts

require(not args.output.exists(),'Final acceptance receipt already exists')
package=args.package_windows.resolve(strict=True)
binary=package/'PaxAeterna/Binaries/Win64/PaxAeterna-Win64-Shipping.exe'
binary_sha=sha(binary)
plan=read(args.evidence_plan)
if combat_release:
    require(plan.get('releaseVersion')==args.release_version,
            'The evidence plan does not explicitly target this release version')
items=plan['evidence']
require(len(items)==len(REQUIRED) and {r['kind'] for r in items}==REQUIRED,
        'Provide exactly one of each required final evidence kind')
proofs={}
records=[]
for item in items:
    path=Path(item['path']).resolve(strict=True)
    proofs[item['kind']]=read(path)
    record=dict(kind=item['kind'],path=str(path),sha256=sha(path))
    if item['kind'] in ('asset-audit','audio-device','audio-disabled','shipping-soak','intro-capture'):
        runner_path=Path(item['runner']).resolve(strict=True)
        runner=read(runner_path)
        audio_probe=item['kind'] in ('audio-device','audio-disabled')
        require(runner.get('kind')==('PaxAudioProcessRunner' if audio_probe else 'PowerShellScriptRunner')
                and runner.get('engineLog') is False and runner.get('timedOut',False) is False
                and runner.get('completed') is True
                and runner.get('exitCode') in ((0,2) if item['kind']=='audio-disabled' else (0,))
                and not runner.get('failure') and not runner.get('forcedCleanup') and not runner.get('cleanupFailure')
                and Path(runner['executable']).resolve()==binary.resolve()
                and runner.get('executableSha256',runner.get('executableSHA256'))==binary_sha,
                'Process proof lacks the expected runner bound to this Shipping executable')
        arguments=runner['arguments']
        output_flag=('-PaxAudioDeviceAudit=' if audio_probe else '-PaxRuntimeAssetAudit='
                     if item['kind']=='asset-audit' else '-PaxPresentationCaptureOutput=')
        outputs=[a[len(output_flag):] for a in arguments if a.startswith(output_flag)]
        expected_output=path if audio_probe or item['kind']=='asset-audit' else path.with_suffix('')
        require(len(outputs)==1 and Path(outputs[0]).resolve()==expected_output,'Runner output is not this evidence file')
        if item['kind']=='audio-disabled':
            require('-nosound' in arguments,'The negative audio runner did not disable sound')
        if item['kind']=='intro-capture':
            require('-PaxPresentationCapture=Intro' in arguments,'The runner did not capture the natural intro')
        if item['kind']=='shipping-soak':
            require('-PaxPresentationSoak' in arguments,'The runner did not request the lifecycle soak')
        record.update(runnerPath=str(runner_path),runnerSHA256=sha(runner_path))
    records.append(record)
native=proofs['native-tests']
require(native['failed']==0 and native['notRun']==0 and native.get('inProcess',0)==0
        and native['succeeded']+native['succeededWithWarnings']>=161,'Final native suite is not complete/green')
if combat_release:
    require(COMBAT_NATIVE_SUITE_COUNT is not None,
            'The 0.5.0 exact native suite count has not been finalized from the complete index')
    require(all(natural(native.get(field)) for field in ('succeeded','succeededWithWarnings','failed','notRun','inProcess'))
            and native['succeeded']+native['succeededWithWarnings']==COMBAT_NATIVE_SUITE_COUNT
            and len(native['tests'])==COMBAT_NATIVE_SUITE_COUNT
            and len({t['fullTestPath'] for t in native['tests']})==COMBAT_NATIVE_SUITE_COUNT
            and all(t['state'] in ('Success','SuccessWithWarnings') for t in native['tests'])
            and all(natural(t.get('warnings')) and t.get('errors')==0 for t in native['tests'])
            and native['succeeded']==sum(t['state']=='Success' and t['warnings']==0 for t in native['tests'])
            and native['succeededWithWarnings']==sum(t['state']=='SuccessWithWarnings' or t['warnings']>0 for t in native['tests']),
            'The exact complete 0.5.0 native suite is not green')
for name in LEGACY_NATIVE_TESTS+(COMBAT_NATIVE_TESTS if combat_release else ()):
    tests=[t for t in native['tests'] if t['fullTestPath']==name]
    require(len(tests)==1 and tests[0]['state'] in ('Success','SuccessWithWarnings'),
            'A required final native regression is not green: '+name)
audit=proofs['asset-audit']
require(audit['valid'] and audit['shipping'] and audit['requiresCookedData']
        and audit['failed']==0 and audit['processed']==audit['expected']==537
        and audit['soundCount']==173,'The complete typed cooked-asset audit is not complete/green')
require(Path(audit['executable']).resolve()==binary.resolve(),'Cooked asset audit belongs to another candidate')
materials=[r for r in audit['assets'] if r['kind']=='material']
require(materials and all(r['valid'] and r['ownShaderMapPresent'] and r['ownShaderMapValidForRendering']
                         and r['shaderCompilationSucceeded'] for r in materials),
        'A cooked material lacks positive own-shader proof')
audio=proofs['audio-device']
expected_cues=66 if combat_release else 8
require(audio['valid'] and audio['shipping'] and audio['requiresCookedData']
        and audio['fakeSinkObserved'] is False and audio['completedCues']==expected_cues
        and audio['playingObservationsAfterFenceAndFrames']>0,'Real cooked audio-device proof is incomplete')
require(Path(audio['executable']).resolve()==binary.resolve(),'Audio-device proof belongs to another candidate')
if combat_release:
    require(audio.get('requestedCues')==66 and audio.get('preparedVoiceCapacity')==8
            and type(audio.get('uniqueVoiceComponents')) is int and 1<=audio['uniqueVoiceComponents']<=8
            and audio.get('voicePoolReused') is True and len(audio.get('cues',[]))==66
            and audio.get('oneShotCueCount')==61 and audio.get('loopCueCount')==5
            and audio.get('sustainedLoopCues')==5 and audio.get('allOneShotsObserved') is True
            and audio.get('allLoopsSustained') is True and audio.get('durationSentinelDetected') is False,
            'The real-device proof lacks all 66 cues through eight reusable voices')
    observed_components=set()
    for cue in audio['cues']:
        require(cue.get('spawnAccepted') is True and cue.get('audioFenceComplete') is True
                and cue.get('engineFramesAfterRequest',0)>=2
                and type(cue.get('path')) is str and cue['path']
                and type(cue.get('components')) is list and cue['components']
                and cue.get('matchingActivePlayingVoices',0)>0
                and cue.get('observedPlaying') is True
                and 0<float(cue.get('durationSeconds',0))<1000
                and cue.get('channels') in (1,2) and cue.get('componentId',0)>0
                and cue.get('deviceId')==audio['deviceId'],
                'A 0.5.0 audio cue lacks actual post-fence playing evidence')
        if cue.get('looping') is True:
            require(cue.get('sustainedPlaybackVerified') is True
                    and float(cue.get('sustainedPlaybackSeconds',0))>=2.0,
                    'A looping audio cue lacks sustained real-device playback')
        else:
            require(cue.get('sustainedPlaybackVerified') is False,
                    'A one-shot audio cue falsely claims loop playback')
        matching_playing=0
        for component in cue.get('components',[]):
            component_id=component.get('componentId')
            require(type(component_id) is int and component_id>0,
                    'A 0.5.0 audio voice lacks its actual component identity')
            observed_components.add(component_id)
            if component.get('soundPath')==cue['path'] and component.get('active') is True and component.get('playing') is True:
                matching_playing+=1
        require(matching_playing==cue['matchingActivePlayingVoices'] and matching_playing>0,
                'A 0.5.0 audio cue has no matching actually active/playing component')
    new_cue_buses = {'ShieldRecharge':'SFX','DotTick':'SFX','EmptyMagazine':'SFX','CrewLoss':'SFX',
                     'MoraleShift':'SFX','BattleVictory':'SFX','BattleDefeat':'SFX',
                     'Miss':'SFX','ShieldAdaptation':'SFX','AmmoLow':'SFX',
                     'ReportOpen':'Report','ReportPage':'Report','ReportReveal':'Report','ReportClose':'Report'}
    seen_new = {cue.get('cueName') for cue in audio['cues'] if cue.get('cueName') in new_cue_buses}
    require(seen_new == set(new_cue_buses), 'The real-device proof is missing combat/report cue coverage')
    for cue in audio['cues']:
        expected = new_cue_buses.get(cue.get('cueName'))
        if expected:
            require(cue.get('expectedBus') == expected and cue.get('busMatches') is True
                    and any(c.get('bus') == expected and c.get('active') is True and c.get('playing') is True
                            for c in cue.get('components', [])),
                    'A combat/report cue did not play on its declared bus')
    require(len({cue.get('cue') for cue in audio['cues']})==66
            and len(audio.get('loadedSoundWaves',[]))==66
            and all(row.get('valid') is True for row in audio['loadedSoundWaves'])
            and sum(1 for row in audio['loadedSoundWaves'] if row.get('looping') is True)==5
            and len(observed_components)==audio['uniqueVoiceComponents'],
            'The audio cue/component identities do not match the reuse proof')
disabled=proofs['audio-disabled']
require(disabled['valid'] is False and disabled['shipping'] and disabled['requiresCookedData']
        and Path(disabled['executable']).resolve()==binary.resolve() and disabled['completedCues']==0
        and disabled['deviceId']==-1 and disabled['playingObservationsAfterFenceAndFrames']==0
        and disabled['fakeSinkObserved'] is False and not disabled['loadedSoundWaves'] and not disabled['cues']
        and disabled['requestedCues']==expected_cues and disabled['deviceSampleRateHz']==0 and disabled['backend']=='unavailable'
        and disabled['gainOverrideApplied'] is False and disabled['probeSettingsSaved'] is False
        and disabled['operatingSystemDeviceChanged'] is False
        and 'disabled' in disabled['failure'].lower(),'-nosound rejection proof is incomplete')
if combat_release:
    require(disabled.get('preparedVoiceCapacity')==0 and disabled.get('uniqueVoiceComponents')==0
            and disabled.get('voicePoolReused') is False,
            'The 0.5.0 disabled-audio probe allocated reusable audio components')
soak=proofs['shipping-soak']
require(soak['valid'] and soak['uiSoak'] and soak['soakComplete'] and soak['requestedSoakSeconds']>=90
        and soak['actualSoakSeconds']>=soak['requestedSoakSeconds'] and soak['soakActions']>=60
        and soak['forcedCollections']>=8 and not soak['soakFailure'],'Shipping UI-lifetime proof is incomplete')
require(soak.get('shipping') is True and soak.get('requiresCookedData') is True
        and Path(soak['executable']).resolve()==binary.resolve(),'UI-lifetime proof is from a different/editor build')
intro=proofs['intro-capture']
require(intro['valid'] and intro['mode']=='Intro' and intro['introImageCaptured'] and intro['introAutomaticTransition']
        and .8<=intro['introElapsedAtLogoCapture']<2.2 and 3<=intro['introElapsedAtAutomaticTitle']<=3.5
        and intro['introTextureSize']==[2560,1440]
        and intro['introTexture']=='/Game/Pax/UserAssets/20261117/UI/T_ChaotiKKK_StudioLogo.T_ChaotiKKK_StudioLogo',
        'The actual three-second canonical studio-logo capture is incomplete')
require(intro.get('shipping') is True and intro.get('requiresCookedData') is True
        and Path(intro['executable']).resolve()==binary.resolve(),'Studio-logo proof is from a different/editor build')
lan=proofs['lan']
require(lan.get('kind')=='DerivedActualShippingLocalhostLanAcceptance'
        and lan.get('valid') is True and lan.get('shipping') is True
        and lan.get('requiresCookedData') is True
        and lan.get('executableSHA256')==binary_sha
        and Path(lan['executable']).resolve()==binary.resolve()
        and lan.get('nativeStageCount')==18 and lan.get('hostStageCount')==10
        and lan.get('clientStageCount')==8 and lan.get('nativeStageStructuralSchemaPass') is True,
        'Final LAN evidence is not successful/bound to this executable')
if combat_release:
    stages=lan.get('nativeStageJSONs',[])
    require(type(stages) is list and len(stages)==18 and len({s.get('file') for s in stages})==18,
            'The 0.5.0 LAN proof lacks all eighteen actual feedback1 stage files')
    lan_artifacts=[]
    roles=[]
    for row in stages:
        stage_path=Path(row['file']).resolve(strict=True)
        require(stage_path.is_file() and sha(stage_path)==row.get('sha256'),
                'An actual 0.5.0 LAN stage changed')
        stage=read(stage_path)
        require(stage==row.get('stage') and stage.get('pass') is True
                and stage.get('combatFeedbackVersion')==1 and stage.get('domainFormatVersion')==5
                and stage.get('domainRulesVersion')==2,
                'An actual 0.5.0 LAN stage lacks successful feedback1/format5/rules2 evidence')
        roles.append(stage.get('role'))
        lan_artifacts.append(dict(path=str(stage_path),sha256=sha(stage_path)))
    require(roles.count('Host')==10 and roles.count('Client')==8,
            'The 0.5.0 LAN stage files do not cover both actual host/client roles')
    next(r for r in records if r['kind']=='lan')['artifacts']=lan_artifacts
performance=proofs['performance']
identity=performance.get('buildIdentity',{})
performance_schema='pax-0.5-absolute-performance-v1' if combat_release else 'pax-r4-absolute-performance-v1'
require(performance.get('schema')==performance_schema
        and performance.get('valid') is True and identity.get('shipping') is True
        and identity.get('sha256')==binary_sha and identity.get('bytes')==binary.stat().st_size
        and Path(identity['executable']).resolve()==binary.resolve()
        and performance.get('rawRuns')==6 and performance.get('rawArtifacts')==24
        and performance.get('allSixRunsMeetFrameP95_60fps') is True,
        'Final performance evidence is not successful/bound to this executable')
if combat_release:
    next(r for r in records if r['kind']=='performance')['artifacts']=validate_combat_performance(performance,binary,binary_sha)
require(proofs['visible-gameplay'].get('valid') is True
        and proofs['visible-gameplay'].get('shippingSHA256')==binary_sha,
        'Final visible gameplay evidence is not successful/bound to this executable')
require(proofs['visible-gameplay'].get('rightmostPhysicalMonitorOnly') is True,
        'Visible gameplay does not confirm the rightmost physical monitor')
seal=proofs['source-seal']
require(seal.get('valid') is True and seal.get('runtimeInputDigest'),'Final source/asset seal drift is unverified')
seal_item=next(r for r in items if r['kind']=='source-seal')
seal_path=Path(seal_item['seal']).resolve(strict=True)
sealed=read(seal_path)
root=Path(__file__).resolve().parents[2]
if combat_release:
    require(sealed.get('version')==args.release_version,
            'The source seal is not for the requested release version')
    versions=re.findall(r'^ProjectVersion\s*=\s*(\S+)\s*$',
                        (root/'Config/DefaultGame.ini').read_text(encoding='utf-8-sig'),re.MULTILINE)
    require(versions==[args.release_version],
            'The current runtime configuration does not match the requested release version')
runtime_paths=[root/'PaxAeterna.uproject',root/'Docs/quality/PhysicalWorld1-rules.json']
for folder in ('Source','Config','Data','Content/Pax'):
    runtime_paths.extend(p for p in (root/folder).rglob('*') if p.is_file())
current_inputs=[dict(path=p.relative_to(root).as_posix(),bytes=p.stat().st_size,sha256=sha(p))
                for p in sorted(runtime_paths,key=lambda p:p.relative_to(root).as_posix())]
current_digest=hashlib.sha256(json.dumps(current_inputs,sort_keys=True,separators=(',',':')).encode('utf-8')).hexdigest()
require(sha(seal_path)==seal['sealFileSHA256'] and sealed['files']==current_inputs
        and sealed['runtimeInputDigest']==seal['runtimeInputDigest']==current_digest,
        'The accepted source seal does not describe the current complete runtime inputs')
next(r for r in records if r['kind']=='source-seal').update(sealPath=str(seal_path),sealSHA256=sha(seal_path))
report=args.report.resolve(strict=True)
if combat_release:
    require(report==(root/'Docs/quality/2026-11-17-0.5-Combat-UI-Abnahme.md').resolve(),
            'The 0.5.0 receipt must use its own combat/UI acceptance report')
text=report.read_text(encoding='utf-8-sig')
require('Noch kein freigegebener Liefernachweis' not in text and '**OFFEN**' not in text,
        'The current report is still an explicitly unfinished draft')
files=[dict(path=p.relative_to(package).as_posix(),bytes=p.stat().st_size,sha256=sha(p))
       for p in sorted(package.rglob('*'),key=lambda p:p.relative_to(package).as_posix()) if p.is_file()]
digest=hashlib.sha256(json.dumps(files,sort_keys=True,separators=(',',':')).encode('utf-8')).hexdigest()
if combat_release:
    build=proofs['candidate-build']
    require(build.get('schema')==1 and build.get('kind')=='PaxCandidateBuildReceipt'
            and build.get('valid') is True and build.get('releaseVersion')==args.release_version
            and Path(build['packageWindows']).resolve()==package
            and build.get('shippingSHA256')==binary_sha and build.get('testedPackageSHA256')==digest
            and build.get('runtimeInputDigest')==current_digest
            and build.get('buildCompleted') is True and type(build.get('buildExitCode')) is int
            and build['buildExitCode']==0,
            'The 0.5.0 candidate build does not bind this exact package to the current source seal')
    build_record=next(r for r in records if r['kind']=='candidate-build')
    for prefix,expected in (('sourceSeal',seal_path),('sourceVerification',Path(seal_item['path']).resolve())):
        linked=Path(build[prefix+'Path']).resolve(strict=True)
        require(linked==expected and sha(linked)==build.get(prefix+'SHA256'),
                'The 0.5.0 candidate build references a different before/after source seal')
        build_record[prefix+'Path']=str(linked)
        build_record[prefix+'SHA256']=sha(linked)
    build_log=Path(build['buildLogPath']).resolve(strict=True)
    require(build_log.is_file() and build_log.stat().st_size>0 and sha(build_log)==build.get('buildLogSHA256'),
            'The 0.5.0 candidate build lacks its exact successful build log')
    build_record.update(buildLogPath=str(build_log),buildLogSHA256=sha(build_log))
    next(r for r in records if r['kind']=='combat-captures')['artifacts']=validate_combat_captures(
        proofs['combat-captures'],binary,binary_sha)
result=dict(schema=1,status='accepted_for_local_windows_delivery',capturedUTC=datetime.now(timezone.utc).isoformat(),
            packageWindows=str(package),shippingSHA256=binary_sha,testedPackageSHA256=digest,packageFiles=files,
            report=str(report),reportSHA256=sha(report),runtimeInputDigest=seal['runtimeInputDigest'],
            evidence=records,evidencePlanSHA256=sha(args.evidence_plan),
            scope='Local Windows delivery; analytic orbital model and localhost LAN boundaries are documented.',
            humanHearingVerified=False,publicModelRedistributionRightsVerified=False)
if combat_release:
    guide=(root/'Docs/quality/Windows-Spielabschnitt-0.5.txt').resolve(strict=True)
    require(guide.is_file() and guide.stat().st_size>0,'The 0.5.0 player guide is missing/empty')
    result.update(schema=2,releaseVersion=args.release_version,guide=str(guide),guideSHA256=sha(guide))
args.output.parent.mkdir(parents=True,exist_ok=True)
with args.output.open('x',encoding='utf-8') as stream:
    json.dump(result,stream,indent=2,ensure_ascii=False);stream.write('\n')
print(json.dumps(dict(valid=True,packageFiles=len(files),testedPackageSHA256=digest,output=str(args.output))))
