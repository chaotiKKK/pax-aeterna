#include "FPaxCampaignInternal.h"

#include <array>

using namespace PaxCampaignInternal;

namespace
{
uint8_t DiscoveryBit(int32_t EmpireId)
{
    return static_cast<uint8_t>(1u<<EmpireId);
}

template<class T>
auto FindSalvageSite(T& Sites,int32_t SystemId)
{
    const auto It=std::find_if(Sites.begin(),Sites.end(),[SystemId](const auto& Site){return Site.SystemId==SystemId;});
    return It!=Sites.end()?&*It:nullptr;
}

bool IsSalvageChoice(EPaxSalvageChoice Choice)
{
    return Choice==EPaxSalvageChoice::Materials || Choice==EPaxSalvageChoice::Research;
}
}

std::vector<FPaxCampaignSalvageSite> FPaxCampaign::GetInitialSalvageSites() const
{
    std::vector<FPaxCampaignSalvageSite> Sites;
    for(int32_t EmpireId : {0,1})
    {
        const int32_t Home=EmpireId==0?1:State.Setup.SystemCount;
        const auto Neighbors=GetNeighborSystemIds(Home);
        const auto Neutral=std::find_if(Neighbors.begin(),Neighbors.end(),[this](int32_t Id)
        {
            return Id!=1 && Id!=State.Setup.SystemCount;
        });
        // A home with only a rival route still gets an accessible first assignment.
        const int32_t SystemId=Neutral!=Neighbors.end()?*Neutral:Home;
        auto* Site=FindSalvageSite(Sites,SystemId);
        if(!Site)
        {
            Sites.push_back({});
            Site=&Sites.back();
            Site->SystemId=SystemId;
        }
        Site->DiscoveredEmpiresMask|=DiscoveryBit(EmpireId);
    }
    return Sites;
}

std::vector<FPaxCampaignSalvageSite> FPaxCampaign::GetVisibleSalvageSites(int32_t EmpireId) const
{
    std::vector<FPaxCampaignSalvageSite> Sites;
    if(!FindEmpire(EmpireId))return Sites;
    for(const auto& Site:State.SalvageSites)
        if(Site.DiscoveredEmpiresMask&DiscoveryBit(EmpireId))Sites.push_back(Site);
    return Sites;
}

void FPaxCampaign::ObserveSalvageSite(int32_t EmpireId,int32_t SystemId)
{
    if(auto* Site=FindSalvageSite(State.SalvageSites,SystemId))Site->DiscoveredEmpiresMask|=DiscoveryBit(EmpireId);
}

uint32_t FPaxCampaign::GetSalvageResearchTicksRemainingAt(int32_t EmpireId,uint64_t Tick) const
{
    std::array<uint64_t,MaxSalvageSites> Claims{};
    size_t Count=0;
    for(const auto& Site:State.SalvageSites)
        if(Site.ClaimedByEmpireId==EmpireId && Site.Choice==EPaxSalvageChoice::Research)
            Claims[Count++]=Site.ClaimedTick;
    std::sort(Claims.begin(),Claims.begin()+Count);
    uint64_t End=0;
    for(size_t Index=0;Index<Count;++Index)
        End=std::max(End,Claims[Index])+SalvageResearchDurationTicks;
    return Tick<End?static_cast<uint32_t>(End-Tick):0;
}

uint32_t FPaxCampaign::GetSalvageResearchTicksRemaining(int32_t EmpireId) const
{
    return GetSalvageResearchTicksRemainingAt(EmpireId,State.Tick);
}

