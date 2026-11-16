#pragma once

#include <cstdint>
#include <string>
#include <vector>

#include "FPaxSimTypes.h"

// Fallback fuer Nicht-UBT-Builds (CMake PaxSimTest): UBT definiert PAXNET_API.
#ifndef PAXNET_API
#define PAXNET_API
#endif

/**
 * Task 1 (M6): engine-freier Netzwerk-Snapshot (Design §3.5).
 *
 * Fasst den kompletten Simulationszustand plus Gefechtsprotokolle in einem
 * schlanken, festen Block zusammen. Der Host pusht ihn nach jeder Aenderung an
 * alle Gaste; Gaste wenden ihn mit UPaxNetLibrary::ApplySnapshot an und rechnen
 * nie selbst. Protokollversion 1 (Slice).
 */
struct PAXNET_API FPaxNetSnapshot
{
    /** Schema-Version; unbekannt -> Abweisung. */
    int32 ProtocolVersion = 1;

    /** PlayerIndex des Hosts (0). */
    int32 HostPlayerIndex = 0;

    /** Aktueller Zyklus (1-basiert). */
    int32 Cycle = 1;

    /** Fraktion, die am Zug ist (-1 = keine). */
    int32 ActiveFactionId = -1;

    // --- Wirtschaft (FPaxGameState::Resources) ---
    int32 Energy = 0;
    int32 Alloys = 0;
    int32 Influence = 0;
    int32 ResearchPoints = 0;

    // --- Bevoelkerung (FPaxGameState::Population) ---
    int32 PopulationAssigned = 0;
    int32 PopulationCapacity = 0;

    // --- Listen (PaxSim) ---
    std::vector<FSimBuilding> Buildings;
    std::vector<FSimFleet> Fleets;
    std::vector<FSimFaction> Factions;
    FSimDiplomacy Diplomacy;
    FSimResearchState Research;
    std::vector<FSimDesign> Designs;

    /** Gefechtsprotokolle seit dem letzten Snapshot (fuer die 3D-Sequenz der Gaste). */
    std::vector<FSimCombatResult> Combats;

    // --- Energie-Zaehne (FPaxGameState::EnergyToothAttackPenalty) ---
    float EnergyToothAttackPenalty = 0.0f;

    /** Task 5 (M6): Befehls-Ids fuer ValidateCommand. */
    enum ECommand : int32
    {
        Cmd_None = 0,
        Cmd_EndCycle = 1,
        Cmd_Build = 2,
        Cmd_ChooseResearch = 3,
        Cmd_SetDesign = 4,
        Cmd_Diplomacy = 5,
        Cmd_Battle = 6,
        Cmd_SetPlayerFaction = 7,
    };
};