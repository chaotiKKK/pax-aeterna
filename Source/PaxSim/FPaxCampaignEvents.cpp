#include "FPaxCampaignInternal.h"

#include <algorithm>
#include <string>

using namespace PaxCampaignInternal;

namespace
{
uint64_t Mix64(uint64_t Value)
{
    Value += 0x9e3779b97f4a7c15ull;
    Value = (Value ^ (Value >> 30)) * 0xbf58476d1ce4e5b9ull;
    Value = (Value ^ (Value >> 27)) * 0x94d049bb133111ebull;
    return Value ^ (Value >> 31);
}

uint64_t SeedBits(int32_t Seed)
{
    return static_cast<uint64_t>(static_cast<int64_t>(Seed));
}

int32_t ClampDelta(int32_t Have, int32_t Delta, int32_t Minimum, int32_t Maximum)
{
    const int64_t Next = std::clamp<int64_t>(static_cast<int64_t>(Have) + Delta, Minimum, Maximum);
    return static_cast<int32_t>(Next - Have);
}

const FPaxCampaignRelation* FindPairRelation(const FPaxCampaignState& State, int32_t EmpireA, int32_t EmpireB)
{
    for (const auto& Relation : State.Relations)
        if ((Relation.EmpireA == EmpireA && Relation.EmpireB == EmpireB)
            || (Relation.EmpireB == EmpireA && Relation.EmpireA == EmpireB)) { return &Relation; }
    return nullptr;
}

FPaxCampaignRelation* FindPairRelation(FPaxCampaignState& State, int32_t EmpireA, int32_t EmpireB)
{
    for (auto& Relation : State.Relations)
        if ((Relation.EmpireA == EmpireA && Relation.EmpireB == EmpireB)
            || (Relation.EmpireB == EmpireA && Relation.EmpireA == EmpireB)) { return &Relation; }
    return nullptr;
}

const FPaxCampaignPlanet* FindHomePlanet(const FPaxCampaignState& State, int32_t EmpireId)
{
    const FPaxCampaignPlanet* Home = nullptr;
    for (const auto& Planet : State.Planets)
    {
        if (Planet.OwnerEmpireId != EmpireId || Planet.bDestroyed) { continue; }
        if (!Home || Planet.Id < Home->Id) { Home = &Planet; }
    }
    return Home;
}

FPaxCampaignPlanet* FindHomePlanet(FPaxCampaignState& State, int32_t EmpireId)
{
    FPaxCampaignPlanet* Home = nullptr;
    for (auto& Planet : State.Planets)
    {
        if (Planet.OwnerEmpireId != EmpireId || Planet.bDestroyed) { continue; }
        if (!Home || Planet.Id < Home->Id) { Home = &Planet; }
    }
    return Home;
}

std::vector<FPaxCampaignShip*> SortedOwnedShips(FPaxCampaignState& State, int32_t EmpireId)
{
    std::vector<FPaxCampaignShip*> Ships;
    for (auto& Ship : State.Ships) if (Ship.OwnerEmpireId == EmpireId && Ship.Hull > 0) { Ships.push_back(&Ship); }
    std::sort(Ships.begin(), Ships.end(), [](const auto* A, const auto* B) { return A->Id < B->Id; });
    return Ships;
}

std::vector<const FPaxCampaignShip*> SortedOwnedShips(const FPaxCampaignState& State, int32_t EmpireId)
{
    std::vector<const FPaxCampaignShip*> Ships;
    for (const auto& Ship : State.Ships) if (Ship.OwnerEmpireId == EmpireId && Ship.Hull > 0) { Ships.push_back(&Ship); }
    std::sort(Ships.begin(), Ships.end(), [](const auto* A, const auto* B) { return A->Id < B->Id; });
    return Ships;
}

std::vector<FPaxCampaignJob*> SortedOwnedJobs(FPaxCampaignState& State, int32_t EmpireId)
{
    std::vector<FPaxCampaignJob*> Jobs;
    for (auto& Job : State.Jobs) if (Job.OwnerEmpireId == EmpireId) { Jobs.push_back(&Job); }
    std::sort(Jobs.begin(), Jobs.end(), [](const auto* A, const auto* B) { return A->Id < B->Id; });
    return Jobs;
}

std::vector<const FPaxCampaignJob*> SortedOwnedJobs(const FPaxCampaignState& State, int32_t EmpireId)
{
    std::vector<const FPaxCampaignJob*> Jobs;
    for (const auto& Job : State.Jobs) if (Job.OwnerEmpireId == EmpireId) { Jobs.push_back(&Job); }
    std::sort(Jobs.begin(), Jobs.end(), [](const auto* A, const auto* B) { return A->Id < B->Id; });
    return Jobs;
}

void AddEffectPart(std::vector<std::string>& Parts, const char* Name, int32_t Value, const char* Suffix = "")
{
    if (Value == 0) { return; }
    Parts.push_back(std::string(Name) + (Value > 0 ? " +" : " ") + std::to_string(Value) + Suffix);
}
}

