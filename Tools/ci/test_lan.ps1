param(
    [Parameter(Mandatory=$true)][string]$Output,
    [string]$Executable = '',
    [switch]$Expanded,
    [switch]$Physical,
    [switch]$CombatFeedback,
    [switch]$ReleaseProfile,
    [switch]$Salvage,
    [switch]$FleetRoutes,
    [switch]$FreeTravel,
    [switch]$RangeTactics,
    [string]$TerminalSave = '',
    [string]$Project = (Join-Path $PSScriptRoot '..\..\PaxAeterna.uproject'),
    [switch]$Escort,
    [switch]$CurrentCampaign
)
$ErrorActionPreference = 'Stop'
if ($Escort -or $CurrentCampaign) {
    if ($FleetRoutes -or $TerminalSave) { throw 'Escort and CurrentCampaign require a new direct-travel campaign.' }
    $Escort = $true
    $Physical = $CombatFeedback = $ReleaseProfile = $Salvage = $FreeTravel = $RangeTactics = $true
}
if ($ReleaseProfile -and (!$Physical -or !$CombatFeedback)) {
    throw 'ReleaseProfile requires both Physical and CombatFeedback.'
}
if ($Salvage -and (!$ReleaseProfile -or $TerminalSave)) {
    throw 'Salvage requires the release profile and its own new campaign.'
}
if ($FleetRoutes -and !$Salvage) { throw 'FleetRoutes requires Salvage and ReleaseProfile.' }
if ($FreeTravel -and (!$Salvage -or $FleetRoutes)) { throw 'FreeTravel requires Salvage and its own direct travel rules.' }
if ($RangeTactics -and !$FreeTravel) { throw 'RangeTactics requires FreeTravel and its salvage release profile.' }
$terminalSlot = ''
if ($TerminalSave) {
    if (!$ReleaseProfile -or ![IO.Path]::IsPathFullyQualified($TerminalSave)) {
        throw 'TerminalSave requires the release profile and an absolute slot-1.paxsave path.'
    }
    $item = Get-Item -LiteralPath $TerminalSave
    if ($item.PSIsContainer -or $item.Name -ne 'slot-1.paxsave' -or $item.Length -lt 41 -or $item.Length -gt (2MB + 1024)) {
        throw 'TerminalSave must point to the existing slot-1.paxsave from a completed playback.'
    }
    $terminalSlot = $item.FullName
}
. (Join-Path $PSScriptRoot 'Get-PaxUnrealProcesses.ps1')
$Editor = 'C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$active = @(Get-PaxUnrealProcesses)
if ($active.Count) { throw 'Another editor/build/Blender process is active.' }
$Output=[IO.Path]::GetFullPath($Output)
$launchInput = if ($Executable) { $Executable } else { $Project }
$launchInput = (Resolve-Path -LiteralPath $launchInput).Path
if (Test-Path -LiteralPath $Output) { throw 'LAN evidence directory already exists; choose a new directory.' }
New-Item -ItemType Directory -Path $Output | Out-Null
$shared = @($launchInput,'/Game/Pax/Maps/Galaxy','-game','-AssetGatherAll=false')
if ($Executable) {
    $Editor = $launchInput
    $shared = @('/Game/Pax/Maps/Galaxy')
}
$shared += @('-culture=en','-RenderOffscreen','-windowed','-ResX=1920','-ResY=1080','-ForceRes','-unattended','-nosplash','-nosound','-nop4','-NoLiveCoding','-MULTIHOME=127.0.0.1','-PaxLanTestTimeout=240',('-PaxLanTestOutput="' + $Output + '"'),'-ExecCmds="t.IdleWhenNotForeground 0,t.MaxFPS 60"')
if($Expanded){$shared+='-PaxLanTestExpanded'}
if($Physical){$shared+='-PaxLanTestPhysical'}
if($CombatFeedback){$shared+='-PaxLanTestCombatFeedback'}
if($ReleaseProfile){$shared+='-PaxLanTestReleaseProfile'}
if($Salvage){$shared+='-PaxLanTestSalvage'}
if($FleetRoutes){$shared+='-PaxLanTestFleetRoutes'}
if($FreeTravel){$shared+='-PaxLanTestFreeTravel'}
if($RangeTactics){$shared+='-PaxLanTestRangeTactics'}
if($Escort){$shared+='-PaxLanTestEscort'}
if($CurrentCampaign){$shared+='-PaxLanTestCurrentCampaign'}
if ($terminalSlot) { $shared += ('-PaxLanTestTerminalSave="' + $terminalSlot + '"') }
$launcherHash = if ($Escort) { (Get-FileHash -LiteralPath $Editor -Algorithm SHA256).Hash.ToLowerInvariant() }
$hostProcess = Start-Process -FilePath $Editor -ArgumentList ($shared + @('-PaxLanTest=Host','-port=17877',('-abslog="' + (Join-Path $Output 'Host.log') + '"'))) -WindowStyle Hidden -PassThru
[pscustomobject]@{role='Host';pid=$hostProcess.Id} | ConvertTo-Json -Compress
$deadline = [DateTime]::UtcNow.AddSeconds(180)
while (-not (Test-Path -LiteralPath (Join-Path $Output 'Host.ready.json'))) {
    $hostProcess.Refresh()
    if ($hostProcess.HasExited) { throw "Host exited before ready: $($hostProcess.ExitCode)" }
    if ([DateTime]::UtcNow -gt $deadline) { throw 'Host readiness timed out; opt-in driver will exit itself.' }
    Start-Sleep -Milliseconds 250
}
$clientProcess = Start-Process -FilePath $Editor -ArgumentList ($shared + @('-PaxLanTest=Client','-PaxLanTestAddress=127.0.0.1:17877',('-abslog="' + (Join-Path $Output 'Client.log') + '"'))) -WindowStyle Hidden -PassThru
[pscustomobject]@{role='Client';pid=$clientProcess.Id} | ConvertTo-Json -Compress
$deadline = [DateTime]::UtcNow.AddSeconds(300)
while (-not ($hostProcess.HasExited -and $clientProcess.HasExited)) {
    $hostProcess.Refresh(); $clientProcess.Refresh()
    if ([DateTime]::UtcNow -gt $deadline) { throw 'LAN shutdown timed out; inspect these owned processes and logs.' }
    Start-Sleep -Milliseconds 500
}
$expectedFormat = if ($CurrentCampaign) { 14 } elseif ($Escort) { 11 } elseif ($RangeTactics) { 10 } elseif ($FreeTravel) { 9 } elseif ($FleetRoutes) { 8 } elseif ($Salvage) { 7 } elseif ($ReleaseProfile) { 6 } else { 5 }
foreach ($entry in @(@{Name='Host';Process=$hostProcess},@{Name='Client';Process=$clientProcess})) {
    $file = Join-Path $Output ($entry.Name + '.final.json')
    if (-not (Test-Path -LiteralPath $file)) { throw "$($entry.Name) final evidence is missing." }
    $result = Get-Content -LiteralPath $file -Raw | ConvertFrom-Json
    $result | Select-Object role,pass,empire,tick,hash,detail
    if ($entry.Process.ExitCode -ne 0 -or -not $result.pass) { throw "$($entry.Name) LAN test failed." }
    if ($CombatFeedback -and ($result.combatFeedbackVersion -ne 1 -or $result.domainFormatVersion -ne $expectedFormat -or ($Physical -and $result.domainRulesVersion -ne 2))) {
        throw "LAN did not preserve the requested feedback and format $expectedFormat for $($entry.Name)."
    }
    if ($ReleaseProfile -and $result.researchPacingVersion -ne 1) {
        throw "LAN did not preserve the release research pace for $($entry.Name)."
    }
    if ($Salvage -and $result.salvageVersion -ne 1) {
        throw "LAN did not preserve the salvage profile for $($entry.Name)."
    }
    if ($FleetRoutes -and $result.fleetRoutingVersion -ne 1) {
        throw "LAN did not preserve fleet routing for $($entry.Name)."
    }
    if ($FreeTravel -and $result.freeTravelVersion -ne 1) {
        throw "LAN did not preserve the direct travel rules for $($entry.Name)."
    }
    if ($RangeTactics -and $result.rangeTacticsVersion -ne 1) {
        throw "LAN did not preserve the range tactics profile for $($entry.Name)."
    }
}

