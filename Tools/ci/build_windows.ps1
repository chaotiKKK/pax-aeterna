# Pax Aeterna Remake - Windows-Build (UBT)
param([string]$Project = '')
$ErrorActionPreference = 'Stop'
if ([string]::IsNullOrWhiteSpace($Project)) {
    $Project = Join-Path (Split-Path -Parent (Split-Path -Parent $PSScriptRoot)) 'PaxAeterna.uproject'
}
$Project = (Resolve-Path -LiteralPath $Project).Path

$UBT = 'C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\DotNET\UnrealBuildTool\UnrealBuildTool.dll'

& dotnet $UBT @(
  "-project=$Project",
  '-target=PaxAeterna',
  '-platform', 'Win64',
  '-configuration', 'Development',
  '-mode=Build'
)
if ($LASTEXITCODE -ne 0) { exit 1 }
exit 0
