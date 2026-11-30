#pragma once

#include <cstdint>
#include <string>
#include <vector>

#ifndef PAXSIM_API
#define PAXSIM_API
#endif

enum class EPaxResearchStatKind : int32_t { Absolute, Percent, Flag };
enum class EPaxResearchAggregation : int32_t { Maximum, Sum };
enum class EPaxResearchBuildingScope : int32_t { Planet, Orbital, System };

struct FPaxResearchStatValue
{
    int32_t StatId = 0;
    int64_t Value = 0;
};
struct FPaxResearchStatDefinition
{
    int32_t Id = 0;
    std::string Key, Name;
    EPaxResearchStatKind Kind = EPaxResearchStatKind::Absolute;
    EPaxResearchAggregation AcrossLines = EPaxResearchAggregation::Maximum;
    int64_t ClampMaximum = 0;
    bool bHasClampMaximum = false; // Only an explicit original "deckel"; never inferred from a label.
};
struct FPaxResearchCategoryDefinition
{
    int32_t Id = 0;
    std::string Key, Name, ShortName;
};
struct FPaxResearchLineDefinition
{
    int32_t Id = 0;
    std::string Key, Name;
    int32_t CategoryId = 0;
    std::string RaceKey; // Empty means shared; original meta.linien[].race otherwise.
};
struct FPaxResearchTechDefinition
{
    int32_t Id = 0;
    std::string Key, Name, Description;
    int32_t CategoryId = 0, LineId = 0, Tier = 0, CostFP = 0;
    // Explicit req plus the previous existing tier of the same line.
    std::vector<int32_t> Prerequisites;
    std::vector<FPaxResearchStatValue> Stats;
    std::string RaceKey; // Inherits the explicit original line.race.
};
struct FPaxResearchBuildingDefinition
{
    int32_t Id = 0;
    std::string Key, Name, Description;
    EPaxResearchBuildingScope Scope = EPaxResearchBuildingScope::Planet;
    int32_t Tier = 0, RequiredTechId = 0, Cost = 0, Upkeep = 0;
    std::vector<FPaxResearchStatValue> Stats;
    std::string RaceKey;
};
struct FPaxResearchHullDefinition
{
    int32_t Id = 0;
    std::string Key, Name, Description, Role;
    int32_t Tier = 0, RequiredTechId = 0, ModuleSlots = 0, Cost = 0, Speed = 0;
    std::string RaceKey;
    int32_t Mass = 0;
};
struct FPaxResearchWeaponFamilyDefinition
{
    int32_t Id = 0;
    std::string Key, Profile;
    int32_t DamageStatId = 0, DamageFactorPermille = 0, Range = 0;
};
struct FPaxResearchBudgetDefinition
{
    // Zero means that the original document has no explicit version field.
    int32_t Version = 0, TtkRounds = 0, WeaponSlotPermille = 0, BaseHitPercent = 0;
    int32_t ArmourConstant = 0, ShieldHullPermille = 0, ShieldRegenerationPercent = 0;
    int32_t DotRounds = 0, RangeBands = 0, UnlimitedRange = 0;
    std::vector<int32_t> DamageByTier; // index 0 is original tier 1
};

struct FPaxResearchModulePolicyDefinition
{
    int32_t CostGrowthPermille = 0, UpkeepPermille = 0, DamagePerCreditPermille = 0;
    int32_t RangeWeightPermille = 0, MassWeightPermille = 0;
};
struct FPaxResearchRacialTargetDefinition
{
    std::string RaceKey;
    int32_t TargetRounds = 0;
};
struct FPaxResearchRacialBudgetDefinition
{
    int32_t ReferenceTier = 0, ReferenceSlots = 0, ReferenceWeaponSlotPermille = 0, ReferenceHitPercent = 0;
    int32_t SlackPermille = 0, PathWeightPermille = 0, TtkTolerancePermille = 0;
    std::vector<FPaxResearchRacialTargetDefinition> Targets;
};
struct FPaxResearchModuleDefinition
{
    int32_t Id = 0;
    std::string Key, Name, Description, Kind, Family;
    int32_t Slots = 0, Cost = 0, Mass = 0;
};
struct FPaxResearchRaceDefinition
{
    int32_t Id = 0;
    std::string Key, Name, ShortName, Description, Profile;
    int32_t ResearchLineId = 0;
    std::vector<FPaxResearchStatValue> Stats;
    int32_t BalanceDeviationPermille = 0;
    std::string BalanceReason;
};

/** Immutable generated definitions. No JSON loader, gameplay consumers or legacy records. */
class PAXSIM_API FPaxResearchCatalog
{
public:
    static constexpr int32_t SchemaVersion = 2;
    static const std::vector<FPaxResearchTechDefinition>& Technologies();
    static const std::vector<FPaxResearchBuildingDefinition>& Buildings();
    static const std::vector<FPaxResearchHullDefinition>& Hulls();
    static const std::vector<FPaxResearchStatDefinition>& Stats();
    static const std::vector<FPaxResearchCategoryDefinition>& Categories();
    static const std::vector<FPaxResearchLineDefinition>& Lines();
    static const std::vector<FPaxResearchWeaponFamilyDefinition>& WeaponFamilies();
    static const FPaxResearchBudgetDefinition& CombatBudget();
    static const std::vector<std::string>& Roles();
    static const FPaxResearchModulePolicyDefinition& ModulePolicy();
    static const FPaxResearchRacialBudgetDefinition& RacialBudget();
    static const std::vector<FPaxResearchModuleDefinition>& Modules();
    static const std::vector<FPaxResearchRaceDefinition>& Races();
    static const FPaxResearchModuleDefinition* Module(int32_t Id);
    static const FPaxResearchModuleDefinition* ModuleByKey(const std::string& Key);
    static const FPaxResearchRaceDefinition* Race(int32_t Id);
    static const FPaxResearchRaceDefinition* RaceByKey(const std::string& Key);
    // Original ids.lock.json order mapped to canonical numeric IDs; no numeric reassignment.
    static const std::vector<int32_t>& SourceIdOrder(const std::string& Kind);
    static const FPaxResearchTechDefinition* Tech(int32_t Id);
    static const FPaxResearchTechDefinition* TechByKey(const std::string& Key);
    static const FPaxResearchBuildingDefinition* Building(int32_t Id);
    static const FPaxResearchBuildingDefinition* BuildingByKey(const std::string& Key);
    static const FPaxResearchHullDefinition* Hull(int32_t Id);
    static const FPaxResearchHullDefinition* HullByKey(const std::string& Key);
    static const FPaxResearchStatDefinition* Stat(int32_t Id);
    static const FPaxResearchStatDefinition* StatByKey(const std::string& Key);
    // SHA-256 of normalized definitions, stable IDs and schema version; 64 lowercase hex bytes.
    static const char* CatalogHash();
    static std::vector<int32_t> TopologicalTechIds();
    static bool Validate(std::string* Error = nullptr);
};
