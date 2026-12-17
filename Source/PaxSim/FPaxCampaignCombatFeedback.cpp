#include "FPaxCampaign.h"
#include "FPaxCampaignInternal.h"
#include <limits>
#include <map>
#include <set>

using namespace PaxCampaignInternal;
namespace
{
FPaxCampaignBattleSideReport& Side(FPaxCampaignBattleReport& Report,int32_t Empire)
{
    for(auto& Value:Report.Sides)if(Value.EmpireId==Empire)return Value;
    Report.Sides.push_back({});Report.Sides.back().EmpireId=Empire;return Report.Sides.back();
}
void Add(uint64_t& Value,uint64_t Amount,FPaxCampaignBattleReport& Report)
{
    if(Amount>std::numeric_limits<uint64_t>::max()-Value){Value=std::numeric_limits<uint64_t>::max();Report.bStatisticsTruncated=true;}
    else Value+=Amount;
}
size_t Details(const std::vector<FPaxCampaignBattleReport>& Reports)
{size_t Count=0;for(const auto& R:Reports)Count+=R.Participants.size();return Count;}
}

const std::vector<FPaxCampaignShotRecord>& FPaxCampaign::GetCombatShotJournal() const
{
    return State.CombatShotJournal;
}
uint64_t FPaxCampaign::GetLastCombatShotSequence() const
{
    return State.NextCombatShotSequence-1;
}
const FPaxCampaignBattleReport* FPaxCampaign::GetBattleReport(int32_t BattleId) const
{
    for(const auto& Report:State.BattleReports)if(Report.BattleId==BattleId)return &Report;
    return nullptr;
}
const std::vector<FPaxCampaignBattleReport>& FPaxCampaign::GetBattleReports() const
{
    return State.BattleReports;
}
FPaxCampaignCombatTelemetry FPaxCampaign::GetCombatTelemetry(const FPaxCampaignBattleReport& Report,int32_t EmpireId) const
{
    FPaxCampaignCombatTelemetry Result;
    int64_t MoraleStart=0,MoraleEnd=0,CrewStart=0,CrewEnd=0,AmmoStart=0,AmmoEnd=0;
    const auto AddSaturated=[](uint64_t& Value,uint64_t Amount)
    {
        if(Amount>std::numeric_limits<uint64_t>::max()-Value)Value=std::numeric_limits<uint64_t>::max();
        else Value+=Amount;
    };
    for(const auto& P:Report.Participants)
    {
        if(EmpireId>=0&&P.OwnerEmpireId!=EmpireId)continue;
        ++Result.Ships;
        MoraleStart+=P.MoraleAtStart;MoraleEnd+=P.MoraleAtEnd;
        CrewStart+=P.CrewAtStart;CrewEnd+=P.CrewAtEnd;
        AmmoStart+=P.AmmoAtStart;AmmoEnd+=P.AmmoAtEnd;
        Result.MaxShieldAdaptationPercent=std::max(Result.MaxShieldAdaptationPercent,P.ShieldAdaptationAtEnd);
        if(P.ShieldAdaptationAtEnd>0)++Result.ShieldAdaptedShips;
        if(P.ShieldOfflineEvents){++Result.ShieldOfflineShips;AddSaturated(Result.ShieldOfflineEvents,P.ShieldOfflineEvents);}
        if(P.DotDamageTaken){++Result.DotShips;AddSaturated(Result.DotDamage,P.DotDamageTaken);}
        if(P.AmmoAtEnd==0)++Result.EmptyAmmoShips;
    }
    if(Result.Ships>0)
    {
        const auto Average=[&](int64_t Sum){return static_cast<int32_t>((Sum+Result.Ships/2)/Result.Ships);};
        Result.MoraleAtStart=Average(MoraleStart);Result.MoraleAtEnd=Average(MoraleEnd);
        Result.CrewAtStart=Average(CrewStart);Result.CrewAtEnd=Average(CrewEnd);
        Result.AmmoAtStart=Average(AmmoStart);Result.AmmoAtEnd=Average(AmmoEnd);
    }
    return Result;
}
FPaxCampaignWeaponProfile FPaxCampaign::GetDesignWeaponProfile(const FPaxCampaignDesign& Design) const
{
    FPaxCampaignWeaponProfile Result;
    for(size_t Slot=0;Slot<Design.ModuleIds.size();++Slot)
    {
        const auto* M=GetModuleDefinition(Design.ModuleIds[Slot]);
        if(!M||M->Kind!=EPaxCampaignModuleKind::Weapon||M->Damage<=0||M->Family=="bombardement")continue;
        const int Salvos=std::clamp(M->Salvos,1,16);
        Result.Weapons.push_back({M->Id,static_cast<int32_t>(Slot),M->Family,M->Damage,Salvos,M->Range,M->CooldownTicks});
        ++Result.WeaponCount;Result.BaseSalvoCount+=Salvos;
        Result.NominalSharedCooldownTicks=std::max(Result.NominalSharedCooldownTicks,M->CooldownTicks);
        Result.MinimumRange=Result.WeaponCount==1?M->Range:std::min(Result.MinimumRange,M->Range);
        Result.MaximumRange=std::max(Result.MaximumRange,M->Range);
    }
    return Result;
}
FPaxCampaignBattleReport* FPaxCampaign::MutableCombatFeedback(int32_t BattleId)
{
    for(auto& R:State.ActiveBattleReports)if(R.BattleId==BattleId)return &R;
    return nullptr;
}
void FPaxCampaign::StartCombatFeedback(const FPaxCampaignBattle& Battle)
{
    if(State.Setup.CombatFeedbackVersion!=1||MutableCombatFeedback(Battle.Id))return;
    FPaxCampaignBattleReport R;R.BattleId=Battle.Id;R.SystemId=Battle.SystemId;R.StartedTick=Battle.StartedTick;
    State.ActiveBattleReports.push_back(std::move(R));
}
void FPaxCampaign::RecordCombatParticipant(const FPaxCampaignBattle& Battle,const FPaxCampaignShip& Ship)
{
    if(State.Setup.CombatFeedbackVersion!=1)return;
    StartCombatFeedback(Battle);auto* R=MutableCombatFeedback(Battle.Id);if(!R)return;
    for(const auto& P:R->Participants)if(P.ShipId==Ship.Id)return;
    auto& Totals=Side(*R,Ship.OwnerEmpireId);++Totals.JoinedShips;++Totals.SurvivingShips;
    while(!State.BattleReports.empty()&&Details(State.ActiveBattleReports)+Details(State.BattleReports)>=MaxBattleReportParticipants)
        State.BattleReports.erase(State.BattleReports.begin());
    if(Details(State.ActiveBattleReports)+Details(State.BattleReports)>=MaxBattleReportParticipants){R->bParticipantsTruncated=true;return;}
    const auto* D=FindDesign(Ship.DesignId,Ship.DesignRevision);
    FPaxCampaignBattleParticipantReport Participant;
    Participant.ShipId=Ship.Id;Participant.OwnerEmpireId=Ship.OwnerEmpireId;
    Participant.DesignId=Ship.DesignId;Participant.DesignRevision=Ship.DesignRevision;
    Participant.HullId=D?D->HullId:0;Participant.HullAtStart=Ship.Hull;Participant.ShieldAtStart=Ship.Shield;
    Participant.HullAtEnd=Ship.Hull;Participant.ShieldAtEnd=Ship.Shield;
    Participant.MoraleAtStart=Participant.MoraleAtEnd=Ship.Morale;
    Participant.CrewAtStart=Participant.CrewAtEnd=Ship.Crew;
    Participant.AmmoAtStart=Participant.AmmoAtEnd=Ship.Ammo;
    Participant.ShieldAdaptationAtStart=Participant.ShieldAdaptationAtEnd=Ship.ShieldAdaptationPercent;
    R->Participants.push_back(std::move(Participant));
}
void FPaxCampaign::RecordCombatShot(FPaxCampaignShotRecord Shot)
{
    if(State.Setup.CombatFeedbackVersion!=1)return;
    auto* R=MutableCombatFeedback(Shot.BattleId);if(!R)return;
    auto& Totals=Side(*R,Shot.SourceEmpireId);Add(Totals.Shots,1,*R);
    if(Shot.bIntercepted)Add(Totals.Intercepted,1,*R);else if(Shot.bHit)Add(Totals.Hits,1,*R);else Add(Totals.Misses,1,*R);
    if(Shot.bCritical)Add(Totals.CriticalHits,1,*R);
    Add(Totals.ShieldDamage,static_cast<uint64_t>(std::max(0,Shot.ShieldDamage)),*R);
    Add(Totals.HullDamage,static_cast<uint64_t>(std::max(0,Shot.HullDamage)),*R);
    // Per-ship readability uses the same authoritative shot records as the
    // side totals. A shot belongs to exactly one source and one target.
    for(auto& Participant:R->Participants)
    {
        if(Participant.ShipId==Shot.SourceShipId)
        {
            Add(Participant.Shots,1,*R);
            if(Shot.bIntercepted)Add(Participant.Intercepted,1,*R);
            else if(Shot.bHit)Add(Participant.Hits,1,*R);
            else Add(Participant.Misses,1,*R);
            if(Shot.bCritical)Add(Participant.CriticalHits,1,*R);
            Add(Participant.ShieldDamageDealt,static_cast<uint64_t>(std::max(0,Shot.ShieldDamage)),*R);
            Add(Participant.HullDamageDealt,static_cast<uint64_t>(std::max(0,Shot.HullDamage)),*R);
        }
        if(Participant.ShipId==Shot.TargetShipId)
            Add(Participant.DamageTaken,static_cast<uint64_t>(std::max(0,Shot.ShieldDamage)+std::max(0,Shot.HullDamage)),*R);
    }
    if(State.NextCombatShotSequence==std::numeric_limits<uint64_t>::max()){R->bStatisticsTruncated=true;return;}
    Shot.Sequence=State.NextCombatShotSequence++;Shot.FireTick=State.Tick;
    if(State.CombatShotJournal.size()<MaxCombatShotRecords)State.CombatShotJournal.push_back(Shot);
    else State.CombatShotJournal[State.CombatShotWriteIndex]=Shot;
    State.CombatShotWriteIndex=(State.CombatShotWriteIndex+1)%MaxCombatShotRecords;
}
void FPaxCampaign::RecordCombatKill(int32_t BattleId,int32_t SourceShipId,int32_t TargetShipId)
{
    (void)TargetShipId;
    if(State.Setup.CombatFeedbackVersion!=1)return;
    auto* R=MutableCombatFeedback(BattleId);if(!R)return;
    for(auto& Participant:R->Participants)
        if(Participant.ShipId==SourceShipId){++Participant.Kills;return;}
}
void FPaxCampaign::RecordCombatDeparture(const FPaxCampaignShip& Ship,EPaxCampaignBattleEndReason Reason)
{
    if(State.Setup.CombatFeedbackVersion!=1)return;
    auto* R=MutableCombatFeedback(Ship.BattleId);if(!R)return;
    auto P=std::find_if(R->Participants.begin(),R->Participants.end(),[&](const auto& V){return V.ShipId==Ship.Id;});
    if(P!=R->Participants.end()&&(P->bDestroyed||P->bRetreated||P->bCaptured))return;
    auto& Totals=Side(*R,P!=R->Participants.end()?P->OwnerEmpireId:Ship.OwnerEmpireId);
    if(Reason==EPaxCampaignBattleEndReason::Destruction){++Totals.DestroyedShips;Totals.SurvivingShips=std::max(0,Totals.SurvivingShips-1);}
    else if(Reason==EPaxCampaignBattleEndReason::Capture){++Totals.CapturedShips;Totals.SurvivingShips=std::max(0,Totals.SurvivingShips-1);}
    else if(Reason==EPaxCampaignBattleEndReason::Retreat)++Totals.RetreatedShips;
    if(P!=R->Participants.end())
    {
        P->HullAtEnd=Reason==EPaxCampaignBattleEndReason::Destruction?0:Ship.Hull;P->ShieldAtEnd=Ship.Shield;
        P->bDestroyed=Reason==EPaxCampaignBattleEndReason::Destruction;P->bRetreated=Reason==EPaxCampaignBattleEndReason::Retreat;P->bCaptured=Reason==EPaxCampaignBattleEndReason::Capture;
        P->MoraleAtEnd=Ship.Morale;P->CrewAtEnd=Ship.Crew;P->AmmoAtEnd=Ship.Ammo;
        P->ShieldAdaptationAtEnd=Ship.ShieldAdaptationPercent;
    }
    R->EndReason=Reason; // Last actual departure is the candidate completion reason until finalized.
}
void FPaxCampaign::RecordUnattributedCombatDamage(const FPaxCampaignShip& Ship,int32_t Damage)
{
    if(State.Setup.CombatFeedbackVersion!=1||Damage<=0)return;
    if(auto* R=MutableCombatFeedback(Ship.BattleId))Add(Side(*R,Ship.OwnerEmpireId).UnattributedDamageTaken,static_cast<uint64_t>(Damage),*R);
}
void FPaxCampaign::RecordCombatShieldOffline(int32_t BattleId,int32_t ShipId)
{
    if(State.Setup.CombatFeedbackVersion!=1)return;
    auto* R=MutableCombatFeedback(BattleId);if(!R)return;
    for(auto& P:R->Participants)if(P.ShipId==ShipId){Add(P.ShieldOfflineEvents,1,*R);return;}
}
void FPaxCampaign::RecordCombatDotDamage(const FPaxCampaignShip& Ship,int32_t Damage)
{
    if(State.Setup.CombatFeedbackVersion!=1||Damage<=0)return;
    auto* R=MutableCombatFeedback(Ship.BattleId);if(!R)return;
    for(auto& P:R->Participants)if(P.ShipId==Ship.Id){Add(P.DotDamageTaken,static_cast<uint64_t>(Damage),*R);return;}
}
void FPaxCampaign::FinishCombatFeedback(const FPaxCampaignBattle& Battle,EPaxCampaignBattleEndReason Reason)
{
    if(State.Setup.CombatFeedbackVersion!=1)return;
    auto It=std::find_if(State.ActiveBattleReports.begin(),State.ActiveBattleReports.end(),[&](const auto& R){return R.BattleId==Battle.Id;});
    if(It==State.ActiveBattleReports.end())return;
    for(auto& P:It->Participants)if(!P.bDestroyed&&!P.bRetreated&&!P.bCaptured)
    {
        const auto* S=FindShip(P.ShipId);if(!S)continue;
        P.HullAtEnd=S->Hull;P.ShieldAtEnd=S->Shield;
        P.MoraleAtEnd=S->Morale;P.CrewAtEnd=S->Crew;P.AmmoAtEnd=S->Ammo;P.ShieldAdaptationAtEnd=S->ShieldAdaptationPercent;
        auto& Totals=Side(*It,P.OwnerEmpireId);
        if(S->Hull<=0){P.bDestroyed=true;++Totals.DestroyedShips;Totals.SurvivingShips=std::max(0,Totals.SurvivingShips-1);}
        else if(S->OwnerEmpireId!=P.OwnerEmpireId){P.bCaptured=true;++Totals.CapturedShips;Totals.SurvivingShips=std::max(0,Totals.SurvivingShips-1);}
        else if(S->BattleId!=Battle.Id){P.bRetreated=true;++Totals.RetreatedShips;}
    }
    It->WinnerEmpireId=Battle.WinnerEmpireId;It->EndedTick=State.Tick;
    if(Reason!=EPaxCampaignBattleEndReason::Unrecorded)It->EndReason=Reason;
    if(It->EndReason==EPaxCampaignBattleEndReason::Unrecorded)It->EndReason=EPaxCampaignBattleEndReason::Destruction;
    if(It->WinnerEmpireId<0&&It->EndReason!=EPaxCampaignBattleEndReason::Diplomacy
        &&It->EndReason!=EPaxCampaignBattleEndReason::Timeout)
    {
        bool Alive=false;for(const auto& S:It->Sides)Alive|=S.SurvivingShips>0;
        It->EndReason=Alive?EPaxCampaignBattleEndReason::Retreat:EPaxCampaignBattleEndReason::MutualDestruction;
    }
    State.BattleReports.push_back(std::move(*It));State.ActiveBattleReports.erase(It);
    while(State.BattleReports.size()>MaxBattleReports||Details(State.BattleReports)+Details(State.ActiveBattleReports)>MaxBattleReportParticipants)
        State.BattleReports.erase(State.BattleReports.begin());
}
FPaxCampaignResult FPaxCampaign::ValidateCombatFeedback() const
{
    const auto Bad=[](const char* Message){return Fail(EPaxCampaignError::CorruptData,Message);};
    if(State.Setup.CombatFeedbackVersion==0)
    {
        if(State.NextCombatShotSequence!=1||State.CombatShotWriteIndex||!State.CombatShotJournal.empty()||!State.BattleReports.empty()||!State.ActiveBattleReports.empty())return Bad("Gefechtsdaten im alten Profil.");
        for(const auto& E:State.Events)if(E.PlanetId||E.JobId)return Bad("Neue Ereignisfelder im alten Profil.");
        return {};
    }
    if(State.Setup.CombatFeedbackVersion!=1||State.NextCombatShotSequence==0||State.CombatShotJournal.size()>MaxCombatShotRecords
        ||State.BattleReports.size()>MaxBattleReports||State.ActiveBattleReports.size()>512
        ||Details(State.BattleReports)+Details(State.ActiveBattleReports)>MaxBattleReportParticipants)return Bad("Gefechtsdaten ueberschreiten ihre Grenzen.");
    const uint64_t Retained=std::min<uint64_t>(State.NextCombatShotSequence-1,MaxCombatShotRecords);
    if(State.CombatShotJournal.size()!=Retained||State.CombatShotWriteIndex!=(State.NextCombatShotSequence-1)%MaxCombatShotRecords)
        return Bad("Schussring ist kein vollstaendiger Producer-Snapshot.");
    std::set<int32_t> ReportIds,ActiveIds;std::map<int32_t,const FPaxCampaignBattleReport*> Reports;
    const auto CheckReport=[&](const FPaxCampaignBattleReport& R,bool Active)->bool
    {
        if(R.BattleId<=0||R.BattleId>=State.NextBattleId||!FindSystem(R.SystemId)||R.StartedTick>State.Tick||R.WinnerEmpireId<-1||R.WinnerEmpireId>1
            ||R.EndReason<EPaxCampaignBattleEndReason::Unrecorded||R.EndReason>EPaxCampaignBattleEndReason::Timeout||R.Sides.empty()||R.Sides.size()>2||!ReportIds.insert(R.BattleId).second)return false;
        const auto* Battle=FindBattle(R.BattleId);
        if(Active){if(!Battle||!Battle->bActive||R.EndedTick||R.WinnerEmpireId!=-1)return false;ActiveIds.insert(R.BattleId);}
        else if(R.EndedTick<R.StartedTick||R.EndedTick>State.Tick||R.EndReason==EPaxCampaignBattleEndReason::Unrecorded||(Battle&&Battle->bActive))return false;
        if(Battle&&(Battle->SystemId!=R.SystemId||Battle->StartedTick!=R.StartedTick||(!Active&&Battle->WinnerEmpireId!=R.WinnerEmpireId)))return false;
        std::set<int32_t> Owners,Participants;std::map<int32_t,FPaxCampaignBattleSideReport> Counted;
        for(const auto& S:R.Sides)
        {
            if(!FindEmpire(S.EmpireId)||!Owners.insert(S.EmpireId).second||S.JoinedShips<1||S.JoinedShips>4096||S.SurvivingShips<0||S.DestroyedShips<0||S.RetreatedShips<0||S.CapturedShips<0
                ||S.SurvivingShips>S.JoinedShips||S.DestroyedShips>S.JoinedShips||S.CapturedShips>S.JoinedShips||S.RetreatedShips>S.SurvivingShips
                ||static_cast<int64_t>(S.SurvivingShips)+S.DestroyedShips+S.CapturedShips!=S.JoinedShips||S.CriticalHits>S.Hits)return false;
            if(!R.bStatisticsTruncated)
            {
                const uint64_t Limit=std::numeric_limits<uint64_t>::max();
                if(S.Hits>Limit-S.Misses||S.Hits+S.Misses>Limit-S.Intercepted||S.Shots!=S.Hits+S.Misses+S.Intercepted)return false;
            }
        }
        for(const auto& P:R.Participants)
        {
            const auto* D=FindDesign(P.DesignId,P.DesignRevision);
            if(!FindShip(P.ShipId)||!Participants.insert(P.ShipId).second||!Owners.count(P.OwnerEmpireId)||!D||D->OwnerEmpireId!=P.OwnerEmpireId||D->HullId!=P.HullId
                ||P.HullAtStart<=0||P.HullAtStart>MaxStock||P.ShieldAtStart<0||P.ShieldAtStart>MaxStock||P.HullAtEnd<0||P.HullAtEnd>MaxStock||P.ShieldAtEnd<0||P.ShieldAtEnd>MaxStock
                ||static_cast<int>(P.bDestroyed)+P.bRetreated+P.bCaptured>1||(P.bDestroyed&&P.HullAtEnd!=0)||(!P.bDestroyed&&P.HullAtEnd<=0)
                ||P.Hits>P.Shots||P.Misses>P.Shots||P.Intercepted>P.Shots||P.CriticalHits>P.Hits
                ||P.Hits+P.Misses+P.Intercepted>P.Shots||P.Kills<0||static_cast<uint64_t>(P.Kills)>P.Hits
                ||P.MoraleAtStart<0||P.MoraleAtStart>100||P.MoraleAtEnd<0||P.MoraleAtEnd>100
                ||P.CrewAtStart<0||P.CrewAtStart>100||P.CrewAtEnd<0||P.CrewAtEnd>100
                ||P.AmmoAtStart<0||P.AmmoAtStart>100||P.AmmoAtEnd<0||P.AmmoAtEnd>100
                ||P.ShieldAdaptationAtStart<0||P.ShieldAdaptationAtStart>100
                ||P.ShieldAdaptationAtEnd<0||P.ShieldAdaptationAtEnd>100)return false;
            auto& C=Counted[P.OwnerEmpireId];++C.JoinedShips;if(P.bDestroyed)++C.DestroyedShips;else if(P.bCaptured)++C.CapturedShips;else ++C.SurvivingShips;if(P.bRetreated)++C.RetreatedShips;
        }
        for(const auto& S:R.Sides)
        {
            const auto& C=Counted[S.EmpireId];
            if(R.bParticipantsTruncated){if(C.JoinedShips>S.JoinedShips||C.SurvivingShips>S.SurvivingShips||C.DestroyedShips>S.DestroyedShips||C.RetreatedShips>S.RetreatedShips||C.CapturedShips>S.CapturedShips)return false;}
            else if(C.JoinedShips!=S.JoinedShips||C.SurvivingShips!=S.SurvivingShips||C.DestroyedShips!=S.DestroyedShips||C.RetreatedShips!=S.RetreatedShips||C.CapturedShips!=S.CapturedShips)return false;
        }
        Reports[R.BattleId]=&R;return true;
    };
    for(const auto& R:State.ActiveBattleReports)if(!CheckReport(R,true))return Bad("Ungueltiger laufender Gefechtsbericht.");
    uint64_t PriorEnd=0;
    for(const auto& R:State.BattleReports){if(R.EndedTick<PriorEnd||!CheckReport(R,false))return Bad("Ungueltiger abgeschlossener Gefechtsbericht.");PriorEnd=R.EndedTick;}
    for(const auto& B:State.Battles)if(B.bActive&&!ActiveIds.count(B.Id))return Bad("Aufzeichnung fuer aktives Gefecht fehlt.");
    std::set<uint64_t> Sequences;std::vector<const FPaxCampaignShotRecord*> Ordered;
    std::map<std::pair<int32_t,int32_t>,FPaxCampaignBattleSideReport> Recent;
    for(size_t Index=0;Index<State.CombatShotJournal.size();++Index)
    {
        const auto& S=State.CombatShotJournal[Index];
        const auto* Module=GetModuleDefinition(S.WeaponModuleId);
        if(!S.Sequence||S.Sequence<State.NextCombatShotSequence-Retained||S.Sequence>=State.NextCombatShotSequence||(S.Sequence-1)%MaxCombatShotRecords!=Index
            ||!Sequences.insert(S.Sequence).second||S.FireTick>State.Tick||S.BattleId<=0||S.BattleId>=State.NextBattleId
            ||!FindShip(S.SourceShipId)||!FindShip(S.TargetShipId)||S.SourceShipId==S.TargetShipId||!FindEmpire(S.SourceEmpireId)||!FindEmpire(S.TargetEmpireId)||S.SourceEmpireId==S.TargetEmpireId
            ||!Module||Module->Kind!=EPaxCampaignModuleKind::Weapon||S.SlotIndex<0||S.SlotIndex>=64||S.SalvoIndex<0||S.SalvoIndex>=16
            ||std::abs(static_cast<int64_t>(S.SourceX))>12000||std::abs(static_cast<int64_t>(S.SourceY))>12000||std::abs(static_cast<int64_t>(S.TargetX))>12000||std::abs(static_cast<int64_t>(S.TargetY))>12000
            ||(S.bHit&&S.bIntercepted)||(S.bCritical&&!S.bHit)||S.ShieldDamage<0||S.ShieldDamage>MaxStock||S.HullDamage<0||S.HullDamage>MaxStock||(!S.bHit&&(S.ShieldDamage||S.HullDamage)))return Bad("Ungueltiger echter Schussdatensatz.");
        const auto R=Reports.find(S.BattleId);
        if(R!=Reports.end()&&(S.FireTick<R->second->StartedTick||(R->second->EndedTick&&S.FireTick>R->second->EndedTick)))return Bad("Schusszeit liegt ausserhalb des Gefechts.");
        if(R!=Reports.end())
        {
            const auto Source=std::find_if(R->second->Participants.begin(),R->second->Participants.end(),[&](const auto& P){return P.ShipId==S.SourceShipId;});
            if(Source!=R->second->Participants.end())
            {
                const auto* Design=FindDesign(Source->DesignId,Source->DesignRevision);
                if(!Design||static_cast<size_t>(S.SlotIndex)>=Design->ModuleIds.size()||Design->ModuleIds[S.SlotIndex]!=S.WeaponModuleId)return Bad("Schusswaffe widerspricht dem eingefrorenen Ausruestungsplatz.");
            }
        }
        auto& C=Recent[{S.BattleId,S.SourceEmpireId}];++C.Shots;if(S.bIntercepted)++C.Intercepted;else if(S.bHit)++C.Hits;else ++C.Misses;if(S.bCritical)++C.CriticalHits;
        C.ShieldDamage+=S.ShieldDamage;C.HullDamage+=S.HullDamage;Ordered.push_back(&S);
    }
    std::sort(Ordered.begin(),Ordered.end(),[](const auto* A,const auto* B){return A->Sequence<B->Sequence;});
    for(size_t I=1;I<Ordered.size();++I)if(Ordered[I]->FireTick<Ordered[I-1]->FireTick)return Bad("Schusssequenz laeuft zeitlich rueckwaerts.");
    for(const auto& Item:Recent)
    {
        const auto R=Reports.find(Item.first.first);if(R==Reports.end()||R->second->bStatisticsTruncated)continue;
        const auto S=std::find_if(R->second->Sides.begin(),R->second->Sides.end(),[&](const auto& V){return V.EmpireId==Item.first.second;});const auto& C=Item.second;
        if(S==R->second->Sides.end()||S->Shots<C.Shots||S->Hits<C.Hits||S->Misses<C.Misses||S->Intercepted<C.Intercepted||S->CriticalHits<C.CriticalHits||S->ShieldDamage<C.ShieldDamage||S->HullDamage<C.HullDamage)return Bad("Gefechtsaggregate widersprechen den erhaltenen Schuessen.");
    }
    for(const auto& E:State.Events)
    {
        if(E.PlanetId<0||E.JobId<0||E.JobId>=State.NextJobId)return Bad("Ungueltiger Ereignis-Auftragskontext.");
        if(E.PlanetId){const auto* P=FindPlanet(E.PlanetId);if(!P||P->SystemId!=E.SystemId)return Bad("Ungueltiger Ereignis-Planetenort.");}
        if((E.Kind==EPaxCampaignEventKind::BuildingCompleted||E.Kind==EPaxCampaignEventKind::ShipCompleted||E.Kind==EPaxCampaignEventKind::RefitCompleted)&&(!E.PlanetId||!E.JobId))return Bad("Fertigstellungsereignis ohne echten Ort oder Auftrag.");
    }
    return {};
}

