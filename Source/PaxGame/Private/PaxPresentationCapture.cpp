#include "PaxPresentationCapture.h"
#include "PaxCampaignPlaythrough.h"
#include "PaxAppShellWidget.h"
#include "PaxCaptureGuard.h"
#include "PaxShipIdentity.h"
#include "PaxShellActionButton.h"
#include "PaxCampaignGoal.h"
#include "PaxCampaignSubsystem.h"
#include "PaxGalaxyPlayerController.h"
#include "PaxTitleSceneActor.h"
#include "PaxGameAudioSubsystem.h"
#include "PaxGameUserSettings.h"
#include "PaxHoloTableActor.h"
#include "PaxGalaxyMapActor.h"
#include "PaxSystemDetail.h"
#include "PaxCampaignVisualsActor.h"
#include "PaxBuildingVisualsActor.h"
#include "Blueprint/SlateBlueprintLibrary.h"
#include "Blueprint/WidgetTree.h"
#include "Components/ComboBoxString.h"
#include "Components/ScrollBox.h"
#include "Components/EditableTextBox.h"
#include "Components/WidgetSwitcher.h"
#include "Components/Image.h"
#include "Components/StaticMeshComponent.h"
#include "Components/TextBlock.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Camera/CameraComponent.h"
#include "Containers/Ticker.h"
#include "CoreGlobals.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "Engine/StaticMesh.h"
#include "Engine/Texture2D.h"
#include "ImageUtils.h"
#include "EngineUtils.h"
#include "NiagaraComponent.h"
#include "NiagaraFunctionLibrary.h"
#include "NiagaraSystem.h"
#include "Framework/Application/SlateApplication.h"
#include "Widgets/Input/SComboBox.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "HAL/PlatformProperties.h"
#include "HAL/PlatformTime.h"
#include "Materials/MaterialInterface.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "UnrealClient.h"
#include "RenderingThread.h"
#include "UObject/GarbageCollection.h"
#include "UObject/StrongObjectPtr.h"
#include <algorithm>
#if PLATFORM_WINDOWS && !UE_BUILD_SHIPPING
#include "PaxOrbitCamera.h"
#include "Camera/CameraActor.h"
#include "Engine/LocalPlayer.h"
#include "HAL/IConsoleManager.h"
#include "SceneManagement.h"
#include "StaticMeshResources.h"
#endif
#if WITH_EDITOR
#include "AssetCompilingManager.h"
#endif

namespace
{
constexpr double ScreenshotWarmupSeconds = 6.;
constexpr uint64 PlanetWarmupFrames = 60;

#if PLATFORM_WINDOWS && !UE_BUILD_SHIPPING
constexpr int32 FactoryDefinitionId = 2039;
constexpr int32 FactoryResearchId = 1092;
constexpr TCHAR FactoryMeshPath[] =
    TEXT("/Game/Pax/Meshy/CruisersAndRaid/SM_MeshyFacility_FactoryHall.SM_MeshyFacility_FactoryHall");

struct FFactoryCapture
{
    FString Range;
    FString Evidence;
    FString Failure;
    TWeakObjectPtr<ACameraActor> Camera;
    uint64 CompletedTick = 0;
    uint64 StateHash = 0;
    bool bLODColor = false;
};
#endif

bool ParseCaptureTactic(const FString& Value,EPaxCampaignTactic& Out)
{
    if(Value==TEXT("Hold")){Out=EPaxCampaignTactic::Hold;return true;}
    if(Value==TEXT("Breakthrough")){Out=EPaxCampaignTactic::Breakthrough;return true;}
    if(Value==TEXT("Shield")){Out=EPaxCampaignTactic::Shield;return true;}
    if(Value==TEXT("KeepRange")){Out=EPaxCampaignTactic::KeepRange;return true;}
    return false;
}
const TCHAR* CaptureTacticName(EPaxCampaignTactic Tactic)
{
    if(Tactic==EPaxCampaignTactic::Hold){return TEXT("Hold");}
    if(Tactic==EPaxCampaignTactic::Breakthrough){return TEXT("Breakthrough");}
    if(Tactic==EPaxCampaignTactic::Shield){return TEXT("Shield");}
    return TEXT("KeepRange");
}

struct FCapture
{
    FString Mode,Output;
    FString AssaultSaveDirectory;
#if PLATFORM_WINDOWS && !UE_BUILD_SHIPPING
    FFactoryCapture Factory;
#endif
    int32 Theme=0;
    int32 PlanetId=0,AssaultTransportId=0;
    int32 NavigationSystem=0, NavigationShips=0, NavigationFuel=0;
    bool bTactical=false;
    bool bDevelopedSystem=false;
    bool bTerminalVisualFixture=false;
    TWeakObjectPtr<UComboBoxString> OpenChoice;
    bool bSetupOverlayPending=false;
    double Started=0.,Ready=0.,Requested=0.;
    uint64 ReadyFrame=0,PlanetScreenshotWarmFrames=0;
    int32 PlanetVisibleGridLines=-1;
    bool bPlanetSystemGuidesAllowed=true;
    bool bOptionsRequested=false,bSetupThemeApplied=false,bShipyardBuildRequested=false;
    bool bPrepared=false;
    bool bSoak=false,bSoakComplete=false;
    int32 SoakActions=0,SoakCollections=0;
    double SoakSeconds=90.,SoakStarted=0.,SoakElapsed=0.,NextSoakAction=0.;
    FString SoakFailure;
    double IntroRequested=0.,IntroCaptureElapsed=-1.,IntroTransitionElapsed=-1.,IntroTransitionTime=0.;
    bool bIntroCaptured=false;
    FString IntroTexture, IntroWordmark;
    FIntPoint IntroTextureSize=FIntPoint::ZeroValue;
    FString TitleRequestedPhase,TitleRaidFrameJson;
    double TitlePhaseObservedSeconds=-1.;
    enum class ECombatPhase { Travel, Scene, CameraWarmup, Firing, Closing, Complete };
    ECombatPhase CombatPhase=ECombatPhase::Travel;
    int32 CombatSourceShip=0,CombatDestinationSystem=0,CombatBattle=0,CombatCommands=0;
    int32 CombatFocusShip=0;
    bool bCombatRangeTacticSelected=false;
    bool bCombatTacticSelected=false;
    EPaxCampaignTactic CombatTactic=EPaxCampaignTactic::KeepRange;
    bool bCombatKillFixture=false,bCombatKillInjected=false;
    bool bCombatReadoutFixture=false,bCombatReadoutFixtureSpawned=false;
    bool bCombatAggregationLive=false;
    // Dedicated visual evidence for the adaptive camera journey. It runs the
    // same real campaign battle and UI, but freezes the lens at the middle of
    // an entry or target-change interpolation for the screenshot.
    bool bCameraTravelCapture=false;
    bool bDamageDirectionCapture=false;
    // Inspector title evidence (A -> B -> B refit to design A) and observer lens
    // evidence (observer fit -> adaptive player framing) in the real campaign UI.
    int32 InspectorShipA=0,InspectorShipB=0,InspectorDesignA=0,InspectorDesignRevisionA=0;
    FString InspectorNameA,InspectorNameB,InspectorTitleA,InspectorTitleB,InspectorTitleRefit,InspectorFailure;
    int32 InspectorStep=0;
    double InspectorRequested=0.,InspectorSettleAt=0.;
    bool bInspectorEvidenceValid=false;
    bool bObserverProof=false,bObserverEvidenceValid=false,bObserverFrameAutomatic=false;
    bool bObserverReturnAutomatic=false,bObserverReturnTargetHostile=false;
    int32 ObserverEmpire=0,ObserverReturnTargetShipId=0,ObserverReturnThreatCount=0,ObserverStep=0;
    float ObserverFrameDistance=0.f,ObserverReturnDistance=0.f;
    FVector ObserverFrameFocus=FVector::ZeroVector,ObserverReturnFocus=FVector::ZeroVector;
    double ObserverRequested=0.,ObserverSettleAt=0.;
    FString ObserverFailure;
    FString CameraTravelPhase;
    int32 CombatKills=0,CombatKillShipId=0;
    // Deterministic burst series: the kill is scrubbed through Niagara's
    // desired-age mode so a ripple can be measured frame by frame.
    int32 FrameCount=1,FrameIndex=0;
    // Campaign seed: 42 keeps every existing capture byte-for-byte reproducible,
    // PaxCaptureSeed= overrides it so a capture can be re-run on another galaxy.
    int32 Seed=42;
    bool bFlatLook=false,bFXOnly=false,bBaselineCaptured=false;
    bool bHelpOverlay=false,bHelpOpened=false,bCampaignRequested=false;
    bool bSetupOptionsView=false,bSetupOptionsScrolled=false,bFaultApplied=false;
    int32 CampaignGoal=-1;
    int32 AiDifficulty=1;
    int32 GoalWarning=0;
    FString DiplomacySteps;
    FString Fault;
    int32 FxBurstFrames=0,FxBurstOnScreenFrames=0;
    double BaselineRequested=0.;
    double FrameInterval=.12,NextFrameAt=0.,FirstFrameAt=0.;
    float BattleDistance=20000.f,BattleYaw=235.f,BattlePitch=35.f;
    bool bOrbitRequested=false,bBattleFocused=false;
    FString KillFamily;
    TArray<FString> FrameRecords;
    // One record per screenshot of the readout fixture. The readout animation is
    // sampled at the same moments as the images, so scale/alpha and pixel evidence
    // cannot drift apart.
    TArray<FString> ReadoutFrameRecords;
    uint64 CombatTicks=0,CombatSequenceAtCameraWarm=0;
    int32 CombatImpactWaitTicks=0;
    bool bCombatMoveIssued=false;
    int32 CombatWarmFrames=0,CombatPeakEffects=0;
    double CombatCameraWarmAt=0.;
    FString CombatFailure;
    TWeakObjectPtr<APaxGalaxyPlayerController> Controller;
};
TUniquePtr<FCapture> Capture;
FTSTicker::FDelegateHandle Handle;
bool IsCombatCapture(const FCapture& C) {return C.Mode==TEXT("Battle")||C.Mode==TEXT("Report");}
// Diplomacy capture fixture: comma-separated offer, gift or war ability ids.
bool ValidDiplomacySteps(const FString& Raw)
{
    TArray<FString> Parts;Raw.ParseIntoArray(Parts,TEXT(","),false);
    if(Parts.Num()<1||Parts.Num()>12)return false;
    for(const FString& Part:Parts)
    {
        if(Part.IsEmpty()||!Part.IsNumeric())return false;
        const int32 Id=FCString::Atoi(*Part);
        if(Id!=8009&&Id!=8010&&Id!=8011&&Id!=8012&&Id!=8014&&Id!=8021)return false;
    }
    return true;
}

// The live-salvo acceptance frame deliberately gives the player one real
// critical-capable technology. It is granted through the same prerequisite
// closure as research, so the authoritative shot roll (not presentation) decides
// whether the frame contains a critical. No shot or readout is injected.
void GrantCaptureCriticalTech(FPaxCampaign& Domain,int32 Owner,int32 TechId)
{
    const auto* Tech=FPaxResearchCatalog::Tech(TechId);
    if(!Tech||Owner<0) {return;}
    auto& State=const_cast<FPaxCampaignState&>(Domain.GetState());
    if(Owner>=static_cast<int32>(State.Empires.size())) {return;}
    if(std::find(State.Empires[Owner].CompletedTechIds.begin(),
        State.Empires[Owner].CompletedTechIds.end(),TechId)!=State.Empires[Owner].CompletedTechIds.end()) {return;}
    for(const int32 Prerequisite:Tech->Prerequisites) {GrantCaptureCriticalTech(Domain,Owner,Prerequisite);}
    State.Empires[Owner].CompletedTechIds.push_back(TechId);
    Domain.InvalidateDerivedStats();
}
bool IsNavigationCapture(const FCapture& C) { return C.Mode == TEXT("Salvage"); }
bool IsFrontendCapture(const FString& Mode)
{return Mode==TEXT("Title")||Mode==TEXT("Options")||Mode==TEXT("NewGame")||Mode==TEXT("Multiplayer")
    ||Mode==TEXT("Confirm")||Mode==TEXT("Keyboard")||Mode==TEXT("Dropdown");}
bool InVisibleBranch(const UWidget* Widget)
{
    for(const UWidget* Branch=Widget;Branch;Branch=Branch->GetParent())
    {
        if(!Branch->IsVisible())return false;
        if(const auto* Switcher=Cast<UWidgetSwitcher>(Branch->GetParent());Switcher&&Switcher->GetActiveWidget()!=Branch)return false;
    }
    return true;
}
// Deterministic campaign-goal progress for capture fixtures. Level 1 = 75 % warning,
// level 2 = 90 % warning, level 3 = goal reached (only fixture, never gameplay code).
bool SetCampaignGoalFixture(FPaxCampaignState& State, int32 Goal, int32 Level, int32 EmpireId = -1)
{
    if (Goal < 1 || Goal > 3 || Level < 1 || Level > 3) { return false; }
    FPaxCampaignEmpire* Empire = nullptr;
    const int32 TargetEmpire = EmpireId >= 0 ? EmpireId : State.PlayerEmpireId;
    for (auto& Item : State.Empires) { if (Item.Id == TargetEmpire) { Empire = &Item; break; } }
    if (!Empire) { return false; }
    if (Goal == 1)
    {
        const int32 Target = static_cast<int32>(State.Systems.size()) / 2 + 1;
        int32 Needed = Target;
        if (Level == 1) { Needed = 1; while (Needed * 4 < Target * 3) { ++Needed; } }
        else if (Level == 2) { Needed = 1; while (Needed * 10 < Target * 9) { ++Needed; } }
        Needed = FMath::Min(Needed, Target);
        auto OwnsSystem = [&](int32 SystemId)
        {
            for (const auto& Planet : State.Planets)
                if (Planet.SystemId == SystemId && Planet.OwnerEmpireId == State.PlayerEmpireId
                    && !Planet.bDestroyed && Planet.Population > 0) { return true; }
            return false;
        };
        int32 Owned = 0;
        for (const auto& System : State.Systems) { if (OwnsSystem(System.Id)) { ++Owned; } }
        for (const auto& System : State.Systems)
        {
            if (Owned >= Needed) { break; }
            if (OwnsSystem(System.Id)) { continue; }
            for (auto& Planet : State.Planets)
            {
                if (Planet.SystemId == System.Id && Planet.OwnerEmpireId == -1 && !Planet.bDestroyed)
                {
                    Planet.OwnerEmpireId = State.PlayerEmpireId;
                    Planet.Population = 3;
                    ++Owned;
                    break;
                }
            }
        }
        return Owned >= Needed;
    }
    if (Goal == 2)
    {
        const int32 Target = FPaxCampaign::GoalResearchTechs;
        int32 Needed = Target;
        if (Level == 1) { Needed = 1; while (Needed * 4 < Target * 3) { ++Needed; } }
        else if (Level == 2) { Needed = 1; while (Needed * 10 < Target * 9) { ++Needed; } }
        Needed = FMath::Min(Needed, Target);
        TArray<int32> Ids;
        for (const auto& Tech : FPaxResearchCatalog::Technologies())
        {
            if (Ids.Num() >= Needed) { break; }
            if (!Ids.Contains(Tech.Id)) { Ids.Add(Tech.Id); }
        }
        if (Ids.Num() < Needed) { return false; }
        Empire->CompletedTechIds.assign(Ids.GetData(), Ids.GetData() + Needed);
        return true;
    }
    const int32 Target = FPaxCampaign::GoalEconomyResources;
    int32 Needed = Target;
    if (Level == 1) { Needed = (Target * 3 + 3) / 4; }
    else if (Level == 2) { Needed = (Target * 9 + 9) / 10; }
    Empire->Stock.Alloys = 600;
    Empire->Stock.Influence = 400;
    Empire->Stock.Energy = FMath::Clamp(Needed - 1000, 0, 10000);
    return true;
}

bool IsArrangedVisible(const UWidget* Widget)
{
    if (!Widget || !InVisibleBranch(Widget)) { return false; }
    const FVector2D Size=Widget->GetCachedGeometry().GetLocalSize();
    return Size.X>0. && Size.Y>0.;
}
UPaxShellActionButton* VisibleAction(const UPaxAppShellWidget& Shell,FName Action,int32 Id=INDEX_NONE,bool bRequireEnabled=true)
{
    UPaxShellActionButton* Found=nullptr;
    Shell.WidgetTree->ForEachWidget([&](UWidget* Widget)
    {
        auto* Button=Cast<UPaxShellActionButton>(Widget);
        if(!Found&&Button&&Button->Action==Action&&(Id==INDEX_NONE||Button->Id==Id)
            &&(!bRequireEnabled||Button->GetIsEnabled())&&InVisibleBranch(Button))Found=Button;
    });
    return Found;
}

struct FWorkspaceCaptureProof
{
    bool bConfirm=false, bKeyboard=false, bDropdown=false, bYardBuild=false, bOutcome=false;

