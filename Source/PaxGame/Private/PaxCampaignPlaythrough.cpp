#include "PaxCampaignPlaythrough.h"

#if PLATFORM_WINDOWS && !UE_BUILD_SHIPPING
#include "PaxAppShellWidget.h"
#include "PaxCampaignVisualsActor.h"
#include "PaxCampaignSubsystem.h"
#include "PaxGalaxyPlayerController.h"
#include "PaxGalaxyMapActor.h"
#include "PaxGameUserSettings.h"
#include "PaxShellActionButton.h"
#include "Blueprint/WidgetTree.h"
#include "Camera/CameraComponent.h"
#include "Containers/Ticker.h"
#include "Dom/JsonObject.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "HAL/FileManager.h"
#include "Misc/CommandLine.h"
#include "Misc/FileHelper.h"
#include "Misc/Parse.h"
#include "Misc/Paths.h"
#include "Serialization/JsonSerializer.h"
#include "Styling/CoreStyle.h"
#include "Widgets/Layout/SBorder.h"
#include "Widgets/Layout/SBox.h"
#include "Widgets/Text/STextBlock.h"
#include "Widgets/SBoxPanel.h"
#include "Widgets/SOverlay.h"
#include "UnrealClient.h"

DEFINE_LOG_CATEGORY_STATIC(LogPaxPlaythrough, Log, All);

