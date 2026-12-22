#include "FPaxCampaign.h"
#include <algorithm>
#include <iostream>
#include <stdexcept>
#define CHECK(x) do { if(!(x)) throw std::runtime_error(#x); } while(false)
static bool Has(const std::vector<int32_t>& ids,int32_t id){return std::find(ids.begin(),ids.end(),id)!=ids.end();}
int main(){try{
 int cases=0, closeHomes=0;
 for(int race=2;race<=4;++race)for(int seed=1;seed<=12;++seed){
  FPaxCampaignSetup setup;setup.bExpandedCatalog=true;setup.PlayerRace.PresetId=race;setup.FreeTravelVersion=1;setup.GalaxyFogOfWarVersion=0;setup.SystemCount=32;setup.Seed=seed;
  FPaxCampaign g;CHECK(g.NewGame(setup));CHECK(g.SetEmpireAI(1,false));
  int ship=0,ark=0;for(const auto& s:g.GetState().Ships)if(s.OwnerEmpireId==0 && s.Hull>0){const auto* d=g.FindDesign(s.DesignId,s.DesignRevision);const auto* h=FPaxCampaignCatalog::Hull(d->HullId);if(d->HullId==1||(h&&(h->Key=="sh_kolonie"||h->Key=="sh_org_samenkapsel"||h->Key=="sh_kri_garten")))ark=s.Id;else if(!ship)ship=s.Id;}
  CHECK(ship&&ark);const int origin=g.FindShip(ship)->SystemId;
  auto within2=g.GetSystemsWithinJumps(origin,2),within3=g.GetSystemsWithinJumps(origin,3);
  if(Has(within3,32))++closeHomes;
  int three=0,far=0;for(const auto& s:g.GetState().Systems){if(Has(within3,s.Id)&&!Has(within2,s.Id))three=s.Id;else if(s.Id!=origin&&!Has(within3,s.Id))far=s.Id;}
  if(!three||!far)continue;++cases;
  CHECK(g.CanMove(0,ship,three));CHECK(g.CanNavigate(0,ship,0,0,0,three));
  CHECK(g.CanMove(0,ship,far).Error==EPaxCampaignError::NoRoute);
  CHECK(g.CanNavigate(0,ship,0,0,0,far).Error==EPaxCampaignError::NoRoute);
  FPaxCampaignCommand cmd;cmd.Kind=EPaxCampaignCommandKind::Navigate;cmd.EmpireId=0;cmd.DestinationSystemId=far;cmd.ShipIds={ship,ark};
  const auto hash=g.StateHash();CHECK(!g.ApplyCommand(cmd));CHECK(g.StateHash()==hash);
  auto bytes=g.Serialize();FPaxCampaign loaded;CHECK(FPaxCampaign::Deserialize(bytes,loaded));CHECK(loaded.Serialize()==bytes);CHECK(!loaded.CanMove(0,ship,far));
  auto adjacent=g.GetNeighborSystemIds(origin);CHECK(!adjacent.empty());
  int neighbor=0;for(int id:adjacent)if(id!=32){neighbor=id;break;}CHECK(neighbor);
  auto& state=const_cast<FPaxCampaignState&>(g.GetState());
  auto* a=const_cast<FPaxCampaignShip*>(g.FindShip(ark));a->SystemId=far;
  int remotePlanet=0,nearPlanet=0;for(auto& p:state.Planets){if(p.OwnerEmpireId<0&&p.SystemId==far&&!remotePlanet)remotePlanet=p.Id;if(p.OwnerEmpireId<0&&p.SystemId==neighbor&&!nearPlanet)nearPlanet=p.Id;}
  CHECK(remotePlanet&&nearPlanet);CHECK(g.CanColonize(0,remotePlanet,ark).Error==EPaxCampaignError::NoRoute);
  CHECK(g.IsColonizationFrontier(0,neighbor));CHECK(!g.IsColonizationFrontier(0,far));
  a->SystemId=neighbor;
  // Raise the fixture's colony capability without bypassing the actual colonization check.
  auto* planet=const_cast<FPaxCampaignPlanet*>(g.FindPlanet(nearPlanet));planet->TypeId=1;
  auto result=g.CanColonize(0,nearPlanet,ark);
  if(!result){std::cerr<<"adjacent colony blocked by "<<result.Message<<"\n";throw std::runtime_error("adjacent colony available");}
  CHECK(g.DoColonize(0,nearPlanet,ark));CHECK(g.FindPlanet(nearPlanet)->OwnerEmpireId==0);
 }
 CHECK(cases>=18);CHECK(closeHomes==0);std::cout<<"PASS three races, "<<cases<<" galaxies: 3-hop limit, atomic groups, save roundtrip and adjacent colonies; homes within 3 links "<<closeHomes<<"/36\n";
 return 0;
 }catch(const std::exception& e){std::cerr<<"FAIL frontier range: "<<e.what()<<"\n";return 1;}}
