param(
    [string]$Output = '',
    [ValidateSet('Development','Shipping')][string]$Configuration = 'Shipping',
    [string]$Project = (Join-Path (Split-Path -Parent (Split-Path -Parent $PSScriptRoot)) 'PaxAeterna.uproject'),
    [ValidateRange(1,32)][int]$MaxParallelActions = 2,
    [switch]$SkipEditorBuild,
    [switch]$NoPCH,
    [switch]$SkipZenStore
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'Get-PaxUnrealProcesses.ps1')
. (Join-Path $PSScriptRoot 'Get-PaxCookMapArgument.ps1')
$Project=(Resolve-Path -LiteralPath $Project).Path
$ProjectRoot = Split-Path -Parent $Project
$CookMapArgument=Get-PaxCookMapArgument -ProjectRoot $ProjectRoot
if (!$Output) { $Output = Join-Path $ProjectRoot 'Saved\QualityUpgrade\Packages\ModernPax-Windows-Final' }
$Output=[IO.Path]::GetFullPath($Output)
$active=@(Get-PaxUnrealProcesses)
if($active.Count){throw 'Another editor/build/Blender process is active.'}
$launchers=@((Join-Path $Output 'Windows\PaxAeterna.exe'),(Join-Path $Output 'PaxAeterna.exe'))
if($launchers | Where-Object {Test-Path -LiteralPath $_}){throw 'Package destination already contains a build; choose a new destination.'}
New-Item -ItemType Directory -Path $Output -Force | Out-Null
$ubaRoot=Join-Path (Split-Path -Parent $Project) 'Saved\QualityUpgrade\uba-isolated'
$UbtArgs="-NoUBTMakefiles -NoUBA -UBANoDetour -nocache -UBADisableWaitOnMem -UBANoCustomMalloc -UBARootDir=`"$ubaRoot`" -MaxParallelActions=$MaxParallelActions"
if ($NoPCH) { $UbtArgs += ' -NoPCH' }
$uatArgs=@('BuildCookRun',"-project=$Project",'-noP4','-platform=Win64',"-clientconfig=$Configuration",'-build','-cook',
    $CookMapArgument,'-stage','-pak','-compressed','-prereqs','-nodebuginfo',
    '-archive',"-archivedirectory=$Output","-ubtargs=$UbtArgs",'-utf8output')
if ($SkipEditorBuild) { $uatArgs += '-skipbuildeditor' }
if ($SkipZenStore) { $uatArgs += '-AdditionalCookerOptions=-SkipZenStore' }
& 'C:\Program Files\Epic Games\UE_5.8\Engine\Build\BatchFiles\RunUAT.bat' @uatArgs
if($LASTEXITCODE -ne 0){throw "Packaging failed: $LASTEXITCODE"}
$built=@($launchers | Where-Object {Test-Path -LiteralPath $_ -PathType Leaf})
if($built.Count -ne 1){throw 'Expected one packaged Windows launcher.'}
Get-Item -LiteralPath $built[0] | Select-Object FullName,Length,LastWriteTime
