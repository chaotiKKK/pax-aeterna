#include "FPaxCampaign.h"
#include <algorithm>
#include <iostream>
#include <stdexcept>

namespace
{
constexpr int32_t Player = 0;
constexpr int32_t Rival = 1;
// Give the AI's 20-minute attack phase time to reach the player by successive jumps.
constexpr uint64_t ObservationLimit = static_cast<uint64_t>(25 * 60 / FPaxCampaign::TickSeconds);

void Require(bool Value, const char* Message)
{
    if (!Value) throw std::runtime_error(Message);
}

void Require(const FPaxCampaignResult& Result)
{
    Require(Result.Ok(), Result.Message.c_str());
}

struct OrderObservation
{
    uint64_t Tick = 0;
    int32_t EntityId = 0;
    int32_t SystemId = 0;
    int32_t DestinationSystemId = 0;
};

struct OpeningTimeline
{
    uint64_t EventCursor = 0;
    int32_t ProducedHullId = 0;
    bool ProducedArmedShip = false;
    OrderObservation Research, Construction, ShipProduction, Sortie;
    FPaxCampaignEvent Colony, ResearchFinished, ConstructionFinished, ShipFinished, Arrival, Contact;
};

bool HasShipWeapon(const FPaxCampaign& Game, const FPaxCampaignShip& Ship)
{
    const auto* Design = Game.FindDesign(Ship.DesignId, Ship.DesignRevision);
    return Design && std::any_of(Design->ModuleIds.begin(), Design->ModuleIds.end(), [](int32_t Id) {
        const auto* Module = FPaxCampaignCatalog::Module(Id);
        return Module && Module->Kind == EPaxCampaignModuleKind::Weapon && Module->Family != "bombardement";
    });
}

bool IsRivalBattle(const FPaxCampaign& Game, int32_t BattleId)
{
    const auto* Battle = Game.FindBattle(BattleId);
    if (!Battle || !Battle->bActive) return false;
    bool HasPlayer = false;
    bool HasRival = false;
    for (const auto ShipId : Battle->ShipIds)
    {
        const auto* Ship = Game.FindShip(ShipId);
        if (!Ship) continue;
        HasPlayer |= Ship->OwnerEmpireId == Player;
        HasRival |= Ship->OwnerEmpireId == Rival;
    }
    return HasPlayer && HasRival;
}

void ObserveOpening(const FPaxCampaign& Game, OpeningTimeline& Timeline)
{
    const auto& State = Game.GetState();
    const int32_t TechId = Game.FindEmpire(Rival)->ResearchTechId;
    if (!Timeline.Research.Tick && TechId) Timeline.Research = {State.Tick, TechId};
    for (const auto& Job : State.Jobs)
    {
        if (Job.OwnerEmpireId != Rival) continue;
        if (!Timeline.Construction.Tick && Job.Kind == EPaxCampaignJobKind::Building)
            Timeline.Construction = {State.Tick, Job.Id};
        if (!Timeline.ShipProduction.Tick && Job.Kind == EPaxCampaignJobKind::Ship)
            Timeline.ShipProduction = {State.Tick, Job.Id};
    }
    if (!Timeline.Sortie.Tick)
    {
        const auto Sortie = std::find_if(State.Ships.begin(), State.Ships.end(), [&](const auto& Ship) {
            return Ship.OwnerEmpireId == Rival && Ship.Hull > 0 && Ship.TransitTicks > 0 && HasShipWeapon(Game, Ship);
        });
        if (Sortie != State.Ships.end())
            Timeline.Sortie = {State.Tick, Sortie->Id, Sortie->SystemId, Sortie->DestinationSystemId};
    }

    const auto Event = std::upper_bound(State.Events.begin(), State.Events.end(), Timeline.EventCursor,
        [](uint64_t Cursor, const auto& Entry) { return Cursor < Entry.Sequence; });
    for (auto It = Event; It != State.Events.end(); ++It)
    {
        Timeline.EventCursor = It->Sequence;
        if (!Timeline.Contact.Tick && It->Kind == EPaxCampaignEventKind::BattleStarted && IsRivalBattle(Game, It->EntityId))
            Timeline.Contact = *It;
        if (It->EmpireId != Rival) continue;
        if (!Timeline.Colony.Tick && It->Kind == EPaxCampaignEventKind::Colonized)
            Timeline.Colony = *It;
        if (!Timeline.ResearchFinished.Tick && It->Kind == EPaxCampaignEventKind::ResearchCompleted && It->EntityId == Timeline.Research.EntityId)
            Timeline.ResearchFinished = *It;
        if (!Timeline.ConstructionFinished.Tick && It->Kind == EPaxCampaignEventKind::BuildingCompleted && It->JobId == Timeline.Construction.EntityId)
            Timeline.ConstructionFinished = *It;
        if (!Timeline.ShipFinished.Tick && It->Kind == EPaxCampaignEventKind::ShipCompleted && It->JobId == Timeline.ShipProduction.EntityId)
        {
            Timeline.ShipFinished = *It;
            const auto* Ship = Game.FindShip(It->EntityId);
            if (const auto* Design = Ship ? Game.FindDesign(Ship->DesignId, Ship->DesignRevision) : nullptr)
            {
                Timeline.ProducedHullId = Design->HullId;
                Timeline.ProducedArmedShip = Ship->OwnerEmpireId == Rival && HasShipWeapon(Game, *Ship);
            }
        }
        if (!Timeline.Arrival.Tick && It->Kind == EPaxCampaignEventKind::Arrived && It->EntityId == Timeline.Sortie.EntityId)
            Timeline.Arrival = *It;
    }
}

FPaxCampaignEvent AdvanceToContact(FPaxCampaign& Game)
{
    OpeningTimeline Timeline;
    if (!Game.GetState().Events.empty()) Timeline.EventCursor = Game.GetState().Events.back().Sequence;
    while (!Timeline.Contact.Tick && Game.GetState().Tick < ObservationLimit)
    {
        Game.AdvanceTicks(1);
        ObserveOpening(Game, Timeline);
    }
    Require(Timeline.Contact.Tick > 0, "defence or interception makes contact in the monitored opening");
    return Timeline.Contact;
}

void TestOpening(const FPaxCampaignRace& Race, int32_t SalvageVersion)
{
    FPaxCampaignSetup Setup;
    Setup.Seed = 42;
    Setup.SystemCount = 8;
    Setup.PlayerRace = Race;
    Setup.bExpandedCatalog = true;
    Setup.PhysicalWorldVersion = 1;
    Setup.CombatFeedbackVersion = 1;
    Setup.ResearchPacingVersion = 1;
    Setup.SalvageVersion = SalvageVersion;
    FPaxCampaign Game;
    Require(Game.NewGame(Setup));
    Require(!Game.FindEmpire(Player)->bAI && Game.FindEmpire(Rival)->bAI && Game.IsHostile(Player, Rival),
            "the player faces the live, hostile AI from a normal new game");

    const FPaxCampaign Initial = Game;
    const auto Home = std::find_if(Initial.GetState().Planets.begin(), Initial.GetState().Planets.end(),
        [](const auto& Planet) { return Planet.OwnerEmpireId == Player; });
    const auto Escort = std::find_if(Initial.GetState().Ships.begin(), Initial.GetState().Ships.end(),
        [&](const auto& Ship) { return Ship.OwnerEmpireId == Player && HasShipWeapon(Initial, Ship); });
    Require(Home != Initial.GetState().Planets.end() && Escort != Initial.GetState().Ships.end(),
            "the starting home and escort are available for the defence decision");

    OpeningTimeline Timeline;
    FPaxCampaign DefensiveOpening, InterceptOpening;
    while (!Timeline.Contact.Tick && Game.GetState().Tick < ObservationLimit)
    {
        Game.AdvanceTicks(1);
        ObserveOpening(Game, Timeline);
        if (Timeline.Colony.Tick == Game.GetState().Tick)
        {
            const auto Snapshot = Game.Serialize();
            Require(FPaxCampaign::Deserialize(Snapshot, DefensiveOpening));
            Require(FPaxCampaign::Deserialize(Snapshot, InterceptOpening));
            Require(DefensiveOpening.Serialize() == Snapshot && InterceptOpening.Serialize() == Snapshot,
                    "both responses branch from the save at the rival's first expansion");
        }
        if (Timeline.Sortie.Tick == Game.GetState().Tick)
        {
            FPaxCampaign Replayed = Initial;
            Replayed.AdvanceTicks(static_cast<uint32_t>(Timeline.Sortie.Tick));
            Require(Replayed.Serialize() == Game.Serialize(), "the AI opening reproduces from the same setup");
        }
    }

    Require(Timeline.Contact.Tick > 0 && Timeline.Contact.SystemId == Home->SystemId,
            "the active opponent reaches the home system and initiates real combat against the waiting player");
    const auto* Unsettled = Initial.FindPlanet(Timeline.Colony.EntityId);
    const auto* Colony = Game.FindPlanet(Timeline.Colony.EntityId);
    Require(Timeline.Colony.Tick > 0 && Timeline.Colony.Tick < Timeline.Contact.Tick &&
            Unsettled && Unsettled->OwnerEmpireId < 0 && Colony && Colony->OwnerEmpireId == Rival,
            "the rival commits to and retains a newly settled planet before contact");
    Require(Timeline.Research.Tick > 0 && Timeline.ResearchFinished.Tick > Timeline.Research.Tick &&
            Timeline.ResearchFinished.Tick <= Timeline.Contact.Tick && Game.HasTech(Rival, Timeline.Research.EntityId),
            "the first rival research project starts, finishes and unlocks its actual technology before contact");
    Require(Timeline.Construction.Tick > 0 && Timeline.ConstructionFinished.Tick > Timeline.Construction.Tick &&
            Timeline.ShipProduction.Tick >= Timeline.ConstructionFinished.Tick &&
            Game.HasShipyard(Rival, Timeline.ConstructionFinished.PlanetId),
            "the rival's first completed construction is a yard and enables ship production");
    Require(Timeline.ShipFinished.Tick > Timeline.ShipProduction.Tick && Timeline.ShipFinished.Tick <= Timeline.Contact.Tick &&
            Timeline.ProducedHullId > 0 && Timeline.ProducedArmedShip,
            "the first rival ship order produces a real armed ship before contact");
    Require(Timeline.Sortie.Tick > 0 && Timeline.Arrival.Tick > Timeline.Sortie.Tick &&
            Timeline.Arrival.Tick <= Timeline.Contact.Tick && Timeline.Arrival.SystemId == Timeline.Sortie.DestinationSystemId,
            "the first armed departure arrives at its real destination before or at contact");

    FPaxCampaignCommand Defend;
    Defend.Kind = EPaxCampaignCommandKind::DefendOrbit;
    Defend.EmpireId = Player;
    Defend.PlanetId = Home->Id;
    Defend.ShipIds = {Escort->Id};
    Require(DefensiveOpening.ApplyCommand(Defend));
    Require(DefensiveOpening.FindShip(Escort->Id)->DefensePlanetId == Home->Id, "the defence order holds the home orbit");
    const auto DefenceContact = AdvanceToContact(DefensiveOpening);
    Require(DefenceContact.SystemId == Home->SystemId, "orbital defence fights at home");

    // This seed's opening attack passes through a neutral system one jump from home.
    // Stationing the escort here early tests a different decision than waiting in orbit.
    FPaxCampaignCommand Patrol;
    Patrol.Kind = EPaxCampaignCommandKind::Navigate;
    Patrol.EmpireId = Player;
    Patrol.ShipId = Escort->Id;
    Patrol.DestinationSystemId = Timeline.Sortie.DestinationSystemId;
    Require(InterceptOpening.ApplyCommand(Patrol));
    Require(InterceptOpening.FindShip(Escort->Id)->DestinationSystemId == Timeline.Sortie.DestinationSystemId,
            "the patrol heads to the system on the opening attack route");
    const auto InterceptContact = AdvanceToContact(InterceptOpening);

    const auto* Research = FPaxResearchCatalog::Tech(Timeline.Research.EntityId);
    const auto* Building = FPaxResearchCatalog::Building(Timeline.ConstructionFinished.EntityId);
    const auto* Hull = FPaxCampaignCatalog::Hull(Timeline.ProducedHullId);
    Require(Research && Building && Hull, "the logged opening projects and hull have catalog entries");
    std::cout << (SalvageVersion ? "v7 " : "v6 ") << Game.GetEmpireRaceKey(Player) << " vs " << Game.GetEmpireRaceKey(Rival)
              << " | colony " << Timeline.Colony.EntityId << '@' << Timeline.Colony.Tick
              << " | " << Research->Key << '@' << Timeline.Research.Tick << '-' << Timeline.ResearchFinished.Tick
              << " | " << Building->Key << '@' << Timeline.Construction.Tick << '-' << Timeline.ConstructionFinished.Tick
              << " | " << Hull->Key << (Timeline.ProducedArmedShip ? " (armed)" : " (unarmed)")
              << '@' << Timeline.ShipProduction.Tick << '-' << Timeline.ShipFinished.Tick
              << " | sortie " << Timeline.Sortie.SystemId << "->" << Timeline.Sortie.DestinationSystemId
              << '@' << Timeline.Sortie.Tick << '-' << Timeline.Arrival.Tick
              << " | first battle " << Timeline.Contact.SystemId << '@' << Timeline.Contact.Tick
              << " | defend " << DefenceContact.SystemId << '@' << DefenceContact.Tick
              << " | patrol " << InterceptContact.SystemId << '@' << InterceptContact.Tick << '\n';
    if (SalvageVersion)
        Require(InterceptContact.SystemId == Patrol.DestinationSystemId && InterceptContact.Tick < DefenceContact.Tick,
                "the patrol meets the attacking fleet in the approach system before it reaches home");
    else
        Require(InterceptContact.SystemId == Patrol.DestinationSystemId &&
                InterceptContact.Tick == Timeline.Arrival.Tick && InterceptContact.Tick < DefenceContact.Tick,
                "the v6 replay intercepts the legacy sortie on its arrival tick at the patrol system");
}
}

int main()
{
    bool Passed = true;
    for (const auto& Race : FPaxCampaignCatalog::ExpandedRaces())
    {
        try
        {
            TestOpening(Race, 1);
            if (Race.PresetId == 2) TestOpening(Race, 0);
        }
        catch (const std::exception& Error)
        {
            std::cerr << Race.Name << ": " << Error.what() << '\n';
            Passed = false;
        }
    }
    return Passed ? 0 : 1;
}
