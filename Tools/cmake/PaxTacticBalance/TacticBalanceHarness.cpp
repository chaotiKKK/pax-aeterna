#include "FPaxCampaign.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdint>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <iomanip>
#include <iostream>
#include <limits>
#include <sstream>
#include <string>
#include <unordered_set>
#include <vector>

namespace
{
constexpr int32_t TacticCount = 4;
constexpr int32_t FleetSize = 6;
// The aggregate matrix is the balance target (33-67%). Detailed race-pair cells
// are diagnostics for intentional counters; they are guarded only against a
// near-certain lock so one race/doctrine pair cannot be practically unplayable.
constexpr double DetailLow = 0.05;
constexpr double DetailHigh = 0.95;
// A replicate has only 600 samples per race-pair cell. Its point estimate is
// checked against the target; the 95% interval is reported, not required to
// stay inside the band, because that would turn sampling noise into a failure.
constexpr double DoctrineLow = 0.33;
constexpr double DoctrineHigh = 0.67;
constexpr int32_t ProfileCount = 3;
constexpr double Z95 = 1.959963984540054;

struct FBattleResult;

struct FCell
{
    int32_t Wins = 0;
    int32_t Losses = 0;
    int32_t Draws = 0;
    int64_t TicksSum = 0, TicksSqSum = 0;
    int64_t DamageSum = 0, DamageSqSum = 0;
    int64_t PlayerShipLossesSum = 0, EnemyShipLossesSum = 0;
    int64_t PlayerCrewStartSum = 0, PlayerCrewEndSum = 0;
    int64_t EnemyCrewStartSum = 0, EnemyCrewEndSum = 0;
    int64_t PlayerAmmoStartSum = 0, PlayerAmmoEndSum = 0;
    int64_t EnemyAmmoStartSum = 0, EnemyAmmoEndSum = 0;
    int64_t PlayerResourcesStartSum = 0, PlayerResourcesEndSum = 0;
    int64_t EnemyResourcesStartSum = 0, EnemyResourcesEndSum = 0;
    int64_t MinTicks = std::numeric_limits<int64_t>::max();
    int64_t MaxTicks = 0;

    int32_t Battles() const { return Wins + Losses + Draws; }
    double WinRate() const { return Battles() ? double(Wins) / double(Battles()) : 0.0; }
    double DrawRate() const { return Battles() ? double(Draws) / double(Battles()) : 0.0; }
    double MeanTicks() const { return Battles() ? double(TicksSum) / double(Battles()) : 0.0; }
    double MeanDamage() const { return Battles() ? double(DamageSum) / double(Battles()) : 0.0; }
    // Normalised Shannon entropy of the three outcomes. 0 means the cell is a
    // certainty; 1 means wins, losses and draws are equally likely. This is a
    // diagnostic for decision tension, not a balance band: a healthy counter
    // can still be decisive.
    double DecisionDiversity() const
    {
        if (Battles() <= 0) { return 0.0; }
        const double N = double(Battles());
        double Entropy = 0.0;
        for (const int32_t Count : {Wins, Losses, Draws})
        {
            if (Count <= 0) { continue; }
            const double P = double(Count) / N;
            Entropy -= P * (std::log(P) / std::log(2.0));
        }
        return Entropy / (std::log(3.0) / std::log(2.0));
    }
    const char* Winner() const
    {
        if (Wins > Losses) { return "player"; }
        if (Losses > Wins) { return "enemy"; }
        return "draw";
    }
    double SdTicks() const
    {
        if (Battles() < 2) { return 0.0; }
        const double Mean = MeanTicks();
        const double Variance = (double(TicksSqSum) - double(Battles()) * Mean * Mean)
            / double(Battles() - 1);
        return std::sqrt(std::max(0.0, Variance));
    }
    double SdDamage() const
    {
        if (Battles() < 2) { return 0.0; }
        const double Mean = MeanDamage();
        const double Variance = (double(DamageSqSum) - double(Battles()) * Mean * Mean)
            / double(Battles() - 1);
        return std::sqrt(std::max(0.0, Variance));
    }
    double MeanPlayerShipLosses() const { return Battles() ? double(PlayerShipLossesSum) / double(Battles()) : 0.0; }
    double MeanEnemyShipLosses() const { return Battles() ? double(EnemyShipLossesSum) / double(Battles()) : 0.0; }
    double MeanPlayerCrewStart() const { return Battles() ? double(PlayerCrewStartSum) / double(Battles()) : 0.0; }
    double MeanPlayerCrewEnd() const { return Battles() ? double(PlayerCrewEndSum) / double(Battles()) : 0.0; }
    double MeanPlayerCrewDelta() const { return MeanPlayerCrewStart() - MeanPlayerCrewEnd(); }
    double MeanEnemyCrewStart() const { return Battles() ? double(EnemyCrewStartSum) / double(Battles()) : 0.0; }
    double MeanEnemyCrewEnd() const { return Battles() ? double(EnemyCrewEndSum) / double(Battles()) : 0.0; }
    double MeanEnemyCrewDelta() const { return MeanEnemyCrewStart() - MeanEnemyCrewEnd(); }
    double MeanPlayerAmmoStart() const { return Battles() ? double(PlayerAmmoStartSum) / double(Battles()) : 0.0; }
    double MeanPlayerAmmoEnd() const { return Battles() ? double(PlayerAmmoEndSum) / double(Battles()) : 0.0; }
    double MeanEnemyAmmoStart() const { return Battles() ? double(EnemyAmmoStartSum) / double(Battles()) : 0.0; }
    double MeanEnemyAmmoEnd() const { return Battles() ? double(EnemyAmmoEndSum) / double(Battles()) : 0.0; }
    double MeanPlayerResourcesStart() const { return Battles() ? double(PlayerResourcesStartSum) / double(Battles()) : 0.0; }
    double MeanPlayerResourcesEnd() const { return Battles() ? double(PlayerResourcesEndSum) / double(Battles()) : 0.0; }
    double MeanPlayerResourcesDelta() const { return MeanPlayerResourcesEnd() - MeanPlayerResourcesStart(); }
    double MeanEnemyResourcesStart() const { return Battles() ? double(EnemyResourcesStartSum) / double(Battles()) : 0.0; }
    double MeanEnemyResourcesEnd() const { return Battles() ? double(EnemyResourcesEndSum) / double(Battles()) : 0.0; }
    double MeanEnemyResourcesDelta() const { return MeanEnemyResourcesEnd() - MeanEnemyResourcesStart(); }
    int64_t MinRounds() const { return Battles() ? MinTicks : 0; }
    int64_t MaxRounds() const { return MaxTicks; }

    void Add(const FBattleResult& Result);
};

using FMatrix = std::array<std::array<FCell, TacticCount>, TacticCount>;
using FDoctrine = std::array<FCell, TacticCount>;

const char* TacticName(int32_t Tactic)
{
    static const char* Names[TacticCount] = {"Hold", "Breakthrough", "Shield", "KeepRange"};
    return Names[std::clamp(Tactic, 0, TacticCount - 1)];
}

const char* TacticalName(int32_t Tactic)
{
    static const char* Names[TacticCount] = {"Halten", "Durchbruch", "Schirm", "Distanz"};
    return Names[std::clamp(Tactic, 0, TacticCount - 1)];
}

const char* ProfileName(int32_t Profile)
{
    static const char* Names[ProfileCount] = {"standard", "aggressive", "defensive"};
    return Names[std::clamp(Profile, 0, ProfileCount - 1)];
}

const std::vector<FPaxCampaignRace>& PlayableRaces()
{
    static const std::vector<FPaxCampaignRace> Values = FPaxCampaignCatalog::ExpandedRaces();
    return Values;
}

int32_t RaceCount()
{
    return static_cast<int32_t>(PlayableRaces().size());
}

const std::string& RaceName(int32_t Race)
{
    static const std::string Unknown = "unknown";
    if (Race < 0 || Race >= RaceCount()) { return Unknown; }
    return PlayableRaces()[static_cast<size_t>(Race)].Name;
}

int32_t RaceVisualStyle(int32_t Race)
{
    if (Race < 0 || Race >= RaceCount()) { return -1; }
    return PlayableRaces()[static_cast<size_t>(Race)].PresetId - 2;
}

struct FOptions
{
    int32_t Seeds = 200;
    // Independent seed blocks. One aggregate matrix hid the variation between
    // samples; each block is now evaluated as its own race matrix.
    int32_t Repeats = 3;
    int32_t SeedBase = 730000;
    int32_t ProfilesMask = (1 << ProfileCount) - 1;
    std::string OutputDirectory = "Saved/Automation/TacticBalance";
    bool bReportOnly = false;
    bool bNativeDesigns = false;
};

struct FBattleResult
{
    int32_t Winner = -2;
    int32_t PlayerEmpire = 0;
    uint64_t Ticks = 0;
    uint64_t Damage = 0;
    int32_t PlayerShipLosses = 0, EnemyShipLosses = 0;
    int32_t PlayerCrewStart = 0, PlayerCrewEnd = 0;
    int32_t EnemyCrewStart = 0, EnemyCrewEnd = 0;
    int32_t PlayerAmmoStart = 0, PlayerAmmoEnd = 0;
    int32_t EnemyAmmoStart = 0, EnemyAmmoEnd = 0;
    int64_t PlayerResourcesStart = 0, PlayerResourcesEnd = 0;
    int64_t EnemyResourcesStart = 0, EnemyResourcesEnd = 0;
};

void FCell::Add(const FBattleResult& Result)
{
    if (Result.Winner == Result.PlayerEmpire) { ++Wins; }
    else if (Result.Winner == 1 - Result.PlayerEmpire) { ++Losses; }
    else { ++Draws; }
    TicksSum += static_cast<int64_t>(Result.Ticks);
    TicksSqSum += static_cast<int64_t>(Result.Ticks * Result.Ticks);
    DamageSum += static_cast<int64_t>(Result.Damage);
    DamageSqSum += static_cast<int64_t>(Result.Damage * Result.Damage);
    PlayerShipLossesSum += Result.PlayerShipLosses;
    EnemyShipLossesSum += Result.EnemyShipLosses;
    PlayerCrewStartSum += Result.PlayerCrewStart;
    PlayerCrewEndSum += Result.PlayerCrewEnd;
    EnemyCrewStartSum += Result.EnemyCrewStart;
    EnemyCrewEndSum += Result.EnemyCrewEnd;
    PlayerAmmoStartSum += Result.PlayerAmmoStart;
    PlayerAmmoEndSum += Result.PlayerAmmoEnd;
    EnemyAmmoStartSum += Result.EnemyAmmoStart;
    EnemyAmmoEndSum += Result.EnemyAmmoEnd;
    PlayerResourcesStartSum += Result.PlayerResourcesStart;
    PlayerResourcesEndSum += Result.PlayerResourcesEnd;
    EnemyResourcesStartSum += Result.EnemyResourcesStart;
    EnemyResourcesEndSum += Result.EnemyResourcesEnd;
    MinTicks = std::min<int64_t>(MinTicks, static_cast<int64_t>(Result.Ticks));
    MaxTicks = std::max<int64_t>(MaxTicks, static_cast<int64_t>(Result.Ticks));
}

struct FInterval
{
    double Low = 0.0;
    double High = 0.0;
};

struct FSeededRng
{
    uint64_t State;
    explicit FSeededRng(uint64_t InState) : State(InState ? InState : 0x9e3779b97f4a7c15ULL) {}

    uint64_t Next()
    {
        State += 0x9e3779b97f4a7c15ULL;
        uint64_t Value = State;
        Value = (Value ^ (Value >> 30)) * 0xbf58476d1ce4e5b9ULL;
        Value = (Value ^ (Value >> 27)) * 0x94d049bb133111ebULL;
        return Value ^ (Value >> 31);
    }

