#include "FPaxCampaignInternal.h"

#include <algorithm>
#include <limits>
#include <map>
#include <set>
#include <vector>

using namespace PaxCampaignInternal;

namespace
{
constexpr uint64_t AiScoutStartTick = 1500; // 150 simulated seconds at 10 Hz.
constexpr uint64_t LegacyAiAttackStartTick = 12000;

bool IsColonyDesign(const FPaxCampaignDesign& Design)
{
    if (Design.HullId == 1) { return true; }
    const auto* Hull = FPaxCampaignCatalog::Hull(Design.HullId);
    return Hull && (Hull->Key == "sh_kolonie" || Hull->Key == "sh_org_samenkapsel" || Hull->Key == "sh_kri_garten");
}

bool IsWarshipDesign(const FPaxCampaignDesign& Design)
{
    if (IsColonyDesign(Design)) { return false; }
    if (const auto* Hull = FPaxCampaignCatalog::Hull(Design.HullId))
    {
        if (Hull->Role == "Zivil") { return false; }
    }
    for (const int32_t ModuleId : Design.ModuleIds)
    {
        const auto* Module = FPaxCampaignCatalog::Module(ModuleId);
        if (Module && Module->Kind == EPaxCampaignModuleKind::Weapon && Module->Family != "bombardement") { return true; }
    }
    return false;
}

bool IsWarship(const FPaxCampaign& Game, const FPaxCampaignShip& Ship)
{
    const auto* Design = Game.FindDesign(Ship.DesignId, Ship.DesignRevision);
    return Design && IsWarshipDesign(*Design);
}

int32_t JumpDistance(const FPaxCampaign& Game, int32_t From, int32_t To)
{
    if (From == To) { return 0; }
    std::map<int32_t, int32_t> Distance;
    Distance[From] = 0;
    std::vector<int32_t> Queue{From};
    for (size_t Index = 0; Index < Queue.size(); ++Index)
    {
        const int32_t System = Queue[Index];
        for (const int32_t Neighbor : Game.GetNeighborSystemIds(System))
        {
            if (Distance.count(Neighbor)) { continue; }
            Distance[Neighbor] = Distance[System] + 1;
            if (Neighbor == To) { return Distance[Neighbor]; }
            Queue.push_back(Neighbor);
        }
    }
    return -1;
}

int32_t NextJumpTowards(const FPaxCampaign& Game, int32_t From, int32_t To)
{
    if (From == To) { return 0; }
    std::map<int32_t, int32_t> Parent;
    Parent[From] = 0;
    std::vector<int32_t> Queue{From};
    for (size_t Index = 0; Index < Queue.size() && !Parent.count(To); ++Index)
    {
        for (const int32_t Neighbor : Game.GetNeighborSystemIds(Queue[Index]))
        {
            if (!Parent.count(Neighbor)) { Parent[Neighbor] = Queue[Index]; Queue.push_back(Neighbor); }
        }
    }
    if (!Parent.count(To)) { return 0; }
    int32_t Next = To;
    while (Parent[Next] && Parent[Next] != From) { Next = Parent[Next]; }
    return Parent[Next] == From ? Next : 0;
}

int32_t HomeSystemOf(const FPaxCampaign& Game, int32_t EmpireId)
{
    int32_t Home = 0;
    int64_t Best = -1;
    for (const auto& Planet : Game.GetState().Planets)
    {
        if (Planet.OwnerEmpireId != EmpireId || Planet.bDestroyed) { continue; }
        const int64_t Score = Game.GetEffectiveStat(EmpireId, "forschung", Planet.Id) * 100
            + Game.GetEffectiveStat(EmpireId, "maxSlots", Planet.Id);
        if (Score > Best || (Score == Best && Planet.SystemId < Home))
        {
            Best = Score;
            Home = Planet.SystemId;
        }
    }
    return Home;
}

int32_t HomePlanetOf(const FPaxCampaign& Game, int32_t EmpireId, int32_t HomeSystemId)
{
    int32_t PlanetId = 0;
    for (const auto& Planet : Game.GetState().Planets)
    {
        if (Planet.OwnerEmpireId == EmpireId && !Planet.bDestroyed && Planet.SystemId == HomeSystemId)
        {
            if (!PlanetId || Planet.Id < PlanetId) { PlanetId = Planet.Id; }
        }
    }
    return PlanetId;
}

int32_t WarshipCount(const FPaxCampaign& Game, int32_t EmpireId)
{
    int32_t Count = 0;
    for (const auto& Ship : Game.GetState().Ships)
    {
        if (Ship.OwnerEmpireId == EmpireId && Ship.Hull > 0 && IsWarship(Game, Ship)) { ++Count; }
    }
    return Count;
}

int32_t StrongestAtHome(const FPaxCampaign& Game, int32_t EmpireId, int32_t HomeSystemId)
{
    int32_t BestId = 0, BestValue = -1;
    for (const auto& Ship : Game.GetState().Ships)
    {
        if (Ship.OwnerEmpireId != EmpireId || Ship.Hull <= 0 || Ship.SystemId != HomeSystemId || Ship.TransitTicks || Ship.BattleId
            || !IsWarship(Game, Ship)) { continue; }
        const int32_t Value = Ship.Hull + Ship.Shield;
        if (Value > BestValue || (Value == BestValue && Ship.Id < BestId))
        {
            BestValue = Value;
            BestId = Ship.Id;
        }
    }
    return BestId;
}

bool HostileNear(const FPaxCampaign& Game, int32_t EmpireId, int32_t SystemId, int32_t Radius)
{
    for (const auto& Ship : Game.GetState().Ships)
    {
        if (Ship.OwnerEmpireId == EmpireId || Ship.Hull <= 0 || !Game.IsHostile(EmpireId, Ship.OwnerEmpireId)) { continue; }
        const int32_t Distance = JumpDistance(Game, Ship.SystemId, SystemId);
        if (Distance >= 0 && Distance <= Radius) { return true; }
    }
    return false;
}

int32_t ColonyDesignId(const FPaxCampaign& Game, int32_t EmpireId)
{
    for (const auto& Design : Game.GetState().Designs)
    {
        if (Design.OwnerEmpireId == EmpireId && !Design.bCaptured && IsColonyDesign(Design)) { return Design.Id; }
    }
    return 0;
}
}

