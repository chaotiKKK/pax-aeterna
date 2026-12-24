#include "Misc/AutomationTest.h"
#include "UObject/Package.h"

#include "Blueprint/WidgetTree.h"
#include "Components/TextBlock.h"
#include "Engine/GameInstance.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignBriefing.h"
#include "PaxCampaignNetCommand.h"
#include "PaxCampaignSubsystem.h"
#include "PaxShellActionButton.h"

#include "Engine/Engine.h"
#include "Engine/World.h"
#include "HAL/FileManager.h"
#include "Layout/Geometry.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "Widgets/SWidget.h"
#include <algorithm>
#include <cstring>
#include <initializer_list>
#include "UObject/StrongObjectPtr.h"

namespace
{
    int32 FirstOwnLivingShip(const FPaxCampaign& Domain, int32 Player)
    {
        for (const auto& Ship : Domain.GetState().Ships)
        {
            if (Ship.OwnerEmpireId == Player && Ship.Hull > 0) { return Ship.Id; }
        }
        return 0;
    }

    UPaxShellActionButton* FindAction(UPaxAppShellWidget* Shell, FName Action, int32 Id = INDEX_NONE, int32 Aux = INDEX_NONE)
    {
        UPaxShellActionButton* Found = nullptr;
        Shell->WidgetTree->ForEachWidget([&Found, Action, Id, Aux](UWidget* Widget)
        {
            auto* Control = Cast<UPaxShellActionButton>(Widget);
            if (Control && Control->Action == Action && (Id == INDEX_NONE || Control->Id == Id)
                && (Aux == INDEX_NONE || Control->Aux == Aux))
            {
                Found = Control;
            }
        });
        return Found;
    }

    FString ButtonLabel(UPaxShellActionButton* Control)
    {
        const auto* Label = Control ? Cast<UTextBlock>(Control->GetContent()) : nullptr;
        return Label ? Label->GetText().ToString() : FString();
    }
}

namespace
{
    FPaxCampaignSetup ColonySetup(int32 Profile)
    {
        FPaxCampaignSetup Setup;
        Setup.bExpandedCatalog = true;
        Setup.ColonyManagementVersion = Profile;
        Setup.SystemCount = 8;
        Setup.Seed = 42;
        Setup.VisualStyle = 0;
        return Setup;
    }

    int32 OwnHomePlanet(const FPaxCampaign& Domain, int32 Player)
    {
        int32 Best = 0;
        for (const auto& Planet : Domain.GetState().Planets)
        {
            if (Planet.OwnerEmpireId == Player && !Planet.bDestroyed && (Best == 0 || Planet.Id < Best)) { Best = Planet.Id; }
        }
        return Best;
    }

    int32 NextBuildable(const FPaxCampaign& Domain, int32 PlanetId, int32 ExcludeA = 0, int32 ExcludeB = 0)
    {
        for (const auto& Building : FPaxResearchCatalog::Buildings())
        {
            if (Building.Id == ExcludeA || Building.Id == ExcludeB) { continue; }
            if (Domain.CanBuilding(0, PlanetId, Building.Id).Ok()) { return Building.Id; }
        }
        return 0;
    }

    int32 BuildingLevel(const FPaxCampaignPlanet* Planet, int32 BuildingId)
    {
        if (!Planet) { return 0; }
        for (const auto& Building : Planet->Buildings)
        {
            if (Building.TypeId == BuildingId) { return Building.Level; }
        }
        return 0;
    }

    int32 BuildingJobCount(const FPaxCampaign& Domain, int32 PlanetId)
    {
        int32 Count = 0;
        for (const auto& Job : Domain.GetState().Jobs)
        {
            if (Job.PlanetId == PlanetId && Job.Kind == EPaxCampaignJobKind::Building) { ++Count; }
        }
        return Count;
    }

    int32 CompletedBuildings(const FPaxCampaign& Domain, int32 EmpireId)
    {
        int32 Count = 0;
        for (const auto& Event : Domain.GetState().Events)
        {
            if (Event.Kind == EPaxCampaignEventKind::BuildingCompleted && Event.EmpireId == EmpireId) { ++Count; }
        }
        return Count;
    }

    FPaxCampaignCommand PlanetCommand(EPaxCampaignCommandKind Kind, int32 PlanetId, int32 DefinitionId)
    {
        FPaxCampaignCommand Command;
        Command.Kind = Kind;
        Command.EmpireId = 0;
        Command.PlanetId = PlanetId;
        Command.DefinitionId = DefinitionId;
        return Command;
    }

    int32 StoredFormat(const std::vector<uint8_t>& Bytes)
    {
        int32 Version = 0;
        if (Bytes.size() >= 12) { std::memcpy(&Version, Bytes.data() + 8, sizeof(Version)); }
        return Version;
    }

    int32 FirstBuildableWithPrefixes(const FPaxCampaign& Domain, int32 PlanetId, std::initializer_list<const char*> Prefixes)
    {
        for (const char* Prefix : Prefixes)
        {
            for (const auto& Building : FPaxResearchCatalog::Buildings())
            {
                if (Building.Key.rfind(Prefix, 0) == 0 && Domain.CanBuilding(0, PlanetId, Building.Id).Ok()) { return Building.Id; }
            }
        }
        return 0;
    }

    FString BuildingKeyOf(int32 BuildingId)
    {
        const auto* Building = FPaxResearchCatalog::Building(BuildingId);
        return Building ? FString(UTF8_TO_TCHAR(Building->Key.c_str())) : FString();
    }

    void GrantAllTechs(FPaxCampaign& Domain)
    {
        auto& State = const_cast<FPaxCampaignState&>(Domain.GetState());
        auto& Techs = State.Empires[0].CompletedTechIds;
        for (const auto& Tech : FPaxResearchCatalog::Technologies())
        {
            if (std::find(Techs.begin(), Techs.end(), Tech.Id) == Techs.end()) { Techs.push_back(Tech.Id); }
        }
        State.Empires[0].Stock.Energy = 50000;
        State.Empires[0].Stock.Alloys = 50000;
        State.Empires[0].Stock.Influence = 50000;
    }

    int32 BuildingJobCountOf(const FPaxCampaign& Domain, int32 PlanetId, int32* OutDefinition = nullptr)
    {
        int32 Count = 0;
        for (const auto& Job : Domain.GetState().Jobs)
        {
            if (Job.PlanetId == PlanetId && Job.Kind == EPaxCampaignJobKind::Building)
            {
                ++Count;
                if (OutDefinition) { *OutDefinition = Job.DefinitionId; }
            }
        }
        return Count;
    }