FPaxCampaignResult FPaxCampaign::CanAutoResolveBattle(int32_t EmpireId,int32_t BattleId) const
{
    if(!State.bActive) return Fail(EPaxCampaignError::Inactive,"Keine aktive Partie.");
    if(const auto Active=ActiveEmpire(*this,EmpireId);!Active) return Active;
    const auto* Battle=FindBattle(BattleId);
    if(!Battle || !Battle->bActive) return Fail(EPaxCampaignError::InvalidTarget,"Kein laufendes Gefecht.");
    bool Participates=false;
    for(int32_t Id:Battle->ShipIds) if(const auto* S=FindShip(Id)) if(S->OwnerEmpireId==EmpireId && S->Hull>0) { Participates=true; break; }
    if(!Participates) return Fail(EPaxCampaignError::NotOwner,"Kein eigenes Schiff in diesem Gefecht.");
    return {};
}

FPaxCampaignResult FPaxCampaign::AutoResolveFromCommand(const FPaxCampaignCommand& Command)
{
    return AutoResolveBattle(Command.EmpireId,Command.BattleId);
}

void FPaxCampaign::EndBattleByTimeout(FPaxCampaignBattle& Battle)
{
    if(!Battle.bActive) return;
    // Timeout is a decisive result, never a draw without result: the side with
    // the larger remaining combat strength wins; ties break deterministically.
    std::map<int32_t,int64_t> Strength;
    std::map<int32_t,int32_t> Count;
    for(int32_t Id:Battle.ShipIds)
    {
        auto* S=Find(State.Ships,Id);
        if(!S || S->Hull<=0 || S->BattleId!=Battle.Id) continue;
        const int64_t Value=static_cast<int64_t>(S->Hull)*2+std::max(0,S->Shield);
        Strength[S->OwnerEmpireId]+=Value; ++Count[S->OwnerEmpireId];
    }
    int32_t Winner=-1;int64_t BestStrength=-1;int32_t BestCount=-1;
    for(const auto& Pair:Strength)
    {
        const int32_t Ships=Count[Pair.first];
        if(Pair.second>BestStrength || (Pair.second==BestStrength&&Ships>BestCount)
            || (Pair.second==BestStrength&&Ships==BestCount&&(Winner<0||Pair.first<Winner)))
        { Winner=Pair.first;BestStrength=Pair.second;BestCount=Ships; }
    }
    Battle.bActive=false;
    Battle.WinnerEmpireId=Winner;
    FinishCombatFeedback(Battle,EPaxCampaignBattleEndReason::Timeout);
    for(int32_t Id:Battle.ShipIds) if(auto* S=Find(State.Ships,Id)) if(S->BattleId==Battle.Id)
    { S->BattleId=0;S->TargetShipId=0;S->bManualBattleMove=false;S->bRetreating=false;S->RetreatTicks=0; }
    Emit(EPaxCampaignEventKind::BattleEnded,Battle.WinnerEmpireId,Battle.Id,Battle.SystemId);
}

