#include "FPaxCampaignInternal.h"

#include <algorithm>

using namespace PaxCampaignInternal;

namespace
{
FPaxFrontierSector* FindFrontier(FPaxCampaignState& State)
{
    return State.FrontierSectors.empty() ? nullptr : &State.FrontierSectors.front();
}

const FPaxFrontierSector* FindFrontier(const FPaxCampaignState& State)
{
    return State.FrontierSectors.empty() ? nullptr : &State.FrontierSectors.front();
}

bool IsFrontierChoice(EPaxFrontierSectorChoice Choice)
{
    return Choice == EPaxFrontierSectorChoice::Evacuate || Choice == EPaxFrontierSectorChoice::TradeRoute
        || Choice == EPaxFrontierSectorChoice::DefendGate;
}

const FPaxCampaignDesign* FindRaiderDesign(const FPaxCampaignState& State)
{
    for (const auto& Design : State.Designs)
    {
        if (Design.OwnerEmpireId != 1 || Design.bCaptured) { continue; }
        const auto* Hull = FPaxCampaignCatalog::Hull(Design.HullId);
        if (Hull && Hull->Role != "Zivil") { return &Design; }
    }
    return nullptr;
}

int32_t FrontierStars(const FPaxFrontierSector& Site, uint64_t Tick)
{
    const int64_t Total = static_cast<int64_t>(FPaxCampaign::FrontierSectorDurationTicks);
    const int64_t Remaining = Tick < Site.DeadlineTick ? static_cast<int64_t>(Site.DeadlineTick - Tick) : 0;
    if (Remaining > Total * 2 / 3) { return 3; }
    if (Remaining > Total / 3) { return 2; }
    return 1;
}
}

std::vector<FPaxFrontierSector> FPaxCampaign::GetInitialFrontierSector() const
{
    std::vector<FPaxFrontierSector> Sites;
    if (State.Setup.FrontierSectorVersion != 1) { return Sites; }

    int32_t SectorSystem = 0, ColonyPlanet = 0;
    const auto FindInSystem = [this](int32_t SystemId) -> int32_t
    {
        for (const auto& Planet : State.Planets)
        {
            if (Planet.SystemId == SystemId && Planet.OwnerEmpireId < 0 && !Planet.bDestroyed)
            {
                return Planet.Id;
            }
        }
        return 0;
    };
    for (int32_t Neighbor : GetNeighborSystemIds(1))
    {
        if (Neighbor == State.Setup.SystemCount) { continue; }
        ColonyPlanet = FindInSystem(Neighbor);
        if (ColonyPlanet)
        {
            SectorSystem = Neighbor;
            break;
        }
    }
    // A generated galaxy always has a neutral neighbour; this fallback keeps
    // old or hand-authored maps playable instead of dropping the block.
    if (!SectorSystem)
    {
        for (const auto& Planet : State.Planets)
        {
            if (Planet.OwnerEmpireId < 0 && !Planet.bDestroyed && Planet.SystemId != 1)
            {
                SectorSystem = Planet.SystemId;
                ColonyPlanet = Planet.Id;
                break;
            }
        }
    }
    if (!SectorSystem || !ColonyPlanet) { return Sites; }

    FPaxFrontierSector Site;
    Site.SystemId = SectorSystem;
    Site.ColonyPlanetId = ColonyPlanet;
    Site.HomeSystemId = 1;
    Site.CivilianPopulation = 6;
    Site.OpenedTick = FrontierSectorOpeningTick;
    Site.DeadlineTick = Site.OpenedTick + FrontierSectorDurationTicks;
    Sites.push_back(Site);
    return Sites;
}

FPaxFrontierSector FPaxCampaign::GetFrontierSector() const
{
    const auto* Site = FindFrontier(State);
    return Site ? *Site : FPaxFrontierSector{};
}

