param(
    [Parameter(Mandatory=$true)][string]$Output,
    [string]$Executable='',
    [ValidateRange(60,300)][int]$DeadlineSeconds=240,
    [switch]$DisableAudio,
    [switch]$TitleCombat,
    [string]$Project = (Join-Path $PSScriptRoot '..\..\PaxAeterna.uproject')
)
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot 'Get-PaxUnrealProcesses.ps1')
if (@(Get-PaxUnrealProcesses).Count) {throw 'Another engine/build/Blender process is active.'}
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
$wantedCueCount=if($TitleCombat){3}else{16}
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
foreach ($arg in $arguments) {$process.StartInfo.ArgumentList.Add($arg)}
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
    } elseif ($record.exitCode -ne 0 -or -not $result.valid -or $result.fakeSinkObserved -ne $false -or $result.requestedCues -ne $wantedCueCount -or $result.completedCues -ne $wantedCueCount -or $result.preparedVoiceCapacity -ne 8 -or $result.uniqueVoiceComponents -lt 1 -or $result.uniqueVoiceComponents -gt 8 -or $result.voicePoolReused -ne $true -or $result.playingObservationsAfterFenceAndFrames -lt $wantedCueCount -or $result.deviceId -lt 0) {
        throw 'Real audio-device playback observations failed.'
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