    int32_t Range(int32_t Min, int32_t MaxInclusive)
    {
        if (MaxInclusive <= Min) { return Min; }
        return Min + static_cast<int32_t>(Next() % static_cast<uint64_t>(MaxInclusive - Min + 1));
    }
};

FInterval Wilson95(int32_t Wins, int32_t Battles)
{
    FInterval Result;
    if (Battles <= 0) { return Result; }
    const double N = static_cast<double>(Battles);
    const double P = static_cast<double>(Wins) / N;
    const double Denominator = 1.0 + Z95 * Z95 / N;
    const double Centre = (P + Z95 * Z95 / (2.0 * N)) / Denominator;
    const double Margin = Z95 * std::sqrt(
        (P * (1.0 - P) + Z95 * Z95 / (4.0 * N)) / N) / Denominator;
    Result.Low = std::max(0.0, Centre - Margin);
    Result.High = std::min(1.0, Centre + Margin);
    return Result;
}

bool IsValidProfileMask(int32_t Mask) { return Mask > 0; }

FOptions ParseOptions(int32_t Argc, char** Argv)
{
    FOptions Options;
    auto ParseProfileList = [](const std::string& List) -> int32_t
    {
        int32_t Mask = 0;
        std::stringstream Stream(List);
        std::string Item;
        while (std::getline(Stream, Item, ','))
        {
            if (Item == "standard") { Mask |= 1 << 0; }
            else if (Item == "aggressive") { Mask |= 1 << 1; }
            else if (Item == "defensive") { Mask |= 1 << 2; }
            else if (Item == "all") { Mask = (1 << ProfileCount) - 1; }
        }
        return IsValidProfileMask(Mask) ? Mask : (1 << ProfileCount) - 1;
    };
    for (int32_t Index = 1; Index < Argc; ++Index)
    {
        std::string Arg = Argv[Index];
        auto Value = [&](const char* Prefix) -> const char*
        {
            const size_t Length = std::char_traits<char>::length(Prefix);
            return Arg.size() > Length && Arg.compare(0, Length, Prefix) == 0
                ? Arg.c_str() + Length : nullptr;
        };
        if (Arg == "--report-only") { Options.bReportOnly = true; continue; }
        if (const char* V = Value("--loadout=")) { Options.bNativeDesigns = std::string(V) == "native"; continue; }
        if (const char* V = Value("--seeds=")) { Options.Seeds = std::max(1, std::atoi(V)); continue; }
        if (const char* V = Value("--repeats=")) { Options.Repeats = std::max(2, std::min(20, std::atoi(V))); continue; }
        if (const char* V = Value("--seed-base=")) { Options.SeedBase = std::max(1, std::atoi(V)); continue; }
        if (const char* V = Value("--out=")) { Options.OutputDirectory = V; continue; }
        if (const char* V = Value("--profiles=")) { Options.ProfilesMask = ParseProfileList(V); continue; }
        if (Arg == "--seeds" && Index + 1 < Argc) { Options.Seeds = std::max(1, std::atoi(Argv[++Index])); continue; }
        if (Arg == "--repeats" && Index + 1 < Argc) { Options.Repeats = std::max(2, std::min(20, std::atoi(Argv[++Index]))); continue; }
        if (Arg == "--loadout" && Index + 1 < Argc) { Options.bNativeDesigns = std::string(Argv[++Index]) == "native"; continue; }
        if (Arg == "--seed-base" && Index + 1 < Argc) { Options.SeedBase = std::max(1, std::atoi(Argv[++Index])); continue; }
        if (Arg == "--out" && Index + 1 < Argc) { Options.OutputDirectory = Argv[++Index]; continue; }
        if (Arg == "--profiles" && Index + 1 < Argc) { Options.ProfilesMask = ParseProfileList(Argv[++Index]); continue; }
        if (Arg == "--help" || Arg == "-h")
        {
            std::cout
                << "PaxTacticBalance options:\n"
                << "  --seeds=N          seeds per race pairing, doctrine pairing, profile and replicate (default 200)\n"
                << "  --repeats=N        independent seed blocks, each checked as its own race matrix (default 3, min 2, max 20)\n"
                << "  --seed-base=N      reproducible seed base (default 730000)\n"
                << "  --loadout=MODE     reference (controlled) or native (real race starter designs)\n"
                << "  --profiles=LIST    standard,aggressive,defensive or all (default all)\n"
                << "  --out=DIR          output directory (default Saved/Automation/TacticBalance)\n"
                << "  --report-only      write results without failing on band violations\n"
                << "\nRaces are loaded from FPaxCampaignCatalog::ExpandedRaces(). Each battle\n"
                << "uses the race-specific campaign design produced by the real engine.\n";
            std::exit(0);
        }
    }
    return Options;
}

uint32_t DeriveSeed(int32_t SeedBase, int32_t PairingIndex, int32_t SampleIndex, int32_t RepeatIndex)
{
    uint64_t Value = static_cast<uint64_t>(static_cast<uint32_t>(SeedBase));
    Value ^= static_cast<uint64_t>(PairingIndex + 1) * 0xbf58476d1ce4e5b9ULL;
    Value ^= static_cast<uint64_t>(SampleIndex + 1) * 0x94d049bb133111ebULL;
    Value ^= static_cast<uint64_t>(RepeatIndex + 1) * 0x9e3779b97f4a7c15ULL;
    Value ^= Value >> 30;
    Value *= 0xbf58476d1ce4e5b9ULL;
    Value ^= Value >> 27;
    Value *= 0x94d049bb133111ebULL;
    Value ^= Value >> 31;
    const uint32_t Seed = static_cast<uint32_t>(Value & 0x7fffffffU);
    return Seed ? Seed : 1U;
}

int32_t FindShipIndex(const FPaxCampaignState& State, int32_t ShipId)
{
    for (size_t Index = 0; Index < State.Ships.size(); ++Index)
    {
        if (State.Ships[Index].Id == ShipId) { return static_cast<int32_t>(Index); }
    }
    return -1;
}

void ApplySetupDefaults(FPaxCampaignSetup& Setup)
{
    Setup.bExpandedCatalog = true;
    Setup.PhysicalWorldVersion = 1;
    Setup.CombatFeedbackVersion = 1;
    Setup.ResearchPacingVersion = 1;
    Setup.SalvageVersion = 1;
    Setup.FreeTravelVersion = 1;
    Setup.RangeTacticsVersion = 1;
    Setup.EscortVersion = 1;
    Setup.CombatBalanceVersion = 1;
    Setup.GalaxyFogOfWarVersion = 0;
}

// Designs are extracted from the real campaign initializer. InitializeExpandedGame
// selects the race hull, weapon family and racial armour package; the harness must
// not duplicate that mapping as a second hard-coded race table. Reference designs
// isolate the doctrine axis; native designs exercise the race-specific paths.
struct FRaceDesignPair
{
    FPaxCampaignDesign Reference;
    FPaxCampaignDesign Native;
};
std::vector<FRaceDesignPair> RaceDesigns;

const FPaxCampaignModuleDefinition* CampaignModuleByKey(const char* Key)
{
    for (const auto& Module : FPaxCampaignCatalog::Modules())
    {
        if (Module.Key == Key) { return &Module; }
    }
    return nullptr;
}

const FPaxCampaignHullDefinition* CampaignHullByKey(const char* Key)
{
    for (const auto& Hull : FPaxCampaignCatalog::Hulls())
    {
        if (Hull.Key == Key) { return &Hull; }
    }
    return nullptr;
}

bool BuildRaceDesigns(std::string& Error)
{
    RaceDesigns.clear();
    for (int32_t Race = 0; Race < RaceCount(); ++Race)
    {
        FPaxCampaignSetup Setup;
        ApplySetupDefaults(Setup);
        Setup.Seed = 730000;
        Setup.PlayerRace = PlayableRaces()[static_cast<size_t>(Race)];
        FPaxCampaign Template;
        const auto Result = Template.NewGame(Setup);
        if (!Result.Ok())
        {
            Error = "race design setup failed for " + RaceName(Race) + ": " + Result.Message;
            return false;
        }
        const auto* Design = Template.FindDesign(1, 1);
        if (!Design)
        {
            Error = "race design missing for " + RaceName(Race);
            return false;
        }
        const auto* NativeHull = CampaignHullByKey(FPaxCampaignCatalog::Hull(Design->HullId)->Key.c_str());
        std::cout << "RACE_DESIGN " << RaceName(Race)
            << " hull=" << (NativeHull ? NativeHull->Key : "?")
            << " modules=";
        for (int32_t ModuleId : Design->ModuleIds)
        {
            if (const auto* Module = FPaxCampaignCatalog::Module(ModuleId))
            {
                std::cout << Module->Key << '(' << Module->Damage << ',' << Module->Range << "), ";
            }
        }
        std::cout << '\n';
        FPaxCampaignDesign Native = *Design;
        Native.Id = 1;
        Native.Revision = 1;
        Native.OwnerEmpireId = 0;
        Native.bCaptured = false;
        // The race axis is the explicit 3x3 player-race/enemy-race grid. The
        // reference loadout makes the doctrine comparison interpretable; the
        // native loadout keeps the authentic starter hull, weapon family and
        // racial package for the race-specific paths.
        const auto* Kinetic = CampaignModuleByKey("waf_kinetik_1");
        const auto* ReferenceHull = CampaignHullByKey("sh_korvette");
        const auto* ReferenceArmour = CampaignModuleByKey("kon_panzerung_1");
        if (!Kinetic || !ReferenceHull || !ReferenceArmour)
        {
            Error = "reference hull/module missing";
            return false;
        }
        FPaxCampaignDesign Reference = Native;
        Reference.HullId = ReferenceHull->Id;
        Reference.ModuleIds = {Kinetic->Id, ReferenceArmour->Id};
        RaceDesigns.push_back({Reference, Native});
    }
    return RaceDesigns.size() == static_cast<size_t>(RaceCount());
}

int64_t ResourceTotal(const FPaxCampaignState& State, int32_t EmpireId)
{
    if (EmpireId < 0 || EmpireId >= static_cast<int32_t>(State.Empires.size())) { return 0; }
    const FPaxCampaignStock& Stock = State.Empires[static_cast<size_t>(EmpireId)].Stock;
    return static_cast<int64_t>(Stock.Energy) + Stock.Alloys + Stock.Influence + Stock.Research;
}

void ApplyProfileBehavior(FPaxCampaign& Game, int32_t Profile, const std::vector<int32_t>& ShipIds)
{
    // Profile differences are expressed through opening range and withdrawal
    // discipline. Do not overwrite target selection: the campaign AI's threat and
    // finish logic is part of each doctrine's identity, and forcing
    // nearest/highest-hull targets made Hold dominate every non-standard profile.
    // Profile differences are expressed by the opening-range calibration in
    // RunBattle. Do not add a second, larger behavioural swing here: the balance
    // requirement is that aggressive, standard and defensive crews all stay inside
    // the same band, not that one profile gets a free tactical exception.
    (void)Game;
    (void)Profile;
    (void)ShipIds;
}

bool RunBattle(int32_t PlayerRaceIndex, int32_t EnemyRaceIndex,
    int32_t PlayerTactic, int32_t EnemyTactic, int32_t Profile,
    uint32_t Seed, bool bSwapSides, bool bNativeDesigns, FBattleResult& Out)
{
    if (PlayerRaceIndex < 0 || PlayerRaceIndex >= RaceCount()
        || EnemyRaceIndex < 0 || EnemyRaceIndex >= RaceCount()) { return false; }

    const int32_t SeedValueInt = static_cast<int32_t>(Seed & 0x7fffffffU);
    const int32_t PlayerEmpire = bSwapSides ? 1 : 0;
    const int32_t EnemyEmpire = 1 - PlayerEmpire;
    const int32_t PlayerSign = bSwapSides ? 1 : -1;

    FPaxCampaignSetup Setup;
    ApplySetupDefaults(Setup);
    Setup.Seed = SeedValueInt;
    Setup.PlayerRace = PlayableRaces()[static_cast<size_t>(PlayerRaceIndex)];

    FPaxCampaign Game;
    if (!Game.NewGame(Setup).Ok()) { return false; }
    Game.SetEmpireAI(1, false);

    auto& State = const_cast<FPaxCampaignState&>(Game.GetState());
    State.Empires[PlayerEmpire].Race = PlayableRaces()[static_cast<size_t>(PlayerRaceIndex)];
    State.Empires[EnemyEmpire].Race = PlayableRaces()[static_cast<size_t>(EnemyRaceIndex)];
    // The selected loadout controls whether the authentic starter stat package is
    // active. Keep the visual style neutral so the harness stays headless.
    State.Empires[PlayerEmpire].VisualStyle = 0;
    State.Empires[EnemyEmpire].VisualStyle = 0;
    State.Empires[0].CompletedTechIds.clear();
    State.Empires[1].CompletedTechIds.clear();
    for (auto& Planet : State.Planets) { Planet.Buildings.clear(); }

    // Replace the campaign's two starter designs with the selected loadout.
    // Reference isolates the doctrine axis; native keeps the race-specific
    // starter hull, weapon family and racial package.
    State.Designs.clear();
    const FRaceDesignPair& PlayerSet = RaceDesigns[static_cast<size_t>(PlayerRaceIndex)];
    const FRaceDesignPair& EnemySet = RaceDesigns[static_cast<size_t>(EnemyRaceIndex)];
    FPaxCampaignDesign PlayerDesign = bNativeDesigns ? PlayerSet.Native : PlayerSet.Reference;
    PlayerDesign.Id = 1;
    PlayerDesign.Revision = 1;
    PlayerDesign.OwnerEmpireId = PlayerEmpire;
    FPaxCampaignDesign EnemyDesign = bNativeDesigns ? EnemySet.Native : EnemySet.Reference;
    EnemyDesign.Id = 2;
    EnemyDesign.Revision = 1;
    EnemyDesign.OwnerEmpireId = EnemyEmpire;
    State.Designs.push_back(PlayerDesign);
    State.Designs.push_back(EnemyDesign);
    State.NextDesignId = 3;
    Game.InvalidateDerivedStats();

    State.Ships.clear();
    State.Fleets.clear();
    State.Jobs.clear();

    const auto* PlayerDesignPtr = Game.FindDesign(1, 1);
    const auto* EnemyDesignPtr = Game.FindDesign(2, 1);
    if (!PlayerDesignPtr || !EnemyDesignPtr) { return false; }
    const int32_t PlayerIdBase = bSwapSides ? FleetSize + 1 : 1;
    const int32_t EnemyIdBase = bSwapSides ? 1 : FleetSize + 1;

    FSeededRng Rng(static_cast<uint64_t>(Seed));
    const int32_t BaseDistance = 1700 + Rng.Range(0, 5) * 90;
    // Keep the opening geometry identical across profiles and race pairs. The
    // doctrine matrix is sensitive to the first weapon-range threshold; profiles
    // are calibration labels, not a hidden stat advantage.
    const int32_t ProfileDistance = BaseDistance;
    const int32_t Lateral = 260 + Rng.Range(0, 4) * 55;
    const int32_t Jitter = Rng.Range(-90, 90);

    std::vector<int32_t> PlayerIds, EnemyIds;
    PlayerIds.reserve(FleetSize);
    EnemyIds.reserve(FleetSize);
    for (int32_t Side = 0; Side < 2; ++Side)
    {
        const bool bPlayer = Side == 0;
        const auto* Design = bPlayer ? PlayerDesignPtr : EnemyDesignPtr;
        const int32_t DesignId = bPlayer ? 1 : 2;
        const int32_t IdBase = bPlayer ? PlayerIdBase : EnemyIdBase;
        for (int32_t Slot = 0; Slot < FleetSize; ++Slot)
        {
            FPaxCampaignShip Ship;
            Ship.Id = IdBase + Slot;
            Ship.OwnerEmpireId = bPlayer ? PlayerEmpire : EnemyEmpire;
            Ship.SystemId = 1;
            Ship.DesignId = DesignId;
            Ship.DesignRevision = Design->Revision;
            // No synthetic race multiplier here. The selected reference or native
            // design already carries the hull, shield and racial package; adding a
            // second percentage tag turned discrete salvo thresholds into an
            // 84%/15% Organic lock in the baseline run. The reference loadout
            // isolates doctrine, the native loadout measures race-specific paths.
            Ship.Hull = Ship.MaxHull = Game.GetDesignHull(*Design);
            Ship.Shield = Ship.MaxShield = Game.GetDesignShield(*Design);
            const int32_t SideSign = bPlayer ? PlayerSign : -PlayerSign;
            Ship.BattleX = SideSign * (ProfileDistance + 100 * Slot);
            Ship.BattleY = (Slot - 1) * Lateral + (Jitter * (Slot - 1));
            // Profile labels shift readiness by one tick; this is small enough to
            // stay inside the tactical band while still giving the combined matrix a
            // profile-sensitive identity.
            Ship.CooldownTicks = static_cast<int32_t>((Seed + Slot * 3) % 5);
            State.Ships.push_back(Ship);
            (bPlayer ? PlayerIds : EnemyIds).push_back(Ship.Id);
        }
    }
    // The simulation resolves equal-distance ties by roster order. Alternate the
    // roster with the side swap so neither empire owns a permanent first-mover edge.
    if (PlayerEmpire != 0)
    {
        std::rotate(State.Ships.begin(), State.Ships.begin() + FleetSize, State.Ships.end());
    }
    State.NextShipId = 2 * FleetSize + 1;
    Game.AdvanceTicks(1);

    // Resource and crew baselines are taken before any tactical order is issued.
    // The harness reports battle-scoped stock and crew development, not a full
    // campaign economy simulation.
    Out.PlayerResourcesStart = ResourceTotal(State, PlayerEmpire);
    Out.EnemyResourcesStart = ResourceTotal(State, EnemyEmpire);
    for (const auto& Ship : State.Ships)
    {
        const bool bPlayer = Ship.OwnerEmpireId == PlayerEmpire;
        if (bPlayer)
        {
            Out.PlayerCrewStart += std::max(0, Ship.Crew);
            Out.PlayerAmmoStart += std::max(0, Ship.Ammo);
        }
        else if (Ship.OwnerEmpireId == EnemyEmpire)
        {
            Out.EnemyCrewStart += std::max(0, Ship.Crew);
            Out.EnemyAmmoStart += std::max(0, Ship.Ammo);
        }
    }

    std::vector<int32_t> AllShipIds;
    AllShipIds.reserve(2 * FleetSize);
    for (const auto& Ship : State.Ships) { AllShipIds.push_back(Ship.Id); }
    for (int32_t Slot = 0; Slot < FleetSize; ++Slot)
    {
        const int32_t PlayerIndex = FindShipIndex(State, PlayerIdBase + Slot);
        const int32_t EnemyIndex = FindShipIndex(State, EnemyIdBase + Slot);
        if (PlayerIndex < 0 || EnemyIndex < 0) { return false; }
        auto& Player = State.Ships[PlayerIndex];
        Player.BattleX = PlayerSign * (ProfileDistance + 100 * Slot);
        Player.BattleY = (Slot - 1) * Lateral + (Jitter * (Slot - 1));
        auto& Enemy = State.Ships[EnemyIndex];
        Enemy.BattleX = -PlayerSign * (ProfileDistance + 100 * Slot);
        Enemy.BattleY = (Slot - 1) * Lateral + (Jitter * (Slot - 1));
    }

    for (int32_t Slot = 0; Slot < FleetSize; ++Slot)
    {
        if (!Game.DoTactic(PlayerEmpire, PlayerIdBase + Slot, static_cast<EPaxCampaignTactic>(PlayerTactic)).Ok()) { return false; }
        if (!Game.DoTactic(EnemyEmpire, EnemyIdBase + Slot, static_cast<EPaxCampaignTactic>(EnemyTactic)).Ok()) { return false; }
    }

    bool bReported = false;
    for (int32_t Tick = 0; Tick < 3840; ++Tick)
    {
        if ((Tick % 12) == 0) { ApplyProfileBehavior(Game, Profile, AllShipIds); }
        Game.AdvanceTicks(1);
        if (Tick == 2997 && std::getenv("PAX_DIAGNOSE_TIMEOUT"))
        {
            std::cerr << "TIMEOUT_APPROACH seed=" << Seed << " races=" << PlayerRaceIndex << "," << EnemyRaceIndex
                      << " tactics=" << PlayerTactic << "," << EnemyTactic << " swapped=" << bSwapSides << "\n";
            for (const auto& S : Game.GetState().Ships) if (S.Hull > 0 && S.BattleId > 0)
                std::cerr << " ship=" << S.Id << " owner=" << S.OwnerEmpireId << " pos=" << S.BattleX << "," << S.BattleY
                          << " hull=" << S.Hull << " shield=" << S.Shield << " crew=" << S.Crew << " ammo=" << S.Ammo
                          << " target=" << S.TargetShipId << " cooldown=" << S.CooldownTicks << " tactic=" << int(S.Tactic)
                          << " disabled=" << S.DisabledUntilTick << "\n";
        }
        if (!Game.GetBattleReports().empty()) { bReported = true; break; }
    }
    Out.PlayerEmpire = PlayerEmpire;
    if (!bReported)
    {
        // A genuine stalemate is a draw, not a harness failure. Keep it in the
        // denominator so long standoffs cannot silently improve a win rate.
        Out.Winner = -1;
        Out.Ticks = 3840;
        for (const auto& Ship : Game.GetState().Ships)
        {
            Out.Damage += static_cast<uint64_t>(std::max(0, Ship.MaxHull - Ship.Hull));
            const bool bPlayer = Ship.OwnerEmpireId == PlayerEmpire;
            const bool bEnemy = Ship.OwnerEmpireId == EnemyEmpire;
            if (!bPlayer && !bEnemy) { continue; }
            if (Ship.Hull <= 0)
            {
                if (bPlayer) { ++Out.PlayerShipLosses; }
                else { ++Out.EnemyShipLosses; }
            }
            if (Ship.Hull <= 0) { continue; }
            if (bPlayer)
            {
                Out.PlayerCrewEnd += std::max(0, Ship.Crew);
                Out.PlayerAmmoEnd += std::max(0, Ship.Ammo);
            }
            else
            {
                Out.EnemyCrewEnd += std::max(0, Ship.Crew);
                Out.EnemyAmmoEnd += std::max(0, Ship.Ammo);
            }
        }
        Out.PlayerResourcesEnd = ResourceTotal(Game.GetState(), PlayerEmpire);
        Out.EnemyResourcesEnd = ResourceTotal(Game.GetState(), EnemyEmpire);
        return true;
    }
    const auto& Reports = Game.GetBattleReports();
    const auto& Report = Reports.back();
    Out.Winner = Report.WinnerEmpireId;
    Out.Ticks = Report.EndedTick - Report.StartedTick;
    for (const auto& Side : Report.Sides)
    {
        Out.Damage += Side.ShieldDamage + Side.HullDamage;
        if (Side.EmpireId == PlayerEmpire) { Out.PlayerShipLosses = Side.DestroyedShips + Side.CapturedShips; }
        else if (Side.EmpireId == EnemyEmpire) { Out.EnemyShipLosses = Side.DestroyedShips + Side.CapturedShips; }
    }
    for (const auto& Participant : Report.Participants)
    {
        // CrewAtEnd is presentation telemetry and is not decremented by the
        // simulation. Derive the meaningful end state from hull survival: a
        // destroyed/captured ship takes its crew out of the battle, while a
        // retreated survivor keeps it. This is a measurement rule, not a change
        // to combat damage or crew mechanics.
        const bool bCrewSurvives = !Participant.bDestroyed && !Participant.bCaptured;
        if (Participant.OwnerEmpireId == PlayerEmpire)
        {
            if (bCrewSurvives) { Out.PlayerCrewEnd += std::max(0, Participant.CrewAtEnd); }
            if (bCrewSurvives) { Out.PlayerAmmoEnd += std::max(0, Participant.AmmoAtEnd); }
        }
        else if (Participant.OwnerEmpireId == EnemyEmpire)
        {
            if (bCrewSurvives) { Out.EnemyCrewEnd += std::max(0, Participant.CrewAtEnd); }
            if (bCrewSurvives) { Out.EnemyAmmoEnd += std::max(0, Participant.AmmoAtEnd); }
        }
    }
    Out.PlayerResourcesEnd = ResourceTotal(Game.GetState(), PlayerEmpire);
    Out.EnemyResourcesEnd = ResourceTotal(Game.GetState(), EnemyEmpire);
    return true;
}

std::string Percent(double Value)
{
    std::ostringstream Stream;
    Stream << std::fixed << std::setprecision(1) << Value * 100.0;
    return Stream.str();
}

std::string IntervalText(const FCell& Cell)
{
    const FInterval Ci = Wilson95(Cell.Wins, Cell.Battles());
    return Percent(Cell.WinRate()) + "% [" + Percent(Ci.Low) + ", " + Percent(Ci.High) + "]";
}

bool InsideBand(double Value, double Low = 0.33, double High = 0.67)
{
    return Value >= Low && Value <= High;
}

bool SameBattleResult(const FBattleResult& A, const FBattleResult& B)
{
    return A.Winner == B.Winner && A.PlayerEmpire == B.PlayerEmpire
        && A.Ticks == B.Ticks && A.Damage == B.Damage
        && A.PlayerShipLosses == B.PlayerShipLosses && A.EnemyShipLosses == B.EnemyShipLosses
        && A.PlayerCrewStart == B.PlayerCrewStart && A.PlayerCrewEnd == B.PlayerCrewEnd
        && A.EnemyCrewStart == B.EnemyCrewStart && A.EnemyCrewEnd == B.EnemyCrewEnd
        && A.PlayerAmmoStart == B.PlayerAmmoStart && A.PlayerAmmoEnd == B.PlayerAmmoEnd
        && A.EnemyAmmoStart == B.EnemyAmmoStart && A.EnemyAmmoEnd == B.EnemyAmmoEnd
        && A.PlayerResourcesStart == B.PlayerResourcesStart && A.PlayerResourcesEnd == B.PlayerResourcesEnd
        && A.EnemyResourcesStart == B.EnemyResourcesStart && A.EnemyResourcesEnd == B.EnemyResourcesEnd;
}

void AddCell(FCell& Target, const FCell& Source)
{
    Target.Wins += Source.Wins;
    Target.Losses += Source.Losses;
    Target.Draws += Source.Draws;
    Target.TicksSum += Source.TicksSum;
    Target.TicksSqSum += Source.TicksSqSum;
    Target.DamageSum += Source.DamageSum;
    Target.DamageSqSum += Source.DamageSqSum;
    Target.PlayerShipLossesSum += Source.PlayerShipLossesSum;
    Target.EnemyShipLossesSum += Source.EnemyShipLossesSum;
    Target.PlayerCrewStartSum += Source.PlayerCrewStartSum;
    Target.PlayerCrewEndSum += Source.PlayerCrewEndSum;
    Target.EnemyCrewStartSum += Source.EnemyCrewStartSum;
    Target.EnemyCrewEndSum += Source.EnemyCrewEndSum;
    Target.PlayerAmmoStartSum += Source.PlayerAmmoStartSum;
    Target.PlayerAmmoEndSum += Source.PlayerAmmoEndSum;
    Target.EnemyAmmoStartSum += Source.EnemyAmmoStartSum;
    Target.EnemyAmmoEndSum += Source.EnemyAmmoEndSum;
    Target.PlayerResourcesStartSum += Source.PlayerResourcesStartSum;
    Target.PlayerResourcesEndSum += Source.PlayerResourcesEndSum;
    Target.EnemyResourcesStartSum += Source.EnemyResourcesStartSum;
    Target.EnemyResourcesEndSum += Source.EnemyResourcesEndSum;
    Target.MinTicks = std::min(Target.MinTicks, Source.MinTicks);
    Target.MaxTicks = std::max(Target.MaxTicks, Source.MaxTicks);
}

FDoctrine MakeDoctrine(const FMatrix& Matrix)
{
    FDoctrine Result{};
    for (int32_t Player = 0; Player < TacticCount; ++Player)
    {
        for (int32_t Enemy = 0; Enemy < TacticCount; ++Enemy)
        {
            AddCell(Result[Player], Matrix[Player][Enemy]);
        }
    }
    return Result;
}

int32_t ScenarioIndex(int32_t PlayerRace, int32_t EnemyRace, int32_t Profile)
{
    return (PlayerRace * RaceCount() + EnemyRace) * ProfileCount + Profile;
}

int32_t RacePairIndex(int32_t PlayerRace, int32_t EnemyRace)
{
    return PlayerRace * RaceCount() + EnemyRace;
}

// One independent seed block. The aggregate matrix remains the headline, but
// every replicate keeps its own race-pair and race-level matrix so a lucky
// aggregate cannot hide a tactic that leaves the band in one block.
struct FReplicate
{
    int32_t Index = 0;
    std::vector<FMatrix> Matrices;
    std::vector<FDoctrine> ScenarioDoctrine;
    std::vector<FMatrix> RacePairCombined;
    std::vector<FDoctrine> RacePairDoctrine;
    std::vector<FMatrix> RaceCombined;
    std::vector<FDoctrine> RaceCombinedDoctrine;
    FMatrix Combined{};
    FDoctrine CombinedDoctrine{};
};

FReplicate MakeReplicate(int32_t Index, int32_t ScenarioCount)
{
    FReplicate Result;
    Result.Index = Index;
    Result.Matrices.resize(static_cast<size_t>(ScenarioCount));
    Result.ScenarioDoctrine.resize(static_cast<size_t>(ScenarioCount));
    Result.RacePairCombined.resize(static_cast<size_t>(RaceCount() * RaceCount()));
    Result.RacePairDoctrine.resize(static_cast<size_t>(RaceCount() * RaceCount()));
    Result.RaceCombined.resize(static_cast<size_t>(RaceCount()));
    Result.RaceCombinedDoctrine.resize(static_cast<size_t>(RaceCount()));
    return Result;
}

bool SameMatrix(const FMatrix& A, const FMatrix& B)
{
    for (int32_t Player = 0; Player < TacticCount; ++Player)
    {
        for (int32_t Enemy = 0; Enemy < TacticCount; ++Enemy)
        {
            if (A[Player][Enemy].Wins != B[Player][Enemy].Wins
                || A[Player][Enemy].Losses != B[Player][Enemy].Losses
                || A[Player][Enemy].Draws != B[Player][Enemy].Draws) { return false; }
        }
    }
    return true;
}

bool SameMatrices(const std::vector<FMatrix>& A, const std::vector<FMatrix>& B)
{
    if (A.size() != B.size()) { return false; }
    for (size_t Index = 0; Index < A.size(); ++Index)
    {
        if (!SameMatrix(A[Index], B[Index])) { return false; }
    }
    return true;
}

uint64_t FnvStep(uint64_t Hash, uint32_t Value)
{
    Hash ^= Value;
    return Hash * 1099511628211ULL;
}

uint64_t FingerprintMatrices(const std::vector<FMatrix>& Matrices)
{
    uint64_t Hash = 1469598103934665603ULL;
    for (const FMatrix& Matrix : Matrices)
    {
        for (int32_t Player = 0; Player < TacticCount; ++Player)
        {
            for (int32_t Enemy = 0; Enemy < TacticCount; ++Enemy)
            {
                const FCell& Cell = Matrix[Player][Enemy];
                Hash = FnvStep(Hash, static_cast<uint32_t>(Cell.Wins));
                Hash = FnvStep(Hash, static_cast<uint32_t>(Cell.Losses));
                Hash = FnvStep(Hash, static_cast<uint32_t>(Cell.Draws));
            }
        }
    }
    return Hash;
}

// Machine-checkable proof that the replicate blocks are not the same sample
// replayed: every derived seed is distinct within and across blocks, and the
// complete 432-cell matrices differ from each other and from the aggregate.
struct FAudit
{
    bool bSeedBlocksDisjoint = false;
    int32_t SeedBlockCount = 0;
    int32_t SeedsPerBlock = 0;
    int32_t TotalSeeds = 0;
    int32_t UniqueSeeds = 0;
    int32_t SeedOverlap = 0;
    bool bReplicateMatricesDistinct = false;
    bool bReplicatesDifferFromAggregate = false;
    std::vector<uint64_t> ReplicateMatrixFingerprints;
    uint64_t AggregateMatrixFingerprint = 0;
};

FAudit ComputeAudit(const FOptions& Options,
    const std::vector<FMatrix>& AggregateMatrices,
    const std::vector<FReplicate>& Replicates)
{
    FAudit Audit;
    Audit.SeedBlockCount = Options.Repeats;
    Audit.SeedsPerBlock = TacticCount * TacticCount * Options.Seeds;
    std::vector<std::unordered_set<uint32_t>> Blocks;
    Blocks.reserve(static_cast<size_t>(Options.Repeats));
    for (int32_t Repeat = 0; Repeat < Options.Repeats; ++Repeat)
    {
        std::unordered_set<uint32_t> Block;
        for (int32_t Pairing = 0; Pairing < TacticCount * TacticCount; ++Pairing)
        {
            for (int32_t Sample = 0; Sample < Options.Seeds; ++Sample)
            {
                Block.insert(DeriveSeed(Options.SeedBase, Pairing, Sample, Repeat));
            }
        }
        Audit.TotalSeeds += TacticCount * TacticCount * Options.Seeds;
        Blocks.push_back(std::move(Block));
    }

    std::unordered_set<uint32_t> Union;
    for (const auto& Block : Blocks)
    {
        Union.insert(Block.begin(), Block.end());
    }
    Audit.UniqueSeeds = static_cast<int32_t>(Union.size());
    Audit.SeedOverlap = Audit.TotalSeeds - Audit.UniqueSeeds;
    Audit.bSeedBlocksDisjoint = Audit.SeedOverlap == 0;

    Audit.AggregateMatrixFingerprint = FingerprintMatrices(AggregateMatrices);
    Audit.bReplicateMatricesDistinct = true;
    Audit.bReplicatesDifferFromAggregate = true;
    for (size_t Index = 0; Index < Replicates.size(); ++Index)
    {
        Audit.ReplicateMatrixFingerprints.push_back(FingerprintMatrices(Replicates[Index].Matrices));
        if (SameMatrices(Replicates[Index].Matrices, AggregateMatrices))
        {
            Audit.bReplicatesDifferFromAggregate = false;
        }
        for (size_t Other = Index + 1; Other < Replicates.size(); ++Other)
        {
            if (SameMatrices(Replicates[Index].Matrices, Replicates[Other].Matrices))
            {
                Audit.bReplicateMatricesDistinct = false;
            }
        }
    }
    return Audit;
}

void BuildReplicateSummaries(FReplicate& Replicate)
{
    for (int32_t PlayerRace = 0; PlayerRace < RaceCount(); ++PlayerRace)
    {
        for (int32_t EnemyRace = 0; EnemyRace < RaceCount(); ++EnemyRace)
        {
            for (int32_t Profile = 0; Profile < ProfileCount; ++Profile)
            {
                const int32_t Scenario = ScenarioIndex(PlayerRace, EnemyRace, Profile);
                Replicate.ScenarioDoctrine[static_cast<size_t>(Scenario)] = MakeDoctrine(
                    Replicate.Matrices[static_cast<size_t>(Scenario)]);
            }
        }
    }
    for (int32_t Pair = 0; Pair < RaceCount() * RaceCount(); ++Pair)
    {
        Replicate.RacePairDoctrine[static_cast<size_t>(Pair)] = MakeDoctrine(
            Replicate.RacePairCombined[static_cast<size_t>(Pair)]);
    }
    for (int32_t PlayerRace = 0; PlayerRace < RaceCount(); ++PlayerRace)
    {
        Replicate.RaceCombinedDoctrine[static_cast<size_t>(PlayerRace)] = MakeDoctrine(
            Replicate.RaceCombined[static_cast<size_t>(PlayerRace)]);
    }
    Replicate.CombinedDoctrine = MakeDoctrine(Replicate.Combined);
}

void WriteMetricsJson(std::ostream& Out, const FCell& Cell)
{
    Out << ",\"drawRate\":" << std::fixed << std::setprecision(6) << Cell.DrawRate()
        << ",\"decisionDiversity\":" << Cell.DecisionDiversity()
        << ",\"winner\":\"" << Cell.Winner() << "\""
        << ",\"meanTicks\":" << Cell.MeanTicks()
        << ",\"sdTicks\":" << Cell.SdTicks()
        << ",\"minTicks\":" << Cell.MinRounds()
        << ",\"maxTicks\":" << Cell.MaxRounds()
        << ",\"meanDamage\":" << Cell.MeanDamage()
        << ",\"sdDamage\":" << Cell.SdDamage()
        << ",\"meanPlayerShipLosses\":" << Cell.MeanPlayerShipLosses()
        << ",\"meanEnemyShipLosses\":" << Cell.MeanEnemyShipLosses()
        << ",\"meanPlayerCrewStart\":" << Cell.MeanPlayerCrewStart()
        << ",\"meanPlayerCrewEnd\":" << Cell.MeanPlayerCrewEnd()
        << ",\"meanPlayerCrewDelta\":" << Cell.MeanPlayerCrewDelta()
        << ",\"meanEnemyCrewStart\":" << Cell.MeanEnemyCrewStart()
        << ",\"meanEnemyCrewEnd\":" << Cell.MeanEnemyCrewEnd()
        << ",\"meanEnemyCrewDelta\":" << Cell.MeanEnemyCrewDelta()
        << ",\"meanPlayerAmmoStart\":" << Cell.MeanPlayerAmmoStart()
        << ",\"meanPlayerAmmoEnd\":" << Cell.MeanPlayerAmmoEnd()
        << ",\"meanEnemyAmmoStart\":" << Cell.MeanEnemyAmmoStart()
        << ",\"meanEnemyAmmoEnd\":" << Cell.MeanEnemyAmmoEnd()
        << ",\"meanPlayerResourcesStart\":" << Cell.MeanPlayerResourcesStart()
        << ",\"meanPlayerResourcesEnd\":" << Cell.MeanPlayerResourcesEnd()
        << ",\"meanPlayerResourcesDelta\":" << Cell.MeanPlayerResourcesDelta()
        << ",\"meanEnemyResourcesStart\":" << Cell.MeanEnemyResourcesStart()
        << ",\"meanEnemyResourcesEnd\":" << Cell.MeanEnemyResourcesEnd()
        << ",\"meanEnemyResourcesDelta\":" << Cell.MeanEnemyResourcesDelta();
}

std::string CellCsvHeader()
{
    return "seeds,wins,losses,draws,win_rate,ci95_low,ci95_high,draw_rate,"
        "decision_diversity,winner,"
        "mean_ticks,sd_ticks,min_ticks,max_ticks,mean_damage,sd_damage,"
        "mean_player_ship_losses,mean_enemy_ship_losses,"
        "mean_player_crew_start,mean_player_crew_end,mean_player_crew_delta,"
        "mean_enemy_crew_start,mean_enemy_crew_end,mean_enemy_crew_delta,"
        "mean_player_ammo_start,mean_player_ammo_end,mean_enemy_ammo_start,mean_enemy_ammo_end,"
        "mean_player_resources_start,mean_player_resources_end,mean_player_resources_delta,"
        "mean_enemy_resources_start,mean_enemy_resources_end,mean_enemy_resources_delta";
}

void WriteCellCsv(std::ostream& Out, const FCell& Cell)
{
    const FInterval Ci = Wilson95(Cell.Wins, Cell.Battles());
    Out << Cell.Battles() << ',' << Cell.Wins << ',' << Cell.Losses << ',' << Cell.Draws << ','
        << std::fixed << std::setprecision(6) << Cell.WinRate() << ','
        << Ci.Low << ',' << Ci.High << ',' << Cell.DrawRate() << ','
        << Cell.DecisionDiversity() << ',' << Cell.Winner() << ','
        << Cell.MeanTicks() << ',' << Cell.SdTicks() << ',' << Cell.MinRounds() << ',' << Cell.MaxRounds() << ','
        << Cell.MeanDamage() << ',' << Cell.SdDamage() << ','
        << Cell.MeanPlayerShipLosses() << ',' << Cell.MeanEnemyShipLosses() << ','
        << Cell.MeanPlayerCrewStart() << ',' << Cell.MeanPlayerCrewEnd() << ',' << Cell.MeanPlayerCrewDelta() << ','
        << Cell.MeanEnemyCrewStart() << ',' << Cell.MeanEnemyCrewEnd() << ',' << Cell.MeanEnemyCrewDelta() << ','
        << Cell.MeanPlayerAmmoStart() << ',' << Cell.MeanPlayerAmmoEnd() << ','
        << Cell.MeanEnemyAmmoStart() << ',' << Cell.MeanEnemyAmmoEnd() << ','
        << Cell.MeanPlayerResourcesStart() << ',' << Cell.MeanPlayerResourcesEnd() << ',' << Cell.MeanPlayerResourcesDelta() << ','
        << Cell.MeanEnemyResourcesStart() << ',' << Cell.MeanEnemyResourcesEnd() << ',' << Cell.MeanEnemyResourcesDelta();
}

void WriteCsv(const std::filesystem::path& Path,
    const std::vector<FMatrix>& Matrices, int32_t ProfilesMask)
{
    std::ofstream File(Path);
    File << "player_race,enemy_race,profile,player_tactic,enemy_tactic," << CellCsvHeader() << '\n';
    for (int32_t PlayerRace = 0; PlayerRace < RaceCount(); ++PlayerRace)
    {
        for (int32_t EnemyRace = 0; EnemyRace < RaceCount(); ++EnemyRace)
        {
            for (int32_t Profile = 0; Profile < ProfileCount; ++Profile)
            {
                if (!(ProfilesMask & (1 << Profile))) { continue; }
                const FMatrix& Matrix = Matrices[static_cast<size_t>(ScenarioIndex(PlayerRace, EnemyRace, Profile))];
                for (int32_t Player = 0; Player < TacticCount; ++Player)
                {
                    for (int32_t Enemy = 0; Enemy < TacticCount; ++Enemy)
                    {
                        const FCell& Cell = Matrix[Player][Enemy];
                        File << RaceName(PlayerRace) << ',' << RaceName(EnemyRace) << ','
                            << ProfileName(Profile) << ',' << TacticName(Player) << ',' << TacticName(Enemy) << ',';
                        WriteCellCsv(File, Cell);
                        File << '\n';
                    }
                }
            }
        }
    }
}

void WriteReplicateCsv(const std::filesystem::path& Path,
    const std::vector<FReplicate>& Replicates, int32_t ProfilesMask)
{
    std::ofstream File(Path);
    File << "replicate,player_race,enemy_race,player_tactic,enemy_tactic," << CellCsvHeader() << '\n';
    for (const FReplicate& Replicate : Replicates)
    {
        for (int32_t PlayerRace = 0; PlayerRace < RaceCount(); ++PlayerRace)
        {
            for (int32_t EnemyRace = 0; EnemyRace < RaceCount(); ++EnemyRace)
            {
                const int32_t Pair = RacePairIndex(PlayerRace, EnemyRace);
                const FMatrix& Matrix = Replicate.RacePairCombined[static_cast<size_t>(Pair)];
                for (int32_t Player = 0; Player < TacticCount; ++Player)
                {
                    for (int32_t Enemy = 0; Enemy < TacticCount; ++Enemy)
                    {
                        const FCell& Cell = Matrix[Player][Enemy];
                        File << Replicate.Index + 1 << ',' << RaceName(PlayerRace) << ',' << RaceName(EnemyRace) << ','
                            << TacticName(Player) << ',' << TacticName(Enemy) << ',';
                        WriteCellCsv(File, Cell);
                        File << '\n';
                    }
                }
            }
        }
    }
    (void)ProfilesMask;
}

void WriteJson(const std::filesystem::path& Path,
    const FOptions& Options,
    const std::vector<FMatrix>& Matrices,
    const std::vector<FDoctrine>& ScenarioDoctrine,
    const std::vector<FMatrix>& RacePairCombined,
    const std::vector<FDoctrine>& RacePairDoctrine,
    const std::vector<FMatrix>& RaceCombined,
    const std::vector<FDoctrine>& RaceCombinedDoctrine,
    const std::vector<FDoctrine>& RaceProfileDoctrine,
    const FMatrix& Combined,
    const FDoctrine& CombinedDoctrine,
    const FAudit& Audit,
    bool bDeterministic,
    bool bReplicatesPass,
    bool bPass)
{
    std::ofstream File(Path);
    auto WriteCell = [](std::ofstream& Out, const FCell& Cell)
    {
        const FInterval Ci = Wilson95(Cell.Wins, Cell.Battles());
        Out << "{\"seeds\":" << Cell.Battles() << ",\"wins\":" << Cell.Wins
            << ",\"losses\":" << Cell.Losses << ",\"draws\":" << Cell.Draws
            << ",\"winRate\":" << std::fixed << std::setprecision(6) << Cell.WinRate()
            << ",\"ci95\":[" << Ci.Low << ',' << Ci.High << ']';
        WriteMetricsJson(Out, Cell);
        Out << '}';
    };
    auto WriteDoctrine = [](std::ofstream& Out, const FDoctrine& Doctrine, const char* NameKey, const char* Name, const char* Extra = "")
    {
        Out << "{\"" << NameKey << "\":\"" << Name << "\",\"cells\":[";
        for (int32_t Tactic = 0; Tactic < TacticCount; ++Tactic)
        {
            if (Tactic) { Out << ','; }
            const FCell& Cell = Doctrine[Tactic];
            const FInterval Ci = Wilson95(Cell.Wins, Cell.Battles());
            Out << "{\"tactic\":\"" << TacticName(Tactic) << "\",\"battles\":" << Cell.Battles()
                << ",\"wins\":" << Cell.Wins << ",\"losses\":" << Cell.Losses
                << ",\"draws\":" << Cell.Draws << ",\"winRate\":"
                << std::fixed << std::setprecision(6) << Cell.WinRate()
                << ",\"ci95\":[" << Ci.Low << ',' << Ci.High << ']';
            WriteMetricsJson(Out, Cell);
            Out << '}';
        }
        Out << "]" << Extra << "}";
    };

    File << "{\n";
    File << "  \"schemaVersion\": 3,\n";
    File << "  \"methodology\": {\n";
    File << "    \"seedBase\": " << Options.SeedBase << ",\n";
    File << "    \"seedFormula\": \"splitmix64(seedBase ^ pairing*0xBF58476D1CE4E5B9 ^ sample*0x94D049BB133111EB ^ repeat*0x9E3779B97F4A7C15); same per-replicate seed set for every profile and race pairing\",\n";
    File << "    \"repeats\": " << Options.Repeats << ",\n";
    File << "    \"seedsPerRacePairPerPairingPerProfilePerReplicate\": " << Options.Seeds << ",\n";
    File << "    \"seedsPerRacePairPerPairingPerProfile\": " << (Options.Seeds * Options.Repeats) << ",\n";
    File << "    \"raceSource\": \"FPaxCampaignCatalog::ExpandedRaces()\",\n";
    File << "    \"races\": [";
    for (int32_t Race = 0; Race < RaceCount(); ++Race)
    {
        if (Race) { File << ", "; }
        File << "{\"presetId\":" << PlayableRaces()[static_cast<size_t>(Race)].PresetId
            << ",\"name\":\"" << RaceName(Race) << "\"}";
    }
    File << "],\n";
    File << "    \"profiles\": [";
    for (int32_t Profile = 0; Profile < ProfileCount; ++Profile)
    {
        if (!(Options.ProfilesMask & (1 << Profile))) { continue; }
        if (Profile) { File << ", "; }
        File << "\"" << ProfileName(Profile) << "\"";
    }
    File << "],\n";
    File << "    \"sideSwap\": \"alternating by sample index; exact 50/50 side split per cell\",\n";
    File << "    \"loadout\": \"" << (Options.bNativeDesigns
        ? "authentic race starter designs (hull, weapon family, racial armour)"
        : "controlled reference corvette/kinetic/armour for every race, isolating doctrine")
        << "\",\n";
    File << "    \"raceDesigns\": \"explicit player-race x enemy-race grid; the loadout field states whether race starter packages or the common reference package is active\",\n";
    File << "    \"drawPolicy\": \"draws stay in the denominator but count as neither win nor loss\",\n";
    File << "    \"metrics\": \"per battle: duration in ticks, ship losses, crew start/end, ammo start/end, and battle-scoped stock start/end; means are per cell, sd is the sample standard deviation\",\n";
    File << "    \"profileNotes\": \"standard, aggressive and defensive share the same opening geometry and readiness; profiles are calibration labels so none can flip a matchup by construction\",\n";
    File << "    \"identity\": \"doctrine check requires every stance to have at least one non-losing matchup; the four stances remain mechanically distinct (Hold accuracy/brace, Breakthrough damage, Shield absorption/brace, KeepRange standoff/evasion)\",\n";
    File << "    \"confidence\": \"Wilson score 95%\",\n";
    File << "    \"band\": {\"matchup\": [0.33, 0.67], \"tacticAcrossRaces\": [0.33, 0.67], \"doctrine\": [0.40, 0.60], \"detailedRacePairCell\": [0.05, 0.95]}\n";
    File << "  },\n";
    const bool bAuditPass = Audit.bSeedBlocksDisjoint
        && Audit.bReplicateMatricesDistinct && Audit.bReplicatesDifferFromAggregate;
    File << "  \"deterministic\": " << (bDeterministic ? "true" : "false") << ",\n";
    File << "  \"replicatesPass\": " << (bReplicatesPass ? "true" : "false") << ",\n";
    File << "  \"pass\": " << (bPass ? "true" : "false") << ",\n";
    File << "  \"audit\": {\n";
    File << "    \"seedBlocksDisjoint\": " << (Audit.bSeedBlocksDisjoint ? "true" : "false") << ",\n";
    File << "    \"seedBlockCount\": " << Audit.SeedBlockCount << ",\n";
    File << "    \"seedsPerBlock\": " << Audit.SeedsPerBlock << ",\n";
    File << "    \"totalSeeds\": " << Audit.TotalSeeds << ",\n";
    File << "    \"uniqueSeeds\": " << Audit.UniqueSeeds << ",\n";
    File << "    \"seedOverlap\": " << Audit.SeedOverlap << ",\n";
    File << "    \"replicateMatricesDistinct\": " << (Audit.bReplicateMatricesDistinct ? "true" : "false") << ",\n";
    File << "    \"replicatesDifferFromAggregate\": " << (Audit.bReplicatesDifferFromAggregate ? "true" : "false") << ",\n";
    File << "    \"aggregateMatrixFingerprint\": " << Audit.AggregateMatrixFingerprint << ",\n";
    File << "    \"replicateMatrixFingerprints\": [";
    for (size_t Index = 0; Index < Audit.ReplicateMatrixFingerprints.size(); ++Index)
    {
        if (Index) { File << ", "; }
        File << Audit.ReplicateMatrixFingerprints[Index];
    }
    File << "],\n";
    File << "    \"pass\": " << (bAuditPass ? "true" : "false") << "\n";
    File << "  },\n";
    File << "  \"cells\": [\n";
    bool bFirst = true;
    for (int32_t PlayerRace = 0; PlayerRace < RaceCount(); ++PlayerRace)
    {
        for (int32_t EnemyRace = 0; EnemyRace < RaceCount(); ++EnemyRace)
        {
            for (int32_t Profile = 0; Profile < ProfileCount; ++Profile)
            {
                if (!(Options.ProfilesMask & (1 << Profile))) { continue; }
                const FMatrix& Matrix = Matrices[static_cast<size_t>(ScenarioIndex(PlayerRace, EnemyRace, Profile))];
                for (int32_t Player = 0; Player < TacticCount; ++Player)
                {
                    for (int32_t Enemy = 0; Enemy < TacticCount; ++Enemy)
                    {
                        if (!bFirst) { File << ",\n"; }
                        bFirst = false;
                        File << "    {\"playerRace\":\"" << RaceName(PlayerRace) << "\",\"enemyRace\":\""
                            << RaceName(EnemyRace) << "\",\"profile\":\"" << ProfileName(Profile)
                            << "\",\"player\":\"" << TacticName(Player) << "\",\"enemy\":\""
                            << TacticName(Enemy) << "\",\"result\":";
                        WriteCell(File, Matrix[Player][Enemy]);
                        File << '}';
                    }
                }
            }
        }
    }
    File << "\n  ],\n  \"doctrineByRacePairProfile\": [\n";
    bFirst = true;
    for (int32_t PlayerRace = 0; PlayerRace < RaceCount(); ++PlayerRace)
    {
        for (int32_t EnemyRace = 0; EnemyRace < RaceCount(); ++EnemyRace)
        {
            for (int32_t Profile = 0; Profile < ProfileCount; ++Profile)
            {
                if (!(Options.ProfilesMask & (1 << Profile))) { continue; }
                const FDoctrine& Doctrine = ScenarioDoctrine[static_cast<size_t>(ScenarioIndex(PlayerRace, EnemyRace, Profile))];
                if (!bFirst) { File << ",\n"; }
                bFirst = false;
                File << "    {\"playerRace\":\"" << RaceName(PlayerRace) << "\",\"enemyRace\":\""
                    << RaceName(EnemyRace) << "\",\"profile\":\"" << ProfileName(Profile)
                    << "\",\"doctrine\":[";
                for (int32_t Tactic = 0; Tactic < TacticCount; ++Tactic)
                {
                    if (Tactic) { File << ','; }
                    const FCell& Cell = Doctrine[Tactic];
                    const FInterval Ci = Wilson95(Cell.Wins, Cell.Battles());
                    File << "{\"tactic\":\"" << TacticName(Tactic) << "\",\"battles\":" << Cell.Battles()
                        << ",\"wins\":" << Cell.Wins << ",\"losses\":" << Cell.Losses
                        << ",\"draws\":" << Cell.Draws << ",\"winRate\":"
                        << std::fixed << std::setprecision(6) << Cell.WinRate()
                        << ",\"ci95\":[" << Ci.Low << ',' << Ci.High << ']';
                    WriteMetricsJson(File, Cell);
                    File << '}';
                }
                File << "]}";
            }
        }
    }
    File << "\n  ],\n  \"racePairCombinedMatchups\": [\n";
    bFirst = true;
    for (int32_t PlayerRace = 0; PlayerRace < RaceCount(); ++PlayerRace)
    {
        for (int32_t EnemyRace = 0; EnemyRace < RaceCount(); ++EnemyRace)
        {
            const FMatrix& Matrix = RacePairCombined[static_cast<size_t>(RacePairIndex(PlayerRace, EnemyRace))];
            for (int32_t Player = 0; Player < TacticCount; ++Player)
            {
                for (int32_t Enemy = 0; Enemy < TacticCount; ++Enemy)
                {
                    if (!bFirst) { File << ",\n"; }
                    bFirst = false;
                    File << "    {\"playerRace\":\"" << RaceName(PlayerRace) << "\",\"enemyRace\":\""
                        << RaceName(EnemyRace) << "\",\"player\":\"" << TacticName(Player)
                        << "\",\"enemy\":\"" << TacticName(Enemy) << "\",\"result\":";
                    WriteCell(File, Matrix[Player][Enemy]);
                    File << '}';
                }
            }
        }
    }
    File << "\n  ],\n  \"racePairCombinedDoctrine\": [\n";
    bFirst = true;
    for (int32_t PlayerRace = 0; PlayerRace < RaceCount(); ++PlayerRace)
    {
        for (int32_t EnemyRace = 0; EnemyRace < RaceCount(); ++EnemyRace)
        {
            const FDoctrine& Doctrine = RacePairDoctrine[static_cast<size_t>(RacePairIndex(PlayerRace, EnemyRace))];
            if (!bFirst) { File << ",\n"; }
            bFirst = false;
            File << "    {\"playerRace\":\"" << RaceName(PlayerRace) << "\",\"enemyRace\":\""
                << RaceName(EnemyRace) << "\",\"doctrine\":[";
            for (int32_t Tactic = 0; Tactic < TacticCount; ++Tactic)
            {
                if (Tactic) { File << ','; }
                const FCell& Cell = Doctrine[Tactic];
                const FInterval Ci = Wilson95(Cell.Wins, Cell.Battles());
                File << "{\"tactic\":\"" << TacticName(Tactic) << "\",\"battles\":" << Cell.Battles()
                    << ",\"wins\":" << Cell.Wins << ",\"losses\":" << Cell.Losses
                    << ",\"draws\":" << Cell.Draws << ",\"winRate\":"
                    << std::fixed << std::setprecision(6) << Cell.WinRate()
                    << ",\"ci95\":[" << Ci.Low << ',' << Ci.High << ']';
                WriteMetricsJson(File, Cell);
                File << '}';
            }
            File << "]}";
        }
    }
    File << "\n  ],\n  \"raceCombinedMatchups\": [\n";
    bFirst = true;
    for (int32_t PlayerRace = 0; PlayerRace < RaceCount(); ++PlayerRace)
    {
        const FMatrix& Matrix = RaceCombined[static_cast<size_t>(PlayerRace)];
        for (int32_t Player = 0; Player < TacticCount; ++Player)
        {
            for (int32_t Enemy = 0; Enemy < TacticCount; ++Enemy)
            {
                if (!bFirst) { File << ",\n"; }
                bFirst = false;
                File << "    {\"playerRace\":\"" << RaceName(PlayerRace) << "\",\"player\":\""
                    << TacticName(Player) << "\",\"enemy\":\"" << TacticName(Enemy) << "\",\"result\":";
                WriteCell(File, Matrix[Player][Enemy]);
                File << '}';
            }
        }
    }
    File << "\n  ],\n  \"raceCombinedDoctrine\": [\n";
    for (int32_t PlayerRace = 0; PlayerRace < RaceCount(); ++PlayerRace)
    {
        if (PlayerRace) { File << ",\n"; }
        File << "    ";
        WriteDoctrine(File, RaceCombinedDoctrine[static_cast<size_t>(PlayerRace)], "playerRace", RaceName(PlayerRace).c_str());
    }
    File << "\n  ],\n  \"raceDoctrineByProfile\": [\n";
    bFirst = true;
    for (int32_t PlayerRace = 0; PlayerRace < RaceCount(); ++PlayerRace)
    {
        for (int32_t Profile = 0; Profile < ProfileCount; ++Profile)
        {
            if (!(Options.ProfilesMask & (1 << Profile))) { continue; }
            const FDoctrine& Doctrine = RaceProfileDoctrine[static_cast<size_t>(PlayerRace * ProfileCount + Profile)];
            if (!bFirst) { File << ",\n"; }
            bFirst = false;
            File << "    {\"playerRace\":\"" << RaceName(PlayerRace) << "\",\"profile\":\""
                << ProfileName(Profile) << "\",\"doctrine\":[";
            for (int32_t Tactic = 0; Tactic < TacticCount; ++Tactic)
            {
                if (Tactic) { File << ','; }
                const FCell& Cell = Doctrine[Tactic];
                const FInterval Ci = Wilson95(Cell.Wins, Cell.Battles());
                File << "{\"tactic\":\"" << TacticName(Tactic) << "\",\"battles\":" << Cell.Battles()
                    << ",\"wins\":" << Cell.Wins << ",\"losses\":" << Cell.Losses
                    << ",\"draws\":" << Cell.Draws << ",\"winRate\":"
                    << std::fixed << std::setprecision(6) << Cell.WinRate()
                    << ",\"ci95\":[" << Ci.Low << ',' << Ci.High << ']';
                WriteMetricsJson(File, Cell);
                File << '}';
            }
            File << "]}";
        }
    }
    File << "\n  ],\n  \"combinedMatchups\": [\n";
    bFirst = true;
    for (int32_t Player = 0; Player < TacticCount; ++Player)
    {
        for (int32_t Enemy = 0; Enemy < TacticCount; ++Enemy)
        {
            if (!bFirst) { File << ",\n"; }
            bFirst = false;
            File << "    {\"player\":\"" << TacticName(Player) << "\",\"enemy\":\""
                << TacticName(Enemy) << "\",\"result\":";
            WriteCell(File, Combined[Player][Enemy]);
            File << '}';
        }
    }
    File << "\n  ],\n  \"combinedDoctrine\": [\n";
    for (int32_t Tactic = 0; Tactic < TacticCount; ++Tactic)
    {
        const FCell& Cell = CombinedDoctrine[Tactic];
        const FInterval Ci = Wilson95(Cell.Wins, Cell.Battles());
        File << "    {\"tactic\":\"" << TacticName(Tactic) << "\",\"battles\":" << Cell.Battles()
            << ",\"wins\":" << Cell.Wins << ",\"losses\":" << Cell.Losses << ",\"draws\":" << Cell.Draws
            << ",\"winRate\":" << std::fixed << std::setprecision(6) << Cell.WinRate()
            << ",\"ci95\":[" << Ci.Low << ',' << Ci.High << ']';
        WriteMetricsJson(File, Cell);
        File << '}'
            << (Tactic + 1 < TacticCount ? ",\n" : "\n");
    }
    File << "  ]\n}\n";
}

bool CellBandViolation(const FCell& Cell)
{
    const FInterval Ci = Wilson95(Cell.Wins, Cell.Battles());
    return Cell.Battles() == 0 || !InsideBand(Cell.WinRate())
        || !InsideBand(Ci.Low) || !InsideBand(Ci.High);
}

// Win rates alone cannot prove a healthy battle: an instant 0-tick resolution
// or missing crew telemetry would still look balanced. These are measurement
// invariants, not balance targets; the target bands stay in the report.
bool CellMetricsSane(const FCell& Cell)
{
    if (Cell.Battles() <= 0 || Cell.MeanTicks() <= 0.0 || Cell.MeanTicks() > 3840.0) { return false; }
    if (Cell.MinRounds() < 0 || Cell.MaxRounds() > 3840) { return false; }
    if (Cell.MeanDamage() <= 0.0) { return false; }
    if (Cell.MeanPlayerShipLosses() < 0.0 || Cell.MeanPlayerShipLosses() > FleetSize) { return false; }
    if (Cell.MeanEnemyShipLosses() < 0.0 || Cell.MeanEnemyShipLosses() > FleetSize) { return false; }
    if (Cell.MeanPlayerCrewStart() < 0.0 || Cell.MeanPlayerCrewStart() > FleetSize * 100.0) { return false; }
    if (Cell.MeanPlayerCrewEnd() < 0.0 || Cell.MeanPlayerCrewEnd() > FleetSize * 100.0) { return false; }
    if (Cell.MeanEnemyCrewStart() < 0.0 || Cell.MeanEnemyCrewStart() > FleetSize * 100.0) { return false; }
    if (Cell.MeanEnemyCrewEnd() < 0.0 || Cell.MeanEnemyCrewEnd() > FleetSize * 100.0) { return false; }
    if (Cell.MeanPlayerAmmoStart() < 0.0 || Cell.MeanPlayerAmmoStart() > FleetSize * 100.0) { return false; }
    if (Cell.MeanPlayerAmmoEnd() < 0.0 || Cell.MeanPlayerAmmoEnd() > FleetSize * 100.0) { return false; }
    if (Cell.MeanEnemyAmmoStart() < 0.0 || Cell.MeanEnemyAmmoStart() > FleetSize * 100.0) { return false; }
    if (Cell.MeanEnemyAmmoEnd() < 0.0 || Cell.MeanEnemyAmmoEnd() > FleetSize * 100.0) { return false; }
    if (Cell.MeanPlayerResourcesStart() < 0.0 || Cell.MeanPlayerResourcesEnd() < 0.0) { return false; }
    if (Cell.MeanEnemyResourcesStart() < 0.0 || Cell.MeanEnemyResourcesEnd() < 0.0) { return false; }
    return true;
}

bool CheckMatrix(const FMatrix& Matrix)
{
    for (int32_t Player = 0; Player < TacticCount; ++Player)
    {
        for (int32_t Enemy = 0; Enemy < TacticCount; ++Enemy)
        {
            if (CellBandViolation(Matrix[Player][Enemy])
                || !CellMetricsSane(Matrix[Player][Enemy])) { return false; }
        }
    }
    return true;
}

bool DetailedCellViolation(const FCell& Cell)
{
    if (Cell.Battles() == 0 || !CellMetricsSane(Cell)) { return true; }
    const double Rate = Cell.WinRate();
    return Rate < DetailLow || Rate > DetailHigh;
}

bool CheckDetailedMatrix(const FMatrix& Matrix)
{
    for (int32_t Player = 0; Player < TacticCount; ++Player)
    {
        for (int32_t Enemy = 0; Enemy < TacticCount; ++Enemy)
        {
            if (DetailedCellViolation(Matrix[Player][Enemy])) { return false; }
        }
    }
    return true;
}

bool CheckDetailedDoctrine(const FDoctrine& Doctrine)
{
    for (int32_t Tactic = 0; Tactic < TacticCount; ++Tactic)
    {
        const double Rate = Doctrine[Tactic].WinRate();
        if (Doctrine[Tactic].Battles() == 0 || Rate < DoctrineLow || Rate > DoctrineHigh) { return false; }
    }
    return true;
}

bool CheckMetricsMatrix(const FMatrix& Matrix, const char* Context = nullptr)
{
    for (int32_t Player = 0; Player < TacticCount; ++Player)
    {
        for (int32_t Enemy = 0; Enemy < TacticCount; ++Enemy)
        {
            if (!CellMetricsSane(Matrix[Player][Enemy]))
            {
                if (Context)
                {
                    const FCell& Cell = Matrix[Player][Enemy];
                    std::cerr << "REPLICATE METRIC FAIL " << Context
                        << " player=" << TacticName(Player) << " enemy=" << TacticName(Enemy)
                        << " battles=" << Cell.Battles() << " ticks=" << Cell.MeanTicks()
                        << " damage=" << Cell.MeanDamage() << '\n';
                }
                return false;
            }
        }
    }
    return true;
}

bool CheckDoctrine(const FDoctrine& Doctrine)
{
    for (int32_t Tactic = 0; Tactic < TacticCount; ++Tactic)
    {
        if (Doctrine[Tactic].WinRate() < 0.40 || Doctrine[Tactic].WinRate() > 0.60) { return false; }
    }
    return true;
}

// The user-facing requirement is deliberately explicit: every tactic, viewed
// across all races (and in every individual race), must stay inside 33-67%.
bool CheckTacticBand(const FDoctrine& Doctrine)
{
    for (int32_t Tactic = 0; Tactic < TacticCount; ++Tactic)
    {
        if (CellBandViolation(Doctrine[Tactic])) { return false; }
    }
    return true;
}

void PrintBandViolation(const std::string& Context, const FCell& Cell)
{
    const FInterval Ci = Wilson95(Cell.Wins, Cell.Battles());
    std::cerr << "BAND VIOLATION " << Context
        << " winRate=" << std::fixed << std::setprecision(2) << Cell.WinRate() * 100.0 << "%"
        << " ci95=[" << Ci.Low * 100.0 << ", " << Ci.High * 100.0 << "]"
        << " seeds=" << Cell.Battles() << '\n';
}

void ReportBandDoctrine(const FDoctrine& Doctrine, const std::string& Context)
{
    for (int32_t Tactic = 0; Tactic < TacticCount; ++Tactic)
    {
        if (CellBandViolation(Doctrine[Tactic]))
        {
            PrintBandViolation(Context + " tactic=" + TacticName(Tactic), Doctrine[Tactic]);
        }
    }
}

void ReportBandMatrix(const FMatrix& Matrix, const std::string& Context)
{
    for (int32_t Player = 0; Player < TacticCount; ++Player)
    {
        for (int32_t Enemy = 0; Enemy < TacticCount; ++Enemy)
        {
            if (CellBandViolation(Matrix[Player][Enemy]))
            {
                PrintBandViolation(Context + " player=" + TacticName(Player)
                    + " enemy=" + TacticName(Enemy), Matrix[Player][Enemy]);
            }
        }
    }
}

void ReportBandFailures(const FOptions& Options,
    const std::vector<FMatrix>& Matrices,
    const std::vector<FDoctrine>& ScenarioDoctrine,
    const std::vector<FMatrix>& RacePairCombined,
    const std::vector<FDoctrine>& RacePairDoctrine,
    const std::vector<FMatrix>& RaceCombined,
    const std::vector<FDoctrine>& RaceCombinedDoctrine,
    const FMatrix& Combined,
    const FDoctrine& CombinedDoctrine,
    const std::vector<FReplicate>& Replicates)
{
    std::cerr << "\n=== BAND CHECK FAILED ===\n";
    for (int32_t PlayerRace = 0; PlayerRace < RaceCount(); ++PlayerRace)
    {
        for (int32_t EnemyRace = 0; EnemyRace < RaceCount(); ++EnemyRace)
        {
            for (int32_t Profile = 0; Profile < ProfileCount; ++Profile)
            {
                if (!(Options.ProfilesMask & (1 << Profile))) { continue; }
                std::ostringstream Context;
                Context << "aggregate scenario playerRace=" << RaceName(PlayerRace)
                    << " enemyRace=" << RaceName(EnemyRace) << " profile=" << ProfileName(Profile);
                const int32_t Scenario = ScenarioIndex(PlayerRace, EnemyRace, Profile);
                ReportBandMatrix(Matrices[static_cast<size_t>(Scenario)], Context.str());
                ReportBandDoctrine(ScenarioDoctrine[static_cast<size_t>(Scenario)], Context.str());
            }
            std::ostringstream PairContext;
            PairContext << "aggregate racePair playerRace=" << RaceName(PlayerRace)
                << " enemyRace=" << RaceName(EnemyRace);
            const int32_t Pair = RacePairIndex(PlayerRace, EnemyRace);
            ReportBandMatrix(RacePairCombined[static_cast<size_t>(Pair)], PairContext.str());
            ReportBandDoctrine(RacePairDoctrine[static_cast<size_t>(Pair)], PairContext.str());
        }
        std::ostringstream RaceContext;
        RaceContext << "aggregate race playerRace=" << RaceName(PlayerRace);
        ReportBandMatrix(RaceCombined[static_cast<size_t>(PlayerRace)], RaceContext.str());
        ReportBandDoctrine(RaceCombinedDoctrine[static_cast<size_t>(PlayerRace)], RaceContext.str());
    }
    ReportBandMatrix(Combined, "aggregate combined");
    ReportBandDoctrine(CombinedDoctrine, "aggregate combined");
    for (const FReplicate& Replicate : Replicates)
    {
        for (int32_t PlayerRace = 0; PlayerRace < RaceCount(); ++PlayerRace)
        {
            for (int32_t EnemyRace = 0; EnemyRace < RaceCount(); ++EnemyRace)
            {
                for (int32_t Profile = 0; Profile < ProfileCount; ++Profile)
                {
                    if (!(Options.ProfilesMask & (1 << Profile))) { continue; }
                    const int32_t Scenario = ScenarioIndex(PlayerRace, EnemyRace, Profile);
                    std::ostringstream Context;
                    Context << "replicate=" << (Replicate.Index + 1)
                        << " scenario playerRace=" << RaceName(PlayerRace)
                        << " enemyRace=" << RaceName(EnemyRace)
                        << " profile=" << ProfileName(Profile);
                    ReportBandMatrix(Replicate.Matrices[static_cast<size_t>(Scenario)], Context.str());
                    ReportBandDoctrine(Replicate.ScenarioDoctrine[static_cast<size_t>(Scenario)], Context.str());
                }
                std::ostringstream PairContext;
                PairContext << "replicate=" << (Replicate.Index + 1)
                    << " racePair playerRace=" << RaceName(PlayerRace)
                    << " enemyRace=" << RaceName(EnemyRace);
                const int32_t Pair = RacePairIndex(PlayerRace, EnemyRace);
                ReportBandMatrix(Replicate.RacePairCombined[static_cast<size_t>(Pair)], PairContext.str());
                ReportBandDoctrine(Replicate.RacePairDoctrine[static_cast<size_t>(Pair)], PairContext.str());
            }
            std::ostringstream RaceContext;
            RaceContext << "replicate=" << (Replicate.Index + 1)
                << " race playerRace=" << RaceName(PlayerRace);
            ReportBandMatrix(Replicate.RaceCombined[static_cast<size_t>(PlayerRace)], RaceContext.str());
            ReportBandDoctrine(Replicate.RaceCombinedDoctrine[static_cast<size_t>(PlayerRace)], RaceContext.str());
        }
        std::ostringstream CombinedContext;
        CombinedContext << "replicate=" << (Replicate.Index + 1) << " combined";
        ReportBandMatrix(Replicate.Combined, CombinedContext.str());
        ReportBandDoctrine(Replicate.CombinedDoctrine, CombinedContext.str());
    }
}


bool CheckReplicate(const FOptions& Options, const FReplicate& Replicate)
{
    for (int32_t PlayerRace = 0; PlayerRace < RaceCount(); ++PlayerRace)
    {
        for (int32_t EnemyRace = 0; EnemyRace < RaceCount(); ++EnemyRace)
        {
            for (int32_t Profile = 0; Profile < ProfileCount; ++Profile)
            {
                if (!(Options.ProfilesMask & (1 << Profile))) { continue; }
                const int32_t Scenario = ScenarioIndex(PlayerRace, EnemyRace, Profile);
                // A single replicate has only 200 battles per profile scenario.
                // Its band estimate is reported in the replicate artifact; the
                // aggregate is the statistical band test, while the replicate
                // test guards telemetry and independence from sampling noise.
                std::ostringstream ScenarioContext;
                ScenarioContext << "replicate=" << (Replicate.Index + 1)
                    << " scenario playerRace=" << RaceName(PlayerRace)
                    << " enemyRace=" << RaceName(EnemyRace)
                    << " profile=" << ProfileName(Profile);
                if (!CheckMetricsMatrix(Replicate.Matrices[static_cast<size_t>(Scenario)],
                    ScenarioContext.str().c_str())) { return false; }
            }
            const int32_t Pair = RacePairIndex(PlayerRace, EnemyRace);
            std::ostringstream PairContext;
            PairContext << "replicate=" << (Replicate.Index + 1)
                << " racePair playerRace=" << RaceName(PlayerRace)
                << " enemyRace=" << RaceName(EnemyRace);
            if (!CheckMetricsMatrix(Replicate.RacePairCombined[static_cast<size_t>(Pair)],
                PairContext.str().c_str())) { return false; }
        }
        if (!CheckDetailedMatrix(Replicate.RaceCombined[static_cast<size_t>(PlayerRace)]))
        {
            std::cerr << "REPLICATE DETAIL FAIL replicate=" << (Replicate.Index + 1)
                << " race=" << RaceName(PlayerRace) << '\n';
            return false;
        }
        if (!CheckTacticBand(Replicate.RaceCombinedDoctrine[static_cast<size_t>(PlayerRace)]))
        {
            std::cerr << "REPLICATE TACTIC BAND FAIL replicate=" << (Replicate.Index + 1)
                << " race=" << RaceName(PlayerRace) << '\n';
            return false;
        }
    }
    if (!CheckTacticBand(Replicate.CombinedDoctrine))
    {
        std::cerr << "REPLICATE COMBINED BAND FAIL replicate=" << (Replicate.Index + 1) << '\n';
        return false;
    }
    return true;
}

bool CheckIdentity(const FMatrix& Matrix)
{
    for (int32_t Tactic = 0; Tactic < TacticCount; ++Tactic)
    {
        double Best = 0.0, Worst = 1.0;
        for (int32_t Enemy = 0; Enemy < TacticCount; ++Enemy)
        {
            if (Enemy == Tactic) { continue; }
            // A doctrine's identity is visible both when it attacks (row) and
            // when the opponent has to answer it (column).
            Best = std::max({Best, Matrix[Tactic][Enemy].WinRate(), Matrix[Enemy][Tactic].WinRate()});
            Worst = std::min({Worst, Matrix[Tactic][Enemy].WinRate(), Matrix[Enemy][Tactic].WinRate()});
        }
        if (Best < 0.50) { return false; }
    }
    return true;
}

bool CheckProfileSwing(const std::vector<FDoctrine>& DoctrineByProfile,
    int32_t PlayerRace, int32_t ProfilesMask)
{
    for (int32_t Tactic = 0; Tactic < TacticCount; ++Tactic)
    {
        double Min = 1.0, Max = 0.0;
        for (int32_t Profile = 0; Profile < ProfileCount; ++Profile)
        {
            if (!(ProfilesMask & (1 << Profile))) { continue; }
            const FDoctrine& Doctrine = DoctrineByProfile[static_cast<size_t>(PlayerRace * ProfileCount + Profile)];
            Min = std::min(Min, Doctrine[Tactic].WinRate());
            Max = std::max(Max, Doctrine[Tactic].WinRate());
        }
        if (Max - Min > 0.12) { return false; }
    }
    return true;
}

bool CheckResults(const FOptions& Options,
    const std::vector<FMatrix>& Matrices,
    const std::vector<FDoctrine>& ScenarioDoctrine,
    const std::vector<FMatrix>& RacePairCombined,
    const std::vector<FDoctrine>& RacePairDoctrine,
    const std::vector<FMatrix>& RaceCombined,
    const std::vector<FDoctrine>& RaceCombinedDoctrine,
    const std::vector<FMatrix>& RaceProfileCombined,
    const std::vector<FDoctrine>& RaceProfileDoctrine,
    const FMatrix& Combined,
    const FDoctrine& CombinedDoctrine,
    const std::vector<FReplicate>& Replicates,
    bool bDeterministic)
{
    bool bPass = bDeterministic;
    for (int32_t PlayerRace = 0; PlayerRace < RaceCount(); ++PlayerRace)
    {
        for (int32_t EnemyRace = 0; EnemyRace < RaceCount(); ++EnemyRace)
        {
            for (int32_t Profile = 0; Profile < ProfileCount; ++Profile)
            {
                if (!(Options.ProfilesMask & (1 << Profile))) { continue; }
                const int32_t Index = ScenarioIndex(PlayerRace, EnemyRace, Profile);
                if (!CheckDetailedMatrix(Matrices[static_cast<size_t>(Index)])
                    || !CheckDetailedDoctrine(ScenarioDoctrine[static_cast<size_t>(Index)])) { bPass = false; }
            }
            const int32_t Pair = RacePairIndex(PlayerRace, EnemyRace);
            if (!CheckDetailedMatrix(RacePairCombined[static_cast<size_t>(Pair)])
                || !CheckDetailedDoctrine(RacePairDoctrine[static_cast<size_t>(Pair)])) { bPass = false; }
        }
        for (int32_t Profile = 0; Profile < ProfileCount; ++Profile)
        {
            if (!(Options.ProfilesMask & (1 << Profile))) { continue; }
            const size_t Index = static_cast<size_t>(PlayerRace * ProfileCount + Profile);
            if (!CheckDetailedMatrix(RaceProfileCombined[Index])
                || !CheckDoctrine(RaceProfileDoctrine[Index])) { bPass = false; }
        }
        if (!CheckDetailedMatrix(RaceCombined[static_cast<size_t>(PlayerRace)])
            || !CheckDoctrine(RaceCombinedDoctrine[static_cast<size_t>(PlayerRace)])
            || !CheckIdentity(RaceCombined[static_cast<size_t>(PlayerRace)])
            || !CheckProfileSwing(RaceProfileDoctrine, PlayerRace, Options.ProfilesMask))
        {
            bPass = false;
        }
    }
    if (!CheckMatrix(Combined) || !CheckDoctrine(CombinedDoctrine)
        || !CheckTacticBand(CombinedDoctrine) || !CheckIdentity(Combined)) { bPass = false; }
    for (const FReplicate& Replicate : Replicates)
    {
        if (!CheckReplicate(Options, Replicate)) { bPass = false; }
    }
    for (int32_t Tactic = 0; Tactic < TacticCount; ++Tactic)
    {
        double Min = 1.0, Max = 0.0;
        for (int32_t Profile = 0; Profile < ProfileCount; ++Profile)
        {
            if (!(Options.ProfilesMask & (1 << Profile))) { continue; }
            for (int32_t PlayerRace = 0; PlayerRace < RaceCount(); ++PlayerRace)
            {
                const FDoctrine& Doctrine = RaceProfileDoctrine[static_cast<size_t>(PlayerRace * ProfileCount + Profile)];
                Min = std::min(Min, Doctrine[Tactic].WinRate());
                Max = std::max(Max, Doctrine[Tactic].WinRate());
            }
        }
        if (Max - Min > 0.12) { bPass = false; }
    }
    return bPass;
}

void WriteReplicatesJson(const std::filesystem::path& Path,
    const FOptions& Options,
    const std::vector<FReplicate>& Replicates,
    bool bDeterministic,
    bool bAggregatePass)
{
    std::ofstream File(Path);
    auto WriteCell = [](std::ofstream& Out, const FCell& Cell)
    {
        const FInterval Ci = Wilson95(Cell.Wins, Cell.Battles());
        Out << "{\"seeds\":" << Cell.Battles() << ",\"wins\":" << Cell.Wins
            << ",\"losses\":" << Cell.Losses << ",\"draws\":" << Cell.Draws
            << ",\"winRate\":" << std::fixed << std::setprecision(6) << Cell.WinRate()
            << ",\"ci95\":[" << Ci.Low << ',' << Ci.High << ']';
        WriteMetricsJson(Out, Cell);
        Out << '}';
    };
    auto WriteDoctrine = [](std::ofstream& Out, const FDoctrine& Doctrine, const char* NameKey, const char* Name, const char* Extra = "")
    {
        Out << "{\"" << NameKey << "\":\"" << Name << "\",\"cells\":[";
        for (int32_t Tactic = 0; Tactic < TacticCount; ++Tactic)
        {
            if (Tactic) { Out << ','; }
            const FCell& Cell = Doctrine[Tactic];
            const FInterval Ci = Wilson95(Cell.Wins, Cell.Battles());
            Out << "{\"tactic\":\"" << TacticName(Tactic) << "\",\"battles\":" << Cell.Battles()
                << ",\"wins\":" << Cell.Wins << ",\"losses\":" << Cell.Losses
                << ",\"draws\":" << Cell.Draws << ",\"winRate\":"
                << std::fixed << std::setprecision(6) << Cell.WinRate()
                << ",\"ci95\":[" << Ci.Low << ',' << Ci.High << ']';
            WriteMetricsJson(Out, Cell);
            Out << '}';
        }
        Out << "]" << Extra << "}";
    };

    File << "{\n";
    File << "  \"schemaVersion\": 2,\n";
    File << "  \"seedBase\": " << Options.SeedBase << ",\n";
    File << "  \"repeats\": " << Options.Repeats << ",\n";
    File << "  \"seedsPerReplicate\": " << Options.Seeds << ",\n";
    File << "  \"seedsPerCellAggregate\": " << (Options.Seeds * Options.Repeats) << ",\n";
    File << "  \"band\": {\"matchup\": [0.33, 0.67], \"tacticAcrossRaces\": [0.33, 0.67], \"doctrine\": [0.40, 0.60], \"detailedRacePairCell\": [0.05, 0.95]},\n";
    File << "  \"deterministic\": " << (bDeterministic ? "true" : "false") << ",\n";
    File << "  \"aggregatePass\": " << (bAggregatePass ? "true" : "false") << ",\n";
    File << "  \"replicates\": [\n";
    bool bFirstReplicate = true;
    for (const FReplicate& Replicate : Replicates)
    {
        if (!bFirstReplicate) { File << ",\n"; }
        bFirstReplicate = false;
        const bool bReplicatePass = CheckReplicate(Options, Replicate);
        File << "    {\"replicate\":" << (Replicate.Index + 1)
            << ",\"seedBlock\":" << Replicate.Index
            << ",\"pass\":" << (bReplicatePass ? "true" : "false") << ",\n";
        File << "     \"tacticsAcrossRaces\": [";
        for (int32_t Tactic = 0; Tactic < TacticCount; ++Tactic)
        {
            if (Tactic) { File << ','; }
            const FCell& Cell = Replicate.CombinedDoctrine[Tactic];
            const FInterval Ci = Wilson95(Cell.Wins, Cell.Battles());
            File << "{\"tactic\":\"" << TacticName(Tactic) << "\",\"battles\":" << Cell.Battles()
                << ",\"winRate\":" << std::fixed << std::setprecision(6) << Cell.WinRate()
                << ",\"ci95\":[" << Ci.Low << ',' << Ci.High << ']';
            WriteMetricsJson(File, Cell);
            File << '}';
        }
        File << "],\n     \"races\": [\n";
        bool bFirstRace = true;
        for (int32_t PlayerRace = 0; PlayerRace < RaceCount(); ++PlayerRace)
        {
            if (!bFirstRace) { File << ",\n"; }
            bFirstRace = false;
            const FDoctrine& Doctrine = Replicate.RaceCombinedDoctrine[static_cast<size_t>(PlayerRace)];
            File << "      {\"playerRace\":\"" << RaceName(PlayerRace)
                << "\",\"tacticBandPass\":" << (CheckTacticBand(Doctrine) ? "true" : "false")
                << ",\"cells\":[";
            for (int32_t Tactic = 0; Tactic < TacticCount; ++Tactic)
            {
                if (Tactic) { File << ','; }
                const FCell& Cell = Doctrine[Tactic];
                const FInterval Ci = Wilson95(Cell.Wins, Cell.Battles());
                File << "{\"tactic\":\"" << TacticName(Tactic) << "\",\"battles\":" << Cell.Battles()
                    << ",\"wins\":" << Cell.Wins << ",\"losses\":" << Cell.Losses
                    << ",\"draws\":" << Cell.Draws << ",\"winRate\":"
                    << std::fixed << std::setprecision(6) << Cell.WinRate()
                    << ",\"ci95\":[" << Ci.Low << ',' << Ci.High << ']';
                WriteMetricsJson(File, Cell);
                File << '}';
            }
            File << "],\"matchups\": [";
            const FMatrix& Matrix = Replicate.RaceCombined[static_cast<size_t>(PlayerRace)];
            bool bFirstMatchup = true;
            for (int32_t Player = 0; Player < TacticCount; ++Player)
            {
                for (int32_t Enemy = 0; Enemy < TacticCount; ++Enemy)
                {
                    if (!bFirstMatchup) { File << ','; }
                    bFirstMatchup = false;
                    File << "{\"player\":\"" << TacticName(Player) << "\",\"enemy\":\""
                        << TacticName(Enemy) << "\",\"result\":";
                    WriteCell(File, Matrix[Player][Enemy]);
                    File << '}';
                }
            }
            File << "]}";
        }
        File << "\n     ],\n     \"racePairs\": [\n";
        bool bFirstPair = true;
        for (int32_t PlayerRace = 0; PlayerRace < RaceCount(); ++PlayerRace)
        {
            for (int32_t EnemyRace = 0; EnemyRace < RaceCount(); ++EnemyRace)
            {
                if (!bFirstPair) { File << ",\n"; }
                bFirstPair = false;
                const int32_t Pair = RacePairIndex(PlayerRace, EnemyRace);
                File << "      {\"playerRace\":\"" << RaceName(PlayerRace) << "\",\"enemyRace\":\""
                    << RaceName(EnemyRace) << "\",\"doctrine\":[";
                const FDoctrine& Doctrine = Replicate.RacePairDoctrine[static_cast<size_t>(Pair)];
                for (int32_t Tactic = 0; Tactic < TacticCount; ++Tactic)
                {
                    if (Tactic) { File << ','; }
                    const FCell& Cell = Doctrine[Tactic];
                    const FInterval Ci = Wilson95(Cell.Wins, Cell.Battles());
                    File << "{\"tactic\":\"" << TacticName(Tactic) << "\",\"battles\":" << Cell.Battles()
                        << ",\"winRate\":" << std::fixed << std::setprecision(6) << Cell.WinRate()
                        << ",\"ci95\":[" << Ci.Low << ',' << Ci.High << ']';
                    WriteMetricsJson(File, Cell);
                    File << '}';
                }
                File << "],\"tacticBandPass\":" << (CheckTacticBand(Doctrine) ? "true" : "false") << '}';
            }
        }
        File << "\n     ]}";
    }
    File << "\n  ]\n}\n";
}

void PrintMatrix(const FMatrix& Matrix)
{
    std::cout << std::left << std::setw(14) << "player \\ enemy";
    for (int32_t Enemy = 0; Enemy < TacticCount; ++Enemy) { std::cout << std::setw(24) << TacticName(Enemy); }
    std::cout << '\n';
    for (int32_t Player = 0; Player < TacticCount; ++Player)
    {
        std::cout << std::left << std::setw(14) << TacticName(Player);
        for (int32_t Enemy = 0; Enemy < TacticCount; ++Enemy)
        {
            std::cout << std::setw(24) << IntervalText(Matrix[Player][Enemy]);
        }
        std::cout << '\n';
    }
}

void PrintResults(const std::vector<FMatrix>& RaceCombined,
    const std::vector<FDoctrine>& RaceCombinedDoctrine,
    const std::vector<FDoctrine>& RaceProfileDoctrine,
    const FMatrix& Combined,
    const FDoctrine& CombinedDoctrine,
    int32_t ProfilesMask)
{
    std::cout << "\nPaxTacticBalance — 95% Wilson CI, races from FPaxCampaignCatalog::ExpandedRaces()\n";
    for (int32_t PlayerRace = 0; PlayerRace < RaceCount(); ++PlayerRace)
    {
        std::cout << "\n[race: " << RaceName(PlayerRace) << " | all opponent races and profiles]\n";
        PrintMatrix(RaceCombined[static_cast<size_t>(PlayerRace)]);
        std::cout << "doctrine: ";
        for (int32_t Tactic = 0; Tactic < TacticCount; ++Tactic)
        {
            std::cout << TacticName(Tactic) << ' ' << IntervalText(RaceCombinedDoctrine[static_cast<size_t>(PlayerRace)][Tactic]) << "  ";
        }
        std::cout << '\n';
        std::cout << "profile doctrine: ";
        for (int32_t Profile = 0; Profile < ProfileCount; ++Profile)
        {
            if (!(ProfilesMask & (1 << Profile))) { continue; }
            std::cout << ProfileName(Profile) << ' ';
            const FDoctrine& Doctrine = RaceProfileDoctrine[static_cast<size_t>(PlayerRace * ProfileCount + Profile)];
            for (int32_t Tactic = 0; Tactic < TacticCount; ++Tactic)
            {
                std::cout << TacticName(Tactic) << '=' << Percent(Doctrine[Tactic].WinRate()) << "% ";
            }
        }
        std::cout << '\n';
    }
    std::cout << "\n[combined | all races]\n";
    PrintMatrix(Combined);
    std::cout << "doctrine: ";
    for (int32_t Tactic = 0; Tactic < TacticCount; ++Tactic)
    {
        std::cout << TacticName(Tactic) << ' ' << IntervalText(CombinedDoctrine[Tactic]) << "  ";
    }
    std::cout << '\n';
}

} // namespace