FPaxAiBorderReport FPaxCampaign::GetAiBorderReport(int32_t EmpireId) const
{
    FPaxAiBorderReport Report;
    Report.EmpireId = EmpireId;
    const auto* Empire = FindEmpire(EmpireId);
    if (!Empire) { return Report; }

    Report.HomeSystemId = HomeSystemOf(*this, EmpireId);
    if (!Report.HomeSystemId) { return Report; }

    // The hostile colony closest to home is the AI's frontier target. Systems
    // without a hostile colony cannot anchor a border strategy.
    int32_t Target = 0, BestTargetDistance = std::numeric_limits<int32_t>::max();
    for (const auto& Planet : State.Planets)
    {
        if (Planet.OwnerEmpireId < 0 || Planet.bDestroyed || !IsHostile(EmpireId, Planet.OwnerEmpireId)) { continue; }
        const int32_t Distance = JumpDistance(*this, Report.HomeSystemId, Planet.SystemId);
        if (Distance < 0) { continue; }
        if (Distance < BestTargetDistance || (Distance == BestTargetDistance && Planet.SystemId < Target))
        {
            BestTargetDistance = Distance;
            Target = Planet.SystemId;
        }
    }
    if (!Target)
    {
        Report.Phase = EPaxAiBorderPhase::Expanding;
        Report.bArkAvailable = false;
        for (const auto& Ship : State.Ships)
        {
            const auto* Design = FindDesign(Ship.DesignId, Ship.DesignRevision);
            if (Ship.OwnerEmpireId == EmpireId && Ship.Hull > 0 && Design && IsColonyDesign(*Design)) { Report.bArkAvailable = true; break; }
        }
        return Report;
    }
    Report.TargetSystemId = Target;

    int32_t Border = 0, BestBorderDistance = std::numeric_limits<int32_t>::max();
    for (const auto& Planet : State.Planets)
    {
        if (Planet.OwnerEmpireId != EmpireId || Planet.bDestroyed) { continue; }
        const int32_t Distance = JumpDistance(*this, Planet.SystemId, Target);
        if (Distance < 0) { continue; }
        if (Distance < BestBorderDistance
            || (Distance == BestBorderDistance && Planet.SystemId == Report.HomeSystemId)
            || (Distance == BestBorderDistance && Planet.SystemId < Border))
        {
            BestBorderDistance = Distance;
            Border = Planet.SystemId;
        }
    }
    Report.BorderSystemId = Border;

    // Only real combat hulls count toward the strength comparison; arks and
    // civilian ships cannot decide an assault.
    int32_t TargetStrength = 0;
    for (const auto& Ship : State.Ships)
    {
        if (Ship.OwnerEmpireId == EmpireId || Ship.Hull <= 0 || Ship.SystemId != Target || Ship.TransitTicks
            || !IsWarship(*this, Ship)) { continue; }
        ++TargetStrength;
    }
    for (const auto& Planet : State.Planets)
    {
        if (Planet.SystemId == Target && Planet.OwnerEmpireId >= 0 && !Planet.bDestroyed && Planet.Defense > 0) { ++TargetStrength; }
    }
    Report.TargetStrength = TargetStrength;

    const bool bThreatNearHome = HostileNear(*this, EmpireId, Report.HomeSystemId, 1);
    Report.bHomeThreatened = bThreatNearHome;
    if (bThreatNearHome && WarshipCount(*this, EmpireId) > 1)
    {
        Report.ReserveShipId = StrongestAtHome(*this, EmpireId, Report.HomeSystemId);
    }

    int32_t ScoutDistance = std::numeric_limits<int32_t>::max();
    for (const auto& Ship : State.Ships)
    {
        if (Ship.OwnerEmpireId != EmpireId || Ship.Hull <= 0 || !IsWarship(*this, Ship)
            || Ship.Id == Report.ReserveShipId) { continue; }
        const int32_t Distance = JumpDistance(*this, Ship.SystemId, Target);
        if (Distance < 0) { continue; }
        if (Distance < ScoutDistance || (Distance == ScoutDistance && (!Report.ScoutShipId || Ship.Id < Report.ScoutShipId)))
        {
            ScoutDistance = Distance;
            Report.ScoutShipId = Ship.Id;
        }
        if (Ship.SystemId == Target || Ship.DestinationSystemId == Target) { Report.bAssaultInProgress = true; }
        if (Ship.SystemId == Target) { Report.CommittedFleetCount++; }
        else if (Ship.SystemId == Border)
        {
            Report.BorderFleetCount++;
            Report.CommittedFleetCount++;
        }
        else if (Ship.TransitTicks && Ship.DestinationSystemId == Target) { Report.CommittedFleetCount++; }
        else if (Distance <= 1) { Report.CommittedFleetCount++; }
    }
    Report.ScoutDistance = ScoutDistance == std::numeric_limits<int32_t>::max() ? -1 : ScoutDistance;
    Report.bScouted = Report.ScoutDistance >= 0 && Report.ScoutDistance <= 1;
    Report.OwnStrength = Report.CommittedFleetCount;
    const int32_t Difficulty = GetAiDifficultyFor(EmpireId);
    Report.bStrengthReady = Report.bScouted && (AiTreatsEqualStrengthAsReady(Difficulty)
        ? Report.OwnStrength >= Report.TargetStrength
        : Report.OwnStrength > Report.TargetStrength + AiAttackMarginFor(Difficulty));

    for (const auto& Ship : State.Ships)
    {
        const auto* Design = FindDesign(Ship.DesignId, Ship.DesignRevision);
        if (Ship.OwnerEmpireId != EmpireId || Ship.Hull <= 0 || !Design || !IsColonyDesign(*Design)) { continue; }
        Report.bArkAvailable = true;
        break;
    }
    for (const auto& Job : State.Jobs)
    {
        const auto* Design = FindDesign(Job.DesignId, Job.DesignRevision);
        if (Job.OwnerEmpireId == EmpireId && Job.Kind == EPaxCampaignJobKind::Ship && Design && IsColonyDesign(*Design))
        {
            Report.bArkReplacementQueued = true;
            break;
        }
    }
    for (const auto& Colony : State.Ships)
    {
        const auto* ColonyDesign = FindDesign(Colony.DesignId, Colony.DesignRevision);
        if (Colony.OwnerEmpireId != EmpireId || Colony.Hull <= 0 || !Colony.TransitTicks || !ColonyDesign || !IsColonyDesign(*ColonyDesign)) { continue; }
        for (const auto& Escort : State.Ships)
        {
            if (Escort.OwnerEmpireId != EmpireId || Escort.Hull <= 0 || !Escort.TransitTicks
                || Escort.DestinationSystemId != Colony.DestinationSystemId || !IsWarship(*this, Escort)) { continue; }
            Report.bColonyEscort = true;
            Report.EscortShipId = Escort.Id;
            break;
        }
        if (Report.bColonyEscort) { break; }
    }

    if (Report.bAssaultInProgress || Report.bStrengthReady) { Report.Phase = EPaxAiBorderPhase::Attacking; }
    else if (Report.bScouted || Report.BorderFleetCount > 0) { Report.Phase = EPaxAiBorderPhase::Massing; }
    else { Report.Phase = EPaxAiBorderPhase::Scouting; }
    return Report;
}

