#include "FGalaxyGenerator.h"
#include "FPaxSimTypes.h"

std::vector<FSimSystem> FGalaxyGenerator::Generate(int32_t Seed, int32_t SystemCount)
{
    std::vector<FSimSystem> Generated;
    Generated.reserve(static_cast<std::size_t>(SystemCount > 0 ? SystemCount : 0));

    // Determinischer Linear Congruential Generator als Zufallsource.
    uint32_t State = static_cast<uint32_t>(Seed);
    for (int32_t Index = 0; Index < SystemCount; ++Index)
    {
        State = State * 1664525u + 1013904223u; // LCG (Knuth)
        FSimSystem System;
        System.Id = Index + 1; // eindeutige System-IDs
        System.Name = "System_" + std::to_string(System.Id) + "_" + std::to_string(static_cast<int32_t>(State));
        Generated.push_back(System);
    }
    return Generated;
}