FPaxCampaignResult FPaxCampaign::CanFrontierSector(const FPaxCampaignCommand& C) const
{
    const auto Active = ActiveEmpire(*this, C.EmpireId);
    if (!Active) { return Active; }
    if (State.Setup.FrontierSectorVersion != 1) { return Fail(EPaxCampaignError::Locked, "Der Grenzsektor ist in diesem Profil nicht aktiv."); }
    const auto* Site = FindFrontier(State);
    if (!Site || C.DestinationSystemId != Site->SystemId)
    {
        return Fail(EPaxCampaignError::InvalidTarget, "Unbekannter Grenzsektor.");
    }
    const auto Choice = static_cast<EPaxFrontierSectorChoice>(C.DefinitionId);
    if (!IsFrontierChoice(Choice))
    {
        return Fail(EPaxCampaignError::InvalidTarget, "Unbekannte Grenzsektor-Entscheidung.");
    }
    if (Site->State == EPaxFrontierSectorState::Pending)
    {
        return Fail(EPaxCampaignError::Busy, "Die Grenzsektor-Krise ist noch nicht geoeffnet.");
    }
    if (Site->State != EPaxFrontierSectorState::Open)
    {
        return Fail(EPaxCampaignError::Busy, "Der Grenzsektor wurde bereits entschieden.");
    }
    const auto* Ship = FindShip(C.ShipId);
    if (!Ship || Ship->OwnerEmpireId != C.EmpireId || Ship->Hull <= 0)
    {
        return Fail(EPaxCampaignError::NotOwner, "Ein eigenes intaktes Schiff muss im Sektor stehen.");
    }
    if (Ship->SystemId != Site->SystemId)
    {
        return Fail(EPaxCampaignError::InvalidTarget, "Das Schiff muss sich im Grenzsektor befinden.");
    }
    if (Ship->TransitTicks || Ship->BattleId)
    {
        return Fail(EPaxCampaignError::Busy, "Das Schiff ist unterwegs oder im Gefecht.");
    }
    for (const auto& Job : State.Jobs)
    {
        if (Job.Kind == EPaxCampaignJobKind::Refit && Job.ShipId == Ship->Id)
        {
            return Fail(EPaxCampaignError::Busy, "Das Schiff befindet sich im Umbau.");
        }
    }
    if (Choice == EPaxFrontierSectorChoice::Evacuate)
    {
        const auto* Colony = FindPlanet(Site->ColonyPlanetId);
        if (!Colony || Colony->OwnerEmpireId != C.EmpireId || Colony->Population <= 0)
        {
            return Fail(EPaxCampaignError::NotOwner, "Die Sektor-Kolonie gehoert nicht mehr zu diesem Reich.");
        }
    }
    if (Choice == EPaxFrontierSectorChoice::DefendGate)
    {
        const auto* Design = FindDesign(Ship->DesignId, Ship->DesignRevision);
        const auto* Hull = Design ? FPaxCampaignCatalog::Hull(Design->HullId) : nullptr;
        if (!Hull || Hull->Role == "Zivil")
        {
            return Fail(EPaxCampaignError::InvalidDesign, "Zur Torverteidigung wird ein Kriegsschiff benoetigt.");
        }
    }
    if (Choice == EPaxFrontierSectorChoice::TradeRoute)
    {
        const auto Move = CanMove(C.EmpireId, C.ShipId, Site->HomeSystemId);
        if (!Move) { return Move; }
    }
    return {};
}

void FPaxCampaign::ResolveFrontierSector(bool bSuccess, int32_t Stars, const FPaxCampaignStock& Reward)
{
    auto* Site = FindFrontier(State);
    if (!Site) { return; }
    Site->State = EPaxFrontierSectorState::Resolved;
    Site->bSuccess = bSuccess;
    Site->ResultStars = std::clamp(Stars, 0, 3);
    Site->ResolvedTick = State.Tick;
    if (auto* Empire = Find(State.Empires, 0))
    {
        if (bSuccess) { Add(Empire->Stock, Reward); }
        else { Empire->Stock.Influence = std::max(0, Empire->Stock.Influence - FrontierFailureInfluenceLoss); }
    }
    Emit(EPaxCampaignEventKind::FrontierResolved, 0, Site->SystemId, Site->SystemId, Site->ColonyPlanetId);
}

