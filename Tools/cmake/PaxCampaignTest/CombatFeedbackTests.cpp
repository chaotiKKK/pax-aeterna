#include "FPaxCampaign.h"
#include <algorithm>
#include <functional>
#include <iostream>
#include <stdexcept>
#include <tuple>
#include <sstream>

namespace
{
void Require(bool Value,const char* Message) {if(!Value)throw std::runtime_error(Message);}
FPaxCampaignState& FixtureState(FPaxCampaign& Game) {return const_cast<FPaxCampaignState&>(Game.GetState());}
int Tech(const char* Key) {const auto* Definition=FPaxResearchCatalog::TechByKey(Key);Require(Definition!=nullptr,"fixture technology exists");return Definition->Id;}
void Grant(FPaxCampaign& Game,const char* Key,int Owner)
{
    const auto* Definition=FPaxResearchCatalog::TechByKey(Key);Require(Definition!=nullptr,"fixture technology exists");
    if(Game.HasTech(Owner,Definition->Id))return;
    for(int Id:Definition->Prerequisites)Grant(Game,FPaxResearchCatalog::Tech(Id)->Key.c_str(),Owner);
    FixtureState(Game).Empires[Owner].CompletedTechIds.push_back(Definition->Id);Game.InvalidateDerivedStats();
}
int Design(FPaxCampaign& Game,int Owner,const char* HullKey,const std::vector<const char*>& Weapons)
{
    const auto* Hull=FPaxResearchCatalog::HullByKey(HullKey);Require(Hull!=nullptr,"fixture hull exists");
    Grant(Game,FPaxResearchCatalog::Tech(Hull->RequiredTechId)->Key.c_str(),Owner);Grant(Game,"energie_reaktor_8",Owner);
    std::vector<int> Modules;for(const char* Key:Weapons){Grant(Game,Key,Owner);Modules.push_back(20000+Tech(Key));}
    const auto Result=Game.DoDesign(Owner,"Feedback fixture",Hull->Id,10000+Tech("energie_reaktor_8"),Modules);
    Require(Result.Ok(),Result.Message.c_str());return Result.EntityId;
}
FPaxCampaign Fixture(const std::vector<const char*>& Weapons,const std::vector<const char*>& Defence={},bool Feedback=true,const char* TargetHullKey="sh_org_weltkoerper",bool CurrentBalance=false,int32_t PlayerPreset=2,const char* SourceHullKey="sh_schlachtschiff")
{
    FPaxCampaign Game;FPaxCampaignSetup Setup;Setup.bExpandedCatalog=true;Setup.PhysicalWorldVersion=1;
    Setup.PlayerRace.PresetId=PlayerPreset;Setup.CombatFeedbackVersion=Feedback?1:0;
    if(CurrentBalance)
    {
        Setup.ResearchPacingVersion=Setup.SalvageVersion=Setup.FreeTravelVersion=1;
        Setup.RangeTacticsVersion=Setup.EscortVersion=Setup.CombatBalanceVersion=1;
        Setup.FrontierSectorVersion=Setup.FreePortVersion=1;
    }
    Require(Game.NewGame(Setup).Ok(),"fixture starts");Require(Game.SetEmpireAI(1,false).Ok(),"fixture AI disabled");
    const int Left=Design(Game,0,SourceHullKey,Weapons),Right=Design(Game,1,TargetHullKey,Defence);
    auto& State=FixtureState(Game);State.Ships.clear();State.Battles.clear();State.Jobs.clear();State.Fleets.clear();
    for(int Owner=0;Owner<2;++Owner)
    {
        FPaxCampaignShip Ship;Ship.Id=Owner+1;Ship.OwnerEmpireId=Owner;Ship.SystemId=1;
        Ship.DesignId=Owner?Right:Left;Ship.DesignRevision=1;const auto* D=Game.FindDesign(Ship.DesignId);
        Ship.Hull=Ship.MaxHull=Game.GetDesignHull(*D);Ship.Shield=Ship.MaxShield=Game.GetDesignShield(*D);
        Ship.DisabledUntilTick=10;State.Ships.push_back(Ship);
    }
    State.NextShipId=3;State.NextBattleId=1;Game.AdvanceTicks(1);
    Require(State.Battles.size()==1&&State.Battles.front().bActive,"real detection starts fixture battle");
    for(auto& Ship:State.Ships)
    {
        Ship.BattleX=Ship.OwnerEmpireId?3000:-3000;Ship.BattleY=0;
        Ship.MoveTargetX=Ship.BattleX;Ship.MoveTargetY=0;Ship.bManualBattleMove=true;
        Ship.TargetShipId=Ship.OwnerEmpireId?1:2;Ship.CooldownTicks=0;
        Ship.DisabledUntilTick=Ship.OwnerEmpireId?10000:0;
    }
    return Game;
}
std::vector<FPaxCampaignShotRecord> Shots(const FPaxCampaign& Game,int Source=1)
{
    std::vector<FPaxCampaignShotRecord> Result;
    for(const auto& Shot:Game.GetCombatShotJournal())if(Shot.SourceShipId==Source)Result.push_back(Shot);
    std::sort(Result.begin(),Result.end(),[](const auto& A,const auto& B){return A.Sequence<B.Sequence;});return Result;
}
void ActualSlotsAndSalvos()
{
    auto Game=Fixture({"waf_torpedo_1","waf_torpedo_1","waf_kinetik_1"});Game.AdvanceTicks(1);
    const auto Records=Shots(Game);Require(Records.size()==4,"two installed torpedo slots fire two real salvos each");
    for(int Slot=0;Slot<2;++Slot)for(int Salvo=0;Salvo<2;++Salvo)
    {
        const auto It=std::find_if(Records.begin(),Records.end(),[&](const auto& S){return S.SlotIndex==Slot&&S.SalvoIndex==Salvo;});
        Require(It!=Records.end(),"literal slot and salvo pair is recorded");
        Require(It->WeaponModuleId==20000+Tech("waf_torpedo_1")&&It->BattleId==1&&It->FireTick==2,"actual module and battle tick are recorded");
        Require(It->SourceEmpireId==0&&It->TargetShipId==2&&It->TargetEmpireId==1,"actual owners and target are recorded");
        Require(It->SourceX==-3000&&It->TargetX==3000,"positions are from the firing simulation step");
    }
    Require(std::none_of(Records.begin(),Records.end(),[](const auto& S){return S.SlotIndex==2;}),"out-of-range kinetic slot creates no shot");
    Require(Game.GetLastCombatShotSequence()==4,"one sequence per actual salvo");
}
void HitMissAndInterception()
{
    auto Game=Fixture({"waf_torpedo_1"},{"sch_punktverteidigung_2"});Game.AdvanceTicks(160);
    const auto Records=Shots(Game);Require(!Records.empty(),"actual salvos are available");
    bool Hit=false,Miss=false,Intercepted=false;
    for(const auto& S:Records)
    {
        Hit|=S.bHit;Intercepted|=S.bIntercepted;Miss|=!S.bHit&&!S.bIntercepted;
        if(!S.bHit)Require(S.HullDamage==0&&S.ShieldDamage==0,"miss/interception does not invent actual damage");
    }
    Require(Hit&&Miss&&Intercepted,"deterministic fixture contains hits, misses and interceptions");
}
void ActualDamageIsCapped()
{
    auto Game=Fixture({"waf_torpedo_1"},{"sch_deflektor_1"});auto& Target=FixtureState(Game).Ships[1];Target.Hull=3;Target.Shield=2;
    Game.AdvanceTicks(64);const auto Records=Shots(Game);Require(!Records.empty(),"damage fixture records real fire");
    uint64_t Hull=0,Shield=0;for(const auto& S:Records){Hull+=S.HullDamage;Shield+=S.ShieldDamage;}
    Require(Hull==3&&Shield==2,"actual damage is capped by remaining hull and shield, not nominal weapon output");
    const auto* Report=Game.GetBattleReport(1);Require(Report!=nullptr,"real completed battle has immutable report");
    Require(Report->WinnerEmpireId==0&&Report->EndedTick<=Game.GetState().Tick,"report identifies actual result and end tick");
}
void EmptyAmmoDoesNotCreateFire()
{
    auto Game=Fixture({"waf_torpedo_1"});FixtureState(Game).Ships[0].Ammo=0;Game.AdvanceTicks(24);
    Require(Shots(Game).empty()&&Game.GetLastCombatShotSequence()==0,"no ammunition means no shot records");
}
void TelemetryFromActualCombat()
{
    auto Game=Fixture({"waf_jaeger_1","waf_ion_6","waf_plasma_1"},{"sch_deflektor_8"},true,"sh_kri_urkristall",false,3,"sh_org_weltkoerper");
    auto& State=FixtureState(Game);
    // Witness target only: keep it alive so all three real effects can occur.
    State.Ships[1].Hull=State.Ships[1].MaxHull=100000;
    State.Ships[0].BattleX=-1000;State.Ships[0].MoveTargetX=-1000;
    State.Ships[1].BattleX=1000;State.Ships[1].MoveTargetX=1000;
    for(int Tick=0;Tick<16;++Tick)Game.AdvanceTicks(1);
    Require(Game.DoRetreat(0,1).Ok(),"telemetry fixture ends through a real retreat");
    Game.AdvanceTicks(20);
    const auto& Completed=Game.GetBattleReports();
    Require(!Completed.empty(),"actual combat leaves a completed report to inspect");
    const auto& Report=Completed.back();
    const auto It=std::find_if(Report.Participants.begin(),Report.Participants.end(),[](const auto& P){return P.ShipId==1;});
    Require(It!=Report.Participants.end(),"the firing ship is a report participant");
    const auto Target=std::find_if(Report.Participants.begin(),Report.Participants.end(),[](const auto& P){return P.ShipId==2;});
    Require(Target!=Report.Participants.end(),"the defending ship is a report participant");
    Require(It->MoraleAtStart==100&&It->CrewAtStart==100&&It->AmmoAtStart==100,"telemetry freezes the real start values");
    Require(It->AmmoAtEnd<It->AmmoAtStart,"a real fighter sortie is visible as ammunition use");
    Require(Target->ShieldAdaptationAtEnd>0,"a real shield hit records learned adaptation");
    Require(Target->ShieldOfflineEvents>0,"a real ion outage records one shield-offline event");
    if(!(Target->DotDamageTaken>0))throw std::runtime_error("DoT missing: target dot="+std::to_string(Target->DotDamageTaken)+" shots="+std::to_string(Game.GetLastCombatShotSequence()));
    Require(Target->DotDamageTaken>0,"real plasma follow-up damage records DoT");
    const auto AttackerTelemetry=Game.GetCombatTelemetry(Report,0);
    const auto DefenderTelemetry=Game.GetCombatTelemetry(Report,1);
    Require(AttackerTelemetry.Ships==1&&AttackerTelemetry.AmmoAtEnd==It->AmmoAtEnd,"the compact side aggregate uses the same participant values");
    Require(DefenderTelemetry.Ships==1&&DefenderTelemetry.ShieldOfflineEvents==Target->ShieldOfflineEvents&&DefenderTelemetry.DotDamage==Target->DotDamageTaken,"offline and DoT totals are not presentation estimates");
    // Restore the witness-only hull override before exercising the real save format.
    auto& TargetShip=State.Ships[1];const auto* TargetDesign=Game.FindDesign(TargetShip.DesignId,TargetShip.DesignRevision);
    TargetShip.MaxHull=Game.GetDesignHull(*TargetDesign);TargetShip.Hull=std::min(TargetShip.Hull,TargetShip.MaxHull);
    const auto Bytes=Game.Serialize();Require(Bytes.size()>28&&Bytes[8]==FPaxCampaign::CombatTelemetryFormatVersion,"telemetry report uses format16");
    FPaxCampaign Loaded;const auto LoadedResult=FPaxCampaign::Deserialize(Bytes,Loaded);Require(LoadedResult.Ok(),LoadedResult.Message.c_str());
    const auto* LoadedReport=Loaded.GetBattleReport(Report.BattleId);Require(LoadedReport!=nullptr,"format16 keeps the completed report");
    const auto LoadedTarget=std::find_if(LoadedReport->Participants.begin(),LoadedReport->Participants.end(),[](const auto& P){return P.ShipId==2;});
    Require(LoadedTarget!=LoadedReport->Participants.end()&&LoadedTarget->ShieldOfflineEvents==Target->ShieldOfflineEvents&&LoadedTarget->DotDamageTaken==Target->DotDamageTaken&&LoadedTarget->ShieldAdaptationAtEnd==Target->ShieldAdaptationAtEnd,"format16 preserves telemetry through save/load");
    const auto LoadedTelemetry=Loaded.GetCombatTelemetry(*LoadedReport,1);
    Require(LoadedTelemetry.ShieldOfflineEvents==DefenderTelemetry.ShieldOfflineEvents&&LoadedTelemetry.DotDamage==DefenderTelemetry.DotDamage&&LoadedTelemetry.AmmoAtEnd==DefenderTelemetry.AmmoAtEnd,"the compact aggregate survives save/load");
}
void NominalWeaponProfile()
{
    auto Game=Fixture({"waf_torpedo_1","waf_torpedo_1","waf_kinetik_1"});
    const auto Profile=Game.GetDesignWeaponProfile(*Game.FindDesign(Game.FindShip(1)->DesignId));
    Require(Profile.WeaponCount==3&&Profile.BaseSalvoCount==5&&Profile.Weapons.size()==3,"profile describes installed combat weapons and base salvos");
    Require(Profile.NominalSharedCooldownTicks==8&&Profile.MinimumRange==2500&&Profile.MaximumRange==7500,"profile exposes nominal shared cadence and range without fictitious DPS");
    Require(Profile.Weapons[0].WeaponModuleId==20000+Tech("waf_torpedo_1")&&Profile.Weapons[0].SlotIndex==0,"nominal profile preserves real module slot");

    auto Current=Fixture({"waf_torpedo_1","waf_torpedo_1","waf_kinetik_1"},{},true,"sh_org_weltkoerper",true);
    const auto* CurrentDesign=Current.FindDesign(Current.FindShip(1)->DesignId);
    const auto CurrentProfile=Current.GetDesignWeaponProfile(*CurrentDesign);
    Require(Current.Serialize()[8]==FPaxCampaign::CombatTelemetryFormatVersion && CurrentProfile.NominalSharedCooldownTicks==10,"current format16 uses its generated slower torpedo cadence");
    Require(Game.FindShip(2)->MaxShield==0 && Current.FindShip(2)->MaxShield>0,"only current balance grants integral hull shields");
    FPaxCampaign Restored;
    Require(FPaxCampaign::Deserialize(Current.Serialize(),Restored).Ok(),"the current generated design maxima roundtrip");
    Require(Restored.StateHash()==Current.StateHash(),"current format16 retains its exact balance state");
}
void FeedbackDoesNotChangeGameplay()
{
    auto A=Fixture({"waf_torpedo_1"},{"sch_punktverteidigung_2"},false);
    auto B=Fixture({"waf_torpedo_1"},{"sch_punktverteidigung_2"},true);
    A.AdvanceTicks(160);for(int N=0;N<40;++N)B.AdvanceTicks(4);
    Require(Shots(A).empty()&&!Shots(B).empty(),"only opted-in campaign records feedback");
    for(size_t I=0;I<A.GetState().Ships.size();++I)
    {
        const auto& X=A.GetState().Ships[I];const auto& Y=B.GetState().Ships[I];
        Require(std::tie(X.Hull,X.Shield,X.Crew,X.Morale,X.Ammo,X.CooldownTicks,X.BattleX,X.BattleY,X.BattleId)==std::tie(Y.Hull,Y.Shield,Y.Crew,Y.Morale,Y.Ammo,Y.CooldownTicks,Y.BattleX,Y.BattleY,Y.BattleId),"feedback and tick chunking preserve actual gameplay results");
    }
}
void OptedInFormatAndRealBuildingContext()
{
    FPaxCampaign Game;FPaxCampaignSetup S;S.bExpandedCatalog=true;S.PhysicalWorldVersion=1;S.PlayerRace.PresetId=2;S.CombatFeedbackVersion=1;
    Require(Game.NewGame(S).Ok(),"physical feedback campaign starts");Game.SetEmpireAI(1,false);
    const int Planet=12;const int Building=FPaxResearchCatalog::BuildingByKey("pb_werft_1")->Id;
    const auto Job=Game.DoBuilding(0,Planet,Building);Require(Job.Ok(),"real owned yard job accepted");Game.AdvanceTicks(201);
    const auto It=std::find_if(Game.GetState().Events.begin(),Game.GetState().Events.end(),[](const auto& E){return E.Kind==EPaxCampaignEventKind::BuildingCompleted&&E.EmpireId==0;});
    Require(It!=Game.GetState().Events.end()&&It->PlanetId==Planet&&It->JobId==Job.EntityId&&It->EntityId==Building,"completion preserves definition semantics and actual planet/job context");
    const auto Bytes=Game.Serialize();Require(Bytes.size()>28&&Bytes[8]==FPaxCampaign::CombatTelemetryFormatVersion,"opted-in state uses current format16");
    FPaxCampaign Loaded;Require(FPaxCampaign::Deserialize(Bytes,Loaded).Ok(),"format16 roundtrips");
    Require(Loaded.GetState().Setup.CombatFeedbackVersion==1&&Loaded.StateHash()==Game.StateHash(),"feedback flag and state hash survive actual codec");
}
std::string ReportSnapshot(const FPaxCampaignBattleReport& R)
{
    std::ostringstream Out;
    Out<<R.BattleId<<'/'<<R.SystemId<<'/'<<R.WinnerEmpireId<<'/'<<R.StartedTick<<'/'<<R.EndedTick<<'/'<<int(R.EndReason)<<'/'<<R.bParticipantsTruncated<<'/'<<R.bStatisticsTruncated;
    for(const auto& P:R.Participants)Out<<'p'<<P.ShipId<<'/'<<P.OwnerEmpireId<<'/'<<P.DesignId<<'/'<<P.DesignRevision<<'/'<<P.HullId<<'/'<<P.HullAtStart<<'/'<<P.ShieldAtStart<<'/'<<P.HullAtEnd<<'/'<<P.ShieldAtEnd<<'/'<<P.bDestroyed<<P.bRetreated<<P.bCaptured<<'/'<<P.MoraleAtStart<<'/'<<P.MoraleAtEnd<<'/'<<P.CrewAtStart<<'/'<<P.CrewAtEnd<<'/'<<P.AmmoAtStart<<'/'<<P.AmmoAtEnd<<'/'<<P.ShieldAdaptationAtStart<<'/'<<P.ShieldAdaptationAtEnd<<'/'<<P.ShieldOfflineEvents<<'/'<<P.DotDamageTaken;
    for(const auto& S:R.Sides)Out<<'s'<<S.EmpireId<<'/'<<S.JoinedShips<<'/'<<S.SurvivingShips<<'/'<<S.DestroyedShips<<'/'<<S.RetreatedShips<<'/'<<S.CapturedShips<<'/'<<S.Shots<<'/'<<S.Hits<<'/'<<S.Misses<<'/'<<S.Intercepted<<'/'<<S.CriticalHits<<'/'<<S.ShieldDamage<<'/'<<S.HullDamage<<'/'<<S.UnattributedDamageTaken;
    return Out.str();
}
FPaxCampaign RoundtripFeedback(const FPaxCampaign& G)
{
    const auto Valid=G.ValidateState();Require(Valid.Ok(),Valid.Message.c_str());
    const auto Bytes=G.Serialize();Require(Bytes.size()>=28&&Bytes.size()<=FPaxCampaign::MaxSerializedBytes,"feedback payload respects actual2MiB ceiling");
    FPaxCampaign Loaded;const auto Result=FPaxCampaign::Deserialize(Bytes,Loaded);Require(Result.Ok(),Result.Message.c_str());
    Require(Loaded.Serialize()==Bytes&&Loaded.StateHash()==G.StateHash(),"actual codec preserves the complete feedback state");return Loaded;
}
void RingAndContinuation()
{
    auto G=Fixture({"waf_torpedo_1"},{"sch_deflektor_8"});Grant(G,"sch_punktverteidigung_8",0);
    G.AdvanceTicks(2400);
    const auto Last=G.GetLastCombatShotSequence();Require(Last>512,"real live fire overflows ring horizon");
    const auto Records=Shots(G);Require(Records.size()==512&&Records.front().Sequence==Last-511&&Records.back().Sequence==Last,"producer retains exactly last512 actual shots");
    Require(G.GetState().ActiveBattleReports.size()==1,"long-running fixture remains an actual active battle");
    const auto& S=G.GetState().ActiveBattleReports.front().Sides.front();Require(S.Shots==Last,"complete side total outlives the ring prefix");
    auto Loaded=RoundtripFeedback(G);G.AdvanceTicks(40);for(int N=0;N<10;++N)Loaded.AdvanceTicks(4);
    Require(G.StateHash()==Loaded.StateHash(),"split ticks and load continuation preserve sequence, ring and actual combat");
    auto Without=G;auto& Old=FixtureState(Without);Old.Setup.CombatFeedbackVersion=0;Old.Setup.GalaxyFogOfWarVersion=0;Old.NextCombatShotSequence=1;Old.CombatShotWriteIndex=0;Old.CombatShotJournal.clear();Old.BattleReports.clear();Old.ActiveBattleReports.clear();for(auto& E:Old.Events){E.PlanetId=E.JobId=0;}
    Require(Without.Serialize()[8]==4,"feedback0 still writes original physical format4");
}
void RetreatAndDiplomaticEnd()
{
    auto G=Fixture({"waf_torpedo_1"});Require(G.DoRetreat(0,1).Ok(),"real retreat command accepted");G.AdvanceTicks(20);
    const auto* R=G.GetBattleReport(1);Require(R&&R->EndReason==EPaxCampaignBattleEndReason::Retreat&&R->WinnerEmpireId==1,"successful retreat freezes its actual battle result");
    const auto P=std::find_if(R->Participants.begin(),R->Participants.end(),[](const auto& V){return V.ShipId==1;});
    Require(P!=R->Participants.end()&&P->bRetreated&&!P->bDestroyed&&P->HullAtEnd>0,"retreat is a living frozen departure");RoundtripFeedback(G);
    auto Dip=Fixture({"waf_torpedo_1"});Grant(Dip,"soz_diplomatie_1",0);
    FPaxCampaignCommand C;C.Kind=EPaxCampaignCommandKind::Ability;C.EmpireId=0;C.DefinitionId=8009;C.X=1;Require(Dip.ApplyCommand(C).Ok(),"actual contact offer accepted");
    C.EmpireId=1;C.DefinitionId=8013;C.X=0;Require(Dip.ApplyCommand(C).Ok(),"actual counterpart accepts diplomacy");
    R=Dip.GetBattleReport(1);Require(R&&R->EndReason==EPaxCampaignBattleEndReason::Diplomacy&&R->WinnerEmpireId==-1,"diplomatic completion is not reported as mutual destruction");
    Require(std::all_of(R->Participants.begin(),R->Participants.end(),[](const auto& V){return !V.bDestroyed&&!V.bRetreated&&V.HullAtEnd>0;}),"diplomatic survivors remain survivors");RoundtripFeedback(Dip);
}
void CaptureEndAndMutualDestruction()
{
    auto G=Fixture({"waf_kinetik_1"},{},true,"sh_org_kokon");Grant(G,"el_spionage_9",0);
    Require(G.GetEffectiveStat(0,"gedankenkontrolle")==1,"capture fixture owns the actual required technology");
    FPaxCampaignCommand C;C.Kind=EPaxCampaignCommandKind::Ability;C.EmpireId=0;C.DefinitionId=8006;C.TargetShipId=2;
    const auto Takeover=G.ApplyCommand(C);
    if(!Takeover.Ok())throw std::runtime_error("actual takeover command rejected: Error="+std::to_string(static_cast<int>(Takeover.Error))+" Message="+Takeover.Message+" requiredStat="+std::to_string(G.GetEffectiveStat(0,"gedankenkontrolle")));
    Require(G.FindShip(2)->OwnerEmpireId==0,"controlled fixture takeover succeeds");
    const auto* R=G.GetBattleReport(1);Require(R&&R->EndReason==EPaxCampaignBattleEndReason::Capture,"takeover uses shared immutable completion helper");
    const auto P=std::find_if(R->Participants.begin(),R->Participants.end(),[](const auto& V){return V.ShipId==2;});
    Require(P!=R->Participants.end()&&P->OwnerEmpireId==1&&P->bCaptured&&!P->bDestroyed,"report retains former ownership and actual captured state");RoundtripFeedback(G);
    auto Mutual=Fixture({"waf_kinetik_1"},{"waf_plasma_1"});Grant(Mutual,"el_feuerleitung_6",0);Grant(Mutual,"el_feuerleitung_6",1);
    for(auto& Ship:FixtureState(Mutual).Ships){Ship.Hull=1;Ship.Shield=0;Ship.DisabledUntilTick=0;Ship.BattleX=Ship.OwnerEmpireId?100:-100;Ship.MoveTargetX=Ship.BattleX;Ship.CooldownTicks=0;}
    Mutual.AdvanceTicks(1);R=Mutual.GetBattleReport(1);
    Require(R&&R->EndReason==EPaxCampaignBattleEndReason::MutualDestruction&&R->WinnerEmpireId==-1,"same-step actual destruction reports a draw");
    Require(std::all_of(R->Participants.begin(),R->Participants.end(),[](const auto& V){return V.bDestroyed&&V.HullAtEnd==0;}),"simultaneous results retain both destroyed participants");RoundtripFeedback(Mutual);
}
void CompletedSnapshotSurvivesRefit()
{
    auto G=Fixture({"waf_torpedo_1"});FixtureState(G).Ships[1].Hull=1;G.AdvanceTicks(64);
    const auto* R=G.GetBattleReport(1);Require(R!=nullptr,"real battle completed before refit");const auto Snapshot=ReportSnapshot(*R);
    const auto* Yard=FPaxResearchCatalog::BuildingByKey("ob_werft_4");Require(Yard!=nullptr,"fixture large yard exists");
    Grant(G,FPaxResearchCatalog::Tech(Yard->RequiredTechId)->Key.c_str(),0);FixtureState(G).Planets[1].Buildings.push_back({Yard->Id,1});FixtureState(G).Empires[0].Stock={20000,20000,20000,0};G.InvalidateDerivedStats();
    const int New=Design(G,0,"sh_schlachtschiff",{"waf_kinetik_1"});Require(G.DoRefit(0,12,1,New).Ok(),"actual paid refit accepted after the battle");G.AdvanceTicks(21);
    Require(G.FindShip(1)->DesignId==New,"actual ship now uses new design");
    R=G.GetBattleReport(1);Require(R&&ReportSnapshot(*R)==Snapshot,"later repair/research/refit never rewrites completed report");RoundtripFeedback(G);
}
void ReportCountBound()
{
    auto G=Fixture({"waf_kinetik_1"});const auto Template=G.GetState().Ships[1];
    for(int Battle=0;Battle<18;++Battle)
    {
        if(Battle){auto New=Template;New.Id=FixtureState(G).NextShipId++;New.BattleId=0;New.Hull=New.MaxHull;New.Shield=New.MaxShield;New.DisabledUntilTick=G.GetState().Tick+10000;FixtureState(G).Ships.push_back(New);G.AdvanceTicks(1);}
        auto& Left=FixtureState(G).Ships.front();auto& Right=FixtureState(G).Ships.back();Left.BattleX=-100;Left.MoveTargetX=-100;Left.BattleY=Left.MoveTargetY=0;Left.bManualBattleMove=true;Left.CooldownTicks=0;Left.TargetShipId=Right.Id;
        Right.BattleX=100;Right.MoveTargetX=100;Right.BattleY=Right.MoveTargetY=0;Right.Hull=1;Right.Shield=0;
        const int Id=Left.BattleId;for(int Tick=0;Tick<80&&G.FindBattle(Id)->bActive;++Tick)G.AdvanceTicks(1);
        Require(!G.FindBattle(Id)->bActive,"real repeated battle finishes");
    }
    Require(G.GetBattleReports().size()==16&&!G.GetBattleReport(1)&&!G.GetBattleReport(2)&&G.GetBattleReport(18),"exact16-report rolling bound drops oldest whole reports");RoundtripFeedback(G);
}
void ParticipantBudgetAndEnvelope()
{
    // Schema/envelope boundary, not an expensive4096-ship gameplay/row-formation run.
    // Expand the genuine detected two-ship fixture into a valid maximum-size input.
    auto G=Fixture({});auto& State=FixtureState(G);const auto Left=State.Ships[0],Right=State.Ships[1];
    const auto LeftSnapshot=State.ActiveBattleReports[0].Participants[0],RightSnapshot=State.ActiveBattleReports[0].Participants[1];
    State.Ships.clear();State.Battles[0].ShipIds.clear();auto& Report=State.ActiveBattleReports[0];Report.Participants.clear();
    Report.Sides[0].JoinedShips=Report.Sides[0].SurvivingShips=1;Report.Sides[1].JoinedShips=Report.Sides[1].SurvivingShips=4095;
    for(int N=0;N<4096;++N){auto Ship=N?Right:Left;Ship.Id=N+1;Ship.TargetShipId=N?1:2;State.Ships.push_back(Ship);State.Battles[0].ShipIds.push_back(Ship.Id);auto P=N?RightSnapshot:LeftSnapshot;P.ShipId=Ship.Id;Report.Participants.push_back(P);}
    State.NextShipId=4097;
    Require(Report.Participants.size()==4096&&!Report.bParticipantsTruncated,"valid maximum4096-participant schema fits promised detail budget");RoundtripFeedback(G);
}
void CorruptFeedbackIsAtomic()
{
    auto Base=Fixture({"waf_torpedo_1","waf_torpedo_1"});Base.AdvanceTicks(1);Require(Shots(Base).size()==4,"corruption fixture has actual records");RoundtripFeedback(Base);
    const std::vector<std::function<void(FPaxCampaignState&)>> Changes={
        [](auto& S){S.CombatShotJournal[0].SourceShipId=99999;},[](auto& S){S.CombatShotJournal[0].Sequence=0;},
        [](auto& S){S.CombatShotJournal[1].Sequence=S.CombatShotJournal[0].Sequence;},[](auto& S){S.CombatShotWriteIndex=512;},
        [](auto& S){S.CombatShotJournal[0].bHit=false;S.CombatShotJournal[0].HullDamage=1;},
        [](auto& S){S.CombatShotJournal.erase(S.CombatShotJournal.begin()+1);S.CombatShotWriteIndex=static_cast<uint32_t>(S.CombatShotJournal.size());},
        [](auto& S){++S.NextCombatShotSequence;},[](auto& S){S.ActiveBattleReports[0].Sides[0].Shots++;},
        [](auto& S){S.ActiveBattleReports[0].Participants[0].HullId=99999;},[](auto& S){S.ActiveBattleReports[0].Participants[0].bDestroyed=true;},
        [](auto& S){S.ActiveBattleReports[0].Participants.resize(4097);},[](auto& S){S.Events.back().PlanetId=99999;}};
    for(const auto& Change:Changes){auto Bad=Base;Change(FixtureState(Bad));const auto Bytes=Bad.Serialize();auto Out=Base;const auto Prior=Out.StateHash();Require(!FPaxCampaign::Deserialize(Bytes,Out).Ok()&&Out.StateHash()==Prior,"checksum-valid bad feedback is rejected without replacing live campaign");}
}
void TruncatedSurvivorContradictionIsAtomic()
{
    auto Base=Fixture({"waf_torpedo_1"});RoundtripFeedback(Base);
    auto Bad=Base;auto& Report=FixtureState(Bad).ActiveBattleReports.front();Report.bParticipantsTruncated=true;
    auto& Side=Report.Sides.front();Require(Side.EmpireId==0&&Side.JoinedShips==1,"survivor fixture has one real joined ship on side0");
    Side.SurvivingShips=0;Side.DestroyedShips=1;
    const auto Bytes=Bad.Serialize();Require(!Bytes.empty(),"contradictory survivors use real checksum-valid codec payload");
    auto Out=Base;const auto Prior=Out.Serialize();const auto Result=FPaxCampaign::Deserialize(Bytes,Out);
    Require(!Result.Ok()&&Result.Error==EPaxCampaignError::CorruptData,"truncated totals cannot claim destruction of a retained living participant");
    Require(Out.Serialize()==Prior,"rejected truncated survivor contradiction leaves live campaign unchanged");
}
void ShotWeaponSlotMismatchIsAtomic()
{
    auto Base=Fixture({"waf_torpedo_1","waf_torpedo_1","waf_kinetik_1"});Base.AdvanceTicks(1);RoundtripFeedback(Base);
    auto Bad=Base;auto& Record=FixtureState(Bad).CombatShotJournal.front();
    Require(Record.SourceShipId==1&&Record.SlotIndex==0&&Record.WeaponModuleId==20000+Tech("waf_torpedo_1"),"weapon identity fixture records an actual slot0 torpedo");
    Record.WeaponModuleId=20000+Tech("waf_kinetik_1");
    const auto Bytes=Bad.Serialize();Require(!Bytes.empty(),"wrong catalog weapon uses real checksum-valid codec payload");
    auto Out=Base;const auto Prior=Out.Serialize();const auto Result=FPaxCampaign::Deserialize(Bytes,Out);
    Require(!Result.Ok()&&Result.Error==EPaxCampaignError::CorruptData,"shot weapon must match its source participant frozen design slot");
    Require(Out.Serialize()==Prior,"rejected shot weapon mismatch leaves live campaign unchanged");
}
void TruncatedSourceDetailsRemainLoadable()
{
    auto Game=Fixture({"waf_torpedo_1"});Game.AdvanceTicks(1);
    auto& Report=FixtureState(Game).ActiveBattleReports.front();Report.bParticipantsTruncated=true;
    Report.Participants.erase(std::remove_if(Report.Participants.begin(),Report.Participants.end(),[](const auto& P){return P.ShipId==1;}),Report.Participants.end());
    Require(!Shots(Game).empty()&&Report.Participants.size()==1,"real firing source is outside retained participant details");
    auto Loaded=RoundtripFeedback(Game);Game.AdvanceTicks(8);Loaded.AdvanceTicks(8);
    Require(Loaded.StateHash()==Game.StateHash(),"missing truncated source details preserve valid feedback load and continuation");
}
void FeedbackZeroByteProjection()
{
    auto A=Fixture({"waf_torpedo_1"},{"sch_punktverteidigung_2"},false);
    auto B=Fixture({"waf_torpedo_1"},{"sch_punktverteidigung_2"},true);
    A.AdvanceTicks(160);B.AdvanceTicks(160);
    auto& State=FixtureState(B);State.Setup.CombatFeedbackVersion=0;State.NextCombatShotSequence=1;State.CombatShotWriteIndex=0;
    State.CombatShotJournal.clear();State.ActiveBattleReports.clear();State.BattleReports.clear();for(auto& E:State.Events){E.PlanetId=E.JobId=0;}
    Require(A.Serialize()==B.Serialize()&&A.StateHash()==B.StateHash(),"all original gameplay bytes, not only selected ship fields, are unchanged by recording");
}


}
int main()
{
    const std::vector<std::pair<const char*,std::function<void()>>> Cases={
        {"actual weapon slots and salvos",ActualSlotsAndSalvos},{"hit miss and interception",HitMissAndInterception},
        {"capped actual damage and completed report",ActualDamageIsCapped},{"empty ammunition control",EmptyAmmoDoesNotCreateFire},
        {"actual combat telemetry",TelemetryFromActualCombat},
        {"nominal weapon profile",NominalWeaponProfile},{"feedback preserves gameplay",FeedbackDoesNotChangeGameplay},
        {"format5 and real completion context",OptedInFormatAndRealBuildingContext},
        {"ring and codec continuation",RingAndContinuation},{"retreat and diplomatic completion",RetreatAndDiplomaticEnd},
        {"capture and simultaneous destruction",CaptureEndAndMutualDestruction},{"immutable report after paid refit",CompletedSnapshotSurvivesRefit},
        {"sixteen completed report limit",ReportCountBound},{"maximum participant envelope",ParticipantBudgetAndEnvelope},
        {"corrupt feedback atomic rejection",CorruptFeedbackIsAtomic},
        {"truncated survivor contradiction atomic rejection",TruncatedSurvivorContradictionIsAtomic},
        {"shot weapon slot mismatch atomic rejection",ShotWeaponSlotMismatchIsAtomic},
        {"truncated source details remain loadable",TruncatedSourceDetailsRemainLoadable},
        {"feedback0 byte projection",FeedbackZeroByteProjection}};
    int Failures=0;for(const auto& C:Cases)try{C.second();std::cout<<"PASS "<<C.first<<'\n';}catch(const std::exception& E){++Failures;std::cerr<<"FAIL "<<C.first<<": "<<E.what()<<'\n';}
    return Failures?1:0;
}