const std::vector<FPaxCampaignDecisionEventDefinition>& FPaxCampaign::DecisionEventDefinitions()
{
    // Aggregate order of FPaxCampaignDecisionEffect:
    // Energy, Alloys, Influence, Relation, Population, Unrest, RepairHull, BuildTicks.
    static const std::vector<FPaxCampaignDecisionEventDefinition> Definitions = {
        {1, "Der Forscherkongress",
         "Die Akademien laden zur Konferenz. Finanzierung und Einfluss stehen zur Wahl.", {
            {1, "Stipendien finanzieren", "Kostet Energie, stiftet Einfluss und beruhigt die Heimatwelt.", {-60, 0, 15, 0, 0, -4, 0, 0}},
            {2, "Militär einbinden", "Bringt Legierungen ein, belastet aber die Beziehung zum Rivalen.", {0, 50, 0, -4, 0, 0, 0, 0}},
        }},
        {2, "Energiespitze im Orbit",
         "Die Reaktoren laufen am Limit. Ein Eingriff kostet jetzt oder sichert später.", {
            {1, "Notreserve anzapfen", "Sofort Energie, aber die Bevölkerung wird unruhig.", {90, 0, 0, 0, 0, 4, 0, 0}},
            {2, "Verbrauch drosseln", "Wenig Energie, Legierungsverlust, etwas weniger Unruhe.", {30, -30, 0, 0, 0, -2, 0, 0}},
            {3, "Wartung entsenden", "Kostet Energie und Legierungen, repariert eigene Schiffe.", {-40, 20, 0, 0, 0, 0, 120, 0}},
        }},
        {3, "Schrottfeld am Rand",
         "Ein alter Konvoi kreuzt die Handelsroute.", {
            {1, "Bergen", "Energie gegen Legierungen tauschen.", {-25, 70, 0, 0, 0, 0, 0, 0}},
            {2, "Sicherheit entsenden", "Stärkt Einfluss und Beziehung.", {0, 0, 12, 4, 0, 0, 0, 0}},
        }},
        {4, "Flüchtlingskonvoi",
         "Mehrere Schiffe bitten um Aufnahme.", {
            {1, "Aufnehmen", "Mehr Bevölkerung, aber Energie und Unruhe steigen.", {-50, 0, 0, 0, 1, 5, 0, 0}},
            {2, "Weiterleiten", "Einflussgewinn, die Beziehung sinkt.", {0, 0, 10, -5, 0, 0, 0, 0}},
            {3, "Versorgen", "Energie gegen Einfluss und Goodwill.", {-30, 0, 18, 0, 0, 0, 0, 0}},
        }},
        {5, "Werft-Sonderprogramm",
         "Die Werften melden freie Kapazität.", {
            {1, "Sonderschicht fahren", "Kostet Energie, bringt Baufortschritt.", {-50, 0, 0, 0, 0, 0, 0, 150}},
            {2, "Kapazität verkaufen", "Legierungen und etwas Goodwill.", {0, 60, 0, 3, 0, 0, 0, 0}},
            {3, "Ausrüstung einlagern", "Legierungen und Einfluss.", {0, 45, 8, 0, 0, 0, 0, 0}},
        }},
        {6, "Grenzpatrouille meldet Kontakt",
         "Ein fremder Verband testet die Sensoren.", {
            {1, "Ruhig bleiben", "Einfluss und Beziehung gewinnen.", {0, 0, 10, 5, 0, 0, 0, 0}},
            {2, "Warnung aussprechen", "Mehr Einfluss, die Beziehung sinkt.", {0, 0, 15, -6, 0, 0, 0, 0}},
            {3, "Schiffe ausbessern", "Kostet Energie, repariert die Flotte.", {-30, 0, 0, 0, 0, 0, 100, 0}},
        }},
        {7, "Kolonieversammlung",
         "Die Bewohner der Heimatwelt fordern Gehör.", {
            {1, "Investieren", "Kostet Energie, bringt Bevölkerung und Ruhe.", {-80, 0, 0, 0, 2, -6, 0, 0}},
            {2, "Appell halten", "Einflussgewinn, aber die Unruhe steigt leicht.", {0, 0, 12, 0, 0, 3, 0, 0}},
            {3, "Ordnung durchsetzen", "Legierungen, aber die Unruhe steigt.", {0, 25, 0, 0, 0, 6, 0, 0}},
        }},
        {8, "Diplomatischer Zwischenfall",
         "Ein Grenzposten des Rivalen wurde beschädigt.", {
            {1, "Entschuldigen und zahlen", "Kostet Energie, hebt die Beziehung.", {-60, 0, 0, 10, 0, 0, 0, 0}},
            {2, "Bestreiten", "Einflussgewinn, die Beziehung sinkt.", {0, 0, 15, -8, 0, 0, 0, 0}},
            {3, "Untersuchung anbieten", "Kostet Einfluss, bringt Legierungen und Goodwill.", {0, 20, -10, 5, 0, 0, 0, 0}},
        }},
        {9, "Handelskarawane",
         "Kaufleute bieten Waren und Nachrichten an.", {
            {1, "Waren kaufen", "Energie gegen Legierungen.", {-50, 80, 0, 0, 0, 0, 0, 0}},
            {2, "Nachrichten kaufen", "Wenig Energie gegen Einfluss.", {-25, 0, 14, 0, 0, 0, 0, 0}},
            {3, "Geleitschutz stellen", "Legierungen gegen Einfluss und Beziehung.", {0, -20, 8, 6, 0, 0, 0, 0}},
        }},
        {10, "Alte Relikte",
         "Ein Bergungstrupp findet Technologie aus früherer Zeit.", {
            {1, "Ausstellen", "Wenig Energie gegen Einfluss.", {-20, 0, 16, 0, 0, 0, 0, 0}},
            {2, "Zerlegen", "Legierungen, die Beziehung sinkt.", {0, 55, 0, -3, 0, 0, 0, 0}},
            {3, "Teilen", "Kostet Einfluss, hebt die Beziehung.", {0, 0, -8, 8, 0, 0, 0, 0}},
        }},
        {11, "Flottenmanöver",
         "Die Offiziere wollen ihre Bereitschaft zeigen.", {
            {1, "Großes Manöver", "Kostet Energie, repariert Schiffe und stiftet Einfluss.", {-45, 0, 5, 0, 0, 0, 140, 0}},
            {2, "Kleine Übung", "Wenig Energie, etwas Goodwill und Ruhe.", {-20, 0, 0, 4, 0, -2, 0, 0}},
        }},
        {12, "Sternenfenster",
         "Die Bahnen öffnen einen günstigen Korridor.", {
            {1, "Vorräte umschlagen", "Energie und Legierungen, kostet Einfluss.", {70, 40, -10, 0, 0, 0, 0, 0}},
            {2, "Werften ankurbeln", "Kostet Energie, bringt Baufortschritt.", {-35, 0, 0, 0, 0, 0, 0, 180}},
            {3, "Bevölkerung evakuieren", "Kostet Energie, bringt Bevölkerung und Ruhe.", {-40, 0, 0, 0, 1, -5, 0, 0}},
        }},
    };
    return Definitions;
}

