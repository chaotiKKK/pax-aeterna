param(
    [Parameter(Mandatory=$true)][string]$Output,
    [string]$Project = '',
    [double]$MaxMemoryGrowthPercent = 5.0,
    [int]$Seconds = 3600
)
$ErrorActionPreference = 'Stop'
if (-not $Project) { $Project = Join-Path $PSScriptRoot '..\..\..\Project\PaxAeterna.uproject' }
if ($Seconds -ne 3600) { throw 'TP-01 soak must run for exactly 3600 seconds.' }
$benchmark = Join-Path $PSScriptRoot 'benchmark_campaign.ps1'
$Output = [IO.Path]::GetFullPath($Output)
$resultPath = Join-Path $Output 'run-1.json'
if (Test-Path -LiteralPath $resultPath) { throw 'TP-01 soak output already contains run-1.json; choose a fresh output directory.' }

& $benchmark -Output $Output -Runs 1 -Seconds $Seconds -ExpandedHome -Project $Project | Out-Host
if (-not (Test-Path -LiteralPath $resultPath)) { throw 'Rendered TP-01 soak result is missing.' }
$result = Get-Content -LiteralPath $resultPath -Raw | ConvertFrom-Json
$required = @('measurementStartUsedMiB','peakProcessUsedMiB','processUsedDeltaMiB','processUsedDeltaPercent')
foreach ($name in $required) {
    if ($null -eq $result.$name) { throw "Rendered TP-01 soak result is missing memory field $name." }
}
$logPath = Join-Path $Output 'run-1.log'
$periodicMemorySamples = 0
if (Test-Path -LiteralPath $logPath) {
    $periodicMemorySamples = @(Select-String -LiteralPath $logPath -Pattern 'PaxCampaignBenchmark SOAK elapsed=' -SimpleMatch:$false).Count
}
$startUsedMiB = [double]$result.measurementStartUsedMiB
$endUsedMiB = [double]$result.processUsedMiB
$memoryDeltaMiB = [double]$result.processUsedDeltaMiB
$memoryDeltaPercent = [double]$result.processUsedDeltaPercent
$evidenceValid = [bool]($result.valid -eq $true -and
    $result.scenario -eq 'Pax.Campaign.ResearchHome.v1' -and
    $result.profile.viewportWidth -eq 1920 -and $result.profile.viewportHeight -eq 1080 -and
    [double]$result.measuredSeconds -ge ($Seconds - 0.5) -and
    [int]$result.samples -ge 10 -and [int]$result.gpuValidSamples -gt 0 -and
    $startUsedMiB -gt 0 -and $endUsedMiB -gt 0 -and
    [double]$result.peakProcessUsedMiB -ge $startUsedMiB -and
    $periodicMemorySamples -ge 10)
$stabilityMet = [bool]($evidenceValid -and $memoryDeltaPercent -le $MaxMemoryGrowthPercent)

$summary = [ordered]@{
    schema = 1
    acceptance = 'TP-07 stability soak (60 min, rendered RHI/GPU frame mechanism)'
    scenario = $result.scenario
    sourceResult = (Split-Path -Leaf $resultPath)
    evidenceValid = $evidenceValid
    profile = @{
        cpu = $result.profile.cpu
        gpu = $result.profile.gpu
        viewportWidth = [int]$result.profile.viewportWidth
        viewportHeight = [int]$result.profile.viewportHeight
    }
    requestedSeconds = $Seconds
    measuredSeconds = [double]$result.measuredSeconds
    samples = [int]$result.samples
    gpuValidSamples = [int]$result.gpuValidSamples
    periodicMemorySamples = $periodicMemorySamples
    frameP50Ms = [double]$result.frameP50Ms
    frameP95Ms = [double]$result.frameP95Ms
    frameP99Ms = [double]$result.frameP99Ms
    meanFps = [double]$result.meanFps
    gameP95Ms = [double]$result.gameP95Ms
    renderP95Ms = [double]$result.renderP95Ms
    gpuP95Ms = [double]$result.gpuP95Ms
    memoryStartUsedMiB = $startUsedMiB
    memoryPeakUsedMiB = [double]$result.peakProcessUsedMiB
    memoryEndUsedMiB = $endUsedMiB
    memoryDeltaMiB = $memoryDeltaMiB
    memoryDeltaPercent = $memoryDeltaPercent
    budget = @{ maxMemoryGrowthPercent = $MaxMemoryGrowthPercent }
    fulfilled = $stabilityMet
}
$summaryPath = Join-Path $Output 'TP01-soak.json'
$summary | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $summaryPath -Encoding utf8
[pscustomobject]$summary | Select-Object acceptance,scenario,evidenceValid,measuredSeconds,samples,periodicMemorySamples,frameP95Ms,meanFps,memoryStartUsedMiB,memoryEndUsedMiB,memoryDeltaPercent,fulfilled | Format-List
if (-not $evidenceValid) { throw 'Rendered TP-01 soak evidence contract failed.' }
if (-not $stabilityMet) {
    Write-Warning ("TP-01 soak memory budget NOT fulfilled: growth {0:F3}% (limit {1:F3}%). See {2}" -f $memoryDeltaPercent,$MaxMemoryGrowthPercent,$summaryPath)
    exit 2
}
exit 0
