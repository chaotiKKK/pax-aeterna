#include "FPaxCampaign.h"
#include <algorithm>
#include <cmath>
#include <filesystem>
#include <fstream>
#include <functional>
#include <iostream>
#include <iomanip>
#include <iterator>
#include <stdexcept>
#include "CampaignV1Fixture.inc"
#include "CampaignV2Fixture.inc"

#define CHECK(X) do {if(!(X))throw std::runtime_error(#X);}while(false)
namespace
{
FPaxCampaign New(int Seed=42,int Count=8,int Race=2)
{FPaxCampaignSetup S;S.Seed=Seed;S.SystemCount=Count;S.bExpandedCatalog=true;S.PlayerRace.PresetId=Race;S.PhysicalWorldVersion=1;S.GalaxyFogOfWarVersion=0;
 FPaxCampaign G;CHECK(G.NewGame(S));CHECK(G.SetEmpireAI(1,false));return G;}
int Header(const std::vector<uint8_t>& B,int I)
{return B[I]|(int(B[I+1])<<8)|(int(B[I+2])<<16)|(int(B[I+3])<<24);}
void SolverAndPeriod()
{
 for(double E:{0.,.02,.4,.8})for(double M:{-20.,-.1,0.,1.,3.141592653589793,7.,30.})
 {const double A=PaxPhysicalWorld::SolveEccentricAnomaly(M,E);CHECK(std::isfinite(A));CHECK(std::abs(A-E*std::sin(A)-M)<1e-10);}
 CHECK(std::abs(PaxPhysicalWorld::KeplerPeriodMilliDays(1000000,1000000)-365257)<=1);
 CHECK(std::abs(PaxPhysicalWorld::KeplerPeriodMilliDays(4000000,1000000)-2922055)<=1);
 CHECK(!std::isfinite(PaxPhysicalWorld::SolveEccentricAnomaly(1.,1.)));CHECK(PaxPhysicalWorld::KeplerPeriodMilliDays(0,1000000)==0);
 FPaxPhysicalOrbit O;O.SemiMajorAxisAuMillionths=1000000;O.PeriodMilliDays=365257;O.EccentricityMillionths=100000;
 const auto P=PaxPhysicalWorld::PositionAu(O,0),Q=PaxPhysicalWorld::PositionAu(O,365.257/2);
 CHECK(std::abs(std::hypot(P.X,P.Y)-.9)<1e-8);CHECK(std::abs(std::hypot(Q.X,Q.Y)-1.1)<1e-8);
 const auto R=PaxPhysicalWorld::PositionAu(O,365.257);CHECK(std::hypot(R.X-P.X,R.Y-P.Y)<1e-8);
}
void GeneratedPhysicalBounds()
{
 for(int Count:{8,16,32})for(int Seed:{-19,0,42,123456})
 {auto G=New(Seed,Count);CHECK(G.ValidateState());CHECK(G.GetState().SimulationRulesVersion==2);CHECK(G.GetState().Setup.PhysicalWorldVersion==1);
  CHECK(G.GetState().Planets.size()>=size_t(Count*4)&&G.GetState().Planets.size()<=size_t(Count*8));
  auto Bytes=G.Serialize();CHECK(Header(Bytes,8)==4&&Header(Bytes,12)==2);CHECK(Bytes.size()<FPaxCampaign::MaxSerializedBytes);
  for(const auto& S:G.GetState().Systems)
  {CHECK(G.HasPhysicalSystem(S.Id));const auto H=G.GetHabitableZoneAU(S.Id);CHECK(H.X>0&&H.Y>H.X);
   const double L=double(S.Physical.LuminositySolarMillionths)/1e6;
   CHECK(std::abs(H.X-.75*std::sqrt(L))<2e-6);CHECK(std::abs(H.Y-1.77*std::sqrt(L))<2e-6);
   const double Derived=std::pow(double(S.Physical.RadiusSolarMillionths)/1e6,2)*std::pow(double(S.Physical.TemperatureKelvin)/5772.,4);
   CHECK(std::abs(Derived-L)<1e-6);int N=0;
   for(const auto& P:G.GetState().Planets)if(P.SystemId==S.Id)
   {++N;CHECK(P.Id==S.Id*10+P.OrbitIndex+1);CHECK(P.Physical.RadiusKm>0);CHECK(P.Physical.Orbit.PeriodMilliDays>0);
    CHECK(P.Physical.MassEarthMillionths>0&&P.Physical.BulkDensityKgPerCubicMeter>0);
    CHECK(P.Physical.DefenseOrbitKm==std::max<int64_t>(P.Physical.RadiusKm*3,50000));
    const double Approach=G.GetPlanetApproachRadiusNavigation(P.Id);CHECK(Approach>=1&&Approach<20);
    const double ThreeRadii=G.GetPlanetRadiusNavigation(P.Id)*3;
    if(Approach+1e-12<ThreeRadii)std::cerr<<std::setprecision(17)<<"Approach diagnostic seed="<<Seed<<" system="<<S.Id<<" planet="<<P.Id<<" approach="<<Approach<<" threeRadii="<<ThreeRadii<<" delta="<<(Approach-ThreeRadii)<<'\n';
    CHECK(Approach+1e-12>=ThreeRadii);
    if(P.TypeId==2)CHECK(G.GetColonyClassRequirement(P.Id)==4);
    const auto AU=G.GetPlanetPhysicalPositionAU(P.Id),Nav=G.PhysicalAUToNavigation(S.Id,AU),Back=G.NavigationToPhysicalAU(S.Id,Nav);
    const auto Old=G.GetPlanetLocalPosition(P.Id);
    CHECK(std::hypot(AU.X-Back.X,AU.Y-Back.Y)<1e-10);CHECK(std::hypot(Nav.X-Old.X,Nav.Y-Old.Y)<1e-8);
    CHECK(std::hypot(Nav.X,Nav.Y)+G.GetPlanetRadiusNavigation(P.Id)<G.GetSystemNavigationBound(S.Id));
   }CHECK(N>=4&&N<=8);
  }
 }
}
void NeutralRaceAndFairHomes()
{
 auto A=New(77,32,2);for(int Race:{3,4})
 {auto B=New(77,32,Race);CHECK(A.GetState().Planets.size()==B.GetState().Planets.size());
  for(size_t I=0;I<A.GetState().Planets.size();++I)
  {const auto& P=A.GetState().Planets[I];const auto& Q=B.GetState().Planets[I];
   CHECK(P.TypeId==Q.TypeId&&P.Physical.RadiusKm==Q.Physical.RadiusKm&&P.Physical.Orbit.SemiMajorAxisAuMillionths==Q.Physical.Orbit.SemiMajorAxisAuMillionths);
   CHECK(A.GetColonyClassRequirement(P.Id)==B.GetColonyClassRequirement(Q.Id));}}
 for(int Count:{8,16,32})
 {auto G=New(77,Count);const FPaxCampaignPlanet* Home[2]={nullptr,nullptr};int Available[2]={0,0};
  for(const auto& P:G.GetState().Planets)if(P.OwnerEmpireId>=0)Home[P.OwnerEmpireId]=&P;
  CHECK(Home[0]&&Home[1]);CHECK(Home[0]->TypeId==1&&Home[1]->TypeId==1);CHECK(Home[0]->Population==Home[1]->Population);
  CHECK(Home[0]->FoodStore==Home[1]->FoodStore&&Home[0]->OreReserve==Home[1]->OreReserve);
  for(int E=0;E<2;++E)for(const auto& P:G.GetState().Planets)if(P.SystemId==Home[E]->SystemId&&P.OwnerEmpireId<0&&G.GetColonyClassRequirement(P.Id)==1)++Available[E];
  CHECK(Available[0]>=1&&Available[0]==Available[1]);CHECK(G.FindEmpire(0)->Stock.Alloys==G.FindEmpire(1)->Stock.Alloys);
  for(int E=0;E<2;++E)
  {int ColonyShip=0;for(const auto& Ship:G.GetState().Ships)if(Ship.OwnerEmpireId==E)
    {const auto* D=G.FindDesign(Ship.DesignId,Ship.DesignRevision);if(D&&FPaxCampaignCatalog::Hull(D->HullId)->Role=="Zivil")ColonyShip=Ship.Id;}
   CHECK(ColonyShip>0);bool CanSettle=false;
   for(const auto& P:G.GetState().Planets)if(P.SystemId==Home[E]->SystemId&&P.OwnerEmpireId<0&&P.TypeId==1)CanSettle=CanSettle||G.CanColonize(E,P.Id,ColonyShip).Ok();
   CHECK(CanSettle);}
 }
}
void RoundtripContinuationAndClock()
{
 FPaxCampaignSetup Setup;Setup.bExpandedCatalog=true;Setup.PlayerRace.PresetId=2;Setup.PhysicalWorldVersion=1;Setup.AstronomicalDaysPerSimSecondMillionths=1000000;
 FPaxCampaign A;CHECK(A.NewGame(Setup));CHECK(A.SetEmpireAI(1,false));A.AdvanceTicks(71);auto Bytes=A.Serialize();FPaxCampaign B;CHECK(FPaxCampaign::Deserialize(Bytes,B));CHECK(A.StateHash()==B.StateHash());
 const int P=A.GetState().Planets.front().Id;const auto Before=A.GetPlanetPhysicalPositionAU(P);const double Spin=A.GetPlanetSpinRadians(P);
 CHECK(std::abs(A.GetAstronomicalDays()-71*FPaxCampaign::TickSeconds)<1e-10);A.AdvanceTicks(29);B.AdvanceTicks(9);B.AdvanceTicks(20);CHECK(A.StateHash()==B.StateHash());
 const auto After=A.GetPlanetPhysicalPositionAU(P);CHECK(std::hypot(After.X-Before.X,After.Y-Before.Y)>1e-5);CHECK(A.GetPlanetSpinRadians(P)!=Spin);
 const auto Frozen=A.GetPlanetPhysicalPositionAU(P);const auto FrozenHash=A.StateHash();CHECK(Frozen.X==A.GetPlanetPhysicalPositionAU(P).X);CHECK(A.StateHash()==FrozenHash);
 CHECK(std::hypot(A.GetPlanetPhysicalPositionAU(P,1).X-After.X,A.GetPlanetPhysicalPositionAU(P,1).Y-After.Y)>0);
}
void ActualLegacyFixturesRemainLegacy()
{
 for(const auto& B:{std::vector<uint8_t>(std::begin(CampaignV1Fixture),std::end(CampaignV1Fixture)),std::vector<uint8_t>(std::begin(CampaignV2Fixture),std::end(CampaignV2Fixture))})
 {FPaxCampaign G;CHECK(FPaxCampaign::Deserialize(B,G));CHECK(G.GetState().Setup.PhysicalWorldVersion==0&&G.GetState().SimulationRulesVersion==1);
  CHECK(G.GetState().Planets.size()==24);CHECK(!G.HasPhysicalSystem(1));CHECK(Header(G.Serialize(),8)==3&&Header(G.Serialize(),12)==1);CHECK(G.GetPlanetApproachRadiusNavigation(11)==900.);
  FPaxCampaign Copy;CHECK(FPaxCampaign::Deserialize(G.Serialize(),Copy));G.AdvanceTicks(30);Copy.AdvanceTicks(10);Copy.AdvanceTicks(20);CHECK(G.StateHash()==Copy.StateHash());}
 for(const auto& Entry:std::filesystem::directory_iterator(PAX_PHYSICAL_FIXTURE_DIR))if(Entry.path().extension()==".paxcam")
 {std::ifstream F(Entry.path(),std::ios::binary);std::vector<uint8_t> B((std::istreambuf_iterator<char>(F)),{});FPaxCampaign G;const auto Loaded=FPaxCampaign::Deserialize(B,G);if(!Loaded)throw std::runtime_error("physical legacy fixture "+Entry.path().string()+": "+Loaded.Message);CHECK(Loaded);CHECK(G.Serialize()==B);CHECK(!G.HasPhysicalSystem(1));}
}
void InvalidPhysicalStateIsAtomic()
{
 auto Good=New();const auto Hash=Good.StateHash();
 for(const auto& Corrupt:std::vector<std::function<void(FPaxCampaignState&)>>{
  [](auto& S){S.Systems[0].Physical.MassSolarMillionths=0;},
  [](auto& S){S.Systems[0].Physical.LuminositySolarMillionths+=100;},
  [](auto& S){S.Systems[0].Physical.HzInnerAuMillionths=-1;},
  [](auto& S){S.Planets[0].Physical.Orbit.PeriodMilliDays+=100;},
  [](auto& S){S.Planets[0].Physical.Orbit.EccentricityMillionths=1000000;},
  [](auto& S){S.Planets[0].Physical.RadiusKm=0;},
  [](auto& S){S.Planets[0].Physical.MassEarthMillionths+=1000;},
  [](auto& S){S.Planets[0].Physical.DefenseOrbitKm=90000000;},
  [](auto& S){S.Planets[0].Physical.BulkDensityKgPerCubicMeter=0;},
  [](auto& S){S.PhysicalWorldHash="unknown";},
  [](auto& S){S.Setup.AstronomicalDaysPerSimSecondMillionths=0;},
  [](auto& S){S.Systems[0].Physical.NavigationUnitsPerAuMillionths*=100;}})
 {auto Bad=Good;Corrupt(const_cast<FPaxCampaignState&>(Bad.GetState()));CHECK(!Bad.ValidateState());CHECK(!FPaxCampaign::Deserialize(Bad.Serialize(),Good));CHECK(Good.StateHash()==Hash);}
 auto Bytes=Good.Serialize();Bytes[12]=99;CHECK(!FPaxCampaign::Deserialize(Bytes,Good));CHECK(Good.StateHash()==Hash);
 auto Setup=Good.GetState().Setup;Setup.PhysicalWorldVersion=99;CHECK(!Good.NewGame(Setup));CHECK(Good.StateHash()==Hash);
}
void ClockMigrationPreservesPhaseAndSpeedsUpEveryOrbit()
{
 auto Legacy=New();
 CHECK(Legacy.EnableFreeTravel() && Legacy.EnableRangeTactics());
 Legacy.AdvanceTicks(1173);
 constexpr double Remainder=.037;
 const double Fraction=Remainder/FPaxCampaign::TickSeconds;
 const double Days=Legacy.GetAstronomicalDays(Fraction);
 const auto Bytes=Legacy.Serialize();
 CHECK(Bytes.at(8)==FPaxCampaign::RangeTacticsFormatVersion);
 FPaxCampaign Current;
 CHECK(FPaxCampaign::Deserialize(Bytes,Current) && Current.Serialize()==Bytes);
 CHECK(!Current.EnableEscort(FPaxCampaign::TickSeconds));
 CHECK(Current.Serialize()==Bytes);
 CHECK(Current.EnableEscort(Remainder));
 const auto& Setup=Current.GetState().Setup;
 CHECK(Setup.AstronomicalDaysPerSimSecondMillionths==FPaxCampaignSetup::CurrentAstronomicalDaysPerSimSecondMillionths);
 CHECK(Setup.AstronomicalEpochOffsetMillionths<0);
 CHECK(std::abs(Current.GetAstronomicalDays(Fraction)-Days)<=.0000005);
 for(const auto& Body:Legacy.GetState().Planets)
 {
  const auto A=Legacy.GetPlanetPhysicalPositionAU(Body.Id,Fraction),B=Current.GetPlanetPhysicalPositionAU(Body.Id,Fraction);
  CHECK(std::hypot(A.X-B.X,A.Y-B.Y,A.Z-B.Z)<.000001);
  const auto Spin=Current.GetPlanetSpinRadians(Body.Id,Fraction)-Legacy.GetPlanetSpinRadians(Body.Id,Fraction);
  CHECK(std::abs(std::remainder(Spin,2*3.14159265358979323846))<.000005);
  CHECK(Current.FindPlanet(Body.Id)->Physical.Orbit.PeriodMilliDays==Body.Physical.Orbit.PeriodMilliDays);
 }
 auto Resume=Current;
 const auto Promoted=Current.Serialize();
 CHECK(Promoted.at(8)==FPaxCampaign::EscortFormatVersion);
 CHECK(FPaxCampaign::Deserialize(Promoted,Resume) && Resume.StateHash()==Current.StateHash());
 CHECK(Resume.EnableEscort(Remainder) && Resume.Serialize()==Promoted);
 Current.AdvanceTicks(100);Resume.AdvanceTicks(12);Resume.AdvanceTicks(88);
 CHECK(Current.StateHash()==Resume.StateHash());
 CHECK(std::abs(Current.GetAstronomicalDays(Fraction)-Days-1.0)<.000001);

 auto SlowDisplay=Current,FastDisplay=Current;
 SlowDisplay.SetPresentationOrbitScale(1.0);
 FastDisplay.SetPresentationOrbitScale(120.0);
 constexpr int32_t ShipId=1,PlanetId=13;
 CHECK(SlowDisplay.DoNavigate(0,ShipId,0,0,PlanetId));
 CHECK(FastDisplay.DoNavigate(0,ShipId,0,0,PlanetId));
 const auto SlowPlanet=SlowDisplay.GetPlanetPresentationPositionAU(PlanetId);
 const auto FastPlanet=FastDisplay.GetPlanetPresentationPositionAU(PlanetId);
 CHECK(std::hypot(SlowPlanet.X-FastPlanet.X,SlowPlanet.Y-FastPlanet.Y,SlowPlanet.Z-FastPlanet.Z)>.001);
 for(int Tick=0;Tick<240;++Tick)
 {
  SlowDisplay.AdvanceTicks(1);FastDisplay.AdvanceTicks(1);
  CHECK(SlowDisplay.StateHash()==FastDisplay.StateHash());
  CHECK(SlowDisplay.FindShip(ShipId)->bNavigationArrived==FastDisplay.FindShip(ShipId)->bNavigationArrived);
  if(Tick==39)FastDisplay.SetPresentationOrbitScale(30.0);
 }
 CHECK(SlowDisplay.FindShip(ShipId)->bNavigationArrived && SlowDisplay.Serialize()==FastDisplay.Serialize());
 auto Broken=Resume;
 const_cast<FPaxCampaignState&>(Broken.GetState()).Setup.AstronomicalEpochOffsetMillionths=1;
 CHECK(!FPaxCampaign::Deserialize(Broken.Serialize(),Resume));

 auto Custom=New();
 const_cast<FPaxCampaignState&>(Custom.GetState()).Setup.AstronomicalDaysPerSimSecondMillionths=20000;
 CHECK(Custom.EnableFreeTravel() && Custom.EnableRangeTactics());
 Custom.AdvanceTicks(10);
 const double BeforeCustom=Custom.GetAstronomicalDays(Fraction);
 CHECK(Custom.EnableEscort(Remainder));
 CHECK(Custom.GetAstronomicalDays(Fraction)==BeforeCustom && Custom.GetState().Setup.AstronomicalEpochOffsetMillionths==0);
}

void PhysicalGroupFormationFitsPlanetOrbit()
{
 auto G=New();auto& S=const_cast<FPaxCampaignState&>(G.GetState());const auto Template=S.Ships.front();
 int Own=0;for(const auto& Ship:S.Ships)if(Ship.OwnerEmpireId==0)++Own;
 while(Own<64){auto Ship=Template;Ship.Id=S.NextShipId++;S.Ships.push_back(Ship);++Own;}
 CHECK(G.ValidateState());FPaxCampaignCommand C;C.Kind=EPaxCampaignCommandKind::Navigate;C.EmpireId=0;
 for(const auto& P:S.Planets)if(P.SystemId==1)C.PlanetId=P.Id;
 for(const auto& Ship:S.Ships)if(Ship.OwnerEmpireId==0)C.ShipIds.push_back(Ship.Id);
 CHECK(C.ShipIds.size()==64&&G.ApplyCommand(C));CHECK(G.ValidateState());
 for(int Id:C.ShipIds){const auto* Ship=G.FindShip(Id);CHECK(Ship);
  CHECK(std::hypot(Ship->FormationOffsetX,Ship->FormationOffsetY)<9.);
  CHECK(std::abs(Ship->NavigationTargetX)<12000&&std::abs(Ship->NavigationTargetY)<12000);}
 G.AdvanceTicks(400);CHECK(G.ValidateState());FPaxCampaign Loaded;CHECK(FPaxCampaign::Deserialize(G.Serialize(),Loaded));CHECK(G.StateHash()==Loaded.StateHash());
}
void GasHabitatRetainsClassFourResearchGate()
{
 auto G=New();int Gas=0,ColonyShip=0;
 for(const auto& P:G.GetState().Planets)if(P.SystemId==1&&P.TypeId==2)Gas=P.Id;
 for(const auto& Ship:G.GetState().Ships)if(Ship.OwnerEmpireId==0)
 {const auto* D=G.FindDesign(Ship.DesignId,Ship.DesignRevision);if(D&&FPaxCampaignCatalog::Hull(D->HullId)->Role=="Zivil")ColonyShip=Ship.Id;}
 CHECK(Gas&&ColonyShip);const auto Before=G.StateHash();CHECK(!G.CanColonize(0,Gas,ColonyShip));CHECK(!G.DoColonize(0,Gas,ColonyShip));CHECK(G.StateHash()==Before);
 auto& S=const_cast<FPaxCampaignState&>(G.GetState());std::function<void(int)> Grant=[&](int Id)
 {if(G.HasTech(0,Id))return;const auto* T=FPaxResearchCatalog::Tech(Id);CHECK(T);for(int Required:T->Prerequisites)Grant(Required);S.Empires[0].CompletedTechIds.push_back(Id);};
 Grant(FPaxResearchCatalog::TechByKey("bio_bevoelkerung_5")->Id);G.InvalidateDerivedStats();CHECK(G.ValidateState());
 CHECK(G.GetEffectiveStat(0,"kolonieKlasse",-1)==4);const auto Mass=G.FindPlanet(Gas)->Physical.MassEarthMillionths;
 CHECK(G.CanColonize(0,Gas,ColonyShip));CHECK(G.DoColonize(0,Gas,ColonyShip));CHECK(G.FindPlanet(Gas)->TypeId==2&&G.FindPlanet(Gas)->Physical.MassEarthMillionths==Mass);
 CHECK(G.ValidateState());FPaxCampaign Copy;CHECK(FPaxCampaign::Deserialize(G.Serialize(),Copy));CHECK(G.StateHash()==Copy.StateHash());
}
void PersistedFleetDefenseUsesPhysicalFormation()
{
 auto G=New();auto& State=const_cast<FPaxCampaignState&>(G.GetState());const auto Template=State.Ships.front();
 int Own=0,Home=0;for(const auto& P:State.Planets)if(P.OwnerEmpireId==0)Home=P.Id;
 for(const auto& Ship:State.Ships)if(Ship.OwnerEmpireId==0)++Own;
 while(Own<64){auto Ship=Template;Ship.Id=State.NextShipId++;State.Ships.push_back(Ship);++Own;}
 CHECK(Home&&G.ValidateState());FPaxCampaignCommand C;C.Kind=EPaxCampaignCommandKind::FleetAssign;C.EmpireId=0;C.DefinitionId=1;
 for(const auto& Ship:State.Ships)if(Ship.OwnerEmpireId==0)C.ShipIds.push_back(Ship.Id);
 CHECK(C.ShipIds.size()==64&&G.ApplyCommand(C));C.Kind=EPaxCampaignCommandKind::DefendOrbit;C.PlanetId=Home;C.ShipIds.clear();
 CHECK(G.ApplyCommand(C));G.AdvanceTicks(400);CHECK(G.ValidateState());
 const double RoundedGridBound=std::sqrt(63.)+std::sqrt(.5)+1e-12;
 auto CheckOrbit=[&](const FPaxCampaign& Domain)
 {
  const auto* Fleet=Domain.GetFleet(0,1);CHECK(Fleet&&Fleet->ShipIds.size()==64&&Fleet->DefensePlanetId==Home);
  const auto Planet=Domain.GetPlanetLocalPosition(Home);const double Approach=Domain.GetPlanetApproachRadiusNavigation(Home);
  CHECK(Approach>=1.&&Approach<20.);
  for(int Id:Fleet->ShipIds)
  {
   const auto* Ship=Domain.FindShip(Id);CHECK(Ship&&Ship->DefensePlanetId==Home&&Ship->NavigationPlanetId==Home);
   const double Offset=std::hypot(Ship->FormationOffsetX,Ship->FormationOffsetY);
   if(Offset>RoundedGridBound)std::cerr<<std::setprecision(17)<<"Persisted physical fleet formation ship="<<Id<<" offsetNAV="<<Offset<<" maxRoundedNAV="<<RoundedGridBound<<'\n';
   CHECK(Offset<=RoundedGridBound);CHECK(Ship->bNavigationArrived);
   const auto Point=Domain.GetShipLocalPosition(Id);
   CHECK(std::hypot(Point.X-Planet.X,Point.Y-Planet.Y)<=Approach+RoundedGridBound+1e-10);
   CHECK(std::abs(Point.X)<Domain.GetSystemNavigationBound(Ship->SystemId)&&std::abs(Point.Y)<Domain.GetSystemNavigationBound(Ship->SystemId));
  }
 };
 CheckOrbit(G);FPaxCampaign Loaded;CHECK(FPaxCampaign::Deserialize(G.Serialize(),Loaded));CHECK(Loaded.StateHash()==G.StateHash());
 G.AdvanceTicks(37);Loaded.AdvanceTicks(10);Loaded.AdvanceTicks(27);CHECK(G.StateHash()==Loaded.StateHash());CheckOrbit(Loaded);
 // An actual previously persisted Physical1 fleet can carry the old350NAV
 // offsets without changing Format4/Rules2. Its ongoing defense must reflow.
 auto Old=Loaded;auto& OldState=const_cast<FPaxCampaignState&>(Old.GetState());
 for(auto& Ship:OldState.Ships)if(Ship.OwnerEmpireId==0){Ship.FormationOffsetX=1500;Ship.FormationOffsetY=0;}
 CHECK(Old.ValidateState());FPaxCampaign Continued;CHECK(FPaxCampaign::Deserialize(Old.Serialize(),Continued));
 Continued.AdvanceTicks(100);CHECK(Continued.ValidateState());CheckOrbit(Continued);
 auto Tactics=Loaded;auto& TacticState=const_cast<FPaxCampaignState&>(Tactics.GetState());
 for(auto& Ship:TacticState.Ships)if(Ship.OwnerEmpireId==0){Ship.FormationOffsetX=1500;Ship.FormationOffsetY=0;}
 C.Kind=EPaxCampaignCommandKind::FleetTactic;C.Tactic=EPaxCampaignTactic::Shield;CHECK(Tactics.ApplyCommand(C));
 Tactics.AdvanceTicks(100);CHECK(Tactics.ValidateState());CheckOrbit(Tactics);
 auto Direct=Loaded;auto& DirectState=const_cast<FPaxCampaignState&>(Direct.GetState());DirectState.Fleets.clear();
 FPaxCampaignCommand Defend;Defend.Kind=EPaxCampaignCommandKind::DefendOrbit;Defend.EmpireId=0;Defend.PlanetId=Home;
 for(auto& Ship:DirectState.Ships)if(Ship.OwnerEmpireId==0)
 {Ship.FormationOffsetX=1500;Ship.FormationOffsetY=0;Defend.ShipIds.push_back(Ship.Id);}
 CHECK(Direct.ValidateState()&&Direct.ApplyCommand(Defend));Direct.AdvanceTicks(100);CHECK(Direct.ValidateState());
 for(int Id:Defend.ShipIds){const auto* Ship=Direct.FindShip(Id);CHECK(Ship&&Ship->DefensePlanetId==Home);
  CHECK(std::hypot(Ship->FormationOffsetX,Ship->FormationOffsetY)<=RoundedGridBound);}
 // The unchanged expanded legacy world retains its historical formation scale.
 FPaxCampaign Legacy;FPaxCampaignSetup Setup;Setup.bExpandedCatalog=true;Setup.PlayerRace.PresetId=2;Setup.PhysicalWorldVersion=0;
 CHECK(Legacy.NewGame(Setup)&&Legacy.SetEmpireAI(1,false));FPaxCampaignCommand Assign;Assign.Kind=EPaxCampaignCommandKind::FleetAssign;Assign.EmpireId=0;Assign.DefinitionId=1;
 for(const auto& Ship:Legacy.GetState().Ships)if(Ship.OwnerEmpireId==0)Assign.ShipIds.push_back(Ship.Id);
 CHECK(Legacy.ApplyCommand(Assign));const auto* Fleet=Legacy.GetFleet(0,1);CHECK(Fleet&&Fleet->ShipIds.size()==2);
 const auto* Second=Legacy.FindShip(Fleet->ShipIds[1]);CHECK(std::hypot(Second->FormationOffsetX,Second->FormationOffsetY)>300.);
}
void MaximumPhysicalPayloadAndAtomicOverflow()
{
 auto G=New(42,32);auto& S=const_cast<FPaxCampaignState&>(G.GetState());
 FPaxPhysicalStar Star;std::vector<FPaxCampaignPlanet> Template;FPaxCampaignPlanet Homes[2];
 for(const auto& P:S.Planets)if(P.OwnerEmpireId>=0&&P.OwnerEmpireId<2)Homes[P.OwnerEmpireId]=P;
 for(const auto& System:S.Systems)
 {std::vector<FPaxCampaignPlanet> Bodies;for(const auto& P:S.Planets)if(P.SystemId==System.Id)Bodies.push_back(P);
  if(Bodies.size()==8){Template=Bodies;Star=System.Physical;break;}}
 CHECK(Template.size()==8);S.Planets.clear();
 for(auto& System:S.Systems)
 {System.Physical=Star;for(auto P:Template)
  {P.Id=System.Id*10+P.OrbitIndex+1;P.SystemId=System.Id;P.OwnerEmpireId=-1;P.Population=0;P.Buildings.clear();
   if(P.OrbitIndex==1&&(System.Id==1||System.Id==32)){P.OwnerEmpireId=System.Id==1?0:1;P.Population=Homes[P.OwnerEmpireId].Population;P.Buildings=Homes[P.OwnerEmpireId].Buildings;}
   S.Planets.push_back(P);}}
 const auto Validation=G.ValidateState();if(!Validation)std::cerr<<"Maximum fixture validation: "<<Validation.Message<<'\n';
 CHECK(S.Planets.size()==256&&Validation);const auto Bytes=G.Serialize();
 CHECK(!Bytes.empty()&&Bytes.size()<FPaxCampaign::MaxSerializedBytes);
 FPaxCampaign Loaded;CHECK(FPaxCampaign::Deserialize(Bytes,Loaded));CHECK(Loaded.GetState().Planets.size()==256&&Loaded.StateHash()==G.StateHash());
 const auto OriginalHash=Loaded.StateHash();auto Extra=S.Planets.back();Extra.Id=329;Extra.OrbitIndex=8;S.Planets.push_back(Extra);
 CHECK(!G.ValidateState());CHECK(!FPaxCampaign::Deserialize(G.Serialize(),Loaded));CHECK(Loaded.StateHash()==OriginalHash);
}
}
int main()
{
 int Failed=0;for(const auto& Test:std::vector<std::pair<const char*,std::function<void()>>>{{"Kepler residual and period",SolverAndPeriod},{"physical generation bounds and HZ",GeneratedPhysicalBounds},{"neutral races and fair homes",NeutralRaceAndFairHomes},{"physical roundtrip and clock",RoundtripContinuationAndClock},{"orbital clock migration is phase preserving",ClockMigrationPreservesPhaseAndSpeedsUpEveryOrbit},{"actual legacy1/2/3 fixtures unchanged",ActualLegacyFixturesRemainLegacy},{"invalid physical state is atomic",InvalidPhysicalStateIsAtomic},{"64-ship physical planet formation remains bounded",PhysicalGroupFormationFitsPlanetOrbit},{"class4 research unlocks gas habitats",GasHabitatRetainsClassFourResearchGate},{"maximum256 body payload and atomic overflow",MaximumPhysicalPayloadAndAtomicOverflow},{"persisted64 fleet defense uses physical formation",PersistedFleetDefenseUsesPhysicalFormation}})
 try{Test.second();std::cout<<"PASS "<<Test.first<<'\n';}catch(const std::exception& E){++Failed;std::cerr<<"FAIL "<<Test.first<<": "<<E.what()<<'\n';}
 return Failed?1:0;
}
