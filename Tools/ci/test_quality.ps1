param(
    [string]$Filter = 'Pax',
    [Parameter(Mandatory=$true)][string]$Output,
    [string]$Project = '',
    [switch]$UnattendedInput
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'Get-PaxUnrealProcesses.ps1')
if ([string]::IsNullOrWhiteSpace($Project)) {
    $Project = Join-Path (Split-Path -Parent (Split-Path -Parent $PSScriptRoot)) 'PaxAeterna.uproject'
}
$Project = (Resolve-Path -LiteralPath $Project).Path
$Output = [IO.Path]::GetFullPath($Output)
$Editor = 'C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$active = @(Get-PaxUnrealProcesses)
if ($active.Count) { throw 'Another editor/build/Blender process is active.' }
$Report = Join-Path $Output 'index.json'
if (Test-Path -LiteralPath $Report) { throw 'Report already exists; choose a fresh output folder.' }
New-Item -ItemType Directory -Path $Output -Force | Out-Null
# Functional GameInput tests need the backend enabled and an unthrottled offscreen tick.
# BENCHMARK is restricted to this opt-in test path; it is not performance evidence.
$backendArguments = if ($UnattendedInput) { @('-UnattendedInput','-BENCHMARK') } else { @() }
& $Editor $Project @backendArguments "-ExecCmds=Automation RunTests $Filter" '-TestExit=Automation Test Queue Empty' "-ReportExportPath=$Output" "-abslog=$Output.log" -culture=en -unattended -nop4 -nosplash -nosound -NoLiveCoding -RenderOffscreen
if ($LASTEXITCODE -ne 0) { throw "Unreal test process failed: $LASTEXITCODE" }
if (-not (Test-Path -LiteralPath $Report)) { throw 'Unreal did not export a test report.' }
$result = Get-Content -LiteralPath $Report -Raw | ConvertFrom-Json
$result | Select-Object succeeded,succeededWithWarnings,failed,notRun
if ($result.failed -gt 0 -or $result.notRun -gt 0 -or ($result.succeeded + $result.succeededWithWarnings) -eq 0) {
    $result.tests | Where-Object {$_.state -notin @('Success','SuccessWithWarnings')} | Select-Object fullTestPath,state
    throw 'The exported test report contains failures, skipped tests, or no passing tests.'
}
