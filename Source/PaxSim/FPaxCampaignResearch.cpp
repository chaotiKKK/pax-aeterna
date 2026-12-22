#include "FPaxCampaignInternal.h"
#include "FPaxResearchGoalPlanner.h"
#include <functional>
#include <map>
#include <set>
using namespace PaxCampaignInternal;

namespace
{
int64_t Value(const std::vector<FPaxResearchStatValue>& Stats,int32_t Id)
{for(const auto& V:Stats)if(V.StatId==Id)return V.Value;return 0;}
}
void FPaxCampaign::InvalidateDerivedStats()
{
    ++DerivedStatsEpoch;DerivedStatsCache.clear();
    if(!State.Setup.bExpandedCatalog)return;
    for(auto& S:State.Ships)if(const auto* D=FindDesign(S.DesignId,S.DesignRevision))
    {
        const int32_t Old=S.MaxHull,Next=GetDesignHull(*D);
        if(Next>0 && Old>0 && Old!=Next)S.Hull=static_cast<int32_t>(std::clamp<int64_t>(static_cast<int64_t>(S.Hull)*Next/Old,0,Next));
        if(Next>0)S.MaxHull=Next;
    }
    for(auto& P:State.Planets)if(P.OwnerEmpireId>=0&&!P.bDestroyed)
    {
        const int64_t Base=GetEffectiveStat(P.OwnerEmpireId,"truppen",P.Id)+GetEffectiveStat(P.OwnerEmpireId,"orbitalabwehr",P.Id)+GetEffectiveStat(P.OwnerEmpireId,"systemverteidigung",P.Id);
        const int64_t Hardness=GetEffectiveStat(P.OwnerEmpireId,"gebaeudeHaerte",P.Id)+GetEffectiveStat(P.OwnerEmpireId,"verteidigung",P.Id);
        const int32_t NewMaximum=static_cast<int32_t>(std::clamp<int64_t>(Base*(100+Hardness)/100,0,100000000));
        P.Defense=std::min(NewMaximum,P.Defense+std::max(0,NewMaximum-P.MaxDefense));P.MaxDefense=NewMaximum;
    }
}
const std::vector<FPaxResearchStatValue>& FPaxCampaign::CachedStats(int32_t EmpireId,int32_t PlanetId) const
{
    for(const auto& C:DerivedStatsCache)if(C.EmpireId==EmpireId && C.PlanetId==PlanetId && C.Epoch==DerivedStatsEpoch)return C.Values;
    FStatsCache C;C.EmpireId=EmpireId;C.PlanetId=PlanetId;C.Epoch=DerivedStatsEpoch;
    const auto* Empire=FindEmpire(EmpireId);if(!Empire || !State.Setup.bExpandedCatalog){DerivedStatsCache.push_back(C);return DerivedStatsCache.back().Values;}
    struct FChosen {int32_t Tier=0;int64_t Amount=0;};
    std::map<std::pair<int32_t,int32_t>,FChosen> PerLine;
    for(int32_t Id:Empire->CompletedTechIds)if(const auto* Tech=FPaxResearchCatalog::Tech(Id))
        for(const auto& Stat:Tech->Stats)
        {
            auto& Chosen=PerLine[{Stat.StatId,Tech->LineId}];const auto* Def=FPaxResearchCatalog::Stat(Stat.StatId);
            if(Def && Def->Kind==EPaxResearchStatKind::Flag) {Chosen.Amount=std::max(Chosen.Amount,Stat.Value);Chosen.Tier=std::max(Chosen.Tier,Tech->Tier);}
            else if(Tech->Tier>=Chosen.Tier){Chosen.Tier=Tech->Tier;Chosen.Amount=Stat.Value;}
        }
    std::map<int32_t,int64_t> Totals;std::set<int32_t> Seen;
    for(const auto& Pair:PerLine)
    {
        const int32_t Id=Pair.first.first;const auto* Def=FPaxResearchCatalog::Stat(Id);if(!Def)continue;
        if(Def->AcrossLines==EPaxResearchAggregation::Sum)Totals[Id]+=Pair.second.Amount;
        else if(!Seen.count(Id))Totals[Id]=Pair.second.Amount;
        else Totals[Id]=std::max(Totals[Id],Pair.second.Amount);
        Seen.insert(Id);
    }
    if(const auto* Race=FPaxResearchCatalog::RaceByKey(GetEmpireRaceKey(EmpireId)))for(const auto& V:Race->Stats)Totals[V.StatId]+=V.Value;
    const auto* SelectedPlanet=FindPlanet(PlanetId);std::set<std::pair<int32_t,int32_t>> SystemBuildings;
    for(const auto& P:State.Planets)if(P.OwnerEmpireId==EmpireId && !P.bDestroyed)
        for(const auto& B:P.Buildings)if(const auto* Def=FPaxResearchCatalog::Building(B.TypeId))
        {
            bool Include=!PlanetId;
            if(SelectedPlanet)Include=Def->Scope==EPaxResearchBuildingScope::System ? P.SystemId==SelectedPlanet->SystemId:P.Id==PlanetId;
            if(Def->Scope==EPaxResearchBuildingScope::System && !SystemBuildings.insert({P.SystemId,B.TypeId}).second)Include=false;
            if(Include)for(const auto& V:Def->Stats)Totals[V.StatId]+=V.Value*B.Level;
        }
    for(auto& V:Totals)
    {
        const auto* Def=FPaxResearchCatalog::Stat(V.first);
        if(Def->Kind==EPaxResearchStatKind::Flag)V.second=V.second>0 ? 1:0;
        else if(Def->Kind==EPaxResearchStatKind::Percent)V.second=std::clamp<int64_t>(V.second,-100,Def->bHasClampMaximum?Def->ClampMaximum:1000000);
        C.Values.push_back({V.first,V.second});
    }
    DerivedStatsCache.push_back(std::move(C));return DerivedStatsCache.back().Values;
}
std::vector<FPaxResearchStatValue> FPaxCampaign::GetEffectiveStats(int32_t EmpireId,int32_t PlanetId) const
{return CachedStats(EmpireId,PlanetId);}
int64_t FPaxCampaign::GetEffectiveStat(int32_t EmpireId,const std::string& Key,int32_t PlanetId) const
{const auto* Def=FPaxResearchCatalog::StatByKey(Key);return Def ? Value(CachedStats(EmpireId,PlanetId),Def->Id):0;}
int64_t FPaxCampaign::GetResearchRateFPPerMinute(int32_t EmpireId) const
{
    return GetBaseResearchRateFPPerMinute(EmpireId)
        + (GetSalvageResearchTicksRemaining(EmpireId)>0 ? SalvageResearchRateBonus:0);
}
int64_t FPaxCampaign::GetBaseResearchRateFPPerMinute(int32_t EmpireId) const
{
    const auto* Empire=FindEmpire(EmpireId);if(!Empire)return 0;
    if(!State.Setup.bExpandedCatalog)return 24000;
    const int64_t Base=GetEffectiveStat(EmpireId,"forschung");
    int64_t Rate=Base*(100+GetEffectiveStat(EmpireId,"forschungBonus")+Modifier(Empire->Race,&FPaxCampaignTraitDefinition::ResearchPercent)+(Empire->Stock.Influence>0?GetEffectiveStat(EmpireId,"forschungsetat"):0));
    // The goal rival studies at its difficulty tempo; the player empire and Free play keep 100 %.
    if(State.Setup.CampaignGoal!=0 && EmpireId!=State.PlayerEmpireId)
        Rate=Rate*AiGoalTempoPercentFor(GetAiDifficultyFor(EmpireId))/100;
    const int64_t Pace=State.Setup.ResearchPacingVersion==1 ? 4 : 1;
    return std::max<int64_t>(0,Rate)*Pace;
}
int64_t FPaxCampaign::GetResearchWork(int32_t EmpireId,int32_t TechId) const
{
    const auto* E=FindEmpire(EmpireId);if(!E)return 0;const auto* Tech=FPaxCampaignCatalog::Tech(TechId);if(!Tech)return 0;
    if(HasTech(EmpireId,TechId))return static_cast<int64_t>(GetResearchCostFP(EmpireId,TechId))*24000;
    if(!State.Setup.bExpandedCatalog)return E->ResearchTechId==TechId ? static_cast<int64_t>(E->ResearchProgress)*24000:0;
    for(const auto& P:E->ResearchProjects)if(P.TechId==TechId)return P.Work;return 0;
}
bool FPaxCampaign::IsResearchPaused(int32_t EmpireId) const
{const auto* E=FindEmpire(EmpireId);return E && E->bResearchPaused;}
int32_t FPaxCampaign::GetResearchCostFP(int32_t EmpireId,int32_t TechId) const
{
    const auto* T=FPaxCampaignCatalog::Tech(TechId);if(!T)return 0;
    if(!State.Setup.bExpandedCatalog)return T->ResearchCost;
    const int64_t P=100-std::clamp<int64_t>(GetEffectiveStat(EmpireId,"projektkostenReduktion"),0,95);
    return std::max(1,static_cast<int32_t>((T->ResearchCost*P+99)/100));
}
int64_t FPaxCampaign::GetResearchEtaTicks(int32_t EmpireId) const
{
    const auto* E=FindEmpire(EmpireId);if(!E || !E->ResearchTechId || E->bResearchPaused)return -1;
    return EstimateResearchTicks(EmpireId,E->ResearchTechId);
}
FPaxResearchGoalPlanView FPaxCampaign::PlanResearchGoal(int32_t EmpireId,int32_t TechId) const
{
    FPaxResearchGoalPlanView View;
    View.GoalTechId=TechId;
    const auto* E=FindEmpire(EmpireId);
    if(!E)
    {
        View.Blocker=EPaxResearchGoalBlocker::UnknownProject;
        return View;
    }
    FPaxResearchGoalPlannerInput Input;
    Input.GoalTechId=TechId;
    Input.CompletedTechIds=E->CompletedTechIds;
    Input.ActiveTechId=E->ResearchTechId;
    Input.bPaused=E->bResearchPaused;
    Input.bExpandedCatalog=State.Setup.bExpandedCatalog;
    Input.RaceKey=GetEmpireRaceKey(EmpireId);
    return FPaxResearchGoalPlanner::Build(FPaxResearchCatalog::Technologies(),Input);
}
std::vector<int32_t> FPaxCampaign::GetResearchGoalPath(int32_t EmpireId,int32_t TechId) const
{
    if(!FindEmpire(EmpireId) || !State.Setup.bExpandedCatalog || !FPaxResearchCatalog::Tech(TechId) || HasTech(EmpireId,TechId))return {};
    return PlanResearchGoal(EmpireId,TechId).Steps;
}
std::vector<FPaxResearchGoalPlan> FPaxCampaign::GetResearchGoalQueuePlan(int32_t EmpireId) const
{
    std::vector<FPaxResearchGoalPlan> Result;
    const auto* E=FindEmpire(EmpireId);
    if(!E || !State.Setup.bExpandedCatalog)return Result;
    std::vector<int32_t> Goals=E->ResearchGoalQueue;
    if(Goals.empty() && E->ResearchGoalTechId)Goals.push_back(E->ResearchGoalTechId);
    std::set<int32_t> Planned;
    const std::string Race=GetEmpireRaceKey(EmpireId);
    for(int32_t Goal:Goals)
    {
        FPaxResearchGoalPlan Entry;Entry.GoalTechId=Goal;
        FPaxResearchGoalPlannerInput Input;
        Input.GoalTechId=Goal;
        Input.CompletedTechIds=E->CompletedTechIds;
        Input.CompletedTechIds.insert(Input.CompletedTechIds.end(),Planned.begin(),Planned.end());
        Input.ActiveTechId=E->ResearchTechId;
        Input.bPaused=E->bResearchPaused;
        Input.bExpandedCatalog=State.Setup.bExpandedCatalog;
        Input.RaceKey=Race;
        const auto Plan=FPaxResearchGoalPlanner::Build(FPaxResearchCatalog::Technologies(),Input);
        if(Plan.Blocker==EPaxResearchGoalBlocker::None && !Plan.bGoalReached)Entry.Steps=Plan.Steps;
        for(int32_t Step:Entry.Steps)Planned.insert(Step);
        Result.push_back(std::move(Entry));
    }
    return Result;
}
FPaxCampaignResult FPaxCampaign::CanResearchGoal(int32_t EmpireId,int32_t TechId) const
{
    auto R=ActiveEmpire(*this,EmpireId);if(!R)return R;
    if(TechId==0)return {};
    if(!State.Setup.bExpandedCatalog)return Fail(EPaxCampaignError::Locked,"Forschungsziele benoetigen das erweiterte Regelprofil.");
    const auto* T=FPaxResearchCatalog::Tech(TechId);
    if(!T)return Fail(EPaxCampaignError::UnknownDefinition,"Technologie nicht gefunden.");
    if(!T->RaceKey.empty() && T->RaceKey!=GetEmpireRaceKey(EmpireId))return Fail(EPaxCampaignError::Locked,"Dieses Projekt gehoert zu einer anderen Bauweise.");
    if(HasTech(EmpireId,TechId))return Fail(EPaxCampaignError::Locked,"Bereits erforscht.");
    const auto Plan=PlanResearchGoal(EmpireId,TechId);
    if(Plan.Blocker!=EPaxResearchGoalBlocker::None)
        return Fail(EPaxCampaignError::Locked,"Das Forschungsziel ist mit den vorhandenen Voraussetzungen nicht erreichbar.");
    return {};
}
void FPaxCampaign::StartNextResearchGoalProject(int32_t EmpireId,bool bInterruptUnrelated)
{
    auto* E=Find(State.Empires,EmpireId);
    if(!E || !State.Setup.bExpandedCatalog || E->bResearchPaused)return;
    if(E->ResearchGoalQueue.empty() && E->ResearchGoalTechId)E->ResearchGoalQueue.push_back(E->ResearchGoalTechId);
    while(!E->ResearchGoalQueue.empty())
    {
        E->ResearchGoalTechId=E->ResearchGoalQueue.front();
        if(HasTech(EmpireId,E->ResearchGoalTechId))
        {
            E->ResearchGoalQueue.erase(E->ResearchGoalQueue.begin());
            continue;
        }
        const auto Path=GetResearchGoalPath(EmpireId,E->ResearchGoalTechId);
        if(Path.empty())
        {
            E->ResearchGoalQueue.erase(E->ResearchGoalQueue.begin());
            continue;
        }
        if(E->ResearchTechId)
        {
            if(std::find(Path.begin(),Path.end(),E->ResearchTechId)!=Path.end())return;
            if(!bInterruptUnrelated)return;
        }
        const int32_t Next=Path.front();
        if(!CanResearch(EmpireId,Next).Ok())
        {
            // No unrelated project blocks here, so the first step itself is locked.
            // Drop this goal instead of retrying the same failing path every tick.
            E->ResearchGoalQueue.erase(E->ResearchGoalQueue.begin());
            continue;
        }
        E->ResearchTechId=Next;E->ResearchProgress=static_cast<int32_t>(GetResearchWork(EmpireId,Next)/24000);E->bResearchPaused=false;
        return;
    }
    E->ResearchGoalTechId=0;
}
FPaxCampaignResult FPaxCampaign::DoResearchGoal(int32_t EmpireId,int32_t TechId)
{
    auto R=CanResearchGoal(EmpireId,TechId);if(!R)return R;
    auto* E=Find(State.Empires,EmpireId);
    if(TechId==0){E->ResearchGoalTechId=0;E->ResearchGoalQueue.clear();return {};}
    State.Setup.ResearchGoalVersion=2;
    E->ResearchGoalQueue.clear();
    E->ResearchGoalQueue.push_back(TechId);
    E->ResearchGoalTechId=TechId;
    // Choosing a goal explicitly starts work on the path, even when an unrelated
    // project was paused or running before.
    E->bResearchPaused=false;
    StartNextResearchGoalProject(EmpireId,true);
    if(E->ResearchGoalTechId!=TechId)
    {
        E->ResearchGoalTechId=0;E->ResearchGoalQueue.clear();
        return Fail(EPaxCampaignError::Locked,"Das Forschungsziel ist mit den vorhandenen Voraussetzungen nicht erreichbar.");
    }
    return {EPaxCampaignError::None,{},TechId};
}
int64_t FPaxCampaign::EstimateResearchTicks(int32_t EmpireId,int32_t TechId) const
{
    if(!FPaxCampaignCatalog::Tech(TechId))return -1;
    // 10 Hz: a per-minute rate is converted to 1/600 of a minute per tick
    // (2/5 of the legacy 4 Hz work amount), preserving simulated-time pace.
    const auto WorkPerTick=[](int64_t PerMinute){return PerMinute*2/5;};
    const int64_t Base=WorkPerTick(GetBaseResearchRateFPPerMinute(EmpireId));
    const int64_t BoostTicks=GetSalvageResearchTicksRemaining(EmpireId);
    const int64_t BoostedRate=WorkPerTick(GetBaseResearchRateFPPerMinute(EmpireId)+SalvageResearchRateBonus);
    const int64_t Remaining=static_cast<int64_t>(GetResearchCostFP(EmpireId,TechId))*24000-GetResearchWork(EmpireId,TechId);
    if(BoostTicks>0 && Remaining<=BoostTicks*BoostedRate)
        return std::max<int64_t>(0,(Remaining+BoostedRate-1)/std::max<int64_t>(1,BoostedRate));
    if(Base<=0)return -1;
    return BoostTicks+std::max<int64_t>(0,(Remaining-BoostTicks*BoostedRate+Base-1)/Base);
}
FPaxCampaignResult FPaxCampaign::CanResearchControl(const FPaxCampaignCommand& C) const
{
    auto R=ActiveEmpire(*this,C.EmpireId);if(!R)return R;
    const auto* E=FindEmpire(C.EmpireId);
    if(C.X==3)return CanResearchGoal(C.EmpireId,C.DefinitionId);
    if(C.X==4)return {};
    int32_t QueueCount=static_cast<int32_t>(E->ResearchGoalQueue.size());
    if(E->ResearchGoalQueue.empty() && E->ResearchGoalTechId)QueueCount=1;
    if(C.X==5)
    {
        if(!State.Setup.bExpandedCatalog)return Fail(EPaxCampaignError::Locked,"Forschungsziele benoetigen das erweiterte Regelprofil.");
        if(C.DefinitionId==0)return Fail(EPaxCampaignError::UnknownDefinition,"Technologie nicht gefunden.");
        auto Goal=CanResearchGoal(C.EmpireId,C.DefinitionId);if(!Goal)return Goal;
        if(QueueCount>=MaxResearchGoalQueue)return Fail(EPaxCampaignError::LimitExceeded,"Zu viele Forschungsziele in der Warteschlange.");
        if(E->ResearchGoalTechId==C.DefinitionId || Contains(E->ResearchGoalQueue,C.DefinitionId))return Fail(EPaxCampaignError::Busy,"Dieses Ziel steht bereits in der Warteschlange.");
        return {};
    }
    if(C.X==6)
    {
        if(!Contains(E->ResearchGoalQueue,C.DefinitionId))return Fail(EPaxCampaignError::InvalidTarget,"Forschungsziel nicht in der Warteschlange.");
        return {};
    }
    if(C.X==7)
    {
        const auto It=std::find(E->ResearchGoalQueue.begin(),E->ResearchGoalQueue.end(),C.DefinitionId);
        if(It==E->ResearchGoalQueue.end())return Fail(EPaxCampaignError::InvalidTarget,"Forschungsziel nicht in der Warteschlange.");
        const int32_t Index=static_cast<int32_t>(It-E->ResearchGoalQueue.begin());
        const int32_t Next=Index+C.Y;
        if((C.Y!=-1 && C.Y!=1) || Next<0 || Next>=static_cast<int32_t>(E->ResearchGoalQueue.size()))
            return Fail(EPaxCampaignError::Busy,"Das Ziel kann nicht weiter verschoben werden.");
        return {};
    }
    if(!State.Setup.bExpandedCatalog || !E->ResearchTechId || C.X<0 || C.X>2)return Fail(EPaxCampaignError::InvalidTarget,"Kein steuerbares Forschungsprojekt.");
    if((C.X==0 && E->bResearchPaused)||(C.X==1 && !E->bResearchPaused))return Fail(EPaxCampaignError::Busy,"Forschungszustand ist bereits gesetzt.");
    return {};
}
FPaxCampaignResult FPaxCampaign::DoResearchControl(const FPaxCampaignCommand& C)
{
    auto R=CanResearchControl(C);if(!R)return R;
    if(C.X==3)return DoResearchGoal(C.EmpireId,C.DefinitionId);
    auto* E=Find(State.Empires,C.EmpireId);
    if(C.X==4)
    {
        if(E->ResearchGoalQueue.empty()){E->ResearchGoalTechId=0;return {};}
        if(C.DefinitionId==0){E->ResearchGoalQueue.clear();E->ResearchGoalTechId=0;return {};}
        auto It=std::find(E->ResearchGoalQueue.begin(),E->ResearchGoalQueue.end(),C.DefinitionId);
        if(It==E->ResearchGoalQueue.end())return {};
        const bool bWasHead=It==E->ResearchGoalQueue.begin();
        E->ResearchGoalQueue.erase(It);
        if(E->ResearchGoalQueue.empty()){E->ResearchGoalTechId=0;return {};}
        E->ResearchGoalTechId=E->ResearchGoalQueue.front();
        if(bWasHead)StartNextResearchGoalProject(C.EmpireId,true);
        return {};
    }
    if(C.X==5)
    {
        State.Setup.ResearchGoalVersion=2;
        if(E->ResearchGoalQueue.empty() && E->ResearchGoalTechId)E->ResearchGoalQueue.push_back(E->ResearchGoalTechId);
        const bool bWasEmpty=E->ResearchGoalQueue.empty();
        E->ResearchGoalQueue.push_back(C.DefinitionId);
        E->ResearchGoalTechId=E->ResearchGoalQueue.front();
        if(bWasEmpty)
        {
            E->bResearchPaused=false;
            StartNextResearchGoalProject(C.EmpireId,true);
            if(E->ResearchGoalTechId!=C.DefinitionId)
            {
                E->ResearchGoalQueue.clear();E->ResearchGoalTechId=0;
                return Fail(EPaxCampaignError::Locked,"Das Forschungsziel ist mit den vorhandenen Voraussetzungen nicht erreichbar.");
            }
        }
        return {EPaxCampaignError::None,{},C.DefinitionId};
    }
    if(C.X==6)
    {
        auto It=std::find(E->ResearchGoalQueue.begin(),E->ResearchGoalQueue.end(),C.DefinitionId);
        if(It==E->ResearchGoalQueue.end())return {};
        const bool bWasHead=It==E->ResearchGoalQueue.begin();
        E->ResearchGoalQueue.erase(It);
        if(E->ResearchGoalQueue.empty()){E->ResearchGoalTechId=0;return {};}
        E->ResearchGoalTechId=E->ResearchGoalQueue.front();
        if(bWasHead)StartNextResearchGoalProject(C.EmpireId,true);
        return {};
    }
    if(C.X==7)
    {
        State.Setup.ResearchGoalVersion=2;
        auto It=std::find(E->ResearchGoalQueue.begin(),E->ResearchGoalQueue.end(),C.DefinitionId);
        if(It==E->ResearchGoalQueue.end())return {};
        const int32_t Index=static_cast<int32_t>(It-E->ResearchGoalQueue.begin());
        std::swap(E->ResearchGoalQueue[Index],E->ResearchGoalQueue[Index+C.Y]);
        E->ResearchGoalTechId=E->ResearchGoalQueue.front();
        if(Index==0 || Index+C.Y==0)StartNextResearchGoalProject(C.EmpireId,true);
        return {};
    }
    if(C.X==2){E->ResearchTechId=E->ResearchProgress=0;E->ResearchGoalTechId=0;E->ResearchGoalQueue.clear();E->bResearchPaused=false;}
    else
    {
        E->bResearchPaused=C.X==0;
        if(C.X==1 && E->ResearchGoalTechId)StartNextResearchGoalProject(C.EmpireId,true);
    }
    return {};
}
void FPaxCampaign::AdvanceExpandedResearch()
{
    for(auto& E:State.Empires)
    {
        // Resume an unfinished goal path after load or after another action cleared only the active project.
        if((E.ResearchGoalTechId || !E.ResearchGoalQueue.empty()) && !E.ResearchTechId)StartNextResearchGoalProject(E.Id,false);
        if(!E.ResearchTechId || E.bResearchPaused)continue;const auto* T=FPaxResearchCatalog::Tech(E.ResearchTechId);if(!T)continue;
        auto It=std::find_if(E.ResearchProjects.begin(),E.ResearchProjects.end(),[&](const auto& P){return P.TechId==T->Id;});
        if(It==E.ResearchProjects.end()){E.ResearchProjects.push_back({T->Id,0});It=E.ResearchProjects.end()-1;}
        const int64_t Cost=static_cast<int64_t>(GetResearchCostFP(E.Id,T->Id))*24000;
        // The rate before this tick advances covers the entire tick, including the last boosted interval.
        const int64_t Rate=(GetBaseResearchRateFPPerMinute(E.Id)
            + (GetSalvageResearchTicksRemainingAt(E.Id,State.Tick-1)>0 ? SalvageResearchRateBonus:0))*2/5;
        It->Work=std::min(Cost,It->Work+Rate);E.ResearchProgress=static_cast<int32_t>(It->Work/24000);
        if(It->Work>=Cost)
        {
            const int32_t TechId=T->Id;E.CompletedTechIds.push_back(TechId);E.ResearchProjects.erase(It);
            E.ResearchTechId=E.ResearchProgress=0;E.bResearchPaused=false;
            // Advance or clear the goal queue before the event is emitted so listeners
            // see the next step already running and never stall on the old goal.
            if(E.ResearchGoalTechId || !E.ResearchGoalQueue.empty())
            {
                if(E.ResearchGoalQueue.empty() && E.ResearchGoalTechId)E.ResearchGoalQueue.push_back(E.ResearchGoalTechId);
                E.ResearchGoalQueue.erase(std::remove_if(E.ResearchGoalQueue.begin(),E.ResearchGoalQueue.end(),
                    [&](int32_t Goal){return HasTech(E.Id,Goal);}),E.ResearchGoalQueue.end());
                E.ResearchGoalTechId=E.ResearchGoalQueue.empty()?0:E.ResearchGoalQueue.front();
                if(E.ResearchGoalTechId)StartNextResearchGoalProject(E.Id,false);
            }
            InvalidateDerivedStats();Emit(EPaxCampaignEventKind::ResearchCompleted,E.Id,TechId);
        }
    }
}
int32_t FPaxCampaign::GetDesignModuleSlots(const FPaxCampaignDesign& Design) const
{
    const auto* H=GetHullDefinition(Design.HullId);if(!H)return 0;
    return std::min(64,H->ModuleSlots+(H->Id>=3000 ? static_cast<int32_t>(GetEffectiveStat(Design.OwnerEmpireId,"systemSlots",-1)+(H->Tier>=9?GetEffectiveStat(Design.OwnerEmpireId,"superwaffenSlots",-1):0)):0));
}
int32_t FPaxCampaign::GetDesignHull(const FPaxCampaignDesign& Design) const
{
    const auto* H=GetHullDefinition(Design.HullId);const auto* E=FindEmpire(Design.OwnerEmpireId);if(!H||!E)return 0;
    const int64_t Bonus=Modifier(E->Race,&FPaxCampaignTraitDefinition::HullPercent)+(H->Id>=3000?GetEffectiveStat(E->Id,"huelleBonus",-1):0);
    return static_cast<int32_t>(std::clamp<int64_t>(static_cast<int64_t>(H->Hull)*(100+Bonus)/100,1,MaxStock));
}
int32_t FPaxCampaign::GetDesignShield(const FPaxCampaignDesign& Design) const
{
    const auto* Hull=GetHullDefinition(Design.HullId);
    int64_t Total=Hull?Hull->Shield:0;const auto* Stat=FPaxResearchCatalog::StatByKey("schildStaerke");
    for(int32_t Id:Design.ModuleIds)if(const auto* M=GetModuleDefinition(Id))
        if(M->Kind==EPaxCampaignModuleKind::Shield)Total+=Id==4?80:(Stat?Value(M->Stats,Stat->Id):0);
    if(Design.HullId>=3000)Total=Total*(100+GetEffectiveStat(Design.OwnerEmpireId,"schildBonus",-1))/100;
    return static_cast<int32_t>(std::clamp<int64_t>(Total,0,MaxStock));
}
int32_t FPaxCampaign::GetDesignPowerOutput(const FPaxCampaignDesign& Design) const
{
    const auto* C=FPaxCampaignCatalog::Core(Design.CoreId);if(!C)return 0;
    return static_cast<int32_t>(std::clamp<int64_t>(static_cast<int64_t>(C->PowerOutput)*(100+(Design.HullId>=3000?GetEffectiveStat(Design.OwnerEmpireId,"spitzenlast",-1):0))/100,1,1000000));
}
