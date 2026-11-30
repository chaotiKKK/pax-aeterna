#include "PaxCampaignContext.h"

FPaxCampaignResult PaxCampaignContext::ResolveObjectOrder(const FPaxCampaign& Campaign, int32 EmpireId,
    const TArray<int32>& SelectedShips, int32 ActiveBattleId, int32 TargetShipId, int32 TargetPlanetId,
    FPaxCampaignCommand& OutCommand, double TickFraction)
{
    OutCommand = FPaxCampaignCommand();
    OutCommand.EmpireId = EmpireId;
    for (int32 ShipId : SelectedShips) { OutCommand.ShipIds.push_back(ShipId); }
    const auto* Battle = Campaign.FindBattle(ActiveBattleId);
    if (Battle && !Battle->bActive) { Battle = nullptr; }
    if (TargetShipId > 0)
    {
        const auto* Target = Campaign.FindShip(TargetShipId);
        if (!Target || Target->Hull <= 0) { return {EPaxCampaignError::InvalidTarget, "Das Zielschiff ist nicht mehr verfuegbar."}; }
        if (Target->OwnerEmpireId != EmpireId)
        {
            OutCommand.Kind = EPaxCampaignCommandKind::Attack;
            OutCommand.TargetShipId = TargetShipId;
        }
        else
        {
            if (Battle)
            {
                if (Target->BattleId != Battle->Id || Target->SystemId != Battle->SystemId)
                { return {EPaxCampaignError::InvalidTarget, "Das freundliche Ziel ist nicht in diesem Gefecht."}; }
                OutCommand.Kind = EPaxCampaignCommandKind::BattleMove;
                OutCommand.X = Target->BattleX; OutCommand.Y = Target->BattleY;
            }
            else
            {
                const auto Local = Campaign.GetShipLocalPosition(TargetShipId, TickFraction);
                OutCommand.Kind = EPaxCampaignCommandKind::Navigate;
                OutCommand.DestinationSystemId = Target->SystemId;
                OutCommand.X = static_cast<int32>(FMath::RoundToInt(Local.X)); OutCommand.Y = static_cast<int32>(FMath::RoundToInt(Local.Y));
            }
        }
        return {};
    }
    if (TargetPlanetId > 0)
    {
        const auto* Planet = Campaign.FindPlanet(TargetPlanetId);
        if (!Planet) { return {EPaxCampaignError::InvalidTarget, "Der Zielplanet ist nicht mehr verfuegbar."}; }
        if (Battle)
        {
            if (Planet->SystemId != Battle->SystemId) { return {EPaxCampaignError::InvalidTarget, "Der Zielplanet liegt nicht in diesem Gefechtssystem."}; }
            const auto Local = Campaign.GetPlanetLocalPosition(TargetPlanetId, TickFraction);
            OutCommand.Kind = EPaxCampaignCommandKind::BattleMove;
            OutCommand.X = static_cast<int32>(FMath::RoundToInt(Local.X)); OutCommand.Y = static_cast<int32>(FMath::RoundToInt(Local.Y));
        }
        else
        {
            OutCommand.Kind = Campaign.GetState().Setup.ResearchPacingVersion==1&&Planet->OwnerEmpireId>=0&&Campaign.IsHostile(EmpireId,Planet->OwnerEmpireId)
                ? EPaxCampaignCommandKind::SiegePlanet:EPaxCampaignCommandKind::Navigate;
            OutCommand.PlanetId = TargetPlanetId;
        }
        return {};
    }
    return {EPaxCampaignError::InvalidTarget, "Kein Schiff oder Planet getroffen."};
}

bool PaxCampaignContext::IntersectMovementPlane(FVector RayOrigin, FVector RayDirection,
    const FTransform& MapTransform, bool bActiveBattle, double ShipLocalHeight, FVector& OutWorldPoint,double MaxRayDistance)
{
    RayDirection = RayDirection.GetSafeNormal();
    const FVector Normal = MapTransform.GetRotation().GetUpVector();
    const double Denominator = FVector::DotProduct(RayDirection, Normal);
    if (FMath::IsNearlyZero(Denominator)) { return false; }
    const FVector PlaneOrigin = MapTransform.TransformPosition(FVector(0, 0, bActiveBattle ? 2000. : ShipLocalHeight));
    const double Distance = FVector::DotProduct(PlaneOrigin - RayOrigin, Normal) / Denominator;
    if (!FMath::IsFinite(MaxRayDistance)||Distance < 0 || Distance > MaxRayDistance) { return false; }
    OutWorldPoint = RayOrigin + RayDirection * Distance;
    return true;
}
