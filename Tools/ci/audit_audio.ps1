param(
    [Parameter(Mandatory=$true)][string]$Output,
    [string]$Project = ''
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'Get-PaxUnrealProcesses.ps1')
if ([string]::IsNullOrWhiteSpace($Project)) {
    $Project = Join-Path (Split-Path -Parent (Split-Path -Parent $PSScriptRoot)) 'PaxAeterna.uproject'
}
$Project = (Resolve-Path -LiteralPath $Project).Path
$Root = Split-Path -Parent $Project
$Output = [IO.Path]::GetFullPath($Output)
$SourceEvidence = Join-Path $Output 'audio-source.json'
$LoadEvidence = Join-Path $Output 'audio-unreal-load.json'
if (Test-Path -LiteralPath $Output) { throw 'Audio audit evidence exists; choose a new output folder.' }
$active = @(Get-PaxUnrealProcesses)
if ($active.Count) { throw 'Another editor/build/Blender process is active.' }
New-Item -ItemType Directory -Path $Output -Force | Out-Null
$Python = (Get-Command python -ErrorAction Stop).Source

Push-Location $Root
try {
    & $Python 'Tools/ci/audio_audit.py' --json $SourceEvidence
    if ($LASTEXITCODE -ne 0) { throw "Source/waveform audio audit failed with exit code $LASTEXITCODE." }
    if (-not (Test-Path -LiteralPath $SourceEvidence)) { throw 'Source/waveform audio audit wrote no evidence.' }

    $env:PAX_STUDIO_AUDIO_AUDIT_OUTPUT = $LoadEvidence
    $Editor = 'C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
    $LoaderScript = $Root.Replace('\', '/') + '/Tools/unreal/Audit/audit_studio_audio.py'
    & $Editor $Project "-ExecutePythonScript=$LoaderScript" `
        '-RenderOffscreen' '-unattended' '-nosplash' '-nop4' '-NullRHI' '-NoSound' '-NoLiveCoding' `
        "-abslog=$Output\unreal.log"
    if ($LASTEXITCODE -ne 0) { throw "Unreal audio loader audit failed with exit code $LASTEXITCODE." }
    if (-not (Test-Path -LiteralPath $LoadEvidence)) { throw 'Unreal audio loader audit wrote no JSON evidence.' }

    $source = Get-Content -LiteralPath $SourceEvidence -Raw | ConvertFrom-Json
    $loaded = Get-Content -LiteralPath $LoadEvidence -Raw | ConvertFrom-Json
    if ($source.valid -ne $true -or $loaded.valid -ne $true) { throw 'An audio audit receipt is not valid.' }
    if ($source.runtimeCueCount -ne $source.records.Count -or $loaded.loadedCount -ne $loaded.records.Count) {
        throw 'An audio audit receipt has an inconsistent cue count.'
    }
    if ($source.records.Count -ne $loaded.records.Count) {
        throw "Source and Unreal audits cover different cue counts: $($source.records.Count) vs $($loaded.records.Count)."
    }
    $missing = @(Compare-Object -ReferenceObject @($source.records.cue) -DifferenceObject @($loaded.records.cue))
    if ($missing.Count -ne 0) { throw "Unreal did not load the exact authored cues: $($missing | Out-String)" }
    $report = [ordered]@{
        schema = 1
        kind = 'PaxAudioCueAuditRun'
        valid = $true
        cueCount = $source.records.Count
        referencedCueCount = $source.referencedCueCount
        sourceEvidence = $SourceEvidence
        unrealLoadEvidence = $LoadEvidence
        unrealLog = (Join-Path $Output 'unreal.log')
    }
    $report | ConvertTo-Json | Set-Content -LiteralPath (Join-Path $Output 'index.json') -Encoding utf8
    Write-Host "Audio audit PASS: $($source.records.Count) cues exist, load in Unreal and have non-silent waveforms."
}
finally {
    Remove-Item Env:PAX_STUDIO_AUDIO_AUDIT_OUTPUT -ErrorAction SilentlyContinue
    Pop-Location
}
