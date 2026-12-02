param(
    [Parameter(Mandatory=$true)][string]$Output,
    [string]$Executable='',
    [ValidateRange(60,300)][int]$DeadlineSeconds=240,
    [switch]$DisableAudio,
    [switch]$TitleCombat,
    [string]$Project = ''
)
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot 'Get-PaxUnrealProcesses.ps1')
if (@(Get-PaxUnrealProcesses).Count) {throw 'Another engine/build/Blender process is active.'}
if ([string]::IsNullOrWhiteSpace($Project)) {
    $Project = Join-Path (Split-Path -Parent (Split-Path -Parent $PSScriptRoot)) 'PaxAeterna.uproject'
}
$Output=[IO.Path]::GetFullPath($Output)
$launchInput = if ($Executable) { $Executable } else { $Project }
$launchInput = (Resolve-Path -LiteralPath $launchInput).Path
if ([IO.Path]::GetExtension($Output) -ne '.json') {throw 'Use an absolute JSON output filename.'}
$runner=$Output+'.runner.json'
foreach ($path in @($Output,$runner,$Output+'.stdout.txt',$Output+'.stderr.txt')) {
    if (Test-Path -LiteralPath $path) {throw 'Audio evidence exists; choose a new output.'}
}
New-Item -ItemType Directory -Path (Split-Path -Parent $Output) -Force | Out-Null
$userDirectory=Join-Path (Split-Path -Parent $Output) ([IO.Path]::GetFileNameWithoutExtension($Output)+'-isolated-user')
if (Test-Path -LiteralPath $userDirectory) {throw 'The isolated audio user directory already exists.'}
$program='C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$arguments=@($launchInput,'/Game/Pax/Maps/Galaxy','-game','-AssetGatherAll=false')
if ($Executable) {$program=$launchInput;$arguments=@('/Game/Pax/Maps/Galaxy')}
$arguments+=@('-RenderOffscreen','-windowed','-ResX=1280','-ResY=720','-WinX=1920','-WinY=0',
    '-culture=en','-unattended','-nosplash','-nop4','-NoLiveCoding',
    "-PaxAudioDeviceAudit=$Output","-UserDir=$userDirectory","-abslog=$Output.log")
if ($DisableAudio) {$arguments+='-nosound'}
$wantedCueCount=if($TitleCombat){3}else{66}
if($TitleCombat){$arguments+='-PaxTitleCombatAudioAudit'}
$program=(Resolve-Path -LiteralPath $program).Path
$record=[ordered]@{schema=1;kind='PaxAudioProcessRunner';engineLog=$false;executable=$program
    executableSHA256=(Get-FileHash -LiteralPath $program -Algorithm SHA256).Hash.ToLowerInvariant()
    arguments=@($arguments);processId=$null;startedUTC=[DateTime]::UtcNow.ToString('o');finishedUTC=$null
    deadlineSeconds=$DeadlineSeconds;timedOut=$false;exitCode=$null;completed=$false;failure=$null
    forcedCleanup=$false;cleanupFailure=$null}