if ($FreeTravel) {
    $proofArgs = @($PSScriptRoot, $Output, $expectedFormat)
    if ($Escort) {
        if ((Get-FileHash -LiteralPath $Editor -Algorithm SHA256).Hash.ToLowerInvariant() -ne $launcherHash) {
            throw 'The launcher changed during the LAN test.'
        }
        $proofArgs += @($launcherHash, $(if ($Executable) { 'game-executable' } else { 'editor-commandlet' }))
    }
    $runner = @'
import json, sys
from pathlib import Path
sys.path.insert(0, sys.argv[1])
from test_crossplay import (
    CURRENT_CAMPAIGN_FIELDS, CURRENT_CAMPAIGN_FORMAT, ESCORT_FORMAT, RANGE_TACTICS_FORMAT,
    read_receipt, validate_escort_receipts, validate_free_travel_receipts,
    validate_range_tactics_receipts, validate_receipts,
)
directory = Path(sys.argv[2])
format_version = int(sys.argv[3])
proof = {"salvage": validate_receipts(directory, format_version), "directTravel": validate_free_travel_receipts(directory, format_version)}
if format_version >= RANGE_TACTICS_FORMAT:
    proof["rangeTactics"] = validate_range_tactics_receipts(directory, format_version)
if format_version in (ESCORT_FORMAT, CURRENT_CAMPAIGN_FORMAT):
    proof.update({"pass": True, "pair": "Windows-Windows", "domainFormatVersion": format_version,
                  "launcherSha256": sys.argv[4], "launcherKind": sys.argv[5],
                  "escort": validate_escort_receipts(directory, format_version)})
    if format_version == CURRENT_CAMPAIGN_FORMAT:
        host = read_receipt(directory, "Host.final")
        proof.update({field: host[field] for field in CURRENT_CAMPAIGN_FIELDS})
    (directory / "lan-proof.json").write_text(json.dumps(proof, indent=2) + "\n", encoding="utf-8")
print(json.dumps(proof, indent=2))
'@
    $runner | python -B - @proofArgs
    if ($LASTEXITCODE -ne 0) { throw 'The requested LAN profile receipts did not match.' }
}