int32_t FPaxCampaign::FirstDecisionEventTickFor(int32_t Seed)
{
    return static_cast<int32_t>(DecisionEventFirstTick + Mix64(SeedBits(Seed) ^ 0x4456454e5453ull) % DecisionEventFirstTickSpread);
}

uint64_t FPaxCampaign::DecisionEventGapFor(int32_t Seed, int32_t EventId)
{
    const uint64_t Key = SeedBits(Seed) ^ (0x9e3779b97f4a7c15ull * static_cast<uint64_t>(EventId + 1));
    return DecisionEventMinGapTicks + Mix64(Key) % DecisionEventGapSpreadTicks;
}

const FPaxCampaignDecisionEvent* FPaxCampaign::FindDecisionEvent(int32_t EventId) const
{
    for (const auto& Event : State.DecisionEvents)
        if (Event.EventId == EventId) { return &Event; }
    return nullptr;
}

const FPaxCampaignDecisionEvent* FPaxCampaign::FindOpenDecisionEvent() const
{
    if (State.DecisionEvents.empty()) { return nullptr; }
    const auto& Last = State.DecisionEvents.back();
    return Last.ChosenOption == 0 ? &Last : nullptr;
}

const FPaxCampaignDecisionEventDefinition* FPaxCampaign::GetDecisionEventDefinition(int32_t EventId) const
{
    for (const auto& Definition : DecisionEventDefinitions())
        if (Definition.Id == EventId) { return &Definition; }
    return nullptr;
}