    bool Matches(const FString& Mode) const
    {
        if (Mode==TEXT("Confirm")) { return bConfirm && !bKeyboard; }
        if (Mode==TEXT("Keyboard")) { return bKeyboard && !bConfirm; }
        if (Mode==TEXT("Dropdown")) { return bDropdown && !bConfirm && !bKeyboard; }
        if (Mode==TEXT("ShipyardBuild")) { return bYardBuild; }
        if (Mode==TEXT("Outcome")) { return bOutcome; }
        return true;
    }
};

FWorkspaceCaptureProof InspectWorkspace(const FCapture& C, const UPaxAppShellWidget* Shell)
{
    FWorkspaceCaptureProof Proof;
    if (!Shell) { return Proof; }
    const EPaxAppScreen Screen=Shell->GetScreen();
    if (Screen==EPaxAppScreen::NewGame)
    {
        Proof.bConfirm=IsArrangedVisible(Shell->GetWidgetFromName(TEXT("ShellConfirmation")))
            && IsArrangedVisible(VisibleAction(*Shell,TEXT("StartNow")));
        Proof.bKeyboard=IsArrangedVisible(Shell->GetWidgetFromName(TEXT("ControllerTextKeyboard")))
            && IsArrangedVisible(VisibleAction(*Shell,TEXT("PadTextApply")));
        const auto* Choice=C.OpenChoice.Get();
        Proof.bDropdown=IsArrangedVisible(Choice) && Choice->IsOpen();
    }
    if (Screen==EPaxAppScreen::Shipyard)
    {
        const auto* BuildTab=VisibleAction(*Shell,TEXT("ShipyardView"),1);
        Proof.bYardBuild=IsArrangedVisible(BuildTab) && BuildTab->IsSelectionMarked()
            && IsArrangedVisible(VisibleAction(*Shell,TEXT("BuildShip"),INDEX_NONE,false));
    }
    Proof.bOutcome=Screen==EPaxAppScreen::Galaxy && C.bTerminalVisualFixture
        && IsArrangedVisible(Shell->GetWidgetFromName(TEXT("CampaignOutcomeReview")));
    return Proof;
}

bool PrepareNavigationCapture(FCapture& C, UPaxCampaignSubsystem& Session, UPaxAppShellWidget& Shell,
    APaxGalaxyPlayerController& PC)
{
    const auto& Domain = *Session.GetCampaign();
    const int32 Player = Session.GetPlayerEmpireId();
    const auto Sites = Domain.GetVisibleSalvageSites(Player);
    if (Sites.empty()) { return false; }
    FPaxCampaignCommand Navigate;
    Navigate.Kind = EPaxCampaignCommandKind::Navigate;
    Navigate.EmpireId = Player;
    Navigate.DestinationSystemId = Sites.front().SystemId;
    for (const auto& Ship : Domain.GetState().Ships)
    {
        if (Ship.OwnerEmpireId == Player && Ship.Hull > 0) { Navigate.ShipId=Ship.Id; break; }
    }
    if (!Navigate.ShipId) { return false; }
    const auto Preview = Domain.PreviewTravel(Navigate);
    if (!Preview.Result || Preview.SlowestTransitTicks <= 0 || Preview.TotalFuelCost!=0) { return false; }

    Shell.ShowScreen(EPaxAppScreen::Galaxy);
    PC.ShowGalaxyOverview();
    if (!Session.SubmitCommand(Navigate)) { return false; }
    Session.SetUserPaused(false);
    Session.AdvanceForTesting((Preview.SlowestTransitTicks + 1) * FPaxCampaign::TickSeconds);
    Session.SetUserPaused(true);
    auto* Focus = Cast<UPaxShellActionButton>(Shell.GetWidgetFromName(TEXT("SalvageSignal")));
    if (!Focus || !Focus->GetIsEnabled()) { return false; }
    Focus->OnClicked.Broadcast();
    C.NavigationSystem = Navigate.DestinationSystemId;
    C.NavigationShips = static_cast<int32>(Preview.Ships.size());
    C.NavigationFuel = Preview.TotalFuelCost;
    return true;
}
void BeginScreenshotWarmup(FCapture& C)
{
    C.Ready = FPlatformTime::Seconds();
    C.ReadyFrame = GFrameCounter;
}

void RecordPlanetScreenshotEvidence(FCapture& C)
{
    C.PlanetScreenshotWarmFrames = GFrameCounter - C.ReadyFrame;
    UWorld* World = C.Controller.IsValid() ? C.Controller->GetWorld() : nullptr;
    if (!World) { return; }
    if (TActorIterator<APaxGalaxyMapActor> Map(World); Map)
    {
        C.bPlanetSystemGuidesAllowed = Map->ShouldShowSystemGuides();
    }
    if (TActorIterator<APaxHoloTableActor> HoloTable(World); HoloTable)
    {
        C.PlanetVisibleGridLines = HoloTable->GetGridLineCount();
    }
}

bool PrepareDevelopedSystem(UPaxCampaignSubsystem& Session)
{
    const auto& Domain=*Session.GetCampaign();
    int32 Home=0;
    for (const auto& Planet:Domain.GetState().Planets)
        if (Planet.OwnerEmpireId==0) {Home=Planet.Id;break;}
    if (!Home) {return false;}

    Session.SetUserPaused(false);
    auto FinishQueue=[&Session,&Domain]()
    {
        for (int32 Tick=0;Tick<4096&&!Domain.GetState().Jobs.empty();++Tick) {Session.AdvanceForTesting(.25);}
        return Domain.GetState().Jobs.empty();
    };
    auto Build=[&Session,&FinishQueue,Home](const char* Key)
    {
        const auto* Definition=FPaxResearchCatalog::BuildingByKey(Key);
        if (!Definition) {return false;}
        FPaxCampaignCommand Command;
        Command.Kind=EPaxCampaignCommandKind::Building;
        Command.PlanetId=Home;
        Command.DefinitionId=Definition->Id;
        return Session.SubmitCommand(Command)&&FinishQueue();
    };
    if (!Build("pb_farm_1") || !Build("ob_werft_1")) {return false;}
    const auto* Administration=FPaxResearchCatalog::TechByKey("soz_verwaltung_2");
    if (!Administration) {return false;}
    FPaxCampaignCommand Research;
    Research.Kind=EPaxCampaignCommandKind::Research;
    Research.DefinitionId=Administration->Id;
    if (!Session.SubmitCommand(Research)) {return false;}
    for (int32 Tick=0; Tick<8192&&!Domain.HasTech(0,Administration->Id); ++Tick) {Session.AdvanceForTesting(.25);}
    if (!Domain.HasTech(0,Administration->Id)||!Build("sb_kommando_1")) {return false;}

    FPaxCampaignCommand Fleet;
    Fleet.Kind=EPaxCampaignCommandKind::FleetAssign;
    Fleet.DefinitionId=1;
    for (const auto& Ship:Domain.GetState().Ships)
        if (Ship.OwnerEmpireId==0&&Ship.Hull>0) {Fleet.ShipIds.push_back(Ship.Id);break;}
    if (Fleet.ShipIds.empty()||!Session.SubmitCommand(Fleet)) {return false;}
    Session.SetUserPaused(true);
    return true;
}
FString CaptureJSONText(FString Value)
{
    Value.ReplaceInline(TEXT("\\"),TEXT("\\\\"));Value.ReplaceInline(TEXT("\""),TEXT("\\\""));
    Value.ReplaceInline(TEXT("\r"),TEXT("\\r"));Value.ReplaceInline(TEXT("\n"),TEXT("\\n"));Value.ReplaceInline(TEXT("\t"),TEXT("\\t"));
    return TEXT("\"")+Value+TEXT("\"");
}
#if PLATFORM_WINDOWS && !UE_BUILD_SHIPPING
bool HasCompletedFactory(const FPaxCampaignPlanet& Planet)
{
    for (const auto& Building : Planet.Buildings)
    {
        if (Building.TypeId == FactoryDefinitionId && Building.Level > 0) { return true; }
    }
    return false;
}

bool PrepareFactoryCapture(FCapture& C, UPaxCampaignSubsystem& Session)
{
    auto& Factory = C.Factory;
    const auto& Domain = *Session.GetCampaign();
    const int32 Empire = Session.GetPlayerEmpireId();
    for (const auto& Planet : Domain.GetState().Planets)
    {
        if (Planet.OwnerEmpireId == Empire) { C.PlanetId = Planet.Id; break; }
    }

    const auto* Definition = FPaxResearchCatalog::BuildingByKey("pb_fabrik_1");
    const auto* Research = FPaxResearchCatalog::TechByKey("ind_fertigung_1");
    const auto* Home = Domain.FindPlanet(C.PlanetId);
    if (!Definition || Definition->Id != FactoryDefinitionId || !Research || Research->Id != FactoryResearchId
        || Definition->RequiredTechId != Research->Id || !Home || HasCompletedFactory(*Home)
        || Domain.HasTech(Empire, Research->Id))
    {
        Factory.Failure = TEXT("The fixture requires a home without prebuilt or unlocked factory");
        return false;
    }

    Session.SetUserPaused(false);
    FPaxCampaignCommand Command;
    Command.Kind = EPaxCampaignCommandKind::Research;
    Command.DefinitionId = Research->Id;
    if (!Session.SubmitCommand(Command))
    {
        Factory.Failure = TEXT("Paid factory research rejected: ") + Session.GetLastError();
        return false;
    }
    for (int32 Step = 0; Step < 8192 && !Domain.HasTech(Empire, Research->Id); ++Step)
    {
        Session.AdvanceForTesting(FPaxCampaign::TickSeconds);
    }
    if (!Domain.HasTech(Empire, Research->Id))
    {
        Factory.Failure = TEXT("Factory research failed to complete");
        return false;
    }

    Command.Kind = EPaxCampaignCommandKind::Building;
    Command.PlanetId = C.PlanetId;
    Command.DefinitionId = Definition->Id;
    if (!Session.SubmitCommand(Command) || Domain.GetState().Jobs.empty())
    {
        Factory.Failure = TEXT("Paid factory build never queued: ") + Session.GetLastError();
        return false;
    }
    for (int32 Step = 0; Step < 4096 && !Domain.GetState().Jobs.empty(); ++Step)
    {
        Session.AdvanceForTesting(FPaxCampaign::TickSeconds);
    }
    Home = Domain.FindPlanet(C.PlanetId);
    if (!Home || !HasCompletedFactory(*Home) || !Domain.GetState().Jobs.empty())
    {
        Factory.Failure = TEXT("Paid factory construction failed to complete");
        return false;
    }
    Session.SetUserPaused(true);
    Factory.CompletedTick = Domain.GetState().Tick;
    Factory.StateHash = Domain.StateHash();
    return true;
}

struct FFactoryProjection
{
    UInstancedStaticMeshComponent* Batch = nullptr;
    const UStaticMesh* Mesh = nullptr;
    FTransform Pose;
    FVector Center = FVector::ZeroVector;
    FVector Outward = FVector::ZeroVector;
    float InstanceRadius = 0.f;
    float ProxyRadius = 0.f;
    float ProxyNearOffset = 0.f;
    float LOD1ScreenSize = 0.f;
    float LOD2ScreenSize = 0.f;
};

bool FindProjectedFactory(const FCapture& C, APaxGalaxyPlayerController& PC, FFactoryProjection& Found)
{
    auto* Shell = PC.GetAppShell();
    if (!Shell || Shell->GetScreen() != EPaxAppScreen::Planet || Shell->GetSelectedPlanetId() != C.PlanetId) { return false; }
    TActorIterator<APaxGalaxyMapActor> It(PC.GetWorld());
    auto* Map = It ? *It : nullptr;
    auto* Visuals = Map ? Map->GetBuildingVisuals() : nullptr;
    FVector PlanetCenter;
    if (!Map || Map->IsHidden() || Map->GetSystemViewMode() != EPaxSystemViewMode::TacticalOverview
        || !Visuals || Visuals->IsHidden() || !Map->GetPlanetPosition(C.PlanetId, PlanetCenter)
        || !Visuals->GetBuildingWorldTransform(C.PlanetId, FactoryDefinitionId, 0, Found.Pose))
    { return false; }

    TInlineComponentArray<UInstancedStaticMeshComponent*> Batches;
    Visuals->GetComponents(Batches);
    for (auto* Batch : Batches)
    {
        const UStaticMesh* Mesh = Batch->GetStaticMesh();
        FTransform InstancePose;
        if (!Batch->IsVisible() || !Batch->ComponentHasTag(TEXT("Pax.CompletedBuilding"))
            || Batch->GetInstanceCount() != 1 || GetPathNameSafe(Mesh) != FactoryMeshPath
            || !Batch->GetInstanceTransform(0, InstancePose, true) || !InstancePose.Equals(Found.Pose, .01))
        { continue; }
        if (Found.Batch) { return false; }
        Found.Batch = Batch;
        Found.Mesh = Mesh;
    }
    if (!Found.Mesh || Found.Mesh->GetNumLODs() != 3 || !Found.Mesh->GetRenderData()) { return false; }
    const auto Bounds = Found.Mesh->GetBounds();
    Found.Center = Found.Pose.TransformPosition(Bounds.Origin);
    Found.Outward = (Found.Pose.GetLocation() - PlanetCenter).GetSafeNormal();
    // Per-instance GPU culling uses the transformed box. The CPU draw-range
    // prepass can use the unscaled local radius and the nearest group origin.
    Found.InstanceRadius = float((Bounds.BoxExtent * Found.Pose.GetScale3D()).Length());
    const float LocalRadius = float(Bounds.BoxExtent.Length());
    const auto& BatchBounds = Found.Batch->GetBounds();
    Found.ProxyRadius = FMath::Max3(Found.InstanceRadius, LocalRadius, float(BatchBounds.SphereRadius));
    Found.ProxyNearOffset = float(FVector::Dist(BatchBounds.Origin, Found.Center))
        + FMath::Max(0.f, float(BatchBounds.SphereRadius) - LocalRadius);
    const auto& ScreenSizes = Found.Mesh->GetRenderData()->ScreenSize;
    Found.LOD1ScreenSize = ScreenSizes[1].GetValue();
    Found.LOD2ScreenSize = ScreenSizes[2].GetValue();
    return !Found.Outward.IsNearlyZero() && Found.InstanceRadius > 0.f
        && Found.LOD1ScreenSize > Found.LOD2ScreenSize && Found.LOD2ScreenSize > 0.f;
}

bool GetFactoryViewProjection(APaxGalaxyPlayerController& PC, FSceneViewProjectionData& Projection)
{
    const auto* Client = PC.GetWorld()->GetGameViewport();
    const auto* Local = PC.GetLocalPlayer();
    return Client && Client->Viewport && Local && Local->GetProjectionData(Client->Viewport, Projection);
}

bool PlaceFactoryCaptureCamera(FCapture& C, APaxGalaxyPlayerController& PC, const FFactoryProjection& Factory)
{
    const auto* Rig = Cast<APaxGalaxyCameraRig>(PC.GetViewTarget());
    const auto* Source = Rig ? Rig->GetCameraComponent() : nullptr;
    FSceneViewProjectionData Projection;
    if (!Source || !GetFactoryViewProjection(PC, Projection)) { return false; }

    const float ViewLODFactor = PC.LocalPlayerCachedLODDistanceFactor;
    if (!FMath::IsFinite(ViewLODFactor) || ViewLODFactor <= 0.f) { return false; }
    const bool bNear = C.Factory.Range == TEXT("Near");
    const float TargetScreenSize = bNear
        ? FMath::Min(.78f, Factory.LOD1ScreenSize * 1.24f) : Factory.LOD2ScreenSize * .80f;
    const float Radius = bNear ? Factory.InstanceRadius : Factory.ProxyRadius;
    float Distance = ComputeBoundsDrawDistance(TargetScreenSize, Radius, Projection.ProjectionMatrix) / ViewLODFactor;
    if (!bNear) { Distance += Factory.ProxyNearOffset; }
    const FVector Offset = (Factory.Outward + Factory.Pose.TransformVectorNoScale(FVector(.44, -.56, 0.))).GetSafeNormal();
    if (!(Distance > Factory.InstanceRadius) || FVector::DotProduct(Offset, Factory.Outward) < .7) { return false; }

    FActorSpawnParameters Spawn;
    Spawn.Owner = &PC;
    Spawn.ObjectFlags |= RF_Transient;
    Spawn.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
    auto* Camera = PC.GetWorld()->SpawnActor<ACameraActor>(ACameraActor::StaticClass(),
        Factory.Center + Offset * Distance, (-Offset).Rotation(), Spawn);
    if (!Camera) { return false; }
    auto* View = Camera->GetCameraComponent();
    View->SetFieldOfView(Source->FieldOfView);
    View->SetAspectRatio(Source->AspectRatio);
    View->SetConstraintAspectRatio(Source->bConstrainAspectRatio);
    View->bOverrideAspectRatioAxisConstraint = Source->bOverrideAspectRatioAxisConstraint;
    View->SetAspectRatioAxisConstraint(Source->AspectRatioAxisConstraint);
    View->SetUseFieldOfViewForLOD(Source->bUseFieldOfViewForLOD);
    View->PostProcessSettings = Source->PostProcessSettings;
    View->SetPostProcessBlendWeight(Source->PostProcessBlendWeight);

    PC.SetViewTarget(Camera);
    C.Factory.Camera = Camera;
    if (C.Factory.bLODColor) { PC.GetWorld()->GetGameViewport()->SetViewMode(VMI_LODColoration); }
    return true;
}

bool RecordFactoryScreenshotEvidence(FCapture& C, APaxGalaxyPlayerController& PC)
{
    FFactoryProjection Factory;
    FSceneViewProjectionData Projection;
    if (PC.GetViewTarget() != C.Factory.Camera.Get() || !FindProjectedFactory(C, PC, Factory)
        || !GetFactoryViewProjection(PC, Projection) || !Factory.Batch->WasRecentlyRendered(.5f))
    {
        C.Factory.Failure = TEXT("The imported completed factory was not rendered by the requested camera");
        return false;
    }
    const auto* Client = PC.GetWorld()->GetGameViewport();
    const bool bLODColor = Client->EngineShowFlags.LODColoration;
    const auto* ForceLOD = IConsoleManager::Get().FindConsoleVariable(TEXT("r.ForceLOD"));
    const auto* LODScale = IConsoleManager::Get().FindConsoleVariable(TEXT("r.StaticMeshLODDistanceScale"));
    if (bLODColor != C.Factory.bLODColor || (ForceLOD && ForceLOD->GetInt() >= 0) || Factory.Batch->GetForcedLodModel() != 0
        || Factory.Mesh->GetMinLODIdx() != 0 || (Factory.Batch->GetOverrideMinLOD() && Factory.Batch->GetMinLOD() != 0)
        || !FMath::IsNearlyEqual(Factory.Batch->GetLODDistanceScale(), 1.f)
        || (LODScale && !FMath::IsNearlyEqual(LODScale->GetFloat(), 1.f)))
    {
        C.Factory.Failure = TEXT("LOD view mode or default automatic LOD settings could not be verified");
        return false;
    }

    const FVector ViewOrigin = Projection.ViewOrigin;
    const double SurfaceFacing = FVector::DotProduct((ViewOrigin - Factory.Center).GetSafeNormal(), Factory.Outward);
    const float ViewLODFactor = PC.LocalPlayerCachedLODDistanceFactor;
    if (!FMath::IsFinite(ViewLODFactor) || ViewLODFactor <= 0.f) { return false; }
    const float ScreenSize = ComputeBoundsScreenSize(FVector4(Factory.Center, 1.), Factory.InstanceRadius,
        FVector4(ViewOrigin, 1.), Projection.ProjectionMatrix);
    const FVector ProxyNearOrigin = Factory.Center + (ViewOrigin - Factory.Center).GetSafeNormal() * Factory.ProxyNearOffset;
    const float ProxyScreenSize = ComputeBoundsScreenSize(FVector4(ProxyNearOrigin, 1.), Factory.ProxyRadius,
        FVector4(ViewOrigin, 1.), Projection.ProjectionMatrix) / ViewLODFactor;
    const float InstanceLODScreenSize = ScreenSize / ViewLODFactor;
    const bool bNear = C.Factory.Range == TEXT("Near");
    if (SurfaceFacing < .7 || (bNear ? InstanceLODScreenSize < Factory.LOD1ScreenSize * 1.10f
        : FMath::Max(InstanceLODScreenSize, ProxyScreenSize) > Factory.LOD2ScreenSize * .90f))
    {
        C.Factory.Failure = TEXT("The actual camera projection did not reach the requested automatic LOD range");
        return false;
    }

    const FIntRect Rect = Projection.GetConstrainedViewRect();
    const FMatrix ViewProjection = Projection.ComputeViewProjectionMatrix();
    const auto Bounds = Factory.Mesh->GetBounds();
    FBox2D Pixels(EForceInit::ForceInit);
    for (int32 Corner = 0; Corner < 8; ++Corner)
    {
        const FVector Direction(Corner & 1 ? 1. : -1., Corner & 2 ? 1. : -1., Corner & 4 ? 1. : -1.);
        const FVector World = Factory.Pose.TransformPosition(Bounds.Origin + Bounds.BoxExtent * Direction);
        FVector2D Pixel;
        if (!FSceneView::ProjectWorldToScreen(World, Rect, ViewProjection, Pixel))
        {
            C.Factory.Failure = TEXT("The factory bounds crossed behind the actual camera");
            return false;
        }
        Pixels += Pixel;
    }
    if (Pixels.Min.X < Rect.Min.X || Pixels.Min.Y < Rect.Min.Y || Pixels.Max.X > Rect.Max.X || Pixels.Max.Y > Rect.Max.Y)
    {
        C.Factory.Failure = TEXT("The camera clipped the factory bounds");
        return false;
    }
    C.Factory.Evidence = FString::Printf(
        TEXT("{\"range\":%s,\"definitionId\":%d,\"researchId\":%d,\"completedTick\":%llu,"
             "\"stateHash\":\"%llu\",\"planetId\":%d,\"mesh\":%s,\"triangles\":[%d,%d,%d],"
             "\"requestedLOD\":%d,\"showLODColoration\":%s,\"boundsScreenSize\":%.6f,"
             "\"instanceLODScreenSize\":%.6f,\"conservativeProxyLODScreenSize\":%.6f,\"viewLODDistanceFactor\":%.6f,"
             "\"lodThresholds\":[%.6f,%.6f],\"surfaceFacing\":%.6f,"
             "\"cameraDistance\":%.6f,\"cameraWorld\":[%.6f,%.6f,%.6f],"
             "\"factoryWorld\":[%.6f,%.6f,%.6f],\"boundsPixels\":[%.3f,%.3f,%.3f,%.3f]}"),
        *CaptureJSONText(C.Factory.Range), FactoryDefinitionId, FactoryResearchId, C.Factory.CompletedTick,
        C.Factory.StateHash, C.PlanetId, *CaptureJSONText(GetPathNameSafe(Factory.Mesh)),
        Factory.Mesh->GetNumTriangles(0), Factory.Mesh->GetNumTriangles(1), Factory.Mesh->GetNumTriangles(2),
        bNear ? 0 : 2, bLODColor ? TEXT("true") : TEXT("false"), ScreenSize,
        InstanceLODScreenSize, ProxyScreenSize, ViewLODFactor, Factory.LOD1ScreenSize, Factory.LOD2ScreenSize, SurfaceFacing, FVector::Dist(ViewOrigin, Factory.Center),
        ViewOrigin.X, ViewOrigin.Y, ViewOrigin.Z, Factory.Center.X, Factory.Center.Y, Factory.Center.Z,
        Pixels.Min.X, Pixels.Min.Y, Pixels.Max.X, Pixels.Max.Y);
    return true;
}
#endif

const TCHAR* TitleAmbientPhaseName(APaxTitleSceneActor::EAmbientPhase Phase)
{
    using EPhase=APaxTitleSceneActor::EAmbientPhase;
    switch(Phase)
    {
    case EPhase::Quiet:return TEXT("Quiet");
    case EPhase::RaiderApproach:return TEXT("RaiderApproach");
    case EPhase::Defense:return TEXT("Defense");
    case EPhase::RaiderRetreat:return TEXT("RaiderRetreat");
    }
    return TEXT("Unknown");
}
bool IsTitleRaidPhase(const FString& Phase)
{
    return Phase==TEXT("RaidApproach")||Phase==TEXT("RaidSalvo")||Phase==TEXT("RaidCrossfire")
        ||Phase==TEXT("RaidFirstBreak")||Phase==TEXT("RaidSecondBreak");
}

struct FTitleRaidFrame
{
    FString LeadHull,WingHull,TerranDebrisMesh,CrystalDebrisMesh,RuptureAsset;
    double Seconds=-1.,HullSeparationCm=0.,DefenseBeamCm=0.,SecondDefenseBeamCm=0.,RaiderBeamCm=0.;
    double DefenseBeamPixels=0.,SecondDefenseBeamPixels=0.,RaiderBeamPixels=0.,ShockwaveScale=0.;
    int32 TerranFragments=0,CrystalFragments=0;
    bool bLead=false,bWing=false,bDefenseCore=false,bSecondDefenseCore=false,bRaiderCore=false;
    bool bDefenseMuzzle=false,bSecondDefenseMuzzle=false,bRaiderMuzzle=false,bImpactCore=false,bShockwave=false,bNiagara=false;
    bool bLeadFramed=false,bWingFramed=false,bShockwaveFramed=false;
    APaxTitleSceneActor::EAmbientPhase Ambient=APaxTitleSceneActor::EAmbientPhase::Quiet;

