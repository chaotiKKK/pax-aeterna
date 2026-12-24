#include "Misc/AutomationTest.h"
#include "PaxCampaignNetCommand.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxExpandedCommandWireTest,"Pax.Campaign.Network.ExpandedCommandWire",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxExpandedCommandWireTest::RunTest(const FString&)
{
    for(auto Kind:{EPaxCampaignCommandKind::ResearchControl,EPaxCampaignCommandKind::FleetAssign,
        EPaxCampaignCommandKind::FleetTactic,EPaxCampaignCommandKind::DefendOrbit,EPaxCampaignCommandKind::Ability,
        EPaxCampaignCommandKind::SiegePlanet})
    {
        FPaxCampaignCommand Source;Source.Kind=Kind;Source.EmpireId=77;Source.DefinitionId=8015;
        Source.PlanetId=3;Source.ShipId=2;Source.TargetShipId=9;Source.X=1;Source.Y=1234;Source.ShipIds={1,2};
        const auto Wire=FPaxCampaignNetCommand::FromDomain(Source);
        TestTrue(FString::Printf(TEXT("Expanded command%d is admitted"),static_cast<int32>(Kind)),Wire.IsWellFormed());
        const auto Received=Wire.ToDomain(1);
        TestEqual(TEXT("Authority still supplies the actual sender"),Received.EmpireId,1);
        TestTrue(TEXT("Command kind and target arguments survive adapter"),Received.Kind==Kind && Received.PlanetId==Source.PlanetId
            && Received.X==1 && Received.Y==1234 && Received.ShipIds==Source.ShipIds);
    }
    for(auto Choice:{EPaxSalvageChoice::Materials,EPaxSalvageChoice::Research})
    {
        FPaxCampaignCommand Source;
        Source.Kind=EPaxCampaignCommandKind::Salvage;
        Source.EmpireId=77;
        Source.DefinitionId=static_cast<int32>(Choice);
        Source.ShipId=3;
        Source.DestinationSystemId=4;
        auto SalvageWire=FPaxCampaignNetCommand::FromDomain(Source);
        TestTrue(TEXT("Both salvage decisions are admitted"),SalvageWire.IsWellFormed());
        const auto Received=SalvageWire.ToDomain(1);
        TestTrue(TEXT("Salvage arguments and authoritative sender survive transport"),
            Received.Kind==Source.Kind && Received.EmpireId==1 && Received.DefinitionId==Source.DefinitionId
            && Received.ShipId==3 && Received.DestinationSystemId==4);
        SalvageWire.ShipIds={3};
        TestFalse(TEXT("Salvage cannot be requested as a group command"),SalvageWire.IsWellFormed());
        SalvageWire.ShipIds.Reset();
        SalvageWire.DefinitionId=7;
        TestFalse(TEXT("An unknown salvage decision is rejected"),SalvageWire.IsWellFormed());
    }
    for(auto Choice:{EPaxDiscoveryChoice::SensorData,EPaxDiscoveryChoice::Materials})
    {
        FPaxCampaignCommand Source;
        Source.Kind=EPaxCampaignCommandKind::Discovery;
        Source.EmpireId=77;
        Source.DefinitionId=static_cast<int32>(Choice);
        Source.ShipId=3;
        Source.DestinationSystemId=4;
        auto DiscoveryWire=FPaxCampaignNetCommand::FromDomain(Source);
        TestTrue(TEXT("Both discovery decisions are admitted"),DiscoveryWire.IsWellFormed());
        const auto Received=DiscoveryWire.ToDomain(1);
        TestTrue(TEXT("Discovery arguments and authoritative sender survive transport"),
            Received.Kind==Source.Kind && Received.EmpireId==1 && Received.DefinitionId==Source.DefinitionId
            && Received.ShipId==3 && Received.DestinationSystemId==4);
        DiscoveryWire.ShipIds={3};
        TestFalse(TEXT("Discovery cannot be requested as a group command"),DiscoveryWire.IsWellFormed());
        DiscoveryWire.ShipIds.Reset();
        DiscoveryWire.DefinitionId=7;
        TestFalse(TEXT("An unknown discovery decision is rejected"),DiscoveryWire.IsWellFormed());
    }
    {
        FPaxCampaignCommand Explore;
        Explore.Kind=EPaxCampaignCommandKind::AutoExplore;
        Explore.EmpireId=77;
        Explore.ShipId=3;
        Explore.DefinitionId=1;
        auto ExploreWire=FPaxCampaignNetCommand::FromDomain(Explore);
        TestTrue(TEXT("Persistent auto exploration is admitted"),ExploreWire.IsWellFormed());
        const auto ReceivedExplore=ExploreWire.ToDomain(1);
        TestTrue(TEXT("Auto exploration keeps the authoritative sender, ship and state"),
            ReceivedExplore.Kind==Explore.Kind && ReceivedExplore.EmpireId==1
            && ReceivedExplore.ShipId==3 && ReceivedExplore.DefinitionId==1);
        ExploreWire.DefinitionId=2;
        TestFalse(TEXT("An unknown auto-exploration state is rejected"),ExploreWire.IsWellFormed());
        ExploreWire.DefinitionId=0;
        ExploreWire.ShipId=0;
        TestFalse(TEXT("Auto exploration requires a ship or fleet roster"),ExploreWire.IsWellFormed());
        ExploreWire.ShipIds={3,4};
        TestTrue(TEXT("A fleet roster can carry the same standing order"),ExploreWire.IsWellFormed());
        ExploreWire.ShipId=3;
        TestFalse(TEXT("A single ship and fleet roster cannot be mixed"),ExploreWire.IsWellFormed());
    }
    FPaxCampaignCommand Design;Design.Kind=EPaxCampaignCommandKind::Design;Design.HullId=3056;Design.CoreId=11200;
    Design.Name="Urkristall";Design.ModuleIds.assign(42,21200);
    auto Wire=FPaxCampaignNetCommand::FromDomain(Design);
    TestTrue(TEXT("A real42-slot hull with expanded module IDs reaches authority"),Wire.IsWellFormed());
    TestTrue(TEXT("All installed modules survive the wire"),Wire.ToDomain(0).ModuleIds==Design.ModuleIds);
    Wire.ModuleIds.Init(21200,65);TestFalse(TEXT("More than64 parts are rejected before submission"),Wire.IsWellFormed());
    Wire.ModuleIds={-1};TestFalse(TEXT("Negative module identities remain rejected"),Wire.IsWellFormed());
    Wire.ModuleIds={21200};Wire.Kind=static_cast<int32>(EPaxCampaignCommandKind::EscortShip)+1;
    TestFalse(TEXT("Unknown future command kinds remain rejected"),Wire.IsWellFormed());
    FPaxCampaignCommand KeepRange;
    KeepRange.Kind=EPaxCampaignCommandKind::Tactic;
    KeepRange.ShipId=6;
    KeepRange.Tactic=EPaxCampaignTactic::KeepRange;
    auto Range=FPaxCampaignNetCommand::FromDomain(KeepRange,9);
    TestTrue(TEXT("A distance order reaches the host only for the active campaign"),Range.IsWellFormed()
        && Range.IsForCampaignGeneration(9) && !Range.IsForCampaignGeneration(10));
    TestTrue(TEXT("The authoritative sender gets the original selected ship and tactic"),
        Range.ToDomain(1).EmpireId==1 && Range.ToDomain(1).ShipId==6 && Range.ToDomain(1).Tactic==EPaxCampaignTactic::KeepRange);
    Range.ShipIds={6};
    TestFalse(TEXT("Distance cannot be submitted with a group roster"),Range.IsWellFormed());
    Range.ShipIds.Reset();
    Range.CampaignGeneration=0;
    TestFalse(TEXT("A distance order requires its campaign generation"),Range.IsWellFormed());
    Range.Kind=static_cast<int32>(EPaxCampaignCommandKind::FleetTactic);
    TestFalse(TEXT("Distance does not alter strategic fleet tactics"),Range.IsWellFormed());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxOrbitalCeaseWireTest, "Pax.Campaign.Network.OrbitalCeaseWire",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxOrbitalCeaseWireTest::RunTest(const FString&)
{
    constexpr uint64 Generation = 7;
    constexpr auto Cease = EPaxCampaignCommandKind::CeasePlanetAssault;
    static_assert(static_cast<int32>(Cease)==23);
    FPaxCampaignCommand Order;
    Order.Kind = Cease;
    Order.EmpireId = 44;
    Order.ShipId = 3;
    Order.PlanetId = 5;
    const auto Wire = FPaxCampaignNetCommand::FromDomain(Order, Generation);
    TestTrue(TEXT("The single-ship stop reaches authority"), Wire.IsWellFormed());
    TestTrue(TEXT("The command survives only for the originating campaign"),
        Wire.IsForCampaignGeneration(Generation) && !Wire.IsForCampaignGeneration(Generation + 1));
    const auto Delivered = Wire.ToDomain(1);
    TestTrue(TEXT("The host supplies the sender and the chosen ship and planet survive"),
        Delivered.Kind == Cease && Delivered.EmpireId == 1 && Delivered.ShipId == 3 && Delivered.PlanetId == 5);

    auto Invalid = Wire;
    Invalid.ShipIds = {3, 4};
    TestFalse(TEXT("No group can stop every ship through an individual command"), Invalid.IsWellFormed());
    Invalid = Wire;
    Invalid.PlanetId = 0;
    TestFalse(TEXT("A stop is scoped to the explicit assault planet"), Invalid.IsWellFormed());
    Invalid = Wire;
    Invalid.DestinationSystemId = 7;
    TestFalse(TEXT("The stop cannot replace the ship's flight"), Invalid.IsWellFormed());
    Invalid = Wire;
    Invalid.CampaignGeneration = 0;
    TestFalse(TEXT("A stop requires campaign-generation protection"), Invalid.IsWellFormed());
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxFleetRouteWireTest, "Pax.Campaign.Network.FleetRouteWire",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxFleetRouteWireTest::RunTest(const FString&)
{
    FPaxCampaignCommand Route;
    Route.Kind = EPaxCampaignCommandKind::FleetRouteSet;
    Route.EmpireId = 77;
    Route.DefinitionId = 3;
    Route.ShipIds = {7, 6};
    Route.WaypointSystemIds = {4, 2, 4};
    constexpr uint64 Generation = 5;
    const auto Wire = FPaxCampaignNetCommand::FromDomain(Route, Generation);
    TestTrue(TEXT("Group route with a valid repeat visit reaches the host"), Wire.IsWellFormed());
    TestTrue(TEXT("Route applies to the generation sent by the current host"), Wire.IsForCampaignGeneration(Generation));
    TestFalse(TEXT("An earlier generation is stale after loading a game"), Wire.IsForCampaignGeneration(Generation + 1));
    const auto Received = Wire.ToDomain(1);
    TestTrue(TEXT("Host owns identity and the waypoint order is preserved"), Received.EmpireId == 1
        && Received.DefinitionId == 3 && Received.Kind == Route.Kind && Received.ShipIds == Route.ShipIds
        && Received.WaypointSystemIds == Route.WaypointSystemIds);

    auto Wrong = Wire;
    Wrong.CampaignGeneration = 0;
    TestFalse(TEXT("Route cannot omit its campaign generation"), Wrong.IsWellFormed());
    Wrong = Wire;
    Wrong.WaypointSystemIds.Init(4, FPaxCampaign::MaxFleetRouteWaypoints + 1);
    TestFalse(TEXT("Excess waypoints are rejected"), Wrong.IsWellFormed());
    Wrong = Wire;
    Wrong.WaypointSystemIds = {4, 4};
    TestFalse(TEXT("A zero-length leg is rejected"), Wrong.IsWellFormed());
    Wrong = Wire;
    Wrong.WaypointSystemIds = {0, 4};
    TestFalse(TEXT("Non-system waypoint is rejected"), Wrong.IsWellFormed());
    Wrong = Wire;
    Wrong.ShipIds.Empty();
    TestFalse(TEXT("Route set requires the explicit fleet roster"), Wrong.IsWellFormed());
    Wrong = Wire;
    Wrong.PlanetId = 5;
    TestFalse(TEXT("A route cannot also order a planet approach"), Wrong.IsWellFormed());

    Route.ShipIds.clear();
    Route.WaypointSystemIds.clear();
    for (auto Kind : {EPaxCampaignCommandKind::FleetRouteResume, EPaxCampaignCommandKind::FleetRouteCancel})
    {
        Route.Kind = Kind;
        auto Control = FPaxCampaignNetCommand::FromDomain(Route, Generation);
        TestTrue(TEXT("Fleet route control has a valid wire form"), Control.IsWellFormed());
        Control.WaypointSystemIds = {2, 4};
        TestFalse(TEXT("Fleet route control cannot carry a replacement plan"), Control.IsWellFormed());
    }
    Route.Kind = EPaxCampaignCommandKind::Move;
    const auto Legacy = FPaxCampaignNetCommand::FromDomain(Route, Generation);
    TestTrue(TEXT("Existing command has no generation prerequisite"), Legacy.IsWellFormed()
        && Legacy.CampaignGeneration == 0 && Legacy.IsForCampaignGeneration(Generation + 1));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxEscortWireTest,"Pax.Campaign.Network.EscortWire",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxEscortWireTest::RunTest(const FString&)
{
    FPaxCampaignCommand Order;
    Order.Kind=EPaxCampaignCommandKind::EscortShip;
    Order.ShipId=6; Order.TargetShipId=8; Order.DefinitionId=3;
    const auto Wire=FPaxCampaignNetCommand::FromDomain(Order,9);
    TestTrue(TEXT("Escort preserves its battle and campaign scope"),Wire.IsWellFormed()
        && Wire.IsForCampaignGeneration(9) && !Wire.IsForCampaignGeneration(10));
    const auto Delivered=Wire.ToDomain(1);
    TestTrue(TEXT("Host owns sender identity and the individual escort target"),Delivered.EmpireId==1
        && Delivered.ShipId==6 && Delivered.TargetShipId==8 && Delivered.DefinitionId==3);
    auto Invalid=Wire; Invalid.ShipIds={6,7};
    TestFalse(TEXT("Escort never expands to a selected group"),Invalid.IsWellFormed());
    Invalid=Wire; Invalid.CampaignGeneration=0;
    TestFalse(TEXT("An unscoped escort is rejected"),Invalid.IsWellFormed());
    Invalid=Wire; Invalid.DefinitionId=0;
    TestFalse(TEXT("The live battle must be explicit"),Invalid.IsWellFormed());
    Invalid=Wire; Invalid.X=1;
    TestFalse(TEXT("Escort cannot smuggle a movement command"),Invalid.IsWellFormed());
    Invalid=Wire; Invalid.TargetShipId=0;
    TestTrue(TEXT("Individual escort cancellation survives transport"),Invalid.IsWellFormed());
    return true;
}