FPaxCampaignResult FPaxCampaign::CanSalvage(const FPaxCampaignCommand& C) const
{
    const auto Active=ActiveEmpire(*this,C.EmpireId);
    if(!Active)return Active;
    const auto Choice=static_cast<EPaxSalvageChoice>(C.DefinitionId);
    if(State.Setup.SalvageVersion!=1 || !IsSalvageChoice(Choice))
        return Fail(EPaxCampaignError::InvalidTarget,"Ungueltiger Bergungsauftrag.");
    const auto* Site=FindSalvageSite(State.SalvageSites,C.DestinationSystemId);
    if(!Site || !(Site->DiscoveredEmpiresMask&DiscoveryBit(C.EmpireId)))
        return Fail(EPaxCampaignError::InvalidTarget,"Kein bekannter Bergungsfund in diesem System.");
    if(Site->ClaimedByEmpireId>=0)return Fail(EPaxCampaignError::Busy,"Dieser Fund wurde bereits geborgen.");

    const auto* Ship=FindShip(C.ShipId);
    if(!Ship || Ship->OwnerEmpireId!=C.EmpireId || Ship->Hull<=0)
        return Fail(EPaxCampaignError::NotOwner,"Bergung erfordert ein eigenes intaktes Schiff.");
    if(Ship->BattleId)return Fail(EPaxCampaignError::InCombat,"Bergung im Gefecht nicht moeglich.");
    const bool Refitting=std::any_of(State.Jobs.begin(),State.Jobs.end(),[&](const auto& Job)
    {
        return Job.Kind==EPaxCampaignJobKind::Refit && Job.ShipId==C.ShipId;
    });
    if(Ship->TransitTicks || Refitting)return Fail(EPaxCampaignError::Busy,"Das Schiff ist unterwegs oder im Umbau.");
    if(Ship->SystemId!=Site->SystemId)return Fail(EPaxCampaignError::InvalidTarget,"Das Schiff muss sich im Fundsystem befinden.");
    return {};
}

FPaxCampaignResult FPaxCampaign::DoSalvage(const FPaxCampaignCommand& C)
{
    const auto Valid=CanSalvage(C);
    if(!Valid)return Valid;
    auto* Site=FindSalvageSite(State.SalvageSites,C.DestinationSystemId);
    Site->ClaimedByEmpireId=C.EmpireId;
    Site->Choice=static_cast<EPaxSalvageChoice>(C.DefinitionId);
    Site->ClaimedTick=State.Tick;
    if(Site->Choice==EPaxSalvageChoice::Materials)
        Add(Find(State.Empires,C.EmpireId)->Stock,SalvageMaterialsReward);
    return {EPaxCampaignError::None,{},Site->SystemId};
}

FPaxCampaignResult FPaxCampaign::ValidateSalvage() const
{
    if(State.Setup.SalvageVersion==0 && State.SalvageSites.empty())return {};
    if(State.Setup.SalvageVersion!=1 || !State.bActive || State.Setup.ResearchPacingVersion!=1
        || State.SalvageSites.empty() || State.SalvageSites.size()>MaxSalvageSites)
        return Fail(EPaxCampaignError::CorruptData,"Ungueltiges Bergungsprofil.");

    const auto Initial=GetInitialSalvageSites();
    if(State.SalvageSites.size()!=Initial.size())
        return Fail(EPaxCampaignError::CorruptData,"Ungueltige Liste der Bergungsfunde.");
    for(size_t Index=0;Index<Initial.size();++Index)
    {
        const auto& Site=State.SalvageSites[Index];
        const auto& Briefing=Initial[Index];
        if(Site.SystemId!=Briefing.SystemId || Site.DiscoveredEmpiresMask>3
            || (Site.DiscoveredEmpiresMask&Briefing.DiscoveredEmpiresMask)!=Briefing.DiscoveredEmpiresMask
            || Site.ClaimedByEmpireId < -1 || Site.ClaimedByEmpireId>1 || Site.ClaimedTick>State.Tick)
            return Fail(EPaxCampaignError::CorruptData,"Ungueltiger Bergungsfund.");
        if(Site.ClaimedByEmpireId==-1)
        {
            if(Site.Choice!=EPaxSalvageChoice::None || Site.ClaimedTick!=0)
                return Fail(EPaxCampaignError::CorruptData,"Offener Bergungsfund enthaelt eine Verguetung.");
        }
        else if(!IsSalvageChoice(Site.Choice) || !(Site.DiscoveredEmpiresMask&DiscoveryBit(Site.ClaimedByEmpireId)))
            return Fail(EPaxCampaignError::CorruptData,"Ungueltige Bergungsverguetung.");
    }
    return {};
}