$process=[Diagnostics.Process]::new()
$started=$false
$process.StartInfo.FileName=$program
$process.StartInfo.UseShellExecute=$false
$process.StartInfo.CreateNoWindow=$true
$process.StartInfo.WindowStyle=[Diagnostics.ProcessWindowStyle]::Hidden
$process.StartInfo.RedirectStandardOutput=$true
$process.StartInfo.RedirectStandardError=$true
# Windows PowerShell 5.1 has no ProcessStartInfo.ArgumentList; pass a quoted command line
# so this wrapper also works outside PowerShell 7.
$process.StartInfo.Arguments = (($arguments | ForEach-Object {
    if ($_ -match '[\s"]') { '"' + ($_ -replace '"','\"') + '"' } else { $_ }
}) -join ' ')
try {
    if (-not $process.Start()) {throw 'The owned audio-test process did not start.'}
    $started=$true
    $record.processId=$process.Id
    $record | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $runner -Encoding utf8
    $stdout=$process.StandardOutput.ReadToEndAsync();$stderr=$process.StandardError.ReadToEndAsync()
    $timer=[Diagnostics.Stopwatch]::StartNew()
    while (-not $process.WaitForExit(1000)) {
        if ($timer.Elapsed.TotalSeconds -ge $DeadlineSeconds) {
            $record.timedOut=$true
            # Kill the process represented by our own live handle, never a name/PID search.
            # This also bounds an engine AudioFence destructor waiting during shutdown.
            $process.Kill($true)
            if (-not $process.WaitForExit(10000)) {throw 'The owned process did not stop after its hard deadline.'}
            break
        }
    }
    [IO.File]::WriteAllText($Output+'.stdout.txt',$stdout.GetAwaiter().GetResult())
    [IO.File]::WriteAllText($Output+'.stderr.txt',$stderr.GetAwaiter().GetResult())
    $record.exitCode=$process.ExitCode;$record.completed=$true
    if ($record.timedOut) {throw 'Audio test reached its external hard deadline; evidence is a failure.'}
    if (-not (Test-Path -LiteralPath $Output)) {throw 'The native audio-device report is missing.'}
    $result=Get-Content -LiteralPath $Output -Raw | ConvertFrom-Json
    if ($result.PSObject.Properties.Name -notcontains 'fakeSinkObserved') {throw 'The native real-device schema is missing fakeSinkObserved.'}
    if ($DisableAudio) {
        # A rejection requested during module startup can finish Windows UE
        # initialization gracefully with exit0. The native disabled-device
        # evidence remains mandatory; an exit code alone cannot pass this case.
        if ($record.exitCode -notin @(0,2) -or $result.valid -or $result.failure -notmatch 'disabled' -or $result.requestedCues -ne $wantedCueCount -or $result.completedCues -ne 0 -or $result.preparedVoiceCapacity -ne 0 -or $result.uniqueVoiceComponents -ne 0 -or $result.voicePoolReused -ne $false -or $result.deviceId -ne -1 -or $result.deviceSampleRateHz -ne 0 -or $result.backend -ne 'unavailable' -or $result.playingObservationsAfterFenceAndFrames -ne 0 -or $result.fakeSinkObserved -ne $false -or $result.gainOverrideApplied -ne $false -or $result.probeSettingsSaved -ne $false -or $result.operatingSystemDeviceChanged -ne $false -or @($result.loadedSoundWaves).Count -ne 0 -or @($result.cues).Count -ne 0) {throw 'The real -nosound rejection contract failed.'}
    } elseif ($record.exitCode -ne 0 -or -not $result.valid -or $result.fakeSinkObserved -ne $false -or $result.requestedCues -ne $wantedCueCount -or $result.completedCues -ne $wantedCueCount -or @($result.cues).Count -ne $wantedCueCount -or $result.preparedVoiceCapacity -ne 8 -or $result.uniqueVoiceComponents -lt 1 -or $result.uniqueVoiceComponents -gt 8 -or $result.voicePoolReused -ne $true -or $result.playingObservationsAfterFenceAndFrames -lt $wantedCueCount -or $result.deviceId -lt 0) {
        throw 'Real audio-device playback observations failed.'
    }
    if (-not $TitleCombat -and -not $DisableAudio) {
        # Full 66-cue contract: every authored cue has its own component, device,
        # channel, actual duration and playback class. The five beds must be held
        # for at least two seconds; they may not use the 10000 s sentinel.
        $cueRows=@($result.cues)
        $loopNames=@('QuietSpace','CombatSpace','TitleSpace','MusicGalaxy','MusicTension')
        $loopRows=@($cueRows | Where-Object { $_.looping -eq $true })
        $oneShotRows=@($cueRows | Where-Object { $_.looping -ne $true })
        if ($cueRows.Count -ne 66 -or @($cueRows.cueName | Sort-Object -Unique).Count -ne 66 -or $oneShotRows.Count -ne 61 -or $loopRows.Count -ne 5) {
            throw 'The real-device probe does not cover exactly 61 one-shots and five loops.'
        }
        if (@($loopRows.cueName | Sort-Object) -join ',' -ne (@($loopNames | Sort-Object) -join ',')) {
            throw 'The real-device probe loop roster differs from the authored five beds.'
        }
        $loadedRows=@($result.loadedSoundWaves)
        if ($loadedRows.Count -ne 66 -or @($loadedRows | Where-Object { $_.valid -ne $true }).Count -ne 0 -or @($loadedRows | Where-Object { $_.looping -eq $true }).Count -ne 5) {
            throw 'The real-device probe loaded-wave receipt is not the complete 66-cue set.'
        }
        foreach ($row in $cueRows) {
            if ([double]$row.durationSeconds -le 0 -or [double]$row.durationSeconds -ge 1000 -or $row.channels -notin @(1,2) -or $row.componentId -le 0 -or $row.deviceId -ne $result.deviceId) {
                throw "$($row.cueName) lacks authored duration, channels, component or device identity."
            }
            if ($row.observedPlaying -ne $true -or $row.matchingActivePlayingVoices -lt 1 -or @($row.components).Count -lt 1 -or $row.audioFenceComplete -ne $true -or $row.engineFramesAfterRequest -lt 2) {
                throw "$($row.cueName) has no observed real-device playback."
            }
            if ($row.looping -eq $true) {
                if ($row.sustainedPlaybackVerified -ne $true -or [double]$row.sustainedPlaybackSeconds -lt 2.0) {
                    throw "$($row.cueName) did not sustain playback for two seconds."
                }
            } elseif ($row.sustainedPlaybackVerified -eq $true) {
                throw "$($row.cueName) incorrectly claims sustained loop playback."
            }
        }
        if ($result.oneShotCueCount -ne 61 -or $result.loopCueCount -ne 5 -or $result.sustainedLoopCues -ne 5 -or $result.allOneShotsObserved -ne $true -or $result.allLoopsSustained -ne $true -or $result.durationSentinelDetected -ne $false) {
            throw 'The real-device probe top-level coverage is incomplete.'
        }
        # The fourteen newly covered cues must be observed on their declared bus.
        # Ten combat cues are SFX answers; the four report interactions stay
        # on the dedicated Report bus by design.
        $newCues = [ordered]@{
            ShieldRecharge='SFX'; DotTick='SFX'; EmptyMagazine='SFX'; CrewLoss='SFX';
            MoraleShift='SFX'; BattleVictory='SFX'; BattleDefeat='SFX';
            Miss='SFX'; ShieldAdaptation='SFX'; AmmoLow='SFX';
            ReportOpen='Report'; ReportPage='Report'; ReportReveal='Report'; ReportClose='Report'
        }
        foreach ($entry in $newCues.GetEnumerator()) {
            $rows = @($result.cues | Where-Object { $_.cueName -eq $entry.Key })
            if ($rows.Count -ne 1) { throw "The real-device probe did not observe exactly one $($entry.Key) cue." }
            $row = $rows[0]
            if ($row.expectedBus -ne $entry.Value -or $row.busMatches -ne $true -or $row.matchingActivePlayingVoices -lt 1) {
                throw "$($entry.Key) did not play on its declared $($entry.Value) bus."
            }
            $matching = @($row.components | Where-Object {
                $_.soundPath -eq $row.path -and $_.bus -eq $entry.Value -and $_.active -eq $true -and $_.playing -eq $true
            })
            if ($matching.Count -lt 1) { throw "$($entry.Key) has no active playing voice on the $($entry.Value) bus." }
        }
    }
    $result
} catch {
    $record.failure=$_.Exception.Message
    throw
} finally {
    if ($started) {
        try {
            if (-not $process.HasExited) {
                $record.forcedCleanup=$true
                $process.Kill($true)
                if (-not $process.WaitForExit(10000)) {$record.cleanupFailure='Owned process still alive after forced cleanup.'}
            }
        } catch {$record.cleanupFailure=$_.Exception.Message}
    }
    $record.finishedUTC=[DateTime]::UtcNow.ToString('o')
    try {$record | ConvertTo-Json -Depth 5 | Set-Content -LiteralPath $runner -Encoding utf8}
    finally {$process.Dispose()}
}
