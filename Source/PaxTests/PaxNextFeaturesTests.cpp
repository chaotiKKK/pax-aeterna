#include "Misc/AutomationTest.h"
#include "UObject/Package.h"

#include "Blueprint/WidgetTree.h"
#include "Components/TextBlock.h"
#include "Engine/GameInstance.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignBriefing.h"
#include "PaxCampaignSubsystem.h"
#include "PaxShellActionButton.h"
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

    UPaxShellActionButton* FindAction(UPaxAppShellWidget* Shell, FName Action, int32 Id = INDEX_NONE)
    {
        UPaxShellActionButton* Found = nullptr;
        Shell->WidgetTree->ForEachWidget([&Found, Action, Id](UWidget* Widget)
        {
            auto* Control = Cast<UPaxShellActionButton>(Widget);
            if (Control && Control->Action == Action && (Id == INDEX_NONE || Control->Id == Id))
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