FPaxCampaignDecisionPlan FPaxCampaign::BuildDecisionPlan(int32_t EmpireId, const FPaxCampaignDecisionEffect& Nominal) const
{
    FPaxCampaignDecisionPlan Plan;
    const FPaxCampaignEmpire* Empire = nullptr;
    for (const auto& Candidate : State.Empires) if (Candidate.Id == EmpireId) { Empire = &Candidate; break; }
    if (!Empire) { return Plan; }
    auto& Result = Plan.Effect;
    Result.Energy = ClampDelta(Empire->Stock.Energy, Nominal.Energy, 0, MaxStock);
    Result.Alloys = ClampDelta(Empire->Stock.Alloys, Nominal.Alloys, 0, MaxStock);
    Result.Influence = ClampDelta(Empire->Stock.Influence, Nominal.Influence, 0, MaxStock);

    const int32_t Other = EmpireId == 0 ? 1 : 0;
    const auto* Relation = FindPairRelation(State, EmpireId, Other);
    const int32_t RelationBefore = Relation ? Relation->Value : DiplomacyStartValue;
    Result.Relation = ClampDelta(RelationBefore, Nominal.Relation, 0, DiplomacyMaxValue);
    Plan.bRelationUpdate = Result.Relation != 0;
    Plan.RelationValueAfter = RelationBefore + Result.Relation;

    if (const auto* Home = FindHomePlanet(State, EmpireId))
    {
        Result.Population = ClampDelta(Home->Population, Nominal.Population, 1, 1000000);
        Result.Unrest = ClampDelta(Home->Unrest, Nominal.Unrest, 0, 100);
        if (Result.Population != 0 || Result.Unrest != 0) { Plan.HomePlanetId = Home->Id; }
    }

    if (Nominal.RepairHull > 0)
    {
        int32_t Budget = Nominal.RepairHull;
        for (const auto* Ship : SortedOwnedShips(State, EmpireId))
        {
            if (Budget <= 0) { break; }
            const int32_t Room = Ship->MaxHull - Ship->Hull;
            if (Room <= 0) { continue; }
            const int32_t Taken = std::min(Room, Budget);
            if (Taken <= 0) { continue; }
            Plan.Repairs.push_back({Ship->Id, Taken});
            Result.RepairHull += Taken;
            Budget -= Taken;
        }
    }
    if (Nominal.BuildTicks > 0)
    {
        int32_t Budget = Nominal.BuildTicks;
        for (const auto* Job : SortedOwnedJobs(State, EmpireId))
        {
            if (Budget <= 0) { break; }
            const int32_t Room = Job->RemainingTicks - 1;
            if (Room <= 0) { continue; }
            const int32_t Taken = std::min(Room, Budget);
            if (Taken <= 0) { continue; }
            Plan.JobSteps.push_back({Job->Id, Taken});
            Result.BuildTicks += Taken;
            Budget -= Taken;
        }
    }
    return Plan;
}

