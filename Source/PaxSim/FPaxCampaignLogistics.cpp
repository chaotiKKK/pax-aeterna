#include "FPaxCampaignInternal.h"
#include <map>
#include <set>
using namespace PaxCampaignInternal;

int32_t FPaxCampaign::GetEmpireVisualStyle(int32_t EmpireId) const
{const auto* E=FindEmpire(EmpireId);return E?E->VisualStyle:0;}
std::string FPaxCampaign::GetEmpireRaceKey(int32_t EmpireId) const
{static const char* Keys[]={"terran","organisch","kristallin"};return FindEmpire(EmpireId)?Keys[std::clamp(GetEmpireVisualStyle(EmpireId),0,2)]:"";}
int32_t FPaxCampaign::GetDesignUsedSlots(const FPaxCampaignDesign& D) const
{int32_t Slots=0;for(int Id:D.ModuleIds)if(const auto* M=FPaxCampaignCatalog::Module(Id))Slots+=M->Slots;return Slots;}
int32_t FPaxCampaign::GetDesignMass(const FPaxCampaignDesign& D) const
{
    int64_t Mass=0;if(const auto* C=FPaxCampaignCatalog::Core(D.CoreId))Mass=C->Mass;
    for(int Id:D.ModuleIds)if(const auto* M=FPaxCampaignCatalog::Module(Id))Mass+=M->Mass;
    const int64_t Weight=std::max<int64_t>(0,100+GetEffectiveStat(D.OwnerEmpireId,"huelleGewicht",-1)-GetEffectiveStat(D.OwnerEmpireId,"baugewicht",-1));
    return static_cast<int32_t>(std::clamp<int64_t>((Mass*Weight+99)/100,0,1000000));
}
int32_t FPaxCampaign::GetDesignSpeedPermille(const FPaxCampaignDesign& D) const
{
    const auto* H=FPaxCampaignCatalog::Hull(D.HullId);if(!H)return 0;
    if(H->Id<3000)return 1000;
    const int64_t Capacity=std::max(1,H->Mass),Mass=GetDesignMass(D);
    const int64_t Weight=std::clamp(FPaxResearchCatalog::ModulePolicy().MassWeightPermille,0,999);
    const int64_t Speed=1000-std::min<int64_t>(1000,Mass*1000/Capacity)*Weight/1000;
    const auto* Race=FPaxResearchCatalog::RaceByKey(GetEmpireRaceKey(D.OwnerEmpireId));
    int64_t RacialDelta=0;if(Race)if(const auto* S=FPaxResearchCatalog::StatByKey("geschwindigkeit"))for(const auto& V:Race->Stats)if(V.StatId==S->Id)RacialDelta=V.Value;
    const auto* Canon=FPaxResearchCatalog::Hull(D.HullId);const int64_t BaseSpeed=Canon?std::max(1,Canon->Speed):4;
    int64_t Drive=0;const auto* SpeedStat=FPaxResearchCatalog::StatByKey("geschwindigkeit");
    for(int Id:D.ModuleIds)if(const auto* M=FPaxCampaignCatalog::Module(Id))if(M->Kind==EPaxCampaignModuleKind::Engine)for(const auto& V:M->Stats)if(SpeedStat&&V.StatId==SpeedStat->Id)Drive=std::max(Drive,V.Value);
    const auto* E=FindEmpire(D.OwnerEmpireId);const int64_t Trait=E?Modifier(E->Race,&FPaxCampaignTraitDefinition::SpeedPercent):0;
    return static_cast<int32_t>(std::clamp<int64_t>(Speed*std::max<int64_t>(1,BaseSpeed+RacialDelta+Drive)*(100+Trait)/400,100,6000));
}
int64_t FPaxCampaign::GetDesignUpkeepPerMinute(const FPaxCampaignDesign& D) const
{
    int64_t Price=0;if(const auto* H=FPaxCampaignCatalog::Hull(D.HullId))Price+=H->Cost.Alloys;
    if(const auto* C=FPaxCampaignCatalog::Core(D.CoreId))Price+=C->Cost.Alloys;
    for(int Id:D.ModuleIds)if(const auto* M=FPaxCampaignCatalog::Module(Id))Price+=M->Cost.Alloys;
    const int64_t Percent=100-std::clamp<int64_t>(GetEffectiveStat(D.OwnerEmpireId,"unterhaltReduktion",-1),0,100);
    return Price*FPaxResearchCatalog::ModulePolicy().UpkeepPermille*Percent/1000;
}
int32_t FPaxCampaign::GetStockCapacity(int32_t EmpireId) const
{return State.Setup.bExpandedCatalog?static_cast<int32_t>(std::clamp<int64_t>(10000+GetEffectiveStat(EmpireId,"lager"),10000,MaxStock)):MaxStock;}
int32_t FPaxCampaign::GetFleetCapacity(int32_t EmpireId) const
{return State.Setup.bExpandedCatalog?static_cast<int32_t>(std::clamp<int64_t>(64+16*GetEffectiveStat(EmpireId,"flottenkapazitaet"),64,4096)):4096;}
int32_t FPaxCampaign::GetCargoCapacity(int32_t ShipId) const
{
    const auto* S=FindShip(ShipId);if(!S)return 0;const auto* D=FindDesign(S->DesignId,S->DesignRevision);if(!D)return 0;
    const auto* H=FPaxCampaignCatalog::Hull(D->HullId);if(!H)return 0;
    const int64_t Base=std::max<int64_t>(20,H->Mass+GetEffectiveStat(S->OwnerEmpireId,"frachtraum",-1));
    return static_cast<int32_t>(std::clamp<int64_t>(Base*(100+GetEffectiveStat(S->OwnerEmpireId,"ladung",-1))/100,0,1000000));
}
int32_t FPaxCampaign::GetShipyardCapacity(int32_t EmpireId,int32_t PlanetId) const
{
    if(!HasShipyard(EmpireId,PlanetId))return 0;if(!State.Setup.bExpandedCatalog)return 1;
    const int64_t Docks=std::max<int64_t>(1,GetEffectiveStat(EmpireId,"dockplaetze",PlanetId));
    const int64_t Batch=std::max<int64_t>(1,GetEffectiveStat(EmpireId,"schiffeProWerftslot",PlanetId));
    return static_cast<int32_t>(std::clamp<int64_t>(Docks*Batch,1,32));
}
int32_t FPaxCampaign::GetShipyardMaxHullSlots(int32_t EmpireId,int32_t PlanetId) const
{
    if(!HasShipyard(EmpireId,PlanetId))return 0;
    if(!State.Setup.bExpandedCatalog)return 64;
    const int64_t Structural=GetEffectiveStat(EmpireId,"maxSlots",PlanetId);
    // System slots are compact construction systems; they expand the dock's structural capacity.
    // Superweapon slots belong to equipment and do not expand the dock.
    return static_cast<int32_t>(std::clamp<int64_t>(Structural+GetEffectiveStat(EmpireId,"systemSlots",-1),0,64));
}
int32_t FPaxCampaign::GetColonyClassRequirement(int32_t PlanetId) const
{
    const auto* P=FindPlanet(PlanetId);if(!P)return 99;
    const int Base=P->TypeId==1?1:(P->TypeId==0?3:4);
    return std::max(1,Base-P->Climate);
}
bool FPaxCampaign::IsShipSupplied(int32_t ShipId) const
{
    const auto* S=FindShip(ShipId);if(!S||S->Hull<=0||S->TransitTicks)return false;
    return IsSystemSupplied(S->OwnerEmpireId,S->SystemId);
}
bool FPaxCampaign::IsSystemSupplied(int32_t EmpireId,int32_t SystemId) const
{
    if(GetEffectiveStat(EmpireId,"autark",-1)||GetEffectiveStat(EmpireId,"materietransmitter",-1))return true;
    std::set<int32_t> Bases;
    int32_t Range=static_cast<int32_t>(GetEffectiveStat(EmpireId,"versorgungsreichweite",-1));
    for(const auto& P:State.Planets)if(P.OwnerEmpireId==EmpireId&&!P.bDestroyed)
    {
        Bases.insert(P.SystemId);Range=std::max(Range,static_cast<int32_t>(GetEffectiveStat(EmpireId,"versorgungsreichweite",P.Id)));
        if(GetEffectiveStat(EmpireId,"systemversorgung",P.Id)&&P.SystemId==SystemId)return true;
    }
    if(Bases.count(SystemId))return true;
    std::vector<int32_t> Frontier(Bases.begin(),Bases.end());std::map<int32_t,int32_t> Distance;
    for(int Id:Frontier)Distance[Id]=0;
    for(size_t I=0;I<Frontier.size();++I)
    {
        const int From=Frontier[I];if(Distance[From]>=Range)continue;
        for(int To:GetNeighborSystemIds(From))if(!Distance.count(To)){Distance[To]=Distance[From]+1;if(To==SystemId)return true;Frontier.push_back(To);}
    }
    for(const auto& Other:State.Ships)if(Other.OwnerEmpireId==EmpireId&&Other.Hull>0&&!Other.TransitTicks&&Other.SystemId==SystemId)
    {
        const auto* D=FindDesign(Other.DesignId,Other.DesignRevision);const auto* H=D?FPaxCampaignCatalog::Hull(D->HullId):nullptr;
        if(H&&(H->Key=="sh_tanker"||H->Key=="sh_versorger"||H->Role=="Support"))return true;
    }
    return false;
}
int32_t FPaxCampaign::GetTravelFuelCost(int32_t) const { return 0; }