void FPaxCampaign::AiEscortColonyMove(int32_t EmpireId, int32_t OriginSystemId, int32_t DestinationSystemId)
{
    // Normally one warship stays home. If the origin is secure a single hull is
    // enough to escort the colony move instead of leaving it unprotected.
    const int32_t Warships = WarshipCount(*this, EmpireId);
    if (Warships < 1) { return; }
    if (Warships < 2 && HostileNear(*this, EmpireId, OriginSystemId, 1)) { return; }
    // A hostile fleet next to the home system pins one home defender; the colony
    // escort must never pull that reserved ship out of its defensive station.
    const int32_t HomeSystemId = HomeSystemOf(*this, EmpireId);
    const int32_t ReserveShipId = HomeSystemId && HostileNear(*this, EmpireId, HomeSystemId, 1)
        ? StrongestAtHome(*this, EmpireId, HomeSystemId) : 0;
    int32_t BestId = 0, BestValue = -1;
    for (const auto& Ship : State.Ships)
    {
        if (Ship.OwnerEmpireId != EmpireId || Ship.Hull <= 0 || Ship.TransitTicks || Ship.BattleId
            || Ship.Id == ReserveShipId || !IsWarship(*this, Ship)) { continue; }
        // Prefer a ship already at the colony's origin; a frontier escort may
        // still rendezvous from another friendly system.
        const int32_t Score = (Ship.SystemId == OriginSystemId ? 1000000 : 0) + Ship.Hull + Ship.Shield;
        if (Score > BestValue || (Score == BestValue && Ship.Id < BestId)) { BestValue = Score; BestId = Ship.Id; }
    }
    if (BestId) { DoMove(EmpireId, BestId, DestinationSystemId); }
}