FPaxCampaignDecisionEffect FPaxCampaign::PreviewDecisionOption(int32_t EventId, int32_t OptionId) const
{
    const auto* Definition = GetDecisionEventDefinition(EventId);
    if (!Definition) { return {}; }
    for (const auto& Option : Definition->Options)
        if (Option.Id == OptionId) { return BuildDecisionPlan(State.PlayerEmpireId, Option.Effect).Effect; }
    return {};
}

std::string FPaxCampaign::FormatDecisionEffect(const FPaxCampaignDecisionEffect& Effect)
{
    std::vector<std::string> Parts;
    AddEffectPart(Parts, "Energie", Effect.Energy);
    AddEffectPart(Parts, "Legierungen", Effect.Alloys);
    AddEffectPart(Parts, "Einfluss", Effect.Influence);
    AddEffectPart(Parts, "Beziehung", Effect.Relation);
    AddEffectPart(Parts, "Bevölkerung", Effect.Population);
    AddEffectPart(Parts, "Unruhe", Effect.Unrest);
    AddEffectPart(Parts, "Hülle", Effect.RepairHull);
    AddEffectPart(Parts, "Baufortschritt", Effect.BuildTicks, " Ticks");
    if (Parts.empty()) { return "Keine Wirkung"; }
    std::string Result;
    for (size_t Index = 0; Index < Parts.size(); ++Index)
    {
        if (Index > 0) { Result += ", "; }
        Result += Parts[Index];
    }
    return Result;
}

FPaxCampaignResult FPaxCampaign::CanDecisionEvent(const FPaxCampaignCommand& C) const
{
    const auto Active = ActiveEmpire(*this, C.EmpireId);
    if (!Active) { return Active; }
    if (State.Setup.DecisionEventsVersion != 1)
        return Fail(EPaxCampaignError::Locked, "Ereignisentscheidungen sind in diesem Profil nicht aktiv.");
    if (C.EmpireId != State.PlayerEmpireId)
        return Fail(EPaxCampaignError::NotOwner, "Nur der Spieler entscheidet Ereignisse.");
    if (GetOutcome(State.PlayerEmpireId) != EPaxCampaignOutcome::Ongoing)
        return Fail(EPaxCampaignError::Locked, "Die Partie ist beendet.");
    const auto* Open = FindOpenDecisionEvent();
    if (!Open) { return Fail(EPaxCampaignError::Locked, "Kein Ereignis wartet auf eine Antwort."); }
    if (C.DefinitionId != Open->EventId)
        return Fail(EPaxCampaignError::InvalidTarget, "Dieses Ereignis ist nicht offen.");
    const auto* Definition = GetDecisionEventDefinition(Open->EventId);
    if (!Definition) { return Fail(EPaxCampaignError::CorruptData, "Unbekanntes Ereignis."); }
    for (const auto& Option : Definition->Options)
        if (Option.Id == C.Revision) { return {}; }
    return Fail(EPaxCampaignError::InvalidTarget, "Unbekannte Ereignis-Antwort.");
}

