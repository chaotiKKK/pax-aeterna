#pragma once

#include <cstdint>
#include <vector>

struct FSimSystem;
struct FSimRoute;

// Generiert eine zufällige Galaxie mit einem deterministischen Seed.
class FGalaxyGenerator
{
public:
    static std::vector<FSimSystem> Generate(int32_t Seed, int32_t SystemCount);

    // Task 1 (M3): Sprungrouten als zusammenhaengender, deterministischer Graph (ungerichtet).
    static std::vector<FSimRoute> GenerateRoutes(const std::vector<FSimSystem>& Systems);
};