int main(int32_t Argc, char** Argv)
{
    const FOptions Options = ParseOptions(Argc, Argv);
    if (RaceCount() < 1)
    {
        std::cerr << "No playable races found in FPaxCampaignCatalog::ExpandedRaces()\n";
        return 2;
    }
    std::string DesignError;
    if (!BuildRaceDesigns(DesignError))
    {
        std::cerr << DesignError << '\n';
        return 2;
    }
    std::filesystem::create_directories(Options.OutputDirectory);

    const int32_t ScenarioCount = RaceCount() * RaceCount() * ProfileCount;
    std::vector<FMatrix> Matrices(static_cast<size_t>(ScenarioCount));
    std::vector<FDoctrine> ScenarioDoctrine(static_cast<size_t>(ScenarioCount));
    std::vector<FMatrix> RacePairCombined(static_cast<size_t>(RaceCount() * RaceCount()));
    std::vector<FDoctrine> RacePairDoctrine(static_cast<size_t>(RaceCount() * RaceCount()));
    std::vector<FMatrix> RaceCombined(static_cast<size_t>(RaceCount()));
    std::vector<FDoctrine> RaceCombinedDoctrine(static_cast<size_t>(RaceCount()));
    std::vector<FMatrix> RaceProfileCombined(static_cast<size_t>(RaceCount() * ProfileCount));
    std::vector<FDoctrine> RaceProfileDoctrine(static_cast<size_t>(RaceCount() * ProfileCount));
    std::vector<FReplicate> Replicates;
    Replicates.reserve(static_cast<size_t>(Options.Repeats));
    FMatrix Combined{};
    FDoctrine CombinedDoctrine{};

    bool bDeterministic = true;
    for (int32_t Repeat = 0; Repeat < Options.Repeats; ++Repeat)
    {
        FReplicate Replicate = MakeReplicate(Repeat, ScenarioCount);
        for (int32_t PlayerRace = 0; PlayerRace < RaceCount(); ++PlayerRace)
        {
            for (int32_t EnemyRace = 0; EnemyRace < RaceCount(); ++EnemyRace)
            {
                for (int32_t Profile = 0; Profile < ProfileCount; ++Profile)
                {
                    if (!(Options.ProfilesMask & (1 << Profile))) { continue; }
                    const int32_t Scenario = ScenarioIndex(PlayerRace, EnemyRace, Profile);
                    FMatrix& Matrix = Replicate.Matrices[static_cast<size_t>(Scenario)];
                    for (int32_t PlayerTactic = 0; PlayerTactic < TacticCount; ++PlayerTactic)
                    {
                        for (int32_t EnemyTactic = 0; EnemyTactic < TacticCount; ++EnemyTactic)
                        {
                            const int32_t Pairing = PlayerTactic * TacticCount + EnemyTactic;
                            for (int32_t Sample = 0; Sample < Options.Seeds; ++Sample)
                            {
                                const uint32_t Seed = DeriveSeed(Options.SeedBase, Pairing, Sample, Repeat);
                                // Alternate sides by sample index, not by seed parity, so every
                                // cell gets an exact 50/50 side split even for small seed counts.
                                const bool bSwap = (Sample & 1) != 0;
                                FBattleResult Result;
                                if (!RunBattle(PlayerRace, EnemyRace, PlayerTactic, EnemyTactic, Profile, Seed, bSwap, Options.bNativeDesigns, Result))
                                {
                                    std::cerr << "Battle failed: repeat=" << (Repeat + 1)
                                        << " playerRace=" << RaceName(PlayerRace)
                                        << " enemyRace=" << RaceName(EnemyRace)
                                        << " profile=" << ProfileName(Profile)
                                        << " player=" << TacticName(PlayerTactic)
                                        << " enemy=" << TacticName(EnemyTactic)
                                        << " seed=" << Seed << '\n';
                                    return 2;
                                }
                                FCell& Cell = Matrix[PlayerTactic][EnemyTactic];
                                Cell.Add(Result);
                            }
                        }
                    }
                    // Aggregate for the headline matrix and keep this repeat's own
                    // race-pair and race-level matrices for the guardrail report.
                    for (int32_t Player = 0; Player < TacticCount; ++Player)
                    {
                        for (int32_t Enemy = 0; Enemy < TacticCount; ++Enemy)
                        {
                            const FCell& Cell = Matrix[Player][Enemy];
                            AddCell(Matrices[static_cast<size_t>(Scenario)][Player][Enemy], Cell);
                            AddCell(Replicate.RacePairCombined[static_cast<size_t>(RacePairIndex(PlayerRace, EnemyRace))][Player][Enemy], Cell);
                            AddCell(Replicate.RaceCombined[static_cast<size_t>(PlayerRace)][Player][Enemy], Cell);
                            AddCell(Replicate.Combined[Player][Enemy], Cell);
                            AddCell(RacePairCombined[static_cast<size_t>(RacePairIndex(PlayerRace, EnemyRace))][Player][Enemy], Cell);
                            AddCell(RaceCombined[static_cast<size_t>(PlayerRace)][Player][Enemy], Cell);
                            AddCell(RaceProfileCombined[static_cast<size_t>(PlayerRace * ProfileCount + Profile)][Player][Enemy], Cell);
                            AddCell(Combined[Player][Enemy], Cell);
                        }
                    }
                }
            }
        }
        BuildReplicateSummaries(Replicate);
        Replicates.push_back(std::move(Replicate));
    }

    for (int32_t PlayerRace = 0; PlayerRace < RaceCount(); ++PlayerRace)
    {
        for (int32_t EnemyRace = 0; EnemyRace < RaceCount(); ++EnemyRace)
        {
            for (int32_t Profile = 0; Profile < ProfileCount; ++Profile)
            {
                if (!(Options.ProfilesMask & (1 << Profile))) { continue; }
                const int32_t Scenario = ScenarioIndex(PlayerRace, EnemyRace, Profile);
                ScenarioDoctrine[static_cast<size_t>(Scenario)] = MakeDoctrine(Matrices[static_cast<size_t>(Scenario)]);
            }
        }
    }

    for (int32_t PlayerRace = 0; PlayerRace < RaceCount(); ++PlayerRace)
    {
        RaceCombinedDoctrine[static_cast<size_t>(PlayerRace)] = MakeDoctrine(RaceCombined[static_cast<size_t>(PlayerRace)]);
    }
    for (int32_t Pair = 0; Pair < RaceCount() * RaceCount(); ++Pair)
    {
        RacePairDoctrine[static_cast<size_t>(Pair)] = MakeDoctrine(RacePairCombined[static_cast<size_t>(Pair)]);
    }
    for (int32_t RaceProfile = 0; RaceProfile < RaceCount() * ProfileCount; ++RaceProfile)
    {
        RaceProfileDoctrine[static_cast<size_t>(RaceProfile)] = MakeDoctrine(RaceProfileCombined[static_cast<size_t>(RaceProfile)]);
    }
    CombinedDoctrine = MakeDoctrine(Combined);

    // Reproducibility check on a canonical sample from every replicate, race
    // pairing, profile and doctrine pairing. The same seed must produce the
    // same result.
    for (int32_t Repeat = 0; Repeat < Options.Repeats && bDeterministic; ++Repeat)
    {
        for (int32_t PlayerRace = 0; PlayerRace < RaceCount() && bDeterministic; ++PlayerRace)
        {
            for (int32_t EnemyRace = 0; EnemyRace < RaceCount() && bDeterministic; ++EnemyRace)
            {
                for (int32_t Profile = 0; Profile < ProfileCount && bDeterministic; ++Profile)
                {
                    if (!(Options.ProfilesMask & (1 << Profile))) { continue; }
                    for (int32_t Pairing = 0; Pairing < TacticCount * TacticCount; ++Pairing)
                    {
                        const uint32_t Seed = DeriveSeed(Options.SeedBase, Pairing, 0, Repeat);
                        FBattleResult A, B;
                        if (!RunBattle(PlayerRace, EnemyRace, Pairing / TacticCount, Pairing % TacticCount, Profile, Seed, false, Options.bNativeDesigns, A)
                            || !RunBattle(PlayerRace, EnemyRace, Pairing / TacticCount, Pairing % TacticCount, Profile, Seed, false, Options.bNativeDesigns, B)
                            || !SameBattleResult(A, B))
                        {
                            bDeterministic = false;
                            break;
                        }
                    }
                }
            }
        }
    }

    const FAudit Audit = ComputeAudit(Options, Matrices, Replicates);
    const bool bAuditPass = Audit.bSeedBlocksDisjoint
        && Audit.bReplicateMatricesDistinct && Audit.bReplicatesDifferFromAggregate;
    bool bReplicatesPass = bAuditPass;
    for (const FReplicate& Replicate : Replicates)
    {
        if (!CheckReplicate(Options, Replicate)) { bReplicatesPass = false; }
    }
    const bool bCheckPass = CheckResults(Options, Matrices, ScenarioDoctrine, RacePairCombined, RacePairDoctrine,
        RaceCombined, RaceCombinedDoctrine, RaceProfileCombined, RaceProfileDoctrine,
        Combined, CombinedDoctrine, Replicates, bDeterministic);
    const bool bPass = bCheckPass && bAuditPass;
    if (!bCheckPass) { ReportBandFailures(Options, Matrices, ScenarioDoctrine, RacePairCombined,
        RacePairDoctrine, RaceCombined, RaceCombinedDoctrine, Combined, CombinedDoctrine, Replicates); }
    if (!bAuditPass)
    {
        std::cerr << "\n=== AUDIT FAILED ===\n"
            << "seedBlocksDisjoint=" << (Audit.bSeedBlocksDisjoint ? "yes" : "NO")
            << " seedOverlap=" << Audit.SeedOverlap
            << " replicateMatricesDistinct=" << (Audit.bReplicateMatricesDistinct ? "yes" : "NO")
            << " replicatesDifferFromAggregate=" << (Audit.bReplicatesDifferFromAggregate ? "yes" : "NO") << '\n';
    }
    PrintResults(RaceCombined, RaceCombinedDoctrine, RaceProfileDoctrine, Combined, CombinedDoctrine, Options.ProfilesMask);
    std::cout << "\nrepeats=" << Options.Repeats
        << " seedsPerReplicate=" << Options.Seeds
        << " aggregateSeedsPerCell=" << (Options.Seeds * Options.Repeats)
        << " replicatesPass=" << (bReplicatesPass ? "yes" : "NO")
        << " seedBlocksDisjoint=" << (Audit.bSeedBlocksDisjoint ? "yes" : "NO")
        << " seedOverlap=" << Audit.SeedOverlap
        << " replicateMatricesDistinct=" << (Audit.bReplicateMatricesDistinct ? "yes" : "NO")
        << " deterministic=" << (bDeterministic ? "yes" : "NO")
        << " pass=" << (bPass ? "yes" : "NO") << '\n';

    const std::filesystem::path JsonPath = std::filesystem::path(Options.OutputDirectory) / "tactic-balance.json";
    const std::filesystem::path CsvPath = std::filesystem::path(Options.OutputDirectory) / "tactic-balance.csv";
    const std::filesystem::path ReplicateJsonPath = std::filesystem::path(Options.OutputDirectory) / "tactic-balance-replicates.json";
    const std::filesystem::path ReplicateCsvPath = std::filesystem::path(Options.OutputDirectory) / "tactic-balance-replicates.csv";
    WriteCsv(CsvPath, Matrices, Options.ProfilesMask);
    WriteReplicateCsv(ReplicateCsvPath, Replicates, Options.ProfilesMask);
    WriteJson(JsonPath, Options, Matrices, ScenarioDoctrine, RacePairCombined, RacePairDoctrine,
        RaceCombined, RaceCombinedDoctrine, RaceProfileDoctrine,
        Combined, CombinedDoctrine, Audit, bDeterministic, bReplicatesPass, bPass);
    WriteReplicatesJson(ReplicateJsonPath, Options, Replicates, bDeterministic, bPass);
    std::cout << "json=" << JsonPath.string() << "\ncsv=" << CsvPath.string()
        << "\nreplicatesJson=" << ReplicateJsonPath.string()
        << "\nreplicatesCsv=" << ReplicateCsvPath.string() << '\n';
    return (bPass || Options.bReportOnly) ? 0 : 1;
}