FPaxCampaignResult FPaxCampaign::DoFrontierSector(const FPaxCampaignCommand& C)
{
    const auto Valid = CanFrontierSector(C);
    if (!Valid) { return Valid; }
    auto* Site = FindFrontier(State);
    const auto Choice = static_cast<EPaxFrontierSectorChoice>(C.DefinitionId);
    Site->Choice = Choice;

    if (Choice == EPaxFrontierSectorChoice::Evacuate)
    {
        auto* Home = static_cast<FPaxCampaignPlanet*>(nullptr);
        for (auto& Planet : State.Planets)
        {
            if (Planet.OwnerEmpireId == C.EmpireId && Planet.SystemId == Site->HomeSystemId
                && !Planet.bDestroyed && Planet.Population > 0)
            {
                Home = &Planet;
                break;
            }
        }
        if (!Home)
        {
            Site->Choice = EPaxFrontierSectorChoice::None;
            return Fail(EPaxCampaignError::InvalidTarget, "Keine eigene Kolonie fuer die Evakuierung vorhanden.");
        }
        auto* Colony = Find(State.Planets, Site->ColonyPlanetId);
        if (!Colony)
        {
            Site->Choice = EPaxFrontierSectorChoice::None;
            return Fail(EPaxCampaignError::CorruptData, "Die Sektor-Kolonie fehlt.");
        }
        const int32_t Saved = std::max(0, Colony->Population);
        Home->Population = std::min(1000000, Home->Population + Saved);
        Colony->Population = 0;
        Colony->OwnerEmpireId = -1;
        ResolveFrontierSector(true, FrontierStars(*Site, State.Tick), FrontierEvacuationReward);
        return {EPaxCampaignError::None, {}, Site->SystemId};
    }

    if (Choice == EPaxFrontierSectorChoice::TradeRoute)
    {
        const auto Move = DoMove(C.EmpireId, C.ShipId, Site->HomeSystemId);
        if (!Move)
        {
            Site->Choice = EPaxFrontierSectorChoice::None;
            return Move;
        }
        Site->ConvoyShipId = C.ShipId;
        Site->State = EPaxFrontierSectorState::Active;
        return {EPaxCampaignError::None, {}, C.ShipId};
    }

    const auto* EnemyDesign = FindRaiderDesign(State);
    if (!EnemyDesign)
    {
        Site->Choice = EPaxFrontierSectorChoice::None;
        return Fail(EPaxCampaignError::InvalidDesign, "Kein feindlicher Rumpf fuer den Torangriff verfuegbar.");
    }
    AddShip(1, Site->SystemId, *EnemyDesign);
    // The frontier raider is a raiding picket, not a full line battleship. Keep
    // its real design but trim its hull so a single answering warship can
    // resolve the gate defence inside the frontier window.
    auto& Raider = State.Ships.back();
    Raider.MaxHull = std::max(1, Raider.MaxHull * 75 / 100);
    Raider.Hull = Raider.MaxHull;
    Site->RaiderShipId = Raider.Id;
    Site->State = EPaxFrontierSectorState::Active;
    return {EPaxCampaignError::None, {}, Site->RaiderShipId};
}

void FPaxCampaign::AdvanceFrontierSectors()
{
    if (State.Setup.FrontierSectorVersion != 1) { return; }
    auto* Site = FindFrontier(State);
    if (!Site) { return; }

    if (Site->State == EPaxFrontierSectorState::Pending && State.Tick >= Site->OpenedTick)
    {
        Site->State = EPaxFrontierSectorState::Open;
        Emit(EPaxCampaignEventKind::FrontierCrisis, 0, Site->SystemId, Site->SystemId, Site->ColonyPlanetId);
    }
    if (Site->State == EPaxFrontierSectorState::Open && State.Tick >= Site->DeadlineTick)
    {
        ResolveFrontierSector(false, 0, {});
        return;
    }
    if (Site->State != EPaxFrontierSectorState::Active) { return; }

    if (Site->Choice == EPaxFrontierSectorChoice::TradeRoute)
    {
        const auto* Convoy = FindShip(Site->ConvoyShipId);
        if (!Convoy || Convoy->Hull <= 0)
        {
            ResolveFrontierSector(false, 0, {});
            return;
        }
        if (Convoy->SystemId == Site->HomeSystemId && !Convoy->TransitTicks)
        {
            ResolveFrontierSector(true, FrontierStars(*Site, State.Tick), FrontierTradeReward);
            return;
        }
        if (State.Tick >= Site->DeadlineTick) { ResolveFrontierSector(false, 0, {}); }
        return;
    }

    const auto* Raider = FindShip(Site->RaiderShipId);
    const bool bRaiderAlive = Raider && Raider->Hull > 0 && Raider->SystemId == Site->SystemId;
    bool bDefenderPresent = false;
    for (const auto& Ship : State.Ships)
    {
        if (Ship.OwnerEmpireId != 0 || Ship.Hull <= 0 || Ship.SystemId != Site->SystemId || Ship.TransitTicks) { continue; }
        const auto* Design = FindDesign(Ship.DesignId, Ship.DesignRevision);
        const auto* Hull = Design ? FPaxCampaignCatalog::Hull(Design->HullId) : nullptr;
        if (Hull && Hull->Role != "Zivil") { bDefenderPresent = true; break; }
    }
    if (!bRaiderAlive && bDefenderPresent)
    {
        ResolveFrontierSector(true, FrontierStars(*Site, State.Tick), FrontierDefenseReward);
    }
    else if (!bDefenderPresent)
    {
        // A gate defence cannot remain open after its last warship is lost or
        // leaves the sector. Waiting for the deadline hides a real defeat from
        // the player and leaves the sector in an unreachable Active state.
        ResolveFrontierSector(false, 0, {});
    }
    else if (State.Tick >= Site->DeadlineTick)
    {
        ResolveFrontierSector(false, 0, {});
    }
}

