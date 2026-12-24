#include "FPaxCampaignInternal.h"
#include <limits>
#include <map>
#include <set>
using namespace PaxCampaignInternal;

namespace
{
bool ShipUnderRefit(const FPaxCampaignState& State, int32_t ShipId)
{
    for (const auto& Job : State.Jobs)
        if (Job.Kind == EPaxCampaignJobKind::Refit && Job.ShipId == ShipId) { return true; }
    return false;
}

int32_t FindUnexploredTarget(const FPaxCampaign& Game, int32_t EmpireId, int32_t OriginSystemId,
    const std::set<int32_t>& Claimed)
{
    const auto* Origin = Game.FindSystem(OriginSystemId);
    if (!Origin) { return 0; }
    int32_t BestId = 0;
    double BestDistance = std::numeric_limits<double>::max();
    for (const auto& System : Game.GetState().Systems)
    {
        if (System.Id == OriginSystemId || Claimed.count(System.Id)) { continue; }
        if (Game.IsSystemDiscovered(EmpireId, System.Id)) { continue; }
        const double DX = static_cast<double>(Origin->X) - static_cast<double>(System.X);
        const double DY = static_cast<double>(Origin->Y) - static_cast<double>(System.Y);
        const double Distance = DX * DX + DY * DY;
        if (Distance < BestDistance - 1.e-9
            || (std::abs(Distance - BestDistance) <= 1.e-9 && (BestId == 0 || System.Id < BestId)))
        {
            BestDistance = Distance;
            BestId = System.Id;
        }
    }
    return BestId;
}

// A Navigate order covers at most three system connections. For a farther
// unknown target the standing order steps along the shortest jump path through
// already mapped space and keeps the final target reserved on the ship.
int32_t NextAutoExploreStep(const FPaxCampaign& Game, int32_t Origin, int32_t Target)
{
    if (Origin == Target) { return 0; }
    std::map<int32_t, int32_t> Parent;
    std::vector<int32_t> Queue{Origin};
    Parent[Origin] = 0;
    bool bFound = false;
    for (size_t Index = 0; Index < Queue.size() && !bFound; ++Index)
    {
        const int32_t Current = Queue[Index];
        for (const int32_t Neighbor : Game.GetNeighborSystemIds(Current))
        {
            if (Parent.count(Neighbor)) { continue; }
            Parent[Neighbor] = Current;
            if (Neighbor == Target) { bFound = true; break; }
            Queue.push_back(Neighbor);
        }
    }
    if (!Parent.count(Target)) { return 0; }
    std::vector<int32_t> Path;
    for (int32_t Current = Target; Current != Origin && Current != 0; Current = Parent[Current])
    {
        Path.push_back(Current);
    }
    std::reverse(Path.begin(), Path.end());
    if (Path.empty()) { return 0; }
    return Path.size() <= 3 ? Target : Path[2];
}

std::set<int32_t> ClaimedTargets(const FPaxCampaign& Game, int32_t EmpireId, int32_t ExcludeShipId)
{
    std::set<int32_t> Claimed;
    for (const auto& Other : Game.GetState().Ships)
    {
        if (Other.Id == ExcludeShipId || !Other.bAutoExplore || Other.Hull <= 0
            || Other.OwnerEmpireId != EmpireId) { continue; }
        if (Other.DestinationSystemId > 0 && !Game.IsSystemDiscovered(EmpireId, Other.DestinationSystemId))
        {
            Claimed.insert(Other.DestinationSystemId);
        }
        else if (Other.AutoExploreTargetSystemId > 0 && !Game.IsSystemDiscovered(EmpireId, Other.AutoExploreTargetSystemId))
        {
            Claimed.insert(Other.AutoExploreTargetSystemId);
        }
    }
    return Claimed;
}
}

FPaxCampaignResult FPaxCampaign::CanAutoExplore(int32_t EmpireId, int32_t ShipId, int32_t Enable) const
{
    const auto Active = ActiveEmpire(*this, EmpireId);
    if (!Active) { return Active; }
    if (!State.Setup.bExpandedCatalog)
    {
        return Fail(EPaxCampaignError::Locked, "Auto-Erkundung erfordert das erweiterte Regelprofil.");
    }
    if (Enable != 0 && Enable != 1)
    {
        return Fail(EPaxCampaignError::InvalidTarget, "Ungueltiger Zustand fuer die Auto-Erkundung.");
    }
    const auto* Ship = FindShip(ShipId);
    if (!Ship || Ship->OwnerEmpireId != EmpireId || Ship->Hull <= 0)
    {
        return Fail(EPaxCampaignError::NotOwner, "Kein eigenes, einsatzbereites Schiff gewaehlt.");
    }
    if (Enable == 0 || Ship->bAutoExplore) { return {}; }
    if (FindUnexploredTarget(*this, EmpireId, Ship->SystemId, {}) == 0)
    {
        return Fail(EPaxCampaignError::InvalidTarget, "Alle Systeme sind bereits erforscht.");
    }
    return {};
}

