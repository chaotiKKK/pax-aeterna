$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent (Split-Path -Parent $PSScriptRoot))
$dev = Join-Path $root 'Development\Tools\ci'
$mirror = Join-Path $root 'Project\Tools\ci'
$files = @(
    'capture_presentation.ps1',
    'Get-PaxUnrealProcesses.ps1',
    'Invoke-PaxBenchmarkProcess.ps1',
    'run_playthrough.ps1',
    'verify_freeport_playthrough_mirror.ps1',
    'fixtures\README.md',
    'fixtures\legacy-1.0.5\README.md',
    'fixtures\legacy-1.0.5\campaign-playthrough-fog-shield-42.json',
    'fixtures\legacy-1.0.5\campaign-playthrough-fog-keep-range-42.json'
)
$failures = @()
foreach ($relative in $files) {
    $source = Join-Path $dev $relative
    $target = Join-Path $mirror $relative
    if (-not (Test-Path -LiteralPath $source -PathType Leaf)) { $failures += "missing in Development: $relative"; continue }
    if (-not (Test-Path -LiteralPath $target -PathType Leaf)) { $failures += "missing in Project: $relative"; continue }
    if ((Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash -ne (Get-FileHash -LiteralPath $target -Algorithm SHA256).Hash) {
        $failures += "different: $relative"
    }
}
$devJson = @(Get-ChildItem -LiteralPath (Join-Path $dev 'fixtures') -Filter '*.json' -File | ForEach-Object Name | Sort-Object)
$mirrorJson = @(Get-ChildItem -LiteralPath (Join-Path $mirror 'fixtures') -Filter '*.json' -File | ForEach-Object Name | Sort-Object)
if (Compare-Object -ReferenceObject $devJson -DifferenceObject $mirrorJson) {
    $failures += 'fixture JSON filename lists differ'
}
foreach ($name in $devJson) {
    $source = Join-Path $dev "fixtures\$name"
    $target = Join-Path $mirror "fixtures\$name"
    if (-not (Test-Path -LiteralPath $target -PathType Leaf)) { $failures += "missing fixture in Project: $name"; continue }
    if ((Get-FileHash -LiteralPath $source -Algorithm SHA256).Hash -ne (Get-FileHash -LiteralPath $target -Algorithm SHA256).Hash) {
        $failures += "different fixture: $name"
    }
}
if ($failures.Count) {
    $failures | ForEach-Object { Write-Output "FAIL $_" }
    exit 1
}
Write-Output ("PASS freeport mirror identical: {0} mirrored files and {1} fixture JSONs" -f $files.Count, $devJson.Count)