FPaxCampaignResult FPaxCampaign::AutoResolveBattle(int32_t EmpireId,int32_t BattleId)
{
    auto Result=CanAutoResolveBattle(EmpireId,BattleId); if(!Result) return Result;
    FPaxCampaign Sim=*this;
    auto* RealBattle=Find(State.Battles,BattleId);
    if(!RealBattle) return Fail(EPaxCampaignError::CorruptData,"Gefecht fehlt.");
    const uint64_t StartedTick=RealBattle->StartedTick;
    for(uint32_t Step=0;Step<MaxBattleDurationTicks;++Step)
    {
        const auto* Battle=Sim.FindBattle(BattleId);
        if(!Battle || !Battle->bActive) break;
        if(Sim.State.Tick>=StartedTick && Sim.State.Tick-StartedTick>=MaxBattleDurationTicks) break;
        Sim.AdvanceOneTick();
    }
    if(auto* Battle=Find(Sim.State.Battles,BattleId))
    {
        if(Battle->bActive) Sim.EndBattleByTimeout(*Battle);
    }
    const auto* SimBattle=Sim.FindBattle(BattleId);
    if(!SimBattle) return Fail(EPaxCampaignError::CorruptData,"Gefecht der Auto-Aufloesung fehlt.");
    const auto* SimReport=Sim.GetBattleReport(BattleId);
    std::set<int32_t> Participants(RealBattle->ShipIds.begin(),RealBattle->ShipIds.end());
    const int32_t Winner=SimBattle->WinnerEmpireId;
    const EPaxCampaignBattleEndReason EndReason=SimReport ? SimReport->EndReason
        : EPaxCampaignBattleEndReason::Unrecorded;
    const bool bWasTimeout=EndReason==EPaxCampaignBattleEndReason::Timeout;
    // Transfer only the battle participants and the battle outcome. The rest of
    // the campaign advances its normal single tick, so auto-resolve is one tick.
    for(int32_t Id:RealBattle->ShipIds)
    {
        auto* RealShip=Find(State.Ships,Id);
        const auto* SimShip=Sim.FindShip(Id);
        if(RealShip && SimShip) { *RealShip=*SimShip; }
    }
    RealBattle->bActive=false;
    RealBattle->WinnerEmpireId=Winner;
    auto* RealReport=MutableCombatFeedback(BattleId);
    if(State.Setup.CombatFeedbackVersion==1 && RealReport && SimReport)
    {
        FPaxCampaignBattleReport Copy=*SimReport;
        Copy.EndedTick=0;
        *RealReport=std::move(Copy);
    }
    for(int32_t Id:RealBattle->ShipIds)
    {
        auto* S=Find(State.Ships,Id);
        if(!S) continue;
        bool bBattleAlive=S->Hull>0;
        if(State.Setup.CombatFeedbackVersion==1 && RealReport)
        {
            const auto& Pars=RealReport->Participants;
            const auto It=std::find_if(Pars.begin(),Pars.end(),[&](const auto& P){return P.ShipId==Id;});
            if(It!=Pars.end()) bBattleAlive=bBattleAlive && !It->bDestroyed && !It->bRetreated && !It->bCaptured;
        }
        else if(bBattleAlive && S->bRetreating) bBattleAlive=false;
        if(bBattleAlive) { S->BattleId=RealBattle->Id; }
        else { S->BattleId=0;S->TargetShipId=0;S->bManualBattleMove=false;S->bRetreating=false;S->RetreatTicks=0; }
    }
    if(State.Setup.CombatFeedbackVersion==1 && RealReport)
    {
        FinishCombatFeedback(*RealBattle,EndReason);
    }
    else
    {
        // Legacy profile has no combat report; the battle struct is the result.
        // Fall back to the standard deterministic timeout reason if no winner.
        if(Winner<0 && !bWasTimeout) { RealBattle->bActive=false; }
    }
    for(int32_t Id:RealBattle->ShipIds)
    {
        auto* S=Find(State.Ships,Id);
        if(!S) continue;
        if(S->BattleId==RealBattle->Id)
        { S->BattleId=0;S->TargetShipId=0;S->bManualBattleMove=false;S->bRetreating=false;S->RetreatTicks=0; }
    }
    // Emit the visible outcome for destroyed hulls and the battle result at the
    // real current tick. The copy's future timestamps are never copied into time.
    std::set<int32_t> ReportedFlagships;
    for(const auto& E:Sim.State.Events)
    {
        if(E.Kind==EPaxCampaignEventKind::FlagshipLost && Participants.count(E.EntityId))
        {
            if(ReportedFlagships.insert(E.EntityId).second)
                Emit(EPaxCampaignEventKind::FlagshipLost,E.EmpireId,E.EntityId,RealBattle->SystemId);
        }
    }
    std::set<int32_t> ReportedDestroyed;
    if(State.Setup.CombatFeedbackVersion==1 && GetBattleReport(BattleId))
    {
        const auto* Report=GetBattleReport(BattleId);
        for(const auto& P:Report->Participants)
            if(P.bDestroyed && ReportedDestroyed.insert(P.ShipId).second)
                Emit(EPaxCampaignEventKind::ShipDestroyed,P.OwnerEmpireId,P.ShipId,RealBattle->SystemId);
    }
    else
    {
        for(int32_t Id:RealBattle->ShipIds)
        {
            const auto* S=FindShip(Id);
            if(S && S->Hull<=0 && ReportedDestroyed.insert(Id).second)
                Emit(EPaxCampaignEventKind::ShipDestroyed,S->OwnerEmpireId,Id,RealBattle->SystemId);
        }
    }
    Emit(EPaxCampaignEventKind::BattleEnded,Winner,BattleId,RealBattle->SystemId);
    return {EPaxCampaignError::None,{},BattleId};
}