    int32 FirstBuildingJobId(const FPaxCampaign& Domain, int32 PlanetId)
    {
        for (const auto& Job : Domain.GetState().Jobs)
        {
            if (Job.PlanetId == PlanetId && Job.Kind == EPaxCampaignJobKind::Building) { return Job.Id; }
        }
        return 0;
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxAutoExploreStandingOrderTest, "Pax.Campaign.AutoExplore.StandingOrder",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxAutoExploreStandingOrderTest::RunTest(const FString&)
{
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    FPaxCampaignSetup Setup;
    Setup.bExpandedCatalog = true;
    Setup.SystemCount = 16;
    Setup.Seed = 42;
    if (!TestTrue(TEXT("The exploration campaign starts"), Session->NewCampaign(Setup))) { return false; }
    Session->SetAutoPauseMaskForTesting(0);
    Session->SetSpeed(4);
    auto* Domain = Session->GetCampaign();
    auto& State = const_cast<FPaxCampaignState&>(Domain->GetState());
    const int32 Player = Session->GetPlayerEmpireId();
    const int32 ShipId = FirstOwnLivingShip(*Domain, Player);
    const auto* Ship = Domain->FindShip(ShipId);
    if (!TestNotNull(TEXT("A player ship exists for auto exploration"), Ship)) { return false; }
    const int32 HomeSystem = Ship->SystemId;

    // Leave exactly one unoccupied, undiscovered system so the standing order
    // has one deterministic target and cannot trigger a battle on arrival.
    int32 Target = 0;
    for (const auto& System : State.Systems)
    {
        if (System.Id == HomeSystem) { continue; }
        bool bOccupied = false;
        for (const auto& Planet : State.Planets)
        {
            if (Planet.SystemId == System.Id && !Planet.bDestroyed && Planet.OwnerEmpireId >= 0) { bOccupied = true; }
        }
        for (const auto& Other : State.Ships)
        {
            if (Other.SystemId == System.Id && Other.Hull > 0 && Other.OwnerEmpireId != Player) { bOccupied = true; }
        }
        if (!bOccupied) { Target = System.Id; break; }
    }
    if (!TestTrue(TEXT("An unoccupied system exists for the exploration target"), Target > 0)) { return false; }
    for (auto& System : State.Systems)
    {
        if (System.Id == Target) { System.DiscoveredEmpiresMask &= static_cast<uint8_t>(~1u); }
        else { System.DiscoveredEmpiresMask |= 1u; }
    }

    FString Reason;
    TestTrue(TEXT("A ship with one unknown system can auto explore"), Session->CanAutoExplore(ShipId, &Reason));
    TestTrue(TEXT("The idle ship has no next target before the order is flagged"), Session->GetAutoExploreNextSystem(ShipId) == 0);
    if (!TestTrue(TEXT("The standing order activates"), Session->SetAutoExplore(ShipId, true))) { return false; }
    TestTrue(TEXT("The standing order is visible on the session"), Session->IsAutoExploreEnabled(ShipId));
    TestEqual(TEXT("The next target is the nearest unknown system"), Session->GetAutoExploreNextSystem(ShipId), Target);

    Session->AdvanceForTesting(0.25);
    Ship = Domain->FindShip(ShipId);
    if (!TestNotNull(TEXT("The exploring ship still exists"), Ship)) { return false; }
    TestEqual(TEXT("The standing order issues the existing Navigate command"), Ship->DestinationSystemId, Target);
    TestTrue(TEXT("The ship is travelling to the target"), Ship->TransitTicks > 0 || Ship->OrderKind != EPaxCampaignOrderKind::None);

    bool bReached = false;
    for (int32 Step = 0; Step < 500 && !bReached; ++Step)
    {
        Session->AdvanceForTesting(0.25);
        if (Session->HasEnded()) { break; }
        Ship = Domain->FindShip(ShipId);
        bReached = Domain->IsSystemDiscovered(Player, Target)
            && !Session->IsAutoExploreEnabled(ShipId) && (!Ship || Ship->TransitTicks == 0);
    }
    TestTrue(TEXT("The ship reaches and reveals the unknown system"), Domain->IsSystemDiscovered(Player, Target));
    TestFalse(TEXT("The standing order clears itself when no unknown system remains"), Session->IsAutoExploreEnabled(ShipId));
    TestTrue(TEXT("An unknown ship is rejected"), !Session->CanAutoExplore(999999, &Reason) && !Reason.IsEmpty());
    TestFalse(TEXT("All known systems reject a new standing order"), Session->CanAutoExplore(ShipId, &Reason));
    TestTrue(TEXT("The rejection explains that everything is explored"), Reason.Contains(TEXT("erforscht")));
    TestFalse(TEXT("Enabling without a target fails with a message"), Session->SetAutoExplore(ShipId, true));
    TestFalse(TEXT("The failure is reported to the shell"), Session->GetLastError().IsEmpty());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxAutoExploreTwoShipsTest, "Pax.Campaign.AutoExplore.TwoShips",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxAutoExploreTwoShipsTest::RunTest(const FString&)
{
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    FPaxCampaignSetup Setup;
    Setup.bExpandedCatalog = true;
    Setup.SystemCount = 16;
    Setup.Seed = 42;
    if (!TestTrue(TEXT("The two-ship exploration campaign starts"), Session->NewCampaign(Setup))) { return false; }
    Session->SetAutoPauseMaskForTesting(0);
    const FPaxCampaign& Domain = *Session->GetCampaign();
    const int32 Player = Session->GetPlayerEmpireId();
    TArray<int32> Ships;
    for (const auto& Ship : Domain.GetState().Ships)
    {
        if (Ship.OwnerEmpireId == Player && Ship.Hull > 0) { Ships.Add(Ship.Id); }
    }
    if (!TestTrue(TEXT("The player starts with at least two ships"), Ships.Num() >= 2)) { return false; }
    const int32 First = Ships[0], Second = Ships[1];
    if (!TestTrue(TEXT("The first ship accepts auto exploration"), Session->SetAutoExplore(First, true))
        || !TestTrue(TEXT("The second ship accepts auto exploration"), Session->SetAutoExplore(Second, true)))
    {
        return false;
    }
    Session->AdvanceForTesting(0.25);
    const auto* FirstShip = Domain.FindShip(First);
    const auto* SecondShip = Domain.FindShip(Second);
    if (!TestNotNull(TEXT("The first ship exists"), FirstShip) || !TestNotNull(TEXT("The second ship exists"), SecondShip))
    {
        return false;
    }
    TestTrue(TEXT("Both ships receive exploration orders"), FirstShip->DestinationSystemId > 0 && SecondShip->DestinationSystemId > 0);
    TestTrue(TEXT("Two auto-exploring ships never claim the same target"),
        FirstShip->DestinationSystemId != SecondShip->DestinationSystemId);
    TestEqual(TEXT("The first ship reports its live target"), Session->GetAutoExploreNextSystem(First), FirstShip->DestinationSystemId);
    TestEqual(TEXT("The second ship reports its live target"), Session->GetAutoExploreNextSystem(Second), SecondShip->DestinationSystemId);
    TestTrue(TEXT("The first order can be switched off"), Session->SetAutoExplore(First, false) && !Session->IsAutoExploreEnabled(First));
    TestTrue(TEXT("The second order can be switched off"), Session->SetAutoExplore(Second, false) && !Session->IsAutoExploreEnabled(Second));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxAutoExploreControlsTest, "Pax.Campaign.UI.AutoExploreControls",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxAutoExploreControlsTest::RunTest(const FString&)
{
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    TStrongObjectPtr<UPaxAppShellWidget> Shell(CreateWidget<UPaxAppShellWidget>(Instance.Get(), UPaxAppShellWidget::StaticClass()));
    if (!TestNotNull(TEXT("The exploration shell exists"), Shell.Get())) { return false; }
    Shell->BindCampaign(Session.Get());
    FPaxCampaignSetup Setup;
    Setup.bExpandedCatalog = true;
    Setup.SystemCount = 16;
    Setup.Seed = 42;
    if (!TestTrue(TEXT("The exploration UI campaign starts"), Session->NewCampaign(Setup))) { return false; }
    Session->SetAutoPauseMaskForTesting(0);
    const int32 Player = Session->GetPlayerEmpireId();
    const int32 ShipId = FirstOwnLivingShip(*Session->GetCampaign(), Player);
    if (!TestTrue(TEXT("A ship exists for the UI controls"), ShipId > 0)) { return false; }

    Shell->ShowScreen(EPaxAppScreen::Fleet);
    Shell->SetSelectedShipContext(ShipId);
    auto* FleetButton = Cast<UPaxShellActionButton>(Shell->GetWidgetFromName(TEXT("AutoExploreFleet")));
    if (!TestNotNull(TEXT("The fleet inspector offers auto exploration"), FleetButton)) { return false; }
    TestTrue(TEXT("The fleet button starts off and enabled"), ButtonLabel(FleetButton).Contains(TEXT("AUS")) && FleetButton->GetIsEnabled());
    FleetButton->OnClicked.Broadcast();
    TestTrue(TEXT("The fleet button enables the standing order"), Session->IsAutoExploreEnabled(ShipId));
    TestTrue(TEXT("The fleet button immediately shows the active state"), ButtonLabel(FleetButton).Contains(TEXT("AN")));
    FleetButton->OnClicked.Broadcast();
    TestFalse(TEXT("The fleet button disables the standing order"), Session->IsAutoExploreEnabled(ShipId));
    TestTrue(TEXT("The fleet button immediately shows the inactive state"), ButtonLabel(FleetButton).Contains(TEXT("AUS")));

    FleetButton->OnClicked.Broadcast();
    TestTrue(TEXT("The order is active before opening the galaxy inspector"), Session->IsAutoExploreEnabled(ShipId));
    Shell->SetSelectedShipContext(ShipId);
    Shell->ShowScreen(EPaxAppScreen::Galaxy);
    auto* GalaxyButton = Cast<UPaxShellActionButton>(Shell->GetWidgetFromName(TEXT("AutoExploreGalaxy")));
    if (!TestNotNull(TEXT("The galaxy ship inspector offers auto exploration"), GalaxyButton)) { return false; }
    TestTrue(TEXT("The galaxy button shows the active state"), ButtonLabel(GalaxyButton).Contains(TEXT("AN")));
    GalaxyButton->OnClicked.Broadcast();
    TestFalse(TEXT("The galaxy button shares the same standing order"), Session->IsAutoExploreEnabled(ShipId));
    TestTrue(TEXT("The galaxy button immediately shows the inactive state"), ButtonLabel(GalaxyButton).Contains(TEXT("AUS")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxBriefingChronicleUiTest, "Pax.Campaign.UI.BriefingAndChronicle",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxBriefingChronicleUiTest::RunTest(const FString&)
{
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    TStrongObjectPtr<UPaxAppShellWidget> Shell(CreateWidget<UPaxAppShellWidget>(Instance.Get(), UPaxAppShellWidget::StaticClass()));
    if (!TestNotNull(TEXT("The briefing shell exists"), Shell.Get())) { return false; }
    Shell->BindCampaign(Session.Get());
    FPaxCampaignSetup Setup;
    Setup.bExpandedCatalog = true;
    Setup.PhysicalWorldVersion = 1;
    Setup.PlayerRace = *FPaxCampaignCatalog::RacePreset(2);
    Setup.SystemCount = 8;
    Setup.Seed = 42;
    Setup.FrontierSectorVersion = 1;
    Setup.FreePortVersion = 1;
    Setup.ResearchGoalVersion = 2;
    if (!TestTrue(TEXT("The briefing UI campaign starts"), Session->NewCampaign(Setup))) { return false; }
    Session->SetAutoPauseMaskForTesting(0);
    Shell->ShowScreen(EPaxAppScreen::Empire);

    TestNull(TEXT("A full administration capacity does not offer a colony action"),
        FindAction(Shell.Get(), TEXT("BriefingPlanet")));
    Setup.FrontierSectorVersion = 0;
    if (!TestTrue(TEXT("A standard campaign starts for a valid colony action"), Session->NewCampaign(Setup))) { return false; }
    Session->SetAutoPauseMaskForTesting(0);
    Shell->ShowScreen(EPaxAppScreen::Empire);
    auto* PlanetBriefing = FindAction(Shell.Get(), TEXT("BriefingPlanet"));
    if (!TestNotNull(TEXT("The Lagebericht offers a colony chance action"), PlanetBriefing)) { return false; }
    const int32 BriefingPlanetId = PlanetBriefing->Id;
    PlanetBriefing->OnClicked.Broadcast();
    TestTrue(TEXT("A planet briefing action opens that planet"), Shell->GetScreen() == EPaxAppScreen::Planet && BriefingPlanetId > 0);

    auto& State = const_cast<FPaxCampaignState&>(Session->GetCampaign()->GetState());
    FPaxCampaignShip* PlayerShip = nullptr;
    for (auto& Ship : State.Ships)
    {
        if (Ship.OwnerEmpireId == 0 && Ship.Hull > 0) { PlayerShip = &Ship; break; }
    }
    if (!TestNotNull(TEXT("A player ship exists for the chronicle"), PlayerShip)) { return false; }
    const int32 BattleId = 420;
    FPaxCampaignBattle Battle;
    Battle.Id = BattleId;
    Battle.SystemId = PlayerShip->SystemId;
    Battle.bActive = false;
    Battle.WinnerEmpireId = 1;
    Battle.StartedTick = 100;
    Battle.ShipIds = {PlayerShip->Id};
    State.Battles.push_back(Battle);
    FPaxCampaignBattleReport Report;
    Report.BattleId = BattleId;
    Report.SystemId = PlayerShip->SystemId;
    Report.WinnerEmpireId = 1;
    Report.EndedTick = 500;
    FPaxCampaignBattleParticipantReport Participant;
    Participant.ShipId = PlayerShip->Id;
    Participant.OwnerEmpireId = 0;
    Report.Participants.push_back(Participant);
    State.BattleReports.push_back(Report);
    State.Events.clear();
    int32 TechId = 0;
    for (const auto& Tech : FPaxCampaignCatalog::Technologies())
    {
        if (FPaxResearchCatalog::Tech(Tech.Id)) { TechId = Tech.Id; break; }
    }
    if (!TestTrue(TEXT("A research project exists for the chronicle"), TechId > 0)) { return false; }
    FPaxCampaignEvent ResearchEvent;
    ResearchEvent.Sequence = 1;
    ResearchEvent.Tick = 50;
    ResearchEvent.Kind = EPaxCampaignEventKind::ResearchCompleted;
    ResearchEvent.EmpireId = 0;
    ResearchEvent.EntityId = TechId;
    State.Events.push_back(ResearchEvent);
    FPaxCampaignEvent BattleEvent;
    BattleEvent.Sequence = 2;
    BattleEvent.Tick = 300;
    BattleEvent.Kind = EPaxCampaignEventKind::BattleEnded;
    BattleEvent.EmpireId = 1;
    BattleEvent.EntityId = BattleId;
    BattleEvent.SystemId = PlayerShip->SystemId;
    State.Events.push_back(BattleEvent);

    Shell->ShowScreen(EPaxAppScreen::Empire);
    auto* BattleEntry = FindAction(Shell.Get(), TEXT("SelectBattle"), BattleId);
    if (!TestNotNull(TEXT("The chronicle links a finished player battle"), BattleEntry)) { return false; }
    auto* ResearchFilter = FindAction(Shell.Get(), TEXT("ChronicleFilter"), 2);
    if (!TestNotNull(TEXT("The chronicle has a research filter"), ResearchFilter)) { return false; }
    ResearchFilter->OnClicked.Broadcast();
    TestTrue(TEXT("The research filter rebuilds the chronicle"),
        FindAction(Shell.Get(), TEXT("ChronicleFilter"), 2) != nullptr);
    TestTrue(TEXT("The research filter hides military entries"),
        FindAction(Shell.Get(), TEXT("SelectBattle"), BattleId) == nullptr);
    auto* AllFilter = FindAction(Shell.Get(), TEXT("ChronicleFilter"), 0);
    if (!TestNotNull(TEXT("The chronicle has an all filter"), AllFilter)) { return false; }
    AllFilter->OnClicked.Broadcast();
    auto* RestoredBattleEntry = FindAction(Shell.Get(), TEXT("SelectBattle"), BattleId);
    if (!TestNotNull(TEXT("The all filter restores the battle entry"), RestoredBattleEntry)) { return false; }
    RestoredBattleEntry->OnClicked.Broadcast();
    TestTrue(TEXT("A chronicle battle link opens the report"), Shell->GetScreen() == EPaxAppScreen::Battle);

    Shell->ShowScreen(EPaxAppScreen::Empire);

    // Stage an active battle with a player ship so the briefing offers its battle action.
    FPaxCampaignBattle ActiveBattle;
    ActiveBattle.Id = 9001;
    ActiveBattle.SystemId = PlayerShip->SystemId;
    ActiveBattle.bActive = true;
    ActiveBattle.WinnerEmpireId = -1;
    ActiveBattle.StartedTick = State.Tick;
    ActiveBattle.ShipIds = {PlayerShip->Id};
    State.Battles.push_back(ActiveBattle);
    PlayerShip->BattleId = ActiveBattle.Id;
    Shell->ShowScreen(EPaxAppScreen::Empire);
    auto* BattleBriefing = FindAction(Shell.Get(), TEXT("BriefingBattle"), ActiveBattle.Id);
    if (!TestNotNull(TEXT("The Lagebericht prioritises the active battle"), BattleBriefing)) { return false; }
    BattleBriefing->OnClicked.Broadcast();
    TestTrue(TEXT("A battle briefing action opens the battle screen"), Shell->GetScreen() == EPaxAppScreen::Battle);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxColonyBuildQueueTest, "Pax.Campaign.ColonyManagement.BuildQueue",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxColonyBuildQueueTest::RunTest(const FString&)
{
    FPaxCampaign Game;
    if (!TestTrue(TEXT("Queue campaign starts"), Game.NewGame(ColonySetup(1)).Ok())) { return false; }
    TestTrue(TEXT("Rival stays passive for the queue rules"), Game.SetEmpireAI(1, false).Ok());
    const int32 Home = OwnHomePlanet(Game, 0);
    if (!TestTrue(TEXT("Player home planet exists"), Home > 0)) { return false; }
    const int32 FirstId = NextBuildable(Game, Home);
    if (!TestTrue(TEXT("A first building offer is available"), FirstId > 0)) { return false; }
    const auto FirstResult = Game.ApplyCommand(PlanetCommand(EPaxCampaignCommandKind::Building, Home, FirstId));
    if (!TestTrue(TEXT("The first building order is accepted"), FirstResult.Ok())) { return false; }
    const int32 SecondId = NextBuildable(Game, Home, FirstId);
    if (!TestTrue(TEXT("A second independent building offer is available while the first is queued"), SecondId > 0)) { return false; }
    const auto SecondResult = Game.ApplyCommand(PlanetCommand(EPaxCampaignCommandKind::Building, Home, SecondId));
    if (!TestTrue(TEXT("The second building order joins the queue"), SecondResult.Ok())) { return false; }
    TestEqual(TEXT("Two building orders are queued on the planet"), BuildingJobCount(Game, Home), 2);
    const FPaxCampaignJob* FirstJob = nullptr;
    const FPaxCampaignJob* SecondJob = nullptr;
    for (const auto& Job : Game.GetState().Jobs)
    {
        if (Job.Id == FirstResult.EntityId) { FirstJob = &Job; }
        if (Job.Id == SecondResult.EntityId) { SecondJob = &Job; }
    }
    if (!TestNotNull(TEXT("The first queued job exists"), FirstJob) || !TestNotNull(TEXT("The second queued job exists"), SecondJob)) { return false; }
    TestTrue(TEXT("The second job waits at its full duration"), SecondJob->RemainingTicks == SecondJob->TotalTicks);
    TestTrue(TEXT("Both jobs store their paid cost"), FirstJob->PaidCost.Energy > 0 && FirstJob->PaidCost.Alloys > 0 && SecondJob->PaidCost.Energy > 0);
    TestEqual(TEXT("A duplicate building in the queue is rejected"),
        static_cast<int32>(Game.CanBuilding(0, Home, FirstId).Error), static_cast<int32>(EPaxCampaignError::Busy));

    // Save format 22 keeps queue order and paid costs across a roundtrip.
    const auto Bytes = Game.Serialize();
    TestEqual(TEXT("Queued colony management uses save format 22"), StoredFormat(Bytes), static_cast<int32>(FPaxCampaign::ColonyManagementFormatVersion));
    FPaxCampaign Loaded;
    if (!TestTrue(TEXT("Format 22 loads"), FPaxCampaign::Deserialize(Bytes, Loaded).Ok())) { return false; }
    TestEqual(TEXT("Save roundtrip keeps the exact state"), Loaded.StateHash(), Game.StateHash());
    TestEqual(TEXT("Save roundtrip keeps both queued orders"), BuildingJobCount(Loaded, Home), 2);
    const FPaxCampaignJob* LoadedFirst = nullptr;
    const FPaxCampaignJob* LoadedSecond = nullptr;
    for (const auto& Job : Loaded.GetState().Jobs)
    {
        if (Job.Id == FirstResult.EntityId) { LoadedFirst = &Job; }
        if (Job.Id == SecondResult.EntityId) { LoadedSecond = &Job; }
    }
    if (!TestNotNull(TEXT("The first job survives the save"), LoadedFirst) || !TestNotNull(TEXT("The second job survives the save"), LoadedSecond)) { return false; }
    TestTrue(TEXT("Save roundtrip keeps queue order"), LoadedFirst->Id == FirstJob->Id && SecondJob->Id == LoadedSecond->Id);
    TestTrue(TEXT("Save roundtrip keeps paid costs"), LoadedFirst->PaidCost.Energy == FirstJob->PaidCost.Energy
        && LoadedFirst->PaidCost.Alloys == FirstJob->PaidCost.Alloys && LoadedSecond->PaidCost.Influence == SecondJob->PaidCost.Influence);

    // Only the head of the queue progresses until it completes.
    const int32 FirstTotal = LoadedFirst->TotalTicks;
    const int32 SecondTotal = LoadedSecond->TotalTicks;
    Loaded.AdvanceTicks(1);
    const auto FindJob = [](const FPaxCampaign& Domain, int32 Id) -> const FPaxCampaignJob*
    {
        for (const auto& Job : Domain.GetState().Jobs) { if (Job.Id == Id) { return &Job; } }
        return nullptr;
    };
    TestTrue(TEXT("The active building progresses"), FindJob(Loaded, FirstResult.EntityId) && FindJob(Loaded, FirstResult.EntityId)->RemainingTicks < FirstTotal);
    TestTrue(TEXT("The queued building does not progress yet"), FindJob(Loaded, SecondResult.EntityId) && FindJob(Loaded, SecondResult.EntityId)->RemainingTicks == SecondTotal);
    int32 Guard = 0;
    while (FindJob(Loaded, FirstResult.EntityId) && Guard++ < 20000) { Loaded.AdvanceTicks(1); }
    TestTrue(TEXT("The first building finishes"), FindJob(Loaded, FirstResult.EntityId) == nullptr);
    TestTrue(TEXT("The first building reaches the planet"), BuildingLevel(Loaded.FindPlanet(Home), FirstId) > 0);
    TestTrue(TEXT("The queued building takes over the planet"), FindJob(Loaded, SecondResult.EntityId) != nullptr);
    Guard = 0;
    while (BuildingJobCount(Loaded, Home) > 0 && Guard++ < 20000) { Loaded.AdvanceTicks(1); }
    TestTrue(TEXT("Both queued buildings finish in order"), BuildingLevel(Loaded.FindPlanet(Home), FirstId) > 0
        && BuildingLevel(Loaded.FindPlanet(Home), SecondId) > 0);

    // The legacy profile keeps one building order per planet and its older save format.
    FPaxCampaign Legacy;
    if (!TestTrue(TEXT("Legacy colony campaign starts"), Legacy.NewGame(ColonySetup(0)).Ok())) { return false; }
    TestTrue(TEXT("Legacy rival stays passive"), Legacy.SetEmpireAI(1, false).Ok());
    const int32 LegacyHome = OwnHomePlanet(Legacy, 0);
    const int32 LegacyBuilding = NextBuildable(Legacy, LegacyHome);
    if (!TestTrue(TEXT("Legacy building order starts"), Legacy.ApplyCommand(PlanetCommand(EPaxCampaignCommandKind::Building, LegacyHome, LegacyBuilding)).Ok())) { return false; }
    TestEqual(TEXT("Legacy profile keeps the single building order busy rule"),
        static_cast<int32>(Legacy.CanBuilding(0, LegacyHome, LegacyBuilding).Error), static_cast<int32>(EPaxCampaignError::Busy));
    TestTrue(TEXT("Legacy saves keep an older format"), StoredFormat(Legacy.Serialize()) < FPaxCampaign::ColonyManagementFormatVersion);
    TestEqual(TEXT("Legacy profile rejects order cancellation"),
        static_cast<int32>(Legacy.CanCancelJob(0, 1).Error), static_cast<int32>(EPaxCampaignError::Locked));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxColonyCancelJobTest, "Pax.Campaign.ColonyManagement.CancelJob",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxColonyCancelJobTest::RunTest(const FString&)
{
    FPaxCampaign Game;
    if (!TestTrue(TEXT("Cancellation campaign starts"), Game.NewGame(ColonySetup(1)).Ok())) { return false; }
    TestTrue(TEXT("Rival stays passive for cancellation rules"), Game.SetEmpireAI(1, false).Ok());
    const int32 Home = OwnHomePlanet(Game, 0);
    const int32 FirstId = NextBuildable(Game, Home);
    if (!TestTrue(TEXT("A building offer exists for cancellation"), FirstId > 0)) { return false; }
    const int32 CostEnergy = Game.GetBuildingCost(0, Home, FirstId).Energy;
    const int32 CostAlloys = Game.GetBuildingCost(0, Home, FirstId).Alloys;
    const int32 StockEnergyBefore = Game.FindEmpire(0)->Stock.Energy;
    const int32 StockAlloysBefore = Game.FindEmpire(0)->Stock.Alloys;
    const auto FirstResult = Game.ApplyCommand(PlanetCommand(EPaxCampaignCommandKind::Building, Home, FirstId));
    if (!TestTrue(TEXT("The building order is accepted"), FirstResult.Ok())) { return false; }
    TestEqual(TEXT("The building order charges its energy cost"), StockEnergyBefore - Game.FindEmpire(0)->Stock.Energy, CostEnergy);
    TestEqual(TEXT("The building order charges its alloy cost"), StockAlloysBefore - Game.FindEmpire(0)->Stock.Alloys, CostAlloys);

    // A queued order that has not started refunds its full paid cost.
    const int32 SecondId = NextBuildable(Game, Home, FirstId);
    if (!TestTrue(TEXT("A second offer exists for the queued refund check"), SecondId > 0)) { return false; }
    const auto SecondResult = Game.ApplyCommand(PlanetCommand(EPaxCampaignCommandKind::Building, Home, SecondId));
    if (!TestTrue(TEXT("The second order is queued"), SecondResult.Ok())) { return false; }
    const auto QueuedRefund = Game.GetCancelRefund(SecondResult.EntityId);
    const int32 BeforeQueuedCancelEnergy = Game.FindEmpire(0)->Stock.Energy;
    const int32 BeforeQueuedCancelAlloys = Game.FindEmpire(0)->Stock.Alloys;
    TestTrue(TEXT("The queued order refunds its full paid cost"), Game.ApplyCommand(PlanetCommand(EPaxCampaignCommandKind::CancelJob, 0, SecondResult.EntityId)).Ok());
    TestEqual(TEXT("Queued cancellation refunds energy in full"), Game.FindEmpire(0)->Stock.Energy - BeforeQueuedCancelEnergy, QueuedRefund.Energy);
    TestEqual(TEXT("Queued cancellation refunds alloys in full"), Game.FindEmpire(0)->Stock.Alloys - BeforeQueuedCancelAlloys, QueuedRefund.Alloys);
    TestTrue(TEXT("The cancelled queued order is removed"), BuildingJobCount(Game, Home) == 1);

    // A started order refunds only the remaining share of its paid cost.
    Game.AdvanceTicks(1);
    const FPaxCampaignJob* Active = nullptr;
    for (const auto& Job : Game.GetState().Jobs) { if (Job.Id == FirstResult.EntityId) { Active = &Job; } }
    if (!TestNotNull(TEXT("The active order still exists after one tick"), Active)) { return false; }
    TestTrue(TEXT("The active order has partial progress"), Active->RemainingTicks < Active->TotalTicks && Active->RemainingTicks > 0);
    const FPaxCampaignJob ActiveCopy = *Active;
    const auto Refund = Game.GetCancelRefund(FirstResult.EntityId);
    const int32 ExpectedEnergy = static_cast<int32>((static_cast<int64_t>(ActiveCopy.PaidCost.Energy) * ActiveCopy.RemainingTicks) / ActiveCopy.TotalTicks);
    const int32 ExpectedAlloys = static_cast<int32>((static_cast<int64_t>(ActiveCopy.PaidCost.Alloys) * ActiveCopy.RemainingTicks) / ActiveCopy.TotalTicks);
    TestEqual(TEXT("Partial energy refund follows the remaining work"), Refund.Energy, ExpectedEnergy);
    TestEqual(TEXT("Partial alloy refund follows the remaining work"), Refund.Alloys, ExpectedAlloys);
    const int32 BeforeCancelEnergy = Game.FindEmpire(0)->Stock.Energy;
    const int32 BeforeCancelAlloys = Game.FindEmpire(0)->Stock.Alloys;
    if (!TestTrue(TEXT("Cancelling the active order succeeds"), Game.ApplyCommand(PlanetCommand(EPaxCampaignCommandKind::CancelJob, 0, FirstResult.EntityId)).Ok())) { return false; }
    TestEqual(TEXT("Active cancellation credits the partial energy refund"), Game.FindEmpire(0)->Stock.Energy - BeforeCancelEnergy, Refund.Energy);
    TestEqual(TEXT("Active cancellation credits the partial alloy refund"), Game.FindEmpire(0)->Stock.Alloys - BeforeCancelAlloys, Refund.Alloys);
    TestTrue(TEXT("The active order is removed"), BuildingJobCount(Game, Home) == 0);
    TestEqual(TEXT("The cancelled building was not completed"), BuildingLevel(Game.FindPlanet(Home), FirstId), 0);
    TestEqual(TEXT("A repeated cancellation is rejected"),
        static_cast<int32>(Game.ApplyCommand(PlanetCommand(EPaxCampaignCommandKind::CancelJob, 0, FirstResult.EntityId)).Error),
        static_cast<int32>(EPaxCampaignError::InvalidTarget));
    TestEqual(TEXT("Another empire cannot cancel the order"),
        static_cast<int32>(Game.CanCancelJob(1, FirstResult.EntityId).Error), static_cast<int32>(EPaxCampaignError::InvalidTarget));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxColonyAutoBuildTest, "Pax.Campaign.ColonyManagement.AutoBuild",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxColonyAutoBuildTest::RunTest(const FString&)
{
    FPaxCampaign Game;
    if (!TestTrue(TEXT("Auto-build campaign starts"), Game.NewGame(ColonySetup(1)).Ok())) { return false; }
    TestTrue(TEXT("Rival stays passive for auto-build rules"), Game.SetEmpireAI(1, false).Ok());
    const int32 Home = OwnHomePlanet(Game, 0);
    const auto EnableResult = Game.ApplyCommand(PlanetCommand(EPaxCampaignCommandKind::ColonyAutoBuild, Home, 1));
    if (!TestTrue(TEXT("Colony auto-build enables on an own planet"), EnableResult.Ok())) { return false; }
    const auto* Planet = Game.FindPlanet(Home);
    if (!TestNotNull(TEXT("The home planet exists"), Planet)) { return false; }
    TestTrue(TEXT("The planet stores the auto-build toggle"), Planet->bAutoBuild);
    TestTrue(TEXT("Enabling auto-build starts the first available order"), BuildingJobCount(Game, Home) == 1);

    const auto Bytes = Game.Serialize();
    FPaxCampaign Loaded;
    if (!TestTrue(TEXT("Auto-build format 22 loads"), FPaxCampaign::Deserialize(Bytes, Loaded).Ok())) { return false; }
    TestEqual(TEXT("Auto-build save roundtrip keeps the exact state"), Loaded.StateHash(), Game.StateHash());
    TestTrue(TEXT("Auto-build toggle survives the save"), Loaded.FindPlanet(Home) && Loaded.FindPlanet(Home)->bAutoBuild && BuildingJobCount(Loaded, Home) == 1);

    // Auto-build chains a new order after a completed building until the toggle is off.
    int32 Guard = 0;
    while (CompletedBuildings(Loaded, 0) < 2 && Guard++ < 10000) { Loaded.AdvanceTicks(1); }
    TestTrue(TEXT("Auto-build completes at least two orders without manual input"), CompletedBuildings(Loaded, 0) >= 2);
    TestTrue(TEXT("Auto-build keeps an order queued while enabled"), BuildingJobCount(Loaded, Home) >= 1);
    if (!TestTrue(TEXT("Auto-build can be switched off"), Loaded.ApplyCommand(PlanetCommand(EPaxCampaignCommandKind::ColonyAutoBuild, Home, 0)).Ok())) { return false; }
    TestFalse(TEXT("The planet clears the auto-build toggle"), Loaded.FindPlanet(Home)->bAutoBuild);
    while (BuildingJobCount(Loaded, Home) > 0)
    {
        int32 PendingId = 0;
        for (const auto& Job : Loaded.GetState().Jobs)
        {
            if (Job.PlanetId == Home && Job.Kind == EPaxCampaignJobKind::Building) { PendingId = Job.Id; break; }
        }
        if (!TestTrue(TEXT("A pending auto-build order can be cancelled"), Loaded.ApplyCommand(PlanetCommand(EPaxCampaignCommandKind::CancelJob, 0, PendingId)).Ok())) { return false; }
    }
    const int32 CompletedAfterDisable = CompletedBuildings(Loaded, 0);
    Loaded.AdvanceTicks(200);
    TestEqual(TEXT("No further auto-build order starts after switching off"), BuildingJobCount(Loaded, Home), 0);
    TestEqual(TEXT("No further building completes after switching off"), CompletedBuildings(Loaded, 0), CompletedAfterDisable);
    TestEqual(TEXT("An invalid auto-build state is rejected"),
        static_cast<int32>(Loaded.CanColonyAutoBuild(0, Home, 2).Error), static_cast<int32>(EPaxCampaignError::InvalidTarget));
    TestEqual(TEXT("Another empire cannot toggle the planet"),
        static_cast<int32>(Loaded.CanColonyAutoBuild(1, Home, 1).Error), static_cast<int32>(EPaxCampaignError::NotOwner));

    FPaxCampaign Legacy;
    if (!TestTrue(TEXT("Legacy auto-build control campaign starts"), Legacy.NewGame(ColonySetup(0)).Ok())) { return false; }
    const int32 LegacyHome = OwnHomePlanet(Legacy, 0);
    TestEqual(TEXT("Legacy profile rejects colony auto-build"),
        static_cast<int32>(Legacy.CanColonyAutoBuild(0, LegacyHome, 1).Error), static_cast<int32>(EPaxCampaignError::Locked));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxColonyManagementSaveTest, "Pax.Campaign.ColonyManagement.SaveAndHostRoundtrip",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxColonyManagementSaveTest::RunTest(const FString&)
{
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Loader(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    const FString Directory = FPaths::ProjectSavedDir() / TEXT("QualityUpgrade/ColonyManagementTests") / FGuid::NewGuid().ToString(EGuidFormats::Digits);
    Session->SetSaveDirectoryForTesting(Directory);
    Loader->SetSaveDirectoryForTesting(Directory);
    ON_SCOPE_EXIT { IFileManager::Get().DeleteDirectory(*Directory, false, true); };
    if (!TestTrue(TEXT("Host campaign starts"), Session->NewCampaign(ColonySetup(1)))) { return false; }
    Session->SetAutoPauseMaskForTesting(0);
    TestTrue(TEXT("Host rival stays passive"), Session->SetEmpireAIForTesting(1, false).Ok());
    const int32 Home = OwnHomePlanet(*Session->GetCampaign(), 0);
    const int32 FirstId = NextBuildable(*Session->GetCampaign(), Home);
    if (!TestTrue(TEXT("A host building offer exists"), FirstId > 0)) { return false; }
    if (!TestTrue(TEXT("The host accepts a building order"), Session->SubmitCommand(PlanetCommand(EPaxCampaignCommandKind::Building, Home, FirstId)))) { return false; }
    if (!TestTrue(TEXT("The host accepts the colony auto-build toggle"), Session->SubmitCommand(PlanetCommand(EPaxCampaignCommandKind::ColonyAutoBuild, Home, 1)))) { return false; }
    if (!TestTrue(TEXT("The host accepts a colony auto-build focus"), Session->SubmitCommand(PlanetCommand(EPaxCampaignCommandKind::ColonyAutoBuildFocus, Home, 2)))) { return false; }
    TestEqual(TEXT("The host stores the colony auto-build focus"), Session->GetCampaign()->FindPlanet(Home)->AutoBuildFocus, 2);
    Session->AdvanceForTesting(0.3);
    const uint64 SavedHash = Session->GetCampaign()->StateHash();
    if (!TestTrue(TEXT("The colony management state saves through the real envelope"), Session->SaveSlot(1))) { return false; }
    if (!TestTrue(TEXT("The colony management state loads in an independent session"), Loader->LoadSlot(1))) { return false; }
    TestEqual(TEXT("The saved envelope keeps the exact colony management state"), Loader->GetCampaign()->StateHash(), SavedHash);
    TestTrue(TEXT("The loaded planet keeps auto-build and queued orders"), Loader->GetCampaign()->FindPlanet(Home) && Loader->GetCampaign()->FindPlanet(Home)->bAutoBuild
        && BuildingJobCount(*Loader->GetCampaign(), Home) >= 1);
    TestEqual(TEXT("The loaded planet keeps its auto-build focus"),
        Loader->GetCampaign()->FindPlanet(Home) ? Loader->GetCampaign()->FindPlanet(Home)->AutoBuildFocus : -1, 2);
    int32 JobId = 0;
    for (const auto& Job : Loader->GetCampaign()->GetState().Jobs)
    {
        if (Job.PlanetId == Home && Job.Kind == EPaxCampaignJobKind::Building) { JobId = Job.Id; break; }
    }
    const auto Refund = Loader->GetCampaign()->GetCancelRefund(JobId);
    const int32 StockBefore = Loader->GetCampaign()->FindEmpire(0)->Stock.Energy;
    if (!TestTrue(TEXT("The loaded host accepts a cancellation order"), Loader->SubmitCommand(PlanetCommand(EPaxCampaignCommandKind::CancelJob, 0, JobId)))) { return false; }
    TestEqual(TEXT("The host cancellation credits the refund"), Loader->GetCampaign()->FindEmpire(0)->Stock.Energy - StockBefore, Refund.Energy);
    TestEqual(TEXT("The host cancellation removes the order"), BuildingJobCount(*Loader->GetCampaign(), Home), 0);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxColonyManagementWireTest, "Pax.Campaign.Network.ColonyManagementWire",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxColonyManagementWireTest::RunTest(const FString&)
{
    FPaxCampaignCommand Cancel;
    Cancel.Kind = EPaxCampaignCommandKind::CancelJob;
    Cancel.EmpireId = 77;
    Cancel.DefinitionId = 42;
    auto CancelWire = FPaxCampaignNetCommand::FromDomain(Cancel);
    TestTrue(TEXT("A cancellation order is a well-formed network command"), CancelWire.IsWellFormed());
    const auto CancelReceived = CancelWire.ToDomain(1);
    TestTrue(TEXT("The host supplies the sender and keeps the cancelled job id"),
        CancelReceived.Kind == EPaxCampaignCommandKind::CancelJob && CancelReceived.EmpireId == 1 && CancelReceived.DefinitionId == 42);
    auto Bad = CancelWire;
    Bad.PlanetId = 3;
    TestFalse(TEXT("A cancellation cannot name a planet"), Bad.IsWellFormed());
    Bad = CancelWire;
    Bad.DefinitionId = 0;
    TestFalse(TEXT("A cancellation needs a job id"), Bad.IsWellFormed());
    Bad = CancelWire;
    Bad.ShipIds = {1};
    TestFalse(TEXT("A cancellation cannot become a group order"), Bad.IsWellFormed());

    FPaxCampaignCommand Auto;
    Auto.Kind = EPaxCampaignCommandKind::ColonyAutoBuild;
    Auto.EmpireId = 77;
    Auto.PlanetId = 5;
    Auto.DefinitionId = 1;
    auto AutoWire = FPaxCampaignNetCommand::FromDomain(Auto);
    TestTrue(TEXT("An auto-build toggle is a well-formed network command"), AutoWire.IsWellFormed());
    const auto AutoReceived = AutoWire.ToDomain(2);
    TestTrue(TEXT("The host supplies the sender and keeps planet and toggle state"),
        AutoReceived.Kind == EPaxCampaignCommandKind::ColonyAutoBuild && AutoReceived.EmpireId == 2
        && AutoReceived.PlanetId == 5 && AutoReceived.DefinitionId == 1);
    auto BadAuto = AutoWire;
    BadAuto.DefinitionId = 2;
    TestFalse(TEXT("An unknown auto-build state is rejected on the wire"), BadAuto.IsWellFormed());
    BadAuto = AutoWire;
    BadAuto.PlanetId = 0;
    TestFalse(TEXT("An auto-build toggle needs a planet"), BadAuto.IsWellFormed());
    BadAuto = AutoWire;
    BadAuto.X = 1;
    TestFalse(TEXT("An auto-build toggle cannot smuggle movement data"), BadAuto.IsWellFormed());

    FPaxCampaignCommand Focus;
    Focus.Kind = EPaxCampaignCommandKind::ColonyAutoBuildFocus;
    Focus.EmpireId = 77;
    Focus.PlanetId = 5;
    Focus.DefinitionId = 3;
    auto FocusWire = FPaxCampaignNetCommand::FromDomain(Focus);
    TestTrue(TEXT("A colony auto-build focus is a well-formed network command"), FocusWire.IsWellFormed());
    const auto FocusReceived = FocusWire.ToDomain(2);
    TestTrue(TEXT("The host supplies the sender and keeps planet and focus"),
        FocusReceived.Kind == EPaxCampaignCommandKind::ColonyAutoBuildFocus && FocusReceived.EmpireId == 2
        && FocusReceived.PlanetId == 5 && FocusReceived.DefinitionId == 3);
    auto BalancedFocus = FocusWire;
    BalancedFocus.DefinitionId = 0;
    TestTrue(TEXT("Balanced focus is accepted on the wire"), BalancedFocus.IsWellFormed());
    BadAuto = FocusWire;
    BadAuto.DefinitionId = 5;
    TestFalse(TEXT("An unknown focus value is rejected on the wire"), BadAuto.IsWellFormed());
    BadAuto = FocusWire;
    BadAuto.DefinitionId = -1;
    TestFalse(TEXT("A negative focus value is rejected on the wire"), BadAuto.IsWellFormed());
    BadAuto = FocusWire;
    BadAuto.PlanetId = 0;
    TestFalse(TEXT("A focus command needs a planet"), BadAuto.IsWellFormed());
    BadAuto = FocusWire;
    BadAuto.ShipId = 1;
    TestFalse(TEXT("A focus command cannot name a ship"), BadAuto.IsWellFormed());
    BadAuto = FocusWire;
    BadAuto.ShipIds = {1};
    TestFalse(TEXT("A focus command cannot become a group order"), BadAuto.IsWellFormed());
    BadAuto = FocusWire;
    BadAuto.X = 1;
    TestFalse(TEXT("A focus command cannot smuggle movement data"), BadAuto.IsWellFormed());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxColonyManagementUiTest, "Pax.Campaign.UI.ColonyManagementControls",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxColonyManagementUiTest::RunTest(const FString&)
{
    TStrongObjectPtr<UGameInstance> Instance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    TStrongObjectPtr<UPaxAppShellWidget> Shell(CreateWidget<UPaxAppShellWidget>(Instance.Get(), UPaxAppShellWidget::StaticClass()));
    if (!TestNotNull(TEXT("The colony management shell exists"), Shell.Get())) { return false; }
    Shell->BindCampaign(Session.Get());
    if (!TestTrue(TEXT("The colony management UI campaign starts"), Session->NewCampaign(ColonySetup(1)))) { return false; }
    Session->SetAutoPauseMaskForTesting(0);
    TestTrue(TEXT("The UI rival stays passive"), Session->SetEmpireAIForTesting(1, false).Ok());
    const int32 Home = OwnHomePlanet(*Session->GetCampaign(), 0);
    Shell->ShowPlanet(Home);
    auto* AutoBuild = FindAction(Shell.Get(), TEXT("ColonyAutoBuild"));
    if (!TestNotNull(TEXT("The planet inspector offers the colony auto-build toggle"), AutoBuild)) { return false; }
    TestTrue(TEXT("Auto-build starts off in the UI"), ButtonLabel(AutoBuild).Contains(TEXT("AUS")));
    AutoBuild->OnClicked.Broadcast();
    TestTrue(TEXT("The UI toggle stores auto-build on the planet"), Session->GetCampaign()->FindPlanet(Home)->bAutoBuild);
    TestTrue(TEXT("The UI toggle immediately shows the active state"), ButtonLabel(AutoBuild).Contains(TEXT("AN")));
    int32 JobId = 0;
    for (const auto& Entry : Session->GetCampaign()->GetState().Jobs)
    {
        if (Entry.PlanetId == Home && Entry.Kind == EPaxCampaignJobKind::Building) { JobId = Entry.Id; break; }
    }
    if (!TestTrue(TEXT("Auto-build queues an order visible in the UI"), JobId > 0)) { return false; }
    auto* Cancel = FindAction(Shell.Get(), TEXT("CancelJob"), JobId);
    if (!TestNotNull(TEXT("The planet inspector offers a cancel button for the queued order"), Cancel)) { return false; }
    Cancel->OnClicked.Broadcast();
    TestEqual(TEXT("The UI cancel button removes the order"), BuildingJobCount(*Session->GetCampaign(), Home), 0);
    AutoBuild->OnClicked.Broadcast();
    TestFalse(TEXT("The UI toggle switches auto-build off again"), Session->GetCampaign()->FindPlanet(Home)->bAutoBuild);
    TestTrue(TEXT("The UI toggle immediately shows the inactive state"), ButtonLabel(AutoBuild).Contains(TEXT("AUS")));

    const TCHAR* FocusNames[5] = {TEXT("Ausgewogen"), TEXT("Energie"), TEXT("Forschung"), TEXT("Industrie"), TEXT("Wohnen")};
    UPaxShellActionButton* FocusButtons[5] = {};
    for (int32 Focus = 0; Focus < 5; ++Focus)
    {
        const FString FocusMessage = FString::Printf(TEXT("The planet inspector offers focus %d"), Focus);
        FocusButtons[Focus] = FindAction(Shell.Get(), TEXT("ColonyAutoBuildFocus"), Home, Focus);
        if (!TestNotNull(*FocusMessage, FocusButtons[Focus])) { return false; }
        TestTrue(*FString::Printf(TEXT("Focus %d shows its caption"), Focus), ButtonLabel(FocusButtons[Focus]).Contains(FocusNames[Focus]));
    }
    TestTrue(TEXT("Balanced focus is selected initially"), FocusButtons[0]->IsSelectionMarked() && !FocusButtons[2]->IsSelectionMarked());
    FocusButtons[2]->OnClicked.Broadcast();
    TestEqual(TEXT("The UI focus button stores the focus on the planet"), Session->GetCampaign()->FindPlanet(Home)->AutoBuildFocus, 2);
    TestTrue(TEXT("The UI focus button shows the selected state immediately"), FocusButtons[2]->IsSelectionMarked() && !FocusButtons[0]->IsSelectionMarked());
    TestTrue(TEXT("The focus caption stays visible after the snapshot"), ButtonLabel(FocusButtons[2]).Contains(TEXT("Forschung")));
    TestEqual(TEXT("A focus change with auto-build off starts no order"), BuildingJobCount(*Session->GetCampaign(), Home), 0);
    AutoBuild->OnClicked.Broadcast();
    TestTrue(TEXT("Auto-build starts with the selected focus"), Session->GetCampaign()->FindPlanet(Home)->bAutoBuild && BuildingJobCount(*Session->GetCampaign(), Home) == 1);
    int32 RunningBuilding = 0;
    for (const auto& Entry : Session->GetCampaign()->GetState().Jobs)
    {
        if (Entry.PlanetId == Home && Entry.Kind == EPaxCampaignJobKind::Building) { RunningBuilding = Entry.DefinitionId; break; }
    }
    FocusButtons[3]->OnClicked.Broadcast();
    TestEqual(TEXT("The UI focus change is stored while an order runs"), Session->GetCampaign()->FindPlanet(Home)->AutoBuildFocus, 3);
    TestTrue(TEXT("The UI focus button moves its selection marker"), FocusButtons[3]->IsSelectionMarked() && !FocusButtons[2]->IsSelectionMarked());
    int32 RunningAfter = 0;
    for (const auto& Entry : Session->GetCampaign()->GetState().Jobs)
    {
        if (Entry.PlanetId == Home && Entry.Kind == EPaxCampaignJobKind::Building) { RunningAfter = Entry.DefinitionId; break; }
    }
    TestEqual(TEXT("A running order is not changed by a focus click"), RunningAfter, RunningBuilding);
    TestEqual(TEXT("A focus click does not add a second order"), BuildingJobCount(*Session->GetCampaign(), Home), 1);

    const TSharedRef<SWidget> CompactRoot = Shell->TakeWidget();
    CompactRoot->SlatePrepass(1.f);
    Shell->NativeTick(FGeometry::MakeRoot(FVector2D(1280, 720), FSlateLayoutTransform()), .6f);
    auto* CompactFocus = FindAction(Shell.Get(), TEXT("ColonyAutoBuildFocus"), Home, 4);
    if (!TestNotNull(TEXT("The compact planet inspector keeps the focus selection"), CompactFocus)) { return false; }
    CompactFocus->OnClicked.Broadcast();
    TestEqual(TEXT("The compact focus button stores the focus"), Session->GetCampaign()->FindPlanet(Home)->AutoBuildFocus, 4);

    int32 ForeignPlanet = 0;
    for (const auto& Entry : Session->GetCampaign()->GetState().Planets)
    {
        if (Entry.OwnerEmpireId == 1 && !Entry.bDestroyed) { ForeignPlanet = Entry.Id; break; }
    }
    if (TestTrue(TEXT("The rival owns a planet"), ForeignPlanet > 0))
    {
        Shell->ShowPlanet(ForeignPlanet);
        TestTrue(TEXT("A foreign planet offers no focus selection"), FindAction(Shell.Get(), TEXT("ColonyAutoBuildFocus")) == nullptr);
    }

    TStrongObjectPtr<UPaxCampaignSubsystem> LegacySession(NewObject<UPaxCampaignSubsystem>(Instance.Get()));
    TStrongObjectPtr<UPaxAppShellWidget> LegacyShell(CreateWidget<UPaxAppShellWidget>(Instance.Get(), UPaxAppShellWidget::StaticClass()));
    if (TestNotNull(TEXT("The legacy colony shell exists"), LegacyShell.Get()))
    {
        LegacyShell->BindCampaign(LegacySession.Get());
        if (TestTrue(TEXT("The legacy UI campaign starts"), LegacySession->NewCampaign(ColonySetup(0))))
        {
            const int32 LegacyHome = OwnHomePlanet(*LegacySession->GetCampaign(), 0);
            LegacyShell->ShowPlanet(LegacyHome);
            TestTrue(TEXT("A campaign without colony management offers no focus selection"),
                FindAction(LegacyShell.Get(), TEXT("ColonyAutoBuildFocus")) == nullptr);
        }
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxColonyAutoBuildFocusTest, "Pax.Campaign.ColonyManagement.AutoBuildFocusRules",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxColonyAutoBuildFocusTest::RunTest(const FString&)
{
    FPaxCampaign Game;
    if (!TestTrue(TEXT("Auto-build focus campaign starts"), Game.NewGame(ColonySetup(1)).Ok())) { return false; }
    TestTrue(TEXT("Rival stays passive for auto-build focus rules"), Game.SetEmpireAI(1, false).Ok());
    const int32 Home = OwnHomePlanet(Game, 0);
    if (!TestTrue(TEXT("The home planet exists"), Home > 0)) { return false; }
    TestEqual(TEXT("A new planet starts with balanced focus"), Game.FindPlanet(Home)->AutoBuildFocus, 0);
    GrantAllTechs(Game);
    const int32 ExpectedBalanced = FirstBuildableWithPrefixes(Game, Home, {"pb_kraft_", "pb_mine_", "pb_labor_", "pb_farm_", "pb_wohn_"});
    const int32 ExpectedEnergy = FirstBuildableWithPrefixes(Game, Home, {"pb_kraft_"});
    const int32 ExpectedResearch = FirstBuildableWithPrefixes(Game, Home, {"pb_labor_"});
    const int32 ExpectedIndustry = FirstBuildableWithPrefixes(Game, Home, {"pb_mine_", "pb_fabrik_", "pb_raffinerie_"});
    const int32 ExpectedHousing = FirstBuildableWithPrefixes(Game, Home, {"pb_wohn_"});
    if (!TestTrue(TEXT("Every focus family has a buildable offer in the unlocked test economy"),
        ExpectedBalanced > 0 && ExpectedEnergy > 0 && ExpectedResearch > 0 && ExpectedIndustry > 0 && ExpectedHousing > 0)) { return false; }
    TestTrue(TEXT("Energy focus prefers the power family"), BuildingKeyOf(ExpectedEnergy).StartsWith(TEXT("pb_kraft_")));
    TestTrue(TEXT("Research focus prefers the laboratory family"), BuildingKeyOf(ExpectedResearch).StartsWith(TEXT("pb_labor_")));
    TestTrue(TEXT("Industry focus prefers mining over factories and refineries"), BuildingKeyOf(ExpectedIndustry).StartsWith(TEXT("pb_mine_")));
    TestTrue(TEXT("Housing focus prefers the housing family"), BuildingKeyOf(ExpectedHousing).StartsWith(TEXT("pb_wohn_")));
    const int32 Expected[5] = {ExpectedBalanced, ExpectedEnergy, ExpectedResearch, ExpectedIndustry, ExpectedHousing};
    for (int32 Focus = 0; Focus < 5; ++Focus)
    {
        const FString Accepted = FString::Printf(TEXT("Focus %d is accepted"), Focus);
        if (!TestTrue(*Accepted, Game.ApplyCommand(PlanetCommand(EPaxCampaignCommandKind::ColonyAutoBuildFocus, Home, Focus)).Ok())) { return false; }
        const FString Stored = FString::Printf(TEXT("Focus %d is stored on the planet"), Focus);
        TestEqual(*Stored, Game.FindPlanet(Home)->AutoBuildFocus, Focus);
        if (Focus == 0)
        {
            if (!TestTrue(TEXT("Auto-build enables with balanced focus"),
                Game.ApplyCommand(PlanetCommand(EPaxCampaignCommandKind::ColonyAutoBuild, Home, 1)).Ok())) { return false; }
        }
        int32 Chosen = 0;
        const FString OrderCount = FString::Printf(TEXT("Focus %d starts exactly one building order"), Focus);
        TestEqual(*OrderCount, BuildingJobCountOf(Game, Home, &Chosen), 1);
        const FString OrderChoice = FString::Printf(TEXT("Focus %d chooses its preferred building family"), Focus);
        TestEqual(*OrderChoice, Chosen, Expected[Focus]);
        const int32 JobId = FirstBuildingJobId(Game, Home);
        const FString Cancel = FString::Printf(TEXT("Focus %d order can be cancelled"), Focus);
        if (!TestTrue(*Cancel, Game.ApplyCommand(PlanetCommand(EPaxCampaignCommandKind::CancelJob, 0, JobId)).Ok())) { return false; }
        const FString Cleared = FString::Printf(TEXT("Focus %d leaves no queued order after cancellation"), Focus);
        TestEqual(*Cleared, BuildingJobCount(Game, Home), 0);
    }

    // A running order is never replaced by a focus change.
    if (!TestTrue(TEXT("Energy focus starts an order"), Game.ApplyCommand(PlanetCommand(EPaxCampaignCommandKind::ColonyAutoBuildFocus, Home, 1)).Ok())) { return false; }
    int32 RunningDefinition = 0;
    TestEqual(TEXT("Exactly one energy order is running"), BuildingJobCountOf(Game, Home, &RunningDefinition), 1);
    TestEqual(TEXT("The running order is the energy choice"), RunningDefinition, ExpectedEnergy);
    if (!TestTrue(TEXT("Research focus is accepted while an order runs"), Game.ApplyCommand(PlanetCommand(EPaxCampaignCommandKind::ColonyAutoBuildFocus, Home, 2)).Ok())) { return false; }
    TestEqual(TEXT("The focus changes while the order runs"), Game.FindPlanet(Home)->AutoBuildFocus, 2);
    int32 StillRunning = 0;
    TestEqual(TEXT("The running order count stays unchanged"), BuildingJobCountOf(Game, Home, &StillRunning), 1);
    TestEqual(TEXT("The running order definition stays unchanged"), StillRunning, RunningDefinition);
    if (!TestTrue(TEXT("The running order can be cancelled"), Game.ApplyCommand(PlanetCommand(EPaxCampaignCommandKind::CancelJob, 0, FirstBuildingJobId(Game, Home))).Ok())) { return false; }
    if (!TestTrue(TEXT("Auto-build switches off"), Game.ApplyCommand(PlanetCommand(EPaxCampaignCommandKind::ColonyAutoBuild, Home, 0)).Ok())) { return false; }
    if (!TestTrue(TEXT("Housing focus is stored while auto-build is off"), Game.ApplyCommand(PlanetCommand(EPaxCampaignCommandKind::ColonyAutoBuildFocus, Home, 4)).Ok())) { return false; }
    TestEqual(TEXT("A focus change with auto-build off starts no order"), BuildingJobCount(Game, Home), 0);

    TestEqual(TEXT("A focus above four is rejected"),
        static_cast<int32>(Game.CanColonyAutoBuildFocus(0, Home, 5).Error), static_cast<int32>(EPaxCampaignError::InvalidTarget));
    TestEqual(TEXT("A negative focus is rejected"),
        static_cast<int32>(Game.CanColonyAutoBuildFocus(0, Home, -1).Error), static_cast<int32>(EPaxCampaignError::InvalidTarget));
    const int32 RivalHome = OwnHomePlanet(Game, 1);
    if (TestTrue(TEXT("The rival owns a home planet"), RivalHome > 0))
    {
        TestEqual(TEXT("Another empire cannot set the focus"),
            static_cast<int32>(Game.CanColonyAutoBuildFocus(0, RivalHome, 1).Error), static_cast<int32>(EPaxCampaignError::NotOwner));
    }
    TestEqual(TEXT("An unknown planet is rejected"),
        static_cast<int32>(Game.CanColonyAutoBuildFocus(0, 999999, 1).Error), static_cast<int32>(EPaxCampaignError::InvalidTarget));
    FPaxCampaign Legacy;
    if (!TestTrue(TEXT("Legacy focus campaign starts"), Legacy.NewGame(ColonySetup(0)).Ok())) { return false; }
    const int32 LegacyHome = OwnHomePlanet(Legacy, 0);
    TestEqual(TEXT("A campaign without colony management rejects the focus"),
        static_cast<int32>(Legacy.CanColonyAutoBuildFocus(0, LegacyHome, 1).Error), static_cast<int32>(EPaxCampaignError::Locked));
    TestEqual(TEXT("The disabled profile also rejects the focus command"),
        static_cast<int32>(Legacy.ApplyCommand(PlanetCommand(EPaxCampaignCommandKind::ColonyAutoBuildFocus, LegacyHome, 1)).Error),
        static_cast<int32>(EPaxCampaignError::Locked));

    FPaxCampaign Fallback;
    if (!TestTrue(TEXT("Fallback campaign starts"), Fallback.NewGame(ColonySetup(1)).Ok())) { return false; }
    TestTrue(TEXT("Fallback rival stays passive"), Fallback.SetEmpireAI(1, false).Ok());
    const int32 FallbackHome = OwnHomePlanet(Fallback, 0);
    GrantAllTechs(Fallback);
    const int32 FallbackBalanced = FirstBuildableWithPrefixes(Fallback, FallbackHome, {"pb_kraft_", "pb_mine_", "pb_labor_", "pb_farm_", "pb_wohn_"});
    const auto* TopLab = FPaxResearchCatalog::BuildingByKey("pb_labor_5");
    if (!TestNotNull(TEXT("The highest laboratory tier exists"), TopLab)) { return false; }
    auto& FallbackPlanet = const_cast<FPaxCampaignPlanet&>(*Fallback.FindPlanet(FallbackHome));
    FallbackPlanet.Buildings.push_back({TopLab->Id, 1});
    if (!TestTrue(TEXT("Research focus is stored before enabling auto-build"),
        Fallback.ApplyCommand(PlanetCommand(EPaxCampaignCommandKind::ColonyAutoBuildFocus, FallbackHome, 2)).Ok())) { return false; }
    if (!TestTrue(TEXT("Auto-build enables on the fallback colony"),
        Fallback.ApplyCommand(PlanetCommand(EPaxCampaignCommandKind::ColonyAutoBuild, FallbackHome, 1)).Ok())) { return false; }
    int32 FallbackChoice = 0;
    TestEqual(TEXT("An exhausted research family starts one fallback order"), BuildingJobCountOf(Fallback, FallbackHome, &FallbackChoice), 1);
    TestEqual(TEXT("The fallback uses the normal balanced order"), FallbackChoice, FallbackBalanced);
    TestFalse(TEXT("The fallback never picks an exhausted research building"), BuildingKeyOf(FallbackChoice).StartsWith(TEXT("pb_labor_")));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxColonyAutoBuildFocusSaveTest, "Pax.Campaign.ColonyManagement.AutoBuildFocusSaveLoad",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxColonyAutoBuildFocusSaveTest::RunTest(const FString&)
{
    FPaxCampaign Game;
    if (!TestTrue(TEXT("Focus save campaign starts"), Game.NewGame(ColonySetup(1)).Ok())) { return false; }
    TestTrue(TEXT("Rival stays passive for the focus save"), Game.SetEmpireAI(1, false).Ok());
    const int32 Home = OwnHomePlanet(Game, 0);
    const auto DefaultBytes = Game.Serialize();
    TestEqual(TEXT("A colony-management campaign without focus keeps format 22"),
        StoredFormat(DefaultBytes), static_cast<int32>(FPaxCampaign::ColonyManagementFormatVersion));
    FPaxCampaign DefaultLoaded;
    if (!TestTrue(TEXT("Format 22 still loads"), FPaxCampaign::Deserialize(DefaultBytes, DefaultLoaded).Ok())) { return false; }
    TestEqual(TEXT("A format-22 save loads with balanced focus"), DefaultLoaded.FindPlanet(Home)->AutoBuildFocus, 0);
    TestEqual(TEXT("The format-22 roundtrip keeps the exact state"), DefaultLoaded.StateHash(), Game.StateHash());

    if (!TestTrue(TEXT("Focus is accepted on the own planet"),
        Game.ApplyCommand(PlanetCommand(EPaxCampaignCommandKind::ColonyAutoBuildFocus, Home, 2)).Ok())) { return false; }
    if (!TestTrue(TEXT("Auto-build is enabled with the research focus"),
        Game.ApplyCommand(PlanetCommand(EPaxCampaignCommandKind::ColonyAutoBuild, Home, 1)).Ok())) { return false; }
    TestEqual(TEXT("Enable auto-build leaves one queued order"), BuildingJobCount(Game, Home), 1);
    const auto Bytes = Game.Serialize();
    TestEqual(TEXT("A stored focus writes save format 25"), StoredFormat(Bytes), static_cast<int32>(FPaxCampaign::AutoBuildFocusFormatVersion));
    FPaxCampaign Loaded;
    if (!TestTrue(TEXT("Format 25 loads"), FPaxCampaign::Deserialize(Bytes, Loaded).Ok())) { return false; }
    TestEqual(TEXT("The focus save roundtrip keeps the exact state"), Loaded.StateHash(), Game.StateHash());
    TestTrue(TEXT("The loaded planet keeps focus, auto-build and its queue"),
        Loaded.FindPlanet(Home) && Loaded.FindPlanet(Home)->AutoBuildFocus == 2 && Loaded.FindPlanet(Home)->bAutoBuild
        && BuildingJobCount(Loaded, Home) == 1);
    for (int32 Tick = 0; Tick < 5; ++Tick) { Game.AdvanceTicks(1); Loaded.AdvanceTicks(1); }
    TestEqual(TEXT("Loaded and original focus campaigns continue deterministically"), Loaded.StateHash(), Game.StateHash());

    if (!TestTrue(TEXT("A loaded format-22 campaign accepts the focus command"),
        DefaultLoaded.ApplyCommand(PlanetCommand(EPaxCampaignCommandKind::ColonyAutoBuildFocus, Home, 3)).Ok())) { return false; }
    TestEqual(TEXT("The upgraded campaign keeps the focus"), DefaultLoaded.FindPlanet(Home)->AutoBuildFocus, 3);
    const auto UpgradedBytes = DefaultLoaded.Serialize();
    TestEqual(TEXT("Using the focus upgrades the save to format 25"), StoredFormat(UpgradedBytes), static_cast<int32>(FPaxCampaign::AutoBuildFocusFormatVersion));
    FPaxCampaign Upgraded;
    if (!TestTrue(TEXT("The upgraded format 25 loads"), FPaxCampaign::Deserialize(UpgradedBytes, Upgraded).Ok())) { return false; }
    TestEqual(TEXT("The upgraded roundtrip keeps the focus"), Upgraded.FindPlanet(Home)->AutoBuildFocus, 3);

    FPaxCampaignSetup CombinedSetup = ColonySetup(1);
    CombinedSetup.StandingOrdersVersion = 1;
    FPaxCampaign Combined;
    if (!TestTrue(TEXT("The combined profile campaign starts"), Combined.NewGame(CombinedSetup).Ok())) { return false; }
    TestEqual(TEXT("Standing orders without focus keep format 24"), StoredFormat(Combined.Serialize()), static_cast<int32>(FPaxCampaign::StandingOrdersFormatVersion));
    const int32 CombinedHome = OwnHomePlanet(Combined, 0);
    if (!TestTrue(TEXT("The combined campaign accepts a focus"),
        Combined.ApplyCommand(PlanetCommand(EPaxCampaignCommandKind::ColonyAutoBuildFocus, CombinedHome, 4)).Ok())) { return false; }
    const auto CombinedBytes = Combined.Serialize();
    TestEqual(TEXT("A focus with standing orders writes format 25"), StoredFormat(CombinedBytes), static_cast<int32>(FPaxCampaign::AutoBuildFocusFormatVersion));
    FPaxCampaign CombinedLoaded;
    if (!TestTrue(TEXT("Combined format 25 loads"), FPaxCampaign::Deserialize(CombinedBytes, CombinedLoaded).Ok())) { return false; }
    TestTrue(TEXT("The combined roundtrip keeps standing orders and focus"),
        CombinedLoaded.GetState().Setup.StandingOrdersVersion == 1 && CombinedLoaded.FindPlanet(CombinedHome)->AutoBuildFocus == 4);
    TestEqual(TEXT("The combined roundtrip keeps the exact state"), CombinedLoaded.StateHash(), Combined.StateHash());

    FPaxCampaign Tampered;
    if (!TestTrue(TEXT("The tamper campaign starts"), Tampered.NewGame(ColonySetup(1)).Ok())) { return false; }
    const int32 TamperedHome = OwnHomePlanet(Tampered, 0);
    const_cast<FPaxCampaignPlanet*>(Tampered.FindPlanet(TamperedHome))->AutoBuildFocus = 5;
    FPaxCampaign Rejected;
    TestEqual(TEXT("A save with focus five is rejected"),
        static_cast<int32>(FPaxCampaign::Deserialize(Tampered.Serialize(), Rejected).Error), static_cast<int32>(EPaxCampaignError::CorruptData));
    FPaxCampaign Neutral;
    if (!TestTrue(TEXT("The neutral-planet campaign starts"), Neutral.NewGame(ColonySetup(1)).Ok())) { return false; }
    int32 NeutralPlanet = 0;
    for (const auto& Planet : Neutral.GetState().Planets)
    {
        if (Planet.OwnerEmpireId == -1 && Planet.Population == 0 && !Planet.bDestroyed) { NeutralPlanet = Planet.Id; break; }
    }
    if (TestTrue(TEXT("An unowned planet exists"), NeutralPlanet > 0))
    {
        const_cast<FPaxCampaignPlanet*>(Neutral.FindPlanet(NeutralPlanet))->AutoBuildFocus = 1;
        FPaxCampaign RejectedNeutral;
        TestEqual(TEXT("A save with focus on an unowned planet is rejected"),
            static_cast<int32>(FPaxCampaign::Deserialize(Neutral.Serialize(), RejectedNeutral).Error), static_cast<int32>(EPaxCampaignError::CorruptData));
    }
    FPaxCampaign NoProfile;
    if (!TestTrue(TEXT("The profile-zero campaign starts"), NoProfile.NewGame(ColonySetup(0)).Ok())) { return false; }
    const int32 NoProfileHome = OwnHomePlanet(NoProfile, 0);
    const_cast<FPaxCampaignPlanet*>(NoProfile.FindPlanet(NoProfileHome))->AutoBuildFocus = 1;
    FPaxCampaign RejectedProfile;
    TestEqual(TEXT("A save with focus but without colony management is rejected"),
        static_cast<int32>(FPaxCampaign::Deserialize(NoProfile.Serialize(), RejectedProfile).Error), static_cast<int32>(EPaxCampaignError::CorruptData));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxColonyAutoBuildFocusLanSyncTest, "Pax.Campaign.ColonyManagement.AutoBuildFocusLanSync",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxColonyAutoBuildFocusLanSyncTest::RunTest(const FString&)
{
    if (!GEngine) { return false; }
    TStrongObjectPtr<UGameInstance> ClientInstance(NewObject<UGameInstance>(GEngine));
    UWorld* PreviousWorld = GWorld;
    ClientInstance->InitializeStandalone(MakeUniqueObjectName(GetTransientPackage(), UWorld::StaticClass(), TEXT("PaxAutoBuildFocusLan")));
    UWorld* ClientWorld = ClientInstance->GetWorld();
    ON_SCOPE_EXIT
    {
        if (ClientWorld) { ClientWorld->WorldType = EWorldType::Game; }
        ClientInstance->Shutdown();
        if (ClientWorld) { ClientWorld->DestroyWorld(false); GEngine->DestroyWorldContext(ClientWorld); }
        GWorld = PreviousWorld;
    };
    if (!TestNotNull(TEXT("The LAN client world exists"), ClientWorld)) { return false; }
    ClientWorld->WorldType = EWorldType::PIE;
    ClientWorld->SetPlayInEditorInitialNetMode(NM_Client);
    auto* Client = ClientInstance->GetSubsystem<UPaxCampaignSubsystem>();
    if (!TestTrue(TEXT("The real facade runs as a network client"), Client && Client->IsNetworkClient())) { return false; }

    TStrongObjectPtr<UGameInstance> HostInstance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> Host(NewObject<UPaxCampaignSubsystem>(HostInstance.Get()));
    FPaxCampaignSetup Setup = ColonySetup(1);
    Setup.SystemCount = 16;
    if (!TestTrue(TEXT("The LAN host campaign starts"), Host->NewCampaign(Setup))) { return false; }
    Host->SetAutoPauseMaskForTesting(0);
    Host->SetAuthorityPause(true);
    TestTrue(TEXT("The remote empire stays player controlled"), Host->SetEmpireAIForTesting(1, false).Ok());
    Host->SetRemoteEmpireConnected(1, true);
    const TArray<uint8> Initial = Host->BuildNetworkSnapshot();
    if (!TestTrue(TEXT("The host produces an initial snapshot"), !Initial.IsEmpty())
        || !TestTrue(TEXT("The client accepts the initial snapshot"), Client->ApplyNetworkSnapshot(Initial))) { return false; }
    Client->SetLocalEmpireId(1);
    const int32 ClientPlanetId = OwnHomePlanet(*Client->GetCampaign(), 1);
    const int32 HostPlanetId = OwnHomePlanet(*Host->GetCampaign(), 0);
    if (!TestTrue(TEXT("Both empires own a planet in the synced campaign"), ClientPlanetId > 0 && HostPlanetId > 0)) { return false; }
    TestEqual(TEXT("The synced initial state has balanced focus"), Client->GetCampaign()->FindPlanet(ClientPlanetId)->AutoBuildFocus, 0);

    FPaxCampaignCommand Focus;
    Focus.Kind = EPaxCampaignCommandKind::ColonyAutoBuildFocus;
    Focus.EmpireId = 77;
    Focus.PlanetId = ClientPlanetId;
    Focus.DefinitionId = 2;
    const auto Wire = FPaxCampaignNetCommand::FromDomain(Focus, Host->GetPresentationGeneration());
    TestTrue(TEXT("The auto-build focus command is well formed on the LAN wire"), Wire.IsWellFormed());
    const auto Received = Wire.ToDomain(1);
    TestTrue(TEXT("The wire keeps the authoritative sender and focus arguments"),
        Received.Kind == EPaxCampaignCommandKind::ColonyAutoBuildFocus && Received.EmpireId == 1
        && Received.PlanetId == ClientPlanetId && Received.DefinitionId == 2);
    auto Bad = Wire;
    Bad.DefinitionId = 5;
    TestFalse(TEXT("An unknown focus value is rejected on the wire"), Bad.IsWellFormed());
    Bad = Wire;
    Bad.PlanetId = 0;
    TestFalse(TEXT("A focus command needs a planet"), Bad.IsWellFormed());
    Bad = Wire;
    Bad.ShipId = 1;
    TestFalse(TEXT("A focus command cannot carry a ship"), Bad.IsWellFormed());

    if (!TestTrue(TEXT("The host applies the LAN client's focus command"), Host->ApplyAuthorityCommand(Received, 1).Ok())) { return false; }
    const auto* HostPlanet = Host->GetCampaign()->FindPlanet(ClientPlanetId);
    if (!TestNotNull(TEXT("The host planet exists"), HostPlanet)) { return false; }
    TestEqual(TEXT("The host stores the client's focus"), HostPlanet->AutoBuildFocus, 2);
    TestEqual(TEXT("A focus change uses save format 25"), StoredFormat(Host->GetCampaign()->Serialize()),
        static_cast<int32>(FPaxCampaign::AutoBuildFocusFormatVersion));
    const TArray<uint8> Applied = Host->BuildNetworkSnapshot();
    if (!TestTrue(TEXT("The host snapshot carries the applied focus"), !Applied.IsEmpty())
        || !TestTrue(TEXT("The client accepts the applied focus"), Client->ApplyNetworkSnapshot(Applied))) { return false; }
    TestEqual(TEXT("Host and client agree on the complete state after the focus change"),
        Client->GetCampaign()->StateHash(), Host->GetCampaign()->StateHash());
    const auto* ClientPlanet = Client->GetCampaign()->FindPlanet(ClientPlanetId);
    if (!TestNotNull(TEXT("The synchronized client planet exists"), ClientPlanet)) { return false; }
    TestEqual(TEXT("The client sees the persisted focus on its planet"), ClientPlanet->AutoBuildFocus, 2);

    const uint64 BeforeHash = Host->GetCampaign()->StateHash();
    FPaxCampaignCommand Foreign = Focus;
    Foreign.PlanetId = HostPlanetId;
    TestEqual(TEXT("The host rejects a client focus on the host's planet"),
        static_cast<int32>(Host->ApplyAuthorityCommand(Foreign, 1).Error), static_cast<int32>(EPaxCampaignError::NotOwner));
    TestEqual(TEXT("The rejected foreign focus leaves the state unchanged"), Host->GetCampaign()->StateHash(), BeforeHash);
    TestEqual(TEXT("The host planet keeps balanced focus"), Host->GetCampaign()->FindPlanet(HostPlanetId)->AutoBuildFocus, 0);

    TStrongObjectPtr<UGameInstance> LegacyInstance(NewObject<UGameInstance>(GetTransientPackage()));
    TStrongObjectPtr<UPaxCampaignSubsystem> LegacyHost(NewObject<UPaxCampaignSubsystem>(LegacyInstance.Get()));
    if (!TestTrue(TEXT("The legacy LAN host campaign starts"), LegacyHost->NewCampaign(ColonySetup(0)))) { return false; }
    const int32 LegacyPlanetId = OwnHomePlanet(*LegacyHost->GetCampaign(), 0);
    FPaxCampaignCommand LegacyFocus = Focus;
    LegacyFocus.PlanetId = LegacyPlanetId;
    TestEqual(TEXT("A host without the colony management profile rejects the focus as locked"),
        static_cast<int32>(LegacyHost->ApplyAuthorityCommand(LegacyFocus, 0).Error), static_cast<int32>(EPaxCampaignError::Locked));
    return true;
}
