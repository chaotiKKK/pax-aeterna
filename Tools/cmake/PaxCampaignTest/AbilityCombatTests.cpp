#include "FPaxCampaign.h"
#include "FPaxCampaignAbilities.h"
#include <algorithm>
#include <functional>
#include <iostream>
#include <stdexcept>
#define CHECK(X) do{if(!(X))throw std::runtime_error(#X);}while(false)
namespace
{
FPaxCampaignState& Mutable(FPaxCampaign& G){return const_cast<FPaxCampaignState&>(G.GetState());}
FPaxCampaign Game(int Style=0)
{
    FPaxCampaign G;FPaxCampaignSetup S;S.bExpandedCatalog=true;S.VisualStyle=Style;
    CHECK(G.NewGame(S));CHECK(G.SetEmpireAI(1,false));return G;
}
void Grant(FPaxCampaign& G,int Owner)
{
    auto& E=Mutable(G).Empires[Owner];E.CompletedTechIds.clear();
    for(int Id:FPaxResearchCatalog::TopologicalTechIds())
    {
        const auto* T=FPaxResearchCatalog::Tech(Id);
        if(T->RaceKey.empty() || T->RaceKey==G.GetEmpireRaceKey(Owner))E.CompletedTechIds.push_back(Id);
    }
    E.ResearchTechId=E.ResearchProgress=0;E.ResearchProjects.clear();E.bResearchPaused=false;
    E.Stock={1000000,1000000,1000000,0};G.InvalidateDerivedStats();
}
int OwnPlanet(const FPaxCampaign& G,int Owner)
{for(const auto& P:G.GetState().Planets)if(P.OwnerEmpireId==Owner)return P.Id;throw std::runtime_error("own planet missing");}
int OwnShip(const FPaxCampaign& G,int Owner)
{for(const auto& S:G.GetState().Ships)if(S.OwnerEmpireId==Owner && S.Hull>0)return S.Id;throw std::runtime_error("own ship missing");}
FPaxCampaignCommand Command(int Id,int Owner=0)
{FPaxCampaignCommand C;C.Kind=EPaxCampaignCommandKind::Ability;C.EmpireId=Owner;C.DefinitionId=Id;return C;}
void Roundtrip(FPaxCampaign& G)
{
    const auto Valid=G.ValidateState();if(!Valid)throw std::runtime_error("invalid state: "+Valid.Message);
    FPaxCampaign L;const auto Result=FPaxCampaign::Deserialize(G.Serialize(),L);
    if(!Result)throw std::runtime_error("decode: "+Result.Message);
    CHECK(G.StateHash()==L.StateHash());
}
void AddBuildingFor(FPaxCampaign& G,int Owner,const char* Key)
{
    const auto* Stat=FPaxResearchCatalog::StatByKey(Key);CHECK(Stat);
    for(const auto& B:FPaxResearchCatalog::Buildings())
    {
        if(!B.RaceKey.empty() && B.RaceKey!=G.GetEmpireRaceKey(Owner))continue;
        if(std::any_of(B.Stats.begin(),B.Stats.end(),[&](const auto& V){return V.StatId==Stat->Id && V.Value>0;}))
        {
            for(auto& P:Mutable(G).Planets)if(P.Id==OwnPlanet(G,Owner))
            {P.Buildings.push_back({B.Id,1});G.InvalidateDerivedStats();return;}
        }
    }
    throw std::runtime_error("support building missing");
}
void AnalysisAndRejections()
{
    auto G=Game();auto C=Command(8000);C.PlanetId=OwnPlanet(G,0);
    auto H=G.StateHash();CHECK(!G.ApplyCommand(C));CHECK(H==G.StateHash());
    Grant(G,0);const auto Energy=G.FindEmpire(0)->Stock.Energy;
    CHECK(G.ApplyCommand(C));CHECK(G.FindPlanet(C.PlanetId)->AnalysisMask&1u);
    CHECK(G.FindEmpire(0)->Stock.Energy==Energy-5);
    H=G.StateHash();CHECK(!G.ApplyCommand(C));CHECK(H==G.StateHash());
    C=Command(8001);C.PlanetId=OwnPlanet(G,1);H=G.StateHash();CHECK(!G.ApplyCommand(C));CHECK(H==G.StateHash());
    C.EmpireId=99;CHECK(!G.ApplyCommand(C));CHECK(H==G.StateHash());Roundtrip(G);
}
void TerraformAndCooldown()
{
    auto G=Game();Grant(G,0);auto C=Command(8001);C.PlanetId=OwnPlanet(G,0);
    CHECK(G.ApplyCommand(C));CHECK(G.FindPlanet(C.PlanetId)->Climate==1);
    const auto Deadline=G.FindEmpire(0)->AbilityReadyTick;CHECK(Deadline>G.GetState().Tick);
    auto Contact=Command(8009);Contact.X=1;CHECK(G.ApplyCommand(Contact));
    CHECK(G.FindEmpire(0)->AbilityReadyTick==Deadline);
    auto H=G.StateHash();CHECK(!G.ApplyCommand(C));CHECK(H==G.StateHash());
    Roundtrip(G);G.AdvanceTicks(static_cast<uint32_t>(Deadline-G.GetState().Tick));CHECK(G.ApplyCommand(C));Roundtrip(G);
}
void HumanDiplomacy()
{
    auto G=Game();Grant(G,0);Grant(G,1);
    // Offers climb one level at a time: at war only contact (8009) is allowed.
    auto Skipped=Command(8011);Skipped.X=1;CHECK(!G.ApplyCommand(Skipped));
    auto C=Command(8009);C.X=1;CHECK(G.ApplyCommand(C));
    CHECK(G.GetRelation(0,1)==EPaxCampaignRelation::War);CHECK(G.IsHostile(0,1));
    CHECK(G.GetState().Relations.size()==1);CHECK(G.GetState().Relations[0].PendingFromEmpireId==0);Roundtrip(G);
    auto Accept=Command(8013,1);Accept.X=0;CHECK(G.ApplyCommand(Accept));
    CHECK(G.GetRelation(0,1)==EPaxCampaignRelation::Contact);CHECK(!G.IsHostile(0,1));Roundtrip(G);
    auto Trade=Command(8010);Trade.X=1;CHECK(G.ApplyCommand(Trade));
    Accept=Command(8013,1);Accept.X=0;CHECK(G.ApplyCommand(Accept));
    CHECK(G.GetRelation(0,1)==EPaxCampaignRelation::Trade);
    auto Alliance=Command(8011);Alliance.X=1;CHECK(G.ApplyCommand(Alliance));
    Accept=Command(8013,1);Accept.X=0;CHECK(G.ApplyCommand(Accept));
    CHECK(G.GetRelation(0,1)==EPaxCampaignRelation::Alliance);CHECK(!G.IsHostile(0,1));Roundtrip(G);
    auto War=Command(8014,1);War.X=0;CHECK(G.ApplyCommand(War));CHECK(G.IsHostile(0,1));Roundtrip(G);
}
void DiplomacyExpiry()
{
    auto G=Game();Grant(G,0);auto C=Command(8009);C.X=1;CHECK(G.ApplyCommand(C));
    G.AdvanceTicks(1200);auto Accept=Command(8013,1);Accept.X=0;
    const auto H=G.StateHash();CHECK(!G.ApplyCommand(Accept));CHECK(H==G.StateHash());Roundtrip(G);
}
void LocalSupportAndRepair()
{
    auto G=Game();Grant(G,0);AddBuildingFor(G,0,"feldreparatur");
    const int Id=OwnShip(G,0);auto& S=*std::find_if(Mutable(G).Ships.begin(),Mutable(G).Ships.end(),[&](const auto& V){return V.Id==Id;});
    S.Hull=std::max(1,S.MaxHull/2);S.SystemId=G.FindPlanet(OwnPlanet(G,1))->SystemId;
    auto C=Command(8017);C.TargetShipId=Id;const auto H=G.StateHash();CHECK(!G.ApplyCommand(C));CHECK(H==G.StateHash());
    S.SystemId=G.FindPlanet(OwnPlanet(G,0))->SystemId;const auto Before=S.Hull;
    CHECK(G.ApplyCommand(C));CHECK(G.FindShip(Id)->Hull>Before);Roundtrip(G);
}
void CaptureAndFleetOwnership()
{
    auto G=Game();Grant(G,0);Grant(G,1);const int Id=OwnShip(G,1);
    FPaxCampaignCommand Assign;Assign.Kind=EPaxCampaignCommandKind::FleetAssign;Assign.EmpireId=1;Assign.DefinitionId=1;Assign.ShipIds={Id};CHECK(G.ApplyCommand(Assign));
    auto C=Command(8006);C.TargetShipId=Id;CHECK(G.ApplyCommand(C));
    CHECK(G.FindShip(Id)->OwnerEmpireId==0);CHECK(!G.GetFleet(1,1) || G.GetFleet(1,1)->ShipIds.empty());
    const auto* D=G.FindDesign(G.FindShip(Id)->DesignId,G.FindShip(Id)->DesignRevision);CHECK(D && D->bCaptured);
    CHECK(!G.CanShip(0,OwnPlanet(G,0),D->Id,D->Revision));Roundtrip(G);
}
void CombatChunking()
{
    auto A=Game();Grant(A,0);Grant(A,1);auto& S=Mutable(A);const int System=S.Ships.front().SystemId;
    for(auto& Ship:S.Ships){Ship.SystemId=System;Ship.LocalX=Ship.OwnerEmpireId==0 ? -1800:1800;Ship.LocalY=Ship.Id*200;}
    A.InvalidateDerivedStats();Roundtrip(A);FPaxCampaign B;CHECK(FPaxCampaign::Deserialize(A.Serialize(),B));
    A.AdvanceTicks(120);for(int I=0;I<120;++I)B.AdvanceTicks(1);
    CHECK(A.StateHash()==B.StateHash());CHECK(!A.GetState().Battles.empty());
    bool Changed=false;for(const auto& Ship:A.GetState().Ships)if(Ship.Hull<Ship.MaxHull)Changed=true;
    CHECK(Changed);Roundtrip(A);
}
}
int main()
{
    const std::vector<std::pair<const char*,std::function<void()>>> Cases={
        {"analysis and atomic rejections",AnalysisAndRejections},{"terraform and cooldown",TerraformAndCooldown},
        {"human diplomacy acceptance",HumanDiplomacy},{"offer expiry",DiplomacyExpiry},
        {"local support and repair",LocalSupportAndRepair},{"capture and fleet ownership",CaptureAndFleetOwnership},
        {"combat deterministic chunks",CombatChunking}};
    int Failed=0;for(const auto& Case:Cases)try{Case.second();std::cout<<"PASS "<<Case.first<<'\n';}catch(const std::exception& E){++Failed;std::cerr<<"FAIL "<<Case.first<<": "<<E.what()<<'\n';}
    std::cout<<Cases.size()-Failed<<'/'<<Cases.size()<<" ability/combat groups passed\n";return Failed ? 1:0;
}
