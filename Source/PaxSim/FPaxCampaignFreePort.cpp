#include "FPaxCampaignInternal.h"

#include <algorithm>

using namespace PaxCampaignInternal;

namespace
{
FPaxCampaignFreePort* FindFreePort(FPaxCampaignState& State)
{
    return State.FreePorts.empty() ? nullptr : &State.FreePorts.front();
}

const FPaxCampaignFreePort* FindFreePort(const FPaxCampaignState& State)
{
    return State.FreePorts.empty() ? nullptr : &State.FreePorts.front();
}

bool IsFreePortChoice(EPaxFreePortChoice Choice)
{
    return Choice == EPaxFreePortChoice::Contract || Choice == EPaxFreePortChoice::Escort
        || Choice == EPaxFreePortChoice::Blockade;
}

const FPaxCampaignDesign* FindFreePortRaiderDesign(const FPaxCampaignState& State)
{
    for (const auto& Design : State.Designs)
    {
        if (Design.OwnerEmpireId != 1 || Design.bCaptured) { continue; }
        const auto* Hull = FPaxCampaignCatalog::Hull(Design.HullId);
        if (Hull && Hull->Role != "Zivil") { return &Design; }
    }
    return nullptr;
}

bool ShipInRefit(const FPaxCampaignState& State, int32_t ShipId)
{
    for (const auto& Job : State.Jobs)
        if (Job.Kind == EPaxCampaignJobKind::Refit && Job.ShipId == ShipId) { return true; }
    return false;
}

bool IsWarship(const FPaxCampaignState& State, const FPaxCampaignShip& Ship)
{
    if (Ship.Hull <= 0 || Ship.TransitTicks) { return false; }
    const auto* Design = Find(State.Designs, Ship.DesignId);
    const auto* Hull = Design ? FPaxCampaignCatalog::Hull(Design->HullId) : nullptr;
    return Hull && Hull->Role != "Zivil";
}

bool HasDefender(const FPaxCampaignState& State, int32_t SystemId)
{
    for (const auto& Ship : State.Ships)
        if (Ship.OwnerEmpireId == 0 && Ship.SystemId == SystemId && IsWarship(State, Ship)) { return true; }
    return false;
}

int32_t ClampReputation(int32_t Value)
{
    return std::clamp(Value, -FPaxCampaign::FreePortMaxReputation, FPaxCampaign::FreePortMaxReputation);
}

int32_t ClampVolume(int32_t Value)
{
    return std::clamp(Value, 0, FPaxCampaign::FreePortMaxTradeVolume);
}
}

std::vector<FPaxCampaignFreePort> FPaxCampaign::GetInitialFreePort() const
{
    std::vector<FPaxCampaignFreePort> Ports;
    if (State.Setup.FreePortVersion != 1) { return Ports; }

    const int32_t FrontierSystem = State.FrontierSectors.empty() ? 0 : State.FrontierSectors.front().SystemId;
    const auto FindNeutralPlanet = [this](int32_t SystemId) -> int32_t
    {
        for (const auto& Planet : State.Planets)
            if (Planet.SystemId == SystemId && Planet.OwnerEmpireId < 0 && !Planet.bDestroyed
                && Planet.Population == 0 && Planet.Buildings.empty()) { return Planet.Id; }
        return 0;
    };

    int32_t PortSystem = 0, PortPlanet = 0;
    for (int32_t Neighbor : GetNeighborSystemIds(1))
    {
        if (Neighbor == 1 || Neighbor == FrontierSystem) { continue; }
        PortPlanet = FindNeutralPlanet(Neighbor);
        if (PortPlanet) { PortSystem = Neighbor; break; }
    }
    if (!PortSystem)
        for (const auto& Planet : State.Planets)
            if (Planet.SystemId != 1 && Planet.SystemId != FrontierSystem
                && Planet.OwnerEmpireId < 0 && !Planet.bDestroyed
                && Planet.Population == 0 && Planet.Buildings.empty())
            {
                PortSystem = Planet.SystemId; PortPlanet = Planet.Id; break;
            }
    if (!PortSystem)
        for (int32_t Neighbor : GetNeighborSystemIds(1))
            if (Neighbor != 1)
            {
                PortSystem = Neighbor;
                for (const auto& Planet : State.Planets)
                    if (Planet.SystemId == Neighbor) { PortPlanet = Planet.Id; break; }
                if (PortPlanet) { break; }
            }
    if (!PortSystem)
        for (const auto& Planet : State.Planets)
            if (Planet.SystemId != 1) { PortSystem = Planet.SystemId; PortPlanet = Planet.Id; break; }
    if (!PortSystem || !PortPlanet) { return Ports; }

    FPaxCampaignFreePort Port;
    Port.SystemId = PortSystem;
    Port.PortPlanetId = PortPlanet;
    Port.HomeSystemId = 1;
    Port.State = EPaxFreePortState::Hidden;
    Port.ContactTick = FreePortContactTick;
    Port.TradeVolume = 10;
    Ports.push_back(Port);
    return Ports;
}

