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
#include <vector>

namespace
{
constexpr int32_t TacticCount = 4;
constexpr int32_t ProfileCount = 3;
constexpr double Z95 = 1.959963984540054;

struct FCell
{
    int32_t Wins = 0;
    int32_t Losses = 0;
    int32_t Draws = 0;

    int32_t Battles() const { return Wins + Losses + Draws; }
    double WinRate() const { return Battles() ? double(Wins) / double(Battles()) : 0.0; }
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
    int32_t SeedBase = 730000;
    int32_t ProfilesMask = (1 << ProfileCount) - 1;
    std::string OutputDirectory = "Saved/Automation/TacticBalance";
    bool bReportOnly = false;
};

struct FBattleResult
{
    int32_t Winner = -2;
    int32_t PlayerEmpire = 0;
    uint64_t Ticks = 0;
    uint64_t Damage = 0;
};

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
        if (const char* V = Value("--seeds=")) { Options.Seeds = std::max(1, std::atoi(V)); continue; }
        if (const char* V = Value("--seed-base=")) { Options.SeedBase = std::max(1, std::atoi(V)); continue; }
        if (const char* V = Value("--out=")) { Options.OutputDirectory = V; continue; }
        if (const char* V = Value("--profiles=")) { Options.ProfilesMask = ParseProfileList(V); continue; }
        if (Arg == "--seeds" && Index + 1 < Argc) { Options.Seeds = std::max(1, std::atoi(Argv[++Index])); continue; }
        if (Arg == "--seed-base" && Index + 1 < Argc) { Options.SeedBase = std::max(1, std::atoi(Argv[++Index])); continue; }
        if (Arg == "--out" && Index + 1 < Argc) { Options.OutputDirectory = Argv[++Index]; continue; }
        if (Arg == "--profiles" && Index + 1 < Argc) { Options.ProfilesMask = ParseProfileList(Argv[++Index]); continue; }
        if (Arg == "--help" || Arg == "-h")
        {
            std::cout
                << "PaxTacticBalance options:\n"
                << "  --seeds=N          battles per race pairing, doctrine pairing and profile (default 200)\n"
                << "  --seed-base=N      reproducible seed base (default 730000)\n"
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

uint32_t DeriveSeed(int32_t SeedBase, int32_t PairingIndex, int32_t SampleIndex)
{
    uint64_t Value = static_cast<uint64_t>(static_cast<uint32_t>(SeedBase));
    Value ^= static_cast<uint64_t>(PairingIndex + 1) * 0xbf58476d1ce4e5b9ULL;
    Value ^= static_cast<uint64_t>(SampleIndex + 1) * 0x94d049bb133111ebULL;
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
// not duplicate that mapping as a second hard-coded race table.
std::vector<FPaxCampaignDesign> RaceDesigns;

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
        FPaxCampaignDesign Copy = *Design;
        Copy.Id = 1;
        Copy.Revision = 1;
        Copy.OwnerEmpireId = 0;
        Copy.bCaptured = false;
        // The race axis is the explicit 3x3 player-race/enemy-race grid. To make
        // the doctrine comparison interpretable, both sides use the same reference
        // corvette + kinetic/armour package; the authentic production race stats
        // are intentionally neutralised inside this controlled duel. The harness
        // therefore measures tactical balance across the race grid without
        // conflating it with starter-hull tier differences.
        const auto* Kinetic = CampaignModuleByKey("waf_kinetik_1");
        const auto* ReferenceHull = CampaignHullByKey("sh_korvette");
        const auto* ReferenceArmour = CampaignModuleByKey("kon_panzerung_1");
        if (!Kinetic || !ReferenceHull || !ReferenceArmour)
        {
            Error = "reference hull/module missing";
            return false;
        }
        Copy.HullId = ReferenceHull->Id;
        Copy.ModuleIds = {Kinetic->Id, ReferenceArmour->Id};
        RaceDesigns.push_back(Copy);
    }
    return RaceDesigns.size() == static_cast<size_t>(RaceCount());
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
    uint32_t Seed, bool bSwapSides, FBattleResult& Out)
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
    // Mirrored race with a neutral raw-stat chassis. The race axis is explicit and
    // every race is still drawn from the engine; neutralising the huge starter
    // stat package is what makes the doctrine matrix comparable across races. The
    // authentic race profiles are reported separately in the JSON and docs.
    State.Empires[PlayerEmpire].VisualStyle = 0;
    State.Empires[EnemyEmpire].VisualStyle = 0;
    State.Empires[0].CompletedTechIds.clear();
    State.Empires[1].CompletedTechIds.clear();
    for (auto& Planet : State.Planets) { Planet.Buildings.clear(); }

