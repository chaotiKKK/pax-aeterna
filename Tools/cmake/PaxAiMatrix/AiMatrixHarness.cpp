// Headless AI matrix for the campaign goal and difficulty rules.
// Runs 20 seeds per AI level and campaign goal (3 levels x 4 goals = 240 campaigns)
// with both empires under AI control, using the same setup profile as a new game.
#include "FPaxCampaign.h"

#include <algorithm>
#include <atomic>
#include <chrono>
#include <cmath>
#include <cstdint>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <mutex>
#include <numeric>
#include <sstream>
#include <string>
#include <thread>
#include <vector>

namespace
{
constexpr int32_t LevelCount = 3;
constexpr int32_t GoalCount = 4;
const char* const LevelNames[LevelCount] = {"Rekrut", "Offizier", "Admiral"};
const char* const GoalNames[GoalCount] = {"Frei", "Vorherrschaft", "Forschung", "Wirtschaft"};

struct FOptions
{
    int32_t SeedFirst = 1;
    int32_t Seeds = 20;
    int32_t SystemCount = 8;
    int32_t LimitMinutes = 90;
    uint32_t Threads = 0;
    std::string OutputDirectory = "Docs/quality/balance";
    bool bCsvOnly = false;
    bool bTrace = false;
    int32_t TraceSeed = 1, TraceDifficulty = 0, TraceGoal = 0;
    int32_t CellDifficulty = -1, CellGoal = -1; // Diagnostic filter: run only one difficulty/goal cell.
    bool bContinueAfterOutcome = false;
};

struct FRunResult
{
    int32_t Seed = 0;
    int32_t Difficulty = 0;
    int32_t Goal = 0;
    EPaxCampaignOutcome PlayerOutcome = EPaxCampaignOutcome::Ongoing;
    EPaxCampaignOutcome RivalOutcome = EPaxCampaignOutcome::Ongoing;
    EPaxCampaignOutcomeReason Reason = EPaxCampaignOutcomeReason::None;
    uint64_t Ticks = 0;
    int32_t Battles = 0;
    int64_t FirstBattleTick = -1;
    int32_t PlayerSystems = 0, RivalSystems = 0;
    int32_t PlayerColonies = 0, RivalColonies = 0;
    int32_t PlayerTechs = 0, RivalTechs = 0;
    int32_t PlayerStock = 0, RivalStock = 0;
    int32_t GoalCurrent = 0, GoalTarget = 0;
    bool bGoalReached = false;
    int32_t RivalGoalCurrent = 0, RivalGoalTarget = 0;
    bool bRivalGoalReached = false;
    int32_t RelationLevel = 0, RelationValue = 0, PendingOffer = 0;
    int32_t RivalDiplomacyActions = 0, RivalGifts = 0, RivalOffers = 0, RivalTreaties = 0, RivalDeals = 0;
    int32_t PlayerDiplomacyActions = 0;
    int32_t WarningLevel = 0;
    int32_t PlayerDifficulty = 0, RivalDifficulty = 0;
    int32_t DecisionEvents = 0, DecisionEventsAnswered = 0;
    uint64_t StateHash = 0;
};

FPaxCampaignSetup MakeSetup(const FOptions& Options, int32_t Seed, int32_t Difficulty, int32_t Goal)
{
    FPaxCampaignSetup Setup;
    if (const auto* Race = FPaxCampaignCatalog::RacePreset(2)) { Setup.PlayerRace = *Race; }
    // Same active profile as UPaxAppShellWidget::BuildShell for a new game.
    Setup.bExpandedCatalog = true;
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
    Setup.DecisionEventsVersion = 1;
    Setup.GalaxyFogOfWarVersion = 1;
    Setup.SystemCount = Options.SystemCount;
    Setup.Seed = Seed;
    Setup.CampaignGoal = Goal;
    Setup.AiDifficulty = Difficulty;
    Setup.bGoalMeasurementBot = true; // Measurement-only tall bot for research and economy goals.
    return Setup;
}

const char* OutcomeName(EPaxCampaignOutcome Outcome);
const char* ReasonName(EPaxCampaignOutcomeReason Reason);

int32_t CountSystems(const FPaxCampaignState& State, int32_t EmpireId)
{
    std::vector<int32_t> Owned;
    for (const auto& Planet : State.Planets)
    {
        if (Planet.OwnerEmpireId == EmpireId && !Planet.bDestroyed && Planet.Population > 0
            && std::find(Owned.begin(), Owned.end(), Planet.SystemId) == Owned.end())
        {
            Owned.push_back(Planet.SystemId);
        }
    }
    return static_cast<int32_t>(Owned.size());
}

int32_t CountColonies(const FPaxCampaignState& State, int32_t EmpireId)
{
    int32_t Count = 0;
    for (const auto& Planet : State.Planets)
        if (Planet.OwnerEmpireId == EmpireId && !Planet.bDestroyed && Planet.Population > 0) { ++Count; }
    return Count;
}

int32_t StockSum(const FPaxCampaignEmpire* Empire)
{
    return Empire ? Empire->Stock.Energy + Empire->Stock.Alloys + Empire->Stock.Influence : 0;
}

FRunResult RunOne(const FOptions& Options, int32_t Seed, int32_t Difficulty, int32_t Goal)
{
    FRunResult Result;
    Result.Seed = Seed;
    Result.Difficulty = Difficulty;
    Result.Goal = Goal;
    FPaxCampaign Game;
    const auto NewGame = Game.NewGame(MakeSetup(Options, Seed, Difficulty, Goal));
    if (!NewGame)
    {
        std::cerr << "NewGame failed: " << NewGame.Message << "\n";
        return Result;
    }
    if (!Game.SetEmpireAI(0, true).Ok() || !Game.SetEmpireAI(1, true).Ok())
    {
        std::cerr << "SetEmpireAI failed\n";
        return Result;
    }
    const uint64_t MaxTicks = static_cast<uint64_t>(Options.LimitMinutes) * 60ull * FPaxCampaign::TickRateHz;
    const bool bTrace = Options.bTrace && Options.TraceSeed == Seed && Options.TraceDifficulty == Difficulty && Options.TraceGoal == Goal;
    auto Trace = [&](const char* Marker)
    {
        const auto& S = Game.GetState();
        const auto* P = Game.FindEmpire(0);
        const auto* R = Game.FindEmpire(1);
        int32_t PShips = 0, RShips = 0, PArks = 0, RArks = 0, PJobs = 0;
        for (const auto& Ship : S.Ships) if (Ship.Hull > 0)
        {
            const auto* D = Game.FindDesign(Ship.DesignId, Ship.DesignRevision);
            const auto* H = D ? Game.GetHullDefinition(D->HullId) : nullptr;
            const bool bArk = H && H->Role == "Zivil";
            if (Ship.OwnerEmpireId == 0) { ++PShips; if (bArk) { ++PArks; } }
            else if (Ship.OwnerEmpireId == 1) { ++RShips; if (bArk) { ++RArks; } }
        }
        for (const auto& Job : S.Jobs) if (Job.OwnerEmpireId == 0) { ++PJobs; }
        int32_t NeutralByClass[5] = {0, 0, 0, 0, 0};
        for (const auto& Planet : S.Planets)
        {
            if (Planet.OwnerEmpireId >= 0 || Planet.bDestroyed) { continue; }
            const int32_t Cls = Game.GetColonyClassRequirement(Planet.Id);
            if (Cls >= 1 && Cls <= 4) { ++NeutralByClass[Cls]; }
        }
        const auto Progress = Game.GetGoalProgress(0);
        const auto RivalProgress = Game.GetGoalProgress(1);
        std::cout << Marker << " t=" << (double(S.Tick) / 600.0) << "m outcome=" << OutcomeName(Game.GetOutcome(0))
            << " goal=" << Progress.Current << "/" << Progress.Target << " rGoal=" << RivalProgress.Current << "/" << RivalProgress.Target
            << " rel=" << static_cast<int32_t>(Game.GetRelation(0, 1)) << "/" << Game.GetRelationValue(0, 1)
            << " warn=" << Game.GetGoalWarningLevel()
            << " pSys=" << CountSystems(S, 0) << " rSys=" << CountSystems(S, 1)
            << " pCol=" << CountColonies(S, 0) << " rCol=" << CountColonies(S, 1)
            << " pTech=" << (P ? P->CompletedTechIds.size() : 0) << " rTech=" << (R ? R->CompletedTechIds.size() : 0)
            << " pStock=" << StockSum(P) << " rStock=" << StockSum(R)
            << " class=" << Game.GetEffectiveStat(0, "kolonieKlasse", -1) << "/" << Game.GetEffectiveStat(1, "kolonieKlasse", -1)
            << " neutral(1..4)=" << NeutralByClass[1] << "," << NeutralByClass[2] << "," << NeutralByClass[3] << "," << NeutralByClass[4]
            << " pShips=" << PShips << "(" << PArks << "civ) rShips=" << RShips << "(" << RArks << "civ)"
            << " pJobs=" << PJobs << " battles=" << S.Battles.size()
            << " dipTech=" << Game.HasTech(1, 1055) << Game.HasTech(1, 1155) << Game.HasTech(1, 1156) << Game.HasTech(1, 1157) << Game.HasTech(1, 1158) << Game.HasTech(1, 1159)
            << " rGoalTech=" << (R ? R->ResearchGoalTechId : 0)
            << " pRate=" << Game.GetResearchRateFPPerMinute(0) << " rRate=" << Game.GetResearchRateFPPerMinute(1)
            << " rBld=";
        for (const auto& Planet : S.Planets) if (Planet.OwnerEmpireId == 1 && !Planet.bDestroyed)
            for (const auto& B : Planet.Buildings)
                if (const auto* D = FPaxResearchCatalog::Building(B.TypeId)) { std::cout << D->Key.substr(3) << "x" << B.Level << ","; }
        std::cout << "\n";
    };
    // Advance in one-second blocks and stop at the first terminal outcome for the player.
    uint64_t NextTrace = 0;
    while (Game.GetState().Tick < MaxTicks)
    {
        const uint64_t Remaining = MaxTicks - Game.GetState().Tick;
        Game.AdvanceTicks(static_cast<uint32_t>(std::min<uint64_t>(Remaining, FPaxCampaign::TickRateHz)));
        // Both empires are AI controlled in the matrix. Answer every open decision event with a
        // deterministic option that varies by seed and event so all answers are exercised.
        while (const auto* Open = Game.FindOpenDecisionEvent())
        {
            const auto* Definition = Game.GetDecisionEventDefinition(Open->EventId);
            if (!Definition || Definition->Options.empty()) { break; }
            const size_t Count = Definition->Options.size();
            const int32_t OptionId = Definition->Options[static_cast<size_t>((Seed * 7 + Open->EventId * 3) % static_cast<int32_t>(Count))].Id;
            FPaxCampaignCommand Choice;
            Choice.Kind = EPaxCampaignCommandKind::DecisionEvent;
            Choice.EmpireId = 0;
            Choice.DefinitionId = Open->EventId;
            Choice.Revision = OptionId;
            if (!Game.ApplyCommand(Choice).Ok()) { break; }
        }
        if (bTrace && Game.GetState().Tick >= NextTrace) { Trace("#"); NextTrace = Game.GetState().Tick + 1800; }
        if (!Options.bContinueAfterOutcome && Game.GetOutcome(0) != EPaxCampaignOutcome::Ongoing)
        {
            if (bTrace) { Trace(">"); }
            break;
        }
    }
    const auto& State = Game.GetState();
    const FPaxCampaignEmpire* Player = Game.FindEmpire(0);
    const FPaxCampaignEmpire* Rival = Game.FindEmpire(1);
    Result.PlayerOutcome = Game.GetOutcome(0);
    Result.RivalOutcome = Game.GetOutcome(1);
    Result.Reason = Game.GetOutcomeReason(0);
    Result.Ticks = State.Tick;
    Result.Battles = static_cast<int32_t>(State.Battles.size());
    for (const auto& Battle : State.Battles)
    {
        const int64_t Start = static_cast<int64_t>(Battle.StartedTick);
        if (Result.FirstBattleTick < 0 || Start < Result.FirstBattleTick) { Result.FirstBattleTick = Start; }
    }
    Result.PlayerSystems = CountSystems(State, 0);
    Result.RivalSystems = CountSystems(State, 1);
    Result.PlayerColonies = CountColonies(State, 0);
    Result.RivalColonies = CountColonies(State, 1);
    Result.PlayerTechs = Player ? static_cast<int32_t>(Player->CompletedTechIds.size()) : 0;
    Result.RivalTechs = Rival ? static_cast<int32_t>(Rival->CompletedTechIds.size()) : 0;
    Result.PlayerStock = StockSum(Player);
    Result.RivalStock = StockSum(Rival);
    const auto Progress = Game.GetGoalProgress(0);
    Result.GoalCurrent = Progress.Current;
    Result.GoalTarget = Progress.Target;
    Result.bGoalReached = Progress.bReached;
    const FPaxCampaignGoalProgress RivalProgress = Game.GetGoalProgress(1);
    Result.RivalGoalCurrent = RivalProgress.Current;
    Result.RivalGoalTarget = RivalProgress.Target;
    Result.bRivalGoalReached = RivalProgress.bReached;
    const auto* Relation = Game.FindRelation(0, 1);
    Result.RelationLevel = Relation ? static_cast<int32_t>(Relation->Level) : 0;
    Result.RelationValue = Game.GetRelationValue(0, 1);
    Result.PendingOffer = Relation && Relation->PendingFromEmpireId >= 0 ? 1 : 0;
    const FPaxCampaignDiplomacyUsage RivalUsage = Game.GetDiplomacyUsage(1);
    Result.RivalDiplomacyActions = RivalUsage.Actions;
    Result.RivalGifts = RivalUsage.Gifts;
    Result.RivalOffers = RivalUsage.Offers;
    Result.RivalTreaties = RivalUsage.Treaties;
    Result.RivalDeals = RivalUsage.Deals;
    Result.PlayerDiplomacyActions = Game.GetDiplomacyUsage(0).Actions;
    Result.WarningLevel = Game.GetGoalWarningLevel();
    Result.PlayerDifficulty = Game.GetAiDifficultyFor(0);
    Result.RivalDifficulty = Game.GetAiDifficultyFor(1);
    for (const auto& Event : State.DecisionEvents)
    {
        ++Result.DecisionEvents;
        if (Event.ChosenOption != 0) { ++Result.DecisionEventsAnswered; }
    }
    Result.StateHash = Game.StateHash();
    return Result;
}

struct FAggregate
{
    int32_t Games = 0;
    int32_t PlayerWins = 0, RivalWins = 0, Draws = 0, Ongoing = 0;
    int32_t GoalWins = 0, ConquestWins = 0, RivalGoalWins = 0;
    int64_t TicksSum = 0;
    int64_t BattlesSum = 0;
    int64_t FirstBattleSum = 0;
    int32_t FirstBattleCount = 0;
    int64_t PlayerSystemsSum = 0, RivalSystemsSum = 0;
    int64_t PlayerColoniesSum = 0, RivalColoniesSum = 0;
    int64_t PlayerTechsSum = 0, RivalTechsSum = 0;
    int64_t PlayerStockSum = 0, RivalStockSum = 0;
    int32_t GoalReachedCount = 0, Warn75Count = 0, Warn90Count = 0;
    int64_t RivalGoalCurrentSum = 0, RivalGoalTargetSum = 0, RelationValueSum = 0;
    int64_t RivalDiplomacyActionsSum = 0, RivalGiftsSum = 0, RivalOffersSum = 0, RivalTreatiesSum = 0, RivalDealsSum = 0, PlayerDiplomacyActionsSum = 0;
    int64_t DecisionEventsSum = 0, DecisionEventsAnsweredSum = 0;
    int32_t RivalGoalReachedCount = 0, RunsWithRivalTreaty = 0, RunsWithRivalDiplomacy = 0, PendingOfferCount = 0, RunsWithAllDecisionEvents = 0;
    std::vector<double> DecidedMinutes;
    double PlayerWinRate() const { return Games ? double(PlayerWins) / double(Games) : 0.0; }
    double RivalWinRate() const { return Games ? double(RivalWins) / double(Games) : 0.0; }
    double MeanMinutes() const { return Games ? double(TicksSum) / double(Games) / 600.0 : 0.0; }
    double MedianMinutes() const
    {
        if (DecidedMinutes.empty()) { return 0.0; }
        std::vector<double> Sorted = DecidedMinutes;
        std::sort(Sorted.begin(), Sorted.end());
        const size_t N = Sorted.size();
        return N % 2 ? Sorted[N / 2] : 0.5 * (Sorted[N / 2 - 1] + Sorted[N / 2]);
    }
    double MinMinutes() const
    {
        return DecidedMinutes.empty() ? 0.0 : *std::min_element(DecidedMinutes.begin(), DecidedMinutes.end());
    }
    double MaxMinutes() const
    {
        return DecidedMinutes.empty() ? 0.0 : *std::max_element(DecidedMinutes.begin(), DecidedMinutes.end());
    }
};

const char* OutcomeName(EPaxCampaignOutcome Outcome)
{
    switch (Outcome)
    {
    case EPaxCampaignOutcome::Victory: return "Victory";
    case EPaxCampaignOutcome::Defeat: return "Defeat";
    case EPaxCampaignOutcome::Draw: return "Draw";
    default: return "Ongoing";
    }
}

const char* ReasonName(EPaxCampaignOutcomeReason Reason)
{
    switch (Reason)
    {
    case EPaxCampaignOutcomeReason::Conquest: return "Conquest";
    case EPaxCampaignOutcomeReason::Goal: return "Goal";
    default: return "None";
    }
}

std::string Fixed(double Value, int Precision)
{
    std::ostringstream Out;
    Out << std::fixed << std::setprecision(Precision) << Value;
    return Out.str();
}

bool ParseInt(const char* Text, int32_t& Out)
{
    char* End = nullptr;
    const long Value = std::strtol(Text, &End, 10);
    if (!End || *End != '\0') { return false; }
    Out = static_cast<int32_t>(Value);
    return true;
}

FOptions ParseOptions(int argc, char** argv)
{
    FOptions Options;
    for (int i = 1; i < argc; ++i)
    {
        const std::string Arg = argv[i];
        auto Next = [&]() -> const char* { return i + 1 < argc ? argv[++i] : ""; };
        if (Arg == "--seedFirst") { ParseInt(Next(), Options.SeedFirst); }
        else if (Arg == "--seeds") { ParseInt(Next(), Options.Seeds); }
        else if (Arg == "--systems") { ParseInt(Next(), Options.SystemCount); }
        else if (Arg == "--minutes") { ParseInt(Next(), Options.LimitMinutes); }
        else if (Arg == "--threads") { int32_t Value = 0; if (ParseInt(Next(), Value)) { Options.Threads = static_cast<uint32_t>(std::max(0, Value)); } }
        else if (Arg == "--out") { Options.OutputDirectory = Next(); }
        else if (Arg == "--csvOnly") { Options.bCsvOnly = true; }
        else if (Arg == "--cell") { ParseInt(Next(), Options.CellDifficulty); ParseInt(Next(), Options.CellGoal); }
        else if (Arg == "--continueAfterOutcome") { Options.bContinueAfterOutcome = true; }
        else if (Arg == "--trace")
        {
            Options.bTrace = true;
            ParseInt(Next(), Options.TraceSeed); ParseInt(Next(), Options.TraceDifficulty); ParseInt(Next(), Options.TraceGoal);
        }
        else { std::cerr << "Unknown option: " << Arg << "\n"; }
    }
    if (Options.Seeds < 1) { Options.Seeds = 1; }
    return Options;
}

void WriteCsv(std::ostream& Out, const std::vector<FRunResult>& Runs)
{
    Out << "seed,difficulty,level,goal,goalName,playerOutcome,rivalOutcome,reason,ticks,minutes,battles,firstBattleTick,"
           "playerSystems,rivalSystems,playerColonies,rivalColonies,playerTechs,rivalTechs,playerStock,rivalStock,"
           "goalCurrent,goalTarget,goalReached,warningLevel,playerDifficulty,rivalDifficulty,stateHash,"
           "rivalGoalCurrent,rivalGoalTarget,rivalGoalReached,relationLevel,relationValue,pendingOffer,"
           "rivalDiplomacyActions,rivalGifts,rivalOffers,rivalTreaties,rivalDeals,playerDiplomacyActions,"
           "decisionEvents,decisionEventsAnswered\n";
    for (const auto& Run : Runs)
    {
        Out << Run.Seed << ',' << Run.Difficulty << ',' << LevelNames[Run.Difficulty] << ',' << Run.Goal << ',' << GoalNames[Run.Goal] << ','
            << OutcomeName(Run.PlayerOutcome) << ',' << OutcomeName(Run.RivalOutcome) << ',' << ReasonName(Run.Reason) << ','
            << Run.Ticks << ',' << Fixed(double(Run.Ticks) / 600.0, 3) << ',' << Run.Battles << ',' << Run.FirstBattleTick << ','
            << Run.PlayerSystems << ',' << Run.RivalSystems << ',' << Run.PlayerColonies << ',' << Run.RivalColonies << ','
            << Run.PlayerTechs << ',' << Run.RivalTechs << ',' << Run.PlayerStock << ',' << Run.RivalStock << ','
            << Run.GoalCurrent << ',' << Run.GoalTarget << ',' << (Run.bGoalReached ? 1 : 0) << ',' << Run.WarningLevel << ','
            << Run.PlayerDifficulty << ',' << Run.RivalDifficulty << ",\"" << Run.StateHash << "\","
            << Run.RivalGoalCurrent << ',' << Run.RivalGoalTarget << ',' << (Run.bRivalGoalReached ? 1 : 0) << ','
            << Run.RelationLevel << ',' << Run.RelationValue << ',' << Run.PendingOffer << ','
            << Run.RivalDiplomacyActions << ',' << Run.RivalGifts << ',' << Run.RivalOffers << ',' << Run.RivalTreaties << ','
            << Run.RivalDeals << ',' << Run.PlayerDiplomacyActions << ','
            << Run.DecisionEvents << ',' << Run.DecisionEventsAnswered << "\n";
    }
}

void WriteJson(std::ostream& Out, const FOptions& Options, const std::vector<FRunResult>& Runs,
    const FAggregate Aggregates[LevelCount][GoalCount])
{
    Out << "{\n";
    Out << "  \"generatedBy\": \"PaxAiMatrix\",\n";
    Out << "  \"profile\": {\"systemCount\": " << Options.SystemCount << ", \"limitMinutes\": " << Options.LimitMinutes
        << ", \"seedFirst\": " << Options.SeedFirst << ", \"seeds\": " << Options.Seeds
        << ", \"newGameProfile\": \"BuildShell defaults: expanded catalog, physical world, combat feedback, research pacing, salvage, free travel, range tactics, escort, combat balance, free ports, decision events, fog of war\"},\n";
    Out << "  \"levels\": [\"" << LevelNames[0] << "\", \"" << LevelNames[1] << "\", \"" << LevelNames[2] << "\"],\n";
    Out << "  \"goals\": [\"" << GoalNames[0] << "\", \"" << GoalNames[1] << "\", \"" << GoalNames[2] << "\", \"" << GoalNames[3] << "\"],\n";
    Out << "  \"aggregates\": [\n";
    bool First = true;
    for (int32_t Difficulty = 0; Difficulty < LevelCount; ++Difficulty)
    {
        for (int32_t Goal = 0; Goal < GoalCount; ++Goal)
        {
            const auto& A = Aggregates[Difficulty][Goal];
            if (!First) { Out << ",\n"; }
            First = false;
            Out << "    {\"difficulty\": " << Difficulty << ", \"level\": \"" << LevelNames[Difficulty] << "\", \"goal\": " << Goal
                << ", \"goalName\": \"" << GoalNames[Goal] << "\", \"games\": " << A.Games
                << ", \"playerWins\": " << A.PlayerWins << ", \"rivalWins\": " << A.RivalWins << ", \"draws\": " << A.Draws
                << ", \"ongoing\": " << A.Ongoing << ", \"goalWins\": " << A.GoalWins << ", \"conquestWins\": " << A.ConquestWins
                << ", \"rivalGoalWins\": " << A.RivalGoalWins
                << ", \"playerWinRate\": " << Fixed(A.PlayerWinRate(), 4)
                << ", \"rivalWinRate\": " << Fixed(A.RivalWinRate(), 4)
                << ", \"meanMinutes\": " << Fixed(A.MeanMinutes(), 2)
                << ", \"medianMinutes\": " << Fixed(A.MedianMinutes(), 2)
                << ", \"minMinutes\": " << Fixed(A.MinMinutes(), 2)
                << ", \"maxMinutes\": " << Fixed(A.MaxMinutes(), 2)
                << ", \"meanBattles\": " << Fixed(A.Games ? double(A.BattlesSum) / A.Games : 0.0, 2)
                << ", \"meanFirstBattleMinute\": " << Fixed(A.FirstBattleCount ? double(A.FirstBattleSum) / A.FirstBattleCount / 600.0 : 0.0, 2)
                << ", \"meanPlayerSystems\": " << Fixed(A.Games ? double(A.PlayerSystemsSum) / A.Games : 0.0, 2)
                << ", \"meanRivalSystems\": " << Fixed(A.Games ? double(A.RivalSystemsSum) / A.Games : 0.0, 2)
                << ", \"meanPlayerColonies\": " << Fixed(A.Games ? double(A.PlayerColoniesSum) / A.Games : 0.0, 2)
                << ", \"meanRivalColonies\": " << Fixed(A.Games ? double(A.RivalColoniesSum) / A.Games : 0.0, 2)
                << ", \"meanPlayerTechs\": " << Fixed(A.Games ? double(A.PlayerTechsSum) / A.Games : 0.0, 2)
                << ", \"meanRivalTechs\": " << Fixed(A.Games ? double(A.RivalTechsSum) / A.Games : 0.0, 2)
                << ", \"meanPlayerStock\": " << Fixed(A.Games ? double(A.PlayerStockSum) / A.Games : 0.0, 2)
                << ", \"meanRivalStock\": " << Fixed(A.Games ? double(A.RivalStockSum) / A.Games : 0.0, 2)
                << ", \"goalReachedCount\": " << A.GoalReachedCount << ", \"warn75Count\": " << A.Warn75Count
                << ", \"warn90Count\": " << A.Warn90Count
                << ", \"rivalGoalReachedCount\": " << A.RivalGoalReachedCount
                << ", \"meanRivalGoalCurrent\": " << Fixed(A.Games ? double(A.RivalGoalCurrentSum) / A.Games : 0.0, 2)
                << ", \"meanRivalGoalTarget\": " << Fixed(A.Games ? double(A.RivalGoalTargetSum) / A.Games : 0.0, 2)
                << ", \"runsWithRivalDiplomacy\": " << A.RunsWithRivalDiplomacy
                << ", \"runsWithRivalTreaty\": " << A.RunsWithRivalTreaty
                << ", \"pendingOfferCount\": " << A.PendingOfferCount
                << ", \"meanRelationValue\": " << Fixed(A.Games ? double(A.RelationValueSum) / A.Games : 0.0, 2)
                << ", \"meanRivalDiplomacyActions\": " << Fixed(A.Games ? double(A.RivalDiplomacyActionsSum) / A.Games : 0.0, 2)
                << ", \"meanRivalGifts\": " << Fixed(A.Games ? double(A.RivalGiftsSum) / A.Games : 0.0, 2)
                << ", \"meanRivalOffers\": " << Fixed(A.Games ? double(A.RivalOffersSum) / A.Games : 0.0, 2)
                << ", \"meanRivalTreaties\": " << Fixed(A.Games ? double(A.RivalTreatiesSum) / A.Games : 0.0, 2)
                << ", \"meanRivalDeals\": " << Fixed(A.Games ? double(A.RivalDealsSum) / A.Games : 0.0, 2)
                << ", \"meanPlayerDiplomacyActions\": " << Fixed(A.Games ? double(A.PlayerDiplomacyActionsSum) / A.Games : 0.0, 2)
                << ", \"meanDecisionEvents\": " << Fixed(A.Games ? double(A.DecisionEventsSum) / A.Games : 0.0, 2)
                << ", \"meanDecisionEventsAnswered\": " << Fixed(A.Games ? double(A.DecisionEventsAnsweredSum) / A.Games : 0.0, 2)
                << ", \"runsWithAllDecisionEvents\": " << A.RunsWithAllDecisionEvents
                << "}";
        }
    }
    Out << "\n  ],\n  \"runs\": [\n";
    First = true;
    for (const auto& Run : Runs)
    {
        if (!First) { Out << ",\n"; }
        First = false;
        Out << "    {\"seed\": " << Run.Seed << ", \"difficulty\": " << Run.Difficulty << ", \"goal\": " << Run.Goal
            << ", \"playerOutcome\": \"" << OutcomeName(Run.PlayerOutcome) << "\", \"rivalOutcome\": \"" << OutcomeName(Run.RivalOutcome)
            << "\", \"reason\": \"" << ReasonName(Run.Reason) << "\", \"ticks\": " << Run.Ticks
            << ", \"minutes\": " << Fixed(double(Run.Ticks) / 600.0, 3) << ", \"battles\": " << Run.Battles
            << ", \"firstBattleTick\": " << Run.FirstBattleTick
            << ", \"playerSystems\": " << Run.PlayerSystems << ", \"rivalSystems\": " << Run.RivalSystems
            << ", \"playerColonies\": " << Run.PlayerColonies << ", \"rivalColonies\": " << Run.RivalColonies
            << ", \"playerTechs\": " << Run.PlayerTechs << ", \"rivalTechs\": " << Run.RivalTechs
            << ", \"playerStock\": " << Run.PlayerStock << ", \"rivalStock\": " << Run.RivalStock
            << ", \"goalCurrent\": " << Run.GoalCurrent << ", \"goalTarget\": " << Run.GoalTarget
            << ", \"goalReached\": " << (Run.bGoalReached ? "true" : "false") << ", \"warningLevel\": " << Run.WarningLevel
            << ", \"playerDifficulty\": " << Run.PlayerDifficulty << ", \"rivalDifficulty\": " << Run.RivalDifficulty
            << ", \"rivalGoalCurrent\": " << Run.RivalGoalCurrent << ", \"rivalGoalTarget\": " << Run.RivalGoalTarget
            << ", \"rivalGoalReached\": " << (Run.bRivalGoalReached ? "true" : "false")
            << ", \"relationLevel\": " << Run.RelationLevel << ", \"relationValue\": " << Run.RelationValue
            << ", \"pendingOffer\": " << Run.PendingOffer
            << ", \"rivalDiplomacyActions\": " << Run.RivalDiplomacyActions << ", \"rivalGifts\": " << Run.RivalGifts
            << ", \"rivalOffers\": " << Run.RivalOffers << ", \"rivalTreaties\": " << Run.RivalTreaties
            << ", \"rivalDeals\": " << Run.RivalDeals << ", \"playerDiplomacyActions\": " << Run.PlayerDiplomacyActions
            << ", \"decisionEvents\": " << Run.DecisionEvents << ", \"decisionEventsAnswered\": " << Run.DecisionEventsAnswered
            << ", \"stateHash\": \"" << Run.StateHash << "\"}";
    }
    Out << "\n  ]\n}\n";
}
}

