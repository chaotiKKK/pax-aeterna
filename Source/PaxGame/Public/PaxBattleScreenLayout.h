#pragma once

#include "CoreMinimal.h"

/** Presentation-only, deterministic placement of projected battle hull bounds. */
namespace PaxBattleScreenLayout
{
    struct FShipBounds
    {
        int32 ShipId = 0;
        FBox2D Bounds = FBox2D(ForceInit);
    };

    /** Horizontal pixel offsets. The campaign state and input positions are never changed. */
    PAXGAME_API void Separate(TArray<FShipBounds> Ships, TMap<int32, double>& OutOffsets);
}