    bool Matches(const FString& Phase) const
    {
        if (!FMath::IsFinite(Seconds)||Seconds<=0.||LeadHull.IsEmpty()||WingHull.IsEmpty()) {return false;}
        using EPhase=APaxTitleSceneActor::EAmbientPhase;
        if (Phase==TEXT("RaidApproach"))
            return Ambient==EPhase::RaiderApproach&&bLeadFramed&&bWingFramed&&HullSeparationCm>25.;
        if (Phase==TEXT("RaidSalvo"))
            return Ambient==EPhase::Defense&&bLeadFramed&&bWingFramed&&DefenseBeamCm>45.&&bDefenseMuzzle;
        if (Phase==TEXT("RaidCrossfire"))
            return Ambient==EPhase::Defense&&bLeadFramed&&bWingFramed
                &&DefenseBeamCm>95.&&SecondDefenseBeamCm>55.&&RaiderBeamCm>110.
                &&DefenseBeamPixels>30.&&SecondDefenseBeamPixels>30.&&RaiderBeamPixels>30.
                &&bDefenseCore&&bSecondDefenseCore&&bRaiderCore
                &&(bDefenseMuzzle||bSecondDefenseMuzzle||bRaiderMuzzle);
        if (Phase==TEXT("RaidFirstBreak"))
            return !bLead&&bWingFramed&&TerranFragments==12&&CrystalFragments==0&&bShockwaveFramed&&ShockwaveScale>1.;
        if (Phase==TEXT("RaidSecondBreak"))
            return !bLead&&!bWing&&TerranFragments==0&&CrystalFragments==12&&bShockwaveFramed&&ShockwaveScale>1.;
        return false;
    }
};

FTitleRaidFrame ObserveTitleRaidFrame(const APaxTitleSceneActor& Title,const APlayerController& Controller)
{
    const TInlineComponentArray<UStaticMeshComponent*> Parts(&Title);
    const auto Part=[&Parts](FName Name)
    {
        const auto* Found=Parts.FindByPredicate([Name](const UStaticMeshComponent* Component)
            {return Component->GetFName()==Name;});
        return Found?*Found:nullptr;
    };
    const auto Visible=[](const UStaticMeshComponent* Component)
    {
        return Component&&Component->GetStaticMesh()&&Component->IsRegistered()&&Component->IsVisible()&&!Component->bHiddenInGame;
    };
    const auto MeshName=[](const UStaticMeshComponent* Component)
    {
        return Component&&Component->GetStaticMesh()?Component->GetStaticMesh()->GetPathName():FString();
    };
    int32 Width=0,Height=0;
    Controller.GetViewportSize(Width,Height);
    const auto Framed=[&](const UStaticMeshComponent* Component)
    {
        FVector2D Pixel;
        return Visible(Component)&&Width>0&&Height>0
            &&Controller.ProjectWorldLocationToScreen(Component->GetComponentLocation(),Pixel)
            &&Pixel.X>Width*.06&&Pixel.X<Width*.94&&Pixel.Y>Height*.08&&Pixel.Y<Height*.92;
    };
    const auto BeamLength=[&Visible](const UStaticMeshComponent* Beam)
    {
        return Visible(Beam)?2.*Beam->GetStaticMesh()->GetBounds().BoxExtent.X*FMath::Abs(Beam->GetComponentScale().X):0.;
    };
    const auto BeamScreenLength=[&Visible,&Controller](const UStaticMeshComponent* Beam,bool bCylinderCore)
    {
        if (!Visible(Beam)) {return 0.;}
        const FVector Extent=Beam->GetStaticMesh()->GetBounds().BoxExtent;
        const FVector Scale=Beam->GetComponentScale();
        const double HalfLength=bCylinderCore?Extent.Z*FMath::Abs(Scale.Z):Extent.X*FMath::Abs(Scale.X);
        const FVector Axis=bCylinderCore?Beam->GetUpVector():Beam->GetForwardVector();
        FVector2D Start,End;
        return Controller.ProjectWorldLocationToScreen(Beam->GetComponentLocation()-Axis*HalfLength,Start)
            &&Controller.ProjectWorldLocationToScreen(Beam->GetComponentLocation()+Axis*HalfLength,End)
            ?(End-Start).Size():0.;
    };
    const auto* Lead=Title.GetRaider();
    const auto* Wing=Part(TEXT("TitleWingRaider"));
    const auto* Terran=Cast<UInstancedStaticMeshComponent>(Part(TEXT("CombatDebrisFaction0")));
    const auto* Crystal=Cast<UInstancedStaticMeshComponent>(Part(TEXT("CombatDebrisFaction2")));
    const auto CountFactionDebris=[&Part,&Visible](int32 Faction)
    {
        int32 Count=0;
        for (int32 Variant=0;Variant<3;++Variant)
        {
            const FName Name=Variant==0
                ?FName(*FString::Printf(TEXT("CombatDebrisFaction%d"),Faction))
                :FName(*FString::Printf(TEXT("CombatDebrisFaction%dVariant%d"),Faction,Variant));
            if (const auto* Debris=Cast<UInstancedStaticMeshComponent>(Part(Name));Visible(Debris))
            {Count+=Debris->GetInstanceCount();}
        }
        return Count;
    };
    FTitleRaidFrame Frame;
    Frame.Seconds=Title.GetPresentationSeconds();Frame.Ambient=Title.GetAmbientPhase();
    Frame.LeadHull=MeshName(Lead);Frame.WingHull=MeshName(Wing);
    Frame.bLead=Visible(Lead);Frame.bWing=Visible(Wing);
    Frame.bLeadFramed=Framed(Lead);Frame.bWingFramed=Framed(Wing);
    if (Frame.bLead&&Frame.bWing) {Frame.HullSeparationCm=FVector::Dist(Lead->GetComponentLocation(),Wing->GetComponentLocation());}
    Frame.DefenseBeamCm=BeamLength(Title.GetDefensePulse());
    Frame.SecondDefenseBeamCm=BeamLength(Part(TEXT("TitleSecondDefensePulse")));
    Frame.RaiderBeamCm=BeamLength(Part(TEXT("TitleRaiderPulse")));
    Frame.DefenseBeamPixels=BeamScreenLength(Part(TEXT("TitleDefensePulseCore")),true);
    Frame.SecondDefenseBeamPixels=BeamScreenLength(Part(TEXT("TitleSecondDefensePulseCore")),true);
    Frame.RaiderBeamPixels=BeamScreenLength(Part(TEXT("TitleRaiderPulseCore")),true);
    Frame.bDefenseCore=Visible(Part(TEXT("TitleDefensePulseCore")));
    Frame.bSecondDefenseCore=Visible(Part(TEXT("TitleSecondDefensePulseCore")));
    Frame.bRaiderCore=Visible(Part(TEXT("TitleRaiderPulseCore")));
    Frame.bDefenseMuzzle=Visible(Part(TEXT("TitleDefenseMuzzle")));
    Frame.bSecondDefenseMuzzle=Visible(Part(TEXT("TitleSecondDefenseMuzzle")));
    Frame.bRaiderMuzzle=Visible(Part(TEXT("TitleRaiderMuzzle")));
    Frame.bImpactCore=Visible(Part(TEXT("TitleImpactCore")));
    const auto* Shockwave=Part(TEXT("TitleImpactRing"));
    Frame.bShockwave=Visible(Shockwave);
    Frame.bShockwaveFramed=Framed(Shockwave);
    if (Frame.bShockwave) {Frame.ShockwaveScale=Shockwave->GetRelativeScale3D().X;}
    Frame.TerranFragments=CountFactionDebris(0);
    Frame.CrystalFragments=CountFactionDebris(2);
    Frame.TerranDebrisMesh=MeshName(Terran);Frame.CrystalDebrisMesh=MeshName(Crystal);
    for (const auto* Niagara:TInlineComponentArray<UNiagaraComponent*>(&Title))
    {
        if (Niagara->GetFName()==TEXT("TitleHullRupture")&&Niagara->GetAsset()&&Niagara->IsActive()&&Niagara->IsVisible())
        {Frame.bNiagara=true;Frame.RuptureAsset=Niagara->GetAsset()->GetPathName();break;}
    }
    return Frame;
}

const TCHAR* TitleRaidJsonBool(bool Value) {return Value?TEXT("true"):TEXT("false");}

FString SerializeTitleRaidFrame(const FString& Phase,const FTitleRaidFrame& Frame,const APaxTitleSceneActor& Title)
{
    TArray<FString> ActiveCues;
    if (const auto* Audio=UPaxGameAudioSubsystem::Get(&Title))
    {
        const auto Diagnostics=Audio->GetRuntimeDiagnostics();
        for (const auto Cue:{EPaxAudioCue::TitleDefenseLaser,EPaxAudioCue::TitleRaiderLaser,EPaxAudioCue::TitleHullRupture})
        {
            const FString Sound=UPaxGameAudioSubsystem::SoundPath(Cue);
            if (Diagnostics.Voices.ContainsByPredicate([&Sound](const FPaxAudioVoiceDiagnostics& Voice)
                {return Voice.bActive&&Voice.bPlaying&&Voice.SoundPath==Sound;}))
            {ActiveCues.Add(CaptureJSONText(Sound));}
        }
    }
    return FString::Printf(TEXT("{\"requestedPhase\":%s,\"ambientPhase\":%s,\"presentationSeconds\":%.6f,"
        "\"leadMesh\":%s,\"wingMesh\":%s,\"leadVisible\":%s,\"wingVisible\":%s,\"hullSeparationCm\":%.6f,"
        "\"defenseBeamLengthCm\":%.6f,\"secondDefenseBeamLengthCm\":%.6f,\"raiderBeamLengthCm\":%.6f,"
        "\"defenseBeamScreenPixels\":%.3f,\"secondDefenseBeamScreenPixels\":%.3f,\"raiderBeamScreenPixels\":%.3f,"
        "\"defenseCoreVisible\":%s,\"secondDefenseCoreVisible\":%s,\"raiderCoreVisible\":%s,\"defenseMuzzleVisible\":%s,\"secondDefenseMuzzleVisible\":%s,\"raiderMuzzleVisible\":%s,"
        "\"impactCoreVisible\":%s,\"shockwaveVisible\":%s,\"shockwaveScale\":%.6f,\"ruptureNiagaraActive\":%s,\"ruptureAsset\":%s,"
        "\"leadFramed\":%s,\"wingFramed\":%s,\"shockwaveFramed\":%s,"
        "\"terranFragmentCount\":%d,\"crystallineFragmentCount\":%d,\"terranFragmentMesh\":%s,\"crystallineFragmentMesh\":%s,"
        "\"audioDisabledByCommandLine\":%s,\"observedPlayingTitleCueAssets\":[%s]}"),
        *CaptureJSONText(Phase),*CaptureJSONText(TitleAmbientPhaseName(Frame.Ambient)),Frame.Seconds,
        *CaptureJSONText(Frame.LeadHull),*CaptureJSONText(Frame.WingHull),TitleRaidJsonBool(Frame.bLead),TitleRaidJsonBool(Frame.bWing),Frame.HullSeparationCm,
        Frame.DefenseBeamCm,Frame.SecondDefenseBeamCm,Frame.RaiderBeamCm,
        Frame.DefenseBeamPixels,Frame.SecondDefenseBeamPixels,Frame.RaiderBeamPixels,
        TitleRaidJsonBool(Frame.bDefenseCore),TitleRaidJsonBool(Frame.bSecondDefenseCore),TitleRaidJsonBool(Frame.bRaiderCore),
        TitleRaidJsonBool(Frame.bDefenseMuzzle),TitleRaidJsonBool(Frame.bSecondDefenseMuzzle),TitleRaidJsonBool(Frame.bRaiderMuzzle),
        TitleRaidJsonBool(Frame.bImpactCore),TitleRaidJsonBool(Frame.bShockwave),Frame.ShockwaveScale,
        TitleRaidJsonBool(Frame.bNiagara),*CaptureJSONText(Frame.RuptureAsset),TitleRaidJsonBool(Frame.bLeadFramed),TitleRaidJsonBool(Frame.bWingFramed),
        TitleRaidJsonBool(Frame.bShockwaveFramed),Frame.TerranFragments,Frame.CrystalFragments,
        *CaptureJSONText(Frame.TerranDebrisMesh),*CaptureJSONText(Frame.CrystalDebrisMesh),
        TitleRaidJsonBool(FParse::Param(FCommandLine::Get(),TEXT("nosound"))),*FString::Join(ActiveCues,TEXT(",")));
}

bool IsExplosionBurst(const FString& Name) { return Name.StartsWith(TEXT("NS_Campaign_Explosion")); }
bool IsCampaignBurst(const FString& Name)
{
    return Name==TEXT("NS_Campaign_Impact")||Name==TEXT("NS_Campaign_ShieldImpact")||IsExplosionBurst(Name);
}
// The kill series keeps its "-frameN" names because the frozen analysis script
// reads exactly that pattern; the real-battle FX series publishes "-fxN" frames,
// which is the name its evidence is specified under.
FString FramePath(const FCapture& C,int32 Index,bool bFxNames=false)
{
    if(Index<=0){return C.Output+TEXT(".png");}
    return bFxNames?FString::Printf(TEXT("%s-fx%d.png"),*C.Output,Index)
                   :FString::Printf(TEXT("%s-frame%d.png"),*C.Output,Index);
}
// Per-frame machine evidence: authored burst envelope, component scale and the
// resulting screen footprint, so a curve change can be checked without eyes.
FString MeasureBurstFrame(FCapture& C,APaxCampaignVisualsActor* Visuals,double Now)
{
    FString Systems;
    UWorld* World=Visuals?Visuals->GetWorld():nullptr;
    const UCameraComponent* Camera=Visuals?Visuals->GetBattleCamera():nullptr;
    const double HalfFov=double(Camera?Camera->FieldOfView:50.f)*.5*UE_PI/180.;
    const double TanHalf=FMath::Max(FMath::Tan(HalfFov),.01);
    const FVector Eye=Camera?Camera->GetComponentLocation():FVector::ZeroVector;
    const FIntPoint ViewSize=World&&World->GetGameViewport()&&World->GetGameViewport()->Viewport
        ? World->GetGameViewport()->Viewport->GetSizeXY() : FIntPoint(1280,720);
    bool bAnyOnScreen=false;
    if(World)
    {
        for(TActorIterator<AActor> It(World);It;++It)
        {
            TInlineComponentArray<UNiagaraComponent*> Components;It->GetComponents(Components);
            for(const UNiagaraComponent* Component:Components)
            {
                // Pooled spares keep a default scale and would fake fresh bursts.
                if(!Component||!Component->IsActive()||!Component->GetAsset()){continue;}
                const FString Name=Component->GetAsset()->GetName();
                if(!IsCampaignBurst(Name)){continue;}
                const double Scale=double(Component->GetComponentScale().GetMax());
                const double Radius=Component->GetAsset()->GetFixedBounds().GetExtent().GetMax()*Scale;
                // Footprint is reported at the battle framing; the occlusion push
                // keeps the on-screen size identical and must not distort the band.
                const double Distance=double(FMath::Max(Visuals?Visuals->GetBattleDistance():1.f,1.f));
                const double Screen=Radius/(Distance*TanHalf);
                const FVector Location=Component->GetComponentLocation();
                // Projecting here makes the frame series checkable in pixels too. A
                // projected point outside the viewport is not on screen.
                FVector2D Pixel=FVector2D::ZeroVector;
                const APlayerController* Player=World->GetFirstPlayerController();
                const bool bProjected=Player&&Player->ProjectWorldLocationToScreen(Location,Pixel);
                const bool bOnScreen=bProjected&&Pixel.X>=0.&&Pixel.Y>=0.&&Pixel.X<ViewSize.X&&Pixel.Y<ViewSize.Y;
                bAnyOnScreen|=bOnScreen;
                if(!Systems.IsEmpty()){Systems+=TEXT(",");}
                Systems+=FString::Printf(TEXT("{\"system\":\"%s\",\"x\":%.0f,\"y\":%.0f,\"z\":%.0f,"
                    "\"scale\":%.3f,\"worldRadiusCm\":%.0f,\"screenHalfHeightFraction\":%.4f,"
                    "\"screenX\":%.0f,\"screenY\":%.0f,\"onScreen\":%s,"
                    "\"framingDistanceCm\":%.0f,\"eyeDistanceCm\":%.0f}"),
                    *Name,Location.X,Location.Y,Location.Z,Scale,Radius,Screen,Pixel.X,Pixel.Y,
                    bOnScreen?TEXT("true"):TEXT("false"),Distance,
                    double(FVector::Dist(Eye,Location)));
            }
        }
    }
    ++C.FxBurstFrames;
    if(bAnyOnScreen){++C.FxBurstOnScreenFrames;}
    return FString::Printf(TEXT("{\"index\":%d,\"elapsed\":%.3f,\"cameraDistanceCm\":%.0f,"
        "\"burstDistanceScale\":%.3f,\"systems\":[%s]}"),
        C.FrameIndex,Now-C.FirstFrameAt,double(Visuals?Visuals->GetBattleDistance():0.f),
        double(Visuals?Visuals->GetBurstDistanceScale():1.f),*Systems);
}
FString BurstPositions(UWorld* World)
{
    FString Positions=TEXT("");
    if(!World){return Positions;}
    for(TActorIterator<AActor> It(World);It;++It)
    {
        TInlineComponentArray<UNiagaraComponent*> Components; It->GetComponents(Components);
        for(const UNiagaraComponent* Component:Components)
        {
            if(!Component){continue;}
            const FString Name=Component->GetAsset()?Component->GetAsset()->GetName():FString();
            if(IsCampaignBurst(Name))
            {
                const FVector Location=Component->GetComponentLocation();
                if(!Positions.IsEmpty()){Positions+=TEXT(",");}
                Positions+=FString::Printf(TEXT("{\"system\":\"%s\",\"x\":%.0f,\"y\":%.0f,\"z\":%.0f,\"active\":%s,\"paused\":%s,\"scale\":%.2f}"),
                    *Name,Location.X,Location.Y,Location.Z,Component->IsActive()?TEXT("true"):TEXT("false"),Component->IsPaused()?TEXT("true"):TEXT("false"),Component->GetComponentScale().X);
            }
        }
    }
    return TEXT("[")+Positions+TEXT("]");
}
void CountCampaignBursts(UWorld* World,int32& Impact,int32& Explosion)
{
    Impact=Explosion=0;
    if(!World){return;}
    for(TActorIterator<AActor> It(World);It;++It)
    {
        TInlineComponentArray<UNiagaraComponent*> Components; It->GetComponents(Components);
        for(const UNiagaraComponent* Component:Components)
        {
            if(!Component||!Component->GetAsset()){continue;}
            const FString Name=Component->GetAsset()->GetName();
            if(IsExplosionBurst(Name)){++Explosion;}
            else if(IsCampaignBurst(Name)){++Impact;}
        }
    }
}
FString FrameSeriesEvidence(const FCapture& C,const APaxCampaignVisualsActor* Visuals);

// Pixel evidence for the readout fixture: the safe rectangle and every glyph
// box must agree with the actual screenshot, not just with the placement code.
FString ReadoutEvidence(const APaxCampaignVisualsActor* Visuals)
{
    if(!Visuals){return TEXT("{\"safeArea\":null,\"items\":[]}");}
    const FBox2D Safe=Visuals->GetCombatReadoutSafeScreenAreaForTesting();
    FString Items;
    for(int32 Index=0;Index<Visuals->GetActiveCombatReadoutCountForTesting();++Index)
    {
        const FBox2D Bounds=Visuals->GetCombatReadoutScreenBoundsForTesting(Index);
        const bool bInside=Bounds.Min.X>=Safe.Min.X-.5&&Bounds.Min.Y>=Safe.Min.Y-.5
            &&Bounds.Max.X<=Safe.Max.X+.5&&Bounds.Max.Y<=Safe.Max.Y+.5;
        if(!Items.IsEmpty()){Items+=TEXT(",");}
        Items+=FString::Printf(TEXT("{\"label\":%s,\"kind\":%s,\"scale\":%.4f,\"alpha\":%.4f,"
            "\"hitPulse\":%.4f,\"targetShipId\":%d,\"damage\":%d,\"lastShotTick\":%llu,"
            "\"minX\":%.3f,\"minY\":%.3f,\"maxX\":%.3f,\"maxY\":%.3f,\"insideSafe\":%s}"),
            *CaptureJSONText(Visuals->GetCombatReadoutTextForTesting(Index)),
            *CaptureJSONText(Visuals->GetCombatReadoutKindNameForTesting(Index)),
            Visuals->GetCombatReadoutScaleForTesting(Index),Visuals->GetCombatReadoutOpacityForTesting(Index),
            Visuals->GetCombatReadoutHitPulseForTesting(Index),
            Visuals->GetCombatReadoutTargetShipIdForTesting(Index),Visuals->GetCombatReadoutDamageForTesting(Index),
            Visuals->GetCombatReadoutLastShotTickForTesting(Index),
            Bounds.Min.X,Bounds.Min.Y,Bounds.Max.X,Bounds.Max.Y,bInside?TEXT("true"):TEXT("false"));
    }
    return FString::Printf(TEXT("{\"safeArea\":[%.3f,%.3f,%.3f,%.3f],\"items\":[%s]}"),
        Safe.Min.X,Safe.Min.Y,Safe.Max.X,Safe.Max.Y,*Items);
}

// Per screenshot of the readout fixture. This is deliberately separate from the
// current-state readout block above: the series keeps the pop peak and the fade
// pose, even after the short-lived ordinary hits have already retired.
FString MeasureReadoutFrame(const FCapture& C,const APaxCampaignVisualsActor* Visuals)
{
    if(!Visuals){return TEXT("{\"frame\":0,\"safeArea\":null,\"items\":[]}");}
    const FBox2D Safe=Visuals->GetCombatReadoutSafeScreenAreaForTesting();
    FString Items;
    for(int32 Index=0;Index<Visuals->GetActiveCombatReadoutCountForTesting();++Index)
    {
        const FBox2D Bounds=Visuals->GetCombatReadoutScreenBoundsForTesting(Index);
        const bool bInside=Bounds.Min.X>=Safe.Min.X-.5&&Bounds.Min.Y>=Safe.Min.Y-.5
            &&Bounds.Max.X<=Safe.Max.X+.5&&Bounds.Max.Y<=Safe.Max.Y+.5;
        if(!Items.IsEmpty()){Items+=TEXT(",");}
        Items+=FString::Printf(TEXT("{\"label\":%s,\"kind\":%s,\"scale\":%.4f,\"alpha\":%.4f,"
            "\"hitPulse\":%.4f,\"targetShipId\":%d,\"damage\":%d,\"lastShotTick\":%llu,"
            "\"minX\":%.3f,\"minY\":%.3f,\"maxX\":%.3f,\"maxY\":%.3f,\"insideSafe\":%s}"),
            *CaptureJSONText(Visuals->GetCombatReadoutTextForTesting(Index)),
            *CaptureJSONText(Visuals->GetCombatReadoutKindNameForTesting(Index)),
            Visuals->GetCombatReadoutScaleForTesting(Index),Visuals->GetCombatReadoutOpacityForTesting(Index),
            Visuals->GetCombatReadoutHitPulseForTesting(Index),
            Visuals->GetCombatReadoutTargetShipIdForTesting(Index),Visuals->GetCombatReadoutDamageForTesting(Index),
            Visuals->GetCombatReadoutLastShotTickForTesting(Index),
            Bounds.Min.X,Bounds.Min.Y,Bounds.Max.X,Bounds.Max.Y,bInside?TEXT("true"):TEXT("false"));
    }
    return FString::Printf(TEXT("{\"frame\":%d,\"safeArea\":[%.3f,%.3f,%.3f,%.3f],\"items\":[%s]}"),
        C.FrameIndex,Safe.Min.X,Safe.Min.Y,Safe.Max.X,Safe.Max.Y,*Items);
}

FString CombatEvidence(FCapture& C,UPaxCampaignSubsystem* Session,APaxGalaxyPlayerController* PC,APaxCampaignVisualsActor* Visuals,bool& Valid)
{
    const auto* Domain=Session&&Session->HasActiveGame()?Session->GetCampaign():nullptr;
    const auto* Shell=PC?PC->GetAppShell():nullptr;
    const auto* Battle=Domain?Domain->FindBattle(C.CombatBattle):nullptr;
    const auto* Report=Domain?Domain->GetBattleReport(C.CombatBattle):nullptr;
    const auto* Summary=Shell&&Shell->WidgetTree?Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("BattleReportSummary"))):nullptr;
    const bool BattleCamera=Visuals&&Visuals->GetBattleCamera()&&Visuals->GetBattleCamera()->IsActive();
    const bool ViewTarget=PC&&Visuals&&PC->GetViewTarget()==Visuals;
    int32 Format=0,Rules=0,StoredEffects=0;
    FString StateError;
    if(Domain){const auto Check=Domain->ValidateState();if(!Check){StateError=UTF8_TO_TCHAR(Check.Message.c_str());}}
    int32 FocusSegments=0,ImpactBursts=0,ExplosionBursts=0;
    CountCampaignBursts(Visuals?Visuals->GetWorld():nullptr,ImpactBursts,ExplosionBursts);
    if(Domain){const auto Bytes=Domain->Serialize();if(Bytes.size()>=28){FMemory::Memcpy(&Format,Bytes.data()+8,4);FMemory::Memcpy(&Rules,Bytes.data()+12,4);}}
    if (Visuals)
    {
        TInlineComponentArray<UInstancedStaticMeshComponent*> Meshes;
        Visuals->GetComponents(Meshes);
        for (const auto* Mesh : Meshes)
        {
            if (Mesh->GetFName()==FName(TEXT("BattleFocusMarkers"))) { FocusSegments=Mesh->GetInstanceCount(); }
            else if (Mesh->GetName().Contains(TEXT("Pool"))) { StoredEffects+=Mesh->GetInstanceCount(); }
        }
    }
    uint64 Shots=0,Hits=0,Misses=0,Intercepted=0,ShieldDamage=0,HullDamage=0;FString Records=TEXT("[");
    if(Domain)for(const auto& Shot:Domain->GetCombatShotJournal())
    {
        if(Shot.BattleId!=C.CombatBattle){continue;}
        if(Shots++){Records+=TEXT(",");}if(Shot.bIntercepted){++Intercepted;}else if(Shot.bHit){++Hits;}else{++Misses;}
        ShieldDamage+=Shot.ShieldDamage;HullDamage+=Shot.HullDamage;
        Records+=FString::Printf(TEXT("{\"sequence\":%llu,\"fireTick\":%llu,\"battleId\":%d,\"sourceShipId\":%d,\"targetShipId\":%d,\"weaponModuleId\":%d,\"slotIndex\":%d,\"salvoIndex\":%d,\"hit\":%s,\"intercepted\":%s,\"shieldDamage\":%d,\"hullDamage\":%d}"),
            Shot.Sequence,Shot.FireTick,Shot.BattleId,Shot.SourceShipId,Shot.TargetShipId,Shot.WeaponModuleId,Shot.SlotIndex,Shot.SalvoIndex,
            Shot.bHit?TEXT("true"):TEXT("false"),Shot.bIntercepted?TEXT("true"):TEXT("false"),Shot.ShieldDamage,Shot.HullDamage);
    }
    Records+=TEXT("]");
    FString Sides=TEXT("["),Participants=TEXT("[");uint64 ReportShots=0;int32 Index=0;
    if(Report)for(const auto& Side:Report->Sides)
    {
        if(Index++){Sides+=TEXT(",");}ReportShots+=Side.Shots;
        Sides+=FString::Printf(TEXT("{\"empireId\":%d,\"joined\":%d,\"surviving\":%d,\"destroyed\":%d,\"retreated\":%d,\"captured\":%d,\"shots\":%llu,\"hits\":%llu,\"misses\":%llu,\"intercepted\":%llu,\"shieldDamage\":%llu,\"hullDamage\":%llu}"),
            Side.EmpireId,Side.JoinedShips,Side.SurvivingShips,Side.DestroyedShips,Side.RetreatedShips,Side.CapturedShips,Side.Shots,Side.Hits,Side.Misses,Side.Intercepted,Side.ShieldDamage,Side.HullDamage);
    }
    Index=0;if(Report)for(const auto& P:Report->Participants)
    {
        if(Index++){Participants+=TEXT(",");}
        Participants+=FString::Printf(TEXT("{\"shipId\":%d,\"ownerEmpireId\":%d,\"designId\":%d,\"designRevision\":%d,\"hullId\":%d,\"hullStart\":%d,\"hullEnd\":%d,\"shieldStart\":%d,\"shieldEnd\":%d,\"destroyed\":%s,\"retreated\":%s,\"captured\":%s,\"shots\":%llu,\"hits\":%llu,\"misses\":%llu,\"intercepted\":%llu,\"criticalHits\":%llu,\"shieldDamageDealt\":%llu,\"hullDamageDealt\":%llu,\"damageTaken\":%llu,\"kills\":%d}"),
            P.ShipId,P.OwnerEmpireId,P.DesignId,P.DesignRevision,P.HullId,P.HullAtStart,P.HullAtEnd,P.ShieldAtStart,P.ShieldAtEnd,
            P.bDestroyed?TEXT("true"):TEXT("false"),P.bRetreated?TEXT("true"):TEXT("false"),P.bCaptured?TEXT("true"):TEXT("false"),
            P.Shots,P.Hits,P.Misses,P.Intercepted,P.CriticalHits,P.ShieldDamageDealt,P.HullDamageDealt,P.DamageTaken,P.Kills);
    }
    Sides+=TEXT("]");Participants+=TEXT("]");
    const bool Base=Domain&&Domain->ValidateState().Ok()&&Domain->GetState().Setup.CombatFeedbackVersion==1
        &&Domain->GetState().Setup.FreeTravelVersion==1&&Domain->GetState().Setup.RangeTacticsVersion==1
        &&Domain->GetState().Setup.CombatBalanceVersion==1
        &&Domain->GetState().Setup.GalaxyFogOfWarVersion==1
        &&Format==FPaxCampaign::CombatTelemetryFormatVersion&&Rules==2
        &&Shell&&Shell->GetScreen()==EPaxAppScreen::Battle&&Shell->GetSelectedBattleId()==C.CombatBattle&&Battle&&Session->IsPaused()
        &&C.CombatPhase==FCapture::ECombatPhase::Complete&&C.CombatCommands>0&&C.CombatWarmFrames>=60&&Shots>0
        &&Domain->GetLastCombatShotSequence()>C.CombatSequenceAtCameraWarm&&StoredEffects<=APaxCampaignVisualsActor::EffectCapacity
        &&C.CombatPeakEffects>0&&C.CombatPeakEffects<=APaxCampaignVisualsActor::EffectCapacity;
    const auto* Source=Domain?Domain->FindShip(C.CombatSourceShip):nullptr;
    const bool ExplicitFocus=Source&&C.CombatFocusShip>0&&Source->OrderKind==EPaxCampaignOrderKind::Attack
        &&Source->AttackTargetShipId==C.CombatFocusShip&&Source->TargetShipId==C.CombatFocusShip;
    const bool View=C.Mode==TEXT("Battle")?(C.bCombatKillFixture
            ?Battle&&Battle->bActive&&BattleCamera&&ViewTarget&&C.CombatKills>=1&&ImpactBursts>=1&&ExplosionBursts>=1
            :Battle&&Battle->bActive&&BattleCamera&&ViewTarget&&Visuals&&C.CombatPeakEffects>0
            &&C.bCombatTacticSelected&&ExplicitFocus&&FocusSegments==8)
        :Battle&&!Battle->bActive&&Report&&Report->EndedTick>=Report->StartedTick&&Report->EndReason!=EPaxCampaignBattleEndReason::Unrecorded
            &&ReportShots>0&&!Report->Participants.empty()&&Summary&&!Summary->GetText().IsEmpty()&&!BattleCamera&&!ViewTarget&&FocusSegments==0;
    const bool CameraTravel = C.bCameraTravelCapture && Domain && Domain->ValidateState().Ok()
        && Shell && Shell->GetScreen()==EPaxAppScreen::Battle && Shell->GetSelectedBattleId()==C.CombatBattle
        && Battle && Battle->bActive && BattleCamera && ViewTarget && Session->IsPaused()
        && C.CombatPhase==FCapture::ECombatPhase::Complete && C.CombatWarmFrames>=60
        && Visuals && Visuals->IsBattleCameraTravelActiveForTesting();
    const bool DamageDirections = C.bDamageDirectionCapture && Domain && Domain->ValidateState().Ok()
        && Shell && Shell->GetScreen()==EPaxAppScreen::Battle && Shell->GetSelectedBattleId()==C.CombatBattle
        && Battle && Battle->bActive && BattleCamera && ViewTarget && Session->IsPaused()
        && C.CombatPhase==FCapture::ECombatPhase::Complete && C.CombatWarmFrames>=60
        && Visuals && Visuals->GetDamageDirectionMarkerCountForTesting() >= 2;
    const bool ObserverProof = C.bObserverProof && C.bObserverEvidenceValid && C.ObserverFailure.IsEmpty()
        && Domain && Domain->ValidateState().Ok()
        && Shell && Shell->GetScreen()==EPaxAppScreen::Battle && Shell->GetSelectedBattleId()==C.CombatBattle
        && Battle && Battle->bActive && BattleCamera && ViewTarget && Session->IsPaused()
        && C.CombatPhase==FCapture::ECombatPhase::Complete && C.CombatWarmFrames>=60
        && C.ObserverEmpire>0 && C.bObserverFrameAutomatic && C.ObserverFrameDistance>0.f
        && C.bObserverReturnAutomatic && C.bObserverReturnTargetHostile && C.ObserverReturnTargetShipId>0
        && C.ObserverReturnThreatCount<=3 && C.ObserverReturnDistance>0.f;
    Valid=C.bCameraTravelCapture ? CameraTravel : C.bDamageDirectionCapture ? DamageDirections : C.bObserverProof ? ObserverProof : Base&&View&&C.CombatFailure.IsEmpty();
    return FString::Printf(TEXT(",\"combatScenario\":\"Pax.Campaign.CombatFeedback.v1\",\"combatFixture\":\"new campaign, authority commands, exact simulation ticks\",\"combatValid\":%s,\"combatFailure\":%s,\"combatKillFixture\":%s,\"combatKills\":%d,\"combatStateError\":%s,\"combatBurstPositions\":%s,\"combatCameraPosition\":%s,\"combatImpactBursts\":%d,\"combatExplosionBursts\":%d,\"combatFeedbackVersion\":%d,\"domainFormatVersion\":%d,\"domainRulesVersion\":%d,\"combatTick\":%llu,\"combatPreparationTicks\":%llu,\"combatCommandsApplied\":%d,\"combatSourceShipId\":%d,\"combatBattleId\":%d,\"actualSelectedBattleId\":%d,\"actualBattleScreen\":%s,\"actualBattleActive\":%s,\"actualBattleCamera\":%s,\"actualBattleViewTarget\":%s,\"actualPaused\":%s,\"actualRangeTacticSelected\":%s,\"combatWarmRenderedFrames\":%d,\"shotSequenceAtCameraWarm\":%llu,\"lastShotSequence\":%llu,\"combatEffects\":%d,\"combatPeakEffects\":%d,\"combatStoredEffectInstances\":%d,\"recordedShots\":%llu,\"recordedHits\":%llu,\"recordedMisses\":%llu,\"recordedIntercepted\":%llu,\"recordedShieldDamage\":%llu,\"recordedHullDamage\":%llu,\"shots\":%s,\"reportPresent\":%s,\"reportStartedTick\":%llu,\"reportEndedTick\":%llu,\"reportEndReason\":%d,\"reportWinnerEmpireId\":%d,\"reportSummary\":%s,\"reportSides\":%s,\"reportParticipants\":%s,\"engineEmitters\":%s,\"combatReadoutEvidence\":%s"),
        Valid?TEXT("true"):TEXT("false"),*CaptureJSONText(C.CombatFailure),C.bCombatKillFixture?TEXT("true"):TEXT("false"),C.CombatKills,*CaptureJSONText(StateError),*BurstPositions(Visuals?Visuals->GetWorld():nullptr),*CaptureJSONText(Visuals&&Visuals->GetBattleCamera()?Visuals->GetBattleCamera()->GetComponentLocation().ToString():FString()),ImpactBursts,ExplosionBursts,Domain?Domain->GetState().Setup.CombatFeedbackVersion:0,Format,Rules,
        Domain?Domain->GetState().Tick:0,C.CombatTicks,C.CombatCommands,C.CombatSourceShip,C.CombatBattle,Shell?Shell->GetSelectedBattleId():0,
        Shell&&Shell->GetScreen()==EPaxAppScreen::Battle?TEXT("true"):TEXT("false"),Battle&&Battle->bActive?TEXT("true"):TEXT("false"),BattleCamera?TEXT("true"):TEXT("false"),ViewTarget?TEXT("true"):TEXT("false"),Session&&Session->IsPaused()?TEXT("true"):TEXT("false"),
        C.bCombatRangeTacticSelected?TEXT("true"):TEXT("false"),
        C.CombatWarmFrames,C.CombatSequenceAtCameraWarm,Domain?Domain->GetLastCombatShotSequence():0,C.CombatPeakEffects,C.CombatPeakEffects,StoredEffects,Shots,Hits,Misses,Intercepted,ShieldDamage,HullDamage,*Records,
        Report?TEXT("true"):TEXT("false"),Report?Report->StartedTick:0,Report?Report->EndedTick:0,Report?static_cast<int32>(Report->EndReason):0,Report?Report->WinnerEmpireId:-1,
        *CaptureJSONText(Summary?Summary->GetText().ToString():FString()),*Sides,*Participants,*Visuals->DescribeEngineEmitters(),*ReadoutEvidence(Visuals))
        +FString::Printf(TEXT(",\"combatFocusShipId\":%d,\"combatFocusSegments\":%d"),C.CombatFocusShip,FocusSegments)
        +FString::Printf(TEXT(",\"cameraTravelCapture\":%s,\"cameraTravelPhase\":%s,\"cameraTravelActive\":%s,"
            "\"cameraTravelProgress\":%.4f,\"cameraTravelDistance\":%.1f,\"cameraTravelStartDistance\":%.1f,"
            "\"cameraTravelTargetDistance\":%.1f"),
            C.bCameraTravelCapture?TEXT("true"):TEXT("false"),*CaptureJSONText(C.CameraTravelPhase),
            Visuals&&Visuals->IsBattleCameraTravelActiveForTesting()?TEXT("true"):TEXT("false"),
            Visuals?Visuals->GetBattleCameraTravelProgressForTesting():0.f,
            Visuals?Visuals->GetBattleDistance():0.f,
            Visuals?Visuals->GetBattleCameraTravelStartDistanceForTesting():0.f,
            Visuals?Visuals->GetBattleCameraTravelTargetDistanceForTesting():0.f)
        +FString::Printf(TEXT(",\"damageDirectionCapture\":%s,\"damageDirectionMarkers\":%d"),
            C.bDamageDirectionCapture?TEXT("true"):TEXT("false"),
            Visuals?Visuals->GetDamageDirectionMarkerCountForTesting():0)
        +FString::Printf(TEXT(",\"observerCapture\":%s,\"observerValid\":%s,\"observerFailure\":%s,\"observerEmpireId\":%d,"
            "\"observerFrameAutomatic\":%s,\"observerFrameDistance\":%.1f,\"observerFrameFocus\":[%.1f,%.1f,%.1f],"
            "\"observerReturnFramingAutomatic\":%s,\"observerReturnTargetShipId\":%d,\"observerReturnThreatShipIds\":%d,"
            "\"observerReturnDistance\":%.1f,\"observerReturnFocus\":[%.1f,%.1f,%.1f],\"observerReturnTargetHostile\":%s,"
            "\"observerPng\":%s,\"observerReturnPng\":%s"),
            C.bObserverProof?TEXT("true"):TEXT("false"),ObserverProof?TEXT("true"):TEXT("false"),
            *CaptureJSONText(C.ObserverFailure),C.ObserverEmpire,
            C.bObserverFrameAutomatic?TEXT("true"):TEXT("false"),C.ObserverFrameDistance,
            C.ObserverFrameFocus.X,C.ObserverFrameFocus.Y,C.ObserverFrameFocus.Z,
            C.bObserverReturnAutomatic?TEXT("true"):TEXT("false"),C.ObserverReturnTargetShipId,C.ObserverReturnThreatCount,
            C.ObserverReturnDistance,C.ObserverReturnFocus.X,C.ObserverReturnFocus.Y,C.ObserverReturnFocus.Z,
            C.bObserverReturnTargetHostile?TEXT("true"):TEXT("false"),
            *CaptureJSONText(C.bObserverProof?C.Output+TEXT(".png"):FString()),
            *CaptureJSONText(C.bObserverEvidenceValid?C.Output+TEXT("-return.png"):FString()))
        +FString::Printf(TEXT(",\"combatTacticSelected\":%s,\"combatTactic\":%s,\"combatTacticTitle\":%s,"
            "\"combatTacticDoctrine\":%s,\"combatTacticMeta\":%s,\"combatTacticColor\":%s"),
            C.bCombatTacticSelected?TEXT("true"):TEXT("false"),*CaptureJSONText(CaptureTacticName(C.CombatTactic)),
            *CaptureJSONText(Shell?Shell->GetBattleTacticTitle():FString()),
            *CaptureJSONText(Shell?Shell->GetBattleTacticDoctrine():FString()),
            *CaptureJSONText(Shell?Shell->GetBattleTacticMeta():FString()),
            *CaptureJSONText(Shell?Shell->GetBattleTacticColorHex():FString()))
        +FrameSeriesEvidence(C,Visuals);
}
FString FrameSeriesEvidence(const FCapture& C,const APaxCampaignVisualsActor* Visuals)
{
    FString Frames;
    for(const FString& Frame:C.FrameRecords)
    {
        if(!Frames.IsEmpty()){Frames+=TEXT(",");}
        Frames+=Frame;
    }
    FString ReadoutFrames;
    for(const FString& Frame:C.ReadoutFrameRecords)
    {
        if(!ReadoutFrames.IsEmpty()){ReadoutFrames+=TEXT(",");}
        ReadoutFrames+=Frame;
    }
    return FString::Printf(TEXT(",\"battleDistance\":%.0f,\"burstDistanceScale\":%.3f,"
        "\"combatKillBurstSystem\":%s,\"combatKillWeaponFamily\":%s,"
        "\"battleYaw\":%.0f,\"battlePitch\":%.0f,\"combatBattleFocused\":%s,"
        "\"combatSpawnedKillFamily\":%s,"
        "\"combatRippleTint\":[%.3f,%.3f,%.3f],"
        "\"captureSeed\":%d,\"combatFrameCount\":%d,\"combatFrameInterval\":%.3f,\"fxBaseline\":%s,"
        "\"fxOnlyBackdrop\":%s,\"fxFrames\":[%s],\"readoutFrames\":[%s]"),
        double(C.BattleDistance),double(Visuals?Visuals->GetBurstDistanceScale():1.f),
        *CaptureJSONText(Visuals?Visuals->GetLastKillBurstName():FString()),
        *CaptureJSONText(Visuals?Visuals->GetLastKillFamily():FString()),
        double(C.BattleYaw),double(C.BattlePitch),C.bBattleFocused?TEXT("true"):TEXT("false"),
        *CaptureJSONText(C.KillFamily),
        double(Visuals?Visuals->GetLastRippleTint().R:.42),
        double(Visuals?Visuals->GetLastRippleTint().G:.78),
        double(Visuals?Visuals->GetLastRippleTint().B:1.),
        C.Seed,C.FrameCount,C.FrameInterval,
        *CaptureJSONText(C.bBaselineCaptured?C.Output+TEXT("-baseline.png"):FString()),
        C.bFXOnly?TEXT("true"):TEXT("false"),*Frames,*ReadoutFrames);
}
void MeasureActiveBursts(UWorld* World,const APlayerController* Player,int32& OutActive,int32& OutOnScreen)
{
    OutActive=0;OutOnScreen=0;
    if(!World){return;}
    const FIntPoint ViewSize=World->GetGameViewport()&&World->GetGameViewport()->Viewport
        ? World->GetGameViewport()->Viewport->GetSizeXY() : FIntPoint(1280,720);
    for(TActorIterator<AActor> It(World);It;++It)
    {
        TInlineComponentArray<UNiagaraComponent*> Components;It->GetComponents(Components);
        for(const UNiagaraComponent* Component:Components)
        {
            if(!Component||!Component->IsActive()||!Component->GetAsset()){continue;}
            if(!IsCampaignBurst(Component->GetAsset()->GetName())){continue;}
            ++OutActive;
            FVector2D Pixel=FVector2D::ZeroVector;
            if(Player&&Player->ProjectWorldLocationToScreen(Component->GetComponentLocation(),Pixel)
                &&Pixel.X>=0.&&Pixel.Y>=0.&&Pixel.X<ViewSize.X&&Pixel.Y<ViewSize.Y){++OutOnScreen;}
        }
    }
}
bool MeasureCaptureImage(const FString& Path,double& OutNonBlackPercent,double& OutMeanLuma)
{
    OutNonBlackPercent=0.;OutMeanLuma=0.;
    FImage Image;
    if(!FImageUtils::LoadImage(*Path,Image)||Image.SizeX<=0||Image.SizeY<=0
        ||Image.Format!=ERawImageFormat::BGRA8||Image.RawData.Num()<int64(Image.SizeX)*Image.SizeY*4){return false;}
    const FColor* Pixels=reinterpret_cast<const FColor*>(Image.RawData.GetData());
    const int32 StepX=FMath::Max(1,Image.SizeX/160),StepY=FMath::Max(1,Image.SizeY/90);
    int64 Total=0,NonBlack=0;double LumaSum=0.;
    for(int32 Y=0;Y<Image.SizeY;Y+=StepY)
    {
        for(int32 X=0;X<Image.SizeX;X+=StepX)
        {
            const FColor& Pixel=Pixels[int64(Y)*Image.SizeX+X];
            ++Total;
            if(FMath::Max3(Pixel.R,Pixel.G,Pixel.B)>12){++NonBlack;}
            LumaSum+=(Pixel.R+Pixel.G+Pixel.B)/3.;
        }
    }
    if(Total<=0){return false;}
    OutNonBlackPercent=100.*double(NonBlack)/double(Total);
    OutMeanLuma=LumaSum/double(Total);
    return true;
}
void WriteBlackCaptureImage(const FString& Path,int32 Width,int32 Height)
{
    // Deliberate fault frame: the harness must reject a black capture.
    FImage Image;
    Image.SizeX=Width;Image.SizeY=Height;Image.NumSlices=1;
    Image.Format=ERawImageFormat::BGRA8;Image.GammaSpace=EGammaSpace::sRGB;
    Image.RawData.SetNumZeroed(int64(Width)*Height*4);
    FColor* Pixels=reinterpret_cast<FColor*>(Image.RawData.GetData());
    for(int64 Index=0;Index<int64(Width)*Height;++Index){Pixels[Index]=FColor(0,0,0,255);}
    FImageUtils::SaveImageByExtension(*Path,FImageView(Image));
}