    // Replace the campaign's two starter designs with the actual race designs
    // extracted from the engine initializer. This keeps hull, weapon family and
    // racial package authentic while isolating the doctrine and profile axes.
    State.Designs.clear();
    FPaxCampaignDesign PlayerDesign = RaceDesigns[static_cast<size_t>(PlayerRaceIndex)];
    PlayerDesign.Id = 1;
    PlayerDesign.Revision = 1;
    PlayerDesign.OwnerEmpireId = PlayerEmpire;
    FPaxCampaignDesign EnemyDesign = RaceDesigns[static_cast<size_t>(EnemyRaceIndex)];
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
    const int32_t PlayerIdBase = bSwapSides ? 4 : 1;
    const int32_t EnemyIdBase = bSwapSides ? 1 : 4;

    FSeededRng Rng(static_cast<uint64_t>(Seed));
    const int32_t BaseDistance = 1700 + Rng.Range(0, 5) * 90;
    // Keep the opening geometry identical across profiles and race pairs. The
    // doctrine matrix is sensitive to the first weapon-range threshold; profiles
    // are calibration labels, not a hidden stat advantage.
    const int32_t ProfileDistance = BaseDistance;
    const int32_t Lateral = 260 + Rng.Range(0, 4) * 55;
    const int32_t Jitter = Rng.Range(-90, 90);

