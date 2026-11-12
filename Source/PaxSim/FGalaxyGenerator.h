#pragma once

#include <cstdint>
#include <vector>

// Fallback fuer Nicht-UBT-Builds (CMake PaxSimTest): UBT definiert PAXSIM_API
// ueber Definitions.PaxSim.h (DLLEXPORT im PaxSim-Modul, DLLIMPORT in Nachfolgern).
#ifndef PAXSIM_API
#define PAXSIM_API
#endif

struct FSimSystem;
struct FSimRoute;

// Generiert eine zufällige Galaxie mit einem deterministischen Seed.
// PAXSIM_API: statische Methoden werden aus UnrealEditor-PaxSim.dll exportiert
// (Konsum durch PaxGame/PaxTests).
class PAXSIM_API FGalaxyGenerator
{
public:
    static std::vector<FSimSystem> Generate(int32_t Seed, int32_t SystemCount);

    // Task 1 (M3): Sprungrouten als zusammenhaengender, deterministischer Graph (ungerichtet).
    static std::vector<FSimRoute> GenerateRoutes(const std::vector<FSimSystem>& Systems);
};
