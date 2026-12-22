param(
    [Parameter(Mandatory=$true)][string]$Fixture,
    [Parameter(Mandatory=$true)][string]$OutputDir
)
$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent (Split-Path -Parent $PSScriptRoot))
$project = Join-Path $root 'Project\PaxAeterna.uproject'
$editor = 'C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$fixturePath = (Resolve-Path -LiteralPath $Fixture).Path
$out = [IO.Path]::GetFullPath($OutputDir)
if (Test-Path -LiteralPath (Join-Path $out 'result.json')) { throw 'result.json already exists; choose a new output directory' }
New-Item -ItemType Directory -Path $out -Force | Out-Null
$user = Join-Path $out 'user'
$log = Join-Path $out 'playthrough.log'
$result = Join-Path $out 'result.json'
$runner = Join-Path $out 'runner.log'
$arguments = @(
    $project, '/Game/Pax/Maps/Galaxy', '-game', '-RenderOffscreen', '-windowed',
    '-ForceRes', '-ResX=1280', '-ResY=720', '-WinX=0', '-WinY=0',
    '-unattended', '-nosplash', '-nosound', '-nop4', '-NoLiveCoding', '-DisablePlugins=PCG',
    "-UserDir=$user", "-abslog=$log",
    "-PaxCampaignPlaythrough=$fixturePath", "-PaxCampaignPlaythroughOutput=$result",
    '-PaxCampaignPlaythroughQuit', '-PaxCampaignPlaythroughBatch'
)
[Environment]::SetEnvironmentVariable('UE-ZenDataPath', (Join-Path $root 'ZenData'), 'Process')
. (Join-Path $PSScriptRoot 'Invoke-PaxBenchmarkProcess.ps1')
$code = Invoke-PaxBenchmarkProcess -Executable $editor -Arguments $arguments -RunnerLog $runner -CallerScript $PSCommandPath
Write-Host "PLAYTHROUGH_EXIT=$code"
if (Test-Path -LiteralPath $result) { Get-Content -LiteralPath $result -Raw } else { Write-Host 'NO_RESULT_JSON' }