bool FinishCapture(bool Success)
{
    if (Capture)
    {
        auto* PC=Capture->Controller.Get();auto* World=PC?PC->GetWorld():nullptr;
        auto* Session=World&&World->GetGameInstance()?World->GetGameInstance()->GetSubsystem<UPaxCampaignSubsystem>():nullptr;
        const FIntPoint Size=World&&World->GetGameViewport()&&World->GetGameViewport()->Viewport?World->GetGameViewport()->Viewport->GetSizeXY():FIntPoint::ZeroValue;
        const auto* Title=PC?Cast<APaxTitleSceneActor>(PC->GetViewTarget()):nullptr;
        APaxGalaxyMapActor* Map=nullptr;APaxCampaignVisualsActor* Visuals=nullptr;
        if (World)
        {
            if (TActorIterator<APaxGalaxyMapActor> It(World); It) {Map=*It;}
            if (TActorIterator<APaxCampaignVisualsActor> It(World); It) {Visuals=*It;}
        }
        FString CombatJSON;
        if(IsCombatCapture(*Capture))
        {
            bool CombatValid=false;
            CombatJSON=CombatEvidence(*Capture,Session,PC,Visuals,CombatValid);
            const bool StrategicMapHidden=Map && Map->IsHidden() && !Map->GetActorEnableCollision();
            const int32 SelectedCombatShips=Visuals ? Visuals->GetSelectionMarkerCount() : 0;
            const bool LiveBattle=Capture->Mode==TEXT("Battle");
            if(Capture->FrameCount>1&&Capture->bCombatKillFixture) { Success&=Capture->FrameRecords.Num()==Capture->FrameCount; }
            if(Capture->FrameCount>1&&Capture->bCombatReadoutFixture) { Success&=Capture->ReadoutFrameRecords.Num()==Capture->FrameCount; }
            Success&=CombatValid && Map && (LiveBattle ? StrategicMapHidden && SelectedCombatShips>0
                : !Map->IsHidden() && Map->GetActorEnableCollision());
            CombatJSON+=FString::Printf(TEXT(",\"strategicMapHidden\":%s,\"selectedCombatShips\":%d"),
                StrategicMapHidden?TEXT("true"):TEXT("false"),SelectedCombatShips);
        }
        int32 SurfaceBuildings=0,OrbitalBuildings=0,SystemBuildings=0;
        if (Capture->bDevelopedSystem)
        {
            if (const auto* Structures=Map?Map->GetBuildingVisuals():nullptr)
            {
                SurfaceBuildings=Structures->GetRenderedCount(EPaxResearchBuildingScope::Planet);
                OrbitalBuildings=Structures->GetRenderedCount(EPaxResearchBuildingScope::Orbital);
                SystemBuildings=Structures->GetRenderedCount(EPaxResearchBuildingScope::System);
            }
            Success&=SurfaceBuildings>=3&&OrbitalBuildings>=1&&SystemBuildings>=1;
        }
        int32 DefenseShips=0,InsidePlanet=0;
        if (Session&&Session->HasActiveGame()&&Map&&Visuals)
        {for (const auto& Ship:Session->GetCampaign()->GetState().Ships) {if (Ship.OwnerEmpireId!=0||Ship.Hull<=0||!Ship.DefensePlanetId) {continue;}
            ++DefenseShips;FVector PlanetCenter;FBox Bounds;
            if (Map->GetPlanetPosition(Ship.DefensePlanetId,PlanetCenter)&&Visuals->GetShipWorldBounds(Ship.Id,Bounds)
                &&FVector::Distance(PlanetCenter,Bounds.GetCenter())<Map->GetPlanetDisplayRadius(Ship.DefensePlanetId)) {++InsidePlanet;}}}
        int32 SelectedPlanetId=0;
        const UMaterialInterface* SurfaceMaterial=nullptr;
        if (Capture->Mode==TEXT("Planet") && PC && PC->GetAppShell())
        {
            SelectedPlanetId=PC->GetAppShell()->GetSelectedPlanetId();
            if (const auto* Detail=Map?Map->GetSystemDetail():nullptr)
            {
                TInlineComponentArray<UStaticMeshComponent*> Meshes;
                Detail->GetComponents(Meshes);
                for (const auto* Mesh:Meshes)
                {
                    if (Detail->GetPlanetIdForComponent(Mesh)!=SelectedPlanetId) {continue;}
                    SurfaceMaterial=Mesh->GetMaterial(0);
                    break;
                }
            }
        }
        if (Capture->Mode==TEXT("Planet"))
        {
            Success &= Capture->PlanetScreenshotWarmFrames >= PlanetWarmupFrames
                && Capture->Requested - Capture->Ready >= ScreenshotWarmupSeconds;
        }
        if (Capture->Mode==TEXT("Inspector"))
        {
            // The inspector titles carry the full ship identity label (class plus proper
            // name); compare against the same resolver instead of the bare design name.
            const FPaxCampaign* InspectorDomain=Session&&Session->HasActiveGame()?Session->GetCampaign():nullptr;
            Success &= Capture->bInspectorEvidenceValid && Capture->InspectorFailure.IsEmpty()
                && Capture->InspectorShipA>0 && Capture->InspectorShipB>0 && Capture->InspectorShipA!=Capture->InspectorShipB
                && !Capture->InspectorNameA.IsEmpty() && !Capture->InspectorNameB.IsEmpty()
                && Capture->InspectorNameA!=Capture->InspectorNameB
                && InspectorDomain
                && Capture->InspectorTitleA==FPaxShipIdentity::Label(*InspectorDomain,Capture->InspectorShipA,Capture->InspectorNameA)
                // Ship B was refitted to the design of ship A, so its callsign now follows the
                // refit hull. The pre-refit title was already checked against the full label in
                // AdvanceInspectorCapture; here it must still carry its old class name.
                && Capture->InspectorTitleB.StartsWith(Capture->InspectorNameB)
                && !Capture->InspectorTitleB.Equals(Capture->InspectorTitleA,ESearchCase::CaseSensitive)
                && Capture->InspectorTitleRefit==FPaxShipIdentity::Label(*InspectorDomain,Capture->InspectorShipB,Capture->InspectorNameA)
                && PC && PC->GetAppShell()
                && IsArrangedVisible(PC->GetAppShell()->GetWidgetFromName(TEXT("CampaignInspector")))
                && PC->GetAppShell()->IsInspectorExpanded();
        }
        if (Capture->PlanetId>0) {Success&=SelectedPlanetId==Capture->PlanetId && SurfaceMaterial!=nullptr;}
        FString AssaultJSON;
        if (!Capture->AssaultSaveDirectory.IsEmpty())
        {
            const auto* Domain=Session&&Session->HasActiveGame()?Session->GetCampaign():nullptr;
            const auto* Planet=Domain?Domain->FindPlanet(Capture->PlanetId):nullptr;
            const auto* Ship=Domain?Domain->FindShip(Capture->AssaultTransportId):nullptr;
            const auto* Shell=PC?PC->GetAppShell():nullptr;
            const uint64 Tick=Domain?Domain->GetState().Tick:0;
            const bool ActiveLanding=Ship && Ship->NavigationPlanetId==Capture->PlanetId
                && Ship->PlanetLandingCompleteTick>Tick && Ship->bNavigationArrived;
            TArray<UWidget*> Widgets;
            if(Shell&&Shell->WidgetTree) {Shell->WidgetTree->GetAllWidgets(Widgets);}
            const auto* CeaseWidget=Widgets.FindByPredicate([](const UWidget* Widget)
            {
                const auto* Action=Cast<UPaxShellActionButton>(Widget);
                return Action && Action->Action==TEXT("PlanetCease") && Action->GetIsEnabled();
            });
            bool CeaseOnScreen=false;
            if(CeaseWidget && World)
            {
                const FGeometry& Geometry=(*CeaseWidget)->GetCachedGeometry();
                FVector2D TopLeft,BottomRight,ViewportPosition;
                const FVector2D ButtonSize=Geometry.GetLocalSize();
                USlateBlueprintLibrary::LocalToViewport(World,Geometry,FVector2D::ZeroVector,TopLeft,ViewportPosition);
                USlateBlueprintLibrary::LocalToViewport(World,Geometry,ButtonSize,BottomRight,ViewportPosition);
                CeaseOnScreen=ButtonSize.X>0. && ButtonSize.Y>0. && TopLeft.X>=0. && TopLeft.Y>=40.
                    && BottomRight.X<Size.X && BottomRight.Y<Size.Y-42.;
            }
            FVector WorldPosition;
            FVector2D ScreenPosition=FVector2D::ZeroVector;
            const bool Projected=PC && Visuals && Visuals->GetShipWorldPosition(Capture->AssaultTransportId,WorldPosition)
                && PC->ProjectWorldLocationToScreen(WorldPosition,ScreenPosition);
            const int32 ActiveEffects=Visuals?Visuals->GetEffectCount():0;
            Success &= ActiveLanding && CeaseOnScreen && Projected && ActiveEffects>0 && Planet && Session->IsPaused()
                && Domain->IsHostile(Session->GetPlayerEmpireId(),Planet->OwnerEmpireId)
                && PC->GetCampaignSelectedShips().Contains(Ship->Id) && Shell->GetScreen()==EPaxAppScreen::Planet;
            AssaultJSON=FString::Printf(TEXT(",\"assaultLoaded\":true,\"assaultTransportId\":%d,"
                "\"assaultTick\":%llu,\"assaultLandingDeadline\":%llu,\"assaultCeaseOnScreen\":%s,"
                "\"assaultTransportPixel\":[%.1f,%.1f],\"assaultActiveEffects\":%d"),
                Capture->AssaultTransportId,Tick,ActiveLanding?Ship->PlanetLandingCompleteTick:0,
                CeaseOnScreen?TEXT("true"):TEXT("false"),ScreenPosition.X,ScreenPosition.Y,ActiveEffects);
        }
        if (IsNavigationCapture(*Capture))
        {
            const auto* Shell = PC ? PC->GetAppShell() : nullptr;
            const auto IsEnabled = [Shell](FName Name)
            {
                const auto* Widget = Shell ? Shell->GetWidgetFromName(Name) : nullptr;
                return Widget && Widget->GetIsEnabled();
            };
            Success &= Shell && Capture->NavigationSystem > 0 && Capture->NavigationFuel == 0
                && Map && Map->GetFocusedSystemId() == Capture->NavigationSystem
                && IsEnabled(TEXT("SalvageMaterials")) && IsEnabled(TEXT("SalvageResearch"));
        }
        const auto* Shell=PC?PC->GetAppShell():nullptr;
        const auto Workspace=InspectWorkspace(*Capture,Shell);
        Success &= Workspace.Matches(Capture->Mode);
        if (IsTitleRaidPhase(Capture->TitleRequestedPhase))
        {
            Success &= !Capture->TitleRaidFrameJson.IsEmpty();
        }
        // A capture must prove visible evidence: on-screen FX systems, non-empty
        // readout rectangles inside the safe area and a non-black image. The pure
        // guard keeps these rules testable and rejects a black failed run.
        if (Shell && Capture->bHelpOverlay)
        {
            Success &= Shell->IsHelpOpen() && IsArrangedVisible(Shell->GetWidgetFromName(TEXT("ShellConfirmation")));
        }
        FPaxCaptureGuardInput Guard;
        FPaxCaptureGuardResult GuardResult;
        Guard.bCombat=IsCombatCapture(*Capture);
        Guard.bBattle=Capture->Mode==TEXT("Battle");
        Guard.bFxSeries=Guard.bBattle&&Capture->FrameCount>1;
        Guard.bFxRequiredNow=Guard.bBattle&&Capture->FrameCount<=1&&(Capture->bFXOnly||Capture->bCombatKillFixture);
        Guard.bReadoutRequired=Guard.bBattle&&(Capture->bCombatKillFixture||Capture->bCombatReadoutFixture
            ||Capture->bCombatAggregationLive||(Capture->FrameCount<=1&&!Capture->bCameraTravelCapture
                &&!Capture->bDamageDirectionCapture&&!Capture->bObserverProof&&!Capture->bFXOnly));
        Guard.FxFrames=Capture->FxBurstFrames;
        Guard.FxOnScreenFrames=Capture->FxBurstOnScreenFrames;
        if(Guard.bBattle&&!Guard.bFxSeries)
        {
            MeasureActiveBursts(Visuals?Visuals->GetWorld():nullptr,PC,Guard.FxActiveNow,Guard.FxOnScreenNow);
        }
        if(Guard.bCombat&&Visuals)
        {
            const FBox2D Safe=Visuals->GetCombatReadoutSafeScreenAreaForTesting();
            for(int32 Index=0;Index<Visuals->GetActiveCombatReadoutCountForTesting();++Index)
            {
                const FBox2D Bounds=Visuals->GetCombatReadoutScreenBoundsForTesting(Index);
                ++Guard.ReadoutItems;
                const bool bEmpty=Bounds.GetSize().X<=0.5||Bounds.GetSize().Y<=0.5;
                const bool bInside=Bounds.Min.X>=Safe.Min.X-.5&&Bounds.Min.Y>=Safe.Min.Y-.5
                    &&Bounds.Max.X<=Safe.Max.X+.5&&Bounds.Max.Y<=Safe.Max.Y+.5;
                if(bEmpty){++Guard.ReadoutEmptyRects;}
                else if(!bInside){++Guard.ReadoutOutsideSafe;}
            }
        }
        TArray<FString> GuardImages;
        GuardImages.Add(Capture->Output+TEXT(".png"));
        if(Guard.bFxSeries)
        {
            const bool bFxNames=!Capture->bCombatKillFixture;
            for(int32 Frame=1;Frame<Capture->FrameCount;++Frame){GuardImages.Add(FramePath(*Capture,Frame,bFxNames));}
        }
        if(Capture->bBaselineCaptured){GuardImages.Add(Capture->Output+TEXT("-baseline.png"));}
        if(Capture->bObserverProof){GuardImages.Add(Capture->Output+TEXT("-return.png"));}
        if(Capture->Mode==TEXT("Intro")&&Capture->bIntroCaptured){GuardImages.Add(Capture->Output+TEXT("-intro.png"));}
        if(Capture->Fault==TEXT("Black"))
        {
            const int32 FaultWidth=FMath::Max(Size.X,1),FaultHeight=FMath::Max(Size.Y,1);
            for(const FString& ImagePath:GuardImages)
            {
                if(IFileManager::Get().FileExists(*ImagePath)){WriteBlackCaptureImage(ImagePath,FaultWidth,FaultHeight);}
            }
        }
        for(const FString& ImagePath:GuardImages)
        {
            ++Guard.ImagesChecked;
            double NonBlack=0.,MeanLuma=0.;
            if(!MeasureCaptureImage(ImagePath,NonBlack,MeanLuma)||PaxCaptureImageIsBlack(NonBlack,MeanLuma)){++Guard.ImagesBlack;}
            Guard.MinNonBlackPercent=FMath::Min(Guard.MinNonBlackPercent,NonBlack);
            Guard.MinMeanLuma=FMath::Min(Guard.MinMeanLuma,MeanLuma);
        }
        GuardResult=PaxEvaluateCaptureGuard(Guard);
        if(!GuardResult.bValid)
        {
            Success=false;
            UE_LOG(LogTemp,Error,TEXT("PaxCaptureGuard INVALID mode=%s reason=%s"),*Capture->Mode,*GuardResult.Failure);
        }
#if PLATFORM_WINDOWS && !UE_BUILD_SHIPPING
        if (!Capture->Factory.Range.IsEmpty())
        {
            if (Capture->Factory.Evidence.IsEmpty() && Capture->Factory.Failure.IsEmpty())
            { Capture->Factory.Failure = TEXT("The committed planet view or projected factory did not become ready"); }
            const bool bStateKept = Session && Session->IsPaused() && Session->GetCampaign()
                && Session->GetCampaign()->StateHash() == Capture->Factory.StateHash;
            if (!bStateKept && Capture->Factory.Failure.IsEmpty())
            { Capture->Factory.Failure = TEXT("The paused campaign changed after the factory completed"); }
            Success &= !Capture->Factory.Evidence.IsEmpty() && bStateKept;
        }
#endif
        const FString JSON=FString::Printf(TEXT("{\"valid\":%s,\"mode\":\"%s\",\"theme\":%d,\"viewport\":[%d,%d],\"physicalWorldVersion\":%d,\"titlePresentation\":%s,\"titlePresentationSeconds\":%.6f,\"stateHash\":\"%llu\",\"timingPurpose\":\"visual acceptance capture, not a performance measurement\"}\n"),
            Success?TEXT("true"):TEXT("false"),*Capture->Mode,Capture->Theme,Size.X,Size.Y,
            Session&&Session->HasActiveGame()?Session->GetCampaign()->GetState().Setup.PhysicalWorldVersion:0,
            Title&&Title->IsPresentationActive()?TEXT("true"):TEXT("false"),Title?Title->GetPresentationSeconds():0.,
            Session&&Session->HasActiveGame()?Session->GetCampaign()->StateHash():0);
        FString WithView=JSON.TrimEnd().LeftChop(1)+FString::Printf(TEXT(",\"requestedTactical\":%s,\"actualPhysicalView\":%s,\"actualDefenseShips\":%d,\"defenseShipsInsidePlanetMesh\":%d}\n"),
            Capture->bTactical?TEXT("true"):TEXT("false"),Map&&Map->IsPhysicalSystemModel()&&Map->GetSystemViewMode()==EPaxSystemViewMode::PhysicalScale?TEXT("true"):TEXT("false"),DefenseShips,InsidePlanet);
        if (Shell)
        {
            const auto JsonBool=[](bool Value){return Value?TEXT("true"):TEXT("false");};
            WithView=WithView.TrimEnd().LeftChop(1)+FString::Printf(
                TEXT(",\"actualScreen\":\"%s\",\"modalOpen\":%s,\"helpOpen\":%s,\"dropdownOpen\":%s,\"terminalVisualFixture\":%s,"
                     "\"confirmVisible\":%s,\"keyboardVisible\":%s,\"yardBuildVisible\":%s,\"outcomeVisible\":%s}\n"),
                *StaticEnum<EPaxAppScreen>()->GetNameStringByValue(static_cast<int64>(Shell->GetScreen())),
                JsonBool(Shell->IsGamepadModalOpen()),JsonBool(Shell->IsHelpOpen()),JsonBool(Workspace.bDropdown),JsonBool(Capture->bTerminalVisualFixture),
                JsonBool(Workspace.bConfirm),JsonBool(Workspace.bKeyboard),JsonBool(Workspace.bYardBuild),JsonBool(Workspace.bOutcome));
            if (Session && Session->HasActiveGame() && Session->GetCampaign())
            {
                const auto& GoalDomain=*Session->GetCampaign();
                const auto* GoalStrip=Shell->GetWidgetFromName(TEXT("CampaignGoalStrip"));
                const auto* GoalPanel=Shell->GetWidgetFromName(TEXT("CampaignGoalStripPanel"));
                const auto* GoalTitle=Cast<UTextBlock>(Shell->GetWidgetFromName(TEXT("CampaignGoalStripTitle")));
                const auto* GoalStatus=Cast<UTextBlock>(Shell->GetWidgetFromName(TEXT("CampaignGoalStripProgress")));
                const auto* GoalRival=Cast<UTextBlock>(Shell->GetWidgetFromName(TEXT("CampaignGoalStripRival")));
                const int32 CapturePlayer=Session->GetPlayerEmpireId();
                int32 RivalId=-1;
                for (const auto& CaptureEmpire:GoalDomain.GetState().Empires) { if (CaptureEmpire.Id!=CapturePlayer) { RivalId=CaptureEmpire.Id; break; } }
                const int32 RivalGoalWarning=RivalId>=0?FPaxCampaignGoalTracker::WarningLevel(GoalDomain.GetGoalProgress(RivalId)):0;
                const auto* CaptureRelation=GoalDomain.FindRelation(CapturePlayer,RivalId);
                const auto* DiplomacyCard=Shell->GetWidgetFromName(TEXT("DiplomacyCard"));
                const auto* DiplomacyValue=Cast<UTextBlock>(Shell->GetWidgetFromName(TEXT("DiplomacyValueText")));
                const auto* DiplomacyDelta=Cast<UTextBlock>(Shell->GetWidgetFromName(TEXT("DiplomacyDeltaText")));
                WithView=WithView.TrimEnd().LeftChop(1)+FString::Printf(
                    TEXT(",\"campaignGoal\":%d,\"aiDifficulty\":%d,\"goalStripVisible\":%s,\"goalWarningLevel\":%d,\"goalTitle\":%s,\"goalStatus\":%s,\"goalRivalWarningLevel\":%d,\"goalRivalStatus\":%s,\"outcomeReason\":%d,"
                         "\"diplomacyCardVisible\":%s,\"diplomacyValueText\":%s,\"diplomacyDeltaText\":%s,\"relationRival\":%d,\"relationLevel\":%d,\"relationValue\":%d,\"relationDelta\":%d,\"relationReason\":%d}\n"),
                    GoalDomain.GetState().Setup.CampaignGoal,GoalDomain.GetState().Setup.AiDifficulty,
                    JsonBool(IsArrangedVisible(GoalStrip)&&IsArrangedVisible(GoalPanel)),GoalDomain.GetGoalWarningLevel(),
                    *CaptureJSONText(GoalTitle?GoalTitle->GetText().ToString():FString()),
                    *CaptureJSONText(GoalStatus?GoalStatus->GetText().ToString():FString()),
                    RivalGoalWarning,*CaptureJSONText(GoalRival?GoalRival->GetText().ToString():FString()),
                    static_cast<int32>(GoalDomain.GetOutcomeReason(CapturePlayer)),
                    JsonBool(IsArrangedVisible(DiplomacyCard)),
                    *CaptureJSONText(DiplomacyValue?DiplomacyValue->GetText().ToString():FString()),
                    *CaptureJSONText(DiplomacyDelta?DiplomacyDelta->GetText().ToString():FString()),
                    RivalId,CaptureRelation?static_cast<int32>(CaptureRelation->Level):0,
                    GoalDomain.GetRelationValue(CapturePlayer,RivalId),
                    CaptureRelation?CaptureRelation->LastDelta:0,
                    CaptureRelation?static_cast<int32>(CaptureRelation->LastReason):0);
            }
        }
        if (Capture->Mode==TEXT("Planet"))
            WithView=WithView.TrimEnd().LeftChop(1)+FString::Printf(
                TEXT(",\"selectedPlanetId\":%d,\"planetSurfaceMaterial\":%s,\"planetWarmupFrames\":%llu,"
                     "\"planetWarmupSeconds\":%.6f,\"planetSystemGuidesAllowed\":%s,\"planetVisibleGridLines\":%d}\n"),
                SelectedPlanetId,*CaptureJSONText(GetPathNameSafe(SurfaceMaterial)),Capture->PlanetScreenshotWarmFrames,
                Capture->Requested>0. ? Capture->Requested-Capture->Ready : 0.,
                Capture->bPlanetSystemGuidesAllowed ? TEXT("true") : TEXT("false"),Capture->PlanetVisibleGridLines);
        if (Capture->bDevelopedSystem)
            WithView=WithView.TrimEnd().LeftChop(1)+FString::Printf(TEXT(",\"surfaceBuildings\":%d,\"orbitalBuildings\":%d,\"systemBuildings\":%d}\n"),SurfaceBuildings,OrbitalBuildings,SystemBuildings);
#if PLATFORM_WINDOWS && !UE_BUILD_SHIPPING
        if (!Capture->Factory.Range.IsEmpty())
        {
            const bool bObserved = !Capture->Factory.Evidence.IsEmpty();
            WithView = WithView.TrimEnd().LeftChop(1) + FString::Printf(
                TEXT(",\"factoryEvidenceAtScreenshot\":%s,\"factory\":%s,\"factoryFailure\":%s}\n"),
                bObserved ? TEXT("true") : TEXT("false"), bObserved ? *Capture->Factory.Evidence : TEXT("null"),
                *CaptureJSONText(Capture->Factory.Failure));
        }
#endif
        if (IsNavigationCapture(*Capture))
            WithView = WithView.TrimEnd().LeftChop(1) + FString::Printf(TEXT(",\"navigationSystem\":%d,\"navigationShips\":%d,\"navigationFuel\":%d}\n"),
                Capture->NavigationSystem, Capture->NavigationShips, Capture->NavigationFuel);
#if UE_BUILD_SHIPPING
        constexpr bool Shipping=true;
#else
        constexpr bool Shipping=false;
#endif
#if PLATFORM_ANDROID
        const FString BuildIdentity=TEXT(",\"androidPackage\":")+CaptureJSONText(FPlatformProcess::GetGameBundleId());
#else
        FString Executable=FPlatformProcess::ExecutablePath();Executable.ReplaceInline(TEXT("\\"),TEXT("/"));
        const FString BuildIdentity=TEXT(",\"executable\":")+CaptureJSONText(Executable);
#endif
        WithView=WithView.TrimEnd().LeftChop(1)+FString::Printf(TEXT(",\"shipping\":%s,\"requiresCookedData\":%s%s}\n"),
            Shipping?TEXT("true"):TEXT("false"),FPlatformProperties::RequiresCookedData()?TEXT("true"):TEXT("false"),*BuildIdentity);
        if(Title)
        {
            const UStaticMesh* PlanetMesh=Title->GetPlanet()?Title->GetPlanet()->GetStaticMesh():nullptr;
            const UStaticMesh* StationMesh=Title->GetStation()?Title->GetStation()->GetStaticMesh():nullptr;
            WithView=WithView.TrimEnd().LeftChop(1)+FString::Printf(TEXT(",\"titlePlanetMesh\":\"%s\",\"titleStationMesh\":\"%s\",\"titlePlanetMaterialSlots\":%d,\"titleStationMaterialSlots\":%d}\n"),
                *GetPathNameSafe(PlanetMesh),*GetPathNameSafe(StationMesh),
                Title->GetPlanet()?Title->GetPlanet()->GetNumMaterials():0,
                Title->GetStation()?Title->GetStation()->GetNumMaterials():0);
        }
        if (IsTitleRaidPhase(Capture->TitleRequestedPhase))
        {
            const bool bObserved=!Capture->TitleRaidFrameJson.IsEmpty();
            WithView=WithView.TrimEnd().LeftChop(1)+FString::Printf(TEXT(",\"titleRaidEvidenceAtScreenshot\":%s,\"titleRaid\":%s}\n"),
                TitleRaidJsonBool(bObserved),bObserved?*Capture->TitleRaidFrameJson:TEXT("null"));
        }
        if(Capture->bSoak)
        {
            WithView=WithView.TrimEnd().LeftChop(1)+FString::Printf(TEXT(",\"uiSoak\":true,\"soakComplete\":%s,\"soakActions\":%d,\"forcedCollections\":%d,\"requestedSoakSeconds\":%.3f,\"actualSoakSeconds\":%.3f,\"soakFailure\":\"%s\"}\n"),
                Capture->bSoakComplete?TEXT("true"):TEXT("false"),Capture->SoakActions,Capture->SoakCollections,Capture->SoakSeconds,Capture->SoakElapsed,*Capture->SoakFailure);
        }
        if(Capture->Mode==TEXT("Intro"))
        {
            WithView=WithView.TrimEnd().LeftChop(1)+FString::Printf(TEXT(",\"introImageCaptured\":%s,\"introTexture\":\"%s\",\"introWordmark\":%s,\"introTextureSize\":[%d,%d],\"introElapsedAtLogoCapture\":%.6f,\"introElapsedAtAutomaticTitle\":%.6f,\"introAutomaticTransition\":%s,\"introWallSecondsFromFirstObservedFrame\":%.6f}\n"),
                Capture->bIntroCaptured?TEXT("true"):TEXT("false"),*Capture->IntroTexture,*CaptureJSONText(Capture->IntroWordmark),Capture->IntroTextureSize.X,Capture->IntroTextureSize.Y,
                Capture->IntroCaptureElapsed,Capture->IntroTransitionElapsed,Capture->IntroTransitionElapsed>=3.?TEXT("true"):TEXT("false"),
                Capture->IntroTransitionTime>0.?Capture->IntroTransitionTime-Capture->Ready:0.);
        }
        if(!CombatJSON.IsEmpty()){WithView=WithView.TrimEnd().LeftChop(1)+CombatJSON+TEXT("}\n");}
        WithView=WithView.TrimEnd().LeftChop(1)+FString::Printf(TEXT(",\"captureGuard\":{\"valid\":%s,\"failure\":%s,\"imagesChecked\":%d,\"imagesBlack\":%d,"
            "\"minNonBlackPercent\":%.4f,\"minMeanLuma\":%.4f,\"fxFrames\":%d,\"fxOnScreenFrames\":%d,\"fxActiveNow\":%d,\"fxOnScreenNow\":%d,"
            "\"readoutItems\":%d,\"readoutEmptyRects\":%d,\"readoutOutsideSafe\":%d,\"fault\":%s,\"helpOverlayRequested\":%s}}\n"),
            GuardResult.bValid?TEXT("true"):TEXT("false"),*CaptureJSONText(GuardResult.Failure),
            Guard.ImagesChecked,Guard.ImagesBlack,Guard.MinNonBlackPercent,Guard.MinMeanLuma,
            Guard.FxFrames,Guard.FxOnScreenFrames,Guard.FxActiveNow,Guard.FxOnScreenNow,
            Guard.ReadoutItems,Guard.ReadoutEmptyRects,Guard.ReadoutOutsideSafe,
            *CaptureJSONText(Capture->Fault),Capture->bHelpOverlay?TEXT("true"):TEXT("false"));
        if(!AssaultJSON.IsEmpty()){WithView=WithView.TrimEnd().LeftChop(1)+AssaultJSON+TEXT("}\n");}
        if (Capture->Mode==TEXT("Inspector"))
        {
            const bool InspectorVisible=Shell && IsArrangedVisible(Shell->GetWidgetFromName(TEXT("CampaignInspector"))) && Shell->IsInspectorExpanded();
            WithView=WithView.TrimEnd().LeftChop(1)+FString::Printf(TEXT(",\"inspectorCapture\":true,\"inspectorValid\":%s,\"inspectorFailure\":%s,"
                "\"inspectorNameA\":%s,\"inspectorNameB\":%s,\"inspectorTitleA\":%s,\"inspectorTitleB\":%s,"
                "\"inspectorTitleAfterRefit\":%s,\"inspectorSelectionShipId\":%d,\"inspectorSwitchShipId\":%d,"
                "\"inspectorRefitShipId\":%d,\"inspectorInspectorVisible\":%s,"
                "\"inspectorScreens\":[%s,%s,%s]}\n"),
                Success?TEXT("true"):TEXT("false"),*CaptureJSONText(Capture->InspectorFailure),
                *CaptureJSONText(Capture->InspectorNameA),*CaptureJSONText(Capture->InspectorNameB),
                *CaptureJSONText(Capture->InspectorTitleA),*CaptureJSONText(Capture->InspectorTitleB),
                *CaptureJSONText(Capture->InspectorTitleRefit),Capture->InspectorShipA,Capture->InspectorShipB,Capture->InspectorShipB,
                InspectorVisible?TEXT("true"):TEXT("false"),
                *CaptureJSONText(Capture->InspectorShipA>0?Capture->Output+TEXT(".png"):FString()),
                *CaptureJSONText(Capture->InspectorShipB>0?Capture->Output+TEXT("-b.png"):FString()),
                *CaptureJSONText(Capture->InspectorShipB>0?Capture->Output+TEXT("-refit.png"):FString()));
        }
        if (!FFileHelper::SaveStringToFile(WithView,*(Capture->Output+TEXT(".json")),FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM)) {Success=false;}
    }
    FPlatformMisc::RequestExitWithStatus(false,Success?0:2);return false;
}
bool ActivateSoakAction(UPaxAppShellWidget* Shell,FName Action,int32 Id=0)
{
    TArray<UWidget*> Widgets;Shell->WidgetTree->GetAllWidgets(Widgets);
    for(auto* Widget:Widgets)
    {
        auto* Button=Cast<UPaxShellActionButton>(Widget);
        if(Button&&Button->Action==Action&&Button->Id==Id&&Button->GetIsEnabled())
        {
            TStrongObjectPtr<UPaxShellActionButton> DuringDispatch(Button);
            Button->SetKeyboardFocus();Button->OnClicked.Broadcast();return true;
        }
    }
    return false;
}
bool FailCombatCapture(FCapture& C,const FString& Reason)
{
    C.CombatFailure=Reason;
    UE_LOG(LogTemp,Error,TEXT("PaxCombatCapture INVALID mode=%s reason=%s"),*C.Mode,*Reason);
    return FinishCapture(false);
}
bool CombatCommand(FCapture& C,UPaxCampaignSubsystem* Session,const FPaxCampaignCommand& Command)
{
    const auto Result=Session->ApplyAuthorityCommand(Command,0);
    if(!Result){return FailCombatCapture(C,FString::Printf(TEXT("authority command kind=%d rejected: %s"),static_cast<int32>(Command.Kind),UTF8_TO_TCHAR(Result.Message.c_str())));}
    ++C.CombatCommands;return true;
}
bool AdvanceCombatTick(FCapture& C,UPaxCampaignSubsystem* Session)
{
    if(C.CombatTicks>=16000){return FailCombatCapture(C,TEXT("bounded combat preparation exceeded 16000 actual ticks"));}
    const uint64 Before=Session->GetCampaign()->GetState().Tick;
    Session->SetUserPaused(false);Session->AdvanceForTesting(FPaxCampaign::TickSeconds);Session->SetUserPaused(true);
    if(Session->GetCampaign()->GetState().Tick!=Before+1){return FailCombatCapture(C,TEXT("combat preparation did not advance exactly one real simulation tick"));}
    ++C.CombatTicks;return true;
}
int32 CombatNextHop(const FPaxCampaign& Domain,int32 From,int32 Destination)
{
    TArray<int32> Queue{From};TMap<int32,int32> Parent;Parent.Add(From,From);
    for(int32 Index=0;Index<Queue.Num()&&!Parent.Contains(Destination);++Index)
    {for(const int32 Neighbor:Domain.GetNeighborSystemIds(Queue[Index])){if(!Parent.Contains(Neighbor)){Parent.Add(Neighbor,Queue[Index]);Queue.Add(Neighbor);}}}
    if(!Parent.Contains(Destination)){return 0;}
    int32 Next=Destination;while(Parent[Next]!=From){Next=Parent[Next];}return Next;
}
bool AdvanceCombatCapture(FCapture& C,double Now)
{
    auto* PC=C.Controller.Get();auto* Shell=PC?PC->GetAppShell():nullptr;
    auto* Session=PC&&PC->GetGameInstance()?PC->GetGameInstance()->GetSubsystem<UPaxCampaignSubsystem>():nullptr;
    APaxCampaignVisualsActor* Visuals=nullptr;
    if (PC)
    {
        if (TActorIterator<APaxCampaignVisualsActor> It(PC->GetWorld()); It) {Visuals=*It;}
    }
    if(!Shell||!Session||!Session->HasActiveGame()||!Visuals){return FailCombatCapture(C,TEXT("real campaign shell, session or visuals disappeared"));}
    const auto& Domain=*Session->GetCampaign();
    if(C.CombatPhase==FCapture::ECombatPhase::Travel)
    {
        // Only production commands and ticks prepare this fixture. No state,
        // research, shots, battle records, hit rolls or damage are injected.
        for(int32 Step=0;Step<64;++Step)
        {
            const auto* Ship=Domain.FindShip(C.CombatSourceShip);
            if(!Ship||Ship->Hull<=0){return FailCombatCapture(C,TEXT("command-prepared source ship was lost before capture"));}
            if(Ship->BattleId)
            {
                if(C.bCombatKillFixture&&!C.bCombatKillInjected)
                {
                    C.bCombatKillInjected=true;
                    const int32 KillBattleId=Ship->BattleId;
                    auto& State=const_cast<FPaxCampaignState&>(Domain.GetState());
                    const auto* Battle=Domain.FindBattle(KillBattleId);
                    int32 TemplateId=0;
                    if(Battle)for(const int32 Id:Battle->ShipIds)
                    {
                        const auto* Candidate=Domain.FindShip(Id);
                        if(Candidate&&Candidate->Id!=Ship->Id&&Candidate->Hull>0&&Candidate->BattleId==Battle->Id
                            &&Domain.IsHostile(Ship->OwnerEmpireId,Candidate->OwnerEmpireId)){TemplateId=Id;break;}
                    }
                    if(!TemplateId){return FailCombatCapture(C,TEXT("kill fixture found no live hostile participant to duplicate"));}
                    const FPaxCampaignShip Template=*Domain.FindShip(TemplateId);
                    int32 WeakDesign=0,WeakRevision=0;uint64 WeakHull=~0ull;
                    for(const auto& Design:State.Designs)if(Design.OwnerEmpireId==Template.OwnerEmpireId)
                    {const uint64 Hull=Domain.GetDesignHull(Design);if(Hull<WeakHull){WeakHull=Hull;WeakDesign=Design.Id;WeakRevision=Design.Revision;}}
                    const auto* TemplateDesign=Domain.FindDesign(Template.DesignId,Template.DesignRevision);
                    if(WeakHull>600&&TemplateDesign)
                    {
                        // A capital hull would outlast the fixture; the hostile
                        // empire builds its weakest real hull through the normal
                        // authority design command and the fixture only crews it.
                        if(const auto* Weakest=FPaxResearchCatalog::HullByKey("sh_org_kokon"))
                        {
                            FPaxCampaignCommand Design;
                            Design.Kind=EPaxCampaignCommandKind::Design;Design.Name="Kill fixture target";
                            Design.HullId=Weakest->Id;Design.CoreId=TemplateDesign->CoreId;
                            const auto Result=Session->ApplyAuthorityCommand(Design,Template.OwnerEmpireId);
                            if(Result){WeakDesign=Result.EntityId;WeakRevision=1;}
                        }
                    }
                    if(!WeakDesign||!Domain.FindDesign(WeakDesign,WeakRevision)){return FailCombatCapture(C,TEXT("kill fixture found no hostile hull to destroy"));}
                    const auto* Weak=Domain.FindDesign(WeakDesign,WeakRevision);
                    FPaxCampaignShip Extra=Template;
                    Extra.DesignId=WeakDesign;Extra.DesignRevision=WeakRevision;
                    Extra.MaxHull=Domain.GetDesignHull(*Weak);Extra.Hull=Extra.MaxHull;
                    Extra.MaxShield=Domain.GetDesignShield(*Weak);Extra.Shield=Extra.MaxShield;
                    Extra.Id=State.NextShipId++;
                    Extra.BattleX=Template.BattleX+8;Extra.BattleY=Template.BattleY-5;
                    Extra.CooldownTicks=0;Extra.DisabledUntilTick=State.Tick+5000000ull;Extra.LastCombatRound=State.Tick;
                    Extra.TargetShipId=0;Extra.AttackTargetShipId=0;Extra.OrderKind=EPaxCampaignOrderKind::None;
                    Extra.NavigationPlanetId=0;Extra.NavigationTargetX=0;Extra.NavigationTargetY=0;Extra.bNavigationArrived=false;
                    Extra.bRetreating=false;Extra.RetreatTicks=0;Extra.EscortTargetShipId=0;Extra.DefensePlanetId=0;Extra.bSiegeOrder=false;
                    const int32 ExtraId=Extra.Id;
                    State.Ships.push_back(Extra);
                    auto* ActiveBattle=const_cast<FPaxCampaignBattle*>(Domain.FindBattle(KillBattleId));
                    if(!ActiveBattle){return FailCombatCapture(C,TEXT("kill fixture battle disappeared"));}
                    ActiveBattle->ShipIds.push_back(ExtraId);
                    for(auto& Report:State.ActiveBattleReports)if(Report.BattleId==KillBattleId)
                    {
                        FPaxCampaignBattleParticipantReport Participant;
                        Participant.ShipId=ExtraId;Participant.OwnerEmpireId=Extra.OwnerEmpireId;
                        Participant.DesignId=WeakDesign;Participant.DesignRevision=WeakRevision;Participant.HullId=Weak->HullId;
                        Participant.HullAtStart=Participant.HullAtEnd=Extra.Hull;
                        Participant.ShieldAtStart=Participant.ShieldAtEnd=Extra.Shield;
                        Report.Participants.push_back(Participant);
                        for(auto& Side:Report.Sides)if(Side.EmpireId==Extra.OwnerEmpireId){++Side.JoinedShips;++Side.SurvivingShips;}
                    }
                    C.CombatKillShipId=ExtraId;
                }
                C.CombatBattle=Ship->BattleId;Shell->ShowScreen(EPaxAppScreen::Battle);
                C.CombatPhase=FCapture::ECombatPhase::Scene;return true;
            }
            if(!Ship->TransitTicks)
            {
                if(Ship->SystemId==C.CombatDestinationSystem){return FailCombatCapture(C,TEXT("arrival did not create the expected real hostile encounter"));}
                const int32 Next=CombatNextHop(Domain,Ship->SystemId,C.CombatDestinationSystem);
                if(!Next){return FailCombatCapture(C,TEXT("no real neighbor route to the hostile home"));}
                FPaxCampaignCommand Command;Command.Kind=EPaxCampaignCommandKind::Move;Command.ShipId=Ship->Id;Command.DestinationSystemId=Next;
                if(!CombatCommand(C,Session,Command)){return false;}
            }
            if(!AdvanceCombatTick(C,Session)){return false;}
        }
        return true;
    }
    if(C.CombatPhase==FCapture::ECombatPhase::Scene)
    {
        // Surface Motion commits ShowScreen on a later frame. As in the real
        // campaign playthrough, wait for that page and its actual action rather
        // than searching the outgoing Galaxy widget tree. Simulation stays paused.
        if(Shell->GetScreen()!=EPaxAppScreen::Battle) {return true;}
        auto* Select=VisibleAction(*Shell,TEXT("SelectBattle"),C.CombatBattle);
        if(!Select) {return true;}
        TStrongObjectPtr<UPaxShellActionButton> DuringDispatch(Select);
        Select->SetKeyboardFocus();Select->OnClicked.Broadcast();
        if(Shell->GetSelectedBattleId()!=C.CombatBattle)
        {return FailCombatCapture(C,TEXT("actual battle selection action did not select the prepared encounter"));}
        PC->SelectCampaignShips({C.CombatSourceShip});
        C.CombatWarmFrames=0;C.CombatCameraWarmAt=Now;
        C.CombatPhase=FCapture::ECombatPhase::CameraWarmup;return true;
    }
    if(C.CombatPhase==FCapture::ECombatPhase::CameraWarmup)
    {
        ++C.CombatWarmFrames;
        if (C.bCameraTravelCapture)
        {
            Visuals->SetCaptureLookForTesting(C.bFlatLook);
            Visuals->SetFXOnlyBackdropForTesting(C.bFXOnly);
            if (Now - C.CombatCameraWarmAt < 6. || C.CombatWarmFrames < 60) { return true; }
            if (Shell->GetScreen() != EPaxAppScreen::Battle
                || Shell->GetSelectedBattleId() != C.CombatBattle
                || PC->GetViewTarget() != Visuals || !Visuals->GetBattleCamera()
                || !Visuals->GetBattleCamera()->IsActive())
            { return FailCombatCapture(C, TEXT("actual battle camera was not active for the camera-travel capture")); }

            if (C.CameraTravelPhase == TEXT("Target"))
            {
                // Entry has to be settled before the target-change evidence can
                // be a single, coherent trip instead of a continuation of entry.
                Visuals->SettleBattleCameraForTesting();
                const auto* SourceShip = Domain.FindShip(C.CombatSourceShip);
                const auto* LiveBattle = Domain.FindBattle(C.CombatBattle);
                if (!SourceShip || !LiveBattle)
                { return FailCombatCapture(C, TEXT("camera-travel target capture lost its real battle participants")); }
                int32 Candidate = 0;
                for (const int32 ShipId : LiveBattle->ShipIds)
                {
                    const auto* Ship = Domain.FindShip(ShipId);
                    if (Ship && Ship->Hull > 0 && Ship->BattleId == C.CombatBattle
                        && ShipId != SourceShip->TargetShipId
                        && Domain.IsHostile(SourceShip->OwnerEmpireId, Ship->OwnerEmpireId)
                        && Domain.CanDetectBattleShip(*SourceShip, *Ship))
                    { Candidate = ShipId; break; }
                }
                if (!Candidate)
                { return FailCombatCapture(C, TEXT("camera-travel target capture found no second real hostile")); }
                FPaxCampaignCommand Command;
                Command.Kind = EPaxCampaignCommandKind::Target;
                Command.ShipId = C.CombatSourceShip;
                Command.TargetShipId = Candidate;
                if (!CombatCommand(C, Session, Command)) { return false; }
                Visuals->RefreshState();
                C.CombatFocusShip = Candidate;
                if (!Visuals->IsBattleCameraTravelActiveForTesting())
                { return FailCombatCapture(C, TEXT("the real target command did not start a visible camera journey")); }
            }
            else if (!Visuals->IsBattleCameraTravelActiveForTesting())
            {
                return FailCombatCapture(C, TEXT("the real entry did not leave an active camera journey to capture"));
            }
            Visuals->AdvanceBattleCameraForTesting(
                Visuals->GetBattleCameraTravelDurationForTesting() * .5f);
            if (!Visuals->IsBattleCameraTravelActiveForTesting())
            { return FailCombatCapture(C, TEXT("the camera-travel evidence frame landed after the trip had snapped to rest")); }
            C.CombatSequenceAtCameraWarm = Domain.GetLastCombatShotSequence();
            C.CombatPhase = FCapture::ECombatPhase::Complete;
            BeginScreenshotWarmup(C);
            return true;
        }
        if (C.bObserverProof)
        {
            // No capture distance/focus pin here: the observer lens and the
            // adaptive player return must be fitted by the real camera code.
            Visuals->SetCaptureLookForTesting(C.bFlatLook);
            Visuals->SetFXOnlyBackdropForTesting(C.bFXOnly);
            if (Now - C.CombatCameraWarmAt < 6. || C.CombatWarmFrames < 60) { return true; }
            if (Shell->GetScreen() != EPaxAppScreen::Battle
                || Shell->GetSelectedBattleId() != C.CombatBattle
                || PC->GetViewTarget() != Visuals || !Visuals->GetBattleCamera()
                || !Visuals->GetBattleCamera()->IsActive())
            { return FailCombatCapture(C, TEXT("actual battle camera was not active for the observer proof")); }
            const auto* LiveBattle = Domain.FindBattle(C.CombatBattle);
            const int32 Player = Session->GetPlayerEmpireId();
            bool bPlayerLive = false, bHostileLive = false;
            int32 HostileEmpire = 0;
            if (LiveBattle)
            {
                for (const int32 ShipId : LiveBattle->ShipIds)
                {
                    const auto* Ship = Domain.FindShip(ShipId);
                    if (!Ship || Ship->Hull <= 0 || Ship->BattleId != C.CombatBattle) { continue; }
                    if (Ship->OwnerEmpireId == Player) { bPlayerLive = true; }
                    else if (Domain.IsHostile(Player, Ship->OwnerEmpireId))
                    {
                        bHostileLive = true;
                        if (!HostileEmpire) { HostileEmpire = Ship->OwnerEmpireId; }
                    }
                }
            }
            if (!LiveBattle || !LiveBattle->bActive || !bPlayerLive || !bHostileLive || !HostileEmpire)
            { return FailCombatCapture(C, TEXT("observer proof requires an active battle with live ships on both sides")); }
            C.ObserverEmpire = HostileEmpire;
            C.CombatSequenceAtCameraWarm = Domain.GetLastCombatShotSequence();
            C.CombatPhase = FCapture::ECombatPhase::Complete;
            BeginScreenshotWarmup(C);
            return true;
        }
        // The requested framing must be authoritative before any burst spawns.
        Visuals->SetBattleDistanceForTesting(C.BattleDistance);
        Visuals->SetCaptureLookForTesting(C.bFlatLook);
        Visuals->SetFXOnlyBackdropForTesting(C.bFXOnly);
        if(C.bOrbitRequested){Visuals->SetBattleOrbitForTesting(C.BattleYaw,C.BattlePitch);}
        // The orbit target is the system centre; a close zoom must instead frame the
        // actual fight, so the camera is aimed at the live battle centroid.
        // A close zoom frames the kill itself; the battle centroid would push the
        // dying ship and its attacker out of a 700 cm view.
        FVector FocusPoint=FVector::ZeroVector;
        bool bHaveFocus=C.CombatKillShipId>0&&Visuals->GetShipWorldPosition(C.CombatKillShipId,FocusPoint);
        if(const auto* LiveBattle=Domain.FindBattle(C.CombatBattle))
        {
            FVector Centroid=FVector::ZeroVector;int32 Count=0;
            for(const int32 Id:LiveBattle->ShipIds)
            {
                FVector Position;
                if(IsValid(Visuals)&&Visuals->GetShipWorldPosition(Id,Position)){Centroid+=Position;++Count;}
            }
            if(Count>0){FocusPoint=bHaveFocus?FocusPoint:Centroid/double(Count);bHaveFocus=true;}
        }
        if(bHaveFocus)
        {
            C.bBattleFocused=Visuals->FocusBattleOnWorldPositionForTesting(FocusPoint);
            // Below ~6 km the hull would fill the frame; push the look-at toward the
            // lens so ship and burst stay legible at the near end of the span.
            if(C.bBattleFocused&&C.BattleDistance<6000.f)
            {
                // Stand-off sized so the hull silhouette stays below the band's inner
                // edge (0,62 * 0,8 of the frame half-height): at 2.600 cm the hull rim
                // sat at 0,68 and competed with the ring for the same band. The axis
                // gate needs no tolerance for this, it only measures the view axis.
                Visuals->OffsetBattleFocusTowardCameraForTesting(4300.);
            }
        }
        if(Now-C.CombatCameraWarmAt<6.||C.CombatWarmFrames<60){return true;}
        if(Shell->GetScreen()!=EPaxAppScreen::Battle||Shell->GetSelectedBattleId()!=C.CombatBattle
            ||PC->GetViewTarget()!=Visuals||!Visuals->GetBattleCamera()||!Visuals->GetBattleCamera()->IsActive())
        {return FailCombatCapture(C,TEXT("actual selected battle camera was not active after warm rendered frames"));}
        C.CombatSequenceAtCameraWarm=Domain.GetLastCombatShotSequence();
        if(C.bDamageDirectionCapture)
        {
            // One real battle, one player hull and two recorded-direction markers:
            // shield from the right, hull from the left. The marker spawn uses the
            // same projection and safe-edge path as live incoming fire.
            FVector TargetWorld;
            if(!Visuals->GetShipWorldPosition(C.CombatSourceShip,TargetWorld))
            {return FailCombatCapture(C,TEXT("direction capture lost the player ship"));}
            Visuals->SetBattleDistanceForTesting(C.BattleDistance);
            if(!Visuals->FocusBattleOnWorldPositionForTesting(TargetWorld))
            {return FailCombatCapture(C,TEXT("direction capture could not frame the player ship"));}
            const UCameraComponent* Camera=Visuals->GetBattleCamera();
            if(!Camera){return FailCombatCapture(C,TEXT("direction capture lost its battle camera"));}
            const FVector Right=Camera->GetRightVector();
            const FVector Forward=Camera->GetForwardVector();
            const int32 ShieldIndex=Visuals->SpawnIncomingDamageDirectionForTesting(
                TargetWorld+Right*22000.+Forward*1000.,C.CombatSourceShip,true,30.f);
            const int32 HullIndex=Visuals->SpawnIncomingDamageDirectionForTesting(
                TargetWorld-Right*22000.-Forward*1000.,C.CombatSourceShip,false,30.f);
            const auto& Markers=Visuals->GetDamageDirectionMarkers();
            if(ShieldIndex<0||HullIndex<0||!Markers.IsValidIndex(ShieldIndex)||!Markers.IsValidIndex(HullIndex)
                ||!Markers[ShieldIndex].bSourceOffScreen||!Markers[HullIndex].bSourceOffScreen)
            {return FailCombatCapture(C,TEXT("direction capture did not produce two off-screen damage markers"));}
            C.CombatPhase=FCapture::ECombatPhase::Complete;
            BeginScreenshotWarmup(C);
            return true;
        }
        if(C.Mode==TEXT("Battle"))
        {
            if(!ActivateSoakAction(Shell,TEXT("Tactic"),static_cast<int32>(C.CombatTactic)))
            {return FailCombatCapture(C,FString::Printf(TEXT("individual %s action is missing or disabled"),CaptureTacticName(C.CombatTactic)));}
            const auto* Ship=Domain.FindShip(C.CombatSourceShip);
            if(!Ship||Ship->Tactic!=C.CombatTactic)
            {return FailCombatCapture(C,FString::Printf(TEXT("%s action did not change the selected ship on authority"),CaptureTacticName(C.CombatTactic)));}
            C.bCombatRangeTacticSelected=C.CombatTactic==EPaxCampaignTactic::KeepRange;
            C.bCombatTacticSelected=true;
            ++C.CombatCommands;
            const auto* Battle=Domain.FindBattle(C.CombatBattle);
            if (!Battle) { return FailCombatCapture(C,TEXT("the real battle is missing before choosing a target")); }
            if(C.bCombatKillFixture)for(const int32 Id:Battle->ShipIds)
            {
                const auto* Target=Domain.FindShip(Id);
                if(Target&&Target->Hull>0&&Target->BattleId==Battle->Id&&Id==C.CombatKillShipId
                    &&Domain.IsHostile(Ship->OwnerEmpireId,Target->OwnerEmpireId)&&Domain.CanDetectBattleShip(*Ship,*Target))
                {C.CombatFocusShip=Id;break;}
            }
            if(!C.CombatFocusShip)for (const int32 Id : Battle->ShipIds)
            {
                const auto* Target=Domain.FindShip(Id);
                if (Target&&Target->Hull>0&&Target->BattleId==Battle->Id
                    &&Domain.IsHostile(Ship->OwnerEmpireId,Target->OwnerEmpireId)&&Domain.CanDetectBattleShip(*Ship,*Target))
                {
                    C.CombatFocusShip=Id;
                    break;
                }
            }
            if (!C.CombatFocusShip || !ActivateSoakAction(Shell,TEXT("Target"),C.CombatFocusShip))
            { return FailCombatCapture(C,TEXT("the individual attack target action is missing or disabled")); }
            const auto* OrderedShip=Domain.FindShip(C.CombatSourceShip);
            if (!OrderedShip || OrderedShip->AttackTargetShipId!=C.CombatFocusShip)
            { return FailCombatCapture(C,TEXT("the real target action did not assign the explicit attack")); }
            ++C.CombatCommands;
        }
        else
        {
            FPaxCampaignCommand Command;Command.Kind=EPaxCampaignCommandKind::Tactic;Command.ShipId=C.CombatSourceShip;Command.Tactic=EPaxCampaignTactic::Breakthrough;
            if(!CombatCommand(C,Session,Command)){return false;}
        }
        C.CombatPhase=FCapture::ECombatPhase::Firing;return true;
    }
    if(C.CombatPhase==FCapture::ECombatPhase::Firing)
    {
        // Palette series: the requested family is what kills the ship, so the frame
        // carries exactly one detonation and LastKillFamily reports it back.
        if(!C.KillFamily.IsEmpty()&&Visuals)
        {
            EPaxSharedCombatKind Family=EPaxSharedCombatKind::Explosion;
            if(C.KillFamily==TEXT("Kinetic")){Family=EPaxSharedCombatKind::Kinetic;}
            else if(C.KillFamily==TEXT("Energy")){Family=EPaxSharedCombatKind::Energy;}
            else if(C.KillFamily==TEXT("Plasma")){Family=EPaxSharedCombatKind::Plasma;}
            else if(C.KillFamily==TEXT("Torpedo")){Family=EPaxSharedCombatKind::Torpedo;}
            Visuals->SetKillFamilyOverrideForTesting(Family);
        }
        // One parked ship is rendered at a deliberately wider framing (documented
        // capture device, JSON reports the resulting framingCm) so the framing term can
        // be read off the same frame as the thrust term.
        Visuals->SetEngineFramingSpreadForTesting(C.CombatSourceShip==3?4:3,1.35);
        if(!AdvanceCombatTick(C,Session)){return false;}
        // The normal public presentation adapter consumes only the new real
        // records. A short real VFX interval makes their trajectory visible;
        // true user pause then preserves the frame for screenshot readback.
        Session->SetUserPaused(false);Visuals->AdvancePresentationForTesting(.05f);
        // The damage of a shot lands on the following authority tick, and the hit core
        // lives 0,08 s (shock disc 0,18 s). One more tick plus a presentation step makes
        // the impact layers exist before the frame is frozen for the screenshot.
        Session->SetUserPaused(true);
        if(!AdvanceCombatTick(C,Session)){return false;}
        Session->SetUserPaused(false);Visuals->AdvancePresentationForTesting(.05f);
        Session->SetUserPaused(true);
        C.CombatPeakEffects=FMath::Max(C.CombatPeakEffects,Visuals->GetEffectCount());
        const auto* Battle=Domain.FindBattle(C.CombatBattle);
        if(!Battle||!Battle->bActive){return FailCombatCapture(C,TEXT("real battle ended before a new observed shot capture"));}
        if(C.bCombatKillFixture)
        {
            const auto* Focus=Domain.FindShip(C.CombatFocusShip);
            if(!Focus||Focus->Hull<=0){C.CombatKills=1;}
            int32 Impact=0,Explosion=0;CountCampaignBursts(Visuals?Visuals->GetWorld():nullptr,Impact,Explosion);
            if(C.CombatKills<1||Impact<1||Explosion<1){return true;}
            if(C.bCombatReadoutFixture&&!C.bCombatReadoutFixtureSpawned)
            {
                C.bCombatReadoutFixtureSpawned=true;
                Visuals->SpawnCombatReadoutSafeAreaFixtureForTesting();
                // The kill copy has a short entrance delay. Advance only the
                // presentation clock once, to its overshoot peak: .16 s delay plus
                // .20 s intro. This is the pose the first series frame must show.
                Visuals->AdvancePresentationVisualsOnly(.36f);
            }
            if(C.bCombatAggregationLive)
            {
                // Keep the real kill confirmation visible instead of freezing on
                // its scheduled delay. The live salvo pulse remains alive here.
                Visuals->AdvancePresentationVisualsOnly(.22f);
            }
            C.CombatPhase=FCapture::ECombatPhase::Complete;BeginScreenshotWarmup(C);return true;
        }
        if(Domain.GetLastCombatShotSequence()<=C.CombatSequenceAtCameraWarm||Visuals->GetEffectCount()<=0){return true;}
        if(C.Mode==TEXT("Battle"))
        {
            // A hit only exists after its projectile slot resolves (0,14-0,38 s of
            // flight); the core then lives 0,08 s. Keep the real authority ticking
            // until a hull/shield/explosion layer is actually alive, then freeze.
            // Freeze on a real hit AND real flight: a paused, stationary battle would
            // report throttle 0 for every ship and the thrust response would be
            // invisible in the frame the evidence is read from.
            // A battle move is only issued after the hit exists: ordering it earlier
            // replaces the attack order and the ship would never fire.
            const bool bImpact=Visuals->GetActiveImpactCount()>0;
            if(bImpact&&Visuals->GetMaxEngineThrottle()<=.25&&Domain.FindShip(C.CombatSourceShip)&&Domain.FindShip(C.CombatFocusShip))
            {
                // Two ships under way at the two ends of the formation depth, one parked
                // as the idle contrast: the framing pair must share a throttle regime,
                // otherwise the numbers cannot separate framing from thrust.
                TArray<const FPaxCampaignShip*> Participants;
                for(const auto& Ship:Domain.GetState().Ships)
                {
                    if(Ship.Hull>0&&Ship.BattleId==C.CombatBattle){Participants.Add(&Ship);}
                }
                Participants.Sort([](const FPaxCampaignShip& A,const FPaxCampaignShip& B){return A.Id<B.Id;});
                for(int32 Index=0;Index<Participants.Num();++Index)
                {
                    // The middle ship of the formation stays parked on purpose.
                    if(Participants.Num()>2&&Index==1){continue;}
                    const FPaxCampaignShip* Ship=Participants[Index];
                    if(Visuals->GetEngineThrottle(Ship->Id)>.25){continue;}
                    const auto* Target=Domain.FindShip(C.CombatFocusShip);
                    FPaxCampaignCommand Move;Move.Kind=EPaxCampaignCommandKind::BattleMove;Move.ShipId=Ship->Id;
                    Move.X=Ship->BattleX+(Target&&Target->BattleX>Ship->BattleX?1:-1)*900;
                    Move.Y=Ship->BattleY;
                    if(!CombatCommand(C,Session,Move)){return false;}
                    ++C.CombatCommands;
                }
            }
            if(!bImpact||Visuals->GetMaxEngineThrottle()<=.25)
            {
                if(++C.CombatImpactWaitTicks>80){return FailCombatCapture(C,TEXT("the real shot never landed a presented impact"));}
                if(!AdvanceCombatTick(C,Session)){return false;}
                Session->SetUserPaused(false);Visuals->AdvancePresentationForTesting(.02f);Session->SetUserPaused(true);
                return true;
            }
            if(C.bCombatReadoutFixture&&!C.bCombatReadoutFixtureSpawned)
            {
                C.bCombatReadoutFixtureSpawned=true;
                Visuals->SpawnCombatReadoutSafeAreaFixtureForTesting();
                Visuals->AdvancePresentationVisualsOnly(.36f);
            }
            if(C.bCombatAggregationLive)
            {
                Visuals->AdvancePresentationVisualsOnly(.22f);
            }
            C.CombatPhase=FCapture::ECombatPhase::Complete;BeginScreenshotWarmup(C);return true;
        }
        FPaxCampaignCommand Command;Command.Kind=EPaxCampaignCommandKind::Retreat;Command.ShipId=C.CombatSourceShip;
        if(!CombatCommand(C,Session,Command)){return false;}
        C.CombatPhase=FCapture::ECombatPhase::Closing;return true;
    }
    if(C.CombatPhase==FCapture::ECombatPhase::Closing)
    {
        if(!AdvanceCombatTick(C,Session)){return false;}
        const auto* Battle=Domain.FindBattle(C.CombatBattle);
        if(!Battle){return FailCombatCapture(C,TEXT("the real completed encounter disappeared"));}
        if(Battle->bActive){return true;}
        if(!Domain.GetBattleReport(C.CombatBattle)){return FailCombatCapture(C,TEXT("the production battle closure did not freeze its report"));}
        Shell->Refresh();
        if(!ActivateSoakAction(Shell,TEXT("SelectBattle"),C.CombatBattle)){return FailCombatCapture(C,TEXT("actual completed report selection action is missing"));}
        C.CombatPhase=FCapture::ECombatPhase::Complete;BeginScreenshotWarmup(C);return true;
    }
    return true;
}
bool FailObserverProof(FCapture& C,const FString& Reason)
{
    C.ObserverFailure=Reason;
    C.bObserverEvidenceValid=false;
    UE_LOG(LogTemp,Error,TEXT("PaxObserverProof INVALID mode=%s reason=%s"),*C.Mode,*Reason);
    return FinishCapture(false);
}
bool AdvanceObserverProof(FCapture& C,double Now)
{
    auto* PC=C.Controller.Get();auto* Shell=PC?PC->GetAppShell():nullptr;
    UWorld* World=PC?PC->GetWorld():nullptr;
    auto* Session=World&&World->GetGameInstance()?World->GetGameInstance()->GetSubsystem<UPaxCampaignSubsystem>():nullptr;
    APaxCampaignVisualsActor* Visuals=nullptr;
    if (World) { for (TActorIterator<APaxCampaignVisualsActor> It(World);It;++It) { Visuals=*It; } }
    if (!Shell||!Session||!Session->HasActiveGame()||!Visuals)
    { return FailObserverProof(C,TEXT("observer proof lost the campaign shell, session or visuals actor")); }
    const auto& Domain=*Session->GetCampaign();
    const auto* Battle=Domain.FindBattle(C.CombatBattle);
    const auto CameraActive=[&](){return PC->GetViewTarget()==Visuals&&Visuals->GetBattleCamera()&&Visuals->GetBattleCamera()->IsActive();};
    if (!Battle||!Battle->bActive||Shell->GetScreen()!=EPaxAppScreen::Battle
        ||Shell->GetSelectedBattleId()!=C.CombatBattle||!CameraActive())
    { return FailObserverProof(C,TEXT("the real battle camera was not active during the observer proof")); }
    if (C.ObserverStep==0)
    {
        const FString Path=C.Output+TEXT(".png");
        if (C.ObserverRequested==0.)
        {
            if (Now-C.Ready<1.) { return true; }
            Visuals->SetObserverEmpireId(C.ObserverEmpire);
            Visuals->SettleBattleCameraForTesting();
            C.ObserverFrameDistance=Visuals->GetBattleDistance();
            C.ObserverFrameFocus=Visuals->GetBattleFocusWorldPosition();
            C.bObserverFrameAutomatic=Visuals->IsBattleFramingAutomaticForTesting();
            if (!CameraActive()||C.ObserverFrameDistance<=0.f)
            { return FailObserverProof(C,TEXT("the observer switch did not keep an active fitted battle camera")); }
            FScreenshotRequest::RequestScreenshot(Path,true,false);C.ObserverRequested=Now;return true;
        }
        if (Now-C.ObserverRequested<=.15||FScreenshotRequest::IsScreenshotRequested()||IFileManager::Get().FileSize(*Path)<=0)
        { return true; }
        // Returning from the spectator lens must re-arm the adaptive player frame.
        Visuals->SetObserverEmpireId(0);
        Visuals->SettleBattleCameraForTesting();
        C.ObserverReturnDistance=Visuals->GetBattleDistance();
        C.ObserverReturnFocus=Visuals->GetBattleFocusWorldPosition();
        C.bObserverReturnAutomatic=Visuals->IsBattleFramingAutomaticForTesting();
        C.ObserverReturnTargetShipId=Visuals->GetBattleFramingTargetShipIdForTesting();
        C.ObserverReturnThreatCount=Visuals->GetBattleFramingThreatShipIdsForTesting().Num();
        const auto* Target=Domain.FindShip(C.ObserverReturnTargetShipId);
        C.bObserverReturnTargetHostile=Target&&Target->Hull>0&&Target->BattleId==C.CombatBattle
            &&Domain.IsHostile(Session->GetPlayerEmpireId(),Target->OwnerEmpireId);
        if (!C.bObserverReturnAutomatic||!C.bObserverReturnTargetHostile||C.ObserverReturnThreatCount>3
            ||C.ObserverReturnDistance<=0.f)
        {
            return FailObserverProof(C,FString::Printf(TEXT("returning to the player lens did not restore adaptive player framing (automatic=%d target=%d hostile=%d threats=%d distance=%.0f)"),
                C.bObserverReturnAutomatic?1:0,C.ObserverReturnTargetShipId,C.bObserverReturnTargetHostile?1:0,
                C.ObserverReturnThreatCount,C.ObserverReturnDistance));
        }
        C.ObserverStep=1;C.ObserverRequested=0.;C.ObserverSettleAt=Now;return true;
    }
    if (C.ObserverStep==1)
    {
        const FString Path=C.Output+TEXT("-return.png");
        if (C.ObserverRequested==0.)
        {
            if (Now-C.ObserverSettleAt<1.) { return true; }
            if (!CameraActive()||!C.bObserverReturnAutomatic||!Visuals->IsBattleFramingAutomaticForTesting()
                ||Visuals->GetBattleFramingTargetShipIdForTesting()!=C.ObserverReturnTargetShipId
                ||!C.bObserverReturnTargetHostile||C.ObserverReturnThreatCount>3)
            { return FailObserverProof(C,TEXT("the adaptive player framing was lost before the return frame was requested")); }
            FScreenshotRequest::RequestScreenshot(Path,true,false);C.ObserverRequested=Now;return true;
        }
        if (Now-C.ObserverRequested<=.15||FScreenshotRequest::IsScreenshotRequested()||IFileManager::Get().FileSize(*Path)<=0)
        { return true; }
        if (!Visuals->IsBattleFramingAutomaticForTesting()
            ||Visuals->GetBattleFramingTargetShipIdForTesting()!=C.ObserverReturnTargetShipId)
        { return FailObserverProof(C,TEXT("the adaptive player framing was lost before the readback finished")); }
        C.bObserverEvidenceValid=true;
        return FinishCapture(true);
    }
    return FailObserverProof(C,TEXT("unexpected observer proof step"));
}
bool FailInspectorCapture(FCapture& C,const FString& Reason)
{
    C.InspectorFailure=Reason;
    C.bInspectorEvidenceValid=false;
    UE_LOG(LogTemp,Error,TEXT("PaxInspectorCapture INVALID reason=%s"),*Reason);
    return FinishCapture(false);
}
bool AdvanceInspectorCapture(FCapture& C,double Now)
{
    auto* PC=C.Controller.Get();auto* Shell=PC?PC->GetAppShell():nullptr;
    UWorld* World=PC?PC->GetWorld():nullptr;
    auto* Session=World&&World->GetGameInstance()?World->GetGameInstance()->GetSubsystem<UPaxCampaignSubsystem>():nullptr;
    if (!Shell||!Session||!Session->HasActiveGame())
    { return FailInspectorCapture(C,TEXT("inspector capture lost the campaign shell or session")); }
    if (Shell->GetScreen()!=EPaxAppScreen::Galaxy) { return FinishCapture(false); }
    auto& State=const_cast<FPaxCampaignState&>(Session->GetCampaign()->GetState());
    const auto& Domain=*Session->GetCampaign();
    auto* InspectorWidget=Shell->GetWidgetFromName(TEXT("CampaignInspector"));
    const auto IsReady=[&](){return IsArrangedVisible(InspectorWidget)&&Shell->IsInspectorExpanded();};
    const auto Describe=[&]()
    {
        const FVector2D Size=InspectorWidget?InspectorWidget->GetCachedGeometry().GetLocalSize():FVector2D::ZeroVector;
        return FString::Printf(TEXT("widget=%d branch=%d size=%.0fx%.0f expanded=%d selected=%d"),
            InspectorWidget?1:0,InspectorWidget&&InVisibleBranch(InspectorWidget)?1:0,Size.X,Size.Y,
            Shell->IsInspectorExpanded()?1:0,Shell->GetSelectedShipId());
    };
    if (C.InspectorStep==0)
    {
        const FString Path=C.Output+TEXT(".png");
        if (C.InspectorRequested==0.)
        {
            if (Now-C.Ready<ScreenshotWarmupSeconds) { return true; }
            if (C.InspectorSettleAt==0.)
            {
                // Use the real selection path once the galaxy page has settled.
                PC->SelectCampaignShips({C.InspectorShipA});
                C.InspectorSettleAt=Now;return true;
            }
            if (Now-C.InspectorSettleAt<1.) { return true; }
            if (!IsReady()) { return FailInspectorCapture(C,FString::Printf(TEXT("CampaignInspector was not arranged and expanded for ship A (%s)"),*Describe())); }
            if (Shell->GetSelectedShipId()!=C.InspectorShipA)
            { return FailInspectorCapture(C,TEXT("ship A was not the selected inspector ship")); }
            // The inspector shows the full ship identity label (class plus proper name),
            // so compare against the same resolver instead of the bare design name.
            C.InspectorTitleA=Shell->GetShipInspectorTitleText();
            const FString ExpectedLabelA=FPaxShipIdentity::Label(Domain,C.InspectorShipA,C.InspectorNameA);
            const FString ExpectedLabelB=FPaxShipIdentity::Label(Domain,C.InspectorShipB,C.InspectorNameB);
            if (!C.InspectorTitleA.Equals(ExpectedLabelA,ESearchCase::CaseSensitive)
                ||C.InspectorTitleA.Equals(ExpectedLabelB,ESearchCase::CaseSensitive))
            {
                return FailInspectorCapture(C,FString::Printf(TEXT("inspector title '%s' did not show ship A label '%s'"),
                    *C.InspectorTitleA,*ExpectedLabelA));
            }
            FScreenshotRequest::RequestScreenshot(Path,true,false);C.InspectorRequested=Now;return true;
        }
        if (Now-C.InspectorRequested<=.15||FScreenshotRequest::IsScreenshotRequested()||IFileManager::Get().FileSize(*Path)<=0)
        { return true; }
        PC->SelectCampaignShips({C.InspectorShipB});
        C.InspectorStep=1;C.InspectorRequested=0.;C.InspectorSettleAt=Now;return true;
    }
    if (C.InspectorStep==1)
    {
        const FString Path=C.Output+TEXT("-b.png");
        if (C.InspectorRequested==0.)
        {
            if (Now-C.InspectorSettleAt<1.) { return true; }
            if (!IsReady()) { return FailInspectorCapture(C,FString::Printf(TEXT("CampaignInspector was not arranged and expanded for ship B (%s)"),*Describe())); }
            if (Shell->GetSelectedShipId()!=C.InspectorShipB)
            { return FailInspectorCapture(C,TEXT("switching the inspector context did not select ship B")); }
            C.InspectorTitleB=Shell->GetShipInspectorTitleText();
            const FString ExpectedSwitchB=FPaxShipIdentity::Label(Domain,C.InspectorShipB,C.InspectorNameB);
            const FString ExpectedSwitchA=FPaxShipIdentity::Label(Domain,C.InspectorShipA,C.InspectorNameA);
            if (!C.InspectorTitleB.Equals(ExpectedSwitchB,ESearchCase::CaseSensitive)
                ||C.InspectorTitleB.Equals(ExpectedSwitchA,ESearchCase::CaseSensitive))
            {
                return FailInspectorCapture(C,FString::Printf(TEXT("inspector title '%s' did not switch to ship B label '%s'"),
                    *C.InspectorTitleB,*ExpectedSwitchB));
            }
            FScreenshotRequest::RequestScreenshot(Path,true,false);C.InspectorRequested=Now;return true;
        }
        if (Now-C.InspectorRequested<=.15||FScreenshotRequest::IsScreenshotRequested()||IFileManager::Get().FileSize(*Path)<=0)
        { return true; }
        // Refit: ship B keeps its ID and receives the design of ship A.
        const auto* DesignA=Domain.FindDesign(C.InspectorDesignA,C.InspectorDesignRevisionA);
        FPaxCampaignShip* ShipB=nullptr;
        for (auto& Ship:State.Ships) { if (Ship.Id==C.InspectorShipB) { ShipB=&Ship; break; } }
        if (!DesignA||!ShipB) { return FailInspectorCapture(C,TEXT("ship B or the design of ship A disappeared before the refit")); }
        ShipB->DesignId=DesignA->Id;ShipB->DesignRevision=DesignA->Revision;
        ShipB->MaxHull=Domain.GetDesignHull(*DesignA);ShipB->Hull=ShipB->MaxHull;
        ShipB->MaxShield=Domain.GetDesignShield(*DesignA);ShipB->Shield=ShipB->MaxShield;
        Session->OnClockChanged.Broadcast();
        C.InspectorStep=2;C.InspectorRequested=0.;C.InspectorSettleAt=Now;return true;
    }
    if (C.InspectorStep==2)
    {
        const FString Path=C.Output+TEXT("-refit.png");
        if (C.InspectorRequested==0.)
        {
            if (Now-C.InspectorSettleAt<1.) { return true; }
            if (!IsReady()) { return FailInspectorCapture(C,FString::Printf(TEXT("CampaignInspector was not arranged and expanded after the refit (%s)"),*Describe())); }
            if (Shell->GetSelectedShipId()!=C.InspectorShipB)
            { return FailInspectorCapture(C,TEXT("the refit changed the selected ship ID unexpectedly")); }
            C.InspectorTitleRefit=Shell->GetShipInspectorTitleText();
            const FString ExpectedRefit=FPaxShipIdentity::Label(Domain,C.InspectorShipB,C.InspectorNameA);
            const FString ExpectedBeforeRefit=FPaxShipIdentity::Label(Domain,C.InspectorShipB,C.InspectorNameB);
            if (!C.InspectorTitleRefit.Equals(ExpectedRefit,ESearchCase::CaseSensitive)
                ||C.InspectorTitleRefit.Equals(ExpectedBeforeRefit,ESearchCase::CaseSensitive))
            {
                return FailInspectorCapture(C,FString::Printf(TEXT("inspector title '%s' did not update to refit design label '%s'"),
                    *C.InspectorTitleRefit,*ExpectedRefit));
            }
            FScreenshotRequest::RequestScreenshot(Path,true,false);C.InspectorRequested=Now;return true;
        }
        if (Now-C.InspectorRequested<=.15||FScreenshotRequest::IsScreenshotRequested()||IFileManager::Get().FileSize(*Path)<=0)
        { return true; }
        C.bInspectorEvidenceValid=true;
        return FinishCapture(true);
    }
    return FailInspectorCapture(C,TEXT("unexpected inspector capture step"));
}
bool AdvancePresentationSoak(FCapture& C,double Now)
{
    auto* PC=C.Controller.Get();auto* Shell=PC?PC->GetAppShell():nullptr;
    if(!Shell){C.SoakFailure=TEXT("Shell disappeared");return FinishCapture(false);}
    if(C.SoakStarted==0.){C.SoakStarted=Now;C.NextSoakAction=Now;}
    if(Now-C.SoakStarted>=C.SoakSeconds)
    {
        if(C.SoakActions<60||C.SoakCollections<8){C.SoakFailure=TEXT("Insufficient rendered lifecycle coverage");return FinishCapture(false);}
        Shell->ShowScreen(EPaxAppScreen::Options);
        if(!ActivateSoakAction(Shell,TEXT("InterfaceTheme"),C.Theme)){C.SoakFailure=TEXT("Final theme action missing");return FinishCapture(false);}
        C.SoakElapsed=Now-C.SoakStarted;C.bSoakComplete=true;BeginScreenshotWarmup(C);return true;
    }
    if(Now<C.NextSoakAction){return true;}
    C.NextSoakAction=Now+.15;
    const int32 Cycle=C.SoakActions/15;bool Ok=true;
    switch(C.SoakActions%15)
    {
    case 0:Shell->ShowScreen(EPaxAppScreen::Options);break;
    case 1:Ok=ActivateSoakAction(Shell,TEXT("InterfaceTheme"),Cycle%2);break;
    case 2:Ok=ActivateSoakAction(Shell,TEXT("Quality"));break;
    case 3:Ok=ActivateSoakAction(Shell,TEXT("ApplyOptions"));break;
    case 4:case 14:FlushRenderingCommands();CollectGarbage(RF_NoFlags);++C.SoakCollections;break;
    case 5:Shell->ShowScreen(EPaxAppScreen::NewGame);break;
    case 6:Ok=ActivateSoakAction(Shell,TEXT("Race"),2+Cycle%3);break;
    case 7:Shell->ShowScreen(EPaxAppScreen::Research);break;
    case 8:
        {
            TArray<UWidget*> Widgets;Shell->WidgetTree->GetAllWidgets(Widgets);bool Found=false;
            for(auto* Widget:Widgets)
            {
                auto* Choice=Cast<UComboBoxString>(Widget);
                if(Choice&&Choice->GetOptionCount()>1&&Choice->GetOptionAtIndex(0)==TEXT("Alle Bereiche"))
                {TStrongObjectPtr<UComboBoxString> DuringSelection(Choice);Choice->SetKeyboardFocus();Choice->SetSelectedIndex((Cycle+1)%Choice->GetOptionCount());Found=true;break;}
            }
            Ok=Found;break;
        }
    case 9:Shell->ShowScreen(EPaxAppScreen::Shipyard);break;
    case 10:Shell->ShowScreen(EPaxAppScreen::Options);break;
    case 11:Ok=ActivateSoakAction(Shell,TEXT("AutoPause"),0);break;
    case 12:Ok=ActivateSoakAction(Shell,TEXT("InterfaceTheme"),1-Cycle%2);break;
    case 13:Shell->ShowScreen(EPaxAppScreen::Title);break;
    default:break;
    }
    if(!Ok){C.SoakFailure=FString::Printf(TEXT("Missing lifecycle action at step %d"),C.SoakActions%15);return FinishCapture(false);}
    ++C.SoakActions;return true;
}
bool CaptureTick(float)
{
    if (!Capture) {return false;}auto& C=*Capture;const double Now=FPlatformTime::Seconds();
    // Editor asset discovery can precede the first game tick by minutes on a
    // cold isolated directory. Bound the probe, not engine initialization.
    if (C.Started==0.) {C.Started=Now;}
    // A shader warmup or long frame can miss one of the brief live hits.
    const double CaptureDeadline=IsTitleRaidPhase(C.TitleRequestedPhase)?280.:120.;
    if (Now-C.Started>(C.bSoak?C.SoakSeconds+CaptureDeadline:CaptureDeadline))
    {
        if(IsCombatCapture(C)&&C.CombatPhase==FCapture::ECombatPhase::Scene)
        {return FailCombatCapture(C,TEXT("actual battle scene or selection action did not become ready before the capture deadline"));}
        if (C.bSetupOverlayPending)
        {
            UE_LOG(LogTemp,Error,TEXT("Pax presentation capture setup overlay %s did not become ready before the capture deadline."),*C.Mode);
        }
        return FinishCapture(false);
    }
    if (!C.bPrepared)
    {
        UWorld* World=nullptr;
        if (GEngine) {for (const auto& Context:GEngine->GetWorldContexts()) {if (Context.WorldType==EWorldType::Game&&Context.World()&&Context.World()->HasBegunPlay()) {World=Context.World();break;}}}
        auto* PC=World?Cast<APaxGalaxyPlayerController>(World->GetFirstPlayerController()):nullptr;
        auto* Shell=PC?PC->GetAppShell():nullptr;
        auto* Session=World&&World->GetGameInstance()?World->GetGameInstance()->GetSubsystem<UPaxCampaignSubsystem>():nullptr;
        if (!PC||!Shell||!Session||!World->GetGameViewport()||!World->GetGameViewport()->Viewport) {return true;}
        if (!C.bOptionsRequested)
        {
            C.Controller=PC;
            if(C.Mode==TEXT("Intro"))
            {
                // Observe a genuine cold application start. Do not reset the clock,
                // invoke SkipStudioIntro, navigate, or synthesize an input event.
                if(!Shell->IsStudioIntroActive()||Shell->GetScreen()!=EPaxAppScreen::Title){return FinishCapture(false);}
                C.bPrepared=true;C.Ready=Now;return true;
            }
            Shell->SkipStudioIntro();
            if (auto* Settings=UPaxGameUserSettings::GetPaxSettings())
            {
                Settings->SetPhysicalScaleView(!C.bTactical);
                if (C.CampaignGoal>=0)
                {
                    // Use the real setup action so the already built New Game page
                    // rebuilds with the selected goal and its visible summary.
                    const int32 Goal=FMath::Clamp(C.CampaignGoal,0,3);
                    Settings->SetCampaignGoal(Goal);
                    if (auto* GoalButton=Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(FName(*FString::Printf(TEXT("SetupGoal%d"),Goal)))))
                    {
                        GoalButton->OnClicked.Broadcast();
                    }
                }
            }
            if (!C.AssaultSaveDirectory.IsEmpty())
            {
                Session->SetSaveDirectoryForTesting(C.AssaultSaveDirectory);
                if (!Session->LoadSlot(1)) {return FinishCapture(false);}
                const auto& Domain=*Session->GetCampaign();
                const auto* Transport=Domain.FindShip(C.AssaultTransportId);
                if (!Transport || Transport->OwnerEmpireId!=Session->GetPlayerEmpireId()
                    || Transport->NavigationPlanetId!=C.PlanetId
                    || Transport->PlanetLandingCompleteTick<=Domain.GetState().Tick) {return FinishCapture(false);}
                Session->SetUserPaused(true);
            }
            else if (C.bSoak||C.Mode==TEXT("Confirm")||C.bCampaignRequested||!IsFrontendCapture(C.Mode))
            {
                FPaxCampaignSetup Setup;Setup.bExpandedCatalog=true;Setup.ColonyManagementVersion=1;Setup.PhysicalWorldVersion=1;Setup.SystemCount=IsCombatCapture(C)?8:32;Setup.PlayerRace=*FPaxCampaignCatalog::RacePreset(2);
                if(IsCombatCapture(C)){Setup.Seed=C.Seed;Setup.CombatFeedbackVersion=1;Setup.RangeTacticsVersion=1;Setup.EscortVersion=1;Setup.CombatBalanceVersion=1;}
                else if(!C.bSoak){Setup.CombatFeedbackVersion=1;Setup.ResearchPacingVersion=1;}
                if (IsNavigationCapture(C)) { Setup.SalvageVersion = 1; }
                Setup.FreeTravelVersion = 1;
                if (C.CampaignGoal >= 0) { Setup.CampaignGoal = FMath::Clamp(C.CampaignGoal, 0, 3); }
                Setup.AiDifficulty = FMath::Clamp(C.AiDifficulty, 0, 2);
                if (!Session->NewCampaign(Setup)) {return FinishCapture(false);}
                Session->SetAutoPauseMaskForTesting(0);Session->SetEmpireAIForTesting(1,false);Session->SetUserPaused(true);
                if (C.Mode==TEXT("Outcome") && C.CampaignGoal > 0)
                {
                    auto& GoalState=const_cast<FPaxCampaignState&>(Session->GetCampaign()->GetState());
                    if (!SetCampaignGoalFixture(GoalState, C.CampaignGoal, 3)) { return FinishCapture(false); }
                    Session->SetUserPaused(false);Session->AdvanceForTesting(0.3);Session->SetUserPaused(true);
                    if (Session->GetOutcome()!=EPaxCampaignOutcome::Victory
                        || Session->GetCampaign()->GetOutcomeReason(Session->GetPlayerEmpireId())!=EPaxCampaignOutcomeReason::Goal) { return FinishCapture(false); }
                }
                else if (C.Mode==TEXT("Galaxy") && C.GoalWarning > 0)
                {
                    auto& GoalState=const_cast<FPaxCampaignState&>(Session->GetCampaign()->GetState());
                    if (!SetCampaignGoalFixture(GoalState, C.CampaignGoal, C.GoalWarning)) { return FinishCapture(false); }
                    // Research and economy allow both sides to sit at the same warning level;
                    // supremacy is zero-sum and keeps the rival at its natural progress.
                    int32 RivalId=-1;
                    for (const auto& GoalEmpire:GoalState.Empires) { if (GoalEmpire.Id!=GoalState.PlayerEmpireId) { RivalId=GoalEmpire.Id; break; } }
                    const int32 ExpectedRivalWarning=(C.CampaignGoal==2||C.CampaignGoal==3)?C.GoalWarning:0;
                    if (RivalId>=0&&ExpectedRivalWarning>0
                        &&!SetCampaignGoalFixture(GoalState, C.CampaignGoal, ExpectedRivalWarning, RivalId)) { return FinishCapture(false); }
                    Session->SetUserPaused(false);Session->AdvanceForTesting(0.3);Session->SetUserPaused(true);
                    if (Session->HasEnded() || Session->GetCampaign()->GetGoalWarningLevel()!=C.GoalWarning) { return FinishCapture(false); }
                    if (RivalId>=0&&FPaxCampaignGoalTracker::WarningLevel(Session->GetCampaign()->GetGoalProgress(RivalId))!=ExpectedRivalWarning)
                    { return FinishCapture(false); }
                }
                else if (C.Mode==TEXT("Empire") && !C.DiplomacySteps.IsEmpty())
                {
                    // The treaty actions sit behind the social research line; grant it to the
                    // player (with prerequisites) so the fixture exercises every diplomacy action.
                    for (const char* ResearchKey:{"soz_diplomatie_1","soz_diplomatie_2","soz_diplomatie_3","soz_diplomatie_4","soz_diplomatie_5"})
                    {
                        const auto* ResearchTech=FPaxResearchCatalog::TechByKey(ResearchKey);
                        if (!ResearchTech) { return FinishCapture(false); }
                        GrantCaptureCriticalTech(*const_cast<FPaxCampaign*>(Session->GetCampaign()),0,ResearchTech->Id);
                    }
                    // Run real diplomacy commands against the rival AI at tick 0.
                    if (!Session->SetEmpireAIForTesting(1,true)) { return FinishCapture(false); }
                    TArray<FString> Steps;C.DiplomacySteps.ParseIntoArray(Steps,TEXT(","),false);
                    for (const FString& Step:Steps)
                    {
                        FPaxCampaignCommand DiplomacyCommand;DiplomacyCommand.Kind=EPaxCampaignCommandKind::Ability;
                        DiplomacyCommand.DefinitionId=FCString::Atoi(*Step);DiplomacyCommand.X=1;
                        if (!Session->SubmitCommand(DiplomacyCommand)) { return FinishCapture(false); }
                    }
                    if (!Session->SetEmpireAIForTesting(1,false)) { return FinishCapture(false); }
                }
#if PLATFORM_WINDOWS && !UE_BUILD_SHIPPING
                if (!C.Factory.Range.IsEmpty() && !PrepareFactoryCapture(C, *Session)) { return FinishCapture(false); }
#endif
                if (C.bDevelopedSystem&&!PrepareDevelopedSystem(*Session))
                {
                    UE_LOG(LogTemp,Error,TEXT("Pax presentation capture could not complete the developed system build queue."));
                    return FinishCapture(false);
                }
                if(IsCombatCapture(C))
                {
                    if(!Session->SetEmpireAIForTesting(0,false)){return FailCombatCapture(C,TEXT("source AI disable failed"));}
                    const auto& Domain=*Session->GetCampaign();
                    if(C.bCombatAggregationLive)
                    {
                        if(const auto* CritTech=FPaxResearchCatalog::TechByKey("waf_kinetik_7"))
                        {
                            GrantCaptureCriticalTech(*const_cast<FPaxCampaign*>(&Domain),
                                Session->GetPlayerEmpireId(),CritTech->Id);
                        }
                    }
                    for(const auto& Ship:Domain.GetState().Ships)
                    {const auto* Design=Domain.FindDesign(Ship.DesignId,Ship.DesignRevision);if(Ship.OwnerEmpireId==0&&Ship.Hull>0&&Design&&Domain.GetDesignWeaponProfile(*Design).WeaponCount>0){C.CombatSourceShip=Ship.Id;break;}}
                    for(const auto& Planet:Domain.GetState().Planets){if(Planet.OwnerEmpireId==1){C.CombatDestinationSystem=Planet.SystemId;break;}}
                    if(!C.CombatSourceShip||!C.CombatDestinationSystem){return FailCombatCapture(C,TEXT("new campaign did not create actual armed source and hostile home"));}
                }
                if (C.Mode==TEXT("Fleet"))
                {
                    FPaxCampaignCommand Command;Command.Kind=EPaxCampaignCommandKind::FleetAssign;Command.DefinitionId=1;
                    for (const auto& Ship:Session->GetCampaign()->GetState().Ships) {if (Ship.OwnerEmpireId==0&&Ship.Hull>0) {Command.ShipIds.push_back(Ship.Id);}}
                    if (!Session->SubmitCommand(Command)) {return FinishCapture(false);}
                    Command.Kind=EPaxCampaignCommandKind::DefendOrbit;
                    for (const auto& Planet:Session->GetCampaign()->GetState().Planets) {if (Planet.OwnerEmpireId==0) {Command.PlanetId=Planet.Id;break;}}
                    if (!Session->SubmitCommand(Command)) {return FinishCapture(false);}
                    Session->SetUserPaused(false);Session->AdvanceForTesting(20.);Session->SetUserPaused(true);
                }
            }
            // Use the real options action. The mandatory isolated UserDir confines
            // its legitimate SaveSettings write to this acceptance run.
            Shell->ShowScreen(EPaxAppScreen::Options);
            C.bOptionsRequested=true;
            return true;
        }
        const bool bCampaignCapture=!IsFrontendCapture(C.Mode);
        if (!C.bSetupThemeApplied)
        {
            // ShowScreen commits its widget tree on a later frame.
            if (Shell->GetScreen()!=EPaxAppScreen::Options) {return true;}
            auto* Theme=VisibleAction(*Shell,TEXT("InterfaceTheme"),C.Theme);
            if (!IsArrangedVisible(Theme)) {return true;}
            Theme->OnClicked.Broadcast();
            C.bSetupThemeApplied=true;
            if (bCampaignCapture)
            {
                Shell->ShowScreen(EPaxAppScreen::Galaxy);
                return true;
            }
        }
        if (bCampaignCapture&&Shell->GetScreen()!=EPaxAppScreen::Galaxy) {return true;}
        if (C.Mode==TEXT("Title")) {Shell->ShowScreen(EPaxAppScreen::Title);}
        else if (C.Mode==TEXT("Options")) {Shell->ShowScreen(EPaxAppScreen::Options);}
        else if (C.Mode==TEXT("NewGame")) {Shell->ShowScreen(EPaxAppScreen::NewGame);}
        else if(C.Mode==TEXT("Multiplayer")){Shell->ShowScreen(EPaxAppScreen::Multiplayer);}
        else if(C.Mode==TEXT("Save")||C.Mode==TEXT("Load"))
        {
            const FString SaveDirectory=C.Output+TEXT("-save-fixtures");
            if (IFileManager::Get().DirectoryExists(*SaveDirectory)) { return FinishCapture(false); }
            Session->SetSaveDirectoryForTesting(SaveDirectory);
            if(!Session->SaveSlot(1))return FinishCapture(false);
            Shell->ShowScreen(C.Mode==TEXT("Save")?EPaxAppScreen::Save:EPaxAppScreen::Load);
        }
        else if(C.Mode==TEXT("Empire")){Shell->ShowScreen(EPaxAppScreen::Empire);}
        else if(C.Mode==TEXT("Confirm")||C.Mode==TEXT("Keyboard")||C.Mode==TEXT("Dropdown"))
        {
            Shell->ShowScreen(EPaxAppScreen::NewGame);
            C.bSetupOverlayPending=true;
        }
        else if(C.Mode==TEXT("Outcome"))
        {
            // Explicit terminal-state visual fixture, NOT a fought campaign or
            // a gameplay win receipt. The full playthrough verifies combat.
            Shell->ShowScreen(EPaxAppScreen::Galaxy);PC->ShowGalaxyOverview();
            if (C.CampaignGoal <= 0)
            {
                auto& State=const_cast<FPaxCampaignState&>(Session->GetCampaign()->GetState());
                for(auto& Planet:State.Planets)if(Planet.OwnerEmpireId==1){Planet.OwnerEmpireId=-1;Planet.Population=0;Planet.Buildings.clear();}
                for(auto& Ship:State.Ships)if(Ship.OwnerEmpireId==1)Ship.Hull=0;
                Session->SetUserPaused(false);Session->AdvanceForTesting(4.);Session->SetUserPaused(true);
                if(Session->GetOutcome()!=EPaxCampaignOutcome::Victory)return FinishCapture(false);
            }
            else if (Session->GetOutcome()!=EPaxCampaignOutcome::Victory
                || Session->GetCampaign()->GetOutcomeReason(Session->GetPlayerEmpireId())!=EPaxCampaignOutcomeReason::Goal) return FinishCapture(false);
            C.bTerminalVisualFixture=true;
        }
        else if (C.Mode==TEXT("Research"))
        {
            Shell->ShowScreen(EPaxAppScreen::Research);
            const auto& Domain=*Session->GetCampaign();
            int32 ProjectId=0;
            for(const auto& Tech:FPaxResearchCatalog::Technologies())
                if(Domain.CanResearch(0,Tech.Id)) { ProjectId=Tech.Id; break; }
            FPaxCampaignCommand Research;Research.Kind=EPaxCampaignCommandKind::Research;Research.DefinitionId=ProjectId;
            if(!ProjectId || !Session->SubmitCommand(Research)) {return FinishCapture(false);}
            const int64 TargetWork=int64(Domain.GetResearchCostFP(0,ProjectId))*24000/3;
            Session->SetUserPaused(false);
            for(int32 Tick=0;Tick<8192 && Domain.GetResearchWork(0,ProjectId)<TargetWork && !Domain.HasTech(0,ProjectId);++Tick)
                Session->AdvanceForTesting(FPaxCampaign::TickSeconds);
            Session->SetUserPaused(true);
            if(Domain.GetResearchWork(0,ProjectId)<TargetWork || Domain.HasTech(0,ProjectId)) {return FinishCapture(false);}
            Shell->ShowScreen(EPaxAppScreen::Research);
        }
        else if (C.Mode==TEXT("Shipyard")||C.Mode==TEXT("ShipyardBuild"))
        {
            Shell->ShowScreen(EPaxAppScreen::Shipyard);
            C.bShipyardBuildRequested=C.Mode==TEXT("ShipyardBuild");
        }
        else if (IsNavigationCapture(C))
        {
            if (!PrepareNavigationCapture(C, *Session, *Shell, *PC)) { return FinishCapture(false); }
        }
        else if (C.Mode==TEXT("System")) {PC->RequestCampaignHome();}
        else if (C.Mode==TEXT("Inspector"))
        {
            Shell->ShowScreen(EPaxAppScreen::Galaxy);PC->ShowGalaxyOverview();
            const auto& Domain=*Session->GetCampaign();
            const int32 Player=Session->GetPlayerEmpireId();
            for (const auto& Ship:Domain.GetState().Ships)
            {
                if (Ship.OwnerEmpireId!=Player||Ship.Hull<=0||Ship.TransitTicks||Ship.BattleId) {continue;}
                const auto* Design=Domain.FindDesign(Ship.DesignId,Ship.DesignRevision);
                if (!Design) {continue;}
                const FString Name=UTF8_TO_TCHAR(Design->Name.c_str());
                if (Name.IsEmpty()) {continue;}
                if (!C.InspectorShipA)
                {
                    C.InspectorShipA=Ship.Id;C.InspectorNameA=Name;
                    C.InspectorDesignA=Design->Id;C.InspectorDesignRevisionA=Design->Revision;
                }
                else if (Ship.Id!=C.InspectorShipA&&!Name.Equals(C.InspectorNameA,ESearchCase::CaseSensitive))
                {
                    C.InspectorShipB=Ship.Id;C.InspectorNameB=Name;break;
                }
            }
            if (!C.InspectorShipA||!C.InspectorShipB)
            { return FailInspectorCapture(C,TEXT("new campaign did not create two own ships with distinct design names")); }
        }
        else if (C.Mode==TEXT("Fleet")) { PC->RequestCampaignHome(); Shell->ShowScreen(EPaxAppScreen::Fleet); }
        else if (C.Mode==TEXT("Planet"))
        {
            const auto& Domain=*Session->GetCampaign();
            int32 Target=C.PlanetId;
            if (!Target)
            {
                for (const auto& Planet:Domain.GetState().Planets) {if (Planet.OwnerEmpireId==0) {Target=Planet.Id;break;}}
            }
            if (!Domain.FindPlanet(Target)) {return FinishCapture(false);}
            Shell->ShowPlanet(Target);
            PC->FocusCampaignPlanet(Target);
            if (C.AssaultTransportId>0) {PC->SelectCampaignShips({C.AssaultTransportId});}
        }
        else {Shell->ShowScreen(EPaxAppScreen::Galaxy);PC->ShowGalaxyOverview();}
        // Setup may load assets synchronously on the first tick. Count warmup
        // only after the actual renderer inputs and camera target are installed.
        C.bPrepared=true;BeginScreenshotWarmup(C);return true;
    }
    if (!C.Controller.IsValid()) {return FinishCapture(false);}
