#include "Misc/AutomationTest.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/World.h"
#include "Misc/ScopeExit.h"
#include "PaxCampaignNetCommand.h"
#include "PaxCampaignSubsystem.h"
#include "UObject/Package.h"
#include "UObject/StrongObjectPtr.h"

#include <algorithm>
#include <cstring>

namespace
{
int32 StandingOrderStoredFormat(const std::vector<uint8_t>& Bytes)
{
    int32 Version = 0;
    if (Bytes.size() >= 12) { std::memcpy(&Version, Bytes.data() + 8, sizeof(Version)); }
    return Version;
}

std::vector<int32_t> PlayerShips(const FPaxCampaign& Domain, int32 EmpireId)
{
    std::vector<int32_t> Ids;
    for (const auto& Ship : Domain.GetState().Ships)
        if (Ship.OwnerEmpireId == EmpireId && Ship.Hull > 0) { Ids.push_back(Ship.Id); }
    return Ids;
}

int32 OwnPlanet(const FPaxCampaign& Domain, int32 EmpireId)
{
    for (const auto& Planet : Domain.GetState().Planets)
        if (Planet.OwnerEmpireId == EmpireId && !Planet.bDestroyed) { return Planet.Id; }
    return 0;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxStandingOrdersSaveLoadTest, "Pax.Campaign.StandingOrders.SaveRoundtrip",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxStandingOrdersSaveLoadTest::RunTest(const FString&)
{
    FPaxCampaignSetup Setup;
    Setup.bExpandedCatalog = true;
    Setup.SystemCount = 16;
    Setup.Seed = 42;
    Setup.StandingOrdersVersion = 1;
    FPaxCampaign Game;
    if (!TestTrue(TEXT("Standing-order campaign starts"), Game.NewGame(Setup).Ok())) { return false; }
    TestTrue(TEXT("Rival stays passive for deterministic standing orders"), Game.SetEmpireAI(1, false).Ok());
    const auto Ships = PlayerShips(Game, 0);
    if (!TestTrue(TEXT("The player owns at least one ship"), !Ships.empty())) { return false; }
    const int32 ExplorerId = Ships.front();
    const int32 HomePlanet = OwnPlanet(Game, 0);
    const auto* Explorer = Game.FindShip(ExplorerId);
    if (!TestNotNull(TEXT("The explorer exists"), Explorer) || !TestTrue(TEXT("The home planet exists"), HomePlanet > 0))
    {
        return false;
    }
    const int32 HomeSystem = Explorer->SystemId;

    // One deterministic direct target: unoccupied, unknown and within one jump order.
    const auto Nearby = Game.GetSystemsWithinJumps(HomeSystem, 3);
    int32 Target = 0, Fallback = 0;
    for (const auto& System : Game.GetState().Systems)
    {
        if (System.Id == HomeSystem) { continue; }
        bool bOccupied = false;
        for (const auto& Planet : Game.GetState().Planets)
            if (Planet.SystemId == System.Id && !Planet.bDestroyed && Planet.OwnerEmpireId >= 0) { bOccupied = true; }
        for (const auto& Other : Game.GetState().Ships)
            if (Other.SystemId == System.Id && Other.Hull > 0 && Other.OwnerEmpireId != 0) { bOccupied = true; }
        if (bOccupied) { continue; }
        if (Fallback == 0) { Fallback = System.Id; }
        if (Target == 0 && std::find(Nearby.begin(), Nearby.end(), System.Id) != Nearby.end()) { Target = System.Id; }
    }
    if (Target == 0) { Target = Fallback; }
    if (!TestTrue(TEXT("An unoccupied unknown system exists"), Target > 0)) { return false; }
    const bool bTargetDirect = std::find(Nearby.begin(), Nearby.end(), Target) != Nearby.end();
    auto& MutableState = const_cast<FPaxCampaignState&>(Game.GetState());
    for (auto& System : MutableState.Systems)
    {
        if (System.Id == Target) { System.DiscoveredEmpiresMask &= static_cast<uint8_t>(~1u); }
        else { System.DiscoveredEmpiresMask |= 1u; }
    }

    // Standing fleet orders: assignment, tactic, orbit defence and exploration.
    FPaxCampaignCommand Assign;
    Assign.Kind = EPaxCampaignCommandKind::FleetAssign;
    Assign.EmpireId = 0;
    Assign.DefinitionId = 1;
    Assign.ShipIds = {ExplorerId};
    if (!TestTrue(TEXT("Explorer joins fleet 1"), Game.ApplyCommand(Assign).Ok())) { return false; }
    FPaxCampaignCommand Tactic;
    Tactic.Kind = EPaxCampaignCommandKind::FleetTactic;
    Tactic.EmpireId = 0;
    Tactic.DefinitionId = 1;
    Tactic.Tactic = EPaxCampaignTactic::Breakthrough;
    if (!TestTrue(TEXT("Fleet tactic is stored"), Game.ApplyCommand(Tactic).Ok())) { return false; }
    FPaxCampaignCommand Auto;
    Auto.Kind = EPaxCampaignCommandKind::AutoExplore;
    Auto.EmpireId = 0;
    Auto.DefinitionId = 1;
    Auto.ShipIds = {ExplorerId};
    if (!TestTrue(TEXT("Group auto-explore is accepted as a fleet standing order"), Game.ApplyCommand(Auto).Ok())) { return false; }
    TestTrue(TEXT("The explorer carries the persistent standing order"), Game.FindShip(ExplorerId)->bAutoExplore);
    TestEqual(TEXT("Exploration reserves the nearest unknown system"), Game.GetAutoExploreNextSystem(ExplorerId), Target);

    int32 DefenderFleet = 0;
    if (Ships.size() > 1)
    {
        DefenderFleet = 2;
        FPaxCampaignCommand DefendAssign;
        DefendAssign.Kind = EPaxCampaignCommandKind::FleetAssign;
        DefendAssign.EmpireId = 0;
        DefendAssign.DefinitionId = 2;
        DefendAssign.ShipIds = {Ships[1]};
        if (!TestTrue(TEXT("Defender joins fleet 2"), Game.ApplyCommand(DefendAssign).Ok())) { return false; }
        FPaxCampaignCommand DefendTactic;
        DefendTactic.Kind = EPaxCampaignCommandKind::FleetTactic;
        DefendTactic.EmpireId = 0;
        DefendTactic.DefinitionId = 2;
        DefendTactic.Tactic = EPaxCampaignTactic::Shield;
        if (!TestTrue(TEXT("Defender tactic is stored"), Game.ApplyCommand(DefendTactic).Ok())) { return false; }
        FPaxCampaignCommand Defend;
        Defend.Kind = EPaxCampaignCommandKind::DefendOrbit;
        Defend.EmpireId = 0;
        Defend.DefinitionId = 2;
        Defend.PlanetId = HomePlanet;
        if (!TestTrue(TEXT("Orbit defence is accepted"), Game.ApplyCommand(Defend).Ok())) { return false; }
    }

    const auto Bytes = Game.Serialize();
    TestEqual(TEXT("Standing orders use save format 24"), StandingOrderStoredFormat(Bytes),
        static_cast<int32>(FPaxCampaign::StandingOrdersFormatVersion));
    FPaxCampaign Loaded;
    if (!TestTrue(TEXT("Format 24 loads"), FPaxCampaign::Deserialize(Bytes, Loaded).Ok())) { return false; }
    TestEqual(TEXT("Save roundtrip keeps the exact state"), Loaded.StateHash(), Game.StateHash());
    TestTrue(TEXT("The loaded campaign keeps the standing-order profile"), Loaded.GetState().Setup.StandingOrdersVersion == 1);
    const auto* LoadedExplorer = Loaded.FindShip(ExplorerId);
    if (!TestNotNull(TEXT("The loaded explorer exists"), LoadedExplorer)) { return false; }
    TestTrue(TEXT("Auto-explore survives the save"), LoadedExplorer->bAutoExplore);
    TestEqual(TEXT("The reserved target survives the save"), Loaded.GetAutoExploreNextSystem(ExplorerId), Target);
    const auto* LoadedFleet = Loaded.GetFleet(0, 1);
    TestTrue(TEXT("Fleet assignment and tactic survive the save"),
        LoadedFleet && LoadedFleet->Tactic == EPaxCampaignTactic::Breakthrough
        && LoadedFleet->ShipIds == std::vector<int32_t>{ExplorerId});
    if (DefenderFleet)
    {
        const auto* Defender = Loaded.GetFleet(0, DefenderFleet);
        TestTrue(TEXT("Orbit defence and its tactic survive the save"),
            Defender && Defender->DefensePlanetId == HomePlanet && Defender->Tactic == EPaxCampaignTactic::Shield);
        TestTrue(TEXT("The defending ship keeps its standing orbit"),
            Loaded.FindShip(Ships[1]) && Loaded.FindShip(Ships[1])->DefensePlanetId == HomePlanet);
    }

    Loaded.AdvanceTicks(1);
    const auto* Travelling = Loaded.FindShip(ExplorerId);
    if (!TestNotNull(TEXT("The exploring ship still exists"), Travelling)) { return false; }
    TestTrue(TEXT("The standing order issues a navigation order"), Travelling->DestinationSystemId > 0
        && (Travelling->TransitTicks > 0 || Travelling->OrderKind != EPaxCampaignOrderKind::None));
    if (bTargetDirect) { TestEqual(TEXT("The direct target is the first leg"), Travelling->DestinationSystemId, Target); }
    TestEqual(TEXT("The live target stays visible while travelling"), Loaded.GetAutoExploreNextSystem(ExplorerId), Target);

    const auto MidBytes = Loaded.Serialize();
    TestEqual(TEXT("An in-flight standing order keeps format 24"), StandingOrderStoredFormat(MidBytes),
        static_cast<int32>(FPaxCampaign::StandingOrdersFormatVersion));
    FPaxCampaign Mid;
    if (!TestTrue(TEXT("The in-flight save loads"), FPaxCampaign::Deserialize(MidBytes, Mid).Ok())) { return false; }
    TestEqual(TEXT("The in-flight state is identical after load"), Mid.StateHash(), Loaded.StateHash());
    for (int32 Index = 0; Index < 4; ++Index)
    {
        Loaded.AdvanceTicks(1);
        Mid.AdvanceTicks(1);
    }
    TestEqual(TEXT("Loaded and original continue deterministically"), Mid.StateHash(), Loaded.StateHash());

    bool bReached = false;
    for (int32 Guard = 0; Guard < 20000 && !bReached; ++Guard)
    {
        Mid.AdvanceTicks(1);
        const auto* Ship = Mid.FindShip(ExplorerId);
        bReached = Mid.IsSystemDiscovered(0, Target) && Ship && Ship->Hull > 0
            && !Ship->bAutoExplore && Ship->TransitTicks == 0 && Ship->OrderKind == EPaxCampaignOrderKind::None;
    }
    TestTrue(TEXT("The explorer reaches and reveals the reserved target"), Mid.IsSystemDiscovered(0, Target));
    TestFalse(TEXT("The standing order clears when no unknown system remains"), Mid.FindShip(ExplorerId)->bAutoExplore);
    TestEqual(TEXT("The cleared order drops its reserved target"), Mid.FindShip(ExplorerId)->AutoExploreTargetSystemId, 0);
    FPaxCampaign Finished;
    const auto FinishedBytes = Mid.Serialize();
    TestTrue(TEXT("The finished campaign loads"), FPaxCampaign::Deserialize(FinishedBytes, Finished).Ok());
    TestEqual(TEXT("Finished standing orders keep the exact state"), Finished.StateHash(), Mid.StateHash());
    TestFalse(TEXT("The cleared standing order stays off after load"), Finished.FindShip(ExplorerId)->bAutoExplore);

    TestEqual(TEXT("Enabling without an unknown target is rejected"),
        static_cast<int32>(Mid.CanAutoExplore(0, ExplorerId, 1).Error), static_cast<int32>(EPaxCampaignError::InvalidTarget));
    TestTrue(TEXT("The rejection explains that everything is explored"),
        FString(UTF8_TO_TCHAR(Mid.CanAutoExplore(0, ExplorerId, 1).Message.c_str())).Contains(TEXT("erforscht")));
    TestEqual(TEXT("An invalid toggle state is rejected"),
        static_cast<int32>(Mid.CanAutoExplore(0, ExplorerId, 2).Error), static_cast<int32>(EPaxCampaignError::InvalidTarget));
    TestEqual(TEXT("Another empire cannot control the ship"),
        static_cast<int32>(Mid.CanAutoExplore(1, ExplorerId, 0).Error), static_cast<int32>(EPaxCampaignError::NotOwner));
    TestEqual(TEXT("An unknown ship is rejected"),
        static_cast<int32>(Mid.CanAutoExplore(0, 999999, 0).Error), static_cast<int32>(EPaxCampaignError::NotOwner));
    FPaxCampaignCommand Off;
    Off.Kind = EPaxCampaignCommandKind::AutoExplore;
    Off.EmpireId = 0;
    Off.ShipId = ExplorerId;
    Off.DefinitionId = 0;
    TestTrue(TEXT("A standing order can be switched off explicitly"), Mid.ApplyCommand(Off).Ok());

    // Existing profiles keep their old save format and gain no standing orders.
    FPaxCampaignSetup LegacySetup;
    LegacySetup.bExpandedCatalog = true;
    LegacySetup.DiscoveryVersion = 1;
    LegacySetup.SystemCount = 8;
    LegacySetup.Seed = 42;
    FPaxCampaign Legacy;
    if (!TestTrue(TEXT("Format-23 campaign starts"), Legacy.NewGame(LegacySetup).Ok())) { return false; }
    const auto LegacyBytes = Legacy.Serialize();
    TestEqual(TEXT("A discovery-only campaign keeps format 23"), StandingOrderStoredFormat(LegacyBytes),
        static_cast<int32>(FPaxCampaign::DiscoveryFormatVersion));
    FPaxCampaign LegacyLoaded;
    if (!TestTrue(TEXT("Format 23 still loads"), FPaxCampaign::Deserialize(LegacyBytes, LegacyLoaded).Ok())) { return false; }
    TestTrue(TEXT("Old saves keep the standing-order profile off"), LegacyLoaded.GetState().Setup.StandingOrdersVersion == 0);
    TestTrue(TEXT("Old saves load without auto exploration"),
        std::none_of(LegacyLoaded.GetState().Ships.begin(), LegacyLoaded.GetState().Ships.end(),
            [](const auto& Ship) { return Ship.bAutoExplore || Ship.AutoExploreTargetSystemId != 0; }));
    const int32 LegacyShip = PlayerShips(LegacyLoaded, 0).front();
    TestTrue(TEXT("An expanded legacy campaign can adopt the standing-order command"),
        LegacyLoaded.CanAutoExplore(0, LegacyShip, 1).Ok());
    FPaxCampaignCommand LegacyAuto;
    LegacyAuto.Kind = EPaxCampaignCommandKind::AutoExplore;
    LegacyAuto.EmpireId = 0;
    LegacyAuto.ShipId = LegacyShip;
    LegacyAuto.DefinitionId = 1;
    if (!TestTrue(TEXT("The legacy campaign accepts the standing order"), LegacyLoaded.ApplyCommand(LegacyAuto).Ok())) { return false; }
    TestTrue(TEXT("Using the standing order upgrades the profile"), LegacyLoaded.GetState().Setup.StandingOrdersVersion == 1);
    TestEqual(TEXT("An upgraded campaign writes format 24"), StandingOrderStoredFormat(LegacyLoaded.Serialize()),
        static_cast<int32>(FPaxCampaign::StandingOrdersFormatVersion));
    FPaxCampaignSetup Basic;
    Basic.SystemCount = 8;
    Basic.Seed = 42;
    FPaxCampaign NonExpanded;
    if (!TestTrue(TEXT("The basic legacy campaign starts"), NonExpanded.NewGame(Basic).Ok())) { return false; }
    TestEqual(TEXT("A campaign without the expanded profile rejects standing orders"),
        static_cast<int32>(NonExpanded.CanAutoExplore(0, PlayerShips(NonExpanded, 0).front(), 1).Error),
        static_cast<int32>(EPaxCampaignError::Locked));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxStandingOrdersLanSyncTest, "Pax.Campaign.StandingOrders.LanSync",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxStandingOrdersLanSyncTest::RunTest(const FString&)
{
    if (!GEngine) { return false; }
    TStrongObjectPtr<UGameInstance> ClientInstance(NewObject<UGameInstance>(GEngine));
    UWorld* PreviousWorld = GWorld;
    ClientInstance->InitializeStandalone(MakeUniqueObjectName(GetTransientPackage(), UWorld::StaticClass(), TEXT("PaxStandingOrderLan")));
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
    FPaxCampaignSetup Setup;
    Setup.bExpandedCatalog = true;
    Setup.SystemCount = 16;
    Setup.Seed = 42;
    Setup.StandingOrdersVersion = 1;
    if (!TestTrue(TEXT("The LAN host campaign starts"), Host->NewCampaign(Setup))) { return false; }
    Host->SetAutoPauseMaskForTesting(0);
    Host->SetAuthorityPause(true);
    TestTrue(TEXT("The remote empire stays player controlled"), Host->SetEmpireAIForTesting(1, false).Ok());
    Host->SetRemoteEmpireConnected(1, true);
    const TArray<uint8> Initial = Host->BuildNetworkSnapshot();
    if (!TestTrue(TEXT("The host produces an initial snapshot"), !Initial.IsEmpty())
        || !TestTrue(TEXT("The client accepts the initial snapshot"), Client->ApplyNetworkSnapshot(Initial))) { return false; }
    Client->SetLocalEmpireId(1);
    const auto ClientShips = PlayerShips(*Client->GetCampaign(), 1);
    if (!TestTrue(TEXT("The client owns a ship in the synced campaign"), !ClientShips.empty())) { return false; }
    const int32 ClientShipId = ClientShips.front();
    FString Reason;
    TestTrue(TEXT("A LAN client can request auto-exploration for its own ship"), Client->CanAutoExplore(ClientShipId, &Reason));
    TestEqual(TEXT("The synced initial state has no standing order yet"), Client->GetAutoExploreNextSystem(ClientShipId), 0);

    FPaxCampaignCommand Auto;
    Auto.Kind = EPaxCampaignCommandKind::AutoExplore;
    Auto.EmpireId = 77;
    Auto.ShipId = ClientShipId;
    Auto.DefinitionId = 1;
    const auto Wire = FPaxCampaignNetCommand::FromDomain(Auto, Host->GetPresentationGeneration());
    TestTrue(TEXT("The standing-order command is well formed on the LAN wire"), Wire.IsWellFormed());
    const auto Received = Wire.ToDomain(1);
    TestTrue(TEXT("The wire keeps the authoritative sender and ship arguments"),
        Received.Kind == EPaxCampaignCommandKind::AutoExplore && Received.EmpireId == 1
        && Received.ShipId == ClientShipId && Received.DefinitionId == 1);
    auto Bad = Wire;
    Bad.ShipId = 0;
    TestFalse(TEXT("A standing order without a ship or group is rejected"), Bad.IsWellFormed());
    Bad = Wire;
    Bad.DefinitionId = 2;
    TestFalse(TEXT("An unknown standing-order state is rejected"), Bad.IsWellFormed());
    Bad = Wire;
    Bad.ShipIds = {ClientShipId, ClientShipId + 1};
    TestFalse(TEXT("A standing order cannot combine single ship and group"), Bad.IsWellFormed());
    auto Group = Wire;
    Group.ShipId = 0;
    Group.ShipIds = {ClientShipId, ClientShipId + 1};
    TestTrue(TEXT("A fleet roster standing order is accepted by the wire"), Group.IsWellFormed());

    if (!TestTrue(TEXT("The host applies the LAN client's standing order"), Host->ApplyAuthorityCommand(Received, 1).Ok()))
    {
        return false;
    }
    const auto* HostShip = Host->GetCampaign()->FindShip(ClientShipId);
    if (!TestNotNull(TEXT("The host owns the shipped standing order"), HostShip)) { return false; }
    TestTrue(TEXT("The host stores the standing order"), HostShip->bAutoExplore);
    const int32 Target = Host->GetAutoExploreNextSystem(ClientShipId);
    if (!TestTrue(TEXT("The host reserves an exploration target"), Target > 0)) { return false; }
    const TArray<uint8> Applied = Host->BuildNetworkSnapshot();
    if (!TestTrue(TEXT("The host snapshot carries the applied standing order"), !Applied.IsEmpty())
        || !TestTrue(TEXT("The client accepts the applied standing order"), Client->ApplyNetworkSnapshot(Applied))) { return false; }
    TestEqual(TEXT("Host and client agree on the complete state after the standing order"),
        Client->GetCampaign()->StateHash(), Host->GetCampaign()->StateHash());
    TestTrue(TEXT("The client sees the persisted auto-exploration flag on its ship"), Client->IsAutoExploreEnabled(ClientShipId));
    TestEqual(TEXT("The client sees the reserved target"), Client->GetAutoExploreNextSystem(ClientShipId), Target);
    TestTrue(TEXT("The synchronized setup uses the standing-order profile"),
        Client->GetCampaign()->GetState().Setup.StandingOrdersVersion == 1);

    Host->SetAuthorityPause(false);
    Host->AdvanceForTesting(0.25);
    Host->SetAuthorityPause(true);
    const auto* MovingHostShip = Host->GetCampaign()->FindShip(ClientShipId);
    if (!TestNotNull(TEXT("The moving host ship exists"), MovingHostShip)) { return false; }
    TestTrue(TEXT("The authority executes the standing order deterministically"),
        MovingHostShip->bAutoExplore && MovingHostShip->DestinationSystemId > 0);
    const TArray<uint8> Moving = Host->BuildNetworkSnapshot();
    if (!TestTrue(TEXT("The client accepts the moving snapshot"), Client->ApplyNetworkSnapshot(Moving))) { return false; }
    TestEqual(TEXT("The client mirrors the executed standing order"),
        Client->GetCampaign()->StateHash(), Host->GetCampaign()->StateHash());
    const auto* MovingClientShip = Client->GetCampaign()->FindShip(ClientShipId);
    TestTrue(TEXT("The client ship reports the same live destination and target"),
        MovingClientShip && MovingClientShip->DestinationSystemId == MovingHostShip->DestinationSystemId
        && Client->GetAutoExploreNextSystem(ClientShipId) == Target);

    // Off-state also travels over the wire and restores exactly.
    FPaxCampaignCommand Off;
    Off.Kind = EPaxCampaignCommandKind::AutoExplore;
    Off.EmpireId = 1;
    Off.ShipId = ClientShipId;
    Off.DefinitionId = 0;
    const auto OffWire = FPaxCampaignNetCommand::FromDomain(Off, Host->GetPresentationGeneration());
    TestTrue(TEXT("The disable command is well formed on the LAN wire"), OffWire.IsWellFormed());
    if (!TestTrue(TEXT("The host applies the LAN disable command"),
        Host->ApplyAuthorityCommand(OffWire.ToDomain(1), 1).Ok())) { return false; }
    const TArray<uint8> Disabled = Host->BuildNetworkSnapshot();
    if (!TestTrue(TEXT("The client accepts the disabled snapshot"), Client->ApplyNetworkSnapshot(Disabled))) { return false; }
    TestFalse(TEXT("The client clears the standing order after the synced disable"),
        Client->IsAutoExploreEnabled(ClientShipId));
    TestEqual(TEXT("Disabled standing orders synchronize the full state"),
        Client->GetCampaign()->StateHash(), Host->GetCampaign()->StateHash());
    return true;
}