FPaxCampaignFreePort FPaxCampaign::GetFreePort() const
{
    const auto* Port = FindFreePort(State);
    return Port ? *Port : FPaxCampaignFreePort{};
}

FPaxCampaignResult FPaxCampaign::CanFreePort(const FPaxCampaignCommand& C) const
{
    const auto Active = ActiveEmpire(*this, C.EmpireId);
    if (!Active) { return Active; }
    if (State.Setup.FreePortVersion != 1)
        return Fail(EPaxCampaignError::Locked, "Der Freihafen ist in diesem Profil nicht aktiv.");
    const auto* Port = FindFreePort(State);
    if (!Port || C.DestinationSystemId != Port->SystemId)
        return Fail(EPaxCampaignError::InvalidTarget, "Unbekannter Freihafen.");
    const auto Choice = static_cast<EPaxFreePortChoice>(C.DefinitionId);
    if (!IsFreePortChoice(Choice))
        return Fail(EPaxCampaignError::InvalidTarget, "Unbekannte Freihafen-Entscheidung.");

    if (Choice == EPaxFreePortChoice::Contract)
    {
        if (Port->State != EPaxFreePortState::Offered && Port->State != EPaxFreePortState::Closed
            && Port->State != EPaxFreePortState::Blockaded)
            return Fail(EPaxCampaignError::Locked, "Der Hafen verhandelt gerade nicht.");
        if (FindEmpire(C.EmpireId)->Stock.Influence < FreePortContractInfluenceCost)
            return Fail(EPaxCampaignError::InsufficientResources, "Zu wenig Einfluss fuer den Hafenvertrag.");
        return {};
    }
    if (Choice == EPaxFreePortChoice::Escort)
    {
        if (Port->State != EPaxFreePortState::Contracted && Port->State != EPaxFreePortState::Contested)
            return Fail(EPaxCampaignError::Locked, "Erst einen Handelsvertrag schliessen.");
        const auto* Ship = FindShip(C.ShipId);
        if (!Ship || Ship->OwnerEmpireId != C.EmpireId)
            return Fail(EPaxCampaignError::NotOwner, "Kein eigenes Geleitschiff gewaehlt.");
        if (Ship->Hull <= 0 || Ship->BattleId || Ship->TransitTicks || ShipInRefit(State, Ship->Id))
            return Fail(EPaxCampaignError::Busy, "Das Geleitschiff ist nicht einsatzbereit.");
        const auto* Design = FindDesign(Ship->DesignId, Ship->DesignRevision);
        const auto* Hull = Design ? FPaxCampaignCatalog::Hull(Design->HullId) : nullptr;
        if (!Hull || Hull->Role == "Zivil")
            return Fail(EPaxCampaignError::InvalidDesign, "Geleitschutz braucht ein Kriegsschiff.");
        if (Ship->SystemId != Port->SystemId)
        {
            const auto Move = CanMove(C.EmpireId, C.ShipId, Port->SystemId);
            if (!Move) { return Move; }
        }
        return {};
    }
    if (Choice == EPaxFreePortChoice::Blockade)
    {
        if (Port->State != EPaxFreePortState::Offered && Port->State != EPaxFreePortState::Contracted
            && Port->State != EPaxFreePortState::Contested)
            return Fail(EPaxCampaignError::Locked, "Dieser Hafen kann nicht gesperrt werden.");
        return {};
    }
    return Fail(EPaxCampaignError::InvalidTarget, "Unbekannte Freihafen-Entscheidung.");
}

