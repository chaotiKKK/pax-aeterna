#include "FPaxCampaign.h"
#include <algorithm>
#include <functional>
#include <iostream>
#include <map>
#include <set>
#include <stdexcept>
#include "CampaignV2Fixture.inc"
#define CHECK(V) do{if(!(V))throw std::runtime_error(#V);}while(false)
namespace {
int Tech(const char* K){const auto* T=FPaxResearchCatalog::TechByKey(K);CHECK(T);return T->Id;}
int Building(const char* K){const auto* B=FPaxResearchCatalog::BuildingByKey(K);CHECK(B);return B->Id;}
FPaxCampaign New(){FPaxCampaign G;FPaxCampaignSetup S;S.bExpandedCatalog=true;S.VisualStyle=2;CHECK(G.NewGame(S));CHECK(G.SetEmpireAI(1,false));return G;}
FPaxCampaignState& Mutable(FPaxCampaign& G){return const_cast<FPaxCampaignState&>(G.GetState());}
void AllTech(FPaxCampaign& G){for(auto& E:Mutable(G).Empires){E.CompletedTechIds.clear();for(int Id:FPaxResearchCatalog::TopologicalTechIds()){const auto* T=FPaxResearchCatalog::Tech(Id);if(T->RaceKey.empty()||T->RaceKey==G.GetEmpireRaceKey(E.Id))E.CompletedTechIds.push_back(Id);}E.ResearchProjects.clear();E.ResearchTechId=E.ResearchProgress=0;E.bResearchPaused=false;}G.InvalidateDerivedStats();}
void StartAndClock()
{
 auto G=New();CHECK(G.ValidateState());CHECK(G.GetResearchRateFPPerMinute(0)==1200);
 const int T=Tech("ind_bergbau_1");CHECK(G.DoResearch(0,T));const int64_t Goal=G.GetResearchCostFP(0,T)*24000ll;
 G.AdvanceTicks(599);CHECK(G.GetResearchWork(0,T)==599*480ll);CHECK(!G.HasTech(0,T));
 CHECK(G.GetResearchEtaTicks(0)==(Goal-599*480+479)/480);
 G.AdvanceTicks(1);CHECK(G.GetResearchWork(0,T)==12*24000ll);CHECK(G.ValidateState());
}
void SwitchAndPause()
{
 auto G=New();const int A=Tech("ind_bergbau_1"),B=Tech("ind_fertigung_1");CHECK(G.DoResearch(0,A));G.AdvanceTicks(3);const auto Work=G.GetResearchWork(0,A);
 CHECK(G.DoResearch(0,B));G.AdvanceTicks(7);CHECK(G.GetResearchWork(0,A)==Work);CHECK(G.DoResearch(0,A));CHECK(G.GetResearchWork(0,A)==Work);
 FPaxCampaignCommand C;C.Kind=EPaxCampaignCommandKind::ResearchControl;C.X=0;CHECK(G.ApplyCommand(C));const auto H=G.StateHash();CHECK(!G.ApplyCommand(C));CHECK(G.StateHash()==H);
 G.AdvanceTicks(250);CHECK(G.GetResearchWork(0,A)==Work);CHECK(G.GetResearchEtaTicks(0)==-1);C.X=1;CHECK(G.ApplyCommand(C));G.AdvanceTicks(1);CHECK(G.GetResearchWork(0,A)==Work+480);
 C.X=2;CHECK(G.ApplyCommand(C));CHECK(G.FindEmpire(0)->ResearchTechId==0);CHECK(G.DoResearch(0,A));CHECK(G.GetResearchWork(0,A)==Work+480);CHECK(G.ValidateState());
}
void OpeningResearchPaceAndSave()
{
 for(int Preset=2;Preset<=4;++Preset)
 {
  FPaxCampaignSetup Setup;
  Setup.bExpandedCatalog=true;
  Setup.PhysicalWorldVersion=1;
  Setup.CombatFeedbackVersion=1;
  Setup.PlayerRace=*FPaxCampaignCatalog::RacePreset(Preset);
  FPaxCampaign Legacy;
  CHECK(Legacy.NewGame(Setup));
  const auto LegacyBytes=Legacy.Serialize();
  CHECK(LegacyBytes.at(8)==FPaxCampaign::CombatTelemetryFormatVersion);

  Setup.ResearchPacingVersion=1;
  FPaxCampaign Game;
  CHECK(Game.NewGame(Setup));
  CHECK(Game.SetEmpireAI(1,false));
  CHECK(Game.GetResearchRateFPPerMinute(0)==4*Legacy.GetResearchRateFPPerMinute(0));
  CHECK(Game.GetResearchRateFPPerMinute(1)==4*Legacy.GetResearchRateFPPerMinute(1));
  const int Project=Tech("ind_bergbau_1");
  CHECK(Game.DoResearch(0,Project));
  const auto Eta=Game.GetResearchEtaTicks(0);
  CHECK(Eta>0 && Eta<=1200);
  Game.AdvanceTicks(static_cast<uint32_t>(Eta-1));
  CHECK(!Game.HasTech(0,Project));
  CHECK(Game.GetResearchEtaTicks(0)==1);
  const auto Bytes=Game.Serialize();
  CHECK(Bytes.at(8)==FPaxCampaign::CombatTelemetryFormatVersion);
  FPaxCampaign Loaded;
  CHECK(FPaxCampaign::Deserialize(Bytes,Loaded));
  CHECK(Loaded.GetState().Setup.ResearchPacingVersion==1);
  CHECK(Loaded.StateHash()==Game.StateHash());
  Loaded.AdvanceTicks(1);
  Game.AdvanceTicks(1);
  CHECK(Game.HasTech(0,Project));
  CHECK((Game.FindEmpire(0)->OpeningMilestones&OpeningResearch)!=0);
  CHECK(Game.StateHash()==Loaded.StateHash());

  CHECK(FPaxCampaign::Deserialize(LegacyBytes,Loaded));
  CHECK(Loaded.GetState().Setup.ResearchPacingVersion==0);
  CHECK(Loaded.Serialize()==LegacyBytes);
  CHECK(Loaded.GetResearchRateFPPerMinute(0)==Legacy.GetResearchRateFPPerMinute(0));
  Setup.ResearchPacingVersion=2;
  CHECK(!Loaded.NewGame(Setup));
  CHECK(Loaded.Serialize()==LegacyBytes);
 }
}
void OpeningCanBePlayedWithRealCommands()
{
 for(int Preset=2;Preset<=4;++Preset)
 {
  FPaxCampaignSetup Setup;
  Setup.bExpandedCatalog=true;
  Setup.PhysicalWorldVersion=1;
  Setup.CombatFeedbackVersion=1;
  Setup.ResearchPacingVersion=1;
  Setup.PlayerRace=*FPaxCampaignCatalog::RacePreset(Preset);
  FPaxCampaign Game;
  CHECK(Game.NewGame(Setup));
  CHECK(Game.SetEmpireAI(1,false));
  CHECK(Game.FindEmpire(0)->OpeningMilestones==0);
  const auto& State=Game.GetState();
  const auto Home=std::find_if(State.Planets.begin(),State.Planets.end(),[](const auto& P){return P.OwnerEmpireId==0;});
  CHECK(Home!=State.Planets.end());
  const int HomeId=Home->Id;
  const int HomeSystem=Home->SystemId;
  const int Yard=Building("pb_werft_1");
  CHECK(Game.DoBuilding(0,HomeId,Yard));
  CHECK(!Game.HasShipyard(0,HomeId));
  Game.AdvanceTicks(300);
  CHECK(Game.HasShipyard(0,HomeId));
  CHECK((Game.FindEmpire(0)->OpeningMilestones&OpeningShip)==0);

  const auto Design=*Game.FindDesign(Game.FindShip(1)->DesignId,1);
  const auto Saved=Game.DoDesign(0,"Grenzpatrouille",Design.HullId,Design.CoreId,Design.ModuleIds);
  CHECK(Saved);
  const int ShipId=State.NextShipId;
  CHECK(Game.DoShip(0,HomeId,Saved.EntityId));
  CHECK(!Game.FindShip(ShipId));
  Game.AdvanceTicks(350);
  CHECK(Game.FindShip(ShipId));
  CHECK((Game.FindEmpire(0)->OpeningMilestones&OpeningShip)!=0);
  const auto Neighbors=Game.GetNeighborSystemIds(HomeSystem);
  auto Destination=std::find_if(Neighbors.begin(),Neighbors.end(),[&](int Id){return Id!=8 && Game.CanMove(0,ShipId,Id).Ok();});
  CHECK(Destination!=Neighbors.end());
  FPaxCampaignCommand Move;
  Move.Kind=EPaxCampaignCommandKind::Navigate;
  Move.DestinationSystemId=*Destination;
  Move.ShipIds={ShipId};
  Move.X=500;
  Move.Y=-300;
  CHECK(Game.ApplyCommand(Move));
  CHECK(Game.FindShip(ShipId)->TransitTicks>0);
  Game.AdvanceTicks(Game.FindShip(ShipId)->TransitTicks+120);
  CHECK(Game.FindShip(ShipId)->SystemId==*Destination);
  CHECK(Game.FindShip(ShipId)->LocalX==500 && Game.FindShip(ShipId)->LocalY==-300);

  int ColonyId=0;
  for(const auto& P:Game.GetState().Planets)
   if(Game.CanColonize(0,P.Id,2)){ColonyId=P.Id;break;}
  CHECK(ColonyId>0);
  CHECK(Game.DoColonize(0,ColonyId,2));
  CHECK(Game.FindPlanet(ColonyId)->OwnerEmpireId==0);
  CHECK(Game.FindShip(2)->Hull==0);
  CHECK((Game.FindEmpire(0)->OpeningMilestones&OpeningColony)!=0);
  CHECK(Game.ValidateState());
 }
}
void GatesAndAggregation()
{
 auto G=New();const auto H=G.StateHash();CHECK(!G.DoResearch(0,Tech("waf_laser_4")));CHECK(G.StateHash()==H);
 AllTech(G);
 CHECK(G.GetEffectiveStat(0,"wachstum")==125);CHECK(G.GetEffectiveStat(0,"unruhe")==-60);CHECK(G.GetEffectiveStat(0,"energieEffizienz")==70);
 CHECK(G.GetEffectiveStat(0,"moral")==-15);CHECK(G.GetEffectiveStat(0,"systemSlots")==4);CHECK(G.GetEffectiveStat(0,"treibstoffVerbrauch")==-40);
 CHECK(G.GetEffectiveStat(0,"korruption")==-100);CHECK(G.GetEffectiveStat(0,"forschungBonus")==60);CHECK(G.GetEffectiveStat(0,"baukostenReduktion")==65);
 CHECK(G.GetEffectiveStat(0,"bauzeitReduktion")==50);CHECK(G.GetEffectiveStat(0,"trefferchance")==80);CHECK(G.GetEffectiveStat(0,"schildDurchdringung")==19);
 CHECK(G.GetEffectiveStat(0,"panzerDurchdringung")==70);CHECK(G.GetEffectiveStat(0,"laserSchaden")==148);CHECK(G.GetEffectiveStat(0,"gedankenkontrolle")==1);
 CHECK(G.ValidateState());
}
void FractionalSave()
{
 auto G=New();const int T=Tech("ind_bergbau_1");CHECK(G.DoResearch(0,T));G.AdvanceTicks(7);const auto Bytes=G.Serialize();FPaxCampaign L;CHECK(FPaxCampaign::Deserialize(Bytes,L));CHECK(L.StateHash()==G.StateHash());
 CHECK(L.GetState().Setup.VisualStyle==2);CHECK(L.GetResearchWork(0,T)==7*480ll);G.AdvanceTicks(173);for(int I=0;I<173;++I)L.AdvanceTicks(1);CHECK(L.StateHash()==G.StateHash());
 auto Bad=Bytes;Bad[8]=99;const auto Before=L.StateHash();CHECK(!FPaxCampaign::Deserialize(Bad,L));CHECK(Before==L.StateHash());
}
void CatalogUnlocksAndEconomy()
{
 auto G=New();const int Home=11,Yard=Building("pb_werft_1");CHECK(G.CanBuilding(0,Home,Yard));CHECK(G.DoBuilding(0,Home,Yard));CHECK(!G.HasShipyard(0,Home));
 G.AdvanceTicks(300);CHECK(G.HasShipyard(0,Home));CHECK(G.ValidateState());
 AllTech(G);auto& S=Mutable(G);S.Empires[0].Stock={10000000,10000000,10000000,0};
 for(const auto& H:FPaxResearchCatalog::Hulls())CHECK(FPaxCampaignCatalog::Hull(H.Id));
 for(const auto& B:FPaxResearchCatalog::Buildings())CHECK(FPaxCampaignCatalog::Building(B.Id));
 const auto* H=FPaxResearchCatalog::HullByKey("sh_kri_urkristall");CHECK(H);const int Core=10000+Tech("energie_reaktor_8"),Weapon=20000+Tech("waf_laser_8");
 CHECK(G.CanDesign(0,"Forty modules",H->Id,Core,std::vector<int32_t>(40,Weapon)));CHECK(!G.CanDesign(0,"Too many",H->Id,Core,std::vector<int32_t>(65,Weapon)));
 CHECK(G.DoDesign(0,"Forty modules",H->Id,Core,std::vector<int32_t>(40,Weapon)));CHECK(!G.CanShip(0,Home,S.Designs.back().Id));
 const auto Cost=G.GetBuildingCost(0,Home,Building("pb_mine_1"));CHECK(Cost.Alloys==35);CHECK(G.DoBuilding(0,Home,Building("pb_mine_1")));G.AdvanceTicks(1000);
 Mutable(G).Empires[0].Stock.Alloys=0;const auto Alloys=G.FindEmpire(0)->Stock.Alloys;G.AdvanceTicks(240);CHECK(G.FindEmpire(0)->Stock.Alloys>Alloys);CHECK(G.ValidateState());
}
void FleetsAndDefence()
{
 auto G=New();const auto& S=G.GetState();std::vector<int32_t> Ids;for(const auto& Ship:S.Ships)if(Ship.OwnerEmpireId==0)Ids.push_back(Ship.Id);
 FPaxCampaignCommand C;C.Kind=EPaxCampaignCommandKind::FleetAssign;C.DefinitionId=1;C.ShipIds=Ids;CHECK(G.ApplyCommand(C));CHECK(G.GetFleet(0,1)->ShipIds.size()==2);
 C.DefinitionId=2;C.ShipIds={Ids[0]};CHECK(G.ApplyCommand(C));CHECK(G.GetFleet(0,1)->ShipIds.size()==1);CHECK(G.GetFleet(0,2)->ShipIds.size()==1);
 C.Kind=EPaxCampaignCommandKind::FleetTactic;C.ShipIds.clear();C.Tactic=EPaxCampaignTactic::Shield;CHECK(G.ApplyCommand(C));CHECK(G.FindShip(Ids[0])->Tactic==EPaxCampaignTactic::Shield);
 C.Kind=EPaxCampaignCommandKind::DefendOrbit;C.PlanetId=11;CHECK(G.ApplyCommand(C));G.AdvanceTicks(100);CHECK(G.FindShip(Ids[0])->DefensePlanetId==11);
 auto P=G.GetShipLocalPosition(Ids[0]);G.AdvanceTicks(1);auto Q=G.GetShipLocalPosition(Ids[0]);CHECK(P.X!=Q.X||P.Y!=Q.Y);
 const auto Hash=G.StateHash();C.ShipIds={Ids[0],3};CHECK(!G.ApplyCommand(C));CHECK(G.StateHash()==Hash);CHECK(G.ValidateState());
 FPaxCampaign L;CHECK(FPaxCampaign::Deserialize(G.Serialize(),L));CHECK(L.StateHash()==G.StateHash());
}
void ModuleInheritance()
{
 auto G=New();AllTech(G);
 const auto* Virus=FPaxCampaignCatalog::Module(20000+Tech("waf_bombardement_5"));CHECK(Virus);CHECK(Virus->Damage==20);CHECK(Virus->Family=="bombardement");
 const auto* PlanetDestroy=FPaxCampaignCatalog::Module(20000+Tech("waf_bombardement_9"));CHECK(PlanetDestroy);CHECK(PlanetDestroy->Damage==20);
 const auto* Transport=FPaxCampaignCatalog::Module(20000+Tech("soz_militaer_3"));CHECK(Transport);
 const auto* Stat=FPaxResearchCatalog::StatByKey("truppentransport");CHECK(Stat);
 CHECK(std::any_of(Transport->Stats.begin(),Transport->Stats.end(),[&](const auto& V){return V.StatId==Stat->Id&&V.Value==2;}));
 const auto* Bomber=FPaxCampaignCatalog::Module(20000+Tech("waf_bomber_2"),0);CHECK(Bomber);CHECK(Bomber->Family=="bomber");CHECK(Bomber->Damage==69);
 const auto* StealthFighter=FPaxCampaignCatalog::Module(20000+Tech("waf_jaeger_4"),0);CHECK(StealthFighter);CHECK(StealthFighter->Damage==44);
 const auto* BalancedBomber=FPaxCampaignCatalog::Module(Bomber->Id,1);CHECK(BalancedBomber);CHECK(BalancedBomber->Damage==34);
 const auto* BalancedFighter=FPaxCampaignCatalog::Module(StealthFighter->Id,1);CHECK(BalancedFighter);CHECK(BalancedFighter->Damage==18);
 const auto* Laser=FPaxCampaignCatalog::Module(20000+Tech("waf_laser_8"));CHECK(Laser);Stat=FPaxResearchCatalog::StatByKey("panzerDurchdringung");
 CHECK(std::any_of(Laser->Stats.begin(),Laser->Stats.end(),[&](const auto& V){return V.StatId==Stat->Id&&V.Value==10;}));
}
void BuildingScopesAndReplacement()
{
 auto G=New();AllTech(G);auto& S=Mutable(G);S.Empires[0].Stock={1000000,1000000,1000000,0};
 S.Planets[1].OwnerEmpireId=0;S.Planets[1].Population=3;G.InvalidateDerivedStats();
 FPaxCampaign L;CHECK(FPaxCampaign::Deserialize(G.Serialize(),L));
 const int SystemBuilding=Building("sb_forsch_1");CHECK(G.DoBuilding(0,11,SystemBuilding));const auto Hash=G.StateHash();
 CHECK(!G.DoBuilding(0,12,SystemBuilding));CHECK(G.StateHash()==Hash);G.AdvanceTicks(1000);
 CHECK(!G.CanBuilding(0,12,SystemBuilding));
 CHECK(G.DoBuilding(0,11,Building("pb_labor_2")));G.AdvanceTicks(1000);
 CHECK(std::none_of(G.FindPlanet(11)->Buildings.begin(),G.FindPlanet(11)->Buildings.end(),[](const auto& B){return B.TypeId==Building("pb_labor_1");}));
 CHECK(!G.CanBuilding(0,11,Building("pb_labor_1")));CHECK(G.ValidateState());
}
void LegacyV2AndProfileBoundary()
{
 FPaxCampaign L;CHECK(FPaxCampaign::Deserialize(std::vector<uint8_t>(std::begin(CampaignV2Fixture),std::end(CampaignV2Fixture)),L));
 CHECK(!L.GetState().Setup.bExpandedCatalog);CHECK(L.GetState().CatalogHash.empty());CHECK(L.ValidateState());
 CHECK(!L.CanResearch(0,Tech("ind_bergbau_1")));const auto Hash=L.StateHash();CHECK(!L.DoResearch(0,Tech("ind_bergbau_1")));CHECK(L.StateHash()==Hash);
 FPaxCampaign Roundtrip;CHECK(FPaxCampaign::Deserialize(L.Serialize(),Roundtrip));CHECK(Roundtrip.StateHash()==Hash);
 auto G=New();CHECK(!G.CanResearch(0,1));CHECK(!G.CanDesign(0,"Legacy bypass",2,6,{1}));CHECK(!G.CanBuilding(0,11,1));
 Mutable(G).CatalogHash[0]='x';CHECK(!G.ValidateState());
}
void ResearchGoalAutomation()
{
 auto G=New();
 const int Goal=Tech("ind_bergbau_3");
 const auto Path=G.GetResearchGoalPath(0,Goal);
 CHECK(Path.size()>=3 && Path.back()==Goal);
 FPaxCampaignCommand C;C.Kind=EPaxCampaignCommandKind::ResearchControl;C.EmpireId=0;C.X=3;C.DefinitionId=Goal;
 CHECK(G.ApplyCommand(C));
 CHECK(G.FindEmpire(0)->ResearchGoalTechId==Goal);
 CHECK(G.GetState().Setup.ResearchGoalVersion==2);
 CHECK(G.FindEmpire(0)->ResearchTechId==Path.front());
 CHECK(G.Serialize().at(8)==FPaxCampaign::ResearchQueueFormatVersion);
 CHECK(G.ValidateState());
 G.AdvanceTicks(5);
 FPaxCampaign L;CHECK(FPaxCampaign::Deserialize(G.Serialize(),L));CHECK(L.StateHash()==G.StateHash());
 CHECK(L.FindEmpire(0)->ResearchGoalTechId==Goal);CHECK(L.GetState().Setup.ResearchGoalVersion==2);
 G.AdvanceTicks(17);L.AdvanceTicks(17);CHECK(L.StateHash()==G.StateHash());
 std::vector<int32_t> Order;int32_t Guard=0;
 while(!G.HasTech(0,Goal)&&Guard++<1000)
 {
  const auto* E=G.FindEmpire(0);
  if(E->ResearchTechId&&(Order.empty()||Order.back()!=E->ResearchTechId))Order.push_back(E->ResearchTechId);
  const int64_t Eta=G.GetResearchEtaTicks(0);CHECK(Eta>0);
  G.AdvanceTicks(static_cast<uint32_t>(std::min<int64_t>(Eta,100000)));
 }
 CHECK(Guard<1000);CHECK(G.HasTech(0,Goal));CHECK(G.FindEmpire(0)->ResearchGoalTechId==0);CHECK(Order==Path);
 CHECK(G.GetResearchGoalPath(0,Goal).empty());CHECK(G.ValidateState());

 // Cancelling the active project cancels goal automation as well.
 const int NextGoal=Tech("ind_bergbau_4");
 C.DefinitionId=NextGoal;CHECK(G.ApplyCommand(C));CHECK(G.FindEmpire(0)->ResearchGoalTechId==NextGoal);
 C.X=2;CHECK(G.ApplyCommand(C));CHECK(G.FindEmpire(0)->ResearchGoalTechId==0);CHECK(G.FindEmpire(0)->ResearchTechId==0);
 G.AdvanceTicks(10);CHECK(G.FindEmpire(0)->ResearchTechId==0);

 // Choosing a completed or unknown goal is rejected without changing state.
 const auto Before=G.StateHash();C.X=3;C.DefinitionId=Goal;CHECK(!G.ApplyCommand(C));CHECK(G.StateHash()==Before);
 C.DefinitionId=999999;CHECK(!G.ApplyCommand(C));CHECK(G.StateHash()==Before);

 // Clearing a goal keeps the currently active research running.
 const int FreeGoal=Tech("ind_bergbau_4");C.DefinitionId=FreeGoal;CHECK(G.ApplyCommand(C));
 const int Active=G.FindEmpire(0)->ResearchTechId;CHECK(Active!=0);
 C.X=4;CHECK(G.ApplyCommand(C));CHECK(G.FindEmpire(0)->ResearchGoalTechId==0);CHECK(G.FindEmpire(0)->ResearchTechId==Active);
 CHECK(G.ValidateState());
}
}
void TP03CoreLoop()
{
 // Exploration: one-hop arrival reveal, deterministic visibility, reach gate and reload.
 auto A=New();auto B=New();
 const int ShipId=A.GetState().Ships.front().Id;
 CHECK(A.GetState().Setup.GalaxyFogOfWarVersion==1);
 CHECK(!A.IsSystemDiscovered(0,2));CHECK(!A.IsSystemDiscovered(0,6));
 // A 32-system galaxy always contains a target outside the current jump range.
 FPaxCampaign Reach;FPaxCampaignSetup ReachSetup;ReachSetup.Seed=8217;ReachSetup.SystemCount=32;ReachSetup.bExpandedCatalog=true;ReachSetup.VisualStyle=2;
 CHECK(Reach.NewGame(ReachSetup));CHECK(Reach.SetEmpireAI(1,false));
 const int ReachShip=Reach.GetState().Ships.front().Id;
 const auto Reachable=Reach.GetReachableSystemIds(0,1);int BlockedSystem=0;
 for(int Id=2;Id<=32;++Id)if(std::find(Reachable.begin(),Reachable.end(),Id)==Reachable.end()){BlockedSystem=Id;break;}
 CHECK(BlockedSystem>0);
 const auto OutOfReach=Reach.CanMove(0,ReachShip,BlockedSystem);CHECK(!OutOfReach.Ok());CHECK(!OutOfReach.Message.empty());
 CHECK(!Reach.IsSystemDiscovered(0,BlockedSystem));
 CHECK(!A.IsSystemDiscovered(0,5));
 CHECK(A.DoMove(0,ShipId,2));CHECK(B.DoMove(0,ShipId,2));
 const uint32_t Travel=static_cast<uint32_t>(A.FindShip(ShipId)->TransitTicks);CHECK(Travel>0);
 A.AdvanceTicks(Travel-1);B.AdvanceTicks(Travel-1);
 CHECK(!A.IsSystemDiscovered(0,2));CHECK(!A.IsSystemDiscovered(0,6));
 A.AdvanceTicks(1);B.AdvanceTicks(1);
 CHECK(A.IsSystemDiscovered(0,2));CHECK(A.IsSystemDiscovered(0,6));
 CHECK(!A.IsSystemDiscovered(0,5));CHECK(!A.IsSystemDiscovered(0,8));
 A.AdvanceTicks(60);B.AdvanceTicks(60);
 for(int System=1;System<=8;++System)CHECK(A.IsSystemDiscovered(0,System)==B.IsSystemDiscovered(0,System));
 CHECK(A.StateHash()==B.StateHash());
 FPaxCampaign Viewed;CHECK(FPaxCampaign::Deserialize(A.Serialize(),Viewed));
 for(int System=1;System<=8;++System)CHECK(Viewed.IsSystemDiscovered(0,System)==A.IsSystemDiscovered(0,System));
 A.AdvanceTicks(30);Viewed.AdvanceTicks(30);CHECK(A.StateHash()==Viewed.StateHash());

 // Colonisation: hidden systems stay locked, the ark is consumed once, repeat is rejected.
 FPaxCampaign Legacy;FPaxCampaignSetup LegacySetup;LegacySetup.Seed=42;LegacySetup.SystemCount=8;
 CHECK(Legacy.NewGame(LegacySetup));CHECK(Legacy.SetEmpireAI(1,false));
 const auto Hidden=Legacy.CanColonize(0,51,2);CHECK(!Hidden.Ok());CHECK(Hidden.Message.find("aufgeklaert")!=std::string::npos);
 int PlanetId=0;for(const auto& P:Legacy.GetState().Planets)if(Legacy.CanColonize(0,P.Id,2)){PlanetId=P.Id;break;}
 CHECK(PlanetId>0);
 const auto StockBefore=Legacy.FindEmpire(0)->Stock;
 CHECK(Legacy.DoColonize(0,PlanetId,2));
 CHECK(Legacy.FindPlanet(PlanetId)->OwnerEmpireId==0);CHECK(Legacy.FindShip(2)->Hull==0);
 CHECK(Legacy.FindEmpire(0)->Stock.Energy==StockBefore.Energy);CHECK(Legacy.FindEmpire(0)->Stock.Alloys==StockBefore.Alloys);
 const uint64_t FoundedHash=Legacy.StateHash();
 const auto Repeat=Legacy.DoColonize(0,PlanetId,2);CHECK(!Repeat.Ok());CHECK(!Repeat.Message.empty());CHECK(Legacy.StateHash()==FoundedHash);
 FPaxCampaign ColonyCopy;CHECK(FPaxCampaign::Deserialize(Legacy.Serialize(),ColonyCopy));CHECK(ColonyCopy.StateHash()==FoundedHash);
 CHECK(ColonyCopy.FindPlanet(PlanetId)->OwnerEmpireId==0);CHECK(ColonyCopy.FindShip(2)->Hull==0);

 // Economy: 1000 ticks, non-negative stocks and bit-identical continuation after load.
 FPaxCampaignSetup EconomySetup;EconomySetup.Seed=20261217;EconomySetup.SystemCount=8;EconomySetup.bExpandedCatalog=true;EconomySetup.VisualStyle=2;
 FPaxCampaign EA,EB;CHECK(EA.NewGame(EconomySetup));CHECK(EB.NewGame(EconomySetup));
 CHECK(EA.SetEmpireAI(1,false));CHECK(EB.SetEmpireAI(1,false));
 EA.AdvanceTicks(500);EB.AdvanceTicks(500);
 FPaxCampaign EL;CHECK(FPaxCampaign::Deserialize(EA.Serialize(),EL));CHECK(EL.StateHash()==EA.StateHash());
 EA.AdvanceTicks(500);for(int Tick=0;Tick<500;++Tick)EB.AdvanceTicks(1);EL.AdvanceTicks(500);
 for(const auto& Empire:EA.GetState().Empires)
 {
  CHECK(Empire.Stock.Energy>=0&&Empire.Stock.Alloys>=0&&Empire.Stock.Influence>=0&&Empire.Stock.Research>=0);
  CHECK(EA.FindEmpire(Empire.Id)->Stock.Energy==EB.FindEmpire(Empire.Id)->Stock.Energy);
  CHECK(EA.FindEmpire(Empire.Id)->Stock.Alloys==EB.FindEmpire(Empire.Id)->Stock.Alloys);
  CHECK(EA.FindEmpire(Empire.Id)->Stock.Influence==EB.FindEmpire(Empire.Id)->Stock.Influence);
 }
 CHECK(EA.StateHash()==EB.StateHash());CHECK(EA.StateHash()==EL.StateHash());CHECK(EA.ValidateState());

 // Research: exact estimated tick and same progress after reload.
 auto RG=New();const int Project=Tech("ind_bergbau_1");CHECK(!RG.HasTech(0,Project));
 CHECK(!RG.CanResearch(0,Tech("waf_laser_4")).Ok());CHECK(RG.DoResearch(0,Project));
 const int64_t Eta=RG.EstimateResearchTicks(0,Project);CHECK(Eta>0);
 RG.AdvanceTicks(static_cast<uint32_t>(Eta-1));CHECK(!RG.HasTech(0,Project));CHECK(RG.GetResearchEtaTicks(0)==1);
 FPaxCampaign RL;CHECK(FPaxCampaign::Deserialize(RG.Serialize(),RL));
 CHECK(RL.FindEmpire(0)->ResearchTechId==Project);CHECK(RL.GetResearchWork(0,Project)==RG.GetResearchWork(0,Project));
 RG.AdvanceTicks(1);RL.AdvanceTicks(1);
 CHECK(RG.HasTech(0,Project));CHECK(RL.HasTech(0,Project));CHECK(RG.StateHash()==RL.StateHash());
}
int main()
{
 int Failed=0;for(const auto& T:std::vector<std::pair<const char*,std::function<void()>>>{{"minute clock and start",StartAndClock},{"switch pause resume",SwitchAndPause},{"racial270 catalog effects and gates",GatesAndAggregation},{"fractional save continuation",FractionalSave},{"147buildings57hulls economics",CatalogUnlocksAndEconomy},{"fleets and orbit defence",FleetsAndDefence},{"module inherited effects and specialist unlocks",ModuleInheritance},{"scope uniqueness and replacement",BuildingScopesAndReplacement},{"actual format2 migration and profile isolation",LegacyV2AndProfileBoundary},{"research goal path and persistence",ResearchGoalAutomation},{"tp03 core loop contracts",TP03CoreLoop}})
 {try{T.second();std::cout<<"PASS "<<T.first<<'\n';}catch(const std::exception& E){++Failed;std::cerr<<"FAIL "<<T.first<<": "<<E.what()<<'\n';}}
 try {OpeningResearchPaceAndSave();std::cout<<"PASS opening research pace and save\n";}
 catch(const std::exception& E){++Failed;std::cerr<<"FAIL opening research pace and save: "<<E.what()<<'\n';}
 try {OpeningCanBePlayedWithRealCommands();std::cout<<"PASS playable opening for all races\n";}
 catch(const std::exception& E){++Failed;std::cerr<<"FAIL playable opening for all races: "<<E.what()<<'\n';}
 return Failed?1:0;
}
