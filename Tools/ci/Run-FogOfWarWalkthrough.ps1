param(
    [string]$Replay = 'C:\PaxAeterna\Saved\QualityUpgrade\fog-of-war-walkthrough-20261128\replay-fog-r2\campaign.json',
    [string]$Output = 'C:\PaxAeterna\Saved\QualityUpgrade\fog-of-war-walkthrough-20261128\visible-r1'
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'Get-PaxUnrealProcesses.ps1')
$Project = 'C:\PaxAeterna\PaxAeterna.uproject'
$Editor = 'C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor.exe'
$Replay = (Resolve-Path -LiteralPath $Replay).Path
$Output = [IO.Path]::GetFullPath($Output)
if (@(Get-PaxUnrealProcesses).Count) { throw 'Ein anderer Unreal-/Build-/Blender-Prozess läuft. Nichts wird gestartet.' }
if (Test-Path -LiteralPath (Join-Path $Output 'result.json')) { throw 'Der Ergebnisbeleg existiert bereits; bitte einen neuen Output-Pfad wählen.' }
if (-not (Test-Path -LiteralPath $Project) -or -not (Test-Path -LiteralPath $Editor)) { throw 'Projekt oder Unreal 5.8 Editor fehlt.' }
New-Item -ItemType Directory -Path $Output -Force | Out-Null

Add-Type -AssemblyName System.Windows.Forms
$RightMonitor = [System.Windows.Forms.Screen]::AllScreens | Sort-Object { $_.Bounds.X } | Select-Object -Last 1
if (-not $RightMonitor) { throw 'Der rechte Monitor wurde nicht erkannt.' }
$Bounds = $RightMonitor.Bounds
if (-not ('PaxWalkthroughWin32' -as [type])) {
    Add-Type -TypeDefinition @'
using System;
using System.Runtime.InteropServices;
public static class PaxWalkthroughWin32 {
    [StructLayout(LayoutKind.Sequential)] private struct RECT { public int Left, Top, Right, Bottom; }
    [DllImport("user32.dll", SetLastError=true)] private static extern bool SetWindowPos(IntPtr hWnd, IntPtr hWndInsertAfter, int X, int Y, int cx, int cy, uint flags);
    [DllImport("user32.dll", SetLastError=true)] private static extern bool GetWindowRect(IntPtr hWnd, out RECT rect);
    [DllImport("user32.dll")] private static extern bool ShowWindow(IntPtr hWnd, int command);
    [DllImport("user32.dll")] private static extern bool SetForegroundWindow(IntPtr hWnd);
    public static int[] Place(IntPtr hWnd, int x, int y, int width, int height) {
        ShowWindow(hWnd, 9);
        if (!SetWindowPos(hWnd, IntPtr.Zero, x, y, width, height, 0x0044)) throw new InvalidOperationException("SetWindowPos failed: " + Marshal.GetLastWin32Error());
        SetForegroundWindow(hWnd);
        RECT r;
        if (!GetWindowRect(hWnd, out r)) throw new InvalidOperationException("GetWindowRect failed: " + Marshal.GetLastWin32Error());
        return new int[] { r.Left, r.Top, r.Right, r.Bottom };
    }
}
'@
}

$UserDir = Join-Path $Output 'user'
$Log = Join-Path $Output 'playthrough.log'
$Receipt = Join-Path $Output 'result.json'
$Arguments = '"{0}" /Game/Pax/Maps/Galaxy -game -windowed -ForceRes -ResX={1} -ResY={2} -WinX={3} -WinY={4} -nosplash -nop4 -NoLiveCoding -DisablePlugins=PCG "-UserDir={5}" "-abslog={6}" "-PaxCampaignPlaythrough={7}" "-PaxCampaignPlaythroughOutput={8}"' -f $Project,$Bounds.Width,$Bounds.Height,$Bounds.X,$Bounds.Y,$UserDir,$Log,$Replay,$Receipt
$Process = Start-Process -FilePath $Editor -ArgumentList $Arguments -PassThru
$Deadline = [DateTime]::UtcNow.AddSeconds(120)
do {
    Start-Sleep -Milliseconds 500
    $Process.Refresh()
    if ($Process.HasExited) { throw "Der sichtbare Prüflauf ist vor dem Öffnen des Spielfensters beendet. Log: $Log" }
} while ($Process.MainWindowHandle -eq [IntPtr]::Zero -and [DateTime]::UtcNow -lt $Deadline)
if ($Process.MainWindowHandle -eq [IntPtr]::Zero) { throw "Das Spielfenster wurde nicht rechtzeitig geöffnet. Log: $Log" }
$Rect = [PaxWalkthroughWin32]::Place($Process.MainWindowHandle,$Bounds.X,$Bounds.Y,$Bounds.Width,$Bounds.Height)
if ($Rect[0] -lt $Bounds.X -or $Rect[1] -lt $Bounds.Y -or $Rect[2] -gt ($Bounds.X+$Bounds.Width) -or $Rect[3] -gt ($Bounds.Y+$Bounds.Height)) {
    throw "Fenster liegt außerhalb des rechten Monitors ($($RightMonitor.DeviceName)): $($Rect -join ',')"
}
[pscustomobject]@{
    ProcessId = $Process.Id
    Monitor = $RightMonitor.DeviceName
    WindowRect = $Rect -join ','
    Output = $Output
    Replay = $Replay
    Result = $Receipt
} | Format-List
