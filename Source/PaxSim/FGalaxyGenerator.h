#pragma once

#include <cstdint>
#include <vector>

struct FSimSystem;

// Generiert eine zufällige Galaxie mit einem deterministischen Seed.
class FGalaxyGenerator
{
public:
    static std::vector<FSimSystem> Generate(int32_t Seed, int32_t SystemCount);
};
