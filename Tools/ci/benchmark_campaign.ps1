param(
    [Parameter(Mandatory=$true)][string]$Output,
    [ValidateRange(1,3)][int]$Runs = 3,
    [ValidateRange(1,3)][int]$StartRun = 1,
    [ValidateSet(30,60,3600)][int]$Seconds = 30,
    [switch]$ExpandedHome,
    [switch]$PhysicalHome,
    [switch]$CombatFeedback,
    [switch]$PlanetClose,
    [string]$ReferenceDirectory = '',
    [string]$Executable = '',
    [string]$Project = (Join-Path $PSScriptRoot '..\..\PaxAeterna.uproject')
)
$ErrorActionPreference = 'Stop'
. (Join-Path $PSScriptRoot 'Get-PaxUnrealProcesses.ps1')
. (Join-Path $PSScriptRoot 'Invoke-PaxBenchmarkProcess.ps1')
if($StartRun -gt $Runs){throw 'StartRun must not exceed the last run index (Runs).'}
if($PlanetClose -and ($PhysicalHome -or $ExpandedHome -or $CombatFeedback)){throw 'PlanetClose already selects its own campaign rules and scene.'}
if($ReferenceDirectory -and -not $PlanetClose){throw 'ReferenceDirectory applies only to the PlanetClose scenario.'}
if($ExpandedHome -and $PhysicalHome){throw 'ExpandedHome and PhysicalHome are separate scenarios; choose exactly one.'}
if($CombatFeedback -and -not $PhysicalHome){throw 'CombatFeedback requires the separate PhysicalHome.v2 scenario (-PhysicalHome).'}
$Editor = 'C:\Program Files\Epic Games\UE_5.8\Engine\Binaries\Win64\UnrealEditor-Cmd.exe'
$Output=[IO.Path]::GetFullPath($Output)
for ($run=$StartRun; $run -le $Runs; $run++) {
    $active = @(Get-PaxUnrealProcesses)
    if ($active.Count) { throw 'Another editor/build/Blender process is active.' }
    $launchInput = if ($Executable) { $Executable } else { $Project }
    $launchInput = (Resolve-Path -LiteralPath $launchInput).Path
    New-Item -ItemType Directory -Path $Output -Force | Out-Null
    $stem = Join-Path $Output "run-$run"
    if (Test-Path -LiteralPath "$stem.json") { throw 'Result exists; choose a new output directory.' }
    $launchArgs=@($launchInput,'/Game/Pax/Maps/Galaxy','-game')
    if($Executable){$Editor=$launchInput;$launchArgs=@('/Game/Pax/Maps/Galaxy')}
    elseif($PlanetClose){$launchArgs+='-AssetGatherAll=false'}
    $probe=if($PhysicalHome -or $PlanetClose){'-PaxCampaignPhysicalHome'}elseif($ExpandedHome){'-PaxCampaignResearchHome'}else{'-PaxCampaignBenchmark'}
    $scenario=if($PlanetClose){'Pax.Campaign.PlanetClose.v1'}elseif($PhysicalHome -and $CombatFeedback){'Pax.Campaign.PhysicalHome.v2'}elseif($PhysicalHome){'Pax.Campaign.PhysicalHome.v1'}elseif($ExpandedHome){'Pax.Campaign.ResearchHome.v1'}else{'Pax.Campaign.System64.v2'}
    $ships=if($ExpandedHome -or $PhysicalHome -or $PlanetClose){4}else{64};$focused=if($ExpandedHome -or $PhysicalHome -or $PlanetClose){2}else{32}
    $launchArgs+=@('-culture=en','-RenderOffscreen','-windowed','-ResX=1920','-ResY=1080','-ForceRes','-unattended','-nosplash','-nosound','-nop4','-NoLiveCoding',$probe,'-PaxCampaignBenchmarkWarmup=10',"-PaxCampaignBenchmarkSeconds=$Seconds","-PaxCampaignBenchmarkOutput=$stem","-abslog=$stem.log",'-ExecCmds=t.IdleWhenNotForeground 0')
    if($CombatFeedback){$launchArgs+='-PaxCampaignCombatFeedback'}
    if($PlanetClose){$launchArgs+=@('-PaxCampaignPlanetClose',"-UserDir=$stem-user")}
    $nativeExitCode = Invoke-PaxBenchmarkProcess -Executable $Editor -Arguments $launchArgs -RunnerLog "$stem.PSScriptRunner.log" -CallerScript $PSCommandPath
    if ($nativeExitCode -ne 0) { throw "Campaign benchmark exited $nativeExitCode; inspect $stem.PSScriptRunner.log and any engine log $stem.log" }
    if (-not (Test-Path -LiteralPath "$stem.json")) { throw 'Campaign benchmark result is missing.' }
    $result = Get-Content -LiteralPath "$stem.json" -Raw | ConvertFrom-Json
    if (-not $result.valid -or $result.scenario -ne $scenario -or $result.liveShips -ne $ships -or $result.focusedSystemShips -ne $focused -or $result.shipVisualAssemblies -ne $ships -or $result.samples -lt 10 -or $result.gpuValidSamples -lt 1 -or $result.measuredSeconds -lt $Seconds - 0.5) { throw 'Campaign benchmark evidence contract failed.' }
    if ($ExpandedHome -or $PhysicalHome) {
        $holo=$result.hologram
        $counts=@($holo.gridLines,$holo.asteroids,$holo.planetPins,$holo.shipPins,$holo.gasRings)
        $badType=@($counts | Where-Object {$_ -isnot [int] -and $_ -isnot [long]}).Count -gt 0
        $planetPins=if($PhysicalHome){6}else{3};$gasRings=if($PhysicalHome){2}else{1}
        if ($result.cameraPitch -ne -35 -or -not $holo -or $badType -or $counts.Count -ne 5 -or $holo.gridLines -lt 50 -or $holo.gridLines -gt 180 -or $holo.asteroids -ne 72 -or $holo.planetPins -ne $planetPins -or $holo.shipPins -ne 2 -or $holo.gasRings -ne $gasRings) {
            throw 'Expanded home hologram/camera evidence contract failed.'
        }
    }
    if($PhysicalHome){
        $expectedFormat=if($CombatFeedback){5}else{4}
        if($result.domainFormatVersion -ne $expectedFormat -or $result.domainRulesVersion -ne 2 -or $result.physicalWorldVersion -ne 1 -or $result.physicalWorldHash -notmatch '^[0-9a-f]{64}$' -or $result.homePlanetCount -ne 6 -or (@($result.homePlanetIds) -join ',') -ne '11,12,13,14,15,16' -or $result.homeColonyId -ne 12 -or $result.projectionMode -ne 'PhysicalScale' -or $result.viewContext -ne 'System' -or $result.worldUnitsPerAU -ne 100000 -or $result.visibleOwnShips -ne 2 -or $result.visibleForeignShips -ne 0 -or $result.astronomicalDaysPerSimSecondMillionths -ne 10000 -or $result.cameraDistanceCm -le 150000 -or [Math]::Abs($result.cameraDistanceCm-$result.cameraFramingReferenceCm) -gt 1 -or $result.cameraMaximumDistanceCm -lt $result.cameraDistanceCm){throw 'PhysicalHome world/projection/camera evidence contract failed.'}
        if($CombatFeedback){
            if($result.combatFeedbackVersion -ne 1 -or $result.combatPerformanceEvidence -ne $false -or $result.actualCombatShots -ne 0 -or
                $result.comparisonScope -ne 'peaceful PhysicalWorld1 home orbit with CombatFeedback1; no active-combat performance claim') {throw 'PhysicalHome.v2 peaceful Feedback1 evidence contract failed.'}
            if($Executable -and (-not $result.shipping -or -not $result.requiresCookedData -or
                [IO.Path]::GetFullPath($result.executable) -ne [IO.Path]::GetFullPath($Editor))) {throw 'PhysicalHome.v2 did not run the requested cooked Shipping executable.'}
        }
    }
    if($PlanetClose){
        if($result.domainFormatVersion -ne 6 -or $result.domainRulesVersion -ne 2 -or $result.combatFeedbackVersion -ne 1 -or
            $result.researchPacingVersion -ne 1 -or $result.inspectedPlanetId -ne 12 -or $result.homeColonyId -ne 12 -or
            $result.projectionMode -ne 'TacticalOverview' -or $result.viewContext -ne 'Planet' -or -not $result.cameraTracksOrbit -or
            $result.cameraPitch -ne -35 -or $result.cameraYaw -ne 0 -or $result.cameraDistanceCm -le 20 -or
            $result.cameraDistanceCm -ge $result.cameraFramingReferenceCm * 0.25 -or $result.warmupActualSeconds -lt 10 -or
            $result.profile.viewportWidth -ne 1920 -or $result.profile.viewportHeight -ne 1080 -or
            -not (Test-Path -LiteralPath "$stem.png") -or -not (Test-Path -LiteralPath "$stem.csv")){
            throw 'PlanetClose campaign, camera, or timing evidence contract failed.'
        }
        if($ReferenceDirectory){
            $reference = Get-Content -LiteralPath (Join-Path $ReferenceDirectory "run-$run.json") -Raw | ConvertFrom-Json
            $criteria = @('scenario','profile','buildConfiguration','requiresCookedData','seed','physicalWorldHash','catalogHash','domainFormatVersion','domainRulesVersion',
                'fixtureStateHash','fixtureTick','inspectedPlanetId','projectionMode','viewContext','cameraFocus','cameraLocation',
                'cameraYaw','cameraPitch','cameraDistanceCm','cameraFovDegrees','cameraTracksOrbit','requestedMeasureSeconds','warmupSeconds')
            foreach($property in $criteria){
                if($null -eq $reference.$property -or
                    (ConvertTo-Json -InputObject $reference.$property -Depth 8 -Compress) -cne (ConvertTo-Json -InputObject $result.$property -Depth 8 -Compress)){
                    throw "PlanetClose result cannot be compared with reference run $run. Mismatch: $property."
                }
            }
            if(-not $reference.valid -or $reference.samples -lt 10 -or $reference.gpuValidSamples -lt 1 -or
                $reference.measuredSeconds -lt $Seconds - 0.5 -or $reference.frameP95Ms -le 0){throw 'PlanetClose reference has invalid samples.'}
            [pscustomobject]@{scenario=$scenario;run=$run;referenceFrameP95Ms=$reference.frameP95Ms;frameP95Ms=$result.frameP95Ms;
                frameP95ChangePercent=[Math]::Round(100*($result.frameP95Ms/$reference.frameP95Ms-1),2)}
        }
    }
    $result | Select-Object scenario,liveShips,focusedSystemShips,samples,measuredSeconds,frameP95Ms,gameP95Ms,gpuP95Ms,meanFps
}
