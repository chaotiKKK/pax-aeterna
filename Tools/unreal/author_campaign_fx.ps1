<#
.SYNOPSIS
Rebuild the generated campaign combat FX assets with one documented command.

.DESCRIPTION
Wraps every editor invocation the campaign FX authoring needs, so nobody has to
remember the plugin flags. The plugins Niagara, CascadeToNiagaraConverter,
PythonScriptPlugin and EditorScriptingUtilities are required:
FXConverterUtilitiesLibrary (used by the authoring preflight) only exists when
CascadeToNiagaraConverter is loaded, and a run without it aborts.

Order of operations:
  1. -Reset       run the tag based reset (PaxCampaignSource provenance only)
  2. authoring    pax_campaign_niagara.py, then pax_ripple_ring_material.py
  3. -Verify      run verify_campaign_niagara.py and fail on a non-valid result

.EXAMPLE
  powershell -ExecutionPolicy Bypass -File Tools/unreal/author_campaign_fx.ps1 -Reset -Verify

.EXAMPLE
  # Prove the reset removed every generated asset and left the folder empty:
  powershell -ExecutionPolicy Bypass -File Tools/unreal/author_campaign_fx.ps1 -ResetOnly

.EXAMPLE
  # Assets already exist and only their recipe changed:
  powershell -ExecutionPolicy Bypass -File Tools/unreal/author_campaign_fx.ps1 -Verify
#>
param(
  [switch]$Reset,
  [switch]$ResetOnly,
  [switch]$Verify,
  [string]$Editor = "C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe",
  [string]$Project = (Join-Path (Split-Path (Split-Path $PSScriptRoot -Parent) -Parent) "PaxAeterna.uproject")
)

$ErrorActionPreference = "Stop"
$plugins = "Niagara,CascadeToNiagaraConverter,PythonScriptPlugin,EditorScriptingUtilities"
$import = Join-Path $PSScriptRoot "Import"
$logs = Join-Path (Split-Path $Project -Parent) "Saved/Logs"

function Invoke-EditorScript([string]$script, [string]$log) {
  New-Item -ItemType Directory -Force -Path $logs | Out-Null
  $logPath = Join-Path $logs $log
  $scriptPath = Join-Path $import $script
  # Build every switch as an explicit string: a bare -EnablePlugins=$plugins token is
  # passed through verbatim by PowerShell and the editor then looks for a plugin
  # literally named '$plugins'.
  $args = @(
    $Project,
    "-ExecutePythonScript=$scriptPath",
    "-EnablePlugins=$plugins",
    "-RenderOffscreen", "-unattended", "-nop4", "-nosplash", "-NullRHI", "-NoSound",
    "-NoLiveCoding", "-abslog=$logPath"
  )
  & $Editor @args | Out-Null
  if ($LASTEXITCODE -ne 0) { throw "$script failed with exit code $LASTEXITCODE (log: $logPath)" }
  return $logPath
}

if ($ResetOnly) { $Reset = $true }

if ($Reset) {
  $log = Invoke-EditorScript "reset_campaign_niagara.py" "wrapper-reset.log"
  $summary = Select-String -Path $log -Pattern "PaxCampaignReset complete|LogPython: Error" |
    ForEach-Object { $_.Line -replace '^.*LogPython: ', '' }
  if (-not ($summary -match "complete")) { throw "Reset did not complete; see $log" }
  $summary
  if ($ResetOnly) {
    # Nothing is rebuilt: the caller wants to prove the reset left no generated asset.
    $remaining = Get-ChildItem (Join-Path (Split-Path $Project -Parent) "Content/Pax/VFX") -Filter *.uasset
    "remaining generated assets: $($remaining.Count)"
    if ($remaining.Count -ne 0) { throw "Reset left $($remaining.Count) asset(s) behind" }
    return
  }
}

foreach ($script in @("pax_campaign_niagara.py", "pax_ripple_ring_material.py")) {
  $log = Invoke-EditorScript $script "wrapper-$($script -replace '\.py$','').log"
  $errors = Select-String -Path $log -Pattern "LogPython: Error"
  if ($errors) { throw "$script reported errors; see $log" }
  "authoring ok: $script"
}

if ($Verify) {
  $log = Invoke-EditorScript "verify_campaign_niagara.py" "wrapper-verify.log"
  $result = Select-String -Path $log -Pattern "PAXVERIFY result|PAXPALETTE distinct_families" |
    ForEach-Object { $_.Line -replace '^.*LogPython: ', '' }
  $result
  if (-not ($result -match "PAXVERIFY result valid")) { throw "Verify failed; see $log" }
}

"campaign FX authoring complete"
