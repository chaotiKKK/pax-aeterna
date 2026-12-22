#include "FPaxCampaign.h"

#include <algorithm>
#include <cstring>
#include <iostream>
#include <stdexcept>
#include <string>
#include <vector>

#define CHECK(Condition) do { if (!(Condition)) throw std::runtime_error(std::string(#Condition) + " @ line " + std::to_string(__LINE__)); } while (false)

namespace
{
FPaxCampaignSetup MakeSetup(int32_t Seed, int32_t Events = 1)
{
    FPaxCampaignSetup Setup;
    Setup.bExpandedCatalog = true;
    if (const auto* Race = FPaxCampaignCatalog::RacePreset(2)) { Setup.PlayerRace = *Race; }
    Setup.VisualStyle = 0;
    Setup.PhysicalWorldVersion = 1;
    Setup.CombatFeedbackVersion = 1;
    Setup.ResearchPacingVersion = 1;
    Setup.SalvageVersion = 1;
    Setup.AstronomicalDaysPerSimSecondMillionths = FPaxCampaignSetup::CurrentAstronomicalDaysPerSimSecondMillionths;
    Setup.FreeTravelVersion = 1;
    Setup.RangeTacticsVersion = 1;
    Setup.EscortVersion = 1;
    Setup.CombatBalanceVersion = 1;
    Setup.FrontierSectorVersion = 0;
    Setup.FreePortVersion = 1;
    Setup.DecisionEventsVersion = Events;
    Setup.GalaxyFogOfWarVersion = 1;
    Setup.Seed = Seed;
    Setup.SystemCount = 8;
    Setup.CampaignGoal = 0;
    Setup.AiDifficulty = 1;
    return Setup;
}

FPaxCampaignState& MutableState(FPaxCampaign& Game)
{
    return const_cast<FPaxCampaignState&>(Game.GetState());
}

FPaxCampaign NewEventsGame(int32_t Seed)
{
    FPaxCampaign Game;
    CHECK(Game.NewGame(MakeSetup(Seed)).Ok());
    CHECK(Game.SetEmpireAI(1, false).Ok());
    return Game;
}

FPaxCampaignCommand Choice(int32_t EventId, int32_t OptionId, int32_t EmpireId = 0)
{
    FPaxCampaignCommand Command;
    Command.Kind = EPaxCampaignCommandKind::DecisionEvent;
    Command.EmpireId = EmpireId;
    Command.DefinitionId = EventId;
    Command.Revision = OptionId;
    return Command;
}

bool PlayToOpenEvent(FPaxCampaign& Game, int32_t TargetEventId)
{
    for (uint64_t Step = 0; Step < 80000; ++Step)
    {
        if (const auto* Open = Game.FindOpenDecisionEvent())
        {
            if (Open->EventId == TargetEventId) { return true; }
            CHECK(Game.ApplyCommand(Choice(Open->EventId, 1)).Ok());
        }
        Game.AdvanceTicks(1);
    }
    return false;
}

const FPaxCampaignPlanet* HomePlanet(const FPaxCampaign& Game, int32_t EmpireId)
{
    const FPaxCampaignPlanet* Home = nullptr;
    for (const auto& Planet : Game.GetState().Planets)
    {
        if (Planet.OwnerEmpireId != EmpireId || Planet.bDestroyed) { continue; }
        if (!Home || Planet.Id < Home->Id) { Home = &Planet; }
    }
    return Home;
}

struct FSnapshot
{
    int32_t Energy = 0, Alloys = 0, Influence = 0, Relation = 0, Population = 0, Unrest = 0;
    int64_t HullSum = 0, JobRemainingSum = 0;
};

FSnapshot TakeSnapshot(const FPaxCampaign& Game)
{
    FSnapshot Snapshot;
    const FPaxCampaignEmpire* Empire = Game.FindEmpire(0);
    CHECK(Empire != nullptr);
    Snapshot.Energy = Empire->Stock.Energy;
    Snapshot.Alloys = Empire->Stock.Alloys;
    Snapshot.Influence = Empire->Stock.Influence;
    Snapshot.Relation = Game.GetRelationValue(0, 1);
    const auto* Home = HomePlanet(Game, 0);
    CHECK(Home != nullptr);
    Snapshot.Population = Home->Population;
    Snapshot.Unrest = Home->Unrest;
    for (const auto& Ship : Game.GetState().Ships) if (Ship.OwnerEmpireId == 0) { Snapshot.HullSum += Ship.Hull; }
    for (const auto& Job : Game.GetState().Jobs) if (Job.OwnerEmpireId == 0) { Snapshot.JobRemainingSum += Job.RemainingTicks; }
    return Snapshot;
}

int32_t CountEventKind(const FPaxCampaign& Game, EPaxCampaignEventKind Kind)
{
    int32_t Count = 0;
    for (const auto& Event : Game.GetState().Events) if (Event.Kind == Kind) { ++Count; }
    return Count;
}

int32_t StoredVersion(const std::vector<uint8_t>& Bytes)
{
    int32_t Version = 0;
    if (Bytes.size() >= 12) { std::memcpy(&Version, Bytes.data() + 8, sizeof(Version)); }
    return Version;
}

void Definitions()
{
    const auto& Definitions = FPaxCampaign::DecisionEventDefinitions();
    CHECK(Definitions.size() == FPaxCampaign::MaxDecisionEvents);
    CHECK(FPaxCampaign::MaxDecisionEvents == 12);
    for (size_t Index = 0; Index < Definitions.size(); ++Index)
    {
        const auto& Event = Definitions[Index];
        CHECK(Event.Id == static_cast<int32_t>(Index) + 1);
        CHECK(!Event.Title.empty() && !Event.Narrative.empty());
        CHECK(Event.Options.size() >= 2 && Event.Options.size() <= 3);
        for (size_t OptionIndex = 0; OptionIndex < Event.Options.size(); ++OptionIndex)
        {
            const auto& Option = Event.Options[OptionIndex];
            CHECK(Option.Id == static_cast<int32_t>(OptionIndex) + 1);
            CHECK(!Option.Label.empty() && !Option.Hint.empty());
            CHECK(!Option.Effect.IsZero());
        }
    }
}

void ProfileGateAndTiming()
{
    // Legacy profile: no events, no schedule cursor and an older save format.
    FPaxCampaign Legacy;
    CHECK(Legacy.NewGame(MakeSetup(7, 0)).Ok());
    Legacy.AdvanceTicks(3000);
    CHECK(Legacy.GetState().DecisionEvents.empty());
    CHECK(Legacy.GetState().NextDecisionEventTick == 0);
    const auto LegacyBytes = Legacy.Serialize();
    CHECK(!LegacyBytes.empty() && StoredVersion(LegacyBytes) < FPaxCampaign::DecisionEventsFormatVersion);
    FPaxCampaign ReloadedLegacy;
    CHECK(FPaxCampaign::Deserialize(LegacyBytes, ReloadedLegacy).Ok());
    CHECK(ReloadedLegacy.GetState().Setup.DecisionEventsVersion == 0);

    // Profile requires the expanded catalog.
    FPaxCampaignSetup Bad = MakeSetup(7);
    Bad.bExpandedCatalog = false;
    FPaxCampaign Rejected;
    CHECK(!Rejected.NewGame(Bad).Ok());
    Bad = MakeSetup(7);
    Bad.DecisionEventsVersion = 2;
    CHECK(!Rejected.NewGame(Bad).Ok());

    // Fixed seed determines the first window and the exact appearance tick.
    const int32_t ExpectedFirst = FPaxCampaign::FirstDecisionEventTickFor(7);
    CHECK(ExpectedFirst >= static_cast<int32_t>(FPaxCampaign::DecisionEventFirstTick));
    CHECK(ExpectedFirst < static_cast<int32_t>(FPaxCampaign::DecisionEventFirstTick + FPaxCampaign::DecisionEventFirstTickSpread));
    FPaxCampaign Game = NewEventsGame(7);
    CHECK(Game.GetState().NextDecisionEventTick == static_cast<uint64_t>(ExpectedFirst));
    CHECK(Game.FindOpenDecisionEvent() == nullptr);
    Game.AdvanceTicks(static_cast<uint32_t>(ExpectedFirst - 1));
    CHECK(Game.FindOpenDecisionEvent() == nullptr);
    Game.AdvanceTicks(1);
    const auto* Open = Game.FindOpenDecisionEvent();
    CHECK(Open != nullptr);
    CHECK(Open->EventId == 1 && Open->AppearedTick == static_cast<uint64_t>(ExpectedFirst));
    CHECK(Open->ChosenOption == 0 && Open->ChosenTick == 0);
    CHECK(CountEventKind(Game, EPaxCampaignEventKind::DecisionEventOpened) == 1);
    CHECK(CountEventKind(Game, EPaxCampaignEventKind::DecisionEventResolved) == 0);
    CHECK(Game.GetState().Events.back().Kind == EPaxCampaignEventKind::DecisionEventOpened);
    CHECK(Game.GetState().Events.back().EntityId == 1);

    // An open event blocks the next one; the schedule stays deterministic.
    Game.AdvanceTicks(5000);
    CHECK(Game.GetState().DecisionEvents.size() == 1);
    CHECK(Game.FindOpenDecisionEvent() == Open);

    // Same seed -> identical state; different seeds spread the first tick.
    FPaxCampaign Twin = NewEventsGame(7);
    Twin.AdvanceTicks(static_cast<uint32_t>(ExpectedFirst + 200));
    FPaxCampaign TwinA = NewEventsGame(7);
    TwinA.AdvanceTicks(static_cast<uint32_t>(ExpectedFirst + 200));
    CHECK(Twin.StateHash() == TwinA.StateHash());
    bool bSeedChangesWindow = false;
    for (int32_t Seed = 1; Seed <= 12; ++Seed)
    {
        const int32_t Tick = FPaxCampaign::FirstDecisionEventTickFor(Seed);
        CHECK(Tick >= 300 && Tick < 500);
        if (Tick != ExpectedFirst) { bSeedChangesWindow = true; }
        const uint64_t Gap = FPaxCampaign::DecisionEventGapFor(Seed, 1);
        CHECK(Gap >= FPaxCampaign::DecisionEventMinGapTicks);
        CHECK(Gap < FPaxCampaign::DecisionEventMinGapTicks + FPaxCampaign::DecisionEventGapSpreadTicks);
    }
    CHECK(bSeedChangesWindow);
}

void EveryOptionPreviewMatchesAndAppliesOnce()
{
    for (int32_t EventId = 1; EventId <= static_cast<int32_t>(FPaxCampaign::MaxDecisionEvents); ++EventId)
    {
        const auto& Definition = FPaxCampaign::DecisionEventDefinitions()[static_cast<size_t>(EventId - 1)];
        for (const auto& Option : Definition.Options)
        {
            FPaxCampaign Game = NewEventsGame(13);
            CHECK(PlayToOpenEvent(Game, EventId));
            const auto* Open = Game.FindOpenDecisionEvent();
            CHECK(Open && Open->EventId == EventId);
            const uint64_t OpenTick = Open->AppearedTick;
            const int32_t ResolvedBefore = CountEventKind(Game, EPaxCampaignEventKind::DecisionEventResolved);

            const auto Preview = Game.PreviewDecisionOption(EventId, Option.Id);
            CHECK(!Preview.IsZero());
            const auto Plan = Game.BuildDecisionPlan(0, Option.Effect);
            CHECK(Plan.Effect == Preview);
            int32_t PlannedRepair = 0, PlannedBuild = 0;
            for (const auto& Repair : Plan.Repairs) { CHECK(Repair.Amount > 0); PlannedRepair += Repair.Amount; }
            for (const auto& Step : Plan.JobSteps) { CHECK(Step.Ticks > 0); PlannedBuild += Step.Ticks; }
            CHECK(PlannedRepair == Preview.RepairHull);
            CHECK(PlannedBuild == Preview.BuildTicks);
            const std::string PreviewText = FPaxCampaign::FormatDecisionEffect(Preview);
            CHECK(!PreviewText.empty() && PreviewText != "Keine Wirkung");

            const FSnapshot Before = TakeSnapshot(Game);
            const auto Command = Choice(EventId, Option.Id);
            CHECK(Game.CanCommand(Command).Ok());
            const auto Applied = Game.ApplyCommand(Command);
            CHECK(Applied.Ok() && Applied.EntityId == EventId);
            const FSnapshot After = TakeSnapshot(Game);
            CHECK(After.Energy - Before.Energy == Preview.Energy);
            CHECK(After.Alloys - Before.Alloys == Preview.Alloys);
            CHECK(After.Influence - Before.Influence == Preview.Influence);
            CHECK(After.Relation - Before.Relation == Preview.Relation);
            CHECK(After.Population - Before.Population == Preview.Population);
            CHECK(After.Unrest - Before.Unrest == Preview.Unrest);
            CHECK(After.HullSum - Before.HullSum == Preview.RepairHull && After.HullSum - Before.HullSum == PlannedRepair);
            CHECK(Before.JobRemainingSum - After.JobRemainingSum == Preview.BuildTicks && Before.JobRemainingSum - After.JobRemainingSum == PlannedBuild);

            const auto* Entry = Game.FindDecisionEvent(EventId);
            CHECK(Entry && Entry->ChosenOption == Option.Id && Entry->ChosenTick == Game.GetState().Tick);
            CHECK(Entry->AppearedTick == OpenTick && Entry->ChosenTick >= Entry->AppearedTick);
            CHECK(Game.FindOpenDecisionEvent() == nullptr);
            CHECK(Game.GetState().Events.back().Kind == EPaxCampaignEventKind::DecisionEventResolved);
            CHECK(Game.GetState().Events.back().EntityId == EventId);
            CHECK(CountEventKind(Game, EPaxCampaignEventKind::DecisionEventResolved) == ResolvedBefore + 1);
            CHECK(Game.GetState().NextDecisionEventTick >= Game.GetState().Tick + FPaxCampaign::DecisionEventRepeatLockTicks);

            // A duplicate answer does nothing and changes no state.
            const uint64_t Hash = Game.StateHash();
            const auto Duplicate = Game.ApplyCommand(Command);
            CHECK(!Duplicate.Ok());
            CHECK(Game.StateHash() == Hash);
            CHECK(CountEventKind(Game, EPaxCampaignEventKind::DecisionEventResolved) == ResolvedBefore + 1);
        }
    }
}

void RepairBuildAndClampsMatchPreview()
{
    // Repair: 50 missing hull on the first own ship is filled exactly up to capacity.
    {
        FPaxCampaign Game = NewEventsGame(21);
        CHECK(PlayToOpenEvent(Game, 11));
        auto& State = MutableState(Game);
        FPaxCampaignShip* Target = nullptr;
        for (auto& Ship : State.Ships) if (Ship.OwnerEmpireId == 0 && Ship.Hull > 0) { Target = &Ship; break; }
        CHECK(Target != nullptr && Target->MaxHull > 20);
        const int32_t Missing = std::min(50, std::max(1, Target->MaxHull / 2));
        Target->Hull = Target->MaxHull - Missing;
        const auto Preview = Game.PreviewDecisionOption(11, 1);
        CHECK(Preview.RepairHull == Missing);
        const auto Before = TakeSnapshot(Game);
        CHECK(Game.ApplyCommand(Choice(11, 1)).Ok());
        const auto After = TakeSnapshot(Game);
        CHECK(After.HullSum - Before.HullSum == Missing);
        CHECK(Target->Hull == Target->MaxHull);

        // Save/load keeps the chosen option, the history and the identical next step.
        const auto Bytes = Game.Serialize();
        CHECK(!Bytes.empty() && StoredVersion(Bytes) == FPaxCampaign::DecisionEventsFormatVersion);
        FPaxCampaign Loaded;
        CHECK(FPaxCampaign::Deserialize(Bytes, Loaded).Ok());
        CHECK(Loaded.StateHash() == Game.StateHash());
        const auto* Entry = Loaded.FindDecisionEvent(11);
        CHECK(Entry && Entry->ChosenOption == 1 && Entry->ChosenTick == Game.GetState().Tick);
        CHECK(Loaded.Serialize() == Bytes);
    }
    // Build progress: 150 ticks come off the oldest own job, stopped at one remaining tick.
    {
        FPaxCampaign Game = NewEventsGame(22);
        CHECK(PlayToOpenEvent(Game, 5));
        auto& State = MutableState(Game);
        FPaxCampaignJob Job;
        Job.Id = State.NextJobId++;
        Job.OwnerEmpireId = 0;
        Job.PlanetId = HomePlanet(Game, 0)->Id;
        Job.Kind = EPaxCampaignJobKind::Building;
        Job.DefinitionId = 1;
        Job.RemainingTicks = 300;
        Job.TotalTicks = 300;
        State.Jobs.push_back(Job);
        const auto Preview = Game.PreviewDecisionOption(5, 1);
        CHECK(Preview.BuildTicks == 150);
        CHECK(Game.ApplyCommand(Choice(5, 1)).Ok());
        const FPaxCampaignJob* AfterJob = nullptr;
        for (const auto& Candidate : Game.GetState().Jobs) if (Candidate.Id == Job.Id) { AfterJob = &Candidate; break; }
        CHECK(AfterJob && AfterJob->RemainingTicks == 150);
    }
    // Clamps: empty stock cannot go negative, relation cannot pass 100.
    {
        FPaxCampaign Game = NewEventsGame(23);
        CHECK(PlayToOpenEvent(Game, 8));
        auto& State = MutableState(Game);
        auto* Empire = const_cast<FPaxCampaignEmpire*>(Game.FindEmpire(0));
        Empire->Stock.Energy = 0;
        auto* Relation = const_cast<FPaxCampaignRelation*>(Game.FindRelation(0, 1));
        CHECK(Relation != nullptr);
        Relation->Value = 98;
        const auto& Option = FPaxCampaign::DecisionEventDefinitions()[7].Options[0]; // Event 8, option 1: relation +10.
        CHECK(Game.BuildDecisionPlan(0, Option.Effect).bRelationUpdate);
        const auto Preview = Game.PreviewDecisionOption(8, 1);
        CHECK(Preview.Energy == 0 && Preview.Relation == 2);
        CHECK(Game.ApplyCommand(Choice(8, 1)).Ok());
        CHECK(Game.FindEmpire(0)->Stock.Energy == 0);
        CHECK(Game.FindRelation(0, 1)->Value == 100);
        (void)State;
    }
}

void UnifiedPlanEdges()
{
    // Missing relation: the plan starts at the diplomatic start value and the application
    // uses the same final value instead of recalculating or creating a zero relation.
    {
        FPaxCampaign Game = NewEventsGame(51);
        CHECK(PlayToOpenEvent(Game, 3));
        MutableState(Game).Relations.clear();
        const auto& Option = FPaxCampaign::DecisionEventDefinitions()[2].Options[1]; // Event 3, option 2: influence +12, relation +4.
        const auto Preview = Game.PreviewDecisionOption(3, Option.Id);
        const auto Plan = Game.BuildDecisionPlan(0, Option.Effect);
        CHECK(Plan.Effect == Preview);
        CHECK(Plan.bRelationUpdate && Plan.RelationValueAfter == 24);
        CHECK(Preview.Influence == 12 && Preview.Relation == 4);
        const FSnapshot Before = TakeSnapshot(Game);
        CHECK(Game.ApplyCommand(Choice(3, Option.Id)).Ok());
        const FSnapshot After = TakeSnapshot(Game);
        CHECK(After.Influence - Before.Influence == Preview.Influence);
        const auto* Relation = Game.FindRelation(0, 1);
        CHECK(Relation && Relation->Value == Plan.RelationValueAfter);
        CHECK(After.Relation - 20 == Preview.Relation);
    }
    // A relation change clamped back to the current value is not a relation update.
    {
        FPaxCampaign Game = NewEventsGame(55);
        CHECK(PlayToOpenEvent(Game, 8));
        auto* Relation = const_cast<FPaxCampaignRelation*>(Game.FindRelation(0, 1));
        CHECK(Relation != nullptr);
        Relation->Value = 0;
        const auto& Option = FPaxCampaign::DecisionEventDefinitions()[7].Options[1]; // Event 8, option 2: relation -8.
        const auto Plan = Game.BuildDecisionPlan(0, Option.Effect);
        CHECK(Plan.Effect.Relation == 0 && !Plan.bRelationUpdate && Plan.RelationValueAfter == 0);
        CHECK(Game.ApplyCommand(Choice(8, Option.Id)).Ok());
        CHECK(Game.FindRelation(0, 1)->Value == 0);
    }
    // Missing units: the plan lists no repair and the application does not search for ships again.
    {
        FPaxCampaign Game = NewEventsGame(52);
        CHECK(PlayToOpenEvent(Game, 11));
        auto& State = MutableState(Game);
        State.Ships.erase(std::remove_if(State.Ships.begin(), State.Ships.end(),
            [](const FPaxCampaignShip& Ship) { return Ship.OwnerEmpireId == 0; }), State.Ships.end());
        const auto& Option = FPaxCampaign::DecisionEventDefinitions()[10].Options[0]; // Event 11, option 1: energy -45, influence +5, repair 140.
        const auto Preview = Game.PreviewDecisionOption(11, Option.Id);
        const auto Plan = Game.BuildDecisionPlan(0, Option.Effect);
        CHECK(Plan.Effect == Preview && Preview.RepairHull == 0 && Plan.Repairs.empty());
        CHECK(Preview.Energy == -45 && Preview.Influence == 5);
        const FSnapshot Before = TakeSnapshot(Game);
        CHECK(Game.ApplyCommand(Choice(11, Option.Id)).Ok());
        const FSnapshot After = TakeSnapshot(Game);
        CHECK(After.Energy - Before.Energy == Preview.Energy);
        CHECK(After.Influence - Before.Influence == Preview.Influence);
        CHECK(After.HullSum == Before.HullSum);
    }
    // Full and partially full job orders: the plan carries the exact job allocation;
    // a job at one remaining tick never drops below one and a full order blocks progress.
    {
        FPaxCampaign Game = NewEventsGame(53);
        CHECK(PlayToOpenEvent(Game, 5));
        auto& State = MutableState(Game);
        State.Jobs.clear();
        const int32_t FullJobId = State.NextJobId++;
        FPaxCampaignJob FullJob;
        FullJob.Id = FullJobId; FullJob.OwnerEmpireId = 0; FullJob.PlanetId = HomePlanet(Game, 0)->Id;
        FullJob.Kind = EPaxCampaignJobKind::Building; FullJob.DefinitionId = 1; FullJob.RemainingTicks = 1; FullJob.TotalTicks = 100;
        State.Jobs.push_back(FullJob);
        const int32_t PartialJobId = State.NextJobId++;
        FPaxCampaignJob PartialJob = FullJob;
        PartialJob.Id = PartialJobId; PartialJob.RemainingTicks = 60;
        State.Jobs.push_back(PartialJob);
        const auto& Option = FPaxCampaign::DecisionEventDefinitions()[4].Options[0]; // Event 5, option 1: build 150.
        CHECK(Option.Effect.BuildTicks == 150);
        const auto Preview = Game.PreviewDecisionOption(5, Option.Id);
        const auto Plan = Game.BuildDecisionPlan(0, Option.Effect);
        CHECK(Plan.Effect == Preview && Preview.BuildTicks == 59);
        CHECK(Plan.JobSteps.size() == 1 && Plan.JobSteps[0].JobId == PartialJobId && Plan.JobSteps[0].Ticks == 59);
        CHECK(Game.ApplyCommand(Choice(5, Option.Id)).Ok());
        const auto& AfterState = Game.GetState();
        for (const auto& Job : AfterState.Jobs) CHECK(Job.RemainingTicks == 1);
    }
    // Pure full job order: every job already has one remaining tick, so the preview
    // states zero progress, the plan carries no step, and applying is a pure no-op for jobs.
    {
        FPaxCampaign Game = NewEventsGame(54);
        CHECK(PlayToOpenEvent(Game, 5));
        auto& State = MutableState(Game);
        State.Jobs.clear();
        for (int32_t Index = 0; Index < 2; ++Index)
        {
            FPaxCampaignJob FullJob;
            FullJob.Id = State.NextJobId++;
            FullJob.OwnerEmpireId = 0;
            FullJob.PlanetId = HomePlanet(Game, 0)->Id;
            FullJob.Kind = EPaxCampaignJobKind::Building;
            FullJob.DefinitionId = 1 + Index;
            FullJob.RemainingTicks = 1;
            FullJob.TotalTicks = 100;
            State.Jobs.push_back(FullJob);
        }
        const auto& Option = FPaxCampaign::DecisionEventDefinitions()[4].Options[0]; // Event 5, option 1: build 150.
        const auto Preview = Game.PreviewDecisionOption(5, Option.Id);
        const auto Plan = Game.BuildDecisionPlan(0, Option.Effect);
        CHECK(Plan.Effect == Preview);
        CHECK(Preview.BuildTicks == 0 && Plan.JobSteps.empty());
        const FSnapshot Before = TakeSnapshot(Game);
        CHECK(Game.ApplyCommand(Choice(5, Option.Id)).Ok());
        const FSnapshot After = TakeSnapshot(Game);
        CHECK(After.Energy - Before.Energy == Preview.Energy);
        CHECK(After.Alloys - Before.Alloys == Preview.Alloys);
        CHECK(After.Influence - Before.Influence == Preview.Influence);
        CHECK(After.JobRemainingSum == Before.JobRemainingSum);
        for (const auto& Job : Game.GetState().Jobs) CHECK(Job.RemainingTicks == 1);
    }
}

void RepeatLockAndFullCampaign()
{
    // The 20 tick lock delays the next event even when the schedule cursor is due earlier.
    {
        FPaxCampaign Game = NewEventsGame(31);
        CHECK(PlayToOpenEvent(Game, 1));
        const uint64_t AnswerTick = Game.GetState().Tick;
        CHECK(Game.ApplyCommand(Choice(1, 1)).Ok());
        MutableState(Game).NextDecisionEventTick = AnswerTick + 1;
        Game.AdvanceTicks(static_cast<uint32_t>(FPaxCampaign::DecisionEventRepeatLockTicks - 1));
        CHECK(Game.GetState().Tick == AnswerTick + FPaxCampaign::DecisionEventRepeatLockTicks - 1);
        CHECK(Game.FindOpenDecisionEvent() == nullptr);
        Game.AdvanceTicks(1);
        const auto* Second = Game.FindOpenDecisionEvent();
        CHECK(Second && Second->EventId == 2 && Second->AppearedTick == AnswerTick + FPaxCampaign::DecisionEventRepeatLockTicks);
    }
    // Full campaign: all 12 events appear in order, each answer works once, same seed is identical.
    FPaxCampaign Game = NewEventsGame(1);
    for (uint64_t Step = 0; Step < 80000 && Game.GetState().DecisionEvents.size() < FPaxCampaign::MaxDecisionEvents; ++Step)
    {
        if (const auto* Open = Game.FindOpenDecisionEvent())
        {
            const int32_t OptionId = 1 + static_cast<int32_t>((Game.GetState().Tick + Open->EventId) % 2);
            CHECK(Game.CanCommand(Choice(Open->EventId, OptionId)).Ok());
            CHECK(Game.ApplyCommand(Choice(Open->EventId, OptionId)).Ok());
        }
        Game.AdvanceTicks(1);
    }
    if (const auto* Open = Game.FindOpenDecisionEvent())
    {
        const int32_t OptionId = 1 + static_cast<int32_t>((Game.GetState().Tick + Open->EventId) % 2);
        CHECK(Game.ApplyCommand(Choice(Open->EventId, OptionId)).Ok());
    }
    const auto& Events = Game.GetState().DecisionEvents;
    CHECK(Events.size() == FPaxCampaign::MaxDecisionEvents);
    CHECK(Game.FindOpenDecisionEvent() == nullptr);
    for (size_t Index = 0; Index < Events.size(); ++Index)
    {
        CHECK(Events[Index].EventId == static_cast<int32_t>(Index) + 1);
        CHECK(Events[Index].ChosenOption >= 1 && Events[Index].ChosenOption <= 3);
        CHECK(Events[Index].ChosenTick >= Events[Index].AppearedTick);
        CHECK(Events[Index].AppearedTick < 40000);
        if (Index > 0)
        {
            CHECK(Events[Index].AppearedTick >= Events[Index - 1].ChosenTick + FPaxCampaign::DecisionEventRepeatLockTicks);
            CHECK(Events[Index].AppearedTick - Events[Index - 1].AppearedTick >= FPaxCampaign::DecisionEventMinGapTicks);
        }
    }
    CHECK(CountEventKind(Game, EPaxCampaignEventKind::DecisionEventOpened) == 12);
    CHECK(CountEventKind(Game, EPaxCampaignEventKind::DecisionEventResolved) == 12);
    CHECK(Game.ValidateState().Ok());
    const uint64_t Hash = Game.StateHash();
    FPaxCampaign Second = NewEventsGame(1);
    for (uint64_t Step = 0; Step < 80000 && Second.GetState().DecisionEvents.size() < FPaxCampaign::MaxDecisionEvents; ++Step)
    {
        if (const auto* Open = Second.FindOpenDecisionEvent())
        {
            const int32_t OptionId = 1 + static_cast<int32_t>((Second.GetState().Tick + Open->EventId) % 2);
            CHECK(Second.ApplyCommand(Choice(Open->EventId, OptionId)).Ok());
        }
        Second.AdvanceTicks(1);
    }
    if (const auto* Open = Second.FindOpenDecisionEvent())
    {
        const int32_t OptionId = 1 + static_cast<int32_t>((Second.GetState().Tick + Open->EventId) % 2);
        CHECK(Second.ApplyCommand(Choice(Open->EventId, OptionId)).Ok());
    }
    CHECK(Second.StateHash() == Hash);
    FPaxCampaign Loaded;
    const auto Bytes = Game.Serialize();
    CHECK(!Bytes.empty() && StoredVersion(Bytes) == FPaxCampaign::DecisionEventsFormatVersion);
    CHECK(FPaxCampaign::Deserialize(Bytes, Loaded).Ok());
    CHECK(Loaded.StateHash() == Hash);
    CHECK(CountEventKind(Loaded, EPaxCampaignEventKind::DecisionEventOpened) == 12);
    CHECK(CountEventKind(Loaded, EPaxCampaignEventKind::DecisionEventResolved) == 12);
}

void CommandGatingAndValidation()
{
    FPaxCampaign Legacy;
    CHECK(Legacy.NewGame(MakeSetup(41, 0)).Ok());
    CHECK(Legacy.CanCommand(Choice(1, 1)).Error == EPaxCampaignError::Locked);

    FPaxCampaign Game = NewEventsGame(41);
    CHECK(Game.CanCommand(Choice(1, 1)).Error == EPaxCampaignError::Locked);
    CHECK(PlayToOpenEvent(Game, 1));
    CHECK(Game.CanCommand(Choice(1, 1)).Ok());
    CHECK(Game.CanCommand(Choice(1, 2)).Ok());
    CHECK(Game.CanCommand(Choice(2, 1)).Error == EPaxCampaignError::InvalidTarget);
    CHECK(Game.CanCommand(Choice(1, 3)).Error == EPaxCampaignError::InvalidTarget);
    CHECK(Game.CanCommand(Choice(1, 0)).Error == EPaxCampaignError::InvalidTarget);
    CHECK(Game.CanCommand(Choice(1, 1, 1)).Error == EPaxCampaignError::NotOwner);
    const uint64_t Hash = Game.StateHash();
    CHECK(!Game.ApplyCommand(Choice(1, 3)).Ok());
    CHECK(Game.StateHash() == Hash);

    // An open event cannot be answered after the campaign outcome is already decided.
    {
        FPaxCampaign Ended = NewEventsGame(47);
        CHECK(PlayToOpenEvent(Ended, 1));
        auto& State = MutableState(Ended);
        State.Setup.CampaignGoal = 3; // Economy goal.
        for (auto& Empire : State.Empires) if (Empire.Id == 0) { Empire.Stock.Energy = FPaxCampaign::GoalEconomyResources; }
        CHECK(Ended.GetOutcome(0) == EPaxCampaignOutcome::Victory);
        CHECK(Ended.CanCommand(Choice(1, 1)).Error == EPaxCampaignError::Locked);
        const uint64_t EndedHash = Ended.StateHash();
        CHECK(!Ended.ApplyCommand(Choice(1, 1)).Ok());
        CHECK(Ended.StateHash() == EndedHash);
    }

    // Open event survives a format 21 roundtrip including its schedule cursor.
    const auto Bytes = Game.Serialize();
    CHECK(!Bytes.empty() && StoredVersion(Bytes) == FPaxCampaign::DecisionEventsFormatVersion);
    FPaxCampaign Loaded;
    CHECK(FPaxCampaign::Deserialize(Bytes, Loaded).Ok());
    CHECK(Loaded.StateHash() == Hash);
    const auto* LoadedOpen = Loaded.FindOpenDecisionEvent();
    CHECK(LoadedOpen && LoadedOpen->EventId == 1 && LoadedOpen->AppearedTick == Game.FindOpenDecisionEvent()->AppearedTick);
    CHECK(Loaded.GetState().NextDecisionEventTick == Game.GetState().NextDecisionEventTick);
    CHECK(Loaded.Serialize() == Bytes);
    CHECK(Loaded.CanCommand(Choice(1, 1)).Ok());

    // Invalid states are rejected by validation.
    {
        FPaxCampaign Bad = NewEventsGame(42);
        CHECK(PlayToOpenEvent(Bad, 1));
        MutableState(Bad).DecisionEvents.back().ChosenOption = 7;
        CHECK(Bad.ValidateState().Error == EPaxCampaignError::CorruptData);
    }
    {
        FPaxCampaign Bad = NewEventsGame(43);
        CHECK(PlayToOpenEvent(Bad, 1));
        auto& State = MutableState(Bad);
        State.DecisionEvents.back().ChosenOption = 1;
        State.DecisionEvents.back().ChosenTick = State.Tick;
        FPaxCampaignDecisionEvent Second;
        Second.EventId = 2;
        Second.AppearedTick = State.DecisionEvents.back().ChosenTick + 10;
        State.DecisionEvents.push_back(Second);
        CHECK(Bad.ValidateState().Error == EPaxCampaignError::CorruptData);
    }
    {
        FPaxCampaign Bad = NewEventsGame(44);
        CHECK(PlayToOpenEvent(Bad, 1));
        auto& State = MutableState(Bad);
        State.Setup.DecisionEventsVersion = 0;
        CHECK(Bad.ValidateState().Error == EPaxCampaignError::CorruptData);
        State.Setup.DecisionEventsVersion = 1;
        State.NextDecisionEventTick = 0;
        CHECK(Bad.ValidateState().Error == EPaxCampaignError::CorruptData);
    }
    {
        FPaxCampaign Bad = NewEventsGame(45);
        // A finished event schedule keeps a valid cursor and rejects an out-of-window cursor.
        auto& State = MutableState(Bad);
        State.NextDecisionEventTick = State.Tick + 50000;
        CHECK(Bad.ValidateState().Error == EPaxCampaignError::CorruptData);
    }
    {
        FPaxCampaign Bad = NewEventsGame(46);
        CHECK(PlayToOpenEvent(Bad, 1));
        auto& State = MutableState(Bad);
        State.NextDecisionEventTick += 1;
        CHECK(Bad.ValidateState().Error == EPaxCampaignError::CorruptData);
        // A shifted first appearance breaks the deterministic seed window.
        FPaxCampaign Shifted = NewEventsGame(46);
        CHECK(PlayToOpenEvent(Shifted, 1));
        MutableState(Shifted).DecisionEvents.back().AppearedTick += 1;
        CHECK(Shifted.ValidateState().Error == EPaxCampaignError::CorruptData);
    }
}
}

int main()
{
    try
    {
        Definitions(); std::cout << "PASS Definitions\n";
        ProfileGateAndTiming(); std::cout << "PASS ProfileGateAndTiming\n";
        EveryOptionPreviewMatchesAndAppliesOnce(); std::cout << "PASS EveryOptionPreviewMatchesAndAppliesOnce\n";
        RepairBuildAndClampsMatchPreview(); std::cout << "PASS RepairBuildAndClampsMatchPreview\n";
        UnifiedPlanEdges(); std::cout << "PASS UnifiedPlanEdges\n";
        RepeatLockAndFullCampaign(); std::cout << "PASS RepeatLockAndFullCampaign\n";
        CommandGatingAndValidation(); std::cout << "PASS CommandGatingAndValidation\n";
    }
    catch (const std::exception& Error)
    {
        std::cerr << "FAIL " << Error.what() << "\n";
        return 1;
    }
    return 0;
}
