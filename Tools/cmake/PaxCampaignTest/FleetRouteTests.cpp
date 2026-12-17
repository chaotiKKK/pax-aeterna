#include "FPaxCampaign.h"

#include <algorithm>
#include <array>
#include <iostream>
#include <stdexcept>
#include <utility>

#define CHECK(Value) do { if (!(Value)) throw std::runtime_error(#Value); } while (false)

namespace
{
constexpr int32_t Slot = 1;
constexpr int32_t First = 2;
constexpr int32_t Second = 6;

FPaxCampaign Campaign(int32_t Format = 8)
{
    FPaxCampaignSetup Setup;
    Setup.PlayerRace.PresetId = 2;
    Setup.bExpandedCatalog = true;
    Setup.PhysicalWorldVersion = 1;
    Setup.CombatFeedbackVersion = 1;
    Setup.ResearchPacingVersion = 1;
    Setup.SalvageVersion = Format >= 7 ? 1 : 0;
    Setup.FleetRoutingVersion = Format >= 8 ? 1 : 0;

    FPaxCampaign Game;
    CHECK(Game.NewGame(Setup));
    CHECK(Game.SetEmpireAI(1, false));
    FPaxCampaignCommand Assign;
    Assign.Kind = EPaxCampaignCommandKind::FleetAssign;
    Assign.DefinitionId = Slot;
    Assign.ShipIds = {1, 2};
    CHECK(Game.ApplyCommand(Assign));
    return Game;
}

FPaxCampaignCommand Order(EPaxCampaignCommandKind Kind)
{
    FPaxCampaignCommand Command;
    Command.Kind = Kind;
    Command.DefinitionId = Slot;
    if (Kind == EPaxCampaignCommandKind::FleetRouteSet)
    {
        Command.WaypointSystemIds = {First, Second};
        Command.ShipIds = {2, 1}; // Admission accepts the selected roster in any order.
    }
    return Command;
}

const auto& CurrentRoute(const FPaxCampaign& Game)
{
    const auto* Fleet = Game.GetFleet(0, Slot);
    CHECK(Fleet);
    return Fleet->Route;
}

FPaxCampaignShip& Ship(FPaxCampaign& Game, int32_t Id)
{
    const auto* Result = Game.FindShip(Id);
    CHECK(Result);
    return const_cast<FPaxCampaignShip&>(*Result);
}

FPaxCampaign Restore(const FPaxCampaign& Game, int32_t Format = 8)
{
    CHECK(Game.ValidateState());
    const auto Bytes = Game.Serialize();
    (void)Format;
    CHECK(Bytes.at(8) == FPaxCampaign::CombatTelemetryFormatVersion);
    FPaxCampaign Loaded;
    CHECK(FPaxCampaign::Deserialize(Bytes, Loaded));
    CHECK(Loaded.Serialize() == Bytes);
    return Loaded;
}

FPaxCampaignTravelPreview LegQuote(const FPaxCampaign& Game, int32_t Destination)
{
    FPaxCampaignCommand Move;
    Move.Kind = EPaxCampaignCommandKind::Move;
    Move.ShipIds = {1, 2};
    Move.DestinationSystemId = Destination;
    const auto Quote = Game.PreviewTravel(Move);
    CHECK(Quote.Result);
    CHECK(Quote.Ships.size() == 2);
    CHECK(Quote.Ships[0].TransitTicks != Quote.Ships[1].TransitTicks);
    return Quote;
}

void Start(FPaxCampaign& Game)
{
    const auto Before = Game.Serialize();
    const auto Command = Order(EPaxCampaignCommandKind::FleetRouteSet);
    CHECK(Game.CanCommand(Command));
    CHECK(Game.Serialize() == Before);
    CHECK(Game.ApplyCommand(Command));
    CHECK(!Ship(Game, 1).TransitTicks && !Ship(Game, 2).TransitTicks);
}

void TwoStaggeredLegs()
{
    auto Game = Campaign();
    const auto FirstLeg = LegQuote(Game, First);
    Start(Game);
    Game.AdvanceTicks(1);

    CHECK(CurrentRoute(Game).bLegInProgress);
    CHECK(CurrentRoute(Game).NextWaypointIndex == 0);
    for (const auto& Quote : FirstLeg.Ships)
    {
        CHECK(Ship(Game, Quote.ShipId).TransitTicks == Quote.TransitTicks);
        CHECK(Ship(Game, Quote.ShipId).Fuel == Quote.FuelAfter);
    }

    auto Loaded = Restore(Game);
    Game.AdvanceTicks(FirstLeg.SlowestTransitTicks - 1);
    Loaded.AdvanceTicks(FirstLeg.SlowestTransitTicks - 1);
    CHECK(Game.StateHash() == Loaded.StateHash());
    CHECK(CurrentRoute(Game).NextWaypointIndex == 0);
    CHECK((Ship(Game, 1).SystemId == First) != (Ship(Game, 2).SystemId == First));
    CHECK(Ship(Game, 1).TransitTicks + Ship(Game, 2).TransitTicks == 1);

    auto AtRally = Game;
    CHECK(AtRally.ApplyCommand(Order(EPaxCampaignCommandKind::FleetRouteCancel)));
    AtRally.AdvanceTicks(1);
    const auto SecondLeg = LegQuote(AtRally, Second);
    Game.AdvanceTicks(1);
    Loaded.AdvanceTicks(1);
    CHECK(Game.StateHash() == Loaded.StateHash());
    CHECK(CurrentRoute(Game).bLegInProgress);
    CHECK(CurrentRoute(Game).NextWaypointIndex == 1);
    CHECK(CurrentRoute(Game).LastRallySystemId == First);
    for (const auto& Quote : SecondLeg.Ships)
    {
        CHECK(Ship(Game, Quote.ShipId).SystemId == First);
        CHECK(Ship(Game, Quote.ShipId).DestinationSystemId == Second);
        CHECK(Ship(Game, Quote.ShipId).TransitTicks == Quote.TransitTicks);
        CHECK(Ship(Game, Quote.ShipId).Fuel == Quote.FuelAfter);
    }

    Game.AdvanceTicks(SecondLeg.SlowestTransitTicks);
    Loaded.AdvanceTicks(SecondLeg.SlowestTransitTicks);
    CHECK(Game.StateHash() == Loaded.StateHash());
    CHECK(CurrentRoute(Game).Waypoints.empty());
    CHECK(Ship(Game, 1).SystemId == Second && !Ship(Game, 1).TransitTicks);
    CHECK(Ship(Game, 2).SystemId == Second && !Ship(Game, 2).TransitTicks);
    Restore(Game);
}

void EmptyFuelNeverBlocksAFlight()
{
    auto Game = Campaign();
    Ship(Game, 1).Fuel = 0;
    Ship(Game, 2).Fuel = 0;
    CHECK(Game.GetTravelFuelCost(1) == 0);
    CHECK(Game.GetTravelFuelCost(2) == 0);
    const auto FirstLeg = LegQuote(Game, First);
    CHECK(FirstLeg.TotalFuelCost == 0);
    for (const auto& Quote : FirstLeg.Ships) { CHECK(Quote.FuelBefore == 0 && Quote.FuelAfter == 0); }
    Start(Game);
    Game.AdvanceTicks(FirstLeg.SlowestTransitTicks + 1);
    auto Loaded = Restore(Game);
    CHECK(CurrentRoute(Game).NextWaypointIndex == 1);
    CHECK(CurrentRoute(Game).LastRallySystemId == First);
    CHECK(CurrentRoute(Loaded).bLegInProgress);
    CHECK(CurrentRoute(Game).StopReason == EPaxFleetRouteStopReason::None);
    int32_t SecondLegTicks = 0;
    for (const int32_t Id : {1, 2})
    {
        CHECK(Ship(Game, Id).DestinationSystemId == Second);
        CHECK(Ship(Game, Id).Fuel == 0);
        SecondLegTicks = std::max(SecondLegTicks, Ship(Game, Id).TransitTicks);
    }
    CHECK(SecondLegTicks > 0);
    Game.AdvanceTicks(SecondLegTicks);
    Loaded.AdvanceTicks(SecondLegTicks);
    CHECK(CurrentRoute(Loaded).Waypoints.empty());
    CHECK(CurrentRoute(Game).Waypoints.empty());
    CHECK(Game.StateHash() == Loaded.StateHash());
    CHECK(Ship(Game, 1).SystemId == Second && Ship(Game, 2).SystemId == Second);
    CHECK(Ship(Game, 1).Fuel == 0 && Ship(Game, 2).Fuel == 0);
}

enum class Contact { Hostile, Neutral, InTransit, Destroyed };

void FirstArrivalContact(Contact Presence)
{
    auto Game = Campaign();
    const auto Quote = LegQuote(Game, First);
    auto& Rival = Ship(Game, 3);
    Rival.SystemId = First;
    if (Presence == Contact::Neutral)
        const_cast<FPaxCampaignState&>(Game.GetState()).Relations.front().Level = EPaxCampaignRelation::Contact;
    if (Presence == Contact::InTransit)
    {
        CHECK(Game.DoMove(1, Rival.Id, 1));
        Rival.TransitTicks = Rival.TransitTotalTicks = Quote.SlowestTransitTicks + 5;
    }
    if (Presence == Contact::Destroyed) Rival.Hull = 0;

    Start(Game);
    const auto Earliest = std::min_element(Quote.Ships.begin(), Quote.Ships.end(), [](const auto& A, const auto& B) {
        return A.TransitTicks < B.TransitTicks;
    });
    const int32_t LateShip = Earliest->ShipId == 1 ? 2 : 1;
    Game.AdvanceTicks(1 + Earliest->TransitTicks);
    CHECK(Ship(Game, Earliest->ShipId).SystemId == First);
    CHECK(Ship(Game, LateShip).DestinationSystemId == First && Ship(Game, LateShip).TransitTicks > 0);
    if (Presence == Contact::Hostile)
    {
        CHECK(CurrentRoute(Game).StopReason == EPaxFleetRouteStopReason::EnemyContact);
        CHECK(Ship(Game, Earliest->ShipId).BattleId > 0);
        CHECK(Game.FindBattle(Ship(Game, Earliest->ShipId).BattleId)->SystemId == First);
        auto Loaded = Restore(Game);
        CHECK(!Loaded.CanCommand(Order(EPaxCampaignCommandKind::FleetRouteResume)));
        CHECK(Loaded.ApplyCommand(Order(EPaxCampaignCommandKind::FleetRouteCancel)));
        CHECK(CurrentRoute(Loaded).Waypoints.empty());
        CHECK(Ship(Loaded, LateShip).DestinationSystemId == First && Ship(Loaded, LateShip).TransitTicks > 0);
    }
    else
    {
        CHECK(CurrentRoute(Game).StopReason == EPaxFleetRouteStopReason::None);
        CHECK(!Ship(Game, Earliest->ShipId).BattleId);
        Game.AdvanceTicks(Quote.SlowestTransitTicks - Earliest->TransitTicks);
        CHECK(CurrentRoute(Game).NextWaypointIndex == 1);
        CHECK(Ship(Game, 1).DestinationSystemId == Second && Ship(Game, 2).DestinationSystemId == Second);
    }
}

void ManualOverrideAndAdmission()
{
    auto Game = Campaign();
    const auto Before = Game.StateHash();
    auto Invalid = Order(EPaxCampaignCommandKind::FleetRouteSet);
    Invalid.ShipIds = {1};
    CHECK(!Game.ApplyCommand(Invalid));
    Invalid = Order(EPaxCampaignCommandKind::FleetRouteSet);
    Invalid.WaypointSystemIds = {First, First};
    CHECK(!Game.ApplyCommand(Invalid));
    Invalid.WaypointSystemIds = {First};
    CHECK(!Game.ApplyCommand(Invalid));
    CHECK(Game.StateHash() == Before);

    const auto Quote = LegQuote(Game, First);
    Start(Game);
    Game.AdvanceTicks(1);
    FPaxCampaignCommand Manual;
    Manual.Kind = EPaxCampaignCommandKind::Navigate;
    const auto FirstArrival = std::min_element(Quote.Ships.begin(), Quote.Ships.end(), [](const auto& A, const auto& B) {
        return A.TransitTicks < B.TransitTicks;
    });
    Manual.ShipId = FirstArrival->ShipId;
    Manual.DestinationSystemId = First;
    Manual.X = 123;
    Manual.Y = -456;
    const auto InTransit = Game.StateHash();
    CHECK(!Game.ApplyCommand(Manual));
    CHECK(Game.StateHash() == InTransit);

    Game.AdvanceTicks(FirstArrival->TransitTicks);
    CHECK(Game.CanCommand(Manual));
    CHECK(!CurrentRoute(Game).Waypoints.empty());
    const int32_t Other = Manual.ShipId == 1 ? 2 : 1;
    const auto RemainingTransit = Ship(Game, Other).TransitTicks;
    CHECK(RemainingTransit > 0);
    CHECK(Game.ApplyCommand(Manual));
    CHECK(Ship(Game, Manual.ShipId).OrderKind == EPaxCampaignOrderKind::Navigate);
    CHECK(CurrentRoute(Game).Waypoints.empty());
    CHECK(Ship(Game, Other).TransitTicks == RemainingTransit && Ship(Game, Other).DestinationSystemId == First);
    Game.AdvanceTicks(1200);
    CHECK(Ship(Game, 1).SystemId == First && Ship(Game, 2).SystemId == First);
    CHECK(Ship(Game, Manual.ShipId).LocalX == Manual.X && Ship(Game, Manual.ShipId).LocalY == Manual.Y);
}

void IndependentFleetSlots()
{
    auto Game = Campaign();
    FPaxCampaignCommand Assign;
    Assign.Kind = EPaxCampaignCommandKind::FleetAssign;
    Assign.DefinitionId = 2;
    Assign.ShipIds = {2};
    CHECK(Game.ApplyCommand(Assign));
    for (const int32_t Number : {1, 2})
    {
        auto Route = Order(EPaxCampaignCommandKind::FleetRouteSet);
        Route.DefinitionId = Number;
        Route.ShipIds = {Number};
        CHECK(Game.ApplyCommand(Route));
    }
    Game.AdvanceTicks(1);
    for (const int32_t Number : {1, 2})
    {
        CHECK(Game.GetFleet(0, Number)->Route.bLegInProgress);
        CHECK(Ship(Game, Number).DestinationSystemId == First && Ship(Game, Number).TransitTicks > 0);
    }
    auto Loaded = Restore(Game);
    Loaded.AdvanceTicks(1200);
    for (const int32_t Number : {1, 2})
    {
        CHECK(Game.GetFleet(0, Number)->ShipIds == std::vector<int32_t>{Number});
        CHECK(Loaded.GetFleet(0, Number)->Route.Waypoints.empty());
        CHECK(Ship(Loaded, Number).SystemId == Second);
    }
}

void EarlierProfilesReplay()
{
    std::array<FPaxCampaign, 3> Profiles{Campaign(6), Campaign(7), Campaign(8)};
    const auto Route = Order(EPaxCampaignCommandKind::FleetRouteSet);
    for (int32_t Format : {6, 7, 8})
    {
        auto& Game = Profiles[Format - 6];
        const auto StartBytes = Game.Serialize();
        if (Format < 8)
        {
            CHECK(!Game.CanCommand(Route));
            CHECK(!Game.ApplyCommand(Route));
            CHECK(Game.Serialize() == StartBytes);
        }

        auto Loaded = Restore(Game, Format);
        FPaxCampaignCommand Move;
        Move.Kind = EPaxCampaignCommandKind::Move;
        Move.ShipIds = {1, 2};
        Move.DestinationSystemId = First;
        CHECK(Game.ApplyCommand(Move));
        CHECK(Loaded.ApplyCommand(Move));
        Game.AdvanceTicks(120);
        Loaded.AdvanceTicks(120);
        CHECK(Game.Serialize() == Loaded.Serialize());
        CHECK(Ship(Game, 1).SystemId == First && Ship(Game, 2).SystemId == First);
    }
    for (const int32_t Id : {1, 2})
    {
        CHECK(Ship(Profiles[0], Id).Fuel == Ship(Profiles[1], Id).Fuel);
        CHECK(Ship(Profiles[1], Id).Fuel == Ship(Profiles[2], Id).Fuel);
    }
}
}

int main()
{
    try
    {
        TwoStaggeredLegs();
        EmptyFuelNeverBlocksAFlight();
        FirstArrivalContact(Contact::Hostile);
        FirstArrivalContact(Contact::Neutral);
        FirstArrivalContact(Contact::InTransit);
        FirstArrivalContact(Contact::Destroyed);
        ManualOverrideAndAdmission();
        IndependentFleetSlots();
        EarlierProfilesReplay();
        std::cout << "PASS two staggered legs without fuel, early contacts, resume/cancel compatibility and formats 6-8\n";
        return 0;
    }
    catch (const std::exception& Error)
    {
        std::cerr << "FAIL fleet route: " << Error.what() << '\n';
        return 1;
    }
}