void FPaxCampaign::AdvanceLegacyAiAttack(int32_t EmpireId)
{
    if (State.Tick < LegacyAiAttackStartTick) { return; }

    std::set<int32_t> ContestedSystems;
    if (State.Setup.SalvageVersion == 1)
    {
        // Arrivals and AI movement precede battle detection. Since format 7,
        // an enemy already at the jump exit can intercept on the arrival tick.
        for (const auto& Ship : State.Ships)
        {
            if (IsShipPresent(Ship) && IsHostile(EmpireId, Ship.OwnerEmpireId))
            {
                ContestedSystems.insert(Ship.SystemId);
            }
        }
    }
    for (const auto& Ship : State.Ships)
    {
        if (Ship.OwnerEmpireId != EmpireId || !IsShipPresent(Ship) || Ship.BattleId
            || ContestedSystems.count(Ship.SystemId)) { continue; }
        const auto* Design = FindDesign(Ship.DesignId, Ship.DesignRevision);
        if (!Design || std::none_of(Design->ModuleIds.begin(), Design->ModuleIds.end(), [&](int32_t Id) {
            const auto* Module = FPaxCampaignCatalog::Module(Id, State.Setup.CombatBalanceVersion);
            return Module && Module->Kind == EPaxCampaignModuleKind::Weapon && Module->Family != "bombardement";
        })) { continue; }

        for (const auto& Planet : State.Planets)
        {
            if (Planet.OwnerEmpireId < 0 || !IsHostile(EmpireId, Planet.OwnerEmpireId)
                || Planet.SystemId == Ship.SystemId) { continue; }
            const int32_t Next = NextJumpTowards(*this, Ship.SystemId, Planet.SystemId);
            if (Next && CanMove(EmpireId, Ship.Id, Next)) { DoMove(EmpireId, Ship.Id, Next); }
            break;
        }
    }
}