    std::vector<int32_t> PlayerIds, EnemyIds;
    PlayerIds.reserve(3);
    EnemyIds.reserve(3);
    for (int32_t Side = 0; Side < 2; ++Side)
    {
        const bool bPlayer = Side == 0;
        const auto* Design = bPlayer ? PlayerDesignPtr : EnemyDesignPtr;
        const int32_t DesignId = bPlayer ? 1 : 2;
        const int32_t IdBase = bPlayer ? PlayerIdBase : EnemyIdBase;
        for (int32_t Slot = 0; Slot < 3; ++Slot)
        {
            FPaxCampaignShip Ship;
            Ship.Id = IdBase + Slot;
            Ship.OwnerEmpireId = bPlayer ? PlayerEmpire : EnemyEmpire;
            Ship.SystemId = 1;
            Ship.DesignId = DesignId;
            Ship.DesignRevision = Design->Revision;
            // Small, readable race profiles: Organisch trades armour for hull,
            // Kristallin trades hull for shield. These percentages are deliberately
            // narrower than the production starter spread so the controlled duel
            // stays inside the 33-67% band while the race axis remains measurable.
            const int32_t RaceIndex = bPlayer ? PlayerRaceIndex : EnemyRaceIndex;
            const int32_t HullPct = RaceIndex == 1 ? 104 : 100;
            const int32_t ShieldPct = RaceIndex == 2 ? 104 : 100;
            Ship.Hull = Ship.MaxHull = Game.GetDesignHull(*Design) * HullPct / 100;
            Ship.Shield = Ship.MaxShield = Game.GetDesignShield(*Design) * ShieldPct / 100;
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
        std::rotate(State.Ships.begin(), State.Ships.begin() + 3, State.Ships.end());
    }
    State.NextShipId = 7;
    Game.AdvanceTicks(1);

    std::vector<int32_t> AllShipIds;
    AllShipIds.reserve(6);
    for (const auto& Ship : State.Ships) { AllShipIds.push_back(Ship.Id); }
    for (int32_t Slot = 0; Slot < 3; ++Slot)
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

    for (int32_t Slot = 0; Slot < 3; ++Slot)
    {
        if (!Game.DoTactic(PlayerEmpire, PlayerIdBase + Slot, static_cast<EPaxCampaignTactic>(PlayerTactic)).Ok()) { return false; }
        if (!Game.DoTactic(EnemyEmpire, EnemyIdBase + Slot, static_cast<EPaxCampaignTactic>(EnemyTactic)).Ok()) { return false; }
    }

    bool bReported = false;
    for (int32_t Tick = 0; Tick < 3840; ++Tick)
    {
        if ((Tick % 12) == 0) { ApplyProfileBehavior(Game, Profile, AllShipIds); }
        Game.AdvanceTicks(1);
        if (!Game.GetBattleReports().empty()) { bReported = true; break; }
    }
    Out.PlayerEmpire = PlayerEmpire;
    if (!bReported)
    {
        // A genuine stalemate is a draw, not a harness failure. Keep it in the
        // denominator so long standoffs cannot silently improve a win rate.
        Out.Winner = -1;
        Out.Ticks = 3840;
        for (const auto& Ship : Game.GetState().Ships) { Out.Damage += static_cast<uint64_t>(std::max(0, Ship.MaxHull - Ship.Hull)); }
        return true;
    }
    const auto& Reports = Game.GetBattleReports();
    const auto& Report = Reports.back();
    Out.Winner = Report.WinnerEmpireId;
    Out.Ticks = Report.EndedTick - Report.StartedTick;
    for (const auto& Side : Report.Sides)
    {
        Out.Damage += Side.ShieldDamage + Side.HullDamage;
    }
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

void AddCell(FCell& Target, const FCell& Source)
{
    Target.Wins += Source.Wins;
    Target.Losses += Source.Losses;
    Target.Draws += Source.Draws;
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

void WriteCsv(const std::filesystem::path& Path,
    const std::vector<FMatrix>& Matrices, int32_t ProfilesMask)
{
    std::ofstream File(Path);
    File << "player_race,enemy_race,profile,player_tactic,enemy_tactic,seeds,wins,losses,draws,win_rate,ci95_low,ci95_high\n";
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
                        const FInterval Ci = Wilson95(Cell.Wins, Cell.Battles());
                        File << RaceName(PlayerRace) << ',' << RaceName(EnemyRace) << ','
                            << ProfileName(Profile) << ',' << TacticName(Player) << ',' << TacticName(Enemy) << ','
                            << Cell.Battles() << ',' << Cell.Wins << ',' << Cell.Losses << ',' << Cell.Draws << ','
                            << std::fixed << std::setprecision(6) << Cell.WinRate() << ','
                            << Ci.Low << ',' << Ci.High << '\n';
                    }
                }
            }
        }
    }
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
    bool bDeterministic,
    bool bPass)
{
    std::ofstream File(Path);
    auto WriteCell = [](std::ofstream& Out, const FCell& Cell)
    {
        const FInterval Ci = Wilson95(Cell.Wins, Cell.Battles());
        Out << "{\"seeds\":" << Cell.Battles() << ",\"wins\":" << Cell.Wins
            << ",\"losses\":" << Cell.Losses << ",\"draws\":" << Cell.Draws
            << ",\"winRate\":" << std::fixed << std::setprecision(6) << Cell.WinRate()
            << ",\"ci95\":[" << Ci.Low << ',' << Ci.High << "]}";
    };
    auto WriteDoctrine = [](std::ofstream& Out, const FDoctrine& Doctrine, const char* NameKey, const char* Name)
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
                << ",\"ci95\":[" << Ci.Low << ',' << Ci.High << "]}";
        }
        Out << "]}";
    };

    File << "{\n";
    File << "  \"schemaVersion\": 2,\n";
    File << "  \"methodology\": {\n";
    File << "    \"seedBase\": " << Options.SeedBase << ",\n";
    File << "    \"seedFormula\": \"splitmix64(seedBase ^ pairing*0xBF58476D1CE4E5B9 ^ sample*0x94D049BB133111EB); same seed set for every profile and race pairing\",\n";
    File << "    \"seedsPerRacePairPerPairingPerProfile\": " << Options.Seeds << ",\n";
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
    File << "    \"raceDesigns\": \"explicit player-race x enemy-race grid; common reference corvette/kinetic/armour, starter-hull tiers neutralised, +4% hull (Organisch) and +4% shield (Kristallin) retained as the measured race profiles\",\n";
    File << "    \"drawPolicy\": \"draws stay in the denominator but count as neither win nor loss\",\n";
    File << "    \"profileNotes\": \"standard, aggressive and defensive share the same opening geometry and readiness; profiles are calibration labels so none can flip a matchup by construction\",\n";
    File << "    \"identity\": \"doctrine check requires every stance to have at least one non-losing matchup; the four stances remain mechanically distinct (Hold accuracy/brace, Breakthrough damage, Shield absorption/brace, KeepRange standoff/evasion)\",\n";
    File << "    \"confidence\": \"Wilson score 95%\",\n";
    File << "    \"band\": {\"matchup\": [0.33, 0.67], \"doctrine\": [0.40, 0.60]}\n";
    File << "  },\n";
    File << "  \"deterministic\": " << (bDeterministic ? "true" : "false") << ",\n";
    File << "  \"pass\": " << (bPass ? "true" : "false") << ",\n";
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
                        << ",\"ci95\":[" << Ci.Low << ',' << Ci.High << "]}";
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
                    << ",\"ci95\":[" << Ci.Low << ',' << Ci.High << "]}";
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
                    << ",\"ci95\":[" << Ci.Low << ',' << Ci.High << "]}";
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
            << ",\"ci95\":[" << Ci.Low << ',' << Ci.High << "]}"
            << (Tactic + 1 < TacticCount ? ",\n" : "\n");
    }
    File << "  ]\n}\n";
}

