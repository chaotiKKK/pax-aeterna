$ErrorActionPreference = 'Stop'
$script:PaxProcessFixtures = @()
function Get-CimInstance {
    param([string]$ClassName)
    if ($ClassName -ne 'Win32_Process') { throw "Unexpected CIM query: $ClassName" }
    $script:PaxProcessFixtures
}
function Get-Process {
    [CmdletBinding()]
    param([int]$Id)
    if ($Id -eq 70) { return }
    if ($Id -eq 60) { return [pscustomobject]@{ProcessName='dotnet'} }
    $fixture = $script:PaxProcessFixtures | Where-Object ProcessId -eq $Id
    if ($fixture) { [pscustomobject]@{ProcessName=[IO.Path]::GetFileNameWithoutExtension($fixture.Name)} }
}
. (Join-Path $PSScriptRoot '..\Get-PaxUnrealProcesses.ps1')

function Fixture([string]$Name,[int]$Id,[string]$CommandLine='') {
    [pscustomobject]@{Name=$Name;ProcessId=$Id;CommandLine=$CommandLine}
}
function Check([string]$Name,[object[]]$Fixtures,[int[]]$Expected) {
    $script:PaxProcessFixtures = $Fixtures
    $actual = @((Get-PaxUnrealProcesses).ProcessId | Sort-Object)
    $wanted = @($Expected | Sort-Object)
    if (($actual -join ',') -ne ($wanted -join ',')) {
        $script:PaxFailures++
        Write-Output "FAIL $Name expected=[$($wanted -join ',')] actual=[$($actual -join ',')]"
    } else { Write-Output "PASS $Name" }
}
$script:PaxFailures=0
Check 'ordinary dotnet applications and similar assembly names stay allowed' @(
    (Fixture 'dotnet.exe' 1 'dotnet.exe C:\Apps\Weather.dll'),
    (Fixture 'dotnet.exe' 2 'dotnet.exe C:\Apps\MyUnrealBuildTool.dll'),
    (Fixture 'dotnet.exe' 3 'dotnet.exe C:\Apps\AutomationToolHelper.dll'),
    (Fixture 'dotnet.exe' 4 'dotnet.exe C:\UnrealBuildToolReports\Report.dll'),
    (Fixture 'dotnet.exe' 5 'dotnet.exe C:\Apps\Weather.dll --report "C:\Reports\UnrealBuildTool.dll"'),
    (Fixture 'dotnet.exe' 6 'dotnet.exe "C:\Apps\My AutomationTool.dll"')
) @()
Check 'hosted UnrealBuildTool is detected' @(
    (Fixture 'dotnet.exe' 10 '"C:\UE\dotnet.exe" "C:\UE\Engine\Binaries\DotNET\UnrealBuildTool\UnrealBuildTool.dll" PaxAeternaEditor Win64 Development')
) @(10)
Check 'hosted AutomationTool exec is detected' @(
    (Fixture 'DOTNET.EXE' 20 'dotnet exec --depsfile "C:\UE\AutomationTool.deps.json" "C:\UE\AutomationTool.dll" BuildCookRun')
) @(20)
Check 'existing editor game compiler and Blender process names stay detected' @(
    (Fixture 'UnrealEditor.exe' 30), (Fixture 'UnrealEditor-Cmd.exe' 31),
    (Fixture 'PaxAeterna-Win64-Shipping.exe' 32), (Fixture 'ShaderCompileWorker.exe' 33),
    (Fixture 'UnrealBuildTool.exe' 34), (Fixture 'AutomationTool.exe' 35), (Fixture 'blender.exe' 36)
) @(30,31,32,33,34,35,36)
Check 'shell command lines mentioning the tools never count as tool processes' @(
    (Fixture 'pwsh.exe' 40 'pwsh -Command dotnet C:\UE\UnrealBuildTool.dll'),
    (Fixture 'powershell.exe' 41 'powershell -File test_lan.ps1 -Executable UnrealEditor.exe'),
    (Fixture 'cmd.exe' 42 'cmd /c RunUAT.bat BuildCookRun AutomationTool.dll')
) @()
Check 'mixed inventory preserves the actual objects and IDs only' @(
    (Fixture 'dotnet.exe' 50 'dotnet C:\Apps\UnrealBuildToolViewer.dll'),
    (Fixture 'cmd.exe' 51 'cmd /c UnrealBuildTool.exe'),
    (Fixture 'dotnet.exe' 52 'dotnet C:\UE\UnrealBuildTool.dll -WaitMutex'),
    (Fixture 'blender.exe' 53 'blender --background')
) @(52,53)
Check 'a terminated game in the CIM inventory does not block live work' @(
    (Fixture 'PaxAeterna-Win64-Shipping.exe' 70)
) @()
function Get-CimInstance {
    param([string]$ClassName)
    if ($ClassName -ne 'Win32_Process') { throw "Unexpected CIM query: $ClassName" }
    [pscustomobject]@{Name='dotnet.exe';ProcessId=60;CommandLine='dotnet C:\UE\UnrealBuildTool.dll PaxAeternaEditor'}
}
$projectRoot = (Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..\..\..')).Path
$wrapperOutput = Join-Path (Join-Path $projectRoot 'Saved\QualityUpgrade\ci-guard-tests') ([Guid]::NewGuid().ToString('N'))
foreach ($wrapper in @('package_quality.ps1','test_lan.ps1','test_quality.ps1','benchmark_campaign.ps1','benchmark_quality.ps1')) {
    # The injected hosted-build fixture must block each wrapper before launch.
    $blocked = $false
    try { & (Join-Path $PSScriptRoot "..\$wrapper") -Output (Join-Path $wrapperOutput $wrapper) | Out-Null }
    catch { $blocked = $_.Exception.Message -like 'Another editor/build/Blender process is active*'; $reason=$_.Exception.Message }
    if ($blocked) { Write-Output "PASS $wrapper rejects a hosted build before any engine launch" }
    else { $script:PaxFailures++; Write-Output "FAIL $wrapper did not reject the injected hosted build: $reason" }
}
if ($script:PaxFailures) { Write-Output "$script:PaxFailures process-guard regressions failed"; exit 1 }
Write-Output 'PASS all process-guard fixtures; no real CIM or Unreal process invoked'
