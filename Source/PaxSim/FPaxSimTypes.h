#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Fallback fuer Nicht-UBT-Builds (CMake PaxSimTest): UBT definiert PAXSIM_API.
#ifndef PAXSIM_API
#define PAXSIM_API
#endif

// Reine Simulationsdaten ohne Engine-Abhängigkeit (Milestone 1, Task 3).
struct FSimSystem
{
    int32_t Id;
    std::string Name;

    // Task 1 (M3): normalisierte Position in [-1, 1] (Galaxie-Geometrie).
    float PositionX = 0.0f;
    float PositionY = 0.0f;
};

// Task 1 (M3): Sprungroute zwischen zwei Systemen (ungerichtet, FromSystemId < ToSystemId).
struct FSimRoute
{
    int32_t FromSystemId = 0;
    int32_t ToSystemId = 0;

    // Vergleich fuer Duplikatpruefung und Test-Vektorvergleich (std::vector::operator==).
    bool operator==(const FSimRoute& Other) const
    {
        return FromSystemId == Other.FromSystemId && ToSystemId == Other.ToSystemId;
    }

    bool operator!=(const FSimRoute& Other) const
    {
        return !(*this == Other);
    }
};

// Ressourcenbestand eines Simulationssystems (Design §2.2).
struct FSimResourceStock
{
    int32_t Energy = 0;
    int32_t Alloys = 0;
    int32_t Influence = 0;
    int32_t ResearchPoints = 0;
};

// Bevölkerung eines Simulationssystems (Design §2.2).
struct FSimPopulation
{
    int32_t Habitats = 0;
    int32_t Capacity = 0;
    int32_t Assigned = 0;
};

// Gebäude eines Simulationssystems (Design §2.2).
struct FSimBuilding
{
    int32_t TypeId = 0;
    int32_t Level = 0;
};

// Definiertes Gebäude (Bauleiste, Design §2.2).
struct FSimBuildingType
{
    int32_t Id = 0;
    int32_t EnergyCost = 0;
    int32_t InfluenceCost = 0;
    int32_t ResearchCost = 0;
};

// Modul (Rumpf) eines Schiffs (Design §2.3).
struct FSimModule
{
    int32_t Id = 0;
    int32_t EnergyCost = 0;
    int32_t Band = 0;
    float Strength = 0.0f;
    float Weakness = 0.0f;
    bool bRegeneratesShield = false;
};

// Rumpfklasse (Design §2.3).
struct FSimHullClass
{
    int32_t Id = 0;
    int32_t ModuleSlots = 0;
    int32_t EnergyBudget = 0;
    int32_t HullStrength = 0;
    float Tempo = 0.0f;
};

// Schiffsdesign (Rumpf + Modulplaetze, Design §2.4).
struct FSimDesign
{
    int32_t Id = 0;
    int32_t HullClassId = 0;
    std::vector<int32_t> ModuleIds;
};

// Flotte (Schiff) (Design §2.3).
struct PAXSIM_API FSimFleet
{
    int32_t Id = 0;
    int32_t FactionId = 0;
    int32_t HullClassId = 0;
    int32_t DesignId = 0;
    int32_t HullStrength = 0;
    int32_t ShieldStrength = 0;

    // Task 3: Modul-Ids des Designs (Design §2.4).
    std::vector<int32_t> Modules;

    // Task 3: Schiffsdesign-Regeln (Design §2.3/§2.4) – reine Funktionen auf Rumpf + Modul.
    bool CanMountModule(int32_t ModuleId) const;
    int32_t ComputeDesignCost(int32_t HullClassId) const;
};

// Macht / Fraktion (Design §2.7).
struct FSimFaction
{
    int32_t Id = 0;
    // 0 = Flux, 1 = Aegis
    int32_t School = 0;
    // 0 = keine, 1 = Edikt (Concordia)
    int32_t Edict = 0;
    // 0 = Frieden, 1 = Krieg
    int32_t War = 0;
    int32_t WarGoalSectorId = 0;
    // Task 6: Kriegsbereitschaft (Design §2.7) – steigt im Krieg (+25), faellt im Frieden (-10, Min 0).
    int32_t WarReadiness = 0;
    // Task 6: Angriffsbonus aus der Kriegsbereitschaft (Design §2.7) – 1.0 = normal, 1.15 = +15 %, 1.30 = +30 %.
    float AttackBonus = 1.0f;
};

// Diplomatie (Beziehung zwischen zwei Fraktionen, Design §2.8).
struct FSimDiplomacy
{
    int32_t FactionIdA = 0;
    int32_t FactionIdB = 0;
    int32_t Relation = 0;
};

// Forschungsstand (zwei Pfade, Design §2.6).
struct FSimResearchState
{
    int32_t PathAStage = 0;
    int32_t PathBStage = 0;
    int32_t PathADecision = 0;
    int32_t PathBDecision = 0;
};

// Task 4: Taktikkarten (Design §2.5) – Halten (Fernband), Durchbruch (Nahband), Schirm.
enum class ETacticCard : int32_t
{
    Hold = 0,
    Breakthrough = 1,
    Shield = 2,
};

// Task 1 (M5): eine Runde im Gefechtsprotokoll (Design §2.5) – reine Daten.
struct FSimCombatRound
{
    int32_t Round = 0;
    int32_t AttackerDamageToShield = 0;
    int32_t AttackerDamageToHull = 0;
    int32_t DefenderDamageToShield = 0;
    int32_t DefenderDamageToHull = 0;
    int32_t AttackerHullAfter = 0;
    int32_t DefenderHullAfter = 0;
    int32_t AttackerShieldAfter = 0;
    int32_t DefenderShieldAfter = 0;
    bool bAttackerRetreated = false;
    bool bDefenderRetreated = false;
};

// Task 1 (M5): Ergebnis eines Gefechts (Design §2.5) – speist die 3D-Sequenz.
struct FSimCombatResult
{
    int32_t SystemId = -1;
    int32_t AttackerFactionId = -1;
    int32_t DefenderFactionId = -1;
    int32_t AttackerTactic = 0;
    int32_t DefenderTactic = 0;
    std::vector<FSimCombatRound> Rounds;
    int32_t AttackerHullRemaining = 0;
    int32_t DefenderHullRemaining = 0;
    /** Summe des vom Angreifer zugefuegten Schadens (Hülle + Schild). */
    int32_t TotalDamageDealt = 0;
    bool bAttackerWon = false;
    bool bValid = false;
};

// Task 1 (M4): Zyklusbericht (Design §2.1) – reine Daten fuer HUD/Log.
struct FSimCycleReport
{
    int32_t Cycle = 0;
    int32_t EnergyIncome = 0;
    int32_t AlloyIncome = 0;
    int32_t InfluenceIncome = 0;
    int32_t ResearchIncome = 0;
    int32_t Upkeep = 0;
    bool bEnergyShort = false;
};
