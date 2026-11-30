$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot '..\Invoke-PaxBenchmarkProcess.ps1')
$projectRoot=(Resolve-Path -LiteralPath (Join-Path $PSScriptRoot '..\..\..')).Path
$root=Join-Path (Join-Path $projectRoot 'Saved\QualityUpgrade\ci-runner-tests') ([Guid]::NewGuid().ToString('N'))
New-Item -ItemType Directory -Path $root -Force | Out-Null
$interpreter=Join-Path $PSHOME 'pwsh.exe'
$script:Failures=0
function Require([bool]$Condition,[string]$Message) {if(-not $Condition){throw $Message}}
function Case([string]$Name,[scriptblock]$Check) {
    try {& $Check;Write-Output "PASS $Name"}catch {$script:Failures++;Write-Output "FAIL $Name`: $($_.Exception.Message)"}
}
Case 'own interpreter exit0 writes explicitly labelled runner evidence' {
    $file=Join-Path $root 'pass.PSScriptRunner.log'
    $code=Invoke-PaxBenchmarkProcess -Executable $interpreter -Arguments @('-NoProfile','-NonInteractive','-Command','exit 0') -RunnerLog $file -CallerScript $PSCommandPath
    Require ($code -eq 0) 'Expected actual native exit0'
    Require (Test-Path -LiteralPath $file) 'Runner evidence missing'
    $r=Get-Content -LiteralPath $file -Raw | ConvertFrom-Json
    Require ($r.kind -eq 'PowerShellScriptRunner' -and $r.engineLog -eq $false) 'Runner evidence must never impersonate an engine log'
    Require ($r.completed -eq $true -and $r.exitCode -eq 0) 'Completion/exit evidence missing'
    Require ($r.executableSha256 -eq (Get-FileHash -LiteralPath $interpreter -Algorithm SHA256).Hash.ToLowerInvariant()) 'Executable hash differs'
    Require ($r.arguments[-1] -eq 'exit 0') 'Structured argument list lost'
    Require ([DateTime]$r.finishedUtc -ge [DateTime]$r.startedUtc) 'Invalid runner time window'
}
Case 'actual nonzero interpreter status is preserved' {
    $file=Join-Path $root 'failure.PSScriptRunner.log'
    $code=Invoke-PaxBenchmarkProcess -Executable $interpreter -Arguments @('-NoProfile','-NonInteractive','-Command','exit 7') -RunnerLog $file
    Require ($code -eq 7) 'Nonzero process exit was swallowed'
    $r=Get-Content -LiteralPath $file -Raw | ConvertFrom-Json
    Require ($r.completed -eq $true -and $r.exitCode -eq 7) 'Failure evidence does not reflect actual exit'
}
Case 'existing evidence is preserved without launching a process' {
    $file=Join-Path $root 'existing.PSScriptRunner.log';'preserved' | Set-Content -LiteralPath $file
    $before=(Get-FileHash -LiteralPath $file).Hash;$rejected=$false
    try {Invoke-PaxBenchmarkProcess -Executable $interpreter -Arguments @('-Command','exit 0') -RunnerLog $file | Out-Null}catch {$rejected=$true}
    Require $rejected 'Existing evidence was not rejected'
    Require ((Get-FileHash -LiteralPath $file).Hash -eq $before) 'Existing evidence changed'
}
Case 'launch failure produces truthful incomplete metadata' {
    $file=Join-Path $root 'missing.PSScriptRunner.log';$rejected=$false
    try {Invoke-PaxBenchmarkProcess -Executable (Join-Path $root 'absent.exe') -Arguments @('unused') -RunnerLog $file | Out-Null}catch {$rejected=$true}
    Require $rejected 'Missing executable was accepted'
    $r=Get-Content -LiteralPath $file -Raw | ConvertFrom-Json
    Require (-not $r.completed -and $null -eq $r.exitCode -and [bool]$r.failure) 'Launch failure was disguised as process success'
}
if($script:Failures){Write-Output "$script:Failures runner regressions failed";exit 1}
Write-Output "PASS runner regression artifacts: $root (only own PowerShell interpreter launched)"
