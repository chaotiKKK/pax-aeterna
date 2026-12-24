#include "FPaxCampaignInternal.h"

using namespace PaxCampaignInternal;

namespace
{
uint8_t DiscoveryBit(int32_t EmpireId)
{
    return static_cast<uint8_t>(1u << EmpireId);
}

template<class T>
auto FindDiscoverySite(T& Sites, int32_t SystemId)
{
    const auto It = std::find_if(Sites.begin(), Sites.end(), [SystemId](const auto& Site) { return Site.SystemId == SystemId; });
    return It != Sites.end() ? &*It : nullptr;
}

bool IsDiscoveryChoice(EPaxDiscoveryChoice Choice)
{
    return Choice == EPaxDiscoveryChoice::SensorData || Choice == EPaxDiscoveryChoice::Materials;
}

bool ShipCanObserve(const FPaxCampaignState& State, const FPaxCampaignShip& Ship)
{
    if (Ship.OwnerEmpireId < 0 || Ship.OwnerEmpireId > 1 || Ship.Hull <= 0 || Ship.TransitTicks || Ship.BattleId) { return false; }
    for (const auto& Job : State.Jobs)
        if (Job.Kind == EPaxCampaignJobKind::Refit && Job.ShipId == Ship.Id) { return false; }
    return true;
}
}

std::vector<FPaxCampaignDiscoverySite> FPaxCampaign::GetInitialDiscoverySites() const
{
    std::vector<FPaxCampaignDiscoverySite> Sites;
    auto Used = [&Sites](int32_t SystemId)
    {
        return std::any_of(Sites.begin(), Sites.end(), [SystemId](const auto& Site) { return Site.SystemId == SystemId; });
    };
    auto IsSalvage = [this](int32_t SystemId)
    {
        return std::any_of(State.SalvageSites.begin(), State.SalvageSites.end(), [SystemId](const auto& Site) { return Site.SystemId == SystemId; });
    };
    for (int32_t EmpireId : {0, 1})
    {
        const int32_t Home = EmpireId == 0 ? 1 : State.Setup.SystemCount;
        const auto Neighbors = GetNeighborSystemIds(Home);
        int32_t SystemId = 0;
        for (const int32_t Id : Neighbors)
            if (Id != 1 && Id != State.Setup.SystemCount && !Used(Id) && !IsSalvage(Id)) { SystemId = Id; break; }
        if (!SystemId)
            for (const int32_t Id : Neighbors)
                if (Id != 1 && Id != State.Setup.SystemCount && !Used(Id)) { SystemId = Id; break; }
        if (!SystemId)
            for (const int32_t Id : Neighbors)
                if (Id != 1 && Id != State.Setup.SystemCount) { SystemId = Id; break; }
        if (!SystemId) { SystemId = Home; }
        if (auto* Site = FindDiscoverySite(Sites, SystemId)) { (void)Site; continue; }
        Sites.push_back({});
        Sites.back().SystemId = SystemId;
    }
    return Sites;
}

std::vector<FPaxCampaignDiscoverySite> FPaxCampaign::GetVisibleDiscoverySites(int32_t EmpireId) const
{
    std::vector<FPaxCampaignDiscoverySite> Sites;
    if (!FindEmpire(EmpireId)) { return Sites; }
    for (const auto& Site : State.DiscoverySites)
        if (Site.ResolvedByEmpireId < 0 || Site.ResolvedByEmpireId == EmpireId
            || (Site.DiscoveredEmpiresMask & DiscoveryBit(EmpireId)))
        { Sites.push_back(Site); }
    return Sites;
}

void FPaxCampaign::AdvanceDiscoverySites()
{
    if (State.Setup.DiscoveryVersion != 1) { return; }
    for (auto& Site : State.DiscoverySites)
    {
        if (Site.ResolvedByEmpireId >= 0) { continue; }
        for (const auto& Ship : State.Ships)
        {
            if (Ship.SystemId != Site.SystemId || !ShipCanObserve(State, Ship)) { continue; }
            const uint8_t Bit = DiscoveryBit(Ship.OwnerEmpireId);
            if (Site.DiscoveredEmpiresMask & Bit) { continue; }
            const int32_t Range = GetShipSensorRange(Ship.Id);
            if (Range <= 0) { continue; }
            const FPaxCampaignPoint Position = GetShipLocalPosition(Ship.Id);
            if (Position.X * Position.X + Position.Y * Position.Y > double(Range) * Range) { continue; }
            Site.DiscoveredEmpiresMask |= Bit;
            Emit(EPaxCampaignEventKind::DiscoverySiteFound, Ship.OwnerEmpireId, Ship.Id, Site.SystemId);
        }
    }
}

