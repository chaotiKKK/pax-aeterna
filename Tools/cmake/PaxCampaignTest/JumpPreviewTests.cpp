#include "FPaxCampaign.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <stdexcept>

namespace
{
void Require(bool Value, const char* Message)
{
    if (!Value) throw std::runtime_error(Message);
}

FPaxCampaign NewCampaign(bool Expanded)
{
    FPaxCampaign Game;
    FPaxCampaignSetup Setup;
    Setup.bExpandedCatalog = Expanded;
    if (Expanded) Setup.PlayerRace.PresetId = 2;
    Require(Game.NewGame(Setup).Ok(), "campaign starts");
    return Game;
}

void MatchAcceptedCommand(const FPaxCampaign& Game, const FPaxCampaignCommand& Command,
                         const FPaxCampaignTravelPreview& Preview)
{
    FPaxCampaign Executed = Game;
    const auto Result = Executed.ApplyCommand(Command);
    Require(Preview.Result.Ok() && Result.Ok(), Result.Message.c_str());
    Require(Preview.Result.EntityId == Result.EntityId, "preview returns the actual command's result");
    Require(Preview.Ships.size() == (Command.ShipIds.empty() ? 1 : Command.ShipIds.size()),
            "every ship has a quote");

    int32_t FuelCost = 0;
    int32_t Slowest = 0;
    for (const auto& Quote : Preview.Ships)
    {
        const auto* Before = Game.FindShip(Quote.ShipId);
        const auto* After = Executed.FindShip(Quote.ShipId);
        Require(Before && After, "quoted ship exists before and after execution");
        Require(Quote.OriginSystemId == Before->SystemId, "origin uses the ship's actual system");
        const int32_t Destination = After->TransitTicks ? After->DestinationSystemId : After->SystemId;
        Require(Quote.DestinationSystemId == Destination, "preview uses the executed destination");
        const auto* OriginSystem = Game.FindSystem(Before->SystemId);
        const auto* DestinationSystem = Game.FindSystem(Destination);
        Require(Quote.Distance == std::hypot(OriginSystem->X - DestinationSystem->X,
                                            OriginSystem->Y - DestinationSystem->Y), "preview uses galactic distance");
        Require(Quote.FuelBefore == Before->Fuel && Quote.FuelAfter == After->Fuel &&
                Quote.FuelCost == Before->Fuel - After->Fuel, "fuel matches the executed order");
        Require(Quote.TransitTicks == After->TransitTicks, "departure delay is part of the jump duration");
        Require(Quote.bSuppliedAtOrigin == Game.IsShipSupplied(Quote.ShipId), "origin supply uses current rules");
        FuelCost += Quote.FuelCost;
        Slowest = std::max(Slowest, Quote.TransitTicks);
    }
    Require(Preview.TotalFuelCost == FuelCost && Preview.SlowestTransitTicks == Slowest,
            "fleet totals reflect every ship");
    Require(Preview.EnergyBefore == Game.FindEmpire(Command.EmpireId)->Stock.Energy &&
            Preview.TotalEnergyCost == Preview.EnergyBefore - Executed.FindEmpire(Command.EmpireId)->Stock.Energy,
            "energy is the authoritative stock delta");
}

void MatchRejectedCommand(FPaxCampaign& Game, const FPaxCampaignCommand& Command, EPaxCampaignError Expected)
{
    const auto Before = Game.Serialize();
    const auto Preview = Game.PreviewTravel(Command);
    const auto Can = Game.CanCommand(Command);
    const auto Applied = Game.ApplyCommand(Command);
    if(!(Can.Error == Expected && Applied.Error == Expected && Preview.Result.Error == Expected))
        throw std::runtime_error("rejection mismatch expected="+std::to_string((int)Expected)+" can="+std::to_string((int)Can.Error)+"("+Can.Message+") applied="+std::to_string((int)Applied.Error)+"("+Applied.Message+") preview="+std::to_string((int)Preview.Result.Error)+"("+Preview.Result.Message+")");
    Require(Can.Error == Expected && Applied.Error == Expected && Preview.Result.Error == Expected,
            "admission, preview and execution report the same rejection");
    Require(Can.Message == Applied.Message && Applied.Message == Preview.Result.Message,
            "rejected preview preserves the command explanation");
    Require(Preview.Ships.empty() && !Preview.TotalFuelCost && !Preview.SlowestTransitTicks && !Preview.TotalEnergyCost,
            "a rejected group has no partial quotes or totals");
    Require(Game.Serialize() == Before, "preview and rejected orders preserve the whole snapshot");
}

void TestExpandedFleet()
{
    FPaxCampaign Game = NewCampaign(true);
    const auto Origin = Game.FindShip(1)->SystemId;
    const auto Reachable = Game.GetReachableSystemIds(0, Origin);
    Require(!Reachable.empty(), "expanded start has a valid jump");
    FPaxCampaignCommand Command;
    Command.Kind = EPaxCampaignCommandKind::Move;
    Command.ShipId = 2;
    Command.DestinationSystemId = Reachable.front();
    const auto Single = Game.PreviewTravel(Command);
    MatchAcceptedCommand(Game, Command, Single);
    Require(Single.TotalFuelCost == 0 && Single.SlowestTransitTicks > 0, "expanded jump costs transit time but no fuel");
    Require(Single.Ships.front().FuelBefore > 0 && Single.Ships.front().FuelAfter == Single.Ships.front().FuelBefore,
            "expanded jump leaves the fuel stock unchanged");
    Require(Single.Ships.front().bSuppliedAtOrigin, "the inhabited home system supplies the ships");
    Require(!Single.Ships.front().bDestinationHasSupply, "the selected frontier system has no supply");

    Command.ShipIds = {2, 1};
    const auto Before = Game.Serialize();
    const auto Fleet = Game.PreviewTravel(Command);
    Require(Game.Serialize() == Before, "fleet preview does not schedule a real departure");
    MatchAcceptedCommand(Game, Command, Fleet);
    Require(Fleet.Ships[0].ShipId == 1 && Fleet.Ships[1].ShipId == 2, "fleet uses authoritative formation order");
    Require(Fleet.Ships[1].TransitTicks == Single.Ships[0].TransitTicks + 4, "formation capacity delays the second ship");

    auto Navigate = Command;
    Navigate.Kind = EPaxCampaignCommandKind::Navigate;
    const auto Navigation = Game.PreviewTravel(Navigate);
    MatchAcceptedCommand(Game, Navigate, Navigation);
    Require(Navigation.Ships[1].TransitTicks == Single.Ships[0].TransitTicks,
            "galaxy navigation uses its own order path without the direct move delay");

    FPaxCampaign Arrival = Game;
    Require(Arrival.ApplyCommand(Command).Ok(), "fleet starts its actual jump");
    Arrival.AdvanceTicks(Fleet.SlowestTransitTicks - 1);
    const auto Last = std::max_element(Fleet.Ships.begin(), Fleet.Ships.end(), [](const auto& A, const auto& B) {
        return A.TransitTicks < B.TransitTicks;
    });
    Require(Arrival.FindShip(Last->ShipId)->TransitTicks == 1,
            "at one tick before its predicted arrival the last ship is in transit");
    Arrival.AdvanceTicks(1);
    for (const auto& Quote : Fleet.Ships)
    {
        const auto* Arrived = Arrival.FindShip(Quote.ShipId);
        Require(!Arrived->TransitTicks && Arrived->SystemId == Quote.DestinationSystemId,
                "all ships reach their predicted destination on schedule");
        Require(Arrival.IsShipSupplied(Quote.ShipId) == Quote.bDestinationHasSupply,
                "arrival at an unchanged frontier matches the supply estimate");
    }

    FPaxCampaign Supplied = Game;
    auto& Planets = const_cast<FPaxCampaignState&>(Supplied.GetState()).Planets;
    auto Depot = std::find_if(Planets.begin(), Planets.end(), [&](const auto& Planet) {
        return Planet.SystemId == Command.DestinationSystemId && !Planet.bDestroyed;
    });
    Require(Depot != Planets.end(), "destination has a location for the colony fixture");
    Depot->OwnerEmpireId = Command.EmpireId;
    Supplied.InvalidateDerivedStats();
    const auto WithSupply = Supplied.PreviewTravel(Command);
    Require(WithSupply.Result.Ok() && WithSupply.Ships[0].bDestinationHasSupply && WithSupply.Ships[1].bDestinationHasSupply,
            "a colony supplies the destination for the entire fleet");

    Command.ShipIds = {2, 9999};
    MatchRejectedCommand(Game, Command, EPaxCampaignError::NotOwner);
    Command.ShipIds = {2, 2};
    MatchRejectedCommand(Game, Command, EPaxCampaignError::InvalidTarget);

    auto& Ships = const_cast<FPaxCampaignState&>(Game.GetState()).Ships;
    auto Depleted = std::find_if(Ships.begin(), Ships.end(), [](const auto& Ship) { return Ship.Id == 2; });
    Require(Depleted != Ships.end(), "ship for empty fuel fixture exists");
    Depleted->Fuel = 0;
    Command.ShipIds = {2};
    const auto EmptyFuel = Game.PreviewTravel(Command);
    MatchAcceptedCommand(Game, Command, EmptyFuel);
    Require(EmptyFuel.TotalFuelCost == 0 && EmptyFuel.Ships.front().FuelBefore == 0 &&
            EmptyFuel.Ships.front().FuelAfter == 0, "empty fuel does not block current free travel");
    Command.ShipIds = {1, 2};

    const auto& Systems = Game.GetState().Systems;
    const auto OutOfRange = std::find_if(Systems.begin(), Systems.end(), [&](const auto& System) {
        return System.Id != Origin && std::find(Reachable.begin(), Reachable.end(), System.Id) == Reachable.end();
    });
    Require(OutOfRange != Systems.end(), "expanded start has a system beyond initial jump range");
    Command.DestinationSystemId = OutOfRange->Id;
    MatchRejectedCommand(Game, Command, EPaxCampaignError::NoRoute);
}

void TestLocalAndRemotePlanets()
{
    FPaxCampaign Game = NewCampaign(false);
    FPaxCampaignCommand Command;
    Command.Kind = EPaxCampaignCommandKind::Navigate;
    Command.ShipId = 1;
    const auto Origin = Game.FindShip(Command.ShipId)->SystemId;
    for (const bool Local : {true, false})
    {
        const auto& Planets = Game.GetState().Planets;
        const auto Target = std::find_if(Planets.begin(), Planets.end(), [&](const auto& Planet) {
            return (Planet.SystemId == Origin) == Local;
        });
        Require(Target != Planets.end(), "there are local and remote planets");
        Command.PlanetId = Target->Id;
        const auto Before = Game.Serialize();
        const auto Preview = Game.PreviewTravel(Command);
        Require(Game.Serialize() == Before, "planet preview leaves navigation untouched");
        MatchAcceptedCommand(Game, Command, Preview);
        Require(Preview.Ships[0].DestinationSystemId == Target->SystemId, "planet resolves its own system");
        Require((Preview.SlowestTransitTicks == 0) == Local, "local navigation has no jump duration");
        Require(Preview.TotalFuelCost == 0, "legacy movement does not consume fuel");
    }

    Command.DestinationSystemId = Origin;
    MatchRejectedCommand(Game, Command, EPaxCampaignError::InvalidTarget);
}
}

int main()
{
    try
    {
        TestExpandedFleet();
        TestLocalAndRemotePlanets();
        std::cout << "Travel previews match authoritative fleet orders.\n";
        return 0;
    }
    catch (const std::exception& Error)
    {
        std::cerr << Error.what() << '\n';
        return 1;
    }
}