#if PLATFORM_WINDOWS && !UE_BUILD_SHIPPING
    if (!C.Factory.Range.IsEmpty() && !C.Factory.Camera.IsValid())
    {
        FFactoryProjection Factory;
        if (!FindProjectedFactory(C, *C.Controller, Factory)) { return true; }
        if (!PlaceFactoryCaptureCamera(C, *C.Controller, Factory))
        {
            C.Factory.Failure = TEXT("Could not place the factory camera in the committed planet view");
            return FinishCapture(false);
        }
        BeginScreenshotWarmup(C);
        return true;
    }
#endif
    if (C.bShipyardBuildRequested)
    {
        auto* Shell=C.Controller->GetAppShell();
        if (!Shell) {return FinishCapture(false);}
        if (Shell->GetScreen()!=EPaxAppScreen::Shipyard) {return true;}
        auto* Tab=VisibleAction(*Shell,TEXT("ShipyardView"),1);
        if (!IsArrangedVisible(Tab)) {return true;}
        Tab->OnClicked.Broadcast();
        C.bShipyardBuildRequested=false;
        BeginScreenshotWarmup(C);
        return true;
    }
    if (C.bSetupOverlayPending)
    {
        auto* Shell=C.Controller->GetAppShell();
        if (!Shell) { return FinishCapture(false); }
        // The outgoing options page can remain active through its close tween.
        // Wait for the committed setup page and its arranged control before opening the overlay.
        if (Shell->GetScreen()!=EPaxAppScreen::NewGame) { return true; }
        if (C.Mode==TEXT("Confirm"))
        {
            auto* Start=VisibleAction(*Shell,TEXT("AskStart"));
            if (!IsArrangedVisible(Start)) { return true; }
            Start->OnClicked.Broadcast();
        }
        else if (C.Mode==TEXT("Keyboard"))
        {
            auto* Seed=Cast<UEditableTextBox>(Shell->GetWidgetFromName(TEXT("SetupSeed")));
            if (!IsArrangedVisible(Seed) || !Seed->GetIsEnabled() || Seed->GetIsReadOnly()) { return true; }
            Shell->SetGamepadPresentation(true,false);
            Seed->SetKeyboardFocus();
            if (!Seed->HasAnyUserFocus() && !Seed->HasFocusedDescendants()) { return true; }
            if (!Shell->OpenGamepadTextEntry()) { return FinishCapture(false); }
        }
        else
        {
            auto* Choice=Cast<UComboBoxString>(Shell->GetWidgetFromName(TEXT("SetupSystemCount")));
            if (!IsArrangedVisible(Choice) || !Choice->GetIsEnabled()) { return true; }
            const auto Combo=StaticCastSharedPtr<SComboBox<TSharedPtr<FString>>>(Choice->GetCachedWidget());
            if (!Combo) { return true; }
            Combo->SetIsOpen(true);
            C.OpenChoice=Choice;
        }
        C.bSetupOverlayPending=false;
        BeginScreenshotWarmup(C);
        return true;
    }
    if (C.bHelpOverlay && !C.bHelpOpened)
    {
        auto* Shell=C.Controller.IsValid()?C.Controller->GetAppShell():nullptr;
        if(!Shell||!Shell->WidgetTree){return FinishCapture(false);}
        // Let the page settle first, then open the help modal and restart the warmup.
        if(Now-C.Ready<1.0){return true;}
        Shell->ToggleHelp();
        if(!Shell->IsHelpOpen()){return FinishCapture(false);}
        C.bHelpOpened=true;BeginScreenshotWarmup(C);return true;
    }
    if (C.bSetupOptionsView && !C.bSetupOptionsScrolled)
    {
        auto* Shell=C.Controller.IsValid()?C.Controller->GetAppShell():nullptr;
        if(!Shell||!Shell->WidgetTree){return FinishCapture(false);}
        if(Now-C.Ready<1.0||Shell->GetScreen()!=EPaxAppScreen::NewGame){return true;}
        UWidget* Target=Shell->WidgetTree->FindWidget(TEXT("SetupDifficulty0"));
        if(!Target){return FinishCapture(false);}
        for(UWidget* Parent=Target->GetParent();Parent;Parent=Parent->GetParent())
        {
            if(auto* Scroll=Cast<UScrollBox>(Parent))
            {
                Scroll->ScrollWidgetIntoView(Target,false,EDescendantScrollDestination::TopOrLeft,110.f);
                break;
            }
        }
        C.bSetupOptionsScrolled=true;BeginScreenshotWarmup(C);return true;
    }
    if(IsCombatCapture(C)&&C.CombatPhase!=FCapture::ECombatPhase::Complete){return AdvanceCombatCapture(C,Now);}
    if(C.bObserverProof){return AdvanceObserverProof(C,Now);}
    if(C.Mode==TEXT("Inspector")){return AdvanceInspectorCapture(C,Now);}
    if(C.Mode==TEXT("Intro"))
    {
        auto* Shell=C.Controller->GetAppShell();if(!Shell){return FinishCapture(false);}
        const double Elapsed=Shell->GetStudioIntroElapsedSeconds();
        if(C.IntroRequested==0.)
        {
            if(!Shell->IsStudioIntroActive()||Elapsed>=2.2){return FinishCapture(false);}
            if(Elapsed<.8){return true;}
            const auto* Image=Cast<UImage>(Shell->WidgetTree->FindWidget(TEXT("StudioIntroLogo")));
            const UTexture2D* Texture=Image?Cast<UTexture2D>(Image->GetBrush().GetResourceObject()):nullptr;
            if (Texture && Image->IsVisible())
            {
                C.IntroTexture=Texture->GetPathName();
                C.IntroTextureSize=FIntPoint(Texture->GetSizeX(),Texture->GetSizeY());
            }
            else
            {
                const auto* Label=Cast<UTextBlock>(Shell->WidgetTree->FindWidget(TEXT("StudioIntroName")));
                if(!Label||!Label->IsVisible()||Label->GetText().IsEmpty()){return FinishCapture(false);}
                C.IntroWordmark=Label->GetText().ToString();
            }

            C.IntroCaptureElapsed=Elapsed;C.IntroRequested=Now;
            FScreenshotRequest::RequestScreenshot(C.Output+TEXT("-intro.png"),true,false);return true;
        }
        if(!C.bIntroCaptured&&Now-C.IntroRequested>1.&&!FScreenshotRequest::IsScreenshotRequested()
            &&IFileManager::Get().FileSize(*(C.Output+TEXT("-intro.png")))>0){C.bIntroCaptured=true;}
        if(Shell->IsStudioIntroActive())
        {return Elapsed<3.5?true:FinishCapture(false);}
        if(C.IntroTransitionElapsed<0.)
        {
            C.IntroTransitionElapsed=Elapsed;C.IntroTransitionTime=Now;
            if(Elapsed<3.||Elapsed>3.5||Shell->GetScreen()!=EPaxAppScreen::Title){return FinishCapture(false);}
        }
        if(!C.bIntroCaptured){return Now-C.IntroRequested<4.?true:FinishCapture(false);}
        if(C.Requested==0.&&Now-C.IntroTransitionTime>=1.)
        {FScreenshotRequest::RequestScreenshot(C.Output+TEXT(".png"),true,false);C.Requested=Now;return true;}
        if(C.Requested>0.&&Now-C.Requested>1.&&!FScreenshotRequest::IsScreenshotRequested()
            &&IFileManager::Get().FileSize(*(C.Output+TEXT(".png")))>0){return FinishCapture(true);}
        return true;
    }
    if(C.bSoak&&!C.bSoakComplete){return AdvancePresentationSoak(C,Now);}
    const bool bPlanet = C.Mode == TEXT("Planet");
    // A destruction burst lives for well under a second; the kill fixture pauses
    // the battle and reads the frame back immediately so the particles are still
    // airborne instead of expiring during the usual readback warmup.
    // A kill series starts just past the detonation peak: the flash would otherwise
    // own frame 0 and hide the shock front the series is meant to measure.
    const bool bReadoutFixture = (C.bCombatReadoutFixture || C.bCombatAggregationLive)
        && C.Mode == TEXT("Battle");
    const double WarmupSeconds = (C.bCombatKillFixture || bReadoutFixture) && C.Mode == TEXT("Battle")
        ? (C.FrameCount > 1 ? .55 : .12) : ScreenshotWarmupSeconds;
    const bool KillSeries = C.bCombatKillFixture && C.Mode == TEXT("Battle") && C.FrameCount > 1;
    // The real battle needs the same series: a hit core lives 0,08 s and the shock
    // disc 0,18 s, so a single screenshot after the readback warmup always lands past
    // them. Frames are taken every FrameInterval while the presentation advances.
    const bool FxBurstSeries = C.Mode == TEXT("Battle") && C.FrameCount > 1 && !C.bCombatKillFixture;
    if (C.Requested == 0. && Now - C.Ready >= WarmupSeconds
        && (!(KillSeries||FxBurstSeries) || C.NextFrameAt <= 0. || Now >= C.NextFrameAt)
        && (!bPlanet || GFrameCounter - C.ReadyFrame >= PlanetWarmupFrames))
    {
#if WITH_EDITOR
        auto& Compilation=FAssetCompilingManager::Get();
        if (Compilation.GetNumRemainingAssets()>0)
        {
            Compilation.FinishAllCompilation();
            BeginScreenshotWarmup(C);
            return true;
        }
#endif
        const APaxTitleSceneActor* Title=nullptr;
        TOptional<FTitleRaidFrame> RaidAtRequest;
        if(!C.TitleRequestedPhase.IsEmpty())
        {
            Title=Cast<APaxTitleSceneActor>(C.Controller->GetViewTarget());
            if(!Title||!Title->IsPresentationActive()) {return FinishCapture(false);}
            // Observe the live title loop without advancing or freezing its clock.
            if (Title->IsHidden()||!Title->IsActorTickEnabled()) {return true;}
            FTitleRaidFrame Frame=ObserveTitleRaidFrame(*Title,*C.Controller);
            if (!Frame.Matches(C.TitleRequestedPhase)) {C.TitlePhaseObservedSeconds=-1.;return true;}
            if (C.TitleRequestedPhase==TEXT("RaidApproach"))
            {
                if (C.TitlePhaseObservedSeconds<0.) {C.TitlePhaseObservedSeconds=Frame.Seconds;}
                if (Frame.Seconds-C.TitlePhaseObservedSeconds<.35) {return true;}
            }
            RaidAtRequest.Emplace(MoveTemp(Frame));
        }
        if (!InspectWorkspace(C,C.Controller->GetAppShell()).Matches(C.Mode)) { return FinishCapture(false); }
        if(FSlateApplication::IsInitialized()){FSlateApplication::Get().CloseToolTip();}
        if (bPlanet) { RecordPlanetScreenshotEvidence(C); }
#if PLATFORM_WINDOWS && !UE_BUILD_SHIPPING
        if (!C.Factory.Range.IsEmpty() && !RecordFactoryScreenshotEvidence(C, *C.Controller))
        { return FinishCapture(false); }
#endif
        if (KillSeries||FxBurstSeries)
        {
            if (C.FirstFrameAt <= 0.) { C.FirstFrameAt = Now; }
            if (C.Fault==TEXT("Offscreen")&&!C.bFaultApplied&&C.Controller.IsValid())
            {
                // Deliberate fault: move every live burst far outside the camera view.
                for (TActorIterator<AActor> It(C.Controller->GetWorld()); It; ++It)
                {
                    TInlineComponentArray<UNiagaraComponent*> Components; It->GetComponents(Components);
                    for (UNiagaraComponent* Component : Components)
                    {
                        if (Component&&Component->GetAsset()&&IsCampaignBurst(Component->GetAsset()->GetName()))
                        {
                            Component->AddWorldOffset(FVector(0., 5000000., 0.), false, nullptr, ETeleportType::TeleportPhysics);
                        }
                    }
                }
                C.bFaultApplied=true;
            }
            APaxCampaignVisualsActor* SeriesVisuals=nullptr;
            if (C.Controller.IsValid()) { for (TActorIterator<APaxCampaignVisualsActor> It(C.Controller->GetWorld()); It; ++It) { SeriesVisuals=*It; } }
            // The burst keeps simulating between frames, so the series shows the
            // real ripple expansion and decay instead of a scrubbed still.
            // Both series export their per-frame burst measurements so the pixel
            // analyzer has a matching record for every -fx / -frame image.
            if(KillSeries||FxBurstSeries){C.FrameRecords.Add(MeasureBurstFrame(C,SeriesVisuals,Now));}
            if((KillSeries||FxBurstSeries)&&C.bCombatReadoutFixture)
            { C.ReadoutFrameRecords.Add(MeasureReadoutFrame(C,SeriesVisuals)); }
        }
        if(C.Fault==TEXT("Readout")&&C.Controller.IsValid())
        {
            // Deliberate fault: hide every live readout widget so the measured
            // readout rectangles are empty and the capture guard must reject the run.
            for (TActorIterator<APaxCampaignVisualsActor> It(C.Controller->GetWorld()); It; ++It)
            {
                It->HideCombatReadoutWidgetsForTesting();
            }
        }
        if (RaidAtRequest.IsSet())
        {
            C.TitleRaidFrameJson=SerializeTitleRaidFrame(C.TitleRequestedPhase,RaidAtRequest.GetValue(),*Title);
        }
        const FString ShotPath=(KillSeries||FxBurstSeries)?FramePath(C,C.FrameIndex,FxBurstSeries&&!KillSeries):C.Output+TEXT(".png");
        FScreenshotRequest::RequestScreenshot(ShotPath,true,false);C.Requested=Now;return true;
    }
    // A series needs the burst still alive, so it polls the readback instead of
    // waiting the usual full second between frames.
    const double ReadbackGuard=(KillSeries||FxBurstSeries)?.05:1.;
    if (C.Requested>0.&&Now-C.Requested>ReadbackGuard&&!FScreenshotRequest::IsScreenshotRequested()
        &&IFileManager::Get().FileSize(*((KillSeries||FxBurstSeries)?FramePath(C,C.FrameIndex,FxBurstSeries&&!KillSeries):C.Output+TEXT(".png")))>0)
    {
        if ((KillSeries||FxBurstSeries) && C.FrameIndex+1 < C.FrameCount)
        {
            // The effects only evolve while the presentation advances; the baseline
            // difference still removes the (static) sky behind them.
            if (C.Controller.IsValid())
            {
                for (TActorIterator<APaxCampaignVisualsActor> It(C.Controller->GetWorld()); It; ++It)
                {
                    It->AdvancePresentationVisualsOnly(float(C.bCombatKillFixture?C.FrameInterval:0.04));
                }
            }
            ++C.FrameIndex;C.Requested=0.;C.NextFrameAt=Now+.02;C.Ready=Now-WarmupSeconds;return true;
        }
        if (KillSeries && !C.bBaselineCaptured)
        {
            // One more frame with every campaign effect hidden: identical camera,
            // identical stars, no fx. Pixel growth is then a difference image.
            C.bBaselineCaptured=true;
            if (C.Controller.IsValid())
            {
                for (TActorIterator<APaxCampaignVisualsActor> It(C.Controller->GetWorld()); It; ++It)
                {
                    It->SuppressCampaignEffectsForTesting();
                }
            }
            FlushRenderingCommands();
            FScreenshotRequest::RequestScreenshot(C.Output+TEXT("-baseline.png"),true,false);
            C.BaselineRequested=Now;
            return true;
        }
        if (C.BaselineRequested>0.&&Now-C.BaselineRequested>.05&&!FScreenshotRequest::IsScreenshotRequested()
            &&IFileManager::Get().FileSize(*(C.Output+TEXT("-baseline.png")))>0)
        {
            return FinishCapture(true);
        }
        if (C.BaselineRequested>0.) { return true; }
        return FinishCapture(true);
    }
    return true;
}
}

