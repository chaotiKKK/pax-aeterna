#pragma once

#include <cstdint>
#include <string>
#include <vector>

// Fallback fuer Nicht-UBT-Builds (CMake PaxSimTest): UBT definiert PAXSIM_API.
#ifndef PAXSIM_API
#define PAXSIM_API
#endif

#include "FPaxSimTypes.h"

// Reiner Game-State ohne Engine-Typen (UObject/Actor/UStruct) - nur Daten.
// PAXSIM_API: Methoden werden aus UnrealEditor-PaxSim.dll exportiert (PaxGame/PaxTests).
class PAXSIM_API FPaxGameState
{
public:
    int32_t Id;
    std::string Name;

    // Task 1: PaxSim-Datenmodell-Erweiterung (Design §2).
    FSimResourceStock Resources;
    FSimPopulation Population;
    std::vector<FSimBuilding> Buildings;
    std::vector<FSimFleet> Fleets;
    std::vector<FSimFaction> Factions;
    FSimDiplomacy Diplomacy;
    FSimResearchState Research;

    // Task 3: Schiffsdesign-Registry (Design §2.4) – Designs fuer Refits.
    std::vector<FSimDesign> Designs;

    // Task 2: Wirtschaftsregeln (Design §2.2) – Basiswert pro zugewiesener Bevölkerung.
    static constexpr int32_t BaseUpkeepPerAssigned = 2;

    // Task 2: "Energie hat Zähne" (Design §2.2) – Angriffsabzug der Flotte bei negativer Kasse.
    float EnergyToothAttackPenalty = 0.0f;

    FPaxGameState();
    FPaxGameState(int32_t, const std::string&);

    // Task 2: Wirtschaftsregeln (Design §2.2) – reine Regelfunktionen auf dem Zustand.
    int32_t ComputeMaintenanceCost() const;
    int32_t ComputeBuildingUpkeep(int32_t TypeId, int32_t Level) const;
    bool CanAfford(const FSimResourceStock& Stock) const;
    void ApplyEnergyTeeth(int32_t TreasuryAfterTurn);

    // Task 3: Schiffsdesign-Regeln (Design §2.4) – Refit eines Designs in der Werft.
    bool CanRefitFleet(int32_t DesignId) const;

    // Task 4: Taktikkarten und Gefecht (Design §2.5) – reine Regelfunktionen.
    int32_t ResolveCombatTactic(int32_t AttackerTactic, int32_t DefenderTactic, const FSimFleet& Attacker, const FSimFleet& Defender) const;
    void ApplyShieldRegeneration(FSimFleet& Fleet);

    // Task 1 (M5): vollstaendiges Gefecht (Runden, Schilde, Rueckzug) + Protokoll.
    FSimCombatResult ResolveBattle(int32_t SystemId, int32_t AttackerFactionId, int32_t DefenderFactionId,
        int32_t AttackerTactic, int32_t DefenderTactic);

    /** Task 1 (M5): Seed fuer die Gefechts-Zufaellszahlen (Design §2.5). */
    int32_t GalaxySeedForCombat = 42;

    // Task 5: Forschung (zwei Pfade, drei Stufen, exklusive Entscheidungen) (Design §2.6) – reine Regelfunktionen.
    bool CanResearchPath(int32_t PathId) const;
    void ChooseResearchDecision(int32_t PathId, int32_t DecisionId);
    int32_t ComputeResearchProgress(int32_t FactionId) const;

    // Task 6: Maerkte, Diplomatie und Spionage (Design §2.7-2.8) – Regel-Funktionen auf dem Zustand.
    void ApplyEdict(int32_t FactionId, int32_t EdictId);
    void UpdateWarReadiness(int32_t FactionId);
    bool CanDeclareWar(int32_t FactionIdA, int32_t FactionIdB) const;
    void ApplyEspionageOutcome(int32_t AttackerFactionId, int32_t VictimFactionId);
    void ApplyDiplomaticAction(int32_t Action, int32_t FactionA, int32_t FactionB, int32_t Value);

    // Task 6: Spionage (Design §2.8) – Laufzustand Technologiediebstahl.
    int32_t EspionageCooldownCycles = 0;
    bool LastEspionageSucceeded = false;

    // Task 7: KI, Sieg und Self-Play (Design §2.9 Sieg / §2.10 KI).
    bool CheckVictoryCondition(int32_t WinnerFactionId, int32_t LoserFactionId) const;
    void AIUpdate(int32_t FactionId);
    int32_t SimulateGame(int32_t Seed, int32_t MaxCycles, const std::vector<int32_t>& FactionIds);

    // Task 1 (M4): Zyklus (Design §2.1) – 1-basiert, wird von EndCycle inkrementiert.
    int32_t Cycle = 1;
    FSimCycleReport LastCycleReport;

    /** Task 1 (M4): 6 Gebäude laut Design §2.2; nullptr bei unbekannter Id. */
    static const FSimBuildingType* GetBuildingType(int32_t TypeId);
    /** Task 1 (M4): voller Zyklus (Einkommen, Unterhalt, Zähne, Forschung, KI, Sieg). */
    void EndCycle(int32_t PlayerFactionId);

    /**
     * Task 1 (M5): Startflotten des Slice (Design §2.3/§2.5) – je Fraktion ein Kreuzer
     * und eine Korvette, deterministisch. Idempotent: Fraktionen mit Flotten werden
     * uebersprungen. Damit ist das Gefecht im laufenden Spiel sofort erreichbar.
     */
    void SpawnStartingFleets();

private:
    // Task 7: interne Hilfsfunktionen fuer KI und Self-Play (deterministisch).
    int32_t ComputeNextFleetId();
    int32_t SumFleetHullStrength(int32_t FactionId) const;
    int32_t SumEnemyFleetHullStrength(int32_t FactionId) const;
    FSimFleet* FindStrongestFleet(int32_t FactionId);
    FSimFleet* FindStrongestEnemyFleet(int32_t FactionId);
    FSimFleet* FindStrongestFleetOfFaction(int32_t FactionId);
    static uint32_t NextCombatRandom(uint32_t& State);

    // Task 2: interne Bauleistensuche; unbekannte Typen liefern keinen Eintrag.
    static const FSimBuildingType* FindBuildingType(int32_t TypeId);
};
