[CmdletBinding()]
param(
    [string]$ProjectRoot = '',
    [string]$BuildDirectory = 'Tools\cmake\PaxSimTest\build-tactic-msvc',
    [int]$Seeds = 200,
    [ValidateRange(2, 20)][int]$Repeats = 3,
    [int]$SeedBase = 850000,
    [string]$Profiles = 'all',
    [ValidateSet('native','reference')][string]$Loadout = 'native',
    [string]$OutputDirectory = 'Saved\Automation\TacticBalance-native-guardrail'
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

Write-Host "Running $Repeats replicates x $Seeds seeds per pairing/profile (base $SeedBase, profiles $Profiles)"
& $executable "--seeds=$Seeds" "--repeats=$Repeats" "--seed-base=$SeedBase" "--profiles=$Profiles" "--loadout=$Loadout" "--out=$outputPath"
$exitCode = $LASTEXITCODE

Write-Host "JSON: $(Join-Path $outputPath 'tactic-balance.json')"
Write-Host "CSV:  $(Join-Path $outputPath 'tactic-balance.csv')"
Write-Host "Replicates JSON: $(Join-Path $outputPath 'tactic-balance-replicates.json')"
Write-Host "Replicates CSV:  $(Join-Path $outputPath 'tactic-balance-replicates.csv')"

if ($exitCode -ne 0) { exit $exitCode }

# The harness is only a guardrail if its machine-readable output is valid
# and proves that the replicate blocks are genuinely independent.
$mainPath = Join-Path $outputPath 'tactic-balance.json'
$replicatesPath = Join-Path $outputPath 'tactic-balance-replicates.json'
try {
    $main = Get-Content -Raw -LiteralPath $mainPath | ConvertFrom-Json
    $replicates = Get-Content -Raw -LiteralPath $replicatesPath | ConvertFrom-Json
}
catch {
    Write-Error "Invalid JSON artifact: $($_.Exception.Message)"
    exit 1
}
if ($main.pass -ne $true -or $main.replicatesPass -ne $true -or $main.audit.pass -ne $true) {
    Write-Error 'Harness reported a failing pass/audit flag'
    exit 1
}
if ($main.audit.seedBlocksDisjoint -ne $true -or $main.audit.seedOverlap -ne 0) {
    Write-Error 'Seed blocks overlap between replicates'
    exit 1
}
if ($main.audit.replicateMatricesDistinct -ne $true -or $main.audit.replicatesDifferFromAggregate -ne $true) {
    Write-Error 'Replicate matrices are not distinguishable from each other or from the aggregate'
    exit 1
}
if ($replicates.replicates.Count -ne $main.methodology.repeats) {
    Write-Error 'Replicate JSON does not match the reported replicate count'
    exit 1
}
if (@($replicates.replicates | Where-Object { $_.pass -ne $true }).Count -ne 0) {
    Write-Error 'At least one replicate reported pass=false'
    exit 1
}
exit 0
