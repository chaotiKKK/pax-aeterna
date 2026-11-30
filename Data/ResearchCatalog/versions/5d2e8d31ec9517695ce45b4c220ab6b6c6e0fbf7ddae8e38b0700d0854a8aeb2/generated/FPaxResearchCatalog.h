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
};
struct FPaxResearchTechDefinition
{
    int32_t Id = 0;
    std::string Key, Name, Description;
    int32_t CategoryId = 0, LineId = 0, Tier = 0, CostFP = 0;
    // Explicit req plus the previous existing tier of the same line.
    std::vector<int32_t> Prerequisites;
    std::vector<FPaxResearchStatValue> Stats;
};
struct FPaxResearchBuildingDefinition
{
    int32_t Id = 0;
    std::string Key, Name, Description;
    EPaxResearchBuildingScope Scope = EPaxResearchBuildingScope::Planet;
    int32_t Tier = 0, RequiredTechId = 0, Cost = 0, Upkeep = 0;
    std::vector<FPaxResearchStatValue> Stats;
};
struct FPaxResearchHullDefinition
{
    int32_t Id = 0;
    std::string Key, Name, Description, Role;
    int32_t Tier = 0, RequiredTechId = 0, ModuleSlots = 0, Cost = 0, Speed = 0;
};
struct FPaxResearchWeaponFamilyDefinition
{
    int32_t Id = 0;
    std::string Key, Profile;
    int32_t DamageStatId = 0, DamageFactorPermille = 0, Range = 0;
};
struct FPaxResearchBudgetDefinition
{
    int32_t Version = 0, TtkRounds = 0, WeaponSlotPermille = 0, BaseHitPercent = 0;
    int32_t ArmourConstant = 0, ShieldHullPermille = 0, ShieldRegenerationPercent = 0;
    int32_t DotRounds = 0, RangeBands = 0, UnlimitedRange = 0;
    std::vector<int32_t> DamageByTier; // index 0 is original tier 1
};

/** Immutable generated definitions. No JSON loader, gameplay consumers or legacy records. */
class PAXSIM_API FPaxResearchCatalog
{
public:
    static constexpr int32_t SchemaVersion = 1;
    static const std::vector<FPaxResearchTechDefinition>& Technologies();
    static const std::vector<FPaxResearchBuildingDefinition>& Buildings();
    static const std::vector<FPaxResearchHullDefinition>& Hulls();
    static const std::vector<FPaxResearchStatDefinition>& Stats();
    static const std::vector<FPaxResearchCategoryDefinition>& Categories();
    static const std::vector<FPaxResearchLineDefinition>& Lines();
    static const std::vector<FPaxResearchWeaponFamilyDefinition>& WeaponFamilies();
    static const FPaxResearchBudgetDefinition& CombatBudget();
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
