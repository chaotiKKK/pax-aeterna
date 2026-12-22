param(
    [Parameter(Mandatory=$true)][string]$Output,
    [ValidateSet('Intro','Title','Options','NewGame','Galaxy','Inspector','System','Planet','Research','Shipyard','Fleet','Salvage','Battle','Report','Save','Load','Multiplayer','Empire','Confirm','Keyboard','Dropdown','ShipyardBuild','Outcome')][string]$Mode='Title',
    [ValidateSet(0,1)][int]$Theme=0,
    [ValidateRange(960,3840)][int]$Width=1920,
    [ValidateRange(540,2160)][int]$Height=1080,
    [ValidateRange(0,10000)][int]$PlanetId=0,
    [string]$AssaultSaveDirectory='',
    [ValidateRange(0,1000000000)][int]$AssaultTransportId=0,
    [ValidateSet('','RaidApproach','RaidSalvo','RaidCrossfire','RaidFirstBreak','RaidSecondBreak')][string]$TitlePhase='',
    [string]$Executable='',
    [switch]$Tactical,
    [switch]$CombatKill,
    [switch]$ReadoutSafeArea,
    [switch]$ReadoutAggregation,
    [switch]$DamageDirection,
    # Observer lens -> adaptive player lens in one real battle (ObserverPerspectiveFraming).
    [switch]$ObserverProof,
    [ValidateSet('','Entry','Target')][string]$CameraTravel='',
    [ValidateRange(1,20)][int]$Frames=1,
    [ValidateRange(0.05,1.0)][double]$FrameInterval=0.12,
    [ValidateRange(0,45000)][int]$BattleDistance=0,
    # The doctrine card and its four distinct colors need one capture per stance.
    [ValidateSet('Hold','Breakthrough','Shield','KeepRange')][string]$BattleTactic='KeepRange',
    # Campaign seed for combat captures. 42 is the value every existing series was
    # captured with; any other value re-runs the same battle on a different galaxy.
    [ValidateRange(0,2147483647)][int]$Seed=42,
    [ValidateRange(0,359)][int]$BattleYaw=0,
    [ValidateRange(0,80)][int]$BattlePitch=0,
    [ValidateSet('','Kinetic','Energy','Plasma','Torpedo','Fallback')][string]$KillFamily='',
    [switch]$FXOnly,
    [switch]$Developed,
    [switch]$CompleteEditorShaders,
    [switch]$StudioWordmark,
    # Keep an active campaign behind the title so all seven actions are visible.
    [switch]$Campaign,
    # Open the contextual help overlay before the screenshot (Title, NewGame, Empire, Galaxy).
    [switch]$HelpOverlay,
    # Scroll New Game to the difficulty and campaign-goal block.
    [switch]$SetupOptions,
    [ValidateSet(-1,0,1,2,3)][int]$CampaignGoal=-1,
    # Fixture progress for the goal strip: 1 = 75 % warning, 2 = 90 % warning (Galaxy capture).
    [ValidateSet(0,1,2)][int]$GoalWarning=0,
    # Comma-separated diplomacy ability ids run on the Empire page before the screenshot (e.g. '8009,8021,8010,8011').
    [string]$DiplomacySteps='',
    # Deliberate fault to prove that the capture guard rejects a bad run: Black, Offscreen or Readout.
    [ValidateSet('','Black','Offscreen','Readout')][string]$Fault='',
    # Explicit exception: ignore engine processes whose command line names a different .uproject.
    [switch]$AllowOtherProjectProcesses,
    [string]$Project = (Join-Path $PSScriptRoot '..\..\PaxAeterna.uproject')
)
$ErrorActionPreference='Stop'
. (Join-Path $PSScriptRoot 'Get-PaxUnrealProcesses.ps1')
. (Join-Path $PSScriptRoot 'Invoke-PaxBenchmarkProcess.ps1')
$activeProcesses = @(Get-PaxUnrealProcesses)
if ($AllowOtherProjectProcesses -and $activeProcesses.Count) {
    $canonicalProject = (Resolve-Path -LiteralPath $Project).Path
    $foreignProcesses = @($activeProcesses | Where-Object { Test-PaxForeignProjectProcess -Process $_ -ProjectPath $canonicalProject })
    $activeProcesses = @($activeProcesses | Where-Object { $foreignProcesses -notcontains $_ })
    if ($foreignProcesses.Count) {
        Write-Host ("Guard exception: ignoring {0} engine process(es) of other projects (PID {1})." -f $foreignProcesses.Count, (($foreignProcesses | ForEach-Object { $_.ProcessId }) -join ', '))
    }
}
if ($activeProcesses.Count) {throw 'Another engine/build/Blender process is active'}
if ($PlanetId -and $Mode -ne 'Planet') {throw 'PlanetId requires Planet mode.'}
if ($Frames -gt 1 -and $Mode -ne 'Battle') {throw 'A burst frame series requires Battle mode.'}
if ($ReadoutSafeArea -and $Mode -ne 'Battle') {throw 'ReadoutSafeArea requires Battle mode.'}
if ($ReadoutAggregation -and $Mode -ne 'Battle') {throw 'ReadoutAggregation requires Battle mode.'}
if ($ReadoutAggregation -and $Frames -ne 1) {throw 'ReadoutAggregation captures one settled pulse frame.'}
if ($CameraTravel -and ($Mode -ne 'Battle' -or $Frames -ne 1 -or $CombatKill -or $ReadoutSafeArea -or
    $ReadoutAggregation -or $BattleDistance -or $KillFamily -or $FXOnly)) {
    throw 'CameraTravel captures one unmodified adaptive entry/target frame in Battle mode.'
}
if ($DamageDirection -and ($Mode -ne 'Battle' -or $Frames -ne 1 -or $CameraTravel -or $CombatKill -or
    $ReadoutSafeArea -or $ReadoutAggregation -or $KillFamily -or $FXOnly)) {
    throw 'DamageDirection captures one real battle frame with two incoming direction markers.'
}
if ($ObserverProof -and ($Mode -ne 'Battle' -or $Frames -ne 1 -or $CombatKill -or $CameraTravel -or $DamageDirection -or
    $ReadoutSafeArea -or $ReadoutAggregation -or $KillFamily -or $FXOnly -or $BattleDistance)) {
    throw 'ObserverProof captures one real battle frame in the observer lens and one after returning to the player lens.'
}
if ($BattleDistance -and $Mode -notin @('Battle','Report')) {throw 'BattleDistance requires Battle or Report mode.'}
if ($PSBoundParameters.ContainsKey('BattleTactic') -and $Mode -ne 'Battle') {throw 'BattleTactic requires Battle mode.'}
if ($StudioWordmark -and $Mode -ne 'Intro') {throw 'StudioWordmark requires Intro mode.'}
if ($TitlePhase -and $Mode -ne 'Title') {throw 'TitlePhase requires Title mode.'}
if ([bool]$AssaultSaveDirectory -ne ($AssaultTransportId -gt 0) -or ($AssaultSaveDirectory -and
    ($Mode -ne 'Planet' -or !$PlanetId -or !$Tactical -or $Developed -or
        ![IO.Path]::IsPathFullyQualified($AssaultSaveDirectory) -or
        !(Test-Path -LiteralPath (Join-Path $AssaultSaveDirectory 'slot-1.paxsave') -PathType Leaf)))) {
    throw 'A saved assault requires a tactical Planet view, a transport and an absolute fixture directory with slot-1.paxsave.'
}
if ($CompleteEditorShaders -and $Executable) {throw 'CompleteEditorShaders is an editor-only validation setting'}
if ($Campaign -and $Mode -ne 'Title') {throw 'Campaign requires Title mode.'}
if ($HelpOverlay -and $Mode -notin @('Title','NewGame','Empire','Galaxy')) {throw 'HelpOverlay supports Title, NewGame, Empire and Galaxy.'}
if ($SetupOptions -and $Mode -ne 'NewGame') {throw 'SetupOptions requires NewGame mode.'}
if ($CampaignGoal -ge 0 -and $Mode -notin @('Title','NewGame','Empire','Galaxy','Outcome')) {throw 'CampaignGoal requires Title, NewGame, Empire, Galaxy or Outcome.'}
if ($GoalWarning -gt 0 -and ($Mode -ne 'Galaxy' -or $CampaignGoal -lt 1)) {throw 'GoalWarning requires Galaxy mode with CampaignGoal 1..3.'}
if ($DiplomacySteps -and ($Mode -ne 'Empire' -or $DiplomacySteps -notmatch '^\d+(,\d+)*$')) {throw 'DiplomacySteps requires Empire mode and a comma-separated list of ability ids.'}
if ($Fault -and ($Mode -ne 'Battle' -or ($Fault -eq 'Offscreen' -and $Frames -le 1))) {throw 'Fault requires Battle mode; Offscreen also needs a frame series.'}
$Output=[IO.Path]::GetFullPath($Output)
$launchInput = if ($Executable) { $Executable } else { $Project }
$launchInput = (Resolve-Path -LiteralPath $launchInput).Path
$captureUser=Join-Path (Split-Path -Parent $Output) 'isolated-capture-user'
foreach ($extension in @('.png','-intro.png','-b.png','-refit.png','-return.png','.json','.PSScriptRunner.log','-save-fixtures')) {
    if (Test-Path -LiteralPath ($Output+$extension)) {throw 'Capture evidence exists; choose a new prefix'}
}
$program='C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$arguments=@($launchInput,'/Game/Pax/Maps/Galaxy','-game','-AssetGatherAll=false')
if ($Executable) {$program=$launchInput;$arguments=@('/Game/Pax/Maps/Galaxy')}
$arguments+=@('-RenderOffscreen','-windowed',"-ResX=$Width","-ResY=$Height",'-WinX=1920','-WinY=0','-ForceRes',
    '-culture=en','-unattended','-nosplash','-nosound','-nop4','-NoLiveCoding',
    "-PaxPresentationCapture=$Mode","-PaxPresentationCaptureTheme=$Theme","-PaxPresentationCaptureOutput=$Output",
    "-UserDir=$captureUser","-abslog=$Output.log",'-ExecCmds=t.IdleWhenNotForeground 0,t.MaxFPS 60')
