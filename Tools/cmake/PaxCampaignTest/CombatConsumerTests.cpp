#include "FPaxCampaign.h"
#include "FPaxResearchCombatModel.h"
#include <algorithm>
#include <functional>
#include <iostream>
#include <stdexcept>
#define CHECK(V) do{if(!(V))throw std::runtime_error(#V);}while(false)
namespace {
FPaxCampaignState& Edit(FPaxCampaign& G){return const_cast<FPaxCampaignState&>(G.GetState());}
int Tech(const char* K){const auto* T=FPaxResearchCatalog::TechByKey(K);CHECK(T);return T->Id;}
void Grant(FPaxCampaign& G,const char* K,int Owner=0){const auto* T=FPaxResearchCatalog::TechByKey(K);CHECK(T);if(G.HasTech(Owner,T->Id))return;for(int Id:T->Prerequisites)Grant(G,FPaxResearchCatalog::Tech(Id)->Key.c_str(),Owner);Edit(G).Empires[Owner].CompletedTechIds.push_back(T->Id);G.InvalidateDerivedStats();}
FPaxCampaign New(int Style=0){FPaxCampaign G;FPaxCampaignSetup S;S.bExpandedCatalog=true;S.VisualStyle=Style;CHECK(G.NewGame(S));CHECK(G.SetEmpireAI(1,false));return G;}
int Design(FPaxCampaign& G,int Owner,const char* HullKey,const std::vector<const char*>& Keys)
{
 const auto* H=FPaxResearchCatalog::HullByKey(HullKey);CHECK(H);Grant(G,FPaxResearchCatalog::Tech(H->RequiredTechId)->Key.c_str(),Owner);Grant(G,"energie_reaktor_8",Owner);
 std::vector<int> Modules;for(const char* K:Keys){Grant(G,K,Owner);Modules.push_back(20000+Tech(K));}
 const auto R=G.DoDesign(Owner,"Verhaltenstest",H->Id,10000+Tech("energie_reaktor_8"),Modules);if(!R)throw std::runtime_error(R.Message);return R.EntityId;
}
void Battle(FPaxCampaign& G,int Left,int Right,int RightCount=1)
{
 auto& S=Edit(G);S.Ships.clear();S.Battles.clear();S.Jobs.clear();S.Fleets.clear();FPaxCampaignBattle B;B.Id=1;B.SystemId=1;
 for(int I=0;I<RightCount+1;++I){FPaxCampaignShip Ship;Ship.Id=I+1;Ship.OwnerEmpireId=I==0?0:1;Ship.DesignId=I==0?Left:Right;const auto* D=G.FindDesign(Ship.DesignId);Ship.DesignRevision=D->Revision;Ship.SystemId=1;Ship.BattleId=1;Ship.Hull=Ship.MaxHull=G.GetDesignHull(*D);Ship.Shield=Ship.MaxShield=G.GetDesignShield(*D);Ship.BattleX=I==0?-500:500;Ship.BattleY=I*100;Ship.TargetShipId=I==0?2:1;S.Ships.push_back(Ship);B.ShipIds.push_back(Ship.Id);}
 S.Battles.push_back(B);S.NextBattleId=2;S.NextShipId=RightCount+2;
}
void SecondaryTargetsKeepDefences()
{
 auto G=New(2);const int L=Design(G,0,"sh_kri_urkristall",{"waf_maser_8"});const int R=Design(G,1,"sh_schlachtschiff",{"sch_deflektor_5","kon_panzerung_5"});Battle(G,L,R,2);
 for(auto& S:Edit(G).Ships)if(S.OwnerEmpireId==1)S.DisabledUntilTick=10000;
 const int Hull=G.FindShip(3)->Hull,Shield=G.FindShip(3)->Shield;G.AdvanceTicks(4);
 CHECK(G.FindShip(3)->Hull>=Hull-10);CHECK(G.FindShip(3)->Shield<Shield);
 // A secondary target outside the weapon range must not take damage.
 auto Far=New(2);const int FL=Design(Far,0,"sh_kri_urkristall",{"waf_maser_8"});const int FR=Design(Far,1,"sh_schlachtschiff",{"sch_deflektor_5"});Battle(Far,FL,FR,2);
 Edit(Far).Ships[2].BattleX=12000;Edit(Far).Ships[2].BattleY=12000;Edit(Far).Ships[2].DisabledUntilTick=10000;const int FarShield=Far.FindShip(3)->Shield;Far.AdvanceTicks(1);CHECK(Far.FindShip(3)->Shield==FarShield);
}
void CommandHullAndCivilianEscape()
{
 auto G=New();const int L=Design(G,0,"sh_kommandoschiff",{"el_kommunikation_1","waf_kinetik_1"});const int R=Design(G,1,"sh_org_kokon",{"waf_plasma_1"});Battle(G,L,R);CHECK(G.CommandBonusPercent(0,1)==10);
 auto Civil=New();const int C=Design(Civil,0,"sh_kolonie",{});const int F=Design(Civil,1,"sh_org_kokon",{"waf_plasma_1"});Battle(Civil,C,F);Edit(Civil).Battles.clear();for(auto& S:Edit(Civil).Ships)S.BattleId=0;Civil.AdvanceTicks(1);CHECK(Civil.FindShip(1)->bRetreating);
}
void CloakedShipsCloseAndFight()
{
 auto G=New();const int L=Design(G,0,"sh_schlachtschiff",{"waf_kinetik_1","sch_tarnung_2"});const int R=Design(G,1,"sh_org_weltkoerper",{"waf_plasma_1","sch_tarnung_2"});Battle(G,L,R);
 for(auto& S:Edit(G).Ships){S.bCloaked=true;S.BattleX=S.OwnerEmpireId?5000:-5000;}
 const int Total=G.FindShip(1)->Hull+G.FindShip(2)->Hull;G.AdvanceTicks(120);CHECK(G.FindShip(1)->Hull+G.FindShip(2)->Hull<Total);
}
void ExtraAttackRoundsAndEnemyMorale()
{
 auto A=New();Edit(A).Setup.Seed=41;const int L=Design(A,0,"sh_schlachtschiff",{"waf_kinetik_1"});const int R=Design(A,1,"sh_org_weltkoerper",{"waf_plasma_1"});Battle(A,L,R);Edit(A).Ships[1].DisabledUntilTick=10000;FPaxCampaign B=A;Grant(B,"soz_militaer_4");
 A.AdvanceTicks(7);B.AdvanceTicks(7);
 if(!(B.FindShip(2)->Hull<A.FindShip(2)->Hull))throw std::runtime_error("ExtraAttack A hull="+std::to_string(A.FindShip(2)->Hull)+" B hull="+std::to_string(B.FindShip(2)->Hull)+" A shots="+std::to_string(A.GetLastCombatShotSequence())+" B shots="+std::to_string(B.GetLastCombatShotSequence()));
 CHECK(B.FindShip(2)->Hull<A.FindShip(2)->Hull);
 auto M=A;Grant(M,"soz_militaer_5");Edit(M).Tick=7;Edit(M).Ships[0].CooldownTicks=100;const int Before=M.FindShip(2)->Morale;M.AdvanceTicks(1);CHECK(M.FindShip(2)->Morale<Before);
}
void OrbitOrdersCanBeOverridden()
{
 auto G=New();FPaxCampaignCommand C;C.Kind=EPaxCampaignCommandKind::FleetAssign;C.EmpireId=0;C.DefinitionId=1;C.ShipIds={1};CHECK(G.ApplyCommand(C));C.Kind=EPaxCampaignCommandKind::DefendOrbit;C.PlanetId=11;C.ShipIds.clear();CHECK(G.ApplyCommand(C));CHECK(G.FindShip(1)->DefensePlanetId==11);
 CHECK(G.DoNavigate(0,1,500,-500));G.AdvanceTicks(100);CHECK(G.FindShip(1)->DefensePlanetId==0);CHECK(G.GetFleet(0,1)->DefensePlanetId==0);CHECK(G.FindShip(1)->NavigationPlanetId==0);
}
void LayeredShieldRegenerationAndCloakOffline()
{
 auto G=New(2);const int L=Design(G,0,"sh_kri_urkristall",{"sch_deflektor_2"});const int R=Design(G,1,"sh_schlachtschiff",{});Battle(G,L,R);Edit(G).Ships[0].Shield=0;Edit(G).Tick=7;
 const int64_t Layers=std::max<int64_t>(1,G.GetEffectiveStat(0,"schildSchichten",-1));const int64_t Regen=FPaxResearchCatalog::CombatBudget().ShieldRegenerationPercent+G.GetEffectiveStat(0,"schildRegeneration",-1);
 const int Expected=static_cast<int>(std::min<int64_t>(G.FindShip(1)->MaxShield,G.FindShip(1)->MaxShield*Regen*Layers/100));G.AdvanceTicks(1);CHECK(G.FindShip(1)->Shield==Expected);
 auto C=New();const int CL=Design(C,0,"sh_schlachtschiff",{"sch_deflektor_2","sch_tarnung_4"});const int CR=Design(C,1,"sh_org_kokon",{});Battle(C,CL,CR);C.AdvanceTicks(1);CHECK(C.FindShip(1)->bCloaked);CHECK(C.FindShip(1)->Shield==0);
}
void PredictionAndWarDeclarationMorale()
{
 auto A=New();const int L=Design(A,0,"sh_schlachtschiff",{"waf_kinetik_1"});const int R=Design(A,1,"sh_org_weltkoerper",{});Battle(A,L,R);Edit(A).Ships[1].DisabledUntilTick=10000;auto B=A;Grant(B,"el_ki_9");A.AdvanceTicks(180);B.AdvanceTicks(180);CHECK(B.FindShip(2)->Hull<A.FindShip(2)->Hull);
 auto W=New();Grant(W,"soz_diplomatie_6");Edit(W).Relations[0].Level=EPaxCampaignRelation::Contact;FPaxCampaignCommand C;C.Kind=EPaxCampaignCommandKind::Ability;C.EmpireId=0;C.DefinitionId=8014;C.X=1;CHECK(W.ApplyCommand(C));CHECK(W.FindShip(1)->Morale==90);
}

void CommunicationCoordinationAndCountermeasures()
{
 auto A=New();const int L=Design(A,0,"sh_schlachtschiff",{"waf_kinetik_1"});const int R=Design(A,1,"sh_org_weltkoerper",{});Battle(A,L,R);Edit(A).Ships[1].DisabledUntilTick=10000;auto Coordinated=A;Grant(Coordinated,"el_kommunikation_5");Grant(Coordinated,"el_feuerleitung_6");A.AdvanceTicks(160);Coordinated.AdvanceTicks(160);CHECK(Coordinated.FindShip(2)->Hull<A.FindShip(2)->Hull);
 auto Plain=New();const int PL=Design(Plain,0,"sh_schlachtschiff",{"waf_kinetik_1"});const int PR=Design(Plain,1,"sh_org_weltkoerper",{});Battle(Plain,PL,PR);Edit(Plain).Ships[1].DisabledUntilTick=10000;auto Jammed=Plain;Grant(Jammed,"el_ecm_8",1);Grant(Jammed,"el_ki_5",1);Plain.AdvanceTicks(160);Jammed.AdvanceTicks(160);CHECK(Jammed.FindShip(2)->Hull>Plain.FindShip(2)->Hull);
}
void FighterSquadronsAndNebulaVision()
{
 auto A=New(1);Grant(A,"waf_jaeger_5");const int L=Design(A,0,"sh_org_weltkoerper",{"waf_jaeger_1"});const int R=Design(A,1,"sh_kri_urkristall",{});Battle(A,L,R);Edit(A).Ships[1].DisabledUntilTick=10000;auto B=A;const int Bigger=Design(B,0,"sh_org_weltkoerper",{"waf_jaeger_5"});Edit(B).Ships[0].DesignId=Bigger;Edit(B).Ships[0].DesignRevision=1; A.AdvanceTicks(7);B.AdvanceTicks(7);
 if(!(B.FindShip(2)->Hull<A.FindShip(2)->Hull))throw std::runtime_error("Fighter A hull="+std::to_string(A.FindShip(2)->Hull)+" B hull="+std::to_string(B.FindShip(2)->Hull)+" A shots="+std::to_string(A.GetLastCombatShotSequence())+" B shots="+std::to_string(B.GetLastCombatShotSequence())+" B ammo="+std::to_string(B.FindShip(1)->Ammo));
 CHECK(B.FindShip(2)->Hull<A.FindShip(2)->Hull);CHECK(B.FindShip(1)->Ammo<100);
 auto Fog=New();const int F=Design(Fog,0,"sh_schlachtschiff",{"waf_kinetik_1","sch_tarnung_2"});const int T=Design(Fog,1,"sh_org_weltkoerper",{"sch_tarnung_2"});Grant(Fog,"el_feuerleitung_6");Battle(Fog,F,T);Edit(Fog).Systems[0].NebulaDensity=100;Edit(Fog).Ships[1].DisabledUntilTick=10000;for(auto& S:Edit(Fog).Ships){S.bCloaked=true;S.BattleX=S.OwnerEmpireId?1700:-1700;}
 auto Vision=Fog;Grant(Vision,"el_sensoren_4");Fog.AdvanceTicks(8);Vision.AdvanceTicks(8);CHECK(Vision.FindShip(2)->Hull<Fog.FindShip(2)->Hull);
 FPaxCampaign Saved;CHECK(FPaxCampaign::Deserialize(Vision.Serialize(),Saved));CHECK(Saved.GetState().Systems[0].NebulaDensity==100);CHECK(Saved.StateHash()==Vision.StateHash());
}

void AdaptiveShieldsLearnAndPlanetaryDefenceWorks()
{
 auto A=New();const int L=Design(A,0,"sh_schlachtschiff",{"waf_kinetik_1"});const int R=Design(A,1,"sh_org_weltkoerper",{"sch_deflektor_6"});Battle(A,L,R);Edit(A).Ships[1].DisabledUntilTick=10000;auto B=A;Edit(B).Ships[1].ShieldAdaptationPercent=15; A.AdvanceTicks(7);B.AdvanceTicks(7);
 if(!(B.FindShip(2)->Shield>A.FindShip(2)->Shield))throw std::runtime_error("Adaptive A shield="+std::to_string(A.FindShip(2)->Shield)+"/"+std::to_string(A.FindShip(2)->MaxShield)+" adapt="+std::to_string(A.FindShip(2)->ShieldAdaptationPercent)+" B shield="+std::to_string(B.FindShip(2)->Shield)+"/"+std::to_string(B.FindShip(2)->MaxShield)+" adapt="+std::to_string(B.FindShip(2)->ShieldAdaptationPercent)+" shots="+std::to_string(A.GetLastCombatShotSequence())+" imm="+std::to_string(A.GetEffectiveStat(1,"schildImmunitaet"))+" absorb="+std::to_string(A.GetEffectiveStat(1,"schildAbsorption"))+" regen="+std::to_string(A.GetEffectiveStat(1,"schildRegeneration"))+" layers="+std::to_string(A.GetEffectiveStat(1,"schildSchichten"))+" srcDmg="+std::to_string(A.GetDesignWeaponProfile(*A.FindDesign(A.FindShip(1)->DesignId)).MaximumRange));
 CHECK(A.FindShip(2)->ShieldAdaptationPercent>0);CHECK(B.FindShip(2)->Shield>A.FindShip(2)->Shield);
 auto P=New();const int Defense=P.FindPlanet(11)->Defense;Grant(P,"soz_militaer_2");CHECK(P.FindPlanet(11)->Defense>Defense);
}

void MedicineProtectsBombardedPopulation()
{
 auto A=New();const int D=Design(A,0,"sh_schlachtschiff",{"waf_bombardement_5"});Edit(A).Ships[0].DesignId=D;Edit(A).Ships[0].DesignRevision=1;const int Target=81;Edit(A).Ships[0].SystemId=8;
 for(auto& P:Edit(A).Planets)if(P.Id==Target){P.Population=100;P.Defense=0;P.MaxDefense=0;P.Buildings.clear();}
 auto B=A;Grant(B,"bio_medizin_1",1);FPaxCampaignCommand C;C.Kind=EPaxCampaignCommandKind::Ability;C.EmpireId=0;C.DefinitionId=8007;C.PlanetId=Target;C.ShipId=1;CHECK(A.ApplyCommand(C));CHECK(B.ApplyCommand(C));CHECK(B.FindPlanet(Target)->Population>A.FindPlanet(Target)->Population);
}

void AutonomousShipsFightWithoutCrew()
{
 auto G=New();const int L=Design(G,0,"sh_schlachtschiff",{"waf_kinetik_1"});const int R=Design(G,1,"sh_org_lebensraum",{});Grant(G,"el_ki_7");Battle(G,L,R);Edit(G).Ships[0].Crew=0;Edit(G).Ships[1].DisabledUntilTick=10000;const int Hull=G.FindShip(2)->Hull;G.AdvanceTicks(16);CHECK(G.FindShip(2)->Hull<Hull);
}

void PlanetSiegeResolvesInRealTime()
{
 FPaxCampaignSetup Setup;
 Setup.bExpandedCatalog=true;
 Setup.PhysicalWorldVersion=1;
 Setup.CombatFeedbackVersion=1;
 Setup.ResearchPacingVersion=1;
 Setup.PlayerRace=*FPaxCampaignCatalog::RacePreset(2);
 FPaxCampaign Game;
 CHECK(Game.NewGame(Setup));
 CHECK(Game.SetEmpireAI(1,false));
 const int Target=82;
 const int DesignId=Design(Game,0,"sh_schlachtschiff",{"waf_bombardement_5","soz_militaer_3"});
 auto& Ships=Edit(Game).Ships;
 Ships[0].DesignId=DesignId;
 Ships[0].MaxHull=Ships[0].Hull=Game.GetDesignHull(*Game.FindDesign(DesignId));
 const auto Neighbors=Game.GetNeighborSystemIds(8);
 CHECK(!Neighbors.empty());
 Ships[0].SystemId=Neighbors.front();
 for(auto& Ship:Ships)if(Ship.OwnerEmpireId==1)Ship.SystemId=7;
 auto& Planets=Edit(Game).Planets;
 const auto Planet=std::find_if(Planets.begin(),Planets.end(),[Target](const auto& P){return P.Id==Target;});
 CHECK(Planet!=Planets.end()&&Planet->OwnerEmpireId==1);
 Planet->Defense=Planet->MaxDefense=120;
 FPaxCampaignCommand Order;
 Order.Kind=EPaxCampaignCommandKind::SiegePlanet;
 Order.PlanetId=Target;
 Order.ShipId=1;
 CHECK(Game.CanCommand(Order));
 CHECK(Game.ApplyCommand(Order));
 CHECK(Game.FindShip(1)->bSiegeOrder);
 CHECK(Game.FindShip(1)->TransitTicks>0);
 CHECK(Game.FindPlanet(Target)->Defense==120);
 FPaxCampaign Loaded;
 CHECK(FPaxCampaign::Deserialize(Game.Serialize(),Loaded));
 CHECK(Loaded.FindShip(1)->bSiegeOrder);
 CHECK(Game.StateHash()==Loaded.StateHash());
 Loaded.AdvanceTicks(Loaded.FindShip(1)->TransitTicks-1);
 CHECK(Loaded.FindShip(1)->TransitTicks==1);
 CHECK(Loaded.FindPlanet(Target)->Defense==120);
 bool Bombarded=false;
 for(int I=0;I<600 && Loaded.FindPlanet(Target)->OwnerEmpireId==1;++I)
 {
  Loaded.AdvanceTicks(1);
  if(Loaded.FindPlanet(Target)->Defense<120 && Loaded.FindPlanet(Target)->OwnerEmpireId==1)Bombarded=true;
 }
 CHECK(Bombarded);
 CHECK(Loaded.FindPlanet(Target)->OwnerEmpireId==0);
 CHECK(!Loaded.FindShip(1)->bSiegeOrder);
 CHECK(Loaded.ValidateState());
}

void DirectBattleOrdersReplaceEarlierOrders()
{
 auto G=New();
 CHECK(G.EnableFreeTravel());
 const int PlayerDesign=Design(G,0,"sh_schlachtschiff",{"waf_kinetik_1"});
 const int EnemyDesign=Design(G,1,"sh_org_lebensraum",{});
 Battle(G,PlayerDesign,EnemyDesign);
 CHECK(G.DoBattleMove(0,1,-1600,2000));
 CHECK(G.FindShip(1)->bManualBattleMove);
 CHECK(!G.DoTarget(0,1,1));
 CHECK(G.FindShip(1)->bManualBattleMove);
 CHECK(G.DoTarget(0,1,2));
 CHECK(!G.FindShip(1)->bManualBattleMove);
 CHECK(G.FindShip(1)->TargetShipId==2);
 CHECK(G.FindShip(2)->BattleX==500);
 CHECK(G.DoRetreat(0,1));
 CHECK(!G.DoTarget(0,1,2));
 CHECK(!G.DoBattleMove(0,1,0,0));
 CHECK(G.FindShip(1)->bRetreating);
}

void LandingCanBeAbortedAndPersistsOnSave()
{
 FPaxCampaignSetup Setup;
 Setup.bExpandedCatalog=true;
 Setup.PhysicalWorldVersion=1;
 Setup.CombatFeedbackVersion=1;
 Setup.ResearchPacingVersion=1;
 Setup.FreeTravelVersion=1;
 Setup.PlayerRace=*FPaxCampaignCatalog::RacePreset(2);
 FPaxCampaign Game;
 CHECK(Game.NewGame(Setup));
 CHECK(Game.SetEmpireAI(1,false));
 const int DesignId=Design(Game,0,"sh_schlachtschiff",{"soz_militaer_3"});
 auto& State=Edit(Game);
 const auto Opponent=std::find_if(State.Planets.begin(),State.Planets.end(),[](const auto& P){return P.OwnerEmpireId==1;});
 CHECK(Opponent!=State.Planets.end());
 const int Target=Opponent->Id;
 auto& Ship=State.Ships.front();
 Ship.DesignId=DesignId;
 Ship.Hull=Ship.MaxHull=Game.GetDesignHull(*Game.FindDesign(DesignId));
 Ship.Shield=Ship.MaxShield=Game.GetDesignShield(*Game.FindDesign(DesignId));
 Ship.SystemId=Game.FindPlanet(Target)->SystemId;
 Ship.NavigationPlanetId=Target;
 Ship.OrderKind=EPaxCampaignOrderKind::Navigate;
 Ship.bNavigationArrived=true;
 for(auto& Other:State.Ships)if(Other.OwnerEmpireId==1)Other.SystemId=7;
 for(auto& Planet:State.Planets)if(Planet.Id==Target)Planet.Defense=Planet.MaxDefense=1;

 FPaxCampaignCommand Land;
 Land.Kind=EPaxCampaignCommandKind::Ability;
 Land.DefinitionId=8019;
 Land.PlanetId=Target;
 Land.ShipId=Ship.Id;
 const int Energy=Game.FindEmpire(0)->Stock.Energy;
 if(const auto Result=Game.ApplyCommand(Land);!Result)throw std::runtime_error(Result.Message);
 const uint64_t Deadline=Game.FindShip(Ship.Id)->PlanetLandingCompleteTick;
 CHECK(Deadline>Game.GetState().Tick+1);
 CHECK(Game.FindPlanet(Target)->OwnerEmpireId==1);
 CHECK(Game.FindEmpire(0)->Stock.Energy==Energy);
 const auto Hash=Game.StateHash();
 CHECK(!Game.ApplyCommand(Land));
 CHECK(Game.StateHash()==Hash);
 FPaxCampaign Continuing;
 CHECK(FPaxCampaign::Deserialize(Game.Serialize(),Continuing));
 CHECK(Continuing.StateHash()==Hash);
 Game.AdvanceTicks(1);
 CHECK(Game.DoNavigate(0,Ship.Id,-4000,1000,0,Ship.SystemId));
 CHECK(Game.FindShip(Ship.Id)->PlanetLandingCompleteTick==0);
 Game.AdvanceTicks(static_cast<uint32_t>(Deadline));
 CHECK(Game.FindPlanet(Target)->OwnerEmpireId==1);
 Continuing.AdvanceTicks(static_cast<uint32_t>(Deadline-1));
 CHECK(Continuing.FindPlanet(Target)->OwnerEmpireId==1);
 Continuing.AdvanceTicks(1);
 CHECK(Continuing.FindPlanet(Target)->OwnerEmpireId==0);
 CHECK(Continuing.FindShip(Land.ShipId)->PlanetLandingCompleteTick==0);
 CHECK(Continuing.ValidateState());
}

void BombardmentIsIndependentAndDefensesReturnFire()
{
 FPaxCampaignSetup Setup;
 Setup.bExpandedCatalog=true;
 Setup.PhysicalWorldVersion=Setup.CombatFeedbackVersion=Setup.ResearchPacingVersion=Setup.FreeTravelVersion=1;
 Setup.PlayerRace=*FPaxCampaignCatalog::RacePreset(2);
 FPaxCampaign Game;
 CHECK(Game.NewGame(Setup));
 CHECK(Game.SetEmpireAI(1,false));
 const int DesignId=Design(Game,0,"sh_schlachtschiff",{"waf_bombardement_5"});
 auto& State=Edit(Game);
 const auto Opponent=std::find_if(State.Planets.begin(),State.Planets.end(),[](const auto& P){return P.OwnerEmpireId==1;});
 CHECK(Opponent!=State.Planets.end());
 const int Target=Opponent->Id;
 const int System=Game.FindPlanet(Target)->SystemId;
 for(auto& Ship:State.Ships)
 {
  if(Ship.OwnerEmpireId!=0){Ship.SystemId=7;continue;}
  Ship.DesignId=DesignId;
  Ship.Hull=Ship.MaxHull=Game.GetDesignHull(*Game.FindDesign(DesignId));
  Ship.Shield=Ship.MaxShield=Game.GetDesignShield(*Game.FindDesign(DesignId));
  Ship.SystemId=System;
  Ship.NavigationPlanetId=Target;
  Ship.OrderKind=EPaxCampaignOrderKind::Navigate;
  Ship.bNavigationArrived=Ship.bSiegeOrder=true;
  Ship.PlanetFireReadyTick=16;
 }
 for(auto& Planet:State.Planets)if(Planet.Id==Target)Planet.Defense=Planet.MaxDefense=2000;
 State.Empires.front().AbilityReadyTick=500;
 const int Integrity=State.Ships[0].Hull+State.Ships[0].Shield;
 Game.AdvanceTicks(12);
 CHECK(State.Ships[0].Hull+State.Ships[0].Shield<Integrity);
 for(auto& Ship:State.Ships)if(Ship.OwnerEmpireId==0)Ship.bSiegeOrder=false;
 Game.AdvanceTicks(4);

 FPaxCampaignCommand Fire;
 Fire.Kind=EPaxCampaignCommandKind::Ability;
 Fire.DefinitionId=8007;
 Fire.PlanetId=Target;
 Fire.ShipId=State.Ships[0].Id;
 if(const auto Result=Game.ApplyCommand(Fire);!Result)throw std::runtime_error(Result.Message);
 CHECK(!Game.ApplyCommand(Fire));
 Fire.ShipId=State.Ships[1].Id;
 if(const auto Result=Game.ApplyCommand(Fire);!Result)throw std::runtime_error(Result.Message);
 CHECK(State.Empires.front().AbilityReadyTick==500);
 CHECK(State.Ships[0].PlanetFireReadyTick==State.Tick+40);
 CHECK(State.Ships[1].PlanetFireReadyTick==State.Tick+40);
 CHECK(Game.ValidateState());
}

FPaxCampaign AssaultFixture(bool RangeTactics = true)
{
 FPaxCampaignSetup Setup;
 Setup.bExpandedCatalog = true;
 Setup.PhysicalWorldVersion = Setup.CombatFeedbackVersion = Setup.ResearchPacingVersion = Setup.FreeTravelVersion = 1;
 Setup.RangeTacticsVersion = RangeTactics ? 1 : 0;
 Setup.PlayerRace = *FPaxCampaignCatalog::RacePreset(2);
 FPaxCampaign Game;
 CHECK(Game.NewGame(Setup));
 CHECK(Game.SetEmpireAI(1,false));
 const int DesignId = Design(Game,0,"sh_schlachtschiff",{"waf_bombardement_3","soz_militaer_3"});
 auto& State = Edit(Game);
 const auto Planet = std::find_if(State.Planets.begin(),State.Planets.end(),[](const auto& P){return P.OwnerEmpireId == 1;});
 CHECK(Planet != State.Planets.end());
 Grant(Game,"soz_militaer_2",1);
 Planet->Buildings.push_back({2133,1});
 Game.InvalidateDerivedStats();
 CHECK(Planet->Defense > 20);
 for(auto& Ship : State.Ships)
 {
  if(Ship.OwnerEmpireId != 0){Ship.SystemId = 7;continue;}
  Ship.DesignId = DesignId;
  Ship.Hull = Ship.MaxHull = Game.GetDesignHull(*Game.FindDesign(DesignId));
  Ship.Shield = Ship.MaxShield = Game.GetDesignShield(*Game.FindDesign(DesignId));
  Ship.SystemId = Planet->SystemId;
  Ship.NavigationPlanetId = Planet->Id;
  Ship.OrderKind = EPaxCampaignOrderKind::Navigate;
  Ship.bNavigationArrived = true;
 }
 CHECK(Game.ValidateState());
 return Game;
}

void RetreatFromPlanetAssaultKeepsTheOrbit()
{
 auto Game = AssaultFixture();
 const int ShipId = Game.GetState().Ships.front().Id;
 const int Target = Game.FindShip(ShipId)->NavigationPlanetId;
 const int System = Game.FindShip(ShipId)->SystemId;
 auto& Planets = Edit(Game).Planets;
 std::find_if(Planets.begin(),Planets.end(),[Target](const auto& P){return P.Id == Target;})->Defense = 1;

 FPaxCampaignCommand Fire;
 Fire.Kind = EPaxCampaignCommandKind::Ability;
 Fire.DefinitionId = 8007;
 Fire.ShipId = ShipId;
 Fire.PlanetId = Target;
 CHECK(Game.ApplyCommand(Fire));
 FPaxCampaignCommand Land = Fire;
 Land.DefinitionId = 8019;
 CHECK(Game.ApplyCommand(Land));
 const uint64_t Deadline = Game.FindShip(ShipId)->PlanetLandingCompleteTick;
 const uint64_t WeaponReady = Game.FindShip(ShipId)->PlanetFireReadyTick;
 CHECK(Deadline > 0 && WeaponReady > 0);
 const auto LandingHash = Game.StateHash();

 FPaxCampaignCommand Stop;
 Stop.Kind = EPaxCampaignCommandKind::CeasePlanetAssault;
 Stop.ShipId = ShipId;
 Stop.PlanetId = Target;
 CHECK(Game.CanCommand(Stop));
 CHECK(Game.StateHash() == LandingHash);

 FPaxCampaignCommand Invalid = Stop;
 Invalid.EmpireId = 1;
 CHECK(!Game.CanCommand(Invalid));
 CHECK(!Game.ApplyCommand(Invalid));
 Invalid = Stop;
 Invalid.ShipIds = {ShipId};
 CHECK(!Game.CanCommand(Invalid));
 CHECK(!Game.ApplyCommand(Invalid));
 Invalid = Stop;
 Invalid.PlanetId = 11;
 CHECK(!Game.CanCommand(Invalid));
 CHECK(!Game.ApplyCommand(Invalid));
 CHECK(Game.StateHash() == LandingHash);

 const auto AnotherShip = Game.GetState().Ships[1];
 const auto Stock = Game.FindEmpire(0)->Stock;
 CHECK(Game.ApplyCommand(Stop));
 const auto* Ship = Game.FindShip(ShipId);
 CHECK(Ship->OrderKind == EPaxCampaignOrderKind::Navigate);
 CHECK(Ship->NavigationPlanetId == Target && Ship->bNavigationArrived && Ship->SystemId == System);
 CHECK(Ship->PlanetLandingCompleteTick == 0 && !Ship->bSiegeOrder);
 CHECK(Ship->PlanetFireReadyTick == WeaponReady);
 CHECK(Game.GetState().Tick == 0);
 CHECK(Game.FindShip(AnotherShip.Id)->NavigationPlanetId == AnotherShip.NavigationPlanetId);
 CHECK(Game.FindShip(AnotherShip.Id)->PlanetLandingCompleteTick == AnotherShip.PlanetLandingCompleteTick);
 CHECK(Game.FindEmpire(0)->Stock.Energy == Stock.Energy);
 CHECK(Game.FindEmpire(0)->Stock.Alloys == Stock.Alloys);
 CHECK(Game.FindEmpire(0)->Stock.Influence == Stock.Influence);
 CHECK(!Game.ApplyCommand(Stop));

 FPaxCampaign Reloaded;
 CHECK(FPaxCampaign::Deserialize(Game.Serialize(),Reloaded));
 CHECK(Game.StateHash() == Reloaded.StateHash());
 Game.AdvanceTicks(static_cast<uint32_t>(Deadline + 1));
 Reloaded.AdvanceTicks(static_cast<uint32_t>(Deadline + 1));
 CHECK(Game.StateHash() == Reloaded.StateHash());
 CHECK(Game.FindPlanet(Target)->OwnerEmpireId == 1);
 CHECK(Game.FindShip(ShipId)->NavigationPlanetId == Target && Game.FindShip(ShipId)->bNavigationArrived);
}

void RepeatedPlanetAssaultPreservesAnExistingCourseAndLanding()
{
 auto Game = AssaultFixture();
 const int ShipId = Game.GetState().Ships.front().Id;
 const int Target = Game.FindShip(ShipId)->NavigationPlanetId;
 const int System = Game.FindShip(ShipId)->SystemId;
 const auto Neighbors = Game.GetNeighborSystemIds(System);
 CHECK(!Neighbors.empty());
 auto& Ship = Edit(Game).Ships.front();
 Ship.SystemId = Neighbors.front();
 Ship.NavigationPlanetId = 0;
 Ship.bNavigationArrived = false;
 Ship.OrderKind = EPaxCampaignOrderKind::None;

 FPaxCampaignCommand Siege;
 Siege.Kind = EPaxCampaignCommandKind::SiegePlanet;
 Siege.ShipId = ShipId;
 Siege.PlanetId = Target;
 CHECK(Game.ApplyCommand(Siege));
 const int Transit = Game.FindShip(ShipId)->TransitTicks;
 CHECK(Transit > 1);
 const auto InTransit = Game.StateHash();
 CHECK(Game.CanCommand(Siege));
 CHECK(Game.ApplyCommand(Siege));
 CHECK(Game.StateHash() == InTransit);

 FPaxCampaign Aborted = Game;
 FPaxCampaignCommand Stop = Siege;
 Stop.Kind = EPaxCampaignCommandKind::CeasePlanetAssault;
 CHECK(Aborted.ApplyCommand(Stop));
 CHECK(!Aborted.FindShip(ShipId)->bSiegeOrder);
 CHECK(Aborted.FindShip(ShipId)->TransitTicks == Transit);
 CHECK(Aborted.FindShip(ShipId)->NavigationPlanetId == Target);
 CHECK(Aborted.FindShip(ShipId)->DestinationSystemId == System);

 for(auto& P : Edit(Game).Planets) if(P.Id == Target) P.Defense = 0;
 for(int I = 0; I < 600 && !Game.FindShip(ShipId)->PlanetLandingCompleteTick; ++I)
  Game.AdvanceTicks(1);
 const auto Deadline = Game.FindShip(ShipId)->PlanetLandingCompleteTick;
 CHECK(Deadline > Game.GetState().Tick);
 const auto LandingHash = Game.StateHash();
 Siege.ShipIds = {ShipId};
 CHECK(Game.CanCommand(Siege));
 CHECK(Game.ApplyCommand(Siege));
 CHECK(Game.StateHash() == LandingHash);
 CHECK(Game.FindShip(ShipId)->PlanetLandingCompleteTick == Deadline);
 CHECK(Game.FindShip(ShipId)->bSiegeOrder);
}

void ManualBombardmentExposesOnlyTheFiringShipForOneCooldown()
{
 for(bool RangeTactics : {true,false})
 {
  auto Game = AssaultFixture(RangeTactics);
  const int ShipId = Game.GetState().Ships.front().Id;
  const int BystanderId = Game.GetState().Ships[1].Id;
  const int Target = Game.FindShip(ShipId)->NavigationPlanetId;
  const auto Integrity = [&Game](int Id) { const auto* Ship = Game.FindShip(Id); return Ship->Hull + Ship->Shield; };
  const int Before = Integrity(ShipId);
  const int BystanderBefore = Integrity(BystanderId);
  const int OriginalDefense = Game.FindPlanet(Target)->Defense;

  FPaxCampaignCommand Fire;
  Fire.Kind = EPaxCampaignCommandKind::Ability;
  Fire.DefinitionId = 8007;
  Fire.ShipId = ShipId;
  Fire.PlanetId = Target;
  CHECK(Game.ApplyCommand(Fire));
  CHECK(!Game.FindShip(ShipId)->bSiegeOrder);
  const auto WeaponReady = Game.FindShip(ShipId)->PlanetFireReadyTick;
  const int RemainingDefense = Game.FindPlanet(Target)->Defense;
  if (!(WeaponReady > 12 && RemainingDefense > 0 && RemainingDefense < OriginalDefense))
   throw std::runtime_error("expected damage and active cooldown, defense=" + std::to_string(RemainingDefense) + " cooldown=" + std::to_string(WeaponReady) + " profile=" + std::to_string(RangeTactics));
  CHECK(Integrity(ShipId) == Before);

  FPaxCampaign Reloaded;
  CHECK(FPaxCampaign::Deserialize(Game.Serialize(),Reloaded));
  Game.AdvanceTicks(static_cast<uint32_t>(WeaponReady));
  Reloaded.AdvanceTicks(static_cast<uint32_t>(WeaponReady));
  CHECK(Game.StateHash() == Reloaded.StateHash());
  CHECK(RangeTactics ? Integrity(ShipId) < Before : Integrity(ShipId) == Before);
  CHECK(Integrity(BystanderId) == BystanderBefore);
  CHECK(Game.FindPlanet(Target)->Defense == RemainingDefense);
  CHECK(!Game.FindShip(ShipId)->PlanetLandingCompleteTick);
  const int After = Integrity(ShipId);
  Game.AdvanceTicks(26);
  CHECK(Integrity(ShipId) == After);
  CHECK(Integrity(BystanderId) == BystanderBefore);
  CHECK(Game.FindPlanet(Target)->Defense == RemainingDefense);
  CHECK(!Game.FindShip(ShipId)->bSiegeOrder && !Game.FindShip(ShipId)->PlanetLandingCompleteTick);
  CHECK(Game.ValidateState());
 }
}

}
int main(){int Fail=0;const std::vector<std::pair<const char*,std::function<void()>>> Tests={{"secondary targets respect shields and range",SecondaryTargetsKeepDefences},{"command hull and civilian escape",CommandHullAndCivilianEscape},{"cloaked ships close and fight",CloakedShipsCloseAndFight},{"extra attack rounds and enemy morale",ExtraAttackRoundsAndEnemyMorale},{"explicit movement overrides defence orbit",OrbitOrdersCanBeOverridden},{"layered shield regeneration and cloak offline",LayeredShieldRegenerationAndCloakOffline},{"prediction and war declaration morale",PredictionAndWarDeclarationMorale},{"communication coordination and countermeasures",CommunicationCoordinationAndCountermeasures},{"fighter squadrons and nebula vision",FighterSquadronsAndNebulaVision},{"adaptive shields and planetary defence",AdaptiveShieldsLearnAndPlanetaryDefenceWorks},{"medicine protects bombarded population",MedicineProtectsBombardedPopulation},{"autonomous ships operate without crew",AutonomousShipsFightWithoutCrew},{"planet siege resolves after orbit approach",PlanetSiegeResolvesInRealTime},{"direct battle order overrides movement",DirectBattleOrdersReplaceEarlierOrders},{"staged landing persists and can be aborted",LandingCanBeAbortedAndPersistsOnSave},{"orbital guns and independent bombardment",BombardmentIsIndependentAndDefensesReturnFire},{"ceasing planetary assault preserves active orbit and weapon cooldown",RetreatFromPlanetAssaultKeepsTheOrbit},{"same planet assault preserves underway and landing orders",RepeatedPlanetAssaultPreservesAnExistingCourseAndLanding},{"a manual salvo exposes only its ship for one cooldown",ManualBombardmentExposesOnlyTheFiringShipForOneCooldown}};for(const auto& T:Tests)try{T.second();std::cout<<"PASS "<<T.first<<'\n';}catch(const std::exception& E){++Fail;std::cerr<<"FAIL "<<T.first<<": "<<E.what()<<'\n';}return Fail?1:0;}


