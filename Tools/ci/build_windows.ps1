# Pax Aeterna Remake - Windows-Build (UBT)
$ErrorActionPreference = 'Stop'

$UBT = 'C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\DotNET\UnrealBuildTool\UnrealBuildTool.dll'

& dotnet $UBT @(
  '-project=F:\PaxAeterna\PaxAeterna.uproject',
  '-target=PaxAeterna',
  '-platform', 'Win64',
  '-configuration', 'Development',
  '-mode=Build'
)
if ($LASTEXITCODE -ne 0) { exit 1 }
exit 0