FPaxCampaignResult FPaxCampaign::DoDecisionEvent(const FPaxCampaignCommand& C)
{
    const auto Valid = CanDecisionEvent(C);
    if (!Valid) { return Valid; }
    auto* Open = State.DecisionEvents.empty() ? nullptr : &State.DecisionEvents.back();
    if (!Open || Open->ChosenOption != 0) { return Fail(EPaxCampaignError::Locked, "Kein Ereignis wartet auf eine Antwort."); }
    const int32_t EventId = Open->EventId;
    const int32_t OptionId = C.Revision;
    const auto* Definition = GetDecisionEventDefinition(EventId);
    const FPaxCampaignDecisionOption* Option = nullptr;
    if (Definition)
        for (const auto& Candidate : Definition->Options)
            if (Candidate.Id == OptionId) { Option = &Candidate; break; }
    if (!Option) { return Fail(EPaxCampaignError::InvalidTarget, "Unbekannte Ereignis-Antwort."); }

    // One calculation feeds both the preview and this application. No second allocation pass.
    const FPaxCampaignDecisionPlan Plan = BuildDecisionPlan(C.EmpireId, Option->Effect);
    const auto& Actual = Plan.Effect;
    auto* Empire = Find(State.Empires, C.EmpireId);
    if (!Empire) { return Fail(EPaxCampaignError::UnknownEmpire, "Unbekanntes Reich."); }
    Empire->Stock.Energy += Actual.Energy;
    Empire->Stock.Alloys += Actual.Alloys;
    Empire->Stock.Influence += Actual.Influence;

    if (Plan.bRelationUpdate)
    {
        const int32_t Other = C.EmpireId == 0 ? 1 : 0;
        auto* Relation = FindPairRelation(State, C.EmpireId, Other);
        if (!Relation)
        {
            FPaxCampaignRelation Fresh;
            Fresh.EmpireA = std::min(C.EmpireId, Other);
            Fresh.EmpireB = std::max(C.EmpireId, Other);
            State.Relations.push_back(Fresh);
            Relation = &State.Relations.back();
        }
        Relation->Value = Plan.RelationValueAfter;
    }
    if (Plan.HomePlanetId != 0)
    {
        if (auto* Home = Find(State.Planets, Plan.HomePlanetId))
        {
            Home->Population += Actual.Population;
            Home->Unrest += Actual.Unrest;
            if (Actual.Population != 0) { InvalidateDerivedStats(); }
        }
    }
    for (const auto& Repair : Plan.Repairs)
    {
        if (auto* Ship = Find(State.Ships, Repair.ShipId)) if (Ship->OwnerEmpireId == C.EmpireId) { Ship->Hull += Repair.Amount; }
    }
    for (const auto& Step : Plan.JobSteps)
    {
        if (auto* Job = Find(State.Jobs, Step.JobId)) if (Job->OwnerEmpireId == C.EmpireId) { Job->RemainingTicks -= Step.Ticks; }
    }

    Open->ChosenOption = OptionId;
    Open->ChosenTick = State.Tick;
    State.NextDecisionEventTick = std::max(State.NextDecisionEventTick, State.Tick + DecisionEventRepeatLockTicks);
    Emit(EPaxCampaignEventKind::DecisionEventResolved, C.EmpireId, EventId);
    return {EPaxCampaignError::None, {}, EventId};
}

void FPaxCampaign::AdvanceDecisionEvents()
{
    if (State.Setup.DecisionEventsVersion != 1) { return; }
    if (State.DecisionEvents.size() >= MaxDecisionEvents) { return; }
    if (FindOpenDecisionEvent()) { return; }
    if (State.Tick < State.NextDecisionEventTick) { return; }
    if (!State.DecisionEvents.empty())
    {
        const auto& Last = State.DecisionEvents.back();
        const uint64_t LockBase = Last.ChosenOption != 0 ? Last.ChosenTick : Last.AppearedTick;
        if (State.Tick < LockBase + DecisionEventRepeatLockTicks) { return; }
    }
    if (GetOutcome(State.PlayerEmpireId) != EPaxCampaignOutcome::Ongoing) { return; }
    const int32_t EventId = static_cast<int32_t>(State.DecisionEvents.size()) + 1;
    if (!GetDecisionEventDefinition(EventId)) { return; }
    FPaxCampaignDecisionEvent Entry;
    Entry.EventId = EventId;
    Entry.AppearedTick = State.Tick;
    State.DecisionEvents.push_back(Entry);
    Emit(EPaxCampaignEventKind::DecisionEventOpened, State.PlayerEmpireId, EventId);
    State.NextDecisionEventTick = State.Tick + DecisionEventGapFor(State.Setup.Seed, EventId);
}