FPaxCampaignResult FPaxCampaign::DoFreePort(const FPaxCampaignCommand& C)
{
    const auto Valid = CanFreePort(C);
    if (!Valid) { return Valid; }
    auto* Port = FindFreePort(State);
    const auto Choice = static_cast<EPaxFreePortChoice>(C.DefinitionId);

    if (Choice == EPaxFreePortChoice::Contract)
    {
        auto* Empire = Find(State.Empires, C.EmpireId);
        Empire->Stock.Influence -= FreePortContractInfluenceCost;
        Port->ContractLevel = std::min(3, Port->ContractLevel + 1);
        Port->TradeVolume = ClampVolume(std::max(10, Port->TradeVolume) + 10 + Port->ContractLevel * 5);
        Port->Reputation = ClampReputation(Port->Reputation + FreePortContractReputationGain);
        Port->State = EPaxFreePortState::Contracted;
        Port->OfferExpiresTick = 0;
        Port->ContractEndsTick = State.Tick + FreePortContractDurationTicks;
        Port->NextDeliveryTick = State.Tick + FreePortDeliveryPeriodTicks;
        Port->NextVolumeTick = State.Tick + FreePortVolumePeriodTicks;
        Port->NextRaidTick = State.Tick + FreePortRaidDelayTicks;
        Port->RaidDeadlineTick = 0;
        Port->EscortShipId = 0;
        Port->RaiderShipId = 0;
        Emit(EPaxCampaignEventKind::DiplomacyChanged, C.EmpireId, Port->SystemId, Port->SystemId, Port->PortPlanetId);
        return {EPaxCampaignError::None, {}, Port->SystemId};
    }

    if (Choice == EPaxFreePortChoice::Escort)
    {
        if (Port->EscortShipId == C.ShipId && FindShip(C.ShipId)->SystemId == Port->SystemId)
            return {EPaxCampaignError::None, {}, C.ShipId};
        if (FindShip(C.ShipId)->SystemId != Port->SystemId)
        {
            const auto Move = DoMove(C.EmpireId, C.ShipId, Port->SystemId);
            if (!Move) { return Move; }
        }
        Port->EscortShipId = C.ShipId;
        return {EPaxCampaignError::None, {}, C.ShipId};
    }

    auto* Empire = Find(State.Empires, C.EmpireId);
    Empire->Stock.Influence = std::min(MaxStock, Empire->Stock.Influence + FreePortBlockadeInfluenceGain);
    Port->State = EPaxFreePortState::Blockaded;
    Port->OfferExpiresTick = 0;
    Port->ContractEndsTick = 0;
    Port->NextDeliveryTick = 0;
    Port->NextVolumeTick = 0;
    Port->NextRaidTick = 0;
    Port->RaidDeadlineTick = 0;
    Port->TradeVolume = 0;
    Port->Reputation = ClampReputation(Port->Reputation - 20);
    Port->EscortShipId = 0;
    Emit(EPaxCampaignEventKind::DiplomacyChanged, C.EmpireId, Port->SystemId, Port->SystemId, Port->PortPlanetId);
    return {EPaxCampaignError::None, {}, Port->SystemId};
}

void FPaxCampaign::AdvanceFreePorts()
{
    if (State.Setup.FreePortVersion != 1) { return; }
    auto* Port = FindFreePort(State);
    if (!Port) { return; }

    if (Port->State == EPaxFreePortState::Hidden && State.Tick >= Port->ContactTick)
    {
        Port->State = EPaxFreePortState::Offered;
        Port->OfferExpiresTick = State.Tick + FreePortOfferDurationTicks;
        Emit(EPaxCampaignEventKind::DiplomacyChanged, 0, Port->SystemId, Port->SystemId, Port->PortPlanetId);
    }
    if (Port->State == EPaxFreePortState::Offered && Port->OfferExpiresTick
        && State.Tick >= Port->OfferExpiresTick)
    {
        Port->State = EPaxFreePortState::Closed;
        Port->OfferExpiresTick = 0;
    }
    if (Port->State == EPaxFreePortState::Contracted)
    {
        if (State.Tick >= Port->ContractEndsTick)
        {
            Port->State = EPaxFreePortState::Offered;
            Port->OfferExpiresTick = State.Tick + FreePortOfferDurationTicks;
            Port->ContractEndsTick = 0;
            Port->NextDeliveryTick = 0;
            Port->NextVolumeTick = 0;
            Port->NextRaidTick = 0;
            Port->RaidDeadlineTick = 0;
            Port->EscortShipId = 0;
            return;
        }
        if (Port->NextVolumeTick && State.Tick >= Port->NextVolumeTick)
        {
            Port->TradeVolume = ClampVolume(Port->TradeVolume + (Port->Reputation >= 0 ? 1 : -1));
            Port->NextVolumeTick += FreePortVolumePeriodTicks;
        }
        if (Port->NextDeliveryTick && State.Tick >= Port->NextDeliveryTick)
        {
            if (auto* Empire = Find(State.Empires, 0))
            {
                FPaxCampaignStock Delivery;
                Delivery.Energy = 12 + Port->TradeVolume / 5;
                Delivery.Alloys = 6 + Port->TradeVolume / 10;
                Delivery.Influence = 1 + std::max(0, Port->Reputation) / 25;
                Add(Empire->Stock, Delivery);
            }
            ++Port->Deliveries;
            Port->NextDeliveryTick += FreePortDeliveryPeriodTicks;
            Emit(EPaxCampaignEventKind::FreePortDelivery, 0, Port->SystemId, Port->SystemId, Port->PortPlanetId);
        }
        if (Port->NextRaidTick && State.Tick >= Port->NextRaidTick)
        {
            if (const auto* RaiderDesign = FindFreePortRaiderDesign(State))
            {
                AddShip(1, Port->SystemId, *RaiderDesign);
                Port->RaiderShipId = State.Ships.back().Id;
                Port->State = EPaxFreePortState::Contested;
                Port->RaidDeadlineTick = State.Tick + FreePortRaidDeadlineTicks;
                Port->NextRaidTick = 0;
                Emit(EPaxCampaignEventKind::FreePortRaid, 0, Port->SystemId, Port->SystemId, Port->PortPlanetId);
            }
            else
            {
                Port->NextRaidTick = State.Tick + FreePortRaidDelayTicks;
            }
        }
        return;
    }
    if (Port->State != EPaxFreePortState::Contested) { return; }

    const auto* Raider = FindShip(Port->RaiderShipId);
    const bool bRaiderAlive = Raider && Raider->Hull > 0 && Raider->SystemId == Port->SystemId;
    if (!bRaiderAlive && HasDefender(State, Port->SystemId))
    {
        Port->Reputation = ClampReputation(Port->Reputation + FreePortRaidReputationGain);
        Port->TradeVolume = ClampVolume(Port->TradeVolume + 10);
        ++Port->RaidsRepelled;
        Port->State = EPaxFreePortState::Contracted;
        Port->RaidDeadlineTick = 0;
        Port->NextRaidTick = 0;
        Port->ContractEndsTick = std::max(Port->ContractEndsTick, State.Tick + 900);
        Port->NextDeliveryTick = std::max(Port->NextDeliveryTick, State.Tick + 120);
        Port->NextVolumeTick = std::max(Port->NextVolumeTick, State.Tick + FreePortVolumePeriodTicks);
        Emit(EPaxCampaignEventKind::DiplomacyChanged, 0, Port->SystemId, Port->SystemId, Port->PortPlanetId);
    }
    else if (State.Tick >= Port->RaidDeadlineTick)
    {
        Port->Reputation = ClampReputation(Port->Reputation - FreePortRaidReputationLoss);
        Port->TradeVolume = 0;
        Port->State = EPaxFreePortState::Blockaded;
        Port->ContractEndsTick = 0;
        Port->NextDeliveryTick = 0;
        Port->NextVolumeTick = 0;
        Port->NextRaidTick = 0;
        Port->RaidDeadlineTick = 0;
        Port->EscortShipId = 0;
        Emit(EPaxCampaignEventKind::FreePortRaid, 0, Port->SystemId, Port->SystemId, Port->PortPlanetId);
    }
}

