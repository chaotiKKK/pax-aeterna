#pragma once
#include "CoreMinimal.h"
#include "FPaxCampaign.h"

/** Resolves a traced object into a domain command; it never applies an order. */
namespace PaxCampaignContext
{
    PAXGAME_API FPaxCampaignResult ResolveObjectOrder(const FPaxCampaign& Campaign, int32 EmpireId,
        const TArray<int32>& SelectedShips, int32 ActiveBattleId, int32 TargetShipId, int32 TargetPlanetId,
        FPaxCampaignCommand& OutCommand, double TickFraction = 0.0);

    PAXGAME_API bool IntersectMovementPlane(FVector RayOrigin, FVector RayDirection,
        const FTransform& MapTransform, bool bActiveBattle, double ShipLocalHeight, FVector& OutWorldPoint,double MaxRayDistance=500000.);
}
