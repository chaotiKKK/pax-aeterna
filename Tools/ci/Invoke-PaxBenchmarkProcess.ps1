function Invoke-PaxBenchmarkProcess {
    [CmdletBinding()]
    param(
        [Parameter(Mandatory=$true)][string]$Executable,
        [Parameter(Mandatory=$true)][string[]]$Arguments,
        [Parameter(Mandatory=$true)][string]$RunnerLog,
        [string]$CallerScript=''
    )
    $ErrorActionPreference='Stop'
    $PSNativeCommandUseErrorActionPreference=$false
    $RunnerLog=[IO.Path]::GetFullPath($RunnerLog)
    if(Test-Path -LiteralPath $RunnerLog){throw 'Runner evidence already exists; choose a fresh output prefix.'}
    New-Item -ItemType Directory -Path ([IO.Path]::GetDirectoryName($RunnerLog)) -Force | Out-Null
    $record=[ordered]@{
        schema=1;kind='PowerShellScriptRunner';engineLog=$false
        callerScript=$CallerScript;runnerPid=$PID;powershell=$PSVersionTable.PSVersion.ToString()
        executable=$Executable;executableSha256=$null;arguments=@($Arguments)
        startedUtc=[DateTime]::UtcNow.ToString('o');finishedUtc=$null
        completed=$false;exitCode=$null;failure=$null
    }
    $record | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $RunnerLog -Encoding utf8
    try {
        $record.executable=(Resolve-Path -LiteralPath $Executable).Path
        $record.executableSha256=(Get-FileHash -LiteralPath $record.executable -Algorithm SHA256).Hash.ToLowerInvariant()
        # Keep native output visible without mixing it into the returned exit code.
        # This file records invocation metadata, never substituted UE log content.
        & $record.executable @Arguments | Out-Host
        $record.exitCode=$LASTEXITCODE
        $record.completed=$true
        return [int]$record.exitCode
    } catch {
        $record.failure=$_.Exception.Message
        throw
    } finally {
        $record.finishedUtc=[DateTime]::UtcNow.ToString('o')
        $record | ConvertTo-Json -Depth 6 | Set-Content -LiteralPath $RunnerLog -Encoding utf8
    }
}