namespace
{
enum class EView { Opening, Colony, Research, Shipyard, Fleet, Travel, Battle, Report, Orbit, Empire };
enum class EPresentation { Waiting, Ready, Invalid };
enum class ESpectatorPhase : uint8 { None, PlayerHold, PlayerCaptured, CpuEnter, CpuHold, CpuCaptured, PlayerEnter, RestoreHold };
constexpr double ScreenTimeoutSeconds = 20.;

struct FOrder
{
    uint64 Tick = 0;
    EView View = EView::Opening;
    FString Label;
    FPaxCampaignCommand Command;
};

struct FRun
{
    TArray<FOrder> Orders;
    TArray<int32> CapturedPlanets;
    FString Output;
    FString StateHash;
    uint64 FinalTick = 0;
    int32 DomainFormat = 0;
    // Pinned goal for menu-started replays; 0 keeps old fixtures on Free play.
    int32 CampaignGoal = 0;
    // Pinned rule profile for menu-started replays; old format-14 fixtures predate decision events.
    int32 DecisionEventsVersion = 0;
    TWeakObjectPtr<APaxGalaxyPlayerController> Controller;
    TWeakObjectPtr<APaxGalaxyMapActor> Map;
    TWeakObjectPtr<APaxCampaignVisualsActor> Visuals;
    TWeakObjectPtr<UGameViewportClient> Viewport;
    TSharedPtr<SWidget> Overlay;
    TSharedPtr<STextBlock> Status;
    double StartDeadline = FPlatformTime::Seconds() + 600.;
    double NextActionTime = 0.;
    double LastFrameTime = 0.;
    double CompletedTime = 0.;
    double PresentationDeadline = 0.;
    double SpectatorDeadline = 0.;
    int32 NextOrder = 0;
    int32 PresentedOrder = INDEX_NONE;
    int32 BattleId = 0;
    EView LastView = EView::Opening;
    int32 ViewPlanet = 0;
    EPaxAppScreen RestoreScreen = EPaxAppScreen::Galaxy;
    ESpectatorPhase SpectatorPhase = ESpectatorPhase::None;
    int32 PerspectiveSwitches = 0;
    int32 PerspectiveScreenshots = 0;
    int32 CpuOverviewReadyCount = 0, PlayerViewReadyCount = 0;
    bool bCapturePerspectiveCheckpoint = false;
    bool bSawNewGame = false;
    bool bFrontierReady = false;
    bool bStartedThroughMenu = false;
    bool bStarted = false;
    bool bEnteredGalaxy = false;
    bool bBattleSelectionRequested = false;
    bool bPassed = false;
    bool bResearchScreen = false;
    bool bShipyardScreen = false;
    bool bBattleScreen = false;
    bool bBattleReport = false;
    bool bQuit = false;
    bool bBatch = false;
    bool bScreenshotRequested = false;
};

TUniquePtr<FRun> Run;
FTSTicker::FDelegateHandle Ticker;

const TMap<FString, EView>& Views()
{
    static const TMap<FString, EView> Values = {
        {TEXT("opening"), EView::Opening}, {TEXT("colony"), EView::Colony},
        {TEXT("research"), EView::Research}, {TEXT("shipyard"), EView::Shipyard},
        {TEXT("fleet"), EView::Fleet}, {TEXT("travel"), EView::Travel},
        {TEXT("battle"), EView::Battle}, {TEXT("report"), EView::Report}, {TEXT("orbit"), EView::Orbit},
        {TEXT("empire"), EView::Empire}
    };
    return Values;
}

bool ReadInteger(const FJsonObject& Object, const TCHAR* Key, int32& Out, int32 Minimum, int32 Maximum, bool bRequired = true)
{
    if (!bRequired && !Object.HasField(Key)) { return true; }
    double Value = 0.;
    if (!Object.TryGetNumberField(Key, Value) || !FMath::IsFinite(Value) || Value < Minimum || Value > Maximum
        || Value != static_cast<int32>(Value)) { return false; }
    Out = static_cast<int32>(Value);
    return true;
}

bool ReadIds(const FJsonObject& Object, const TCHAR* Key, TArray<int32>& Ids, bool bRequired = false)
{
    if (!bRequired && !Object.HasField(Key)) { return true; }
    const TArray<TSharedPtr<FJsonValue>>* Values = nullptr;
    if (!Object.TryGetArrayField(Key, Values) || !Values || Values->IsEmpty()
        || Values->Num() > FPaxCampaign::MaxCommandShips) { return false; }
    for (const auto& Value : *Values)
    {
        double Id = 0.;
        if (!Value || !Value->TryGetNumber(Id) || !FMath::IsFinite(Id) || Id < 1. || Id > 1000000.
            || Id != static_cast<int32>(Id)) { return false; }
        Ids.Add(static_cast<int32>(Id));
    }
    return true;
}

bool ReadOrder(const FJsonObject& Object, FOrder& Out)
{
    int32 Tick = 0, Kind = 0, Tactic = 0;
    FString ViewName, DesignName;
    auto& Cmd = Out.Command;
    if (!ReadInteger(Object, TEXT("tick"), Tick, 0, 30000)
        || !ReadInteger(Object, TEXT("kind"), Kind, 0, static_cast<int32>(EPaxCampaignCommandKind::FreePort))
        || !Object.TryGetStringField(TEXT("stage"), ViewName)
        || !Object.TryGetStringField(TEXT("label"), Out.Label) || Out.Label.IsEmpty() || Out.Label.Len() > 140)
    { return false; }

    const EView* View = Views().Find(ViewName);
    if (!View) { return false; }
    Out.Tick = Tick;
    Out.View = *View;
    Cmd.Kind = static_cast<EPaxCampaignCommandKind>(Kind);
    switch (Cmd.Kind)
    {
    case EPaxCampaignCommandKind::Research: case EPaxCampaignCommandKind::Building:
    case EPaxCampaignCommandKind::Design: case EPaxCampaignCommandKind::Ship:
    case EPaxCampaignCommandKind::Refit: case EPaxCampaignCommandKind::Move:
    case EPaxCampaignCommandKind::Colonize: case EPaxCampaignCommandKind::Tactic:
    case EPaxCampaignCommandKind::BattleMove: case EPaxCampaignCommandKind::Navigate:
    case EPaxCampaignCommandKind::Attack: case EPaxCampaignCommandKind::Target:
    case EPaxCampaignCommandKind::Retreat: case EPaxCampaignCommandKind::EscortShip:
    case EPaxCampaignCommandKind::FleetAssign: case EPaxCampaignCommandKind::FleetTactic:
    case EPaxCampaignCommandKind::DefendOrbit: case EPaxCampaignCommandKind::Ability:
    case EPaxCampaignCommandKind::SiegePlanet: case EPaxCampaignCommandKind::CeasePlanetAssault:
    case EPaxCampaignCommandKind::Salvage: case EPaxCampaignCommandKind::FrontierSector:
    case EPaxCampaignCommandKind::FreePort:
        break;
    default:
        return false;
    }
    if (Cmd.Kind == EPaxCampaignCommandKind::Design
        && (!Object.TryGetStringField(TEXT("name"), DesignName) || DesignName.IsEmpty() || DesignName.Len() > 48))
    { return false; }
    if (!ReadInteger(Object, TEXT("planet"), Cmd.PlanetId, 1, 1000000, false)
        || !ReadInteger(Object, TEXT("definition"), Cmd.DefinitionId, 1, 1000000, false)
        || !ReadInteger(Object, TEXT("design"), Cmd.DesignId, 1, 1000000, false)
        || !ReadInteger(Object, TEXT("ship"), Cmd.ShipId, 1, 1000000, false)
        || !ReadInteger(Object, TEXT("target"), Cmd.TargetShipId, 1, 1000000, false)
        || !ReadInteger(Object, TEXT("destination"), Cmd.DestinationSystemId, 1, 1000000, false)
        || !ReadInteger(Object, TEXT("hull"), Cmd.HullId, 1, 1000000, false)
        || !ReadInteger(Object, TEXT("core"), Cmd.CoreId, 1, 1000000, false)
        || !ReadInteger(Object, TEXT("x"), Cmd.X, -12000, 12000, false)
        || !ReadInteger(Object, TEXT("y"), Cmd.Y, -12000, 12000, false)
        || !ReadInteger(Object, TEXT("tactic"), Tactic, 0, static_cast<int32>(EPaxCampaignTactic::KeepRange), false))
    { return false; }
    TArray<int32> Ships, Modules;
    if (!ReadIds(Object, TEXT("ships"), Ships) || !ReadIds(Object, TEXT("modules"), Modules)) { return false; }
    Cmd.Name = TCHAR_TO_UTF8(*DesignName);
    Cmd.Tactic = static_cast<EPaxCampaignTactic>(Tactic);
    for (const int32 Id : Ships) { Cmd.ShipIds.push_back(Id); }
    for (const int32 Id : Modules) { Cmd.ModuleIds.push_back(Id); }
    return true;
}

bool LoadReplay(const FString& Path, FRun& Out)
{
    const int64 Size = IFileManager::Get().FileSize(*Path);
    FString Source;
    TSharedPtr<FJsonObject> Document;
    if (Size <= 0 || Size > 128 * 1024 || !FFileHelper::LoadFileToString(Source, *Path)
        || !FJsonSerializer::Deserialize(TJsonReaderFactory<>::Create(Source), Document) || !Document)
    { return false; }

    int32 Schema = 0, Seed = 0, Systems = 0, Race = 0, Format = 0, FinalTick = 0, DecisionEvents = 0;
    if (!ReadInteger(*Document, TEXT("schema"), Schema, 1, 1)
        || !ReadInteger(*Document, TEXT("seed"), Seed, 42, 42)
        || !ReadInteger(*Document, TEXT("systems"), Systems, 8, 8)
        || !ReadInteger(*Document, TEXT("race"), Race, 2, 2)
        || !ReadInteger(*Document, TEXT("domainFormat"), Format, FPaxCampaign::ResearchPacingFormatVersion, FPaxCampaign::FreePortFormatVersion)
        || (Format != FPaxCampaign::ResearchPacingFormatVersion && Format != FPaxCampaign::FreePortFormatVersion)
        || !ReadInteger(*Document, TEXT("campaignGoal"), Out.CampaignGoal, 0, 3, false)
        || !ReadInteger(*Document, TEXT("decisionEventsVersion"), DecisionEvents, 0, 1, false)
        || !ReadInteger(*Document, TEXT("finalTick"), FinalTick, 1, 30000)
        || !ReadIds(*Document, TEXT("capturedPlanets"), Out.CapturedPlanets, true)
        || !Document->TryGetStringField(TEXT("tableStateHash"), Out.StateHash) || !Out.StateHash.IsNumeric() || Out.StateHash.Len() > 20)
    { return false; }
    TSet<int32> UniquePlanets;
    for (const int32 Id : Out.CapturedPlanets) { UniquePlanets.Add(Id); }
    if (UniquePlanets.Num() != Out.CapturedPlanets.Num()
        || (Format == FPaxCampaign::ResearchPacingFormatVersion && UniquePlanets.Num() != 2)) { return false; }
    Out.DomainFormat = Format;
    Out.FinalTick = FinalTick;
    Out.DecisionEventsVersion = DecisionEvents;
    const TArray<TSharedPtr<FJsonValue>>* Orders = nullptr;
    if (!Document->TryGetArrayField(TEXT("orders"), Orders) || !Orders || Orders->Num() < 10 || Orders->Num() > 256)
    { return false; }
    uint64 LastTick = 0;
    for (const auto& Value : *Orders)
    {
        const TSharedPtr<FJsonObject>* Object = nullptr;
        FOrder Order;
        if (!Value || !Value->TryGetObject(Object) || !Object || !Object->IsValid()
            || !ReadOrder(**Object, Order) || Order.Tick < LastTick || Order.Tick > Out.FinalTick)
        { return false; }
        LastTick = Order.Tick;
        Out.Orders.Add(MoveTemp(Order));
    }
    return Out.Orders[0].Tick == 0 && (Format == FPaxCampaign::FreePortFormatVersion || LastTick == Out.FinalTick);
}

void AddOverlay(FRun& Current, UGameViewportClient& Viewport)
{
    Current.Viewport = &Viewport;
    Current.Overlay = SNew(SOverlay).Visibility(EVisibility::HitTestInvisible)
        + SOverlay::Slot().HAlign(HAlign_Center).VAlign(VAlign_Bottom).Padding(20.f, 0.f, 20.f, 62.f)
        [
            SNew(SBorder).BorderImage(FCoreStyle::Get().GetBrush("WhiteBrush"))
            .BorderBackgroundColor(FLinearColor(0.018f, 0.032f, 0.050f, 0.94f)).Padding(FMargin(16.f, 9.f))
            [
                SNew(SVerticalBox)
                + SVerticalBox::Slot().AutoHeight().Padding(0.f, 0.f, 0.f, 3.f)
                [
                    SNew(STextBlock).Text(FText::FromString(TEXT("PAX AETERNA   /   ZUSCHAUER-PRÜFLAUF")))
                    .Font(FCoreStyle::GetDefaultFontStyle("Bold", 11)).ColorAndOpacity(FLinearColor(0.45f, 0.80f, 0.92f))
                ]
                + SVerticalBox::Slot().AutoHeight()
                [
                    SAssignNew(Current.Status, STextBlock).Font(FCoreStyle::GetDefaultFontStyle("Regular", 14))
                    .ColorAndOpacity(FLinearColor(0.92f, 0.96f, 1.f)).WrapTextAt(630.f)
                ]
            ]
        ];
    Viewport.AddViewportWidgetContent(Current.Overlay.ToSharedRef(), 900);
}

bool SetObserverPerspective(FRun& Current,int32 EmpireId)
{
    if(!Current.Map.IsValid()||!Current.Visuals.IsValid())return false;
    Current.Map->SetObserverEmpireId(EmpireId);
    Current.Visuals->SetObserverEmpireId(EmpireId);
    return Current.Map->GetObserverEmpireId()==EmpireId;
}

FString PerspectiveSummary(const FPaxCampaign& Domain,int32 EmpireId)
{
    const auto& State=Domain.GetState();
    int32 Known=0,OwnShips=0,Contacts=0,OwnColonies=0;
    for(const auto& System:State.Systems)Known+=Domain.IsSystemDiscovered(EmpireId,System.Id)?1:0;
    for(const auto& Ship:State.Ships)
    {
        if(Ship.Hull<=0)continue;
        if(Ship.OwnerEmpireId==EmpireId)++OwnShips;
        else if(Domain.CanDetectGalaxyShip(EmpireId,Ship))++Contacts;
    }
    for(const auto& Planet:State.Planets)if(!Planet.bDestroyed&&Planet.OwnerEmpireId==EmpireId)++OwnColonies;
    const TCHAR* Side=EmpireId==State.PlayerEmpireId?TEXT("TERRANER"):TEXT("CPU-GEGNER");
    return FString::Printf(TEXT("%s-PERSPEKTIVE  ·  %d/%d Systeme aufgeklärt  ·  %d eigene Schiffe  ·  %d Sensor-Kontakte  ·  %d Kolonien"),
        Side,Known,static_cast<int32>(State.Systems.size()),OwnShips,Contacts,OwnColonies);
}

EPaxAppScreen ScreenForView(EView View)
{
    switch(View)
    {
    case EView::Colony:case EView::Orbit:return EPaxAppScreen::Planet;
    case EView::Research:return EPaxAppScreen::Research;
    case EView::Shipyard:return EPaxAppScreen::Shipyard;
    case EView::Fleet:return EPaxAppScreen::Fleet;
    case EView::Battle:case EView::Report:return EPaxAppScreen::Battle;
    case EView::Empire:return EPaxAppScreen::Empire;
    default:return EPaxAppScreen::Galaxy;
    }
}

FString ClickPath(const FOrder& Order)
{
    switch(Order.Command.Kind)
    {
    case EPaxCampaignCommandKind::Research:return TEXT("Bedienweg: Forschung öffnen → Techknoten wählen → Forschung starten");
    case EPaxCampaignCommandKind::Building:return TEXT("Bedienweg: eigenen Planeten öffnen → Gebäudekarte anklicken");
    case EPaxCampaignCommandKind::Design:case EPaxCampaignCommandKind::Ship:case EPaxCampaignCommandKind::Refit:
        return TEXT("Bedienweg: Planet → Werft → erforschtes Design wählen → Bauauftrag");
    case EPaxCampaignCommandKind::Move:case EPaxCampaignCommandKind::Navigate:
        return TEXT("Bedienweg: Schiff links anklicken → Zielsystem / Planet rechts anklicken");
    case EPaxCampaignCommandKind::Colonize:
        return TEXT("Bedienweg: Kolonieschiff wählen → freien Planeten rechts anklicken → besiedeln");
    case EPaxCampaignCommandKind::Attack:case EPaxCampaignCommandKind::Target:case EPaxCampaignCommandKind::SiegePlanet:
        return TEXT("Bedienweg: einzelnes Schiff wählen → feindliches Ziel rechts anklicken");
    case EPaxCampaignCommandKind::BattleMove:
        return TEXT("Bedienweg: Schiff im Gefecht wählen → taktischen Zielpunkt rechts anklicken");
    case EPaxCampaignCommandKind::Tactic:case EPaxCampaignCommandKind::FleetTactic:
        return TEXT("Bedienweg: Schiff oder Flotte wählen → Taktik-Schaltfläche anklicken");
    case EPaxCampaignCommandKind::FleetAssign:
        return TEXT("Bedienweg: mehrere Schiffe wählen → Gruppe 1–9 zuweisen");
    case EPaxCampaignCommandKind::DefendOrbit:
        return TEXT("Bedienweg: Verteidiger wählen → Orbit-Verteidigung einschalten");
    default:return TEXT("Bedienweg: Auswahl links anklicken → passende Aktion im Kontextmenü");
    }
}

void RequestPerspectiveScreenshot(FRun& Current,const TCHAR* Perspective)
{
    if(!Current.bCapturePerspectiveCheckpoint)return;
    const FString Directory=FPaths::GetPath(Current.Output)/TEXT("perspectives");
    IFileManager::Get().MakeDirectory(*Directory,true);
    const FString Path=Directory/FString::Printf(TEXT("stage-%02d-%s.png"),Current.NextOrder,Perspective);
    FScreenshotRequest::RequestScreenshot(Path,true,false);
    ++Current.PerspectiveScreenshots;
}

bool SelectBattle(UPaxAppShellWidget& Shell, int32 BattleId)
{
    TArray<UWidget*> Widgets;
    Shell.WidgetTree->GetAllWidgets(Widgets);
    for (UWidget* Widget : Widgets)
    {
        if (auto* Button = Cast<UPaxShellActionButton>(Widget); Button && Button->Action == TEXT("SelectBattle") && Button->Id == BattleId)
        {
            Button->OnClicked.Broadcast();
            return Shell.GetSelectedBattleId() == BattleId;
        }
    }
    return false;
}

EPresentation PresentOrder(FRun& Current, const FOrder& Order, APaxGalaxyPlayerController& PC,
    UPaxCampaignSubsystem& Session, double Now)
{
    auto& Shell = *PC.GetAppShell();
    const auto& Domain = *Session.GetCampaign();
    const bool bRequest = Current.PresentedOrder != Current.NextOrder;
    const bool bChanged = Current.LastView != Order.View;
    if (bRequest)
    {
        Current.PresentedOrder = Current.NextOrder;
        Current.PresentationDeadline = Now + ScreenTimeoutSeconds;
        Current.bBattleSelectionRequested = false;
    }
    EPaxAppScreen Expected = Shell.GetScreen();
    switch (Order.View)
    {
    case EView::Opening:
        Expected = EPaxAppScreen::Galaxy;
        break;
    case EView::Colony:
    case EView::Orbit:
        Expected = EPaxAppScreen::Planet;
        if (bRequest && Order.Command.PlanetId && (bChanged || Current.ViewPlanet != Order.Command.PlanetId))
        {
            Current.ViewPlanet = Order.Command.PlanetId;
            Shell.ShowPlanet(Current.ViewPlanet);
        }
        if (Shell.GetSelectedPlanetId() != Current.ViewPlanet) return EPresentation::Waiting;
        break;
    case EView::Research:
        Expected = EPaxAppScreen::Research;
        break;
    case EView::Shipyard:
        Expected = EPaxAppScreen::Shipyard;
        break;
    case EView::Fleet:
        Expected = EPaxAppScreen::Fleet;
        break;
    case EView::Travel:
        Expected = EPaxAppScreen::Galaxy;
        break;
    case EView::Empire:
        Expected = EPaxAppScreen::Empire;
        break;
    case EView::Battle:
        Expected = EPaxAppScreen::Battle;
        if (bRequest)
        {
            const auto* Ship = Domain.FindShip(Order.Command.ShipId);
            Current.BattleId = Ship ? Ship->BattleId : 0;
        }
        if (!Current.BattleId) return EPresentation::Invalid;
        break;
    case EView::Report:
        Expected = EPaxAppScreen::Battle;
        if (!Domain.GetBattleReport(Current.BattleId)) return EPresentation::Invalid;
        break;
    }

    if (Shell.GetScreen() != Expected)
    {
        if (bRequest && Order.View != EView::Colony && Order.View != EView::Orbit) Shell.ShowScreen(Expected);
        return EPresentation::Waiting;
    }
    if (Expected == EPaxAppScreen::Battle)
    {
        if (!Current.bBattleSelectionRequested && (bChanged || Shell.GetSelectedBattleId() != Current.BattleId))
        {
            if (SelectBattle(Shell, Current.BattleId)) Current.bBattleSelectionRequested = true;
            return EPresentation::Waiting;
        }
        if (Shell.GetSelectedBattleId() != Current.BattleId) return EPresentation::Waiting;
        const auto* Summary = Shell.WidgetTree->FindWidget(TEXT("BattleReportSummary"));
        if (Order.View == EView::Report && (!Summary || !Summary->GetParent() || !Summary->IsVisible()))
            return EPresentation::Waiting;
        Current.bBattleScreen |= Order.View == EView::Battle;
        Current.bBattleReport |= Order.View == EView::Report;
    }

    if (Order.View == EView::Travel && bChanged) PC.ShowGalaxyOverview();
    Current.bResearchScreen |= Expected == EPaxAppScreen::Research;
    Current.bShipyardScreen |= Expected == EPaxAppScreen::Shipyard;
    const int32 Speed = Expected == EPaxAppScreen::Battle ? 1 : 4;
    if (Session.GetSpeed() != Speed) Session.SetSpeed(Speed);
    Current.LastView = Order.View;
    return EPresentation::Ready;
}

void ShowStatus(FRun& Current, const FString& Line)
{
    if (Current.Status) { Current.Status->SetText(FText::FromString(Line)); }
    UE_LOG(LogPaxPlaythrough, Display, TEXT("%s"), *Line);
}

void RestorePlayerView(FRun& Current,UPaxAppShellWidget& Shell)
{
    Shell.ShowScreen(Current.RestoreScreen);
    if(Current.RestoreScreen==EPaxAppScreen::Planet&&Current.ViewPlanet>0)Shell.ShowPlanet(Current.ViewPlanet);
    Shell.SetVisibility(ESlateVisibility::Visible);
}

const TCHAR* OutcomeName(EPaxCampaignOutcome Outcome)
{
    switch (Outcome)
    {
    case EPaxCampaignOutcome::Victory: return TEXT("Victory");
    case EPaxCampaignOutcome::Defeat: return TEXT("Defeat");
    case EPaxCampaignOutcome::Draw: return TEXT("Draw");
    default: return TEXT("Ongoing");
    }
}

bool IsRecordedVictory(const FPaxCampaign& Domain, uint64 Tick, uint64 Hash)
{
    return Domain.GetState().Tick == Tick && Domain.StateHash() == Hash
        && Domain.GetOutcome(0) == EPaxCampaignOutcome::Victory
        && Domain.GetOutcome(1) == EPaxCampaignOutcome::Defeat;
}

bool Finish(FRun& Current, UPaxCampaignSubsystem* Session, FString Failure = FString())
{
    const auto* Domain = Session && Current.bStarted ? Session->GetCampaign() : nullptr;
    int32 ForeignShips = 0, ForeignPlanets = 0, OwnShips = 0;
    uint64 Tick = 0, Shots = 0, StateHash = 0;
    FString Hash, TerminalSavePath;
    EPaxCampaignOutcome PlayerOutcome = EPaxCampaignOutcome::Ongoing;
    EPaxCampaignOutcome RivalOutcome = EPaxCampaignOutcome::Ongoing;
    bool bClockStopped = false;
    bool bLateCommandRejected = false;
    bool bSaveLoadVerified = false;
    if (Domain)
    {
        const auto& State = Domain->GetState();
        Tick = State.Tick;
        Shots = Domain->GetLastCombatShotSequence();
        StateHash = Domain->StateHash();
        Hash = FString::Printf(TEXT("%llu"), StateHash);
        PlayerOutcome = Domain->GetOutcome(0);
        RivalOutcome = Domain->GetOutcome(1);
        for (const auto& Planet : State.Planets)
        {
            if (!Planet.bDestroyed && Planet.OwnerEmpireId == 1) { ++ForeignPlanets; }
        }
        for (const auto& Ship : State.Ships)
        {
            if (Ship.Hull > 0) { OwnShips += Ship.OwnerEmpireId == 0; ForeignShips += Ship.OwnerEmpireId == 1; }
        }
        if (Failure.IsEmpty())
        {
            const auto* Rival = Domain->FindEmpire(1);
            const auto* Report = Domain->GetBattleReport(Current.BattleId);
            const bool bExpectedSurvivors = Current.bStartedThroughMenu ? OwnShips > 0 : OwnShips == 2;
            if (!Rival || !Rival->bAI || !Report || Report->WinnerEmpireId != 0 || !Shots || !bExpectedSurvivors
                || !Current.bResearchScreen || !Current.bShipyardScreen || !Current.bBattleScreen || !Current.bBattleReport
                || ForeignShips || ForeignPlanets || Tick != Current.FinalTick || Hash != Current.StateHash
                || Current.NextOrder != Current.Orders.Num() || !Domain->ValidateState())
            { Failure = TEXT("Endzustand weicht vom geprüften Ablauf ab."); }
            for (const int32 Id : Current.CapturedPlanets)
            {
                const auto* Planet = Domain->FindPlanet(Id);
                if (!Planet || Planet->OwnerEmpireId != 0 || Planet->bDestroyed)
                { Failure = TEXT("Eine feindliche Kolonie wurde nicht erobert."); }
            }
        }
    }
    if (Failure.IsEmpty() && Session && Domain)
    {
        if (!IsRecordedVictory(*Domain, Tick, StateHash))
        {
            Failure = TEXT("Die Kampagne meldet keinen Sieg für die Terraner.");
        }
        else
        {
            Session->SetUserPaused(false);
            Session->AdvanceForTesting(1.0);
            bClockStopped = IsRecordedVictory(*Domain, Tick, StateHash);

            FPaxCampaignCommand Late;
            Late.Kind = EPaxCampaignCommandKind::FleetTactic;
            Late.DefinitionId = 2;
            Late.Tactic = EPaxCampaignTactic::Shield;
            bLateCommandRejected = !Session->SubmitCommand(Late) && IsRecordedVictory(*Domain, Tick, StateHash);
            if (!bClockStopped || !bLateCommandRejected)
            {
                Failure = TEXT("Die abgeschlossene Kampagne nimmt weiterhin Zeit oder Befehle an.");
            }
        }
        if (Failure.IsEmpty())
        {
            auto& Files = IFileManager::Get();
            const FString SaveDirectory = FPaths::ChangeExtension(Current.Output, TEXT("saves"));
            const FString SavePath = SaveDirectory / TEXT("slot-1.paxsave");
            if (Files.DirectoryExists(*SaveDirectory) || Files.FileExists(*SaveDirectory))
            {
                Failure = TEXT("Der Speicherordner für den Prüflauf existiert bereits.");
            }
            else
            {
                Session->SetSaveDirectoryForTesting(SaveDirectory);
                if (Session->SaveSlot(1) && Files.FileSize(*SavePath) > 0)
                {
                    TerminalSavePath = SavePath;
                    bSaveLoadVerified = Session->LoadSlot(1)
                        && IsRecordedVictory(*Session->GetCampaign(), Tick, StateHash);
                }
                if (!bSaveLoadVerified)
                {
                    Failure = TEXT("Der Kampagnensieg blieb beim Speichern und Laden nicht erhalten.");
                }
            }
        }
    }

    const FString Line = Failure.IsEmpty()
        ? TEXT("Prüflauf beendet. Sieg der Terraner. Ergebnis gespeichert und erneut geladen.")
        : TEXT("Prüflauf abgebrochen. ") + Failure;
    ShowStatus(Current, Line);
    Current.bPassed = Failure.IsEmpty();
    auto Receipt = MakeShared<FJsonObject>();
    Receipt->SetBoolField(TEXT("pass"), Current.bPassed);
    Receipt->SetStringField(TEXT("playbackMode"), Current.bBatch ? TEXT("offscreenBatch") : TEXT("spectator"));
    Receipt->SetStringField(TEXT("failure"), Failure);
    Receipt->SetNumberField(TEXT("domainFormat"), Current.DomainFormat);
    Receipt->SetNumberField(TEXT("campaignGoal"), Current.CampaignGoal);
    Receipt->SetNumberField(TEXT("decisionEventsVersion"), Current.DecisionEventsVersion);
    Receipt->SetBoolField(TEXT("startedThroughMenu"), Current.bStartedThroughMenu);
    Receipt->SetStringField(TEXT("stateHash"), Hash);
    Receipt->SetNumberField(TEXT("tick"), static_cast<double>(Tick));
    Receipt->SetNumberField(TEXT("simulationSeconds"), Tick * FPaxCampaign::TickSeconds);
    Receipt->SetNumberField(TEXT("appliedOrders"), Current.NextOrder);
    Receipt->SetNumberField(TEXT("battleId"), Current.BattleId);
    Receipt->SetNumberField(TEXT("shots"), static_cast<double>(Shots));
    Receipt->SetNumberField(TEXT("rivalShips"), ForeignShips);
    Receipt->SetNumberField(TEXT("rivalPlanets"), ForeignPlanets);
    Receipt->SetNumberField(TEXT("survivingOwnShips"), OwnShips);
    Receipt->SetBoolField(TEXT("campaignLoaded"), Domain && Domain->GetState().bActive);
    Receipt->SetBoolField(TEXT("campaignStillActive"), Domain && Domain->GetState().bActive
        && PlayerOutcome == EPaxCampaignOutcome::Ongoing);
    Receipt->SetStringField(TEXT("playerOutcome"), OutcomeName(PlayerOutcome));
    Receipt->SetStringField(TEXT("rivalOutcome"), OutcomeName(RivalOutcome));
    Receipt->SetNumberField(TEXT("winnerEmpireId"), PlayerOutcome == EPaxCampaignOutcome::Victory ? 0
        : RivalOutcome == EPaxCampaignOutcome::Victory ? 1 : -1);
    Receipt->SetBoolField(TEXT("clockStopped"), bClockStopped);
    Receipt->SetBoolField(TEXT("lateCommandRejected"), bLateCommandRejected);
    Receipt->SetBoolField(TEXT("saveLoadVerified"), bSaveLoadVerified);
    Receipt->SetStringField(TEXT("terminalSavePath"), TerminalSavePath);
    Receipt->SetBoolField(TEXT("researchScreen"), Current.bResearchScreen);
    Receipt->SetBoolField(TEXT("shipyardScreen"), Current.bShipyardScreen);
    Receipt->SetBoolField(TEXT("battleScreen"), Current.bBattleScreen);
    Receipt->SetBoolField(TEXT("battleReportScreen"), Current.bBattleReport);
    Receipt->SetBoolField(TEXT("fogOfWarEnabled"),Domain&&Domain->GetState().Setup.GalaxyFogOfWarVersion==1);
    Receipt->SetNumberField(TEXT("perspectiveSwitches"),Current.PerspectiveSwitches);
    Receipt->SetNumberField(TEXT("perspectiveScreenshotsRequested"),Current.PerspectiveScreenshots);
    Receipt->SetNumberField(TEXT("cpuOverviewReadyCount"),Current.CpuOverviewReadyCount);
    Receipt->SetNumberField(TEXT("playerViewReadyCount"),Current.PlayerViewReadyCount);
    FString Json;
    const auto Writer = TJsonWriterFactory<>::Create(&Json);
    if (!FJsonSerializer::Serialize(Receipt, Writer)
        || !FFileHelper::SaveStringToFile(Json, *Current.Output, FFileHelper::EEncodingOptions::ForceUTF8WithoutBOM))
    {
        ShowStatus(Current, TEXT("Prüflauf konnte seinen Ergebnisbeleg nicht schreiben."));
        Current.bPassed = false;
    }
    if (Session)
    {
        Session->SetUserPaused(true);
        Session->SetPlaythroughControlsClock(false);
    }
    Current.CompletedTime = FPlatformTime::Seconds();
    return Current.bQuit || Current.Viewport.IsValid();
}

bool FindController(FRun& Current)
{
    if (Current.Controller.IsValid()) { return true; }
    if (!GEngine) { return false; }
    for (const FWorldContext& Context : GEngine->GetWorldContexts())
    {
        UWorld* World = Context.World();
        if (!World || !World->IsGameWorld() || World->GetNetMode() != NM_Standalone || !World->GetGameViewport()) { continue; }
        auto* PC = Cast<APaxGalaxyPlayerController>(World->GetFirstPlayerController());
        if (PC && PC->GetAppShell())
        {
            Current.Controller = PC;
            AddOverlay(Current, *World->GetGameViewport());
            return true;
        }
    }
    return false;
}

void FindPerspectiveActors(FRun& Current,UWorld& World)
{
    if(!Current.Map.IsValid())for(TActorIterator<APaxGalaxyMapActor> It(&World);It;++It){Current.Map=*It;break;}
    if(!Current.Visuals.IsValid())for(TActorIterator<APaxCampaignVisualsActor> It(&World);It;++It){Current.Visuals=*It;break;}
}

bool TickPlaythrough(float)
{
    if (!Run) { return false; }
    auto& Current = *Run;
    const double Now = FPlatformTime::Seconds();
    if (Current.CompletedTime > 0.)
    {
        const double Age = Now - Current.CompletedTime;
        if (!Current.bScreenshotRequested && Current.Viewport.IsValid())
        {
            if (Age < 0.75) { return true; }
            const FString StillPath = FPaths::ChangeExtension(Current.Output, TEXT("png"));
            if (!IFileManager::Get().FileExists(*StillPath)) { FScreenshotRequest::RequestScreenshot(StillPath, true, false); }
            Current.bScreenshotRequested = true;
        }
        if (!Current.bQuit) { return false; }
        if (Age < 4.) { return true; }
        FPlatformMisc::RequestExitWithStatus(false, Current.bPassed ? 0 : 2);
        return false;
    }
    if (!FindController(Current))
    { return Now < Current.StartDeadline || Finish(Current, nullptr, TEXT("Spieloberfläche nicht gefunden.")); }

    auto& PC = *Current.Controller;
    auto* Session = PC.GetWorld()->GetGameInstance()->GetSubsystem<UPaxCampaignSubsystem>();
    auto* Shell = PC.GetAppShell();
    if (!Session || !Shell) { return Finish(Current, Session, TEXT("Kampagnenoberfläche nicht verfügbar.")); }
    FindPerspectiveActors(Current,*PC.GetWorld());

    if(Current.SpectatorPhase!=ESpectatorPhase::None)
    {
        if(Now<Current.NextActionTime)return true;
        if(Current.SpectatorPhase==ESpectatorPhase::PlayerHold)
        {
            // Keep a rendered frame after each screenshot request. A deferred
            // page change must not replace the world before it is captured.
            RequestPerspectiveScreenshot(Current,TEXT("player"));
            Current.SpectatorPhase=ESpectatorPhase::PlayerCaptured;
            return true;
        }
        if(Current.SpectatorPhase==ESpectatorPhase::PlayerCaptured)
        {
            Current.RestoreScreen=ScreenForView(Current.LastView);
            Shell->ShowScreen(EPaxAppScreen::Galaxy);
            Current.SpectatorPhase=ESpectatorPhase::CpuEnter;
            Current.SpectatorDeadline=Now+ScreenTimeoutSeconds;
            Current.NextActionTime=0.;
            return true;
        }
        if(Current.SpectatorPhase==ESpectatorPhase::CpuEnter)
        {
            if(Now>=Current.SpectatorDeadline)return Finish(Current,Session,TEXT("Die Galaxieansicht wurde vor dem CPU-Wechsel nicht bereit."));
            // Screen changes commit on the next real engine frame. Hiding the
            // shell and cutting the renderer in the requesting frame captures
            // the preceding page or an inactive battle lens instead.
            if(Shell->GetScreen()!=EPaxAppScreen::Galaxy)return true;
            PC.ShowGalaxyOverview();
            PC.RefreshCampaignPresentation();
            if(!Current.Map.IsValid()||Current.Map->IsHidden()||Current.Map->GetFocusedSystemId()>0
                ||!Current.Visuals.IsValid()||PC.GetViewTarget()==Current.Visuals.Get()
                ||Current.Visuals->GetBattleCamera()->IsActive())return true;
            Shell->SetVisibility(ESlateVisibility::Hidden);
            if(!SetObserverPerspective(Current,1))return Finish(Current,Session,TEXT("Die CPU-Aufklärung konnte nicht angezeigt werden."));
            ++Current.PerspectiveSwitches;++Current.CpuOverviewReadyCount;
            const auto* Rival=Session->GetCampaign()->FindEmpire(1);
            const FString RivalName=Rival?FString(UTF8_TO_TCHAR(Rival->Race.Name.c_str())):TEXT("CPU-Gegner");
            ShowStatus(Current,FString::Printf(TEXT("CPU-BEOBACHTERANSICHT  ·  %s\n%s\nDie Kampagnenzeit hält für diesen Perspektivwechsel kurz an."),
                *RivalName,*PerspectiveSummary(*Session->GetCampaign(),1)));
            Current.SpectatorPhase=ESpectatorPhase::CpuHold;
            Current.NextActionTime=Now+1.5;
            return true;
        }
        if(Current.SpectatorPhase==ESpectatorPhase::CpuHold)
        {
            RequestPerspectiveScreenshot(Current,TEXT("cpu"));
            Current.SpectatorPhase=ESpectatorPhase::CpuCaptured;
            return true;
        }
        if(Current.SpectatorPhase==ESpectatorPhase::CpuCaptured)
        {
            const int32 PlayerEmpire=Session->GetCampaign()->GetState().PlayerEmpireId;
            if(!SetObserverPerspective(Current,PlayerEmpire))return Finish(Current,Session,TEXT("Die Spieler-Aufklärung konnte nicht wiederhergestellt werden."));
            ++Current.PerspectiveSwitches;
            RestorePlayerView(Current,*Shell);
            if((Current.LastView==EView::Battle||Current.LastView==EView::Report)
                &&Shell->GetSelectedBattleId()!=Current.BattleId)SelectBattle(*Shell,Current.BattleId);
            Current.SpectatorPhase=ESpectatorPhase::PlayerEnter;
            Current.SpectatorDeadline=Now+ScreenTimeoutSeconds;
            Current.NextActionTime=0.;
            return true;
        }
        if(Current.SpectatorPhase==ESpectatorPhase::PlayerEnter)
        {
            if(Now>=Current.SpectatorDeadline)return Finish(Current,Session,TEXT("Die Spieleransicht wurde nach dem CPU-Wechsel nicht bereit."));
            if(Shell->GetScreen()!=Current.RestoreScreen)return true;
            if((Current.LastView==EView::Battle||Current.LastView==EView::Report)
                &&Shell->GetSelectedBattleId()!=Current.BattleId&&!SelectBattle(*Shell,Current.BattleId))return true;
            PC.RefreshCampaignPresentation();
            const auto* Battle=Current.RestoreScreen==EPaxAppScreen::Battle?Session->GetCampaign()->FindBattle(Current.BattleId):nullptr;
            if(Battle&&Battle->bActive&&(!Current.Visuals.IsValid()||PC.GetViewTarget()!=Current.Visuals.Get()
                ||!Current.Visuals->GetBattleCamera()->IsActive()))return true;
            ++Current.PlayerViewReadyCount;
            ShowStatus(Current,TEXT("SPIELERANSICHT WIEDER AKTIV  ·  Dein Fog of War bleibt unverändert."));
            Current.SpectatorPhase=ESpectatorPhase::RestoreHold;Current.NextActionTime=Now+.65;
            return true;
        }
        if(Current.SpectatorPhase==ESpectatorPhase::RestoreHold)
        {
            if((Current.LastView==EView::Battle||Current.LastView==EView::Report)
                &&Shell->GetSelectedBattleId()!=Current.BattleId&&!SelectBattle(*Shell,Current.BattleId))
            {Current.NextActionTime=Now+.2;return true;}
            Current.SpectatorPhase=ESpectatorPhase::None;
            Current.bCapturePerspectiveCheckpoint=false;
            Current.NextActionTime=0.;
            Current.LastFrameTime=Now;
        }
    }
    if (!Current.bStarted)
    {
        if (Now >= Current.StartDeadline) { return Finish(Current, Session, TEXT("Kampagne startet nicht.")); }
        if (Shell->IsStudioIntroActive()) { return true; }
        if (!Current.bSawNewGame)
        {
            Shell->ShowScreen(EPaxAppScreen::NewGame);
            Current.bSawNewGame = true;
            return true;
        }
        if (Shell->GetScreen() != EPaxAppScreen::NewGame) { return true; }
        if (Current.NextActionTime == 0.)
        {
            ShowStatus(Current, TEXT("Neue Partie · Terraner · 8 Systeme · Seed 42 · Gegner wird von der KI gesteuert"));
            Current.NextActionTime = Now + (Current.bBatch ? 0.25 : 2.);
            return true;
        }
        if (Now < Current.NextActionTime) { return true; }
        Session->SetPlaythroughControlsClock(true);
        if (Current.DomainFormat == FPaxCampaign::FreePortFormatVersion)
        {
            if (!Current.bFrontierReady)
            {
                bool bChanged = false;
                FString Error;
                if (!Shell->EnsureFrontierScenarioEnabled(bChanged, Error))
                { return Finish(Current, Session, Error); }
                if (bChanged)
                {
                    // The click rebuilt the page; start on the next frame so
                    // the visible toggle and the draft setup agree.
                    Current.NextActionTime = 0.;
                    return true;
                }
                Current.bFrontierReady = true;
            }
            // Pin the replay goal through the visible New Game choice so the menu flow matches a player's draft.
            if (auto* Preferences = UPaxGameUserSettings::GetPaxSettings())
            {
                Preferences->SetCampaignGoal(Current.CampaignGoal);
                auto* Goal = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(
                    FName(*FString::Printf(TEXT("SetupGoal%d"), Current.CampaignGoal))));
                if (Goal) { Goal->OnClicked.Broadcast(); }
            }
            Shell->SetDecisionEventsVersionForReplay(Current.DecisionEventsVersion);
            auto* Start = Cast<UPaxShellActionButton>(Shell->WidgetTree->FindWidget(TEXT("StartCampaign")));
            if (!Start || !Start->GetIsEnabled() || Session->HasActiveGame())
            { return Finish(Current, Session, TEXT("Kampagnenstart im Menü ist nicht verfügbar.")); }
            Start->OnClicked.Broadcast();
            if (!Session->HasActiveGame()) { return Finish(Current, Session, TEXT("Kampagnenstart im Menü fehlgeschlagen.")); }
            Current.bStarted = true;
            Current.bStartedThroughMenu = true;
            const auto& Setup = Session->GetCampaign()->GetState().Setup;
            if (Setup.Seed != 42 || Setup.SystemCount != 8 || Setup.PlayerRace.PresetId != 2
                || !Setup.bExpandedCatalog || Setup.PhysicalWorldVersion != 1 || Setup.CombatFeedbackVersion != 1
                || Setup.ResearchPacingVersion != 1 || Setup.SalvageVersion != 1 || Setup.FreeTravelVersion != 1
                || Setup.FleetRoutingVersion != 0 || Setup.RangeTacticsVersion != 1 || Setup.EscortVersion != 1
                || Setup.CombatBalanceVersion != 1                 || Setup.FrontierSectorVersion != 1 || Setup.FreePortVersion != 1
                || Setup.GalaxyFogOfWarVersion != 1 || Setup.CampaignGoal != Current.CampaignGoal
                || Setup.DecisionEventsVersion != Current.DecisionEventsVersion || Setup.ColonyManagementVersion != 1
                || Setup.AstronomicalDaysPerSimSecondMillionths != FPaxCampaignSetup::CurrentAstronomicalDaysPerSimSecondMillionths)
            { return Finish(Current, Session, TEXT("Das Regelprofil oder der Fog-of-War-Start stimmt nicht mit dem Replay überein.")); }
        }
        else
        {
            FPaxCampaignSetup Setup;
            Setup.PlayerRace = *FPaxCampaignCatalog::RacePreset(2);
            Setup.bExpandedCatalog = true;
            Setup.PhysicalWorldVersion = 1;
            Setup.CombatFeedbackVersion = 1;
            Setup.ResearchPacingVersion = 1;
            Setup.CampaignGoal = Current.CampaignGoal;
            Setup.DecisionEventsVersion = Current.DecisionEventsVersion;
            Setup.ColonyManagementVersion = 1;
            if (!Session->NewCampaign(Setup)) { return Finish(Current, Session, Session->GetLastError()); }
        }
        Session->SetAutoPauseMaskForTesting(0);
        Session->SetSpeed(4);
        Current.bStarted = true;
        Current.NextActionTime = 0.;
        Current.PresentationDeadline = Now + ScreenTimeoutSeconds;
        Current.LastFrameTime = Now;
        return true;
    }
    if (!Current.bEnteredGalaxy)
    {
        if (Shell->GetScreen() != EPaxAppScreen::Galaxy || Session->IsPaused())
            return Now < Current.PresentationDeadline || Finish(Current, Session, TEXT("Die Galaxiekarte ist nicht bereit."));
        PC.RequestCampaignHome();
        Current.bEnteredGalaxy = true;
        Current.LastFrameTime = Now;
        return true;
    }

