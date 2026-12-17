param(
    [Parameter(Mandatory=$true)][string]$Output,
    [string]$Project = '',
    [double]$MinFrameRate = 60.0,
    [double]$MaxP95Ms = 20.0
)
$ErrorActionPreference = 'Stop'
if (-not $Project) { $Project = Join-Path $PSScriptRoot '..\..\..\Project\PaxAeterna.uproject' }
$benchmark = Join-Path $PSScriptRoot 'benchmark_campaign.ps1'
$Output = [IO.Path]::GetFullPath($Output)
$resultPath = Join-Path $Output 'run-1.json'
if (Test-Path -LiteralPath $resultPath) { throw 'TP-01 frame acceptance output already contains run-1.json; choose a fresh output directory.' }

& $benchmark -Output $Output -Runs 1 -Seconds 30 -ExpandedHome -Project $Project | Out-Host
if (-not (Test-Path -LiteralPath $resultPath)) { throw 'Rendered TP-01 benchmark result is missing.' }
$result = Get-Content -LiteralPath $resultPath -Raw | ConvertFrom-Json
$evidenceValid = [bool]($result.valid -eq $true -and
    $result.scenario -eq 'Pax.Campaign.ResearchHome.v1' -and
    $result.profile.viewportWidth -eq 1920 -and $result.profile.viewportHeight -eq 1080 -and
    [double]$result.measuredSeconds -ge 29.5 -and
    [int]$result.samples -ge 10 -and [int]$result.gpuValidSamples -gt 0)
$frameP95 = [double]$result.frameP95Ms
$meanFps = [double]$result.meanFps
$budgetMet = [bool]($evidenceValid -and $frameP95 -le $MaxP95Ms -and $meanFps -ge $MinFrameRate)

$summary = [ordered]@{
    schema = 1
    acceptance = 'TP-01 frame workload (rendered RHI/GPU)'
    scenario = $result.scenario
    sourceResult = (Split-Path -Leaf $resultPath)
    evidenceValid = $evidenceValid
    profile = @{
        cpu = $result.profile.cpu
        gpu = $result.profile.gpu
        viewportWidth = [int]$result.profile.viewportWidth
        viewportHeight = [int]$result.profile.viewportHeight
    }
    samples = [int]$result.samples
    gpuValidSamples = [int]$result.gpuValidSamples
    measuredSeconds = [double]$result.measuredSeconds
    frameP50Ms = [double]$result.frameP50Ms
    frameP95Ms = $frameP95
    frameP99Ms = [double]$result.frameP99Ms
    meanFps = $meanFps
    gameP95Ms = [double]$result.gameP95Ms
    renderP95Ms = [double]$result.renderP95Ms
    gpuP95Ms = [double]$result.gpuP95Ms
    budget = @{ minFrameRate = $MinFrameRate; maxP95Ms = $MaxP95Ms }
    fulfilled = $budgetMet
}
$summaryPath = Join-Path $Output 'TP01-frame-budget.json'
$summary | ConvertTo-Json -Depth 8 | Set-Content -LiteralPath $summaryPath -Encoding utf8
[pscustomobject]$summary | Select-Object acceptance,scenario,evidenceValid,samples,gpuValidSamples,measuredSeconds,frameP95Ms,meanFps,gpuP95Ms,fulfilled | Format-List
if (-not $evidenceValid) { throw 'Rendered TP-01 benchmark evidence contract failed.' }
if (-not $budgetMet) {
    Write-Warning ("TP-01 frame budget NOT fulfilled: p95 {0} ms (limit {1} ms), mean {2} fps (minimum {3} fps). See {4}" -f $frameP95,$MaxP95Ms,$meanFps,$MinFrameRate,$summaryPath)
    exit 2
}
exit 0