if ($Salvage) {
    $phases = @('Host.salvage_claimed', 'Client.salvage_claimed', 'Client.salvage_rejected',
        'Host.salvage_restored', 'Client.salvage_restored')
    $receipts = @($phases | ForEach-Object {
        Get-Content -LiteralPath (Join-Path $Output "${_}.json") -Raw | ConvertFrom-Json
    })
    $first = $receipts[0]
    foreach ($receipt in $receipts) {
        if (!$receipt.pass -or !$receipt.paused -or $receipt.salvageVersion -ne 1 -or
            $receipt.hash -ne $first.hash -or $receipt.tick -ne $first.tick) {
            throw 'Salvage payout, rejected retry and restored state did not share one paused authority hash.'
        }
    }
    [pscustomobject]@{ salvageTick=$first.tick; salvageHash=$first.hash; payout=1; rejectedRetry=$true; restored=$true }
}

if ($FleetRoutes) {
    $routeReceipts = @{}
    foreach ($phase in @('Host.route_queued', 'Client.route_queued', 'Host.route_in_flight',
        'Host.route_loaded', 'Client.route_loaded', 'Client.route_stale_rejected',
        'Host.route_completed', 'Client.route_completed')) {
        $receipt = Get-Content -LiteralPath (Join-Path $Output "$phase.json") -Raw | ConvertFrom-Json
        if (!$receipt.pass -or !$receipt.paused -or $receipt.domainFormatVersion -ne 8 -or
            $receipt.fleetRoutingVersion -ne 1 -or "$($receipt.role).$($receipt.phase)" -ne $phase) {
            throw "Invalid route receipt $phase."
        }
        $routeReceipts[$phase] = $receipt
    }
    $queued = $routeReceipts['Host.route_queued']
    $flight = $routeReceipts['Host.route_in_flight']
    $loaded = $routeReceipts['Host.route_loaded']
    $rejected = $routeReceipts['Client.route_stale_rejected']
    $returned = $routeReceipts['Host.route_completed']
    foreach ($pair in @(@($routeReceipts['Client.route_queued'], $queued), @($routeReceipts['Client.route_loaded'], $loaded),
        @($rejected, $loaded), @($routeReceipts['Client.route_completed'], $returned))) {
        if ($pair[0].hash -ne $pair[1].hash -or $pair[0].tick -ne $pair[1].tick -or
            $pair[0].campaignGeneration -ne $pair[1].campaignGeneration) { throw 'Fleet route receipts diverged.' }
    }
    if ([uint64]$queued.tick -ge [uint64]$flight.tick -or $queued.campaignGeneration -ne $flight.campaignGeneration -or
        $flight.hash -ne $loaded.hash -or $flight.tick -ne $loaded.tick -or
        [uint64]$flight.campaignGeneration -ge [uint64]$loaded.campaignGeneration -or
        [uint64]$returned.tick -le [uint64]$loaded.tick -or $returned.campaignGeneration -ne $loaded.campaignGeneration -or
        $rejected.detail -notlike '*früheren Spielstand*') { throw 'Fleet route save, stale-order or arrival invariant failed.' }
    [pscustomobject]@{ queuedTick=$queued.tick; loadedTick=$loaded.tick; returnedTick=$returned.tick; restoredHash=$loaded.hash; staleRejected=$true }
}

