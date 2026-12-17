#include "FPaxCampaign.h"

#include <algorithm>
#include <iostream>
#include <stdexcept>

#define CHECK(Condition) do { if (!(Condition)) throw std::runtime_error(#Condition); } while (false)

namespace
{
FPaxCampaign NewCampaign(int32_t Format)
{
    FPaxCampaignSetup Setup;
    Setup.GalaxyFogOfWarVersion = 0;
    if (Format >= 6)
    {
        Setup.bExpandedCatalog = true;
        Setup.PlayerRace.PresetId = 2;
        Setup.PhysicalWorldVersion = 1;
        Setup.CombatFeedbackVersion = 1;
        Setup.ResearchPacingVersion = 1;
    }
    Setup.SalvageVersion = Format >= 7 ? 1 : 0;
    Setup.FleetRoutingVersion = Format == 8 ? 1 : 0;
    Setup.FreeTravelVersion = Format == 9 ? 1 : 0;
    FPaxCampaign Game;
    CHECK(Game.NewGame(Setup));
    CHECK(Game.SetEmpireAI(1, false));
    return Game;
}

FPaxCampaignState& State(FPaxCampaign& Game)
{
    return const_cast<FPaxCampaignState&>(Game.GetState());
}

FPaxCampaignShip& Ship(FPaxCampaign& Game, int32_t Id)
{
    return const_cast<FPaxCampaignShip&>(*Game.FindShip(Id));
}

FPaxCampaign Restore(const FPaxCampaign& Game, int32_t Format)
{
    const auto Bytes = Game.Serialize();
    const auto& Setup = Game.GetState().Setup;
    const int32_t Expected = Setup.GalaxyFogOfWarVersion == 1 || Setup.CombatFeedbackVersion == 1
        ? FPaxCampaign::CombatTelemetryFormatVersion
        : Setup.FreeTravelVersion == 1 ? FPaxCampaign::FreeTravelFormatVersion : Format;
    CHECK(Bytes.at(8) == Expected);
    FPaxCampaign Loaded;
    CHECK(FPaxCampaign::Deserialize(Bytes, Loaded));
    CHECK(Loaded.Serialize() == Bytes);
    return Loaded;
}

void Arrive(FPaxCampaign& Game, int32_t System)
{
    Game.AdvanceTicks(std::max(Ship(Game, 1).TransitTicks, Ship(Game, 2).TransitTicks));
    for (int32_t Id : {1, 2})
    {
        CHECK(Ship(Game, Id).SystemId == System);
        CHECK(!Ship(Game, Id).TransitTicks);
    }
}

void DirectOrdersWithoutFuel()
{
    auto Game = NewCampaign(9);
    Ship(Game, 1).Fuel = Ship(Game, 2).Fuel = 0;
    FPaxCampaignCommand Order;
    Order.Kind = EPaxCampaignCommandKind::Navigate;
    Order.DestinationSystemId = 2;
    Order.ShipIds = {1, 2};
    const auto Quote = Game.PreviewTravel(Order);
    CHECK(Quote.Result && Quote.TotalFuelCost == 0);
    CHECK(Game.ApplyCommand(Order));
    Arrive(Game, 2);

    const auto Planet = std::find_if(Game.GetState().Planets.begin(), Game.GetState().Planets.end(),
                                   [](const auto& Body) { return Body.SystemId == 2; });
    CHECK(Planet != Game.GetState().Planets.end());
    const int32_t PlanetId = Planet->Id;
    Order.DestinationSystemId = 0;
    Order.PlanetId = PlanetId;
    CHECK(Game.ApplyCommand(Order));
    CHECK(Ship(Game, 1).NavigationPlanetId == PlanetId);
    CHECK(Ship(Game, 2).NavigationPlanetId == PlanetId);

    Order.Kind = EPaxCampaignCommandKind::Move;
    Order.PlanetId = 0;
    for (int32_t Jump = 0; Jump < 24; ++Jump)
    {
        Order.DestinationSystemId = Jump % 2 == 0 ? 1 : 2;
        CHECK(Game.ApplyCommand(Order));
        Arrive(Game, Order.DestinationSystemId);
        CHECK(Ship(Game, 1).Fuel == 0 && Ship(Game, 2).Fuel == 0);
    }

    auto Copy = Restore(Game, 9);
    const auto Before = Copy.StateHash();
    Order.ShipIds = {1, 3};
    Order.DestinationSystemId = 1;
    CHECK(Copy.ApplyCommand(Order).Error == EPaxCampaignError::NotOwner);
    CHECK(Copy.StateHash() == Before);

    const auto Reachable = Copy.GetReachableSystemIds(0, 2);
    const auto Distant = std::find_if(Copy.GetState().Systems.begin(), Copy.GetState().Systems.end(), [&](const auto& System) {
        return System.Id != 2 && std::find(Reachable.begin(), Reachable.end(), System.Id) == Reachable.end();
    });
    CHECK(Distant != Copy.GetState().Systems.end());
    Order.ShipIds = {1, 2};
    Order.DestinationSystemId = Distant->Id;
    CHECK(Copy.ApplyCommand(Order));
    CHECK(Copy.FindShip(1)->DestinationSystemId == Distant->Id);
    CHECK(Copy.FindShip(2)->DestinationSystemId == Distant->Id);
    CHECK(Copy.FindShip(1)->Fuel == 0 && Copy.FindShip(2)->Fuel == 0);
    CHECK(Copy.StateHash() != Before);
}

void LegacyFlightOrdersDoNotSpendFuelOrRequireHopPlanning()
{
    auto Game = NewCampaign(8);
    auto& PlayerShip = Ship(Game, 1);
    PlayerShip.Fuel = 0;

    const int32_t Origin = PlayerShip.SystemId;
    const auto Connected = Game.GetReachableSystemIds(0, Origin);
    const auto Distant = std::find_if(Game.GetState().Systems.begin(), Game.GetState().Systems.end(), [&](const auto& System) {
        return System.Id != Origin && std::find(Connected.begin(), Connected.end(), System.Id) == Connected.end();
    });
    CHECK(Distant != Game.GetState().Systems.end());
    CHECK(Game.GetTravelFuelCost(PlayerShip.Id) == 0);
    CHECK(Game.CanMove(0, PlayerShip.Id, Distant->Id));
    CHECK(Game.DoMove(0, PlayerShip.Id, Distant->Id));
    CHECK(PlayerShip.Fuel == 0);
    CHECK(PlayerShip.DestinationSystemId == Distant->Id);
}

void UpgradeInFlight()
{
    auto Game = NewCampaign(8);
    FPaxCampaignCommand Assign;
    Assign.Kind = EPaxCampaignCommandKind::FleetAssign;
    Assign.DefinitionId = 1;
    Assign.ShipIds = {1, 2};
    CHECK(Game.ApplyCommand(Assign));
    auto Route = Assign;
    Route.Kind = EPaxCampaignCommandKind::FleetRouteSet;
    Route.WaypointSystemIds = {2, 6};
    CHECK(Game.ApplyCommand(Route));
    Game.AdvanceTicks(1);
    CHECK(Game.GetFleet(0, 1)->Route.bLegInProgress);
    auto Loaded = Restore(Game, 8);
    const auto BeforeTicks = Ship(Loaded, 2).TransitTicks;
    const auto BeforeFuel = Ship(Loaded, 2).Fuel;
    CHECK(Loaded.EnableFreeTravel());
    CHECK(Loaded.GetState().Setup.FreeTravelVersion == 1);
    CHECK(Loaded.GetState().Setup.FleetRoutingVersion == 0);
    CHECK(Loaded.GetFleet(0, 1)->Route.Waypoints.empty());
    CHECK(Loaded.GetFleet(0, 1)->ShipIds == Assign.ShipIds);
    CHECK(Ship(Loaded, 2).Fuel == BeforeFuel && Ship(Loaded, 2).TransitTicks == BeforeTicks);
    CHECK(Ship(Loaded, 2).DestinationSystemId == 2);
    const auto MigratedHash = Loaded.StateHash();
    CHECK(Loaded.EnableFreeTravel() && Loaded.StateHash() == MigratedHash);
    auto Peer = Restore(Loaded, 9);
    Arrive(Loaded, 2);
    Arrive(Peer, 2);
    Loaded.AdvanceTicks(40);
    Peer.AdvanceTicks(40);
    CHECK(Loaded.StateHash() == Peer.StateHash());
    CHECK(Ship(Loaded, 2).SystemId == 2 && !Ship(Loaded, 2).TransitTicks);
    const auto ArrivedHash = Loaded.StateHash();
    Route.WaypointSystemIds = {6, 2};
    CHECK(Loaded.ApplyCommand(Route).Error == EPaxCampaignError::Locked);
    CHECK(Loaded.StateHash() == ArrivedHash);
    Ship(Loaded, 2).Fuel = 0;
    CHECK(Loaded.DoMove(0, 2, 6));
    CHECK(Ship(Loaded, 2).Fuel == 0);
}

void EarlierFormatsAndAmmunition()
{
    for (int32_t Format : {3, 6, 7})
    {
        auto Game = NewCampaign(Format);
        auto Loaded = Restore(Game, Format);
        if (Format != 3)
        {
            Ship(Loaded, 1).Fuel = 0;
            CHECK(Loaded.GetTravelFuelCost(1) == 0);
            CHECK(Loaded.CanMove(0, 1, 2));
        }
        CHECK(Loaded.EnableFreeTravel());
        auto Upgraded = Restore(Loaded, 9);
        CHECK(Upgraded.GetState().Setup.ResearchPacingVersion == Game.GetState().Setup.ResearchPacingVersion);
        CHECK(Upgraded.GetState().Setup.SalvageVersion == Game.GetState().Setup.SalvageVersion);
        CHECK(Upgraded.GetState().SimulationRulesVersion == Game.GetState().SimulationRulesVersion);
        if (Format == 3)
        {
            const auto Neighbor = Upgraded.GetNeighborSystemIds(1);
            const auto Distant = std::find_if(Upgraded.GetState().Systems.begin(), Upgraded.GetState().Systems.end(),
                                             [&](const auto& System) {
                return System.Id != 1 && std::find(Neighbor.begin(), Neighbor.end(), System.Id) == Neighbor.end();
            });
            CHECK(Distant != Upgraded.GetState().Systems.end());
            CHECK(Upgraded.CanMove(0, 1, Distant->Id));
        }
        CHECK(Upgraded.DoMove(0, 1, 2));
    }

    auto Game = NewCampaign(9);
    Ship(Game, 1).Fuel = 0;
    Ship(Game, 1).Ammo = 25;
    Ship(Game, 1).SupplyFuelWork = 17;
    CHECK(Game.IsShipSupplied(1));
    Game.AdvanceTicks(240);
    CHECK(Ship(Game, 1).Fuel == 0 && Ship(Game, 1).SupplyFuelWork == 17);
    CHECK(Ship(Game, 1).Ammo > 25);
}

void ResupplyOnlyAffectsAmmunition()
{
    auto Game = NewCampaign(9);
    const auto* SupplyBuilding = FPaxResearchCatalog::BuildingByKey("sb_energie_2");
    CHECK(SupplyBuilding);
    auto Home = std::find_if(State(Game).Planets.begin(), State(Game).Planets.end(), [](const auto& Planet) {
        return Planet.OwnerEmpireId == 0 && !Planet.bDestroyed;
    });
    CHECK(Home != State(Game).Planets.end());
    Home->Buildings.push_back({SupplyBuilding->Id, 1});
    for (const int32_t Id : FPaxResearchCatalog::TopologicalTechIds())
    {
        const auto* Tech = FPaxResearchCatalog::Tech(Id);
        auto& Known = State(Game).Empires.front().CompletedTechIds;
        if ((Tech->RaceKey.empty() || Tech->RaceKey == Game.GetEmpireRaceKey(0))
            && std::find(Known.begin(), Known.end(), Id) == Known.end())
            Known.push_back(Id);
    }
    Game.InvalidateDerivedStats();
    Ship(Game, 1).Fuel = 0;
    FPaxCampaignCommand Resupply;
    Resupply.Kind = EPaxCampaignCommandKind::Ability;
    Resupply.DefinitionId = 8018;
    Resupply.TargetShipId = 1;
    CHECK(Game.CanCommand(Resupply).Error == EPaxCampaignError::InvalidTarget);
    Ship(Game, 1).Ammo = 25;
    CHECK(Game.ApplyCommand(Resupply));
    CHECK(Ship(Game, 1).Ammo == 100);
    CHECK(Ship(Game, 1).Fuel == 0);
}

void RivalColonizationWithoutFuel()
{
    auto Game = NewCampaign(9);
    const int32_t Home = Ship(Game, 4).SystemId;
    const auto Reachable = Game.GetReachableSystemIds(1, Home);
    const auto HasColonizableNeighbor = std::any_of(Game.GetState().Planets.begin(), Game.GetState().Planets.end(),
                                                   [&](const auto& Planet) {
        return Planet.OwnerEmpireId == -1 && !Planet.bDestroyed
            && std::find(Reachable.begin(), Reachable.end(), Planet.SystemId) != Reachable.end()
            && Game.GetColonyClassRequirement(Planet.Id) <= Game.GetEffectiveStat(1, "kolonieKlasse", -1);
    });
    CHECK(HasColonizableNeighbor);
    for (auto& Planet : State(Game).Planets)
    {
        if (Planet.SystemId != Home || Planet.OwnerEmpireId != -1) continue;
        Planet.TypeId = 2;
        Planet.Climate = 0;
    }
    Ship(Game, 4).Fuel = 0;
    CHECK(Game.SetEmpireAI(1, true));
    Game.AdvanceTicks(FPaxCampaign::EconomyPeriodTicks);
    CHECK(Ship(Game, 4).TransitTicks > 0);
    CHECK(Ship(Game, 4).DestinationSystemId != Home);
    CHECK(Ship(Game, 4).Fuel == 0);
}
}

int main()
{
    try
    {
        DirectOrdersWithoutFuel();
        LegacyFlightOrdersDoNotSpendFuelOrRequireHopPlanning();
        UpgradeInFlight();
        EarlierFormatsAndAmmunition();
        ResupplyOnlyAffectsAmmunition();
        RivalColonizationWithoutFuel();
        std::cout << "PASS direct move, system navigation, migration, ammo supply, and AI travel without fuel\n";
        return 0;
    }
    catch (const std::exception& Error)
    {
        std::cerr << "FAIL free travel: " << Error.what() << '\n';
        return 1;
    }
}