FPaxCampaignResult FPaxCampaign::DoAutoExplore(int32_t EmpireId, int32_t ShipId, int32_t Enable)
{
    const auto Gate = CanAutoExplore(EmpireId, ShipId, Enable);
    if (!Gate) { return Gate; }
    auto* Ship = Find(State.Ships, ShipId);
    if (Enable == 0)
    {
        Ship->bAutoExplore = false;
        Ship->AutoExploreTargetSystemId = 0;
        return {EPaxCampaignError::None, {}, ShipId};
    }
    if (State.Setup.StandingOrdersVersion != 1)
    {
        State.Setup.StandingOrdersVersion = 1;
    }
    // Auto exploration is a standing order and replaces an orbit-defence order
    // on this ship. Fleetmates keep their orbit defence.
    const int32_t DefensePlanetId = Ship->DefensePlanetId;
    if (DefensePlanetId)
    {
        Ship->DefensePlanetId = 0;
        if (Ship->OrderKind == EPaxCampaignOrderKind::Navigate && Ship->NavigationPlanetId == DefensePlanetId)
        {
            ClearNavigation(*Ship);
        }
        for (auto& Fleet : State.Fleets)
        {
            if (Fleet.OwnerEmpireId != EmpireId || !Contains(Fleet.ShipIds, ShipId)) { continue; }
            bool bHasDefender = false;
            for (const int32_t Id : Fleet.ShipIds)
            {
                const auto* Other = FindShip(Id);
                if (Other && Other->Id != ShipId && Other->Hull > 0
                    && Other->DefensePlanetId == Fleet.DefensePlanetId)
                {
                    bHasDefender = true;
                }
            }
            if (!bHasDefender) { Fleet.DefensePlanetId = 0; }
        }
    }
    Ship->bAutoExplore = true;
    Ship->AutoExploreTargetSystemId = FindUnexploredTarget(*this, EmpireId, Ship->SystemId, {});
    return {EPaxCampaignError::None, {}, ShipId};
}

int32_t FPaxCampaign::GetAutoExploreNextSystem(int32_t ShipId) const
{
    const auto* Ship = FindShip(ShipId);
    if (!Ship || !Ship->bAutoExplore || Ship->Hull <= 0) { return 0; }
    const int32_t EmpireId = Ship->OwnerEmpireId;
    if (Ship->DestinationSystemId > 0 && !IsSystemDiscovered(EmpireId, Ship->DestinationSystemId))
    {
        return Ship->DestinationSystemId;
    }
    if (Ship->AutoExploreTargetSystemId > 0 && !IsSystemDiscovered(EmpireId, Ship->AutoExploreTargetSystemId))
    {
        return Ship->AutoExploreTargetSystemId;
    }
    return FindUnexploredTarget(*this, EmpireId, Ship->SystemId, ClaimedTargets(*this, EmpireId, ShipId));
}

void FPaxCampaign::AdvanceAutoExplore()
{
    if (!State.bActive || State.Setup.StandingOrdersVersion != 1) { return; }
    std::vector<int32_t> ShipIds;
    for (const auto& Ship : State.Ships)
    {
        if (Ship.bAutoExplore) { ShipIds.push_back(Ship.Id); }
    }
    std::sort(ShipIds.begin(), ShipIds.end());
    for (const int32_t ShipId : ShipIds)
    {
        auto* Ship = Find(State.Ships, ShipId);
        if (!Ship) { continue; }
        if (Ship->Hull <= 0 || !FindEmpire(Ship->OwnerEmpireId))
        {
            Ship->bAutoExplore = false;
            Ship->AutoExploreTargetSystemId = 0;
            continue;
        }
        if (Ship->TransitTicks > 0 || Ship->BattleId != 0 || Ship->bRetreating || Ship->bSiegeOrder
            || Ship->DestinationSystemId != 0 || Ship->OrderKind != EPaxCampaignOrderKind::None
            || ShipUnderRefit(State, ShipId))
        {
            continue;
        }
        const int32_t EmpireId = Ship->OwnerEmpireId;
        const std::set<int32_t> Claimed = ClaimedTargets(*this, EmpireId, ShipId);
        int32_t Target = Ship->AutoExploreTargetSystemId;
        if (Target <= 0 || IsSystemDiscovered(EmpireId, Target) || Claimed.count(Target))
        {
            Target = FindUnexploredTarget(*this, EmpireId, Ship->SystemId, Claimed);
            Ship->AutoExploreTargetSystemId = Target;
        }
        if (Target == 0)
        {
            Ship->bAutoExplore = false;
            Ship->AutoExploreTargetSystemId = 0;
            continue;
        }
        const int32_t Step = NextAutoExploreStep(*this, Ship->SystemId, Target);
        if (Step == 0) { continue; }
        FPaxCampaignCommand Order;
        Order.Kind = EPaxCampaignCommandKind::Navigate;
        Order.EmpireId = EmpireId;
        Order.ShipId = ShipId;
        Order.DestinationSystemId = Step;
        Order.X = 0;
        Order.Y = 0;
        Order.PlanetId = 0;
        if (!CanCommand(Order).Ok()) { continue; }
        ApplyCommand(Order);
    }
}
