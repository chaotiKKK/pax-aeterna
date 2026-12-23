$ErrorActionPreference = 'Stop'
$root = Split-Path -Parent (Split-Path -Parent (Split-Path -Parent $PSScriptRoot))
$dev = Join-Path $root 'Development\Tools\ci'
$mirror = Join-Path $root 'Project\Tools\ci'
$files = @(
    'BuildWindows.bat',
    'Get-PaxCookMapArgument.ps1',
    'Get-PaxUnrealProcesses.ps1',
    'archive_local_beta.py',
    'archive_windows_release.py',
    'build_android.ps1',
    'build_windows.ps1',
    'create_windows_delivery.ps1',
    'make_delivery_acceptance.py',
    'package_quality.ps1',
    'publish_paired_release.py',
    'stage_public_project.py',
    'test_crossplay.py',
    'verify_archived_release_config.py',
    'verify_build_release_mirror.ps1',
    'verify_public_cook.py',
    'verify_release_apk.py'
)
$removedLegacy = @(
    'seal_survival_assets.py',
    'test_survival_crossplay.py'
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
foreach ($legacy in $removedLegacy) {
    if (Test-Path -LiteralPath (Join-Path $dev $legacy)) { $failures += "removed legacy script present in Development: $legacy" }
    if (Test-Path -LiteralPath (Join-Path $mirror $legacy)) { $failures += "removed legacy script present in Project: $legacy" }
}
if ($failures.Count) {
    $failures | ForEach-Object { Write-Output "FAIL $_" }
    exit 1
}
Write-Output ("PASS build/release mirror identical: {0} scripts" -f $files.Count)
