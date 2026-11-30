#pragma once
#include "CoreMinimal.h"
#include "FPaxCampaign.h"

struct FPaxProjectedCampaignShip
{
    int32 ShipId = 0;
    FBox2D ScreenBounds = FBox2D(ForceInit);
    bool bVisible = true;
};

/** Input-boundary selection: stable, owned live IDs, separate from simulation. */
namespace PaxCampaignSelection
{
    PAXGAME_API TArray<int32> Select(const FPaxCampaign& Campaign, int32 EmpireId,
        const TArray<int32>& Existing, const TArray<int32>& Candidates, bool bAdditive);
    PAXGAME_API TArray<int32> Marquee(const FPaxCampaign& Campaign, int32 EmpireId,
        const TArray<int32>& Existing, const TArray<FPaxProjectedCampaignShip>& Projected,
        FVector2D Start, FVector2D End, bool bAdditive);
}