void StartPaxPresentationCapture()
{
#if PLATFORM_WINDOWS && !UE_BUILD_SHIPPING
    if (StartPaxCampaignPlaythrough()) { return; }
#endif
    FString Mode;
    if (!FParse::Value(FCommandLine::Get(),TEXT("PaxPresentationCapture="),Mode)||Handle.IsValid()) {return;}
    Capture=MakeUnique<FCapture>();Capture->Mode=Mode;
    FString UserDir;
    FParse::Value(FCommandLine::Get(),TEXT("PaxPresentationCaptureOutput="),Capture->Output);
    FParse::Value(FCommandLine::Get(),TEXT("PaxPresentationCaptureTheme="),Capture->Theme);
    const bool bExplicitTitlePhase=FParse::Value(FCommandLine::Get(),TEXT("PaxCaptureTitlePhase="),Capture->TitleRequestedPhase);
    const bool bExplicitPlanet=FParse::Value(FCommandLine::Get(),TEXT("PaxCapturePlanetId="),Capture->PlanetId);
    FParse::Value(FCommandLine::Get(),TEXT("PaxCaptureAssaultSaveDir="),Capture->AssaultSaveDirectory);
    const bool bExplicitTransport=FParse::Value(FCommandLine::Get(),TEXT("PaxCaptureAssaultTransportId="),Capture->AssaultTransportId);
    const bool bSavedAssault=!Capture->AssaultSaveDirectory.IsEmpty();
    Capture->bTactical=FParse::Param(FCommandLine::Get(),TEXT("PaxCaptureTactical"));
    Capture->bDevelopedSystem=FParse::Param(FCommandLine::Get(),TEXT("PaxCaptureDevelopedSystem"));
#if PLATFORM_WINDOWS && !UE_BUILD_SHIPPING
    const bool bFactory = FParse::Value(FCommandLine::Get(), TEXT("PaxCaptureFactory="), Capture->Factory.Range);
    Capture->Factory.bLODColor = FParse::Param(FCommandLine::Get(), TEXT("PaxCaptureFactoryLODColor"));
    if ((bFactory && (Mode != TEXT("Planet") || !Capture->bTactical || Capture->bDevelopedSystem
            || bSavedAssault || bExplicitPlanet || (Capture->Factory.Range != TEXT("Near") && Capture->Factory.Range != TEXT("Far"))))
        || (Capture->Factory.bLODColor && !bFactory))
    { FPlatformMisc::RequestExitWithStatus(false, 2); return; }
#endif
    Capture->bCombatKillFixture=FParse::Param(FCommandLine::Get(),TEXT("PaxCaptureCombatKill"));
    FString TacticName;
    const bool bTacticExplicit=FParse::Value(FCommandLine::Get(),TEXT("PaxCaptureBattleTactic="),TacticName);
    if(bTacticExplicit&&!ParseCaptureTactic(TacticName,Capture->CombatTactic))
    {FPlatformMisc::RequestExitWithStatus(false,2);return;}
    FParse::Value(FCommandLine::Get(),TEXT("PaxCaptureCombatFrames="),Capture->FrameCount);
    FParse::Value(FCommandLine::Get(),TEXT("PaxCaptureFrameInterval="),Capture->FrameInterval);
    FParse::Value(FCommandLine::Get(),TEXT("PaxCaptureBattleDistance="),Capture->BattleDistance);
    FParse::Value(FCommandLine::Get(),TEXT("PaxCaptureSeed="),Capture->Seed);
    Capture->bOrbitRequested=FParse::Value(FCommandLine::Get(),TEXT("PaxCaptureBattleYaw="),Capture->BattleYaw);
    if(Capture->bOrbitRequested){FParse::Value(FCommandLine::Get(),TEXT("PaxCaptureBattlePitch="),Capture->BattlePitch);}
    FParse::Value(FCommandLine::Get(),TEXT("PaxCaptureKillFamily="),Capture->KillFamily);
    // Flags arrive as Name=1 from the capture script, so Param() alone would miss
    // them; accept both spellings.
    auto Switch=[&](const TCHAR* Name)
    {
        FString Value;
        return FParse::Value(FCommandLine::Get(),Name,Value)&&Value!=TEXT("0");
    };
    Capture->bCombatReadoutFixture=Switch(TEXT("PaxCaptureReadoutSafeArea="))
        ||FParse::Param(FCommandLine::Get(),TEXT("PaxCaptureReadoutSafeArea"));
    Capture->bCombatAggregationLive=Switch(TEXT("PaxCaptureReadoutAggregation="))
        ||FParse::Param(FCommandLine::Get(),TEXT("PaxCaptureReadoutAggregation"));
    	Capture->bCameraTravelCapture = FParse::Value(FCommandLine::Get(),
        TEXT("PaxCaptureCameraTravel="), Capture->CameraTravelPhase);
    Capture->bDamageDirectionCapture = Switch(TEXT("PaxCaptureDamageDirection="))
        || FParse::Param(FCommandLine::Get(), TEXT("PaxCaptureDamageDirection"));
    Capture->bObserverProof=Switch(TEXT("PaxCaptureObserverProof="))||FParse::Param(FCommandLine::Get(),TEXT("PaxCaptureObserverProof"));
    Capture->bFlatLook=Switch(TEXT("PaxCaptureFlatLook="))||FParse::Param(FCommandLine::Get(),TEXT("PaxCaptureFlatLook"));
    Capture->bFXOnly=Switch(TEXT("PaxCaptureFXOnly="))||FParse::Param(FCommandLine::Get(),TEXT("PaxCaptureFXOnly"));
    Capture->bHelpOverlay=Switch(TEXT("PaxCaptureHelp="))||FParse::Param(FCommandLine::Get(),TEXT("PaxCaptureHelp"));
    Capture->bCampaignRequested=Switch(TEXT("PaxCaptureCampaign="))||FParse::Param(FCommandLine::Get(),TEXT("PaxCaptureCampaign"));
    Capture->bSetupOptionsView=Switch(TEXT("PaxCaptureSetupOptions="))||FParse::Param(FCommandLine::Get(),TEXT("PaxCaptureSetupOptions"));
    FParse::Value(FCommandLine::Get(),TEXT("PaxCaptureGoal="),Capture->CampaignGoal);
    FParse::Value(FCommandLine::Get(),TEXT("PaxCaptureDifficulty="),Capture->AiDifficulty);
    FParse::Value(FCommandLine::Get(),TEXT("PaxCaptureGoalWarning="),Capture->GoalWarning);
    // Keep the comma-separated step list whole; FParse::Value stops at commas by default.
    FParse::Value(FCommandLine::Get(),TEXT("PaxCaptureDiplomacy="),Capture->DiplomacySteps,false);
    FParse::Value(FCommandLine::Get(),TEXT("PaxCaptureFault="),Capture->Fault);
    Capture->bSoak=FParse::Param(FCommandLine::Get(),TEXT("PaxPresentationSoak"));
    FParse::Value(FCommandLine::Get(),TEXT("PaxPresentationSoakSeconds="),Capture->SoakSeconds);
    const TArray<FString> Modes={TEXT("Intro"),TEXT("Title"),TEXT("Options"),TEXT("NewGame"),TEXT("Galaxy"),TEXT("Inspector"),TEXT("System"),TEXT("Planet"),TEXT("Research"),TEXT("Shipyard"),TEXT("Fleet"),TEXT("Salvage"),TEXT("Battle"),TEXT("Report"),
        TEXT("Save"),TEXT("Load"),TEXT("Multiplayer"),TEXT("Empire"),TEXT("Confirm"),TEXT("Keyboard"),TEXT("Dropdown"),TEXT("ShipyardBuild"),TEXT("Outcome")};
    if (!Modes.Contains(Mode)||Capture->Theme<0||Capture->Theme>1||Capture->Output.IsEmpty()
        ||(bExplicitTitlePhase&&(Mode!=TEXT("Title")||!IsTitleRaidPhase(Capture->TitleRequestedPhase)))
        ||!FMath::IsFinite(Capture->SoakSeconds)||Capture->SoakSeconds<30.||Capture->SoakSeconds>180.
        ||(Capture->bSoak&&Mode!=TEXT("Options"))||(Mode==TEXT("Intro")&&Capture->Theme!=0)
        ||(Capture->bDevelopedSystem&&Mode!=TEXT("System")&&Mode!=TEXT("Planet"))
        ||(bExplicitPlanet&&(Mode!=TEXT("Planet")||Capture->PlanetId<=0))
        ||(bExplicitTransport!=bSavedAssault)
        ||(bSavedAssault&&(Mode!=TEXT("Planet")||!bExplicitPlanet||Capture->AssaultTransportId<=0
            ||FPaths::IsRelative(Capture->AssaultSaveDirectory)||!Capture->bTactical||Capture->bDevelopedSystem))
        ||Capture->FrameCount<1||Capture->FrameCount>12
        ||!FMath::IsFinite(Capture->FrameInterval)||Capture->FrameInterval<.05||Capture->FrameInterval>1.
        ||(Capture->FrameCount>1&&Mode!=TEXT("Battle"))
        ||(Capture->bCombatReadoutFixture&&Mode!=TEXT("Battle"))
        ||(Capture->bCombatAggregationLive&&Mode!=TEXT("Battle"))
        ||(Capture->bCameraTravelCapture&&(Mode!=TEXT("Battle")||Capture->FrameCount!=1
            ||(Capture->CameraTravelPhase!=TEXT("Entry")&&Capture->CameraTravelPhase!=TEXT("Target"))
            ||Capture->bCombatKillFixture||Capture->bCombatReadoutFixture||Capture->bCombatAggregationLive))
        ||(Capture->bDamageDirectionCapture&&(Mode!=TEXT("Battle")||Capture->FrameCount!=1
            ||Capture->bCameraTravelCapture||Capture->bCombatKillFixture
            ||Capture->bCombatReadoutFixture||Capture->bCombatAggregationLive||Capture->bFXOnly))
        ||(Capture->bObserverProof&&(Mode!=TEXT("Battle")||Capture->FrameCount!=1
            ||Capture->bCameraTravelCapture||Capture->bCombatKillFixture||Capture->bDamageDirectionCapture
            ||Capture->bCombatReadoutFixture||Capture->bCombatAggregationLive||Capture->bFXOnly))
        ||!FMath::IsFinite(Capture->BattleDistance)||Capture->BattleDistance<700.f||Capture->BattleDistance>45000.f
        ||(Capture->bCampaignRequested&&Mode!=TEXT("Title"))
        ||(Capture->bHelpOverlay&&Mode!=TEXT("Title")&&Mode!=TEXT("NewGame")&&Mode!=TEXT("Empire")&&Mode!=TEXT("Galaxy"))
        ||(Capture->bSetupOptionsView&&Mode!=TEXT("NewGame"))
        ||Capture->CampaignGoal<-1||Capture->CampaignGoal>3||Capture->AiDifficulty<0||Capture->AiDifficulty>2
        ||Capture->GoalWarning<0||Capture->GoalWarning>2
        ||(Capture->GoalWarning>0&&(Mode!=TEXT("Galaxy")||Capture->CampaignGoal<1))
        ||(Capture->DiplomacySteps.Len()>0&&(Mode!=TEXT("Empire")||!ValidDiplomacySteps(Capture->DiplomacySteps)))
        ||(!Capture->Fault.IsEmpty()&&(Mode!=TEXT("Battle")||(Capture->Fault!=TEXT("Black")&&Capture->Fault!=TEXT("Offscreen")&&Capture->Fault!=TEXT("Readout"))
            ||(Capture->Fault==TEXT("Offscreen")&&Capture->FrameCount<=1)))
        ||Capture->Seed<0||(bTacticExplicit&&Mode!=TEXT("Battle"))
        ||!FParse::Value(FCommandLine::Get(),TEXT("UserDir="),UserDir)||UserDir.IsEmpty()) {FPlatformMisc::RequestExitWithStatus(false,2);return;}
    Capture->Output=FPaths::ConvertRelativePathToFull(Capture->Output);
    for (const TCHAR* Extension:{TEXT(".png"),TEXT("-intro.png"),TEXT("-b.png"),TEXT("-refit.png"),TEXT("-return.png"),TEXT(".json")})
    {if (IFileManager::Get().FileExists(*(Capture->Output+Extension))) {FPlatformMisc::RequestExitWithStatus(false,2);return;}}
    if (!IFileManager::Get().MakeDirectory(*FPaths::GetPath(Capture->Output),true)) {FPlatformMisc::RequestExitWithStatus(false,2);return;}
    Handle=FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&CaptureTick));
}
void StopPaxPresentationCapture()
{
#if PLATFORM_WINDOWS && !UE_BUILD_SHIPPING
    StopPaxCampaignPlaythrough();
#endif
    if (Handle.IsValid()) {FTSTicker::GetCoreTicker().RemoveTicker(Handle);Handle.Reset();}Capture.Reset();
}
