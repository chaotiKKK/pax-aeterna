#include "FPaxCampaign.h"
#include <algorithm>
#include <chrono>
#include <functional>
#include <iostream>
#include <set>
#include <stdexcept>
#include <string>
#define CHECK(V) do{if(!(V))throw std::runtime_error(#V);}while(false)
namespace {
constexpr uint64_t TickLimit=10000000;
std::set<int> UnionReached,UnionBuildings,UnionHulls,UnionCores,UnionModules;
int Failures=0;
std::set<std::string> Reported;
FPaxCampaignCommand Research(int Id){FPaxCampaignCommand C;C.Kind=EPaxCampaignCommandKind::Research;C.EmpireId=0;C.DefinitionId=Id;return C;}
void Require(FPaxCampaignResult R,const std::string& Context){if(!R)throw std::runtime_error(Context+": "+R.Message);}
void Advance(FPaxCampaign& G,uint32_t Ticks){CHECK(G.GetState().Tick+Ticks<=TickLimit);G.AdvanceTicks(Ticks);}
void Roundtrip(FPaxCampaign& G)
{
 const auto Valid=G.ValidateState();if(!Valid){const std::string Label="invalid save "+G.GetEmpireRaceKey(0)+": "+Valid.Message;if(Reported.insert(Label).second){++Failures;std::cerr<<"FAIL "<<Label<<" tick="<<G.GetState().Tick<<" baugewicht="<<G.GetEffectiveStat(0,"baugewicht",-1)<<std::endl;for(const auto& D:G.GetState().Designs){const auto* H=FPaxCampaignCatalog::Hull(D.HullId);if(G.GetDesignMass(D)>H->Mass)std::cerr<<"  OVERLOAD owner="<<D.OwnerEmpireId<<" design="<<D.Id<<" hull="<<H->Key<<" mass="<<G.GetDesignMass(D)<<" capacity="<<H->Mass<<std::endl;}}return;}FPaxCampaign Loaded;Require(FPaxCampaign::Deserialize(G.Serialize(),Loaded),"load");CHECK(Loaded.StateHash()==G.StateHash());Advance(G,17);Advance(Loaded,17);CHECK(Loaded.StateHash()==G.StateHash());G=std::move(Loaded);
}
void AddClosure(int Id,std::set<int>& Out)
{if(!Out.insert(Id).second)return;for(int P:FPaxResearchCatalog::Tech(Id)->Prerequisites)AddClosure(P,Out);}
bool Allowed(const std::string& Race,const std::string& Owner){return Race.empty()||Race==Owner;}
void TryLab(FPaxCampaign& G)
{
 if(!G.GetState().Jobs.empty())return;
 for(auto It=FPaxResearchCatalog::Buildings().rbegin();It!=FPaxResearchCatalog::Buildings().rend();++It)
  if(It->Key.find("pb_labor_")==0&&G.CanBuilding(0,11,It->Id)){
   FPaxCampaignCommand C;C.Kind=EPaxCampaignCommandKind::Building;C.EmpireId=0;C.PlanetId=11;C.DefinitionId=It->Id;Require(G.ApplyCommand(C),"paid laboratory upgrade");std::cout<<"  BUILD "<<It->Key<<" tick="<<G.GetState().Tick<<std::endl;break;
  }
}
void ControlSamples(FPaxCampaign& G)
{
 std::vector<int> Ready;for(int Id:FPaxResearchCatalog::TopologicalTechIds())if(G.CanResearch(0,Id))Ready.push_back(Id);CHECK(Ready.size()>1);
 Require(G.ApplyCommand(Research(Ready[0])),"start sample");Advance(G,17);const auto Work=G.GetResearchWork(0,Ready[0]);CHECK(Work>0);
 FPaxCampaignCommand C;C.Kind=EPaxCampaignCommandKind::ResearchControl;C.EmpireId=0;C.X=0;Require(G.ApplyCommand(C),"pause sample");Advance(G,7);CHECK(G.GetResearchWork(0,Ready[0])==Work);Roundtrip(G);CHECK(G.GetResearchWork(0,Ready[0])==Work);C.X=1;Require(G.ApplyCommand(C),"resume sample");
 Require(G.ApplyCommand(Research(Ready[1])),"switch sample");Advance(G,13);CHECK(G.GetResearchWork(0,Ready[0])==Work);Require(G.ApplyCommand(Research(Ready[0])),"return sample");CHECK(G.GetResearchWork(0,Ready[0])==Work);
 C.X=2;Require(G.ApplyCommand(C),"cancel sample");CHECK(G.GetResearchWork(0,Ready[0])==Work);CHECK(!G.FindEmpire(0)->ResearchTechId);Roundtrip(G);
}
void PayAndBuild(FPaxCampaign& G,const char* Key)
{
 const auto* B=FPaxResearchCatalog::BuildingByKey(Key);CHECK(B);
 for(int Attempt=0;Attempt<10000;++Attempt){const auto R=G.CanBuilding(0,11,B->Id);if(R){FPaxCampaignCommand C;C.Kind=EPaxCampaignCommandKind::Building;C.EmpireId=0;C.PlanetId=11;C.DefinitionId=B->Id;Require(G.ApplyCommand(C),std::string("build ")+Key);while(!G.GetState().Jobs.empty())Advance(G,240);return;}
  if(R.Error!=EPaxCampaignError::InsufficientResources&&R.Error!=EPaxCampaignError::Busy)throw std::runtime_error(std::string("build ")+Key+": "+R.Message);Advance(G,240);
 }
 throw std::runtime_error(std::string("economy unable to pay ")+Key);
}
void EndgameUnlocks(FPaxCampaign& G)
{
 const auto Race=G.GetEmpireRaceKey(0);while(!G.GetState().Jobs.empty())Advance(G,240);
 int Buildings=0,Hulls=0,Cores=0,Modules=0;
 for(const auto& B:FPaxCampaignCatalog::Buildings())if(B.Id>=2000&&Allowed(B.RaceKey,Race)){
  CHECK(G.HasTech(0,B.RequiredTechId));FPaxCampaignCommand Probe;Probe.Kind=EPaxCampaignCommandKind::Building;Probe.EmpireId=0;Probe.PlanetId=11;Probe.DefinitionId=B.Id;const auto R=G.CanCommand(Probe);UnionBuildings.insert(B.Id);
  if(!R&&R.Error!=EPaxCampaignError::InsufficientResources&&R.Error!=EPaxCampaignError::Locked)throw std::runtime_error("building availability "+B.Key+": "+R.Message);
  if(!R&&R.Error==EPaxCampaignError::Locked&&R.Message.find("Ausbaustufe")==std::string::npos&&R.Message.find("Systembau")==std::string::npos&&R.Message.find("Maximale")==std::string::npos)throw std::runtime_error("building research gate "+B.Key+": "+R.Message);++Buildings;
 }
 const FPaxCampaignCoreDefinition* BestCore=nullptr;for(const auto& C:FPaxCampaignCatalog::Cores())if(C.Id>=10000&&G.HasTech(0,C.RequiredTechId)&&(!BestCore||C.PowerOutput>BestCore->PowerOutput))BestCore=&C;CHECK(BestCore);
 const FPaxCampaignHullDefinition* Largest=nullptr;for(const auto& H:FPaxCampaignCatalog::Hulls())if(H.Id>=3000&&Allowed(H.RaceKey,Race)&&(!Largest||H.ModuleSlots>Largest->ModuleSlots||(H.ModuleSlots==Largest->ModuleSlots&&H.Mass>Largest->Mass)))Largest=&H;CHECK(Largest);
 for(const auto& H:FPaxCampaignCatalog::Hulls())if(H.Id>=3000&&Allowed(H.RaceKey,Race)){CHECK(G.HasTech(0,H.RequiredTechId));Require(G.CanDesign(0,"Hull unlock probe",H.Id,BestCore->Id,{}),"hull "+H.Key);++Hulls;UnionHulls.insert(H.Id);}
 for(const auto& C:FPaxCampaignCatalog::Cores())if(C.Id>=10000){CHECK(G.HasTech(0,C.RequiredTechId));Require(G.CanDesign(0,"Core unlock probe",Largest->Id,C.Id,{}),"core "+C.Key);++Cores;UnionCores.insert(C.Id);}
 for(const auto& M:FPaxCampaignCatalog::Modules())if(M.Id>=20000){const auto* T=FPaxResearchCatalog::Tech(M.RequiredTechId);CHECK(T);if(!Allowed(T->RaceKey,Race)){CHECK(!G.CanDesign(0,"Foreign module",Largest->Id,BestCore->Id,{M.Id}));continue;}CHECK(G.HasTech(0,M.RequiredTechId));Require(G.CanDesign(0,"Module unlock probe",Largest->Id,BestCore->Id,{M.Id}),"module "+M.Key);++Modules;UnionModules.insert(M.Id);}
 PayAndBuild(G,"ob_werft_4");PayAndBuild(G,"pb_lager_3");
 for(const auto& H:FPaxCampaignCatalog::Hulls())if(H.Id>=3000&&Allowed(H.RaceKey,Race)){
  FPaxCampaignCommand C;C.Kind=EPaxCampaignCommandKind::Design;C.EmpireId=0;C.Name="Endgame hull "+H.Key;C.HullId=H.Id;C.CoreId=BestCore->Id;const auto D=G.ApplyCommand(C);Require(D,"save hull design "+H.Key);FPaxCampaignCommand Ship;Ship.Kind=EPaxCampaignCommandKind::Ship;Ship.EmpireId=0;Ship.PlanetId=11;Ship.DesignId=D.EntityId;const auto R=G.CanCommand(Ship);
  if(!R&&R.Error!=EPaxCampaignError::InsufficientResources){std::cerr<<"FAIL ENDGAME "<<Race<<" "<<H.Key<<" hullSlots="<<H.ModuleSlots<<" yardSlots="<<G.GetShipyardMaxHullSlots(0,11)<<" : "<<R.Message<<std::endl;++Failures;}
 }
 // The largest equipped design must accept exactly its declared slot capacity.
 const FPaxCampaignModuleDefinition* One=nullptr;for(const auto& M:FPaxCampaignCatalog::Modules())if(M.Id>=20000&&M.Kind==EPaxCampaignModuleKind::Weapon&&M.Slots==1&&G.HasTech(0,M.RequiredTechId)&&(!One||M.Mass<One->Mass))One=&M;CHECK(One);
 FPaxCampaignDesign Full;Full.OwnerEmpireId=0;Full.HullId=Largest->Id;Full.CoreId=BestCore->Id;const int Slots=G.GetDesignModuleSlots(Full);Full.ModuleIds.assign(Slots,One->Id);Require(G.CanDesign(0,"Full slot endgame",Full.HullId,Full.CoreId,Full.ModuleIds),"largest full-slot design");Full.ModuleIds.push_back(One->Id);CHECK(!G.CanDesign(0,"Over slot endgame",Full.HullId,Full.CoreId,Full.ModuleIds));

 FPaxCampaignCommand Final;Final.Kind=EPaxCampaignCommandKind::Design;Final.EmpireId=0;Final.Name="Largest paid endgame ship";Final.HullId=Largest->Id;Final.CoreId=BestCore->Id;Final.ModuleIds={One->Id};const auto Blueprint=G.ApplyCommand(Final);Require(Blueprint,"endgame design command");Final.Kind=EPaxCampaignCommandKind::Ship;Final.PlanetId=11;Final.DesignId=Blueprint.EntityId;
 for(int Attempts=0;!G.CanCommand(Final)&&Attempts<2000;++Attempts){const auto R=G.CanCommand(Final);if(R.Error!=EPaxCampaignError::InsufficientResources)Require(R,"endgame ship command");Advance(G,240);}Require(G.CanCommand(Final),"endgame ship affordable");const auto Before=G.FindEmpire(0)->Stock.Alloys;Require(G.ApplyCommand(Final),"paid endgame ship construction");CHECK(G.FindEmpire(0)->Stock.Alloys<Before);while(!G.GetState().Jobs.empty())Advance(G,240);bool Built=false;for(const auto& Ship:G.GetState().Ships)if(Ship.DesignId==Blueprint.EntityId&&Ship.Hull>0)Built=true;CHECK(Built);
 Roundtrip(G);std::cout<<"UNLOCKS "<<Race<<" buildings="<<Buildings<<" hulls="<<Hulls<<" cores="<<Cores<<" modules="<<Modules<<" largestSlots="<<Slots<<" yardSlots="<<G.GetShipyardMaxHullSlots(0,11)<<std::endl;
}
void Run(int Style)
{
 const auto Started=std::chrono::steady_clock::now();FPaxCampaign G;FPaxCampaignSetup S;S.bExpandedCatalog=true;S.VisualStyle=Style;S.PlayerRace.PresetId=2+Style;Require(G.NewGame(S),"new game");Require(G.SetEmpireAI(1,false),"AI off");CHECK(G.FindEmpire(0)->Race.PresetId==2+Style);CHECK(G.FindEmpire(0)->Race.TraitIds.empty());CHECK(G.GetEmpireVisualStyle(0)==Style);const auto Race=G.GetEmpireRaceKey(0);const int Initial=static_cast<int>(G.FindEmpire(0)->CompletedTechIds.size());int AllowedCount=0;for(const auto& T:FPaxResearchCatalog::Technologies())if(Allowed(T.RaceKey,Race))++AllowedCount;
 std::cout<<"START "<<Race<<" allowed="<<AllowedCount<<" initial="<<Initial<<std::endl;ControlSamples(G);
 std::set<int> Priorities;AddClosure(FPaxResearchCatalog::TechByKey("el_ki_9")->Id,Priorities);AddClosure(FPaxResearchCatalog::TechByKey("ind_bergbau_6")->Id,Priorities);int Completed=Initial;
 while(Completed<AllowedCount){CHECK(std::chrono::steady_clock::now()-Started<std::chrono::minutes(10));TryLab(G);const FPaxResearchTechDefinition* Choice=nullptr;
  for(int Id:FPaxResearchCatalog::TopologicalTechIds()){const auto* T=FPaxResearchCatalog::Tech(Id);if(!Allowed(T->RaceKey,Race)||G.HasTech(0,Id)||!G.CanResearch(0,Id))continue;if(!Choice||Priorities.count(T->Id)>Priorities.count(Choice->Id)||(Priorities.count(T->Id)==Priorities.count(Choice->Id)&&T->CostFP<Choice->CostFP))Choice=T;}
  if(!Choice)throw std::runtime_error("DAG deadlock "+Race+" completed="+std::to_string(Completed));Require(G.ApplyCommand(Research(Choice->Id)),"research "+Choice->Key);
  while(!G.HasTech(0,Choice->Id)){TryLab(G);const auto ETA=G.GetResearchEtaTicks(0);if(ETA<=0)throw std::runtime_error("research stopped "+Choice->Key);Advance(G,static_cast<uint32_t>(std::min<int64_t>(ETA,2400)));}
  ++Completed;UnionReached.insert(Choice->Id);if(Choice->Key=="ind_materialien_3"){for(const auto& D:G.GetState().Designs)CHECK(G.GetDesignMass(D)<=FPaxCampaignCatalog::Hull(D.HullId)->Mass);Roundtrip(G);}if((Completed-Initial)%25==0){std::cout<<"PROGRESS "<<Race<<" completed="<<Completed<<"/"<<AllowedCount<<" tick="<<G.GetState().Tick<<" rate="<<G.GetResearchRateFPPerMinute(0)/100.0<<std::endl;Roundtrip(G);}
 }
 for(const auto& T:FPaxResearchCatalog::Technologies())if(Allowed(T.RaceKey,Race)){CHECK(G.HasTech(0,T.Id));UnionReached.insert(T.Id);}else CHECK(!G.HasTech(0,T.Id));EndgameUnlocks(G);
 std::cout<<"COMPLETE "<<Race<<" researched="<<Completed-Initial<<" initial="<<Initial<<" tick="<<G.GetState().Tick<<" seconds="<<std::chrono::duration<double>(std::chrono::steady_clock::now()-Started).count()<<std::endl;
}
}
int main(){for(int Style=0;Style<3;++Style)try{Run(Style);}catch(const std::exception& E){++Failures;std::cerr<<"FAIL STYLE "<<Style<<": "<<E.what()<<std::endl;}if(UnionReached.size()!=FPaxResearchCatalog::Technologies().size()){++Failures;std::cerr<<"FAIL reached union "<<UnionReached.size()<<"/"<<FPaxResearchCatalog::Technologies().size()<<std::endl;}if(UnionBuildings.size()!=FPaxResearchCatalog::Buildings().size()){++Failures;std::cerr<<"FAIL building union "<<UnionBuildings.size()<<std::endl;}if(UnionHulls.size()!=FPaxResearchCatalog::Hulls().size()){++Failures;std::cerr<<"FAIL hull union "<<UnionHulls.size()<<std::endl;}size_t ExpectedModules=0;for(const auto& M:FPaxCampaignCatalog::Modules())if(M.Id>=20000)++ExpectedModules;if(UnionModules.size()!=ExpectedModules){++Failures;std::cerr<<"FAIL module union "<<UnionModules.size()<<"/"<<ExpectedModules<<std::endl;}std::cout<<"RESULT failures="<<Failures<<" union="<<UnionReached.size()<<" buildings="<<UnionBuildings.size()<<" hulls="<<UnionHulls.size()<<" cores="<<UnionCores.size()<<" modules="<<UnionModules.size()<<std::endl;return Failures?1:0;}