FPaxCampaignResult FPaxCampaign::ValidateFreePorts() const
{
    if (State.Setup.FreePortVersion == 0)
        return State.FreePorts.empty() ? FPaxCampaignResult{}
            : Fail(EPaxCampaignError::CorruptData, "Freihafen ohne Profil.");
    if (State.Setup.FreePortVersion != 1 || !State.bActive || State.FreePorts.size() != MaxFreePorts)
        return Fail(EPaxCampaignError::CorruptData, "Ungueltiges Freihafenprofil.");

    const auto& Port = State.FreePorts.front();
    const auto* System = FindSystem(Port.SystemId);
    const auto* Planet = FindPlanet(Port.PortPlanetId);
    if (!System || !Planet || Planet->SystemId != Port.SystemId
        || Port.SystemId <= 0 || Port.SystemId > State.Setup.SystemCount
        || Port.SystemId == Port.HomeSystemId || Port.HomeSystemId != 1
        || Port.ContactTick != FreePortContactTick
        || Port.State < EPaxFreePortState::Hidden || Port.State > EPaxFreePortState::Closed
        || Port.ContractLevel < 0 || Port.ContractLevel > 3
        || Port.TradeVolume < 0 || Port.TradeVolume > FreePortMaxTradeVolume
        || Port.Reputation < -FreePortMaxReputation || Port.Reputation > FreePortMaxReputation
        || Port.Deliveries < 0 || Port.RaidsRepelled < 0
        || Port.ContractEndsTick > State.Tick + FreePortContractDurationTicks + 1800
        || Port.OfferExpiresTick > State.Tick + FreePortOfferDurationTicks + 1800)
        return Fail(EPaxCampaignError::CorruptData, "Ungueltiger Freihafen.");

    if (Port.EscortShipId)
    {
        const auto* Ship = FindShip(Port.EscortShipId);
        if (!Ship || Ship->OwnerEmpireId != 0) return Fail(EPaxCampaignError::CorruptData, "Ungueltiges Freihafen-Geleitschiff.");
    }
    if (Port.RaiderShipId)
    {
        const auto* Ship = FindShip(Port.RaiderShipId);
        if (!Ship || Ship->OwnerEmpireId != 1) return Fail(EPaxCampaignError::CorruptData, "Ungueltiger Freihafen-Raeuber.");
    }
    if (Port.State == EPaxFreePortState::Contested && !Port.RaiderShipId)
        return Fail(EPaxCampaignError::CorruptData, "Freihafen-Gefecht ohne Raeuber.");
    return {};
}