    // Keep fixed simulation steps and frame boundaries while shortening an offscreen QA run.
    const double Elapsed = Current.bBatch ? 0.25 : FMath::Clamp(Now - Current.LastFrameTime, 0., 0.25);
    Current.LastFrameTime = Now;
    if (Now < Current.NextActionTime) { return true; }
    const auto& Domain = *Session->GetCampaign();
    const auto Tick = [&Domain] { return Domain.GetState().Tick; };
    // In the current rules a final landing can finish after the last order.
    if (!Current.Orders.IsValidIndex(Current.NextOrder)
        && (Tick() >= Current.FinalTick || Domain.GetOutcome(0) != EPaxCampaignOutcome::Ongoing))
    { return Finish(Current, Session); }
    if (!Session->HasActiveGame() || Session->IsPaused())
    { return Finish(Current, Session, TEXT("Die Kampagne wurde während des Prüflaufs unterbrochen.")); }
    while (Current.Orders.IsValidIndex(Current.NextOrder) && Current.Orders[Current.NextOrder].Tick == Tick())
    {
        const FOrder& Order = Current.Orders[Current.NextOrder];
        const bool bNewStage=Current.NextOrder==0||Current.LastView!=Order.View;
        const auto Presented = PresentOrder(Current, Order, PC, *Session, Now);
        if (Presented == EPresentation::Invalid || (Presented == EPresentation::Waiting && Now >= Current.PresentationDeadline))
        { return Finish(Current, Session, Order.Label + TEXT(" · Die zugehörige Spielansicht konnte nicht geöffnet werden.")); }
        if (Presented == EPresentation::Waiting) return true;
        if (!Session->SubmitCommand(Order.Command))
        { return Finish(Current, Session, Order.Label + TEXT(" · ") + Session->GetLastError()); }
        if (Order.View == EView::Fleet && Order.Command.Kind == EPaxCampaignCommandKind::FleetAssign)
        {
            TArray<int32> ShipIds;
            for (const int32 Id : Order.Command.ShipIds) { ShipIds.Add(Id); }
            Shell->SetFleetSelection(ShipIds);
            Shell->SetSelectedFleetNumber(Order.Command.DefinitionId);
        }
        ++Current.NextOrder;
        const double Seconds = Tick() * FPaxCampaign::TickSeconds;
        if(!Current.bBatch)
        {
            SetObserverPerspective(Current,Session->GetCampaign()->GetState().PlayerEmpireId);
            ShowStatus(Current,FString::Printf(TEXT("SPIELERANSICHT  ·  %02d:%02d Spielzeit  ·  %s\n%s\n%s"),
                static_cast<int32>(Seconds)/60,static_cast<int32>(Seconds)%60,*UPaxCampaignSubsystem::SpeedLabel(Session->GetSpeed()),*Order.Label,*ClickPath(Order)));
            Current.bCapturePerspectiveCheckpoint=bNewStage;
            Current.SpectatorPhase=ESpectatorPhase::PlayerHold;
            Current.NextActionTime=Now+1.5;
            Current.LastFrameTime=Now;
            return true;
        }
        ShowStatus(Current, FString::Printf(TEXT("%02d:%02d Spielzeit  ·  %s  ·  %s"),
            static_cast<int32>(Seconds) / 60, static_cast<int32>(Seconds) % 60, *UPaxCampaignSubsystem::SpeedLabel(Session->GetSpeed()), *Order.Label));
        if (Order.View == EView::Report)
        {
            Current.NextActionTime = Now + (Current.bBatch ? 0.25 : 4.);
            return true;
        }
        const bool bOpeningBatchDone = Order.View == EView::Opening
            && Current.Orders.IsValidIndex(Current.NextOrder) && Current.Orders[Current.NextOrder].Tick > Tick();
        if (bOpeningBatchDone || Order.View == EView::Colony || Order.Command.Kind == EPaxCampaignCommandKind::Ability)
        {
            Current.NextActionTime = Now + (Current.bBatch ? 0.25 : 2.);
            return true;
        }
    }

