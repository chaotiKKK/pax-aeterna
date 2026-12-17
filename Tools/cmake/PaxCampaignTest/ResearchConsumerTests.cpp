#include "FPaxCampaign.h"
#include <algorithm>
#include <functional>
#include <iostream>
#include <stdexcept>
#define CHECK(V) do{if(!(V))throw std::runtime_error(#V);}while(false)
namespace {
FPaxCampaignState& Edit(FPaxCampaign& G){return const_cast<FPaxCampaignState&>(G.GetState());}
FPaxCampaign New(int Style=0){FPaxCampaign G;FPaxCampaignSetup S;S.bExpandedCatalog=true;S.VisualStyle=Style;CHECK(G.NewGame(S));CHECK(G.SetEmpireAI(1,false));return G;}
int Tech(const char* Key){const auto* T=FPaxResearchCatalog::TechByKey(Key);CHECK(T);return T->Id;}
int Building(const char* Key){const auto* B=FPaxResearchCatalog::BuildingByKey(Key);CHECK(B);return B->Id;}
void Grant(FPaxCampaign& G,int Id,int Empire=0)
{if(G.HasTech(Empire,Id))return;const auto* T=FPaxResearchCatalog::Tech(Id);CHECK(T);CHECK(T->RaceKey.empty()||T->RaceKey==G.GetEmpireRaceKey(Empire));for(int P:T->Prerequisites)Grant(G,P,Empire);Edit(G).Empires[Empire].CompletedTechIds.push_back(Id);G.InvalidateDerivedStats();}
void All(FPaxCampaign& G){for(int Id:FPaxResearchCatalog::TopologicalTechIds()){const auto* T=FPaxResearchCatalog::Tech(Id);if(T->RaceKey.empty()||T->RaceKey==G.GetEmpireRaceKey(0))Grant(G,Id);}}
void RaceProfilesAndMass()
{
 const char* Keys[]={"sh_korvette","sh_org_kokon","sh_kri_prisma"};
 for(int Style=0;Style<3;++Style)
 {
  auto G=New(Style);CHECK(G.GetEmpireVisualStyle(0)==Style);CHECK(G.GetEmpireVisualStyle(1)==(Style+1)%3);CHECK(G.ValidateState());
  const auto* D=G.FindDesign(G.FindShip(1)->DesignId);CHECK(FPaxCampaignCatalog::Hull(D->HullId)->Key==Keys[Style]);
  CHECK(G.GetDesignMass(*D)<=FPaxCampaignCatalog::Hull(D->HullId)->Mass);CHECK(G.GetDesignUsedSlots(*D)<=G.GetDesignModuleSlots(*D));
  CHECK(G.CanDesign(0,"Starter snapshot",D->HullId,D->CoreId,D->ModuleIds));
  FPaxCampaign L;CHECK(FPaxCampaign::Deserialize(G.Serialize(),L));CHECK(G.StateHash()==L.StateHash());
 }
 auto G=New();const auto* D=G.FindDesign(1);CHECK(D);const int Kinetic=20000+Tech("waf_kinetik_1");
 CHECK(G.CanDesign(0,"Two-slot fighter",D->HullId,D->CoreId,{Kinetic,Kinetic}));
 const auto Overloaded=G.CanDesign(0,"Overloaded",D->HullId,D->CoreId,{Kinetic,Kinetic,Kinetic});
 CHECK(!Overloaded && Overloaded.Error==EPaxCampaignError::SlotLimit);
 CHECK(!G.CanResearch(0,Tech("waf_laser_1")));CHECK(!G.CanResearch(0,Tech("ras_brut_1")));
 Grant(G,Tech("waf_torpedo_1"));const int Torpedo=20000+Tech("waf_torpedo_1");
 CHECK(FPaxCampaignCatalog::Module(Torpedo)->Slots==2);CHECK(G.CanDesign(0,"Two-slot launcher",D->HullId,D->CoreId,{Torpedo}));
 CHECK(!G.CanDesign(0,"Four slots",D->HullId,D->CoreId,{Torpedo,Torpedo}));
 FPaxCampaignDesign Light=*D,Heavy=*D;Light.ModuleIds.clear();Heavy.ModuleIds={Kinetic};
 CHECK(G.GetDesignSpeedPermille(Light)>G.GetDesignSpeedPermille(Heavy));CHECK(G.GetDesignUpkeepPerMinute(Heavy)>G.GetDesignUpkeepPerMinute(Light));
}
void WarehouseStopsOverflow()
{
 auto G=New();const int Limit=G.GetStockCapacity(0);Edit(G).Empires[0].Stock.Alloys=Limit-1;
 G.AdvanceTicks(480);CHECK(G.FindEmpire(0)->Stock.Alloys==Limit);
 Edit(G).Planets[0].Buildings.push_back({Building("pb_lager_1"),1});Grant(G,Tech("ind_logistik_1"));G.InvalidateDerivedStats();
 CHECK(G.GetStockCapacity(0)==Limit+500);G.AdvanceTicks(480);CHECK(G.FindEmpire(0)->Stock.Alloys>Limit);CHECK(G.ValidateState());
}
void FiniteAndInfiniteMining()
{
 auto G=New();Edit(G).Planets[0].OreReserve=3;G.AdvanceTicks(600);CHECK(G.FindPlanet(11)->OreReserve==0);
 const int Before=G.FindEmpire(0)->Stock.Alloys;G.AdvanceTicks(600);CHECK(G.FindEmpire(0)->Stock.Alloys==Before);
 Grant(G,Tech("ind_bergbau_6"));Edit(G).Planets[0].OreReserve=3;const int Prior=G.FindEmpire(0)->Stock.Alloys;G.AdvanceTicks(600);
 CHECK(G.FindPlanet(11)->OreReserve==3);CHECK(G.FindEmpire(0)->Stock.Alloys>Prior);CHECK(G.ValidateState());
}
void SupplyRegeneratesFuel()
{
 auto G=New();Edit(G).Ships[0].Fuel=0;CHECK(G.IsShipSupplied(1));G.AdvanceTicks(240);CHECK(G.FindShip(1)->Fuel>0);CHECK(G.FindShip(1)->Fuel<=G.FindShip(1)->MaxFuel);
 const int Cargo=G.GetCargoCapacity(1);Grant(G,Tech("antrieb_unterlicht_6"));CHECK(G.GetCargoCapacity(1)>Cargo);
 Grant(G,Tech("energie_reaktor_8"));CHECK(G.GetTravelFuelCost(1)==0);CHECK(G.ValidateState());
}
void ParallelDocksAreReal()
{
 auto G=New();All(G);Edit(G).Empires[0].Stock={1000000,1000000,1000000,0};auto& P=Edit(G).Planets[0];
 P.Buildings.push_back({Building("pb_werft_1"),1});P.Buildings.push_back({Building("ob_station_1"),1});G.InvalidateDerivedStats();
 CHECK(G.GetShipyardCapacity(0,11)==6);for(int I=0;I<6;++I)CHECK(G.DoShip(0,11,1));CHECK(!G.DoShip(0,11,1));CHECK(G.ValidateState());
 const auto Bytes=G.Serialize();FPaxCampaign L;CHECK(FPaxCampaign::Deserialize(Bytes,L));G.AdvanceTicks(1000);L.AdvanceTicks(1000);CHECK(G.StateHash()==L.StateHash());
}
void ColonialEnvironmentGate()
{
 auto G=New();CHECK(G.GetColonyClassRequirement(13)==3);const auto Hash=G.StateHash();CHECK(!G.DoColonize(0,13,2));CHECK(G.StateHash()==Hash);
 Grant(G,Tech("bio_bevoelkerung_3"));CHECK(G.CanColonize(0,13,2));CHECK(G.DoColonize(0,13,2));CHECK(G.FindPlanet(13)->OwnerEmpireId==0);CHECK(G.ValidateState());
}
void FreightHabitatsAndSettlers()
{
 auto G=New();const int B=Building("ob_hab_1");Grant(G,FPaxResearchCatalog::Building(B)->RequiredTechId);const int Initial=G.GetBuildingCost(0,11,B).Energy;
 Grant(G,Tech("ind_logistik_4"));CHECK(G.GetBuildingCost(0,11,B).Energy<Initial);Grant(G,Tech("ind_logistik_7"));CHECK(G.GetBuildingCost(0,11,B).Energy==0);
 Grant(G,Tech("bio_terraforming_5"));const auto Habitat=G.GetBuildingCost(0,11,B);CHECK(Habitat.Energy==0&&Habitat.Alloys==0);
 const auto Old=G.DesignCost(*G.FindDesign(2));Grant(G,Tech("bio_bevoelkerung_4"));CHECK(G.DesignCost(*G.FindDesign(2)).Alloys<Old.Alloys);
 auto S=New();Grant(S,Tech("soz_wirtschaft_5"));const auto Funded=S.GetResearchRateFPPerMinute(0);Edit(S).Empires[0].Stock.Influence=0;CHECK(S.GetResearchRateFPPerMinute(0)<Funded);
}
void SupplyFractionsAndGravitationalBuild()
{
 auto G=New();Edit(G).Ships[0].Fuel=0;G.AdvanceTicks(11);CHECK(G.FindShip(1)->SupplyFuelWork>0);FPaxCampaign L;CHECK(FPaxCampaign::Deserialize(G.Serialize(),L));G.AdvanceTicks(229);L.AdvanceTicks(229);CHECK(G.StateHash()==L.StateHash());
 auto A=New();const int B=Building("sb_werft_1");Grant(A,FPaxResearchCatalog::Building(B)->RequiredTechId);Edit(A).Empires[0].Stock={1000000,1000000,1000000,0};auto C=A;Grant(C,Tech("ind_materialien_7"));CHECK(A.DoBuilding(0,11,B));CHECK(C.DoBuilding(0,11,B));CHECK(C.GetState().Jobs.back().TotalTicks<A.GetState().Jobs.back().TotalTicks);
}
void ExpandedAIUsesPaidResearchAndRacialDesigns()
{
 auto G=New();CHECK(G.SetEmpireAI(1,true));G.AdvanceTicks(240);const auto* E=G.FindEmpire(1);CHECK(E->ResearchTechId!=0);CHECK(G.GetResearchWork(1,E->ResearchTechId)>0);
 for(int Id:FPaxResearchCatalog::TopologicalTechIds()){const auto* T=FPaxResearchCatalog::Tech(Id);if(T->RaceKey.empty()||T->RaceKey==G.GetEmpireRaceKey(1))Grant(G,Id,1);}
 auto& AI=Edit(G).Empires[1];AI.ResearchTechId=AI.ResearchProgress=0;AI.ResearchProjects.clear();AI.Stock={1000000,1000000,1000000,0};
 int Home=0;for(auto& P:Edit(G).Planets)if(P.OwnerEmpireId==1){Home=P.Id;P.Buildings.push_back({Building("ob_werft_4"),1});break;}G.InvalidateDerivedStats();CHECK(Home);const auto Before=G.FindEmpire(1)->Stock.Alloys;G.AdvanceTicks(60);CHECK(G.FindEmpire(1)->Stock.Alloys<Before);
 bool ShipJob=false;for(const auto& J:G.GetState().Jobs)if(J.OwnerEmpireId==1&&J.Kind==EPaxCampaignJobKind::Ship)ShipJob=true;CHECK(ShipJob);
 for(const auto& D:G.GetState().Designs)if(D.OwnerEmpireId==1){const auto* H=FPaxCampaignCatalog::Hull(D.HullId);CHECK(H->RaceKey.empty()||H->RaceKey==G.GetEmpireRaceKey(1));CHECK(G.CanDesign(1,D.Name,D.HullId,D.CoreId,D.ModuleIds));}
 CHECK(G.ValidateState());
}

void LoadedMassChangesRealMovement()
{
 auto Heavy=New();auto Light=Heavy;const auto D=*Light.FindDesign(1);const auto R=Light.DoDesign(0,"Leichte Variante",D.HullId,D.CoreId,{});CHECK(R);Edit(Light).Ships[0].DesignId=R.EntityId;Edit(Light).Ships[0].DesignRevision=1;
 Edit(Light).Ships[0].LocalX=Edit(Heavy).Ships[0].LocalX=0;Edit(Light).Ships[0].LocalY=Edit(Heavy).Ships[0].LocalY=0;
 CHECK(Light.DoNavigate(0,1,12000,0));CHECK(Heavy.DoNavigate(0,1,12000,0));Light.AdvanceTicks(1);Heavy.AdvanceTicks(1);CHECK(Light.FindShip(1)->LocalX>Heavy.FindShip(1)->LocalX);
}
void FuelDepotShortensJumpCharge()
{
 auto A=New();Grant(A,Tech("antrieb_ueberlicht_3"));const int B=Building("ob_treib_2");Grant(A,FPaxResearchCatalog::Building(B)->RequiredTechId);auto C=A;Edit(C).Planets[0].Buildings.push_back({B,1});C.InvalidateDerivedStats();const auto Reach=A.GetReachableSystemIds(0,1);CHECK(!Reach.empty());CHECK(A.DoMove(0,1,Reach.front()));CHECK(C.DoMove(0,1,Reach.front()));CHECK(C.FindShip(1)->TransitTotalTicks<A.FindShip(1)->TransitTotalTicks);
}

void InstalledEngineChangesSpeedAndFieldYardsWork()
{
 auto G=New();Grant(G,Tech("antrieb_unterlicht_2"));Grant(G,Tech("kon_huelle_4"));Grant(G,Tech("energie_reaktor_4"));const int H=FPaxResearchCatalog::HullByKey("sh_kreuzer")->Id;const int C=10000+Tech("energie_reaktor_4");const auto A=G.DoDesign(0,"Cruiser without drive",H,C,{});CHECK(A);const auto B=G.DoDesign(0,"Cruiser with drive",H,C,{20000+Tech("antrieb_unterlicht_2")});CHECK(B);CHECK(G.GetDesignSpeedPermille(*G.FindDesign(B.EntityId))>G.GetDesignSpeedPermille(*G.FindDesign(A.EntityId)));
 const auto* Support=FPaxResearchCatalog::HullByKey("sh_reparatur");Grant(G,Support->RequiredTechId);Grant(G,Tech("kon_module_4"));Grant(G,FPaxResearchCatalog::BuildingByKey("sb_werft_2")->RequiredTechId);const auto D=G.DoDesign(0,"Mobile Feldwerft",Support->Id,C,{20000+Building("sb_werft_2")});CHECK(D);CHECK(!G.HasShipyard(0,11));auto& S=Edit(G).Ships[0];S.DesignId=D.EntityId;S.DesignRevision=1;S.Hull=S.MaxHull=G.GetDesignHull(*G.FindDesign(D.EntityId));G.InvalidateDerivedStats();CHECK(G.HasShipyard(0,11));CHECK(G.GetShipyardCapacity(0,11)>=1);
 Edit(G).Ships[0].SystemId=8;CHECK(!G.HasShipyard(0,11));
}

void AutomationReducesLaborAndHealingUsesMagnitude()
{
 auto G=New();Grant(G,Tech("ind_bergbau_4"));Edit(G).Planets[0].Population=1;G.AdvanceTicks(600);CHECK(G.FindPlanet(11)->Unrest==0);
 auto O=New(1);Grant(O,Tech("ras_brut_5"));Edit(O).Ships[0].Crew=50;const int Healing=static_cast<int>(O.GetEffectiveStat(0,"heilung",-1));CHECK(Healing>1);O.AdvanceTicks(50);CHECK(O.FindShip(1)->Crew==50+Healing);
}

void AllCanonicalHullSlotsIncludingZero()
{
 int Compared=0,Zero=0,Mismatches=0;
 for(const auto& Canon:FPaxResearchCatalog::Hulls()){
  const auto* Runtime=FPaxCampaignCatalog::Hull(Canon.Id,0);CHECK(Runtime);++Compared;if(Canon.ModuleSlots==0)++Zero;
  if(Runtime->ModuleSlots!=Canon.ModuleSlots){++Mismatches;std::cerr<<"SLOT MISMATCH "<<Canon.Key<<" canonical="<<Canon.ModuleSlots<<" runtime="<<Runtime->ModuleSlots<<'\n';}
 }
 CHECK(Compared==57);CHECK(Zero==3);CHECK(Mismatches==0);
 const char* Scouts[]={"sh_sonde","sh_org_spore","sh_kri_splitter"};
 for(int Style=0;Style<3;++Style){auto G=New(Style);const auto* Scout=FPaxResearchCatalog::HullByKey(Scouts[Style]);CHECK(Scout&&Scout->ModuleSlots==0);const auto* Starter=G.FindDesign(1);FPaxCampaignDesign D;D.OwnerEmpireId=0;D.HullId=Scout->Id;D.CoreId=Starter->CoreId;CHECK(G.GetDesignModuleSlots(D)==0);CHECK(G.CanDesign(0,"Zero slot scout",D.HullId,D.CoreId,{}));CHECK(G.CanDesign(0,"No unresearched mounts",D.HullId,D.CoreId,{Starter->ModuleIds.front()}).Error==EPaxCampaignError::SlotLimit);
  All(G);for(const auto& Canon:FPaxResearchCatalog::Hulls())if(Canon.RaceKey.empty()||Canon.RaceKey==G.GetEmpireRaceKey(0)){D.HullId=Canon.Id;const int Slots=G.GetDesignModuleSlots(D);CHECK(Slots>=Canon.ModuleSlots);CHECK(Slots<=Canon.ModuleSlots+5);CHECK(Slots<=64);}
 }
}

}
int main()
{
 int Fail=0;for(const auto& T:std::vector<std::pair<const char*,std::function<void()>>>{{"all3racial starters mass and slots",RaceProfilesAndMass},{"warehouse production bounds",WarehouseStopsOverflow},{"finite and inexhaustible mining",FiniteAndInfiniteMining},{"automatic fuel supply and cargo",SupplyRegeneratesFuel},{"real parallel dock jobs",ParallelDocksAreReal},{"colonial environment gates",ColonialEnvironmentGate},{"freight habitats settlers and funding",FreightHabitatsAndSettlers},{"supply fraction save and gravity building",SupplyFractionsAndGravitationalBuild},{"AI paid research and racial designs",ExpandedAIUsesPaidResearchAndRacialDesigns},{"loaded mass changes real movement",LoadedMassChangesRealMovement},{"fuel depot shortens jump charge",FuelDepotShortensJumpCharge},{"installed engine and mobile field yard",InstalledEngineChangesSpeedAndFieldYardsWork},{"automation labor and healing magnitude",AutomationReducesLaborAndHealingUsesMagnitude},{"all57 canonical hull slots including zero",AllCanonicalHullSlotsIncludingZero}})
 {try{T.second();std::cout<<"PASS "<<T.first<<'\n';}catch(const std::exception& E){++Fail;std::cerr<<"FAIL "<<T.first<<": "<<E.what()<<'\n';}}
 return Fail?1:0;
}