int main(int argc, char** argv)
{
    const FOptions Options = ParseOptions(argc, argv);
    const auto Start = std::chrono::steady_clock::now();

    struct FJob { int32_t Seed, Difficulty, Goal; };
    std::vector<FJob> Jobs;
    for (int32_t Difficulty = 0; Difficulty < LevelCount; ++Difficulty)
        for (int32_t Goal = 0; Goal < GoalCount; ++Goal)
        {
            if (Options.CellDifficulty >= 0 && (Difficulty != Options.CellDifficulty || Goal != Options.CellGoal)) { continue; }
            for (int32_t Index = 0; Index < Options.Seeds; ++Index)
                Jobs.push_back({Options.SeedFirst + Index, Difficulty, Goal});
        }
    std::vector<FRunResult> Results(Jobs.size());
    std::atomic<size_t> NextJob{0};
    std::mutex ErrorMutex;
    uint32_t ThreadCount = Options.Threads ? Options.Threads : std::thread::hardware_concurrency();
    if (ThreadCount == 0) { ThreadCount = 1; }
    ThreadCount = std::min<uint32_t>(ThreadCount, 16);
    {
        std::vector<std::thread> Workers;
        for (uint32_t Thread = 0; Thread < ThreadCount; ++Thread)
        {
            Workers.emplace_back([&]()
            {
                for (;;)
                {
                    const size_t Index = NextJob.fetch_add(1);
                    if (Index >= Jobs.size()) { break; }
                    const FJob& Job = Jobs[Index];
                    Results[Index] = RunOne(Options, Job.Seed, Job.Difficulty, Job.Goal);
                }
            });
        }
        for (auto& Worker : Workers) { Worker.join(); }
    }
    bool bAnyFailed = false;
    for (const auto& Result : Results)
    {
        if (Result.PlayerOutcome == EPaxCampaignOutcome::Ongoing && Result.Ticks == 0) { bAnyFailed = true; }
    }

    FAggregate Aggregates[LevelCount][GoalCount];
    for (const auto& Run : Results)
    {
        if (Run.Difficulty < 0 || Run.Difficulty >= LevelCount || Run.Goal < 0 || Run.Goal >= GoalCount) { continue; }
        auto& A = Aggregates[Run.Difficulty][Run.Goal];
        ++A.Games;
        A.TicksSum += static_cast<int64_t>(Run.Ticks);
        A.BattlesSum += Run.Battles;
        if (Run.FirstBattleTick >= 0) { A.FirstBattleSum += Run.FirstBattleTick; ++A.FirstBattleCount; }
        A.PlayerSystemsSum += Run.PlayerSystems; A.RivalSystemsSum += Run.RivalSystems;
        A.PlayerColoniesSum += Run.PlayerColonies; A.RivalColoniesSum += Run.RivalColonies;
        A.PlayerTechsSum += Run.PlayerTechs; A.RivalTechsSum += Run.RivalTechs;
        A.PlayerStockSum += Run.PlayerStock; A.RivalStockSum += Run.RivalStock;
        if (Run.bGoalReached) { ++A.GoalReachedCount; }
        if (Run.WarningLevel >= 1) { ++A.Warn75Count; }
        if (Run.WarningLevel >= 2) { ++A.Warn90Count; }
        if (Run.bRivalGoalReached) { ++A.RivalGoalReachedCount; }
        if (Run.RivalTreaties > 0) { ++A.RunsWithRivalTreaty; }
        if (Run.RivalDiplomacyActions > 0) { ++A.RunsWithRivalDiplomacy; }
        if (Run.PendingOffer) { ++A.PendingOfferCount; }
        A.RivalGoalCurrentSum += Run.RivalGoalCurrent; A.RivalGoalTargetSum += Run.RivalGoalTarget;
        A.RelationValueSum += Run.RelationValue;
        A.RivalDiplomacyActionsSum += Run.RivalDiplomacyActions; A.RivalGiftsSum += Run.RivalGifts;
        A.RivalOffersSum += Run.RivalOffers; A.RivalTreatiesSum += Run.RivalTreaties; A.RivalDealsSum += Run.RivalDeals;
        A.PlayerDiplomacyActionsSum += Run.PlayerDiplomacyActions;
        A.DecisionEventsSum += Run.DecisionEvents;
        A.DecisionEventsAnsweredSum += Run.DecisionEventsAnswered;
        if (Run.DecisionEvents == static_cast<int32_t>(FPaxCampaign::MaxDecisionEvents)
            && Run.DecisionEventsAnswered == Run.DecisionEvents) { ++A.RunsWithAllDecisionEvents; }
        switch (Run.PlayerOutcome)
        {
        case EPaxCampaignOutcome::Victory:
            ++A.PlayerWins;
            if (Run.Reason == EPaxCampaignOutcomeReason::Goal) { ++A.GoalWins; } else { ++A.ConquestWins; }
            A.DecidedMinutes.push_back(double(Run.Ticks) / 600.0);
            break;
        case EPaxCampaignOutcome::Defeat:
            ++A.RivalWins;
            if (Run.Reason == EPaxCampaignOutcomeReason::Goal) { ++A.RivalGoalWins; }
            A.DecidedMinutes.push_back(double(Run.Ticks) / 600.0);
            break;
        case EPaxCampaignOutcome::Draw:
            ++A.Draws;
            A.DecidedMinutes.push_back(double(Run.Ticks) / 600.0);
            break;
        default: ++A.Ongoing; break;
        }
    }

    std::sort(Results.begin(), Results.end(), [](const FRunResult& A, const FRunResult& B)
    {
        if (A.Difficulty != B.Difficulty) { return A.Difficulty < B.Difficulty; }
        if (A.Goal != B.Goal) { return A.Goal < B.Goal; }
        return A.Seed < B.Seed;
    });

    std::cout << "Pax AI matrix: " << (Options.Seeds * LevelCount * GoalCount) << " campaigns, "
              << Options.SeedFirst << ".." << (Options.SeedFirst + Options.Seeds - 1) << " seeds, "
              << Options.SystemCount << " systems, " << Options.LimitMinutes << " min limit, threads=" << ThreadCount << "\n";
    std::cout << "level       goal             wins  losses draw ongoing  goalWins  meanMin  median  min   max   battles  firstBattleMin  pSys  rSys  pTech  pStock   rGoal  rDip rTrty rGift   rel   events\n";
    for (int32_t Difficulty = 0; Difficulty < LevelCount; ++Difficulty)
    {
        for (int32_t Goal = 0; Goal < GoalCount; ++Goal)
        {
            const auto& A = Aggregates[Difficulty][Goal];
            std::cout << std::left << std::setw(11) << LevelNames[Difficulty] << " " << std::setw(15) << GoalNames[Goal] << std::right
                      << std::setw(5) << A.PlayerWins << std::setw(8) << A.RivalWins << std::setw(5) << A.Draws << std::setw(8) << A.Ongoing
                      << std::setw(10) << A.GoalWins
                      << std::setw(9) << Fixed(A.MeanMinutes(), 1) << std::setw(8) << Fixed(A.MedianMinutes(), 1)
                      << std::setw(6) << Fixed(A.MinMinutes(), 1) << std::setw(6) << Fixed(A.MaxMinutes(), 1)
                      << std::setw(9) << Fixed(A.Games ? double(A.BattlesSum) / A.Games : 0.0, 1)
                      << std::setw(16) << Fixed(A.FirstBattleCount ? double(A.FirstBattleSum) / A.FirstBattleCount / 600.0 : 0.0, 1)
                      << std::setw(6) << Fixed(A.Games ? double(A.PlayerSystemsSum) / A.Games : 0.0, 1)
                      << std::setw(6) << Fixed(A.Games ? double(A.RivalSystemsSum) / A.Games : 0.0, 1)
                      << std::setw(7) << Fixed(A.Games ? double(A.PlayerTechsSum) / A.Games : 0.0, 1)
                      << std::setw(8) << Fixed(A.Games ? double(A.PlayerStockSum) / A.Games : 0.0, 0)
                      << std::setw(8) << (Fixed(A.Games ? double(A.RivalGoalCurrentSum) / A.Games : 0.0, 0) + "/" + Fixed(A.Games ? double(A.RivalGoalTargetSum) / A.Games : 0.0, 0))
                      << std::setw(6) << Fixed(A.Games ? double(A.RivalDiplomacyActionsSum) / A.Games : 0.0, 1)
                      << std::setw(6) << A.RunsWithRivalTreaty
                      << std::setw(6) << Fixed(A.Games ? double(A.RivalGiftsSum) / A.Games : 0.0, 1)
                      << std::setw(6) << Fixed(A.Games ? double(A.RelationValueSum) / A.Games : 0.0, 0)
                      << std::setw(9) << Fixed(A.Games ? double(A.DecisionEventsAnsweredSum) / A.Games : 0.0, 1) << "\n";
        }
    }
    const auto Elapsed = std::chrono::duration<double>(std::chrono::steady_clock::now() - Start).count();
    std::cout << "elapsed=" << Fixed(Elapsed, 1) << "s failed=" << (bAnyFailed ? "yes" : "no") << "\n";

    std::error_code Error;
    const std::filesystem::path Directory(Options.OutputDirectory);
    std::filesystem::create_directories(Directory, Error);
    const auto CsvPath = Directory / "ai-matrix.csv";
    const auto JsonPath = Directory / "ai-matrix.json";
    {
        std::ofstream Csv(CsvPath, std::ios::binary | std::ios::trunc);
        WriteCsv(Csv, Results);
    }
    if (!Options.bCsvOnly)
    {
        std::ofstream Json(JsonPath, std::ios::binary | std::ios::trunc);
        WriteJson(Json, Options, Results, Aggregates);
    }
    std::cout << "csv=" << CsvPath.string() << "\n" << (Options.bCsvOnly ? "" : "json=" + JsonPath.string() + "\n");
    return bAnyFailed ? 1 : 0;
}