FPaxCampaignResult FPaxCampaign::ValidateDecisionEvents() const
{
    if (State.Setup.DecisionEventsVersion == 0)
        return State.DecisionEvents.empty() && State.NextDecisionEventTick == 0 ? FPaxCampaignResult{}
            : Fail(EPaxCampaignError::CorruptData, "Ereignisse ohne Profil.");
    if (State.Setup.DecisionEventsVersion != 1 || !State.bActive || !State.Setup.bExpandedCatalog)
        return Fail(EPaxCampaignError::CorruptData, "Ungueltiges Entscheidungsereignis-Profil.");
    if (State.DecisionEvents.size() > MaxDecisionEvents
        || State.NextDecisionEventTick < DecisionEventFirstTick
        || State.NextDecisionEventTick > State.Tick + 20000)
        return Fail(EPaxCampaignError::CorruptData, "Ungueltiger Ereignisplan.");
    if (State.DecisionEvents.empty())
    {
        if (State.NextDecisionEventTick != static_cast<uint64_t>(FirstDecisionEventTickFor(State.Setup.Seed)))
            return Fail(EPaxCampaignError::CorruptData, "Ungueltiger Ereignisplan.");
        return {};
    }
    for (size_t Index = 0; Index < State.DecisionEvents.size(); ++Index)
    {
        const auto& Entry = State.DecisionEvents[Index];
        const auto* Definition = GetDecisionEventDefinition(static_cast<int32_t>(Index) + 1);
        if (!Definition || Entry.EventId != static_cast<int32_t>(Index) + 1 || Entry.AppearedTick > State.Tick)
            return Fail(EPaxCampaignError::CorruptData, "Ungueltige Ereignisliste.");
        if (Index == 0)
        {
            if (Entry.AppearedTick != static_cast<uint64_t>(FirstDecisionEventTickFor(State.Setup.Seed)))
                return Fail(EPaxCampaignError::CorruptData, "Ungueltiger Ereignisbeginn.");
        }
        else
        {
            const auto& Previous = State.DecisionEvents[Index - 1];
            if (Entry.AppearedTick < Previous.AppearedTick) return Fail(EPaxCampaignError::CorruptData, "Ereignisse sind nicht geordnet.");
            if (Previous.ChosenOption == 0) return Fail(EPaxCampaignError::CorruptData, "Mehr als ein offenes Ereignis.");
            if (Entry.AppearedTick < Previous.ChosenTick + DecisionEventRepeatLockTicks)
                return Fail(EPaxCampaignError::CorruptData, "Ereignissperre verletzt.");
            const uint64_t ExpectedAppear = std::max(
                Previous.AppearedTick + DecisionEventGapFor(State.Setup.Seed, Previous.EventId),
                Previous.ChosenTick + DecisionEventRepeatLockTicks);
            if (Entry.AppearedTick != ExpectedAppear)
                return Fail(EPaxCampaignError::CorruptData, "Ereigniszeitplan verletzt.");
        }
        if (Entry.ChosenOption == 0)
        {
            if (Entry.ChosenTick != 0 || Index + 1 != State.DecisionEvents.size())
                return Fail(EPaxCampaignError::CorruptData, "Ungueltiges offenes Ereignis.");
            continue;
        }
        bool bKnownOption = false;
        for (const auto& Option : Definition->Options) if (Option.Id == Entry.ChosenOption) { bKnownOption = true; break; }
        if (!bKnownOption || Entry.ChosenTick < Entry.AppearedTick || Entry.ChosenTick > State.Tick)
            return Fail(EPaxCampaignError::CorruptData, "Ungueltige Ereignisantwort.");
    }
    const auto& Last = State.DecisionEvents.back();
    uint64_t ExpectedNext = Last.AppearedTick + DecisionEventGapFor(State.Setup.Seed, Last.EventId);
    if (Last.ChosenOption != 0) ExpectedNext = std::max(ExpectedNext, Last.ChosenTick + DecisionEventRepeatLockTicks);
    if (State.NextDecisionEventTick != ExpectedNext)
        return Fail(EPaxCampaignError::CorruptData, "Ungueltiger Ereignisplan.");
    return {};
}
