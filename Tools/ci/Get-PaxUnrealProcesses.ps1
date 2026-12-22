function Get-PaxUnrealProcesses {
    [CmdletBinding()]
    param()
    # UBT/UAT are normally dotnet-hosted in the installed engine. Classify its
    # entry assembly, not a report/argument mentioning a tool or wrapper shell.
    $isHostedTool = {
        param([string]$CommandLine)
        $argv = @([regex]::Matches($CommandLine, '"([^"]*)"|(\S+)') | ForEach-Object {
            if ($_.Groups[1].Success) { $_.Groups[1].Value } else { $_.Groups[2].Value }
        })
        $valueOptions = @('--depsfile','--runtimeconfig','--additionalprobingpath',
            '--additional-deps','--fx-version','--roll-forward','--roll-forward-on-no-candidate-fx')
        for ($index=1; $index -lt $argv.Count; $index++) {
            $arg = $argv[$index]
            if ($arg -eq 'exec') { continue }
            if ($arg -in $valueOptions) { $index++; continue }
            if ($arg.StartsWith('-')) { continue }
            return [IO.Path]::GetFileName($arg) -match '^(UnrealBuildTool|AutomationTool)\.(dll|exe)$'
        }
        return $false
    }
    Get-CimInstance -ClassName Win32_Process | Where-Object {
        $_.Name -match 'UnrealEditor|PaxAeterna|ShaderCompileWorker|UnrealBuildTool|AutomationTool|blender' -or
        ($_.Name -eq 'dotnet.exe' -and (& $isHostedTool $_.CommandLine))
    } | Where-Object {
        # CIM can retain a process record after termination. Check the live
        # process table before treating it as another active engine task.
        $live = Get-Process -Id $_.ProcessId -ErrorAction SilentlyContinue
        # Exited process handles can remain visible in CIM and tasklist for a
        # short time; they are not another active engine task.
        $live -and -not $live.HasExited -and $live.ProcessName -eq [IO.Path]::GetFileNameWithoutExtension($_.Name)
    }
}

function Test-PaxForeignProjectProcess {
    [CmdletBinding()]
    param(
        [Parameter(Mandatory=$true)]$Process,
        [Parameter(Mandatory=$true)][string]$ProjectPath
    )
    # A process is foreign only when its command line clearly names a .uproject
    # other than the given project. Processes without project evidence stay active.
    $commandLine = [string]$Process.CommandLine
    if ([string]::IsNullOrWhiteSpace($commandLine)) { return $false }
    $self = [IO.Path]::GetFullPath($ProjectPath)
    $foreign = $false
    foreach ($match in [regex]::Matches($commandLine, '(?i)[A-Za-z]:[\\/][^"\s]*\.uproject')) {
        $candidate = $match.Value
        try { $candidate = [IO.Path]::GetFullPath($candidate) } catch { continue }
        if ([string]::Equals($candidate, $self, [StringComparison]::OrdinalIgnoreCase)) { return $false }
        $foreign = $true
    }
    return $foreign
}