void FPaxCampaign::AdvanceAiBorderStrategy(int32_t EmpireId)
{
    if (State.Tick < static_cast<uint64_t>(AiScoutStartTickFor(GetAiDifficultyFor(EmpireId)))) { return; }
    const auto* Empire = FindEmpire(EmpireId);
    if (!Empire || !Empire->bAI) { return; }
    // A measurement goal bot plays tall for research and economy and never raids.
    if (IsGoalMeasurementBot(EmpireId)) { return; }
    const FPaxAiBorderReport Report = GetAiBorderReport(EmpireId);
    if (!Report.TargetSystemId || !Report.BorderSystemId) { return; }

    const int32_t HomePlanetId = HomePlanetOf(*this, EmpireId, Report.HomeSystemId);
    if (!Report.bArkAvailable && !Report.bArkReplacementQueued && HomePlanetId)
    {
        const int32_t DesignId = ColonyDesignId(*this, EmpireId);
        if (DesignId && CanShip(EmpireId, HomePlanetId, DesignId))
        {
            DoShip(EmpireId, HomePlanetId, DesignId);
        }
    }

    // The frontier force is paid through the normal shipyard job. Building an
    // existing warship design keeps the AI competent even before it has
    // unlocked a larger expanded hull.
    const int32_t DesiredWarships = AiDesiredWarshipsFor(GetAiDifficultyFor(EmpireId), Report.TargetStrength);
    int32_t QueuedWarships = 0;
    for (const auto& Job : State.Jobs)
    {
        const auto* Design = FindDesign(Job.DesignId, Job.DesignRevision);
        if (Job.OwnerEmpireId == EmpireId && Job.Kind == EPaxCampaignJobKind::Ship && Design && IsWarshipDesign(*Design)) { ++QueuedWarships; }
    }
    if (HomePlanetId && WarshipCount(*this, EmpireId) + QueuedWarships < DesiredWarships)
    {
        for (const auto& Design : State.Designs)
        {
            if (Design.OwnerEmpireId != EmpireId || Design.bCaptured) { continue; }
            if (IsWarshipDesign(Design) && CanShip(EmpireId, HomePlanetId, Design.Id, Design.Revision))
            {
                DoShip(EmpireId, HomePlanetId, Design.Id, Design.Revision);
                break;
            }
        }
    }

    // Every idle warship belongs to the frontier plan. Until the target is
    // scouted one ship closes the last jump; the rest gathers at the border.
    // The single reserved home defender is the one real exception.
    for (const auto& Ship : State.Ships)
    {
        if (Ship.OwnerEmpireId != EmpireId || Ship.Hull <= 0 || Ship.TransitTicks || Ship.BattleId
            || Ship.Id == Report.ReserveShipId || !IsWarship(*this, Ship)) { continue; }
        if (Ship.SystemId == Report.TargetSystemId) { continue; }
        int32_t Destination = 0;
        if (Report.bScouted && Report.bStrengthReady)
        {
            Destination = NextJumpTowards(*this, Ship.SystemId, Report.TargetSystemId);
        }
        else if (!Report.bScouted && Ship.Id == Report.ScoutShipId)
        {
            Destination = NextJumpTowards(*this, Ship.SystemId, Report.TargetSystemId);
        }
        else if (Report.bScouted && !Report.bStrengthReady && Ship.Id == Report.ScoutShipId)
        {
            // The scout holds its observation post while the border force gathers.
        }
        else if (Ship.SystemId != Report.BorderSystemId)
        {
            Destination = NextJumpTowards(*this, Ship.SystemId, Report.BorderSystemId);
        }
        if (Destination && CanMove(EmpireId, Ship.Id, Destination)) { DoMove(EmpireId, Ship.Id, Destination); }
    }
}
