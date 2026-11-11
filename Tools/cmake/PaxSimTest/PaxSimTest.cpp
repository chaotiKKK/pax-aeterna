#include <cstdint>
#include <cstdio>
#include <string>
#include <vector>

#include "FPaxGameState.h"
#include "FGalaxyGenerator.h"
#include "FPaxSimTypes.h"

int main()
{
    const int32_t Seed = 42;
    const int32_t SystemCount = 2;

    std::vector<FSimSystem> Systems = FGalaxyGenerator::Generate(Seed, SystemCount);

    if (Systems.size() != static_cast<std::size_t>(SystemCount))
    {
        std::printf("FAIL: expected %d systems, got %zu\n", SystemCount, Systems.size());
        return 1;
    }

    if (Systems.size() != 2u)
    {
        std::printf("FAIL: expected 2 systems, got %zu\n", Systems.size());
        return 1;
    }

    if (Systems[0].Id == Systems[1].Id)
    {
        std::printf("FAIL: duplicate system IDs\n");
        return 1;
    }

    if (Systems[0].Name == Systems[1].Name)
    {
        std::printf("FAIL: duplicate system names\n");
        return 1;
    }

    // Sanity-Check fuer den reinen Game-State (keine Engine-Typen).
    FPaxGameState State;
    State.Id = 7;
    State.Name = "PaxSim";

    if (State.Id != 7 || State.Name != "PaxSim")
    {
        std::printf("FAIL: FPaxGameState assignment broken\n");
        return 1;
    }

    std::printf("PaxSimTest: ALL CHECKS PASSED\n");
    return 0;
}