    const uint64 NextTick = Current.Orders.IsValidIndex(Current.NextOrder)
        ? Current.Orders[Current.NextOrder].Tick : Current.FinalTick;
    if (!Current.Orders.IsValidIndex(Current.NextOrder) && Tick() == NextTick) { return Finish(Current, Session); }
    if (NextTick < Tick()) { return Finish(Current, Session, TEXT("Ein eingeplanter Befehl wurde übersprungen.")); }
    const double ToBoundary = ((NextTick - Tick()) * FPaxCampaign::TickSeconds - Session->GetClockRemainder()) / Session->GetSpeedFactor();
    Session->AdvanceForTesting(FMath::Min(Elapsed, ToBoundary));
    return true;
}
}

bool StartPaxCampaignPlaythrough()
{
    FString ReplayFile;
    if (!FParse::Value(FCommandLine::Get(), TEXT("PaxCampaignPlaythrough="), ReplayFile)) { return false; }
    if (Run) { return true; }
    auto Candidate = MakeUnique<FRun>();
    FString UserDir;
    if (!FParse::Value(FCommandLine::Get(), TEXT("PaxCampaignPlaythroughOutput="), Candidate->Output)
        || Candidate->Output.IsEmpty() || !FParse::Value(FCommandLine::Get(), TEXT("UserDir="), UserDir) || UserDir.IsEmpty()
        || !LoadReplay(ReplayFile, *Candidate))
    {
        UE_LOG(LogPaxPlaythrough, Error, TEXT("Replay, separater UserDir oder Ergebnisdatei fehlt bzw. ist ungültig."));
        FPlatformMisc::RequestExitWithStatus(false, 2);
        return true;
    }
    Candidate->Output = FPaths::ConvertRelativePathToFull(Candidate->Output);
    if (FPaths::GetExtension(Candidate->Output) != TEXT("json")
        || IFileManager::Get().FileExists(*Candidate->Output)
        || !IFileManager::Get().MakeDirectory(*FPaths::GetPath(Candidate->Output), true))
    {
        UE_LOG(LogPaxPlaythrough, Error, TEXT("Der Ergebnisbeleg muss eine neue JSON-Datei sein."));
        FPlatformMisc::RequestExitWithStatus(false, 2);
        return true;
    }
    Candidate->bQuit = FParse::Param(FCommandLine::Get(), TEXT("PaxCampaignPlaythroughQuit"));
    Candidate->bBatch = Candidate->bQuit && FParse::Param(FCommandLine::Get(), TEXT("RenderOffscreen"))
        && FParse::Param(FCommandLine::Get(), TEXT("PaxCampaignPlaythroughBatch"));
    Run = MoveTemp(Candidate);
    Ticker = FTSTicker::GetCoreTicker().AddTicker(FTickerDelegate::CreateStatic(&TickPlaythrough));
    return true;
}

void StopPaxCampaignPlaythrough()
{
    if (Ticker.IsValid()) { FTSTicker::GetCoreTicker().RemoveTicker(Ticker); Ticker.Reset(); }
    if (Run && Run->Viewport.IsValid() && Run->Overlay)
    { Run->Viewport->RemoveViewportWidgetContent(Run->Overlay.ToSharedRef()); }
    Run.Reset();
}
#endif