if ($TitlePhase) {$arguments+="-PaxCaptureTitlePhase=$TitlePhase"}
if ($Tactical) {$arguments+='-PaxCaptureTactical'}
if ($CombatKill) {$arguments+='-PaxCaptureCombatKill'}
if ($ReadoutSafeArea) {$arguments+='-PaxCaptureReadoutSafeArea=1'}
if ($ReadoutAggregation) {$arguments+='-PaxCaptureReadoutAggregation=1'}
if ($CameraTravel) {$arguments+="-PaxCaptureCameraTravel=$CameraTravel"}
if ($DamageDirection) {$arguments+='-PaxCaptureDamageDirection=1'}
if ($ObserverProof) {$arguments+='-PaxCaptureObserverProof=1'}
if ($Frames -gt 1) {
    $arguments+=@("-PaxCaptureCombatFrames=$Frames","-PaxCaptureFrameInterval=$($FrameInterval.ToString([cultureinfo]::InvariantCulture))")
    if ($BattleDistance) {$arguments+="-PaxCaptureBattleDistance=$BattleDistance"}
}
elseif ($BattleDistance) {$arguments+="-PaxCaptureBattleDistance=$BattleDistance"}
if ($Mode -eq 'Battle') {$arguments+="-PaxCaptureBattleTactic=$BattleTactic"}
if ($KillFamily) {$arguments+="-PaxCaptureKillFamily=$KillFamily"}
$arguments+="-PaxCaptureSeed=$Seed"
# Evidence frames: lock exposure and tame bloom so the detonation flash never
# blacks out the hull in frame 0.
$arguments+="-PaxCaptureFlatLook=1"
if ($FXOnly) {$arguments+="-PaxCaptureFXOnly=1"}
# PCG registers a determinism test hook that re-enters its shutdown path on -game
# exit and asserts there (PCGDeterminismNativeTests.cpp:32). The campaign never
# uses PCG, so the capture runs without the plugin and exits 0.
$arguments+='-DisablePlugins=PCG'
if ($BattleYaw -or $BattlePitch) {
    if (-not $BattleYaw) {$BattleYaw=235}
    $arguments+="-PaxCaptureBattleYaw=$BattleYaw"
    $arguments+="-PaxCaptureBattlePitch=$(if ($BattlePitch) {$BattlePitch} else {35})"
}
if ($PlanetId) {$arguments+="-PaxCapturePlanetId=$PlanetId"}
if ($AssaultSaveDirectory) {
    $arguments+=@("-PaxCaptureAssaultSaveDir=$AssaultSaveDirectory","-PaxCaptureAssaultTransportId=$AssaultTransportId")
}
if ($Developed) {$arguments+='-PaxCaptureDevelopedSystem'}
if ($Campaign) {$arguments+='-PaxCaptureCampaign=1'}
if ($HelpOverlay) {$arguments+='-PaxCaptureHelp=1'}
if ($SetupOptions) {$arguments+='-PaxCaptureSetupOptions=1'}
if ($CampaignGoal -ge 0) {$arguments+="-PaxCaptureGoal=$CampaignGoal"}
if ($GoalWarning -gt 0) {$arguments+="-PaxCaptureGoalWarning=$GoalWarning"}
if ($DiplomacySteps) {$arguments+="-PaxCaptureDiplomacy=$DiplomacySteps"}
if ($Fault) {$arguments+="-PaxCaptureFault=$Fault"}
if ($CompleteEditorShaders) {
    $arguments+='-ini:Engine:[SystemSettings]:r.ShaderCompiler.JobCacheDDC=0'
    $arguments=$arguments | ForEach-Object {if($_ -like '-ExecCmds=*'){$_+',r.ShaderCompiler.JobCacheDDC'}else{$_}}
}
$exitCode=Invoke-PaxBenchmarkProcess -Executable $program -Arguments $arguments -RunnerLog ($Output+'.PSScriptRunner.log') -CallerScript $PSCommandPath
if ($exitCode -ne 0) {throw "Capture exited $exitCode; inspect the real runner and engine evidence"}
if (-not (Test-Path -LiteralPath ($Output+'.json')) -or -not (Test-Path -LiteralPath ($Output+'.png'))) {throw 'Capture artifacts missing'}
$result=Get-Content -LiteralPath ($Output+'.json') -Raw | ConvertFrom-Json
if ($null -ne $result.captureGuard -and (-not $result.captureGuard.valid -or $result.captureGuard.imagesBlack -gt 0)) {
    throw "Capture guard rejected the run: $($result.captureGuard.failure)"
}
if (-not $result.valid -or $result.mode -ne $Mode -or $result.theme -ne $Theme -or $result.viewport[0] -ne $Width -or $result.viewport[1] -ne $Height) {throw 'Actual capture did not match the requested view'}
if ($null -eq $result.captureGuard -or -not $result.captureGuard.valid) {throw 'Capture guard evidence is missing'}
if ($HelpOverlay -and -not $result.helpOpen) {throw 'The help overlay was not open in the capture.'}
if ($PlanetId -and ($result.selectedPlanetId -ne $PlanetId -or $result.planetSurfaceMaterial -eq 'None')) {throw 'Planet capture did not show the requested planet surface.'}
if ($AssaultSaveDirectory -and (!$result.assaultLoaded -or !$result.assaultCeaseOnScreen -or
    $result.assaultTransportId -ne $AssaultTransportId -or $result.assaultLandingDeadline -le $result.assaultTick -or
    $result.assaultActiveEffects -lt 1)) {
    throw 'The recorded scene did not enter the saved live assault with the transport and its stop action selected.'
}
if ($Mode -in @('Intro','Title','Options','NewGame','Multiplayer','Confirm','Keyboard','Dropdown') -and -not $result.titlePresentation) {throw 'Front-end capture did not use the actual title camera'}
if ($Mode -notin @('Intro','Title','Options','NewGame','Multiplayer','Confirm','Keyboard','Dropdown') -and $result.physicalWorldVersion -ne 1) {throw 'Campaign capture did not use PhysicalWorld1'}
if ($Mode -in @('Save','Load','Multiplayer','Empire') -and $result.actualScreen -cne $Mode){throw 'The requested workspace was not actually visible'}
if ($Mode -ceq 'Confirm' -and (!$result.confirmVisible -or $result.keyboardVisible)){throw 'The campaign replacement confirmation was not visible'}
if ($Mode -ceq 'Keyboard' -and (!$result.keyboardVisible -or $result.confirmVisible)){throw 'The setup text-entry keyboard was not visible'}
if ($Mode -ceq 'Dropdown' -and !$result.dropdownOpen){throw 'The requested combo popup was not open'}
if ($Mode -ceq 'ShipyardBuild' -and !$result.yardBuildVisible){throw 'The build tab and its build order control were not visible'}
if ($Mode -ceq 'Outcome' -and (!$result.terminalVisualFixture -or !$result.outcomeVisible)){throw 'The outcome panel was not visible in its explicit terminal fixture'}
if ($Mode -ceq 'Outcome' -and $CampaignGoal -gt 0 -and $result.outcomeReason -ne 2){throw 'The outcome was not a campaign goal verdict'}
if ($Mode -ceq 'Galaxy' -and $GoalWarning -gt 0 -and (!$result.goalStripVisible -or $result.goalWarningLevel -ne $GoalWarning -or $result.goalTitle -notlike 'Partieziel*')){throw 'The campaign goal strip was not visible at the requested warning level'}
if ($Mode -ceq 'Galaxy' -and $GoalWarning -gt 0) {
    if ([string]::IsNullOrWhiteSpace($result.goalRivalStatus) -or $result.goalRivalStatus -notmatch '^(Rivale|Rival)') { throw 'The rival goal line was not recorded in the capture.' }
    $expectedRivalWarning = if ($CampaignGoal -in @(2,3)) { $GoalWarning } else { 0 }
    if ($result.goalRivalWarningLevel -ne $expectedRivalWarning) { throw "The rival goal warning level was $($result.goalRivalWarningLevel), expected $expectedRivalWarning." }
}
if ($DiplomacySteps) {
    # Derive the exact end state from the fixed diplomacy rules and the requested steps, so the
    # capture must show the real result of every command instead of any visible change.
    $expValue=20; $expLevel=0; $expDelta=0; $expReason=0
    $offerLevels=@{8009=1;8010=2;8011=3;8012=4}
    $thresholds=@{1=20;2=35;3=55;4=75}
    $acceptDelta=@{1=8;2=12;3=15;4=18}
    $acceptReason=@{1=1;2=2;3=3;4=4}
    $declineReason=@{1=5;2=6;3=7;4=8}
    foreach ($stepText in ($DiplomacySteps -split ',')) {
        $step=[int]$stepText
        if ($offerLevels.ContainsKey($step)) {
            $offered=$offerLevels[$step]
            if ($offered -ne $expLevel+1) {throw "Diplomacy step $step does not follow level $expLevel"}
            if ($expValue -ge $thresholds[$offered]) {
                $next=[Math]::Min(100,$expValue+$acceptDelta[$offered]); $expDelta=$next-$expValue; $expValue=$next; $expLevel=$offered; $expReason=$acceptReason[$offered]
            } else {
                $next=[Math]::Max(0,$expValue-4); $expDelta=$next-$expValue; $expValue=$next; $expReason=$declineReason[$offered]
            }
        } elseif ($step -eq 8021) {
            $next=[Math]::Min(100,$expValue+12); $expDelta=$next-$expValue; $expValue=$next; $expReason=9
        } elseif ($step -eq 8014) {
            $next=[Math]::Max(0,$expValue-30); $expDelta=$next-$expValue; $expValue=$next; $expLevel=0; $expReason=12
        } else {throw "Diplomacy step $step is not a fixture action"}
    }
    $signedDelta=if ($expDelta -gt 0) {"+$expDelta"} else {"$expDelta"}
    if (-not $result.diplomacyCardVisible -or $result.relationRival -ne 1 -or
        $result.relationLevel -ne $expLevel -or $result.relationValue -ne $expValue -or
        $result.relationDelta -ne $expDelta -or $result.relationReason -ne $expReason -or
        $result.diplomacyValueText -notlike "*$expValue / 100*" -or
        [string]::IsNullOrEmpty($result.diplomacyDeltaText) -or
        ($expDelta -ne 0 -and $result.diplomacyDeltaText -notlike "*$signedDelta*")) {
        throw "The diplomacy fixture did not show the expected relation (level $expLevel, value $expValue, delta $expDelta, reason $expReason)"
    }
}
if ($Mode -eq 'Salvage') {
    $expectedShips = if ($Mode -eq 'Salvage') { 1 } else { 2 }
    if ($result.navigationSystem -le 0 -or $result.navigationFuel -ne 0 -or $result.navigationShips -ne 1) {
        throw 'Capture did not include the actual fuel-free salvage voyage.'
    }
}
if ($Developed -and ($result.surfaceBuildings -lt 3 -or $result.orbitalBuildings -lt 1 -or $result.systemBuildings -lt 1)) {throw 'Capture did not show completed construction in all three scopes'}
if ($ReadoutSafeArea) {
    # Do not call this $frames: PowerShell variable names are case-insensitive and
    # that would overwrite the integer $Frames parameter.
    $readoutFrameBlocks=@($result.readoutFrames)
    if ($readoutFrameBlocks.Count -ne $Frames -or $readoutFrameBlocks.Count -lt 2) {
        throw 'The readout animation series did not record one evidence block per frame.'
    }
    $peakItems=@($readoutFrameBlocks[0].items)
    if ($peakItems.Count -lt 4) {throw 'The readout pop peak does not show the four fixture cases.'}
    foreach ($frame in $readoutFrameBlocks) {
        if (-not $frame.safeArea -or @($frame.items | Where-Object { -not $_.insideSafe }).Count) {
            throw 'A sampled readout glyph box escaped the inspector-safe viewport.'
        }
    }
    $killScale=@($peakItems | Where-Object {$_.kind -eq 'Kill'} | ForEach-Object {[double]$_.scale} | Measure-Object -Maximum).Maximum
    $criticalScale=@($peakItems | Where-Object {$_.kind -eq 'CriticalHit'} | ForEach-Object {[double]$_.scale} | Measure-Object -Maximum).Maximum
    $normalScale=@($peakItems | Where-Object {$_.kind -in @('LightHit','ShieldHit')} | ForEach-Object {[double]$_.scale} | Measure-Object -Maximum).Maximum
    if ($null -eq $killScale -or $null -eq $criticalScale -or $null -eq $normalScale -or
        $killScale -le $normalScale + 0.10 -or $criticalScale -le $normalScale) {
        throw 'The capture did not show a stronger kill/critical pop than ordinary hit copy.'
    }
    $fadeFrames=@($readoutFrameBlocks | Where-Object {
        @($_.items | Where-Object {$_.kind -in @('Kill','CriticalHit') -and [double]$_.alpha -lt 0.90}).Count
    })
    if ($fadeFrames.Count -lt 1) {throw 'The readout series never reached its fade phase.'}
}
if ($ReadoutAggregation) {
    $items=@($result.combatReadoutEvidence.items)
    $aggregate=@($items | Where-Object {$_.label -eq '65' -and [double]$_.hitPulse -gt 0.0 -and [double]$_.scale -gt 1.0})
    $critical=@($items | Where-Object {$_.kind -eq 'CriticalHit' -and $_.label -match '!$' -and $_.insideSafe})
    $kill=@($items | Where-Object {$_.label -eq 'ABSCHUSS' -and $_.kind -eq 'Kill' -and $_.insideSafe})
    if ($aggregate.Count -ne 1 -or $critical.Count -lt 1 -or $kill.Count -lt 1 -or
        @($items | Where-Object {-not $_.insideSafe}).Count) {
        throw 'The capture did not show one pulsed salvo total with separate critical and kill copy.'
    }
    $targetShipId=[int]$aggregate[0].targetShipId
    $expectedDamage=@($result.shots | Where-Object {$_.targetShipId -eq $targetShipId -and $_.hit} |
        ForEach-Object {[int]$_.shieldDamage + [int]$_.hullDamage} | Measure-Object -Sum).Sum
    if ($targetShipId -le 0 -or $expectedDamage -ne 65 -or [int]$aggregate[0].damage -ne $expectedDamage) {
        throw "The salvo total $($aggregate[0].label) does not match the live target hits ($expectedDamage)."
    }
    for ($i=0; $i -lt $items.Count; $i++) {
        for ($j=$i+1; $j -lt $items.Count; $j++) {
            $a=$items[$i]; $b=$items[$j]
            if ([double]$a.minX -lt [double]$b.maxX -and [double]$a.maxX -gt [double]$b.minX -and
                [double]$a.minY -lt [double]$b.maxY -and [double]$a.maxY -gt [double]$b.minY) {
                throw "Readout boxes overlap: $($a.label) / $($b.label)"
            }
        }
    }
}
if ($CameraTravel) {
    if (-not $result.valid -or -not $result.cameraTravelCapture -or
        $result.cameraTravelPhase -cne $CameraTravel -or -not $result.cameraTravelActive -or
        [double]$result.cameraTravelProgress -lt 0.20 -or [double]$result.cameraTravelProgress -gt 0.80 -or
        [double]$result.cameraTravelDistance -le 0 -or [double]$result.cameraTravelStartDistance -le 0 -or
        [double]$result.cameraTravelTargetDistance -le 0) {
        throw 'Camera-travel capture did not hold the actual mid-journey battle camera.'
    }
}
if ($DamageDirection) {
    if (-not $result.valid -or -not $result.damageDirectionCapture -or
        [int]$result.damageDirectionMarkers -lt 2 -or -not $result.actualBattleActive -or
        -not $result.actualBattleScreen -or -not $result.actualBattleCamera -or
        -not $result.actualBattleViewTarget -or -not $result.actualPaused -or
        [string]::IsNullOrWhiteSpace($result.combatCameraPosition)) {
        throw 'Direction capture did not hold two off-screen incoming markers over a real battle camera.'
    }
}
if ($ObserverProof) {
    if ($Executable -and (-not $result.shipping -or -not $result.requiresCookedData -or
        [IO.Path]::GetFullPath($result.executable) -ne [IO.Path]::GetFullPath($program))) {throw 'Observer capture did not run the requested cooked Shipping executable'}
    if (-not $result.valid -or -not $result.observerCapture -or -not $result.observerValid -or $result.observerFailure -ne '' -or
        -not $result.actualBattleActive -or -not $result.actualBattleScreen -or -not $result.actualBattleCamera -or
        -not $result.actualBattleViewTarget -or -not $result.actualPaused -or $result.observerEmpireId -le 0 -or
        -not $result.observerFrameAutomatic -or [double]$result.observerFrameDistance -le 0 -or
        -not $result.observerReturnFramingAutomatic -or $result.observerReturnTargetShipId -le 0 -or
        -not $result.observerReturnTargetHostile -or $result.observerReturnThreatShipIds -gt 3 -or
        [double]$result.observerReturnDistance -le 0) {
        throw 'Observer capture did not hold the observer lens and the restored adaptive player lens over a real battle.'
    }
    if (-not (Test-Path -LiteralPath ($Output+'-return.png'))) {throw 'The observer return frame was not written'}
}
if ($Mode -ceq 'Inspector') {
    if ($Executable -and (-not $result.shipping -or -not $result.requiresCookedData -or
        [IO.Path]::GetFullPath($result.executable) -ne [IO.Path]::GetFullPath($program))) {throw 'Inspector capture did not run the requested cooked Shipping executable'}
    if (-not $result.valid -or -not $result.inspectorCapture -or -not $result.inspectorValid -or
        $result.inspectorFailure -ne '' -or $result.actualScreen -cne 'Galaxy' -or
        [string]::IsNullOrWhiteSpace($result.inspectorNameA) -or [string]::IsNullOrWhiteSpace($result.inspectorNameB) -or
        $result.inspectorNameA -ceq $result.inspectorNameB -or
        # Titles carry the ship identity (class name plus callsign), so each title
        # must start with the class name of the ship it shows while staying distinct.
        -not $result.inspectorTitleA.StartsWith($result.inspectorNameA + ' ') -or
        -not $result.inspectorTitleB.StartsWith($result.inspectorNameB + ' ') -or
        -not $result.inspectorTitleAfterRefit.StartsWith($result.inspectorNameA + ' ') -or
        $result.inspectorTitleA -ceq $result.inspectorTitleB -or
        $result.inspectorTitleAfterRefit -ceq $result.inspectorTitleB -or
        [int]$result.inspectorSelectionShipId -le 0 -or [int]$result.inspectorSwitchShipId -le 0 -or
        [int]$result.inspectorSelectionShipId -eq [int]$result.inspectorSwitchShipId -or
        [int]$result.inspectorSwitchShipId -ne [int]$result.inspectorRefitShipId -or
        -not $result.inspectorInspectorVisible) {
        throw 'Inspector capture did not show the title switching from ship A to ship B and back to the refitted design A.'
    }
    foreach ($suffix in @('-b.png','-refit.png')) {
        if (-not (Test-Path -LiteralPath ($Output+$suffix))) {throw "Inspector evidence $suffix was not written"}
    }
}
if ($Mode -in @('Battle','Report') -and -not $CameraTravel -and -not $DamageDirection -and -not $ObserverProof) {
    if ($Executable -and (-not $result.shipping -or -not $result.requiresCookedData -or
        [IO.Path]::GetFullPath($result.executable) -ne [IO.Path]::GetFullPath($program))) {throw 'Combat capture did not run the requested cooked Shipping executable'}
    if ($result.combatScenario -ne 'Pax.Campaign.CombatFeedback.v1' -or -not $result.combatValid -or
        $result.combatFixture -ne 'new campaign, authority commands, exact simulation ticks' -or $result.combatFailure -ne '' -or
        $result.combatFeedbackVersion -ne 1 -or $result.domainFormatVersion -ne 16 -or $result.domainRulesVersion -ne 2 -or
        $result.combatTick -le 0 -or $result.combatPreparationTicks -le 0 -or $result.combatCommandsApplied -le 0 -or
        $result.combatBattleId -le 0 -or $result.actualSelectedBattleId -ne $result.combatBattleId -or
        -not $result.actualBattleScreen -or -not $result.actualPaused -or $result.combatWarmRenderedFrames -lt 60 -or
        $result.lastShotSequence -le $result.shotSequenceAtCameraWarm -or $result.recordedShots -le 0 -or
        $result.recordedShots -gt 512 -or @($result.shots).Count -ne $result.recordedShots -or
        $result.combatPeakEffects -le 0 -or $result.combatPeakEffects -gt 200 -or
        $result.combatStoredEffectInstances -le 0 -or $result.combatStoredEffectInstances -gt 200 -or
        $result.recordedHits+$result.recordedMisses+$result.recordedIntercepted -ne $result.recordedShots) {throw 'Combat capture new-campaign/recorded-shot/effect-budget contract failed'}
    foreach ($shot in @($result.shots)) {
        if ($shot.battleId -ne $result.combatBattleId -or $shot.sourceShipId -le 0 -or $shot.targetShipId -le 0 -or
            $shot.weaponModuleId -le 0 -or $shot.slotIndex -lt 0 -or $shot.salvoIndex -lt 0 -or
            $shot.sequence -le 0 -or $shot.fireTick -gt $result.combatTick -or $shot.shieldDamage -lt 0 -or $shot.hullDamage -lt 0 -or
            ((-not $shot.hit -or $shot.intercepted) -and ($shot.shieldDamage -ne 0 -or $shot.hullDamage -ne 0))) {throw 'Combat capture contains invalid actual shot data'}
    }
    if ($Mode -eq 'Battle' -and $CombatKill) {
        if (-not $result.combatKillFixture -or $result.combatKills -lt 1 -or $result.combatImpactBursts -lt 1 -or
            $result.combatExplosionBursts -lt 1 -or $result.combatPeakEffects -le 0 -or $result.combatPeakEffects -gt 200 -or
            -not $result.strategicMapHidden -or $result.selectedCombatShips -le 0 -or -not $result.actualBattleActive -or
            -not $result.actualBattleCamera -or -not $result.actualBattleViewTarget) {
            throw 'Kill capture did not show a real active battle with an observed destruction, a resolved impact burst and an explosion burst'
        }
        if ($Frames -gt 1) {
            if ([string]::IsNullOrWhiteSpace($result.combatKillBurstSystem) -or
                [string]::IsNullOrWhiteSpace($result.combatKillWeaponFamily) -or
                @($result.fxFrames).Count -ne $Frames -or $result.combatFrameCount -ne $Frames) {
                throw 'The burst frame series or the killing weapon family is missing from the capture evidence'
            }
            if ($BattleDistance -and [math]::Abs([double]$result.battleDistance - $BattleDistance) -gt 1.) {
                throw 'The capture did not use the requested battle camera distance'
            }
            for ($index=1; $index -lt $Frames; $index++) {
                if (-not (Test-Path -LiteralPath ($Output+"-frame$index.png"))) {throw "Burst frame $index was not written"}
            }
            $allSystems=@($result.fxFrames | ForEach-Object {@($_.systems)})
            if (@($allSystems | Where-Object {$_.scale -le 0 -or $_.worldRadiusCm -le 0}).Count -gt 0) {
                throw 'A burst frame reported an ineffective effect size'
            }
            $screen=@($allSystems | Where-Object {$_.screenHalfHeightFraction -gt 0} | ForEach-Object {[double]$_.screenHalfHeightFraction})
            if ($screen.Count -lt 1 -or ($screen | Measure-Object -Minimum).Minimum -lt 0.008 -or
                ($screen | Measure-Object -Maximum).Maximum -gt 1.6) {
                throw 'Burst screen footprint left the readable band for this camera distance'
            }
        }
    } elseif ($Mode -eq 'Battle' -and (-not $result.strategicMapHidden -or $result.selectedCombatShips -le 0 -or
        -not $result.actualBattleActive -or -not $result.actualBattleCamera -or -not $result.combatTacticSelected -or
        $result.combatTactic -cne $BattleTactic -or
        -not $result.actualBattleViewTarget -or $result.combatEffects -le 0 -or $result.combatEffects -gt 200)) {throw 'Battle capture did not show a real active battle camera with newly recorded shot effects'}
    if ($Mode -eq 'Battle') {
        $tacticTitles=@{Hold='HALTEN';Breakthrough='DURCHBRUCH';Shield='SCHIRM';KeepRange='DISTANZ'}
        $tacticColors=@{Hold='#ADBDDC';Breakthrough='#FF6B86';Shield='#39D5FF';KeepRange='#FFD166'}
        if ($result.combatTacticTitle -cne $tacticTitles[$BattleTactic] -or
            $result.combatTacticColor -cne $tacticColors[$BattleTactic] -or
            [string]::IsNullOrWhiteSpace($result.combatTacticDoctrine) -or
            [string]::IsNullOrWhiteSpace($result.combatTacticMeta)) {
            throw "The $BattleTactic doctrine card did not expose its title, detail, meta and expected color."
        }
    }
    if ($Mode -eq 'Report') {
        if ($result.actualBattleActive -or $result.actualBattleCamera -or $result.actualBattleViewTarget -or $result.strategicMapHidden -or
            -not $result.reportPresent -or [string]::IsNullOrWhiteSpace($result.reportSummary) -or
            $result.reportEndedTick -lt $result.reportStartedTick -or $result.reportEndedTick -le 0 -or
            $result.reportEndReason -lt 1 -or $result.reportEndReason -gt 5 -or
            @($result.reportSides).Count -lt 2 -or @($result.reportParticipants).Count -lt 2 -or
            (@($result.reportSides) | Measure-Object -Property shots -Sum).Sum -ne $result.recordedShots -or
            (@($result.reportParticipants) | Measure-Object -Property shots -Sum).Sum -ne $result.recordedShots -or
            @($result.reportParticipants | Where-Object {
                [int64]$_.shots -ne ([int64]$_.hits + [int64]$_.misses + [int64]$_.intercepted) -or
                [int64]$_.kills -lt 0 -or [int64]$_.criticalHits -gt [int64]$_.hits -or
                [int64]$_.shieldDamageDealt -lt 0 -or [int64]$_.hullDamageDealt -lt 0 -or [int64]$_.damageTaken -lt 0
            }).Count -gt 0) {throw 'Report capture did not show the real frozen per-ship report and its completed battle camera state'}
    }
}
if ($Mode -eq 'Intro') {
    if (-not $result.introImageCaptured -or -not $result.introAutomaticTransition -or
        $result.introElapsedAtLogoCapture -lt .8 -or $result.introElapsedAtLogoCapture -ge 2.2 -or
        $result.introElapsedAtAutomaticTitle -lt 3 -or $result.introElapsedAtAutomaticTitle -gt 3.5 -or
        -not (Test-Path -LiteralPath ($Output+'-intro.png'))) {
        throw 'The initial three-second studio screen or automatic title transition failed.'
    }
    if ($StudioWordmark) {
        if ($result.introTexture -or $result.introWordmark -cne 'SeBBos chaotiKKK Game Studio') {
            throw 'The public studio wordmark did not appear during startup.'
        }
    } elseif ($result.introWordmark -or $result.introTexture -ne '/Game/Pax/UserAssets/20261117/UI/T_ChaotiKKK_StudioLogo.T_ChaotiKKK_StudioLogo' -or        $result.introTextureSize[0] -ne 2560 -or $result.introTextureSize[1] -ne 1440) {
        throw 'The supplied local studio logo did not appear during startup.'
    }
}
$result
