[CmdletBinding()]
param(
    [string]$ProjectRoot = '',
    [string]$BuildDirectory = 'Tools\cmake\PaxSimTest\build-tactic-msvc',
    [int]$Seeds = 200,
    [int]$SeedBase = 730000,
    [string]$Profiles = 'all',
    [string]$OutputDirectory = 'Saved\Automation\TacticBalance-race-guardrail'
)

$ErrorActionPreference = 'Stop'
if ([string]::IsNullOrWhiteSpace($ProjectRoot)) {
    $ProjectRoot = (Resolve-Path (Join-Path $PSScriptRoot '..\..')).Path
}
$cmake = Get-Command cmake -ErrorAction Stop
$buildPath = Join-Path $ProjectRoot $BuildDirectory
$sourcePath = Join-Path $ProjectRoot 'Tools\cmake\PaxSimTest'
$outputPath = Join-Path $ProjectRoot $OutputDirectory
$executable = Join-Path $buildPath 'Release\PaxTacticBalance.exe'

Write-Host "Configuring tactical balance harness in $buildPath"
& $cmake.Source -S $sourcePath -B $buildPath -G 'Visual Studio 17 2022' -A x64
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

Write-Host 'Building PaxTacticBalance'
& $cmake.Source --build $buildPath --config Release --target PaxTacticBalance
if ($LASTEXITCODE -ne 0) { exit $LASTEXITCODE }

if (-not (Test-Path -LiteralPath $executable)) {
    throw "PaxTacticBalance.exe was not produced at $executable"
}

Write-Host "Running $Seeds seeds per pairing/profile (base $SeedBase, profiles $Profiles)"
& $executable "--seeds=$Seeds" "--seed-base=$SeedBase" "--profiles=$Profiles" "--out=$outputPath"
$exitCode = $LASTEXITCODE

Write-Host "JSON: $(Join-Path $outputPath 'tactic-balance.json')"
Write-Host "CSV:  $(Join-Path $outputPath 'tactic-balance.csv')"
exit $exitCode
