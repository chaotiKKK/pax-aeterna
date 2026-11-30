param(
    [Parameter(Mandatory=$true)][string]$Output,
    [ValidateSet(0,1)][int]$Theme=0,
    [ValidateRange(30,180)][int]$Seconds=90,
    [string]$Executable='',
    [string]$Project = (Join-Path $PSScriptRoot '..\..\PaxAeterna.uproject')
)
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot 'Get-PaxUnrealProcesses.ps1')
. (Join-Path $PSScriptRoot 'Invoke-PaxBenchmarkProcess.ps1')
if (@(Get-PaxUnrealProcesses).Count) {throw 'Another engine/build/Blender process is active'}
$Output=[IO.Path]::GetFullPath($Output)
$launchInput = if ($Executable) { $Executable } else { $Project }
$launchInput = (Resolve-Path -LiteralPath $launchInput).Path
$soakUser=Join-Path (Split-Path -Parent $Output) 'isolated-soak-user'
foreach ($extension in @('.png','.json','.PSScriptRunner.log')) {
    if (Test-Path -LiteralPath ($Output+$extension)) {throw 'Soak evidence exists; choose a new prefix'}
}
$program='C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$arguments=@($launchInput,'/Game/Pax/Maps/Galaxy','-game')
if ($Executable) {$program=$launchInput;$arguments=@('/Game/Pax/Maps/Galaxy')}
$arguments+=@('-RenderOffscreen','-windowed','-ResX=1920','-ResY=1080','-WinX=1920','-WinY=0','-ForceRes',
    '-culture=en','-unattended','-nosplash','-nosound','-nop4','-NoLiveCoding',
    '-PaxPresentationCapture=Options',"-PaxPresentationCaptureTheme=$Theme","-PaxPresentationCaptureOutput=$Output",
    '-PaxPresentationSoak',"-PaxPresentationSoakSeconds=$Seconds","-UserDir=$soakUser","-abslog=$Output.log",'-ExecCmds=t.IdleWhenNotForeground 0,t.MaxFPS 60')
$exitCode=Invoke-PaxBenchmarkProcess -Executable $program -Arguments $arguments -RunnerLog ($Output+'.PSScriptRunner.log') -CallerScript $PSCommandPath
if ($exitCode -ne 0) {throw "UI lifecycle soak exited $exitCode"}
if (-not (Test-Path -LiteralPath ($Output+'.json')) -or -not (Test-Path -LiteralPath ($Output+'.png'))) {throw 'Actual soak artifacts missing'}
$result=Get-Content -LiteralPath ($Output+'.json') -Raw | ConvertFrom-Json
if (-not $result.valid -or -not $result.uiSoak -or -not $result.soakComplete -or $result.soakActions -lt 60 -or $result.forcedCollections -lt 8 -or $result.requestedSoakSeconds -ne $Seconds -or $result.actualSoakSeconds -lt $Seconds -or $result.soakFailure -or $result.theme -ne $Theme -or -not $result.titlePresentation) {throw 'Rendered UI lifecycle coverage contract failed'}
$result