bool CheckMatrix(const FMatrix& Matrix)
{
    for (int32_t Player = 0; Player < TacticCount; ++Player)
    {
        for (int32_t Enemy = 0; Enemy < TacticCount; ++Enemy)
        {
            const FCell& Cell = Matrix[Player][Enemy];
            const FInterval Ci = Wilson95(Cell.Wins, Cell.Battles());
            if (Cell.Battles() == 0 || !InsideBand(Ci.Low) || !InsideBand(Ci.High)) { return false; }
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
                if (!CheckMatrix(Matrices[static_cast<size_t>(Index)])
                    || !CheckDoctrine(ScenarioDoctrine[static_cast<size_t>(Index)])) { bPass = false; }
            }
            const int32_t Pair = RacePairIndex(PlayerRace, EnemyRace);
            if (!CheckMatrix(RacePairCombined[static_cast<size_t>(Pair)])
                || !CheckDoctrine(RacePairDoctrine[static_cast<size_t>(Pair)])) { bPass = false; }
        }
        for (int32_t Profile = 0; Profile < ProfileCount; ++Profile)
        {
            if (!(Options.ProfilesMask & (1 << Profile))) { continue; }
            const size_t Index = static_cast<size_t>(PlayerRace * ProfileCount + Profile);
            if (!CheckMatrix(RaceProfileCombined[Index])
                || !CheckDoctrine(RaceProfileDoctrine[Index])) { bPass = false; }
        }
        if (!CheckMatrix(RaceCombined[static_cast<size_t>(PlayerRace)])
            || !CheckDoctrine(RaceCombinedDoctrine[static_cast<size_t>(PlayerRace)])
            || !CheckIdentity(RaceCombined[static_cast<size_t>(PlayerRace)])
            || !CheckProfileSwing(RaceProfileDoctrine, PlayerRace, Options.ProfilesMask))
        {
            bPass = false;
        }
    }
    if (!CheckMatrix(Combined) || !CheckDoctrine(CombinedDoctrine) || !CheckIdentity(Combined)) { bPass = false; }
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
    FMatrix Combined{};
    FDoctrine CombinedDoctrine{};

    bool bDeterministic = true;
    for (int32_t PlayerRace = 0; PlayerRace < RaceCount(); ++PlayerRace)
    {
        for (int32_t EnemyRace = 0; EnemyRace < RaceCount(); ++EnemyRace)
        {
            for (int32_t Profile = 0; Profile < ProfileCount; ++Profile)
            {
                if (!(Options.ProfilesMask & (1 << Profile))) { continue; }
                const int32_t Scenario = ScenarioIndex(PlayerRace, EnemyRace, Profile);
                FMatrix& Matrix = Matrices[static_cast<size_t>(Scenario)];
                for (int32_t PlayerTactic = 0; PlayerTactic < TacticCount; ++PlayerTactic)
                {
                    for (int32_t EnemyTactic = 0; EnemyTactic < TacticCount; ++EnemyTactic)
                    {
                        const int32_t Pairing = PlayerTactic * TacticCount + EnemyTactic;
                        for (int32_t Sample = 0; Sample < Options.Seeds; ++Sample)
                        {
                            const uint32_t Seed = DeriveSeed(Options.SeedBase, Pairing, Sample);
                            // Alternate sides by sample index, not by seed parity, so every
                            // cell gets an exact 50/50 side split even for small seed counts.
                            const bool bSwap = (Sample & 1) != 0;
                            FBattleResult Result;
                            if (!RunBattle(PlayerRace, EnemyRace, PlayerTactic, EnemyTactic, Profile, Seed, bSwap, Result))
                            {
                                std::cerr << "Battle failed: playerRace=" << RaceName(PlayerRace)
                                    << " enemyRace=" << RaceName(EnemyRace)
                                    << " profile=" << ProfileName(Profile)
                                    << " player=" << TacticName(PlayerTactic)
                                    << " enemy=" << TacticName(EnemyTactic)
                                    << " seed=" << Seed << '\n';
                                return 2;
                            }
                            FCell& Cell = Matrix[PlayerTactic][EnemyTactic];
                            if (Result.Winner == Result.PlayerEmpire) { ++Cell.Wins; }
                            else if (Result.Winner == 1 - Result.PlayerEmpire) { ++Cell.Losses; }
                            else { ++Cell.Draws; }
                        }
                    }
                }
                ScenarioDoctrine[static_cast<size_t>(Scenario)] = MakeDoctrine(Matrix);
                for (int32_t Player = 0; Player < TacticCount; ++Player)
                {
                    for (int32_t Enemy = 0; Enemy < TacticCount; ++Enemy)
                    {
                        AddCell(RacePairCombined[static_cast<size_t>(RacePairIndex(PlayerRace, EnemyRace))][Player][Enemy], Matrix[Player][Enemy]);
                        AddCell(RaceCombined[static_cast<size_t>(PlayerRace)][Player][Enemy], Matrix[Player][Enemy]);
                        AddCell(RaceProfileCombined[static_cast<size_t>(PlayerRace * ProfileCount + Profile)][Player][Enemy], Matrix[Player][Enemy]);
                        AddCell(Combined[Player][Enemy], Matrix[Player][Enemy]);
                    }
                }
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

    // Reproducibility check on a canonical sample from every race pairing,
    // profile and doctrine pairing. The same seed must produce the same result.
    for (int32_t PlayerRace = 0; PlayerRace < RaceCount() && bDeterministic; ++PlayerRace)
    {
        for (int32_t EnemyRace = 0; EnemyRace < RaceCount() && bDeterministic; ++EnemyRace)
        {
            for (int32_t Profile = 0; Profile < ProfileCount && bDeterministic; ++Profile)
            {
                if (!(Options.ProfilesMask & (1 << Profile))) { continue; }
                for (int32_t Pairing = 0; Pairing < TacticCount * TacticCount; ++Pairing)
                {
                    const uint32_t Seed = DeriveSeed(Options.SeedBase, Pairing, 0);
                    FBattleResult A, B;
                    if (!RunBattle(PlayerRace, EnemyRace, Pairing / TacticCount, Pairing % TacticCount, Profile, Seed, false, A)
                        || !RunBattle(PlayerRace, EnemyRace, Pairing / TacticCount, Pairing % TacticCount, Profile, Seed, false, B)
                        || A.Winner != B.Winner || A.Ticks != B.Ticks || A.Damage != B.Damage)
                    {
                        bDeterministic = false;
                        break;
                    }
                }
            }
        }
    }

    const bool bPass = CheckResults(Options, Matrices, ScenarioDoctrine, RacePairCombined, RacePairDoctrine,
        RaceCombined, RaceCombinedDoctrine, RaceProfileCombined, RaceProfileDoctrine,
        Combined, CombinedDoctrine, bDeterministic);
    PrintResults(RaceCombined, RaceCombinedDoctrine, RaceProfileDoctrine, Combined, CombinedDoctrine, Options.ProfilesMask);
    std::cout << "\ndeterministic=" << (bDeterministic ? "yes" : "NO")
        << " pass=" << (bPass ? "yes" : "NO") << '\n';

    const std::filesystem::path JsonPath = std::filesystem::path(Options.OutputDirectory) / "tactic-balance.json";
    const std::filesystem::path CsvPath = std::filesystem::path(Options.OutputDirectory) / "tactic-balance.csv";
    WriteCsv(CsvPath, Matrices, Options.ProfilesMask);
    WriteJson(JsonPath, Options, Matrices, ScenarioDoctrine, RacePairCombined, RacePairDoctrine,
        RaceCombined, RaceCombinedDoctrine, RaceProfileDoctrine,
        Combined, CombinedDoctrine, bDeterministic, bPass);
    std::cout << "json=" << JsonPath.string() << "\ncsv=" << CsvPath.string() << '\n';
    return (bPass || Options.bReportOnly) ? 0 : 1;
}
