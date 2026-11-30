param(
    [string]$Project = (Join-Path $PSScriptRoot '..\..\PaxAeterna.uproject'),
    [string]$Output = '',
    [ValidateRange(1,10)][int]$Runs = 3,
    [ValidateRange(1,300)][int]$Seconds = 60
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'Get-PaxUnrealProcesses.ps1')
. (Join-Path $PSScriptRoot 'Invoke-PaxBenchmarkProcess.ps1')
$Editor = 'C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$Project = (Resolve-Path -LiteralPath $Project).Path
if (!$Output) { $Output = Join-Path (Split-Path -Parent $Project) 'Saved\QualityUpgrade\benchmarks\candidate' }
$Output = [IO.Path]::GetFullPath($Output)
for ($run=1; $run -le $Runs; $run++) {
    $active = @(Get-PaxUnrealProcesses)
    if ($active.Count) { throw 'Another editor/build/Blender process is active; benchmark not started.' }
    New-Item -ItemType Directory -Path $Output -Force | Out-Null
    $stem = Join-Path $Output "run-$run"
    if (Test-Path -LiteralPath "$stem.json") { throw "Result already exists: $stem.json; use a new output folder." }
    $launchArgs = @($Project,'/Game/Pax/Demo/DemoRound','-game','-culture=en','-RenderOffscreen','-windowed','-ResX=1920','-ResY=1080','-ForceRes','-unattended','-nosplash','-nosound','-nop4','-NoLiveCoding','-PaxBenchmark','-PaxBenchmarkWarmup=10',"-PaxBenchmarkSeconds=$Seconds","-PaxBenchmarkOutput=$stem","-abslog=$stem.log",'-ExecCmds=t.IdleWhenNotForeground 0')
    $nativeExitCode = Invoke-PaxBenchmarkProcess -Executable $Editor -Arguments $launchArgs -RunnerLog "$stem.PSScriptRunner.log" -CallerScript $PSCommandPath
    if ($nativeExitCode -ne 0) { throw "Benchmark process failed: $nativeExitCode; inspect $stem.PSScriptRunner.log and any engine log $stem.log" }
    if (-not (Test-Path -LiteralPath "$stem.json")) { throw 'Benchmark result missing.' }
    $result = Get-Content -LiteralPath "$stem.json" -Raw | ConvertFrom-Json
    if ($result.scenario -ne 'Pax.Demo.FixedBattle.v2' -or $result.samples -lt 10 -or $result.gpuValidSamples -lt 1) { throw 'Benchmark scenario/timing contract failed.' }
    if ($result.measuredSeconds -lt $Seconds - 0.5) { throw 'Measurement window incomplete.' }
    $result | Select-Object scenario,samples,measuredSeconds,frameP95Ms,gpuP95Ms,meanFps
}