FPaxCampaignResult FPaxCampaign::ValidateFrontierSectors() const
{
    if (State.Setup.FrontierSectorVersion == 0)
    {
        return State.FrontierSectors.empty() ? FPaxCampaignResult{}
            : Fail(EPaxCampaignError::CorruptData, "Grenzsektor ohne Profil.");
    }
    if (State.Setup.FrontierSectorVersion != 1 || !State.bActive || State.FrontierSectors.size() != MaxFrontierSectors)
    {
        return Fail(EPaxCampaignError::CorruptData, "Ungueltiges Grenzsektorprofil.");
    }
    const auto& Site = State.FrontierSectors.front();
    const auto* System = FindSystem(Site.SystemId);
    const auto* Colony = FindPlanet(Site.ColonyPlanetId);
    if (!System || !Colony || Colony->SystemId != Site.SystemId || Site.HomeSystemId != 1
        || Site.SystemId <= 0 || Site.SystemId > State.Setup.SystemCount
        || Site.CivilianPopulation < 0 || Site.CivilianPopulation > 1000000
        || Site.ResultStars < 0 || Site.ResultStars > 3
        || Site.OpenedTick != FrontierSectorOpeningTick
        || Site.DeadlineTick != Site.OpenedTick + FrontierSectorDurationTicks)
    {
        return Fail(EPaxCampaignError::CorruptData, "Ungueltiger Grenzsektor.");
    }
    if (Site.State < EPaxFrontierSectorState::Pending || Site.State > EPaxFrontierSectorState::Resolved
        || Site.Choice < EPaxFrontierSectorChoice::None || Site.Choice > EPaxFrontierSectorChoice::DefendGate)
    {
        return Fail(EPaxCampaignError::CorruptData, "Ungueltiger Grenzsektorstatus.");
    }
    if (Site.State == EPaxFrontierSectorState::Resolved)
    {
        const bool bExpiredWithoutChoice = Site.Choice == EPaxFrontierSectorChoice::None
            && Site.ResolvedTick == Site.DeadlineTick && !Site.bSuccess && Site.ResultStars == 0
            && Site.ConvoyShipId == 0 && Site.RaiderShipId == 0;
        if (Site.ResolvedTick == 0 || Site.ResolvedTick > State.Tick
            || (!IsFrontierChoice(Site.Choice) && !bExpiredWithoutChoice)
            || Site.ResultStars < (Site.bSuccess ? 1 : 0))
        {
            return Fail(EPaxCampaignError::CorruptData, "Ungueltiger Grenzsektor-Abschluss.");
        }
    }
    else if (Site.ResolvedTick != 0 || Site.ResultStars != 0 || Site.bSuccess
        || (Site.State != EPaxFrontierSectorState::Active && Site.Choice != EPaxFrontierSectorChoice::None))
    {
        return Fail(EPaxCampaignError::CorruptData, "Offener Grenzsektor enthaelt ein Ergebnis.");
    }
    if (Site.State == EPaxFrontierSectorState::Active
        && Site.Choice != EPaxFrontierSectorChoice::TradeRoute && Site.Choice != EPaxFrontierSectorChoice::DefendGate)
    {
        return Fail(EPaxCampaignError::CorruptData, "Aktiver Grenzsektor hat keine laufende Operation.");
    }
    return {};
}