FPaxCampaignResult FPaxCampaign::CanDiscovery(const FPaxCampaignCommand& C) const
{
    const auto Active = ActiveEmpire(*this, C.EmpireId);
    if (!Active) { return Active; }
    const auto Choice = static_cast<EPaxDiscoveryChoice>(C.DefinitionId);
    if (State.Setup.DiscoveryVersion != 1 || !IsDiscoveryChoice(Choice))
        return Fail(EPaxCampaignError::InvalidTarget, "Ungueltiger Entdeckungsauftrag.");
    const auto* Site = FindDiscoverySite(State.DiscoverySites, C.DestinationSystemId);
    if (!Site || !(Site->DiscoveredEmpiresMask & DiscoveryBit(C.EmpireId)))
        return Fail(EPaxCampaignError::InvalidTarget, "Kein aufgedecktes Entdeckungsziel in diesem System.");
    if (Site->ResolvedByEmpireId >= 0)
        return Fail(EPaxCampaignError::Busy, "Dieses Entdeckungsziel wurde bereits geloest.");
    const auto* Ship = FindShip(C.ShipId);
    if (!Ship || Ship->OwnerEmpireId != C.EmpireId || Ship->Hull <= 0)
        return Fail(EPaxCampaignError::NotOwner, "Entdeckung erfordert ein eigenes intaktes Schiff.");
    if (Ship->BattleId) { return Fail(EPaxCampaignError::InCombat, "Entdeckung im Gefecht nicht moeglich."); }
    if (!ShipCanObserve(State, *Ship))
        return Fail(EPaxCampaignError::Busy, "Das Schiff ist unterwegs oder im Umbau.");
    if (Ship->SystemId != Site->SystemId)
        return Fail(EPaxCampaignError::InvalidTarget, "Das Schiff muss sich im Zielsystem befinden.");
    const int32_t Range = GetShipSensorRange(Ship->Id);
    if (Range <= 0) { return Fail(EPaxCampaignError::InvalidTarget, "Das Schiff hat keine Sensorreichweite."); }
    const FPaxCampaignPoint Position = GetShipLocalPosition(Ship->Id);
    if (Position.X * Position.X + Position.Y * Position.Y > double(Range) * Range)
        return Fail(EPaxCampaignError::InvalidTarget, "Das Ziel liegt ausserhalb der Sensorreichweite.");
    return {};
}

FPaxCampaignResult FPaxCampaign::DoDiscovery(const FPaxCampaignCommand& C)
{
    const auto Valid = CanDiscovery(C);
    if (!Valid) { return Valid; }
    auto* Site = FindDiscoverySite(State.DiscoverySites, C.DestinationSystemId);
    Site->ResolvedByEmpireId = C.EmpireId;
    Site->Choice = static_cast<EPaxDiscoveryChoice>(C.DefinitionId);
    Site->ResolvedTick = State.Tick;
    if (Site->Choice == EPaxDiscoveryChoice::Materials)
        Add(Find(State.Empires, C.EmpireId)->Stock, DiscoveryMaterialsReward);
    Emit(EPaxCampaignEventKind::DiscoveryResolved, C.EmpireId, C.ShipId, Site->SystemId);
    return {EPaxCampaignError::None, {}, Site->SystemId};
}

FPaxCampaignResult FPaxCampaign::ValidateDiscoverySites() const
{
    if (State.Setup.DiscoveryVersion == 0 && State.DiscoverySites.empty()) { return {}; }
    if (State.Setup.DiscoveryVersion != 1 || !State.bActive || !State.Setup.bExpandedCatalog
        || State.DiscoverySites.empty() || State.DiscoverySites.size() > MaxDiscoverySites)
        return Fail(EPaxCampaignError::CorruptData, "Ungueltiges Entdeckungsprofil.");

    const auto Initial = GetInitialDiscoverySites();
    if (State.DiscoverySites.size() != Initial.size())
        return Fail(EPaxCampaignError::CorruptData, "Ungueltige Liste der Entdeckungsziele.");
    for (size_t Index = 0; Index < Initial.size(); ++Index)
    {
        const auto& Site = State.DiscoverySites[Index];
        const auto& Briefing = Initial[Index];
        if (Site.SystemId != Briefing.SystemId || Site.DiscoveredEmpiresMask > 3
            || Site.ResolvedByEmpireId < -1 || Site.ResolvedByEmpireId > 1 || Site.ResolvedTick > State.Tick)
            return Fail(EPaxCampaignError::CorruptData, "Ungueltiges Entdeckungsziel.");
        if (Site.ResolvedByEmpireId == -1)
        {
            if (Site.Choice != EPaxDiscoveryChoice::None || Site.ResolvedTick != 0)
                return Fail(EPaxCampaignError::CorruptData, "Offenes Entdeckungsziel enthaelt eine Entscheidung.");
        }
        else if (!IsDiscoveryChoice(Site.Choice) || !(Site.DiscoveredEmpiresMask & DiscoveryBit(Site.ResolvedByEmpireId)))
            return Fail(EPaxCampaignError::CorruptData, "Ungueltige Entdeckungsentscheidung.");
    }
    return {};
}
