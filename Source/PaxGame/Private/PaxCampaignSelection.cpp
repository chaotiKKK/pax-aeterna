#include "PaxCampaignSelection.h"

TArray<int32> PaxCampaignSelection::Select(const FPaxCampaign& Campaign, int32 EmpireId,
    const TArray<int32>& Existing, const TArray<int32>& Candidates, bool bAdditive)
{
    TArray<int32> Result;
    if (!Campaign.GetState().bActive || !Campaign.FindEmpire(EmpireId)) { return Result; }
    auto AddOwned = [&](int32 Id)
    {
        const auto* Ship = Campaign.FindShip(Id);
        if (Ship && Ship->Hull > 0 && Ship->OwnerEmpireId == EmpireId && Result.Num() < FPaxCampaign::MaxCommandShips)
        {
            Result.AddUnique(Id);
        }
    };
    if (bAdditive) { for (int32 Id : Existing) { AddOwned(Id); } }
    for (int32 Id : Candidates) { AddOwned(Id); }
    Result.Sort();
    return Result;
}

TArray<int32> PaxCampaignSelection::Marquee(const FPaxCampaign& Campaign, int32 EmpireId,
    const TArray<int32>& Existing, const TArray<FPaxProjectedCampaignShip>& Projected,
    FVector2D Start, FVector2D End, bool bAdditive)
{
    const FBox2D Rectangle(FVector2D(FMath::Min(Start.X, End.X), FMath::Min(Start.Y, End.Y)),
        FVector2D(FMath::Max(Start.X, End.X), FMath::Max(Start.Y, End.Y)));
    TArray<int32> Candidates;
    for (const auto& Ship : Projected)
    {
        if (Ship.bVisible && Ship.ScreenBounds.bIsValid && Rectangle.Intersect(Ship.ScreenBounds)) { Candidates.AddUnique(Ship.ShipId); }
    }
    Candidates.Sort();
    return Select(Campaign, EmpireId, Existing, Candidates, bAdditive);
}