if ($terminalSlot) {
    function Read-LanTerminalReceipt([string]$Role, [string]$Phase, [string]$Outcome) {
        $receiptPath = Join-Path $Output "$Role.$Phase.json"
        if (!(Test-Path -LiteralPath $receiptPath -PathType Leaf)) { throw "Missing LAN receipt $Role.$Phase." }
        $receipt = Get-Content -LiteralPath $receiptPath -Raw | ConvertFrom-Json
        if (!$receipt.pass -or !$receipt.paused -or $receipt.role -ne $Role -or $receipt.phase -ne $Phase -or $receipt.campaignOutcome -ne $Outcome) {
            throw "Unexpected LAN receipt $Role.$Phase. Expected paused $Outcome."
        }
        $receipt
    }
    $hostWin = Read-LanTerminalReceipt 'Host' 'terminal_loaded' 'Victory'
    $hostVerified = Read-LanTerminalReceipt 'Host' 'terminal_verified' 'Victory'
    $clientLoss = Read-LanTerminalReceipt 'Client' 'terminal_defeat' 'Defeat'
    $clientRejected = Read-LanTerminalReceipt 'Client' 'terminal_rejected' 'Defeat'
    foreach ($receipt in @($hostVerified, $clientLoss, $clientRejected)) {
        if ($receipt.hash -ne $hostWin.hash -or $receipt.tick -ne $hostWin.tick) {
            throw 'A peer diverged from the terminal authority tick or hash.'
        }
    }
    $original = Read-LanTerminalReceipt 'Host' 'resume_loaded' 'Ongoing'
    $hostRestored = Read-LanTerminalReceipt 'Host' 'terminal_restored' 'Ongoing'
    $clientRestored = Read-LanTerminalReceipt 'Client' 'terminal_restored' 'Ongoing'
    foreach ($receipt in @($hostRestored, $clientRestored)) {
        if ($receipt.hash -ne $original.hash -or $receipt.tick -ne $original.tick) {
            throw 'A peer failed to restore the exact original campaign.'
        }
    }
    if ($clientRejected.detail -notlike '*Kampagne ist beendet*') { throw 'The server did not reject the real terminal RPC as campaign ended.' }
    [pscustomobject]@{
        terminalSave = $terminalSlot
        hostOutcome = $hostWin.campaignOutcome
        clientOutcome = $clientLoss.campaignOutcome
        terminalTick = $hostWin.tick
        terminalHash = $hostWin.hash
        rpcRejected = $true
        originalCampaignRestored = $true
    }
}
