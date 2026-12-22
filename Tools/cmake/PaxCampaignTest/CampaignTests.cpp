#include "FPaxCampaign.h"
#include <algorithm>
#include <cstdio>
#include <functional>
#include <stdexcept>
#include <cmath>
#include <set>
#include "FGalaxyGenerator.h"
#include "FPaxSimTypes.h"
#include "FPaxResearchCatalog.h"
#include "CampaignV1Fixture.inc"

#define CHECK(Expression) do { if (!(Expression)) throw std::runtime_error(#Expression); } while (false)

namespace
{
FPaxCampaign NewCampaign(int Seed = 42)
{
    FPaxCampaign Game;
    FPaxCampaignSetup Setup; Setup.Seed = Seed;
    CHECK(Game.NewGame(Setup).Ok());
    CHECK(Game.SetEmpireAI(1, false).Ok());
    return Game;
}
int Home(const FPaxCampaign& Game, int Empire = 0)
{
    for (const auto& Planet : Game.GetState().Planets) if (Planet.OwnerEmpireId == Empire) return Planet.Id;
    throw std::runtime_error("home colony missing");
}
void Research(FPaxCampaign& Game, int Tech)
{
    if (Game.HasTech(0, Tech)) return;
    const auto* Definition = FPaxCampaignCatalog::Tech(Tech); CHECK(Definition);
    for (int Required : Definition->Prerequisites) Research(Game, Required);
    CHECK(Game.DoResearch(0, Tech).Ok());
    Game.AdvanceTicks(1000);
    CHECK(Game.HasTech(0, Tech));
}
void Yard(FPaxCampaign& Game)
{
    Research(Game, 1);
    CHECK(Game.DoBuilding(0, Home(Game), 5).Ok());
    Game.AdvanceTicks(100);
}
int Corvette(const FPaxCampaign& Game, int Empire)
{
    for (const auto& Ship : Game.GetState().Ships)
    {
        const auto* Design = Game.FindDesign(Ship.DesignId, Ship.DesignRevision);
        if (Ship.OwnerEmpireId == Empire && Ship.Hull > 0 && Design && Design->HullId == 2) return Ship.Id;
    }
    throw std::runtime_error("corvette missing");
}
void InvalidAtomic()
{
    FPaxCampaign Game;
    CHECK(!Game.DoResearch(0, 1).Ok());
    Game = NewCampaign();
    const uint64_t Hash = Game.StateHash();
    CHECK(!Game.DoBuilding(0, Home(Game, 1), 1).Ok());
    CHECK(!Game.DoBuilding(0, Home(Game), 999).Ok());
    CHECK(!Game.DoResearch(0, 8).Ok());
    CHECK(!Game.DoDesign(0, "Invalid", 999, 6, {1}).Ok());
    CHECK(!Game.DoDesign(0, "Invalid", 2, 999, {1}).Ok());
    CHECK(!Game.DoDesign(0, "Invalid", 2, 6, {999}).Ok());
    CHECK(!Game.DoDesign(0, "Invalid", 2, 6, {6}).Ok());
    CHECK(!Game.DoMove(0, Corvette(Game, 1), 1).Ok());
    CHECK(!Game.DoShip(0, Home(Game), 999).Ok());
    FPaxCampaignCommand Unknown; Unknown.Kind=static_cast<EPaxCampaignCommandKind>(999);
    CHECK(!Game.ApplyCommand(Unknown).Ok()); CHECK(!Game.CanCommand(Unknown).Ok());
    CHECK(Game.StateHash() == Hash);
    FPaxCampaignSetup Bad; Bad.SystemCount = 9;
    CHECK(!Game.NewGame(Bad).Ok()); CHECK(Game.StateHash() == Hash);
    Bad.SystemCount=8; Bad.PlayerRace.PresetId=-1; Bad.PlayerRace.TraitIds = {}; Bad.PlayerRace.Name = "Bad\nName";
    CHECK(!Game.NewGame(Bad).Ok()); CHECK(Game.StateHash() == Hash);
    Bad.SystemCount = 8; Bad.PlayerRace.PresetId = -1; Bad.PlayerRace.Name = "Custom"; Bad.PlayerRace.TraitIds = {1,1};
    CHECK(!Game.NewGame(Bad).Ok()); CHECK(Game.StateHash() == Hash);
}
void GatesAndPower()
{
    auto Game = NewCampaign();
    CHECK(!Game.CanBuilding(0, Home(Game), 5).Ok());
    CHECK(!Game.CanDesign(0, "Cruiser", 3, 6, {1}).Ok());
    CHECK(!Game.CanDesign(0, "Ion", 2, 6, {2}).Ok());
    Research(Game, 2);
    CHECK(Game.CanDesign(0, "Ion", 2, 6, {2}).Ok());
    CHECK(!Game.HasTech(1, 2));
    const auto* StarterCore = FPaxCampaignCatalog::Core(6); CHECK(StarterCore);
    CHECK(StarterCore->PowerOutput > 0);
    Research(Game, 5);
    CHECK(!Game.CanDesign(0, "Overloaded", 3, 6, {2,2,2,2}).Ok());
    Research(Game, 6);
    CHECK(Game.CanDesign(0, "Powered", 3, 10, {2,2,2,2}).Ok());
    CHECK(!Game.CanDesign(0, "Slots", 2, 10, {1,1,1}).Ok());
}
void JobsAndRevisions()
{
    auto Game = NewCampaign(); Yard(Game);
    auto First = Game.DoDesign(0, "Aster", 2, 6, {1}); CHECK(First.Ok());
    const auto Before = Game.FindEmpire(0)->Stock;
    auto Ordered = Game.DoShip(0, Home(Game), First.EntityId); CHECK(Ordered.Ok());
    CHECK(Game.FindEmpire(0)->Stock.Alloys < Before.Alloys);
    CHECK(Game.GetState().Jobs.back().DesignRevision == 1);
    auto Second = Game.DoDesign(0, "Aster MkII", 2, 6, {1,5}, First.EntityId); CHECK(Second.Ok());
    CHECK(Second.Revision == 2);
    CHECK(Game.FindDesign(First.EntityId, 1)->ModuleIds.size() == 1);
    CHECK(Game.GetState().Jobs.back().DesignRevision == 1);
    const size_t Ships = Game.GetState().Ships.size();
    const auto Hash = Game.StateHash();
    CHECK(!Game.DoShip(0, Home(Game), First.EntityId).Ok()); CHECK(Game.StateHash() == Hash);
    Game.AdvanceTicks(100);
    CHECK(Game.GetState().Ships.size() == Ships + 1);
    const auto Built = Game.GetState().Ships.back();
    CHECK(Built.DesignId == First.EntityId && Built.DesignRevision == 1);
    CHECK(Game.DoRefit(0, Home(Game), Built.Id, First.EntityId, 2).Ok());
    Game.AdvanceTicks(100);
    CHECK(Game.FindShip(Built.Id)->DesignRevision == 2);
    CHECK(Game.FindShip(Built.Id)->Hull <= Built.Hull);
    const int LevelBefore = Game.FindPlanet(Home(Game))->Buildings.front().Level;
    CHECK(Game.DoBuilding(0, Home(Game), 1).Ok());
    CHECK(Game.FindPlanet(Home(Game))->Buildings.front().Level == LevelBefore);
    Game.AdvanceTicks(100);
    CHECK(Game.FindPlanet(Home(Game))->Buildings.front().Level == LevelBefore + 1);
}
void TickAndRace()
{
    auto A = NewCampaign(77), B = NewCampaign(77);
    CHECK(A.DoResearch(0, 2).Ok()); CHECK(B.DoResearch(0, 2).Ok());
    A.AdvanceTicks(240);
    for (int I=0; I<80; ++I) B.AdvanceTicks(3);
    CHECK(A.StateHash() == B.StateHash());
    const auto Hash = B.StateHash(); B.AdvanceTicks(0); CHECK(B.StateHash() == Hash);
    CHECK(A.GetState().Ships.size() == 4); // no free ships from clock advancement
    FPaxCampaignSetup Setup; Setup.Seed = 77; Setup.PlayerRace.PresetId = -1;
    Setup.PlayerRace.Name = "Explorers"; Setup.PlayerRace.TraitIds = {7,2};
    FPaxCampaign Custom; CHECK(Custom.NewGame(Setup).Ok());
    CHECK(Custom.FindEmpire(0)->Race.Name == "Explorers"); CHECK(Custom.GetState().PlayerEmpireId == 0);
    CHECK(Custom.GetState().Planets.size() == 24);
    for (const auto& P : Custom.GetState().Planets) CHECK(P.Id == P.SystemId*10 + P.OrbitIndex+1);
    FPaxCampaignSetup Other; Other.Seed = 78;
    FPaxCampaign C; CHECK(C.NewGame(Other).Ok()); CHECK(C.GetState().Systems.front().X != A.GetState().Systems.front().X
        || C.GetState().Systems.front().Y != A.GetState().Systems.front().Y);
}
void Combat()
{
    auto A = NewCampaign(), B = NewCampaign();
    const int Ship = Corvette(A, 0), Enemy = Corvette(A, 1);
    const int Target = B.FindPlanet(Home(B,1))->SystemId;
    CHECK(A.DoMove(0, Ship, Target).Ok()); CHECK(B.DoMove(0, Ship, Target).Ok());
    for (int I=0; I<500 && A.GetState().Battles.empty(); ++I) { A.AdvanceTicks(1); B.AdvanceTicks(1); }
    CHECK(!A.GetState().Battles.empty()); CHECK(A.StateHash() == B.StateHash());
    const int Battle = A.GetState().Battles.back().Id;
    CHECK(A.FindBattle(Battle)->bActive);
    CHECK(A.DoTactic(0, Ship, EPaxCampaignTactic::Breakthrough).Ok());
    CHECK(B.DoTactic(0, Ship, EPaxCampaignTactic::Breakthrough).Ok());
    CHECK(A.DoTarget(0, Ship, Enemy).Ok()); CHECK(B.DoTarget(0, Ship, Enemy).Ok());
    const auto Saved = A.Serialize(); FPaxCampaign Resume; CHECK(FPaxCampaign::Deserialize(Saved, Resume).Ok());
    A.AdvanceTicks(60); B.AdvanceTicks(60); Resume.AdvanceTicks(60);
    CHECK(A.StateHash() == B.StateHash()); CHECK(A.StateHash() == Resume.StateHash());
    CHECK(!A.FindBattle(Battle)->bActive || A.FindShip(Ship)->Hull < A.FindShip(Ship)->MaxHull
        || A.FindShip(Enemy)->Hull < A.FindShip(Enemy)->MaxHull);
    auto Retreat = NewCampaign(); CHECK(Retreat.DoMove(0, Corvette(Retreat,0), Target).Ok());
    while (Retreat.GetState().Battles.empty()) Retreat.AdvanceTicks(1);
    const int Retreating = Corvette(Retreat,0);
    CHECK(Retreat.DoRetreat(0, Retreating).Ok()); Retreat.AdvanceTicks(20);
    CHECK(Retreat.FindShip(Retreating)->BattleId == 0);
}
void Codec()
{
    auto Game = NewCampaign(123); Yard(Game);
    auto Design = Game.DoDesign(0, "Codec", 2, 6, {1}); CHECK(Design.Ok());
    CHECK(Game.DoShip(0, Home(Game), Design.EntityId).Ok()); Game.AdvanceTicks(3);
    auto Bytes = Game.Serialize(); CHECK(!Bytes.empty());
    FPaxCampaign Copy; CHECK(FPaxCampaign::Deserialize(Bytes, Copy).Ok()); CHECK(Game.StateHash() == Copy.StateHash());
    Game.AdvanceTicks(80); Copy.AdvanceTicks(80); CHECK(Game.StateHash() == Copy.StateHash());
    const uint64_t Before = Copy.StateHash();
    auto Bad = Bytes; Bad[Bad.size()/2] ^= 0x5a; CHECK(!FPaxCampaign::Deserialize(Bad, Copy).Ok()); CHECK(Copy.StateHash() == Before);
    Bad = Bytes; Bad.resize(Bad.size()/2); CHECK(!FPaxCampaign::Deserialize(Bad, Copy).Ok()); CHECK(Copy.StateHash() == Before);
    Bad.assign(4*1024*1024+1, 0); CHECK(!FPaxCampaign::Deserialize(Bad, Copy).Ok()); CHECK(Copy.StateHash() == Before);
    Bad = Bytes; Bad[8] = 99; CHECK(!FPaxCampaign::Deserialize(Bad, Copy).Ok()); CHECK(Copy.StateHash() == Before);
    auto Invalid = Game;
    const_cast<FPaxCampaignState&>(Invalid.GetState()).Ships.front().DesignId = 999999;
    CHECK(!FPaxCampaign::Deserialize(Invalid.Serialize(), Copy).Ok()); CHECK(Copy.StateHash() == Before);
    CHECK(Game.ValidateState().Ok());
}
void FlagshipAndTactics()
{
    auto Game=NewCampaign(); Research(Game,8); Yard(Game);
    const_cast<FPaxCampaignState&>(Game.GetState()).Empires[0].Stock={100000,100000,100000,100000};
    auto Design=Game.DoDesign(0,"Command",5,11,{7,1,4}); CHECK(Design.Ok());
    const auto FirstShip=Game.DoShip(0,Home(Game),Design.EntityId);if(!FirstShip)throw std::runtime_error("first flagship order: "+FirstShip.Message);Game.AdvanceTicks(70);
    const auto SecondShip=Game.DoShip(0,Home(Game),Design.EntityId);if(!SecondShip)throw std::runtime_error("second flagship order: "+SecondShip.Message);Game.AdvanceTicks(70);
    std::vector<int> Flags;
    for(const auto& Ship:Game.GetState().Ships) if(Ship.DesignId==Design.EntityId) Flags.push_back(Ship.Id);
    CHECK(Flags.size()==2);
    const int EnemySystem=Game.FindPlanet(Home(Game,1))->SystemId;
    for(int Id:Flags) CHECK(Game.DoMove(0,Id,EnemySystem).Ok());
    for(int I=0;I<500 && Game.GetState().Battles.empty();++I) Game.AdvanceTicks(1);
    CHECK(!Game.GetState().Battles.empty());
    const int Battle=Game.GetState().Battles.back().Id;
    CHECK(Game.CommandBonusPercent(0,Battle)==10);
    CHECK(Game.FindShip(Flags[0])->BattleX!=Game.FindShip(Flags[1])->BattleX || Game.FindShip(Flags[0])->BattleY!=Game.FindShip(Flags[1])->BattleY);
    const int BeforeX=Game.FindShip(Flags[0])->BattleX;
    CHECK(Game.DoBattleMove(0,Flags[0],0,2000).Ok()); Game.AdvanceTicks(1);
    CHECK(Game.FindShip(Flags[0])->BattleX!=BeforeX);
    auto Ending=Game;
    const int Foe=Corvette(Ending,1);
    auto& Fixture=const_cast<FPaxCampaignState&>(Ending.GetState());
    for(auto& S:Fixture.Ships)
    {
        if(S.Id==Foe) {S.Hull=1;S.Shield=0;S.BattleX=5000;S.BattleY=0;}
        if(S.Id==Flags[1]) {S.BattleX=4000;S.BattleY=0;S.CooldownTicks=0;}
    }
    CHECK(Ending.DoTarget(0,Flags[1],Foe).Ok()); CHECK(Ending.DoRetreat(0,Flags[0]).Ok());
    if(!Ending.ValidateState().Ok()) throw std::runtime_error("fixture before ending: "+Ending.ValidateState().Message);
    Ending.AdvanceTicks(12);
    if(!Ending.ValidateState().Ok()) throw std::runtime_error("retreat after battle ending: "+Ending.ValidateState().Message);
    CHECK(Game.DoRetreat(0,Flags[0]).Ok()); CHECK(Game.CommandBonusPercent(0,Battle)==10);
    CHECK(Game.DoRetreat(0,Flags[1]).Ok()); CHECK(Game.CommandBonusPercent(0,Battle)==0);
    auto A=NewCampaign(); CHECK(A.DoMove(0,Corvette(A,0),EnemySystem).Ok());
    while(A.GetState().Battles.empty()) A.AdvanceTicks(1);
    auto B=A; const int Player=Corvette(A,0), Enemy=Corvette(A,1);
    CHECK(A.DoTactic(0,Player,EPaxCampaignTactic::Breakthrough).Ok());
    CHECK(B.DoTactic(0,Player,EPaxCampaignTactic::Shield).Ok());
    A.AdvanceTicks(50); B.AdvanceTicks(50);
    CHECK(A.FindShip(Enemy)->Hull!=B.FindShip(Enemy)->Hull || A.FindShip(Player)->Hull!=B.FindShip(Player)->Hull);
}
void AIColonizeAndContinuousCodec()
{
    FPaxCampaign Game; FPaxCampaignSetup Setup; Setup.SystemCount=16; CHECK(Game.NewGame(Setup).Ok());
    Game.AdvanceTicks(1); CHECK(Game.GetState().Ships.size()==4);
    for(int Tick=0;Tick<1200;++Tick)
    {
        Game.AdvanceTicks(1);
        const auto Valid=Game.ValidateState();
        if(!Valid.Ok()) throw std::runtime_error("live state: "+Valid.Message);
        if(Tick%17==0)
        {
            FPaxCampaign Copy; CHECK(FPaxCampaign::Deserialize(Game.Serialize(),Copy).Ok());
            CHECK(Copy.StateHash()==Game.StateHash());
            auto Next=Game; Next.AdvanceTicks(1); Copy.AdvanceTicks(1); CHECK(Copy.StateHash()==Next.StateHash());
        }
    }
    CHECK(!Game.FindEmpire(1)->CompletedTechIds.empty());
    CHECK(Game.GetState().Ships.size()>4); // paid progression, not a free ship per simulation tick
    CHECK(Game.GetState().Ships.size()<100);
    CHECK(Game.SetEmpireAI(1,false).Ok());
    FPaxCampaign Loaded; CHECK(FPaxCampaign::Deserialize(Game.Serialize(),Loaded).Ok()); CHECK(!Loaded.FindEmpire(1)->bAI);
    auto Colony=NewCampaign(); int Ark=0;
    for(const auto& Ship:Colony.GetState().Ships) if(Ship.OwnerEmpireId==0 && Colony.FindDesign(Ship.DesignId,Ship.DesignRevision)->HullId==1) Ark=Ship.Id;
    CHECK(Ark);
    CHECK(Colony.DoColonize(0,12,Ark).Ok()); CHECK(Colony.FindPlanet(12)->OwnerEmpireId==0); CHECK(Colony.FindShip(Ark)->Hull==0);
    CHECK(Colony.ValidateState().Ok());
    const auto Hash=Colony.StateHash(); CHECK(!Colony.DoColonize(0,13,Ark).Ok()); CHECK(Colony.StateHash()==Hash);
}
void ReservedCapacity()
{
    auto Game=NewCampaign(); Yard(Game);
    auto& State=const_cast<FPaxCampaignState&>(Game.GetState());
    for(auto& P:State.Planets) if(P.Id==12) {P.OwnerEmpireId=0;P.Population=3;P.Buildings={{5,1}};}
    const auto Sample=State.Ships.front();
    while(State.Ships.size()<4095) {auto Ship=Sample;Ship.Id=State.NextShipId++;State.Ships.push_back(Ship);}
    CHECK(Game.ValidateState().Ok());
    CHECK(Game.DoShip(0,11,Sample.DesignId,Sample.DesignRevision).Ok());
    const auto Hash=Game.StateHash();
    CHECK(!Game.DoShip(0,12,Sample.DesignId,Sample.DesignRevision).Ok());
    CHECK(Game.StateHash()==Hash);
    auto Registry=NewCampaign(); Yard(Registry); int Last=0;
    while(Registry.GetState().Designs.size()<1024)
    {
        const auto Entry=Registry.DoDesign(0,"Stored",2,6,{1}); CHECK(Entry.Ok()); Last=Entry.EntityId;
    }
    const auto FullHash=Registry.StateHash();
    CHECK(!Registry.DoDesign(0,"Overflow",2,6,{1}).Ok()); CHECK(Registry.StateHash()==FullHash);
    CHECK(Registry.CanShip(0,Home(Registry),1,1).Ok());
    CHECK(Registry.CanRefit(0,Home(Registry),Corvette(Registry,0),Last,1).Ok());
    auto Refit=Registry; CHECK(Refit.DoRefit(0,Home(Refit),Corvette(Refit,0),Last,1).Ok());
    CHECK(Registry.DoShip(0,Home(Registry),1,1).Ok());
}
void RefitReservesColonyShip()
{
    auto Game=NewCampaign(); Yard(Game); Research(Game,6);
    int Ark=0;
    for(const auto& Ship:Game.GetState().Ships) if(Ship.OwnerEmpireId==0 && Game.FindDesign(Ship.DesignId,Ship.DesignRevision)->HullId==1) Ark=Ship.Id;
    CHECK(Ark);
    const auto Design=Game.DoDesign(0,"Arche II",1,10,{}); CHECK(Design.Ok());
    CHECK(Game.DoRefit(0,Home(Game),Ark,Design.EntityId).Ok());
    const auto Hash=Game.StateHash();
    CHECK(!Game.DoColonize(0,12,Ark).Ok()); CHECK(Game.StateHash()==Hash);
    Game.AdvanceTicks(20); CHECK(Game.DoColonize(0,12,Ark).Ok());
}
void AllocatorLimits()
{
    auto Game=NewCampaign(); Yard(Game);
    auto& State=const_cast<FPaxCampaignState&>(Game.GetState());
    const int NextDesign=State.NextDesignId; State.NextDesignId=1000000000;
    CHECK(Game.ValidateState().Ok()); auto Hash=Game.StateHash();
    CHECK(!Game.DoDesign(0,"Limit",2,6,{1}).Ok()); CHECK(Game.StateHash()==Hash);
    State.NextDesignId=NextDesign; State.NextJobId=1000000000; Hash=Game.StateHash();
    CHECK(Game.ValidateState().Ok()); CHECK(!Game.DoBuilding(0,Home(Game),1).Ok()); CHECK(!Game.DoShip(0,Home(Game),1,1).Ok());
    CHECK(Game.StateHash()==Hash);
    State.NextJobId=1; State.NextShipId=1000000000; Hash=Game.StateHash();
    CHECK(Game.ValidateState().Ok()); CHECK(!Game.DoShip(0,Home(Game),1,1).Ok()); CHECK(Game.StateHash()==Hash);
    State.NextShipId=5; State.NextBattleId=1000000000; Hash=Game.StateHash();
    CHECK(Game.ValidateState().Ok()); CHECK(!Game.DoMove(0,Corvette(Game,0),Game.FindPlanet(Home(Game,1))->SystemId).Ok());
    CHECK(Game.StateHash()==Hash);
    State.NextBattleId=1; CHECK(Game.DoShip(0,Home(Game),1,1).Ok()); State.NextShipId=1000000000;
    CHECK(!Game.ValidateState().Ok());
}
void HistoricalParticipantBudget()
{
    auto Game=NewCampaign(); auto& State=const_cast<FPaxCampaignState&>(Game.GetState());
    const auto Sample=State.Ships.front();
    while(State.Ships.size()<4096) {auto Ship=Sample;Ship.Id=State.NextShipId++;State.Ships.push_back(Ship);}
    std::vector<int32_t> Ids; for(const auto& Ship:State.Ships) Ids.push_back(Ship.Id);
    for(int I=0;I<17;++I) {FPaxCampaignBattle B;B.Id=State.NextBattleId++;B.SystemId=1;B.bActive=false;B.WinnerEmpireId=0;B.ShipIds=Ids;State.Battles.push_back(B);}
    CHECK(!Game.ValidateState().Ok());
    State.Battles.pop_back(); CHECK(Game.ValidateState().Ok());
    CHECK(Game.DoMove(0,Corvette(Game,0),8).Ok());
    for(int I=0;I<200 && std::none_of(State.Battles.begin(),State.Battles.end(),[](const FPaxCampaignBattle& B){return B.bActive;});++I) Game.AdvanceTicks(1);
    CHECK(std::any_of(State.Battles.begin(),State.Battles.end(),[](const FPaxCampaignBattle& B){return B.bActive;}));
    CHECK(Game.ValidateState().Ok()); size_t Participants=0;for(const auto& B:State.Battles) Participants+=B.ShipIds.size();
    CHECK(Participants<=65536); CHECK(!Game.Serialize().empty()); CHECK(Game.Serialize().size()<2*1024*1024);
}
void StrategicNavigation()
{
    auto Game=NewCampaign(); const int Id=Corvette(Game,0);
    const auto Before=Game.GetShipLocalPosition(Id);
    CHECK(std::hypot(Before.X,Before.Y)>1000);
    CHECK(Game.DoNavigate(0,Id,6200,-2400).Ok());
    CHECK(Game.FindShip(Id)->OrderKind==EPaxCampaignOrderKind::Navigate);
    const auto Snapshot=Game.StateHash();
    CHECK(!Game.DoNavigate(0,Id,12001,0).Ok()); CHECK(!Game.DoNavigate(1,Id,0,0).Ok());
    CHECK(!Game.DoNavigate(0,Id,0,0,999).Ok()); CHECK(Game.StateHash()==Snapshot);
    Game.AdvanceTicks(1); const auto Current=Game.GetShipLocalPosition(Id);
    CHECK(std::hypot(Current.X-6200,Current.Y+2400)<std::hypot(Before.X-6200,Before.Y+2400));
    const auto Tween=Game.GetShipLocalPosition(Id,.5);
    CHECK(std::hypot(Tween.X-Current.X,Tween.Y-Current.Y)>0);
    auto Copy=Game; Game.AdvanceTicks(200); Copy.AdvanceTicks(60); Copy.AdvanceTicks(140);
    CHECK(Game.StateHash()==Copy.StateHash()); CHECK(Game.FindShip(Id)->LocalX==6200 && Game.FindShip(Id)->LocalY==-2400);
    CHECK(Game.FindShip(Id)->OrderKind==EPaxCampaignOrderKind::None);
    int Arrivals=0; for(const auto& E:Game.GetState().Events) if(E.Kind==EPaxCampaignEventKind::Arrived && E.EntityId==Id) ++Arrivals;
    CHECK(Arrivals==1); CHECK(Game.ValidateState().Ok());
}
void PlanetNavigationAndMigration()
{
    auto Game=NewCampaign(); const int Id=Corvette(Game,0), PlanetId=12;
    const auto AtStart=Game.GetPlanetLocalPosition(PlanetId); CHECK(std::abs(std::hypot(AtStart.X,AtStart.Y)-3000)<.001);
    CHECK(Game.DoNavigate(0,Id,0,0,PlanetId).Ok()); Game.AdvanceTicks(100);
    CHECK(Game.FindShip(Id)->bNavigationArrived); CHECK(Game.FindShip(Id)->NavigationPlanetId==PlanetId);
    const auto P=Game.GetPlanetLocalPosition(PlanetId), S=Game.GetShipLocalPosition(Id);
    CHECK(std::abs(std::hypot(P.X-S.X,P.Y-S.Y)-900)<2);
    FPaxCampaign Copy; CHECK(FPaxCampaign::Deserialize(Game.Serialize(),Copy).Ok());
    Game.AdvanceTicks(37); Copy.AdvanceTicks(20); Copy.AdvanceTicks(17); CHECK(Game.StateHash()==Copy.StateHash());
    const auto Later=Game.GetShipLocalPosition(Id); CHECK(std::hypot(Later.X-S.X,Later.Y-S.Y)>10);
    const auto Planet=Game.GetPlanetLocalPosition(PlanetId,.5), Ship=Game.GetShipLocalPosition(Id,.5);
    CHECK(std::abs(std::hypot(Planet.X-Ship.X,Planet.Y-Ship.Y)-900)<2);
}
void LegacyNavigationMigration()
{
    std::vector<uint8_t> Legacy(std::begin(CampaignV1Fixture),std::end(CampaignV1Fixture));
    FPaxCampaign Migrated; CHECK(FPaxCampaign::Deserialize(Legacy,Migrated).Ok());
    CHECK(FPaxCampaign::FormatVersion==3); CHECK(Migrated.GetState().Tick==3 && Migrated.FindShip(1)->TransitTicks>0);
    CHECK(std::hypot(Migrated.FindShip(1)->LocalX,Migrated.FindShip(1)->LocalY)>1000);
    CHECK(Migrated.FindShip(1)->OrderKind==EPaxCampaignOrderKind::None);
    CHECK(Migrated.ValidateState().Ok()); FPaxCampaign Again;
    CHECK(FPaxCampaign::Deserialize(Migrated.Serialize(),Again).Ok()); Migrated.AdvanceTicks(25); Again.AdvanceTicks(25);
    CHECK(Migrated.StateHash()==Again.StateHash());
}
void CrossSystemNavigation()
{
    auto Game=NewCampaign(); const int Id=Corvette(Game,0);
    CHECK(Game.DoNavigate(0,Id,0,0,21).Ok()); CHECK(Game.FindShip(Id)->DestinationSystemId==2);
    CHECK(Game.FindShip(Id)->NavigationPlanetId==21); CHECK(Game.FindShip(Id)->OrderKind==EPaxCampaignOrderKind::Navigate);
    Game.AdvanceTicks(2); FPaxCampaign Copy; CHECK(FPaxCampaign::Deserialize(Game.Serialize(),Copy).Ok());
    Game.AdvanceTicks(200); Copy.AdvanceTicks(120); Copy.AdvanceTicks(80); CHECK(Game.StateHash()==Copy.StateHash());
    CHECK(Game.FindShip(Id)->SystemId==2 && Game.FindShip(Id)->bNavigationArrived);
    CHECK(Game.DoNavigate(0,Id,-3500,2200,0,3).Ok()); CHECK(Game.FindShip(Id)->DestinationSystemId==3);
    Game.AdvanceTicks(300); CHECK(Game.FindShip(Id)->SystemId==3 && Game.FindShip(Id)->LocalX==-3500 && Game.FindShip(Id)->LocalY==2200);
    const auto Hash=Game.StateHash(); CHECK(!Game.DoNavigate(0,Id,0,0,21,3).Ok()); CHECK(Game.StateHash()==Hash);
    CHECK(Game.ValidateState().Ok());
}
void InitialAIAttackGrace()
{
    FPaxCampaign Game; FPaxCampaignSetup Setup; CHECK(Game.NewGame(Setup).Ok());
    Game.AdvanceTicks(1199);
    CHECK(Game.FindShip(1)->Hull==Game.FindShip(1)->MaxHull);
    CHECK(!Game.FindEmpire(1)->CompletedTechIds.empty()); CHECK(Game.GetState().Ships.size()>4);
    for(const auto& S:Game.GetState().Ships) if(S.OwnerEmpireId==1) CHECK(!S.TransitTicks && S.SystemId==8 && !S.BattleId);
    Game.AdvanceTicks(1);
    CHECK(std::any_of(Game.GetState().Ships.begin(),Game.GetState().Ships.end(),[](const FPaxCampaignShip& S){return S.OwnerEmpireId==1 && S.TransitTicks>0 && S.DestinationSystemId==1;}));
    auto Player=NewCampaign(); CHECK(Player.DoAttack(0,Corvette(Player,0),Corvette(Player,1)).Ok());
    while(Player.GetState().Battles.empty()) Player.AdvanceTicks(1);
    CHECK(Player.GetState().Tick<1200); // The grace blocks AI offensives, not player initiative or defense.
}
void AtomicStrategicGroups()
{
    auto Game=NewCampaign(); FPaxCampaignCommand C; C.Kind=EPaxCampaignCommandKind::Navigate; C.X=5000; C.Y=-2000;
    C.ShipIds={1,3}; auto Hash=Game.StateHash(); CHECK(!Game.CanCommand(C).Ok()); CHECK(!Game.ApplyCommand(C).Ok()); CHECK(Game.StateHash()==Hash);
    C.ShipIds={1,1}; CHECK(!Game.ApplyCommand(C).Ok()); CHECK(Game.StateHash()==Hash);
    C.ShipIds={1,0}; CHECK(!Game.ApplyCommand(C).Ok()); CHECK(Game.StateHash()==Hash);
    C.ShipIds.assign(FPaxCampaign::MaxCommandShips+1,1); CHECK(!Game.ApplyCommand(C).Ok()); CHECK(Game.StateHash()==Hash);
    C.Kind=EPaxCampaignCommandKind::Research; C.ShipIds={1,2}; C.DefinitionId=1; CHECK(!Game.ApplyCommand(C).Ok()); CHECK(Game.StateHash()==Hash);
    C.Kind=EPaxCampaignCommandKind::Navigate; CHECK(Game.CanCommand(C).Ok()); CHECK(Game.StateHash()==Hash); CHECK(Game.ApplyCommand(C).Ok());
    CHECK(Game.FindShip(1)->OrderKind==EPaxCampaignOrderKind::Navigate && Game.FindShip(2)->OrderKind==EPaxCampaignOrderKind::Navigate);
    C.Kind=EPaxCampaignCommandKind::Move; C.DestinationSystemId=2; CHECK(Game.ApplyCommand(C).Ok());
    CHECK(Game.FindShip(1)->TransitTicks>0 && Game.FindShip(2)->TransitTicks>0); CHECK(Game.ValidateState().Ok());

    FPaxCampaign Expanded;
    FPaxCampaignSetup Setup;
    Setup.bExpandedCatalog = true;
    Setup.PhysicalWorldVersion = 1;
    CHECK(Expanded.NewGame(Setup).Ok());
    const int32_t MissingId = Expanded.GetState().NextShipId;
    CHECK(Expanded.FindShip(1) && !Expanded.FindShip(MissingId));
    FPaxCampaignCommand Waypoint;
    Waypoint.Kind = EPaxCampaignCommandKind::Navigate;
    Waypoint.X = 500;
    Waypoint.Y = -300;
    Waypoint.ShipId = MissingId;
    const auto Expected = Expanded.CanCommand(Waypoint);
    CHECK(Expected.Error == EPaxCampaignError::NotOwner);

    Waypoint.ShipIds = {1, MissingId};
    const auto Before = Expanded.StateHash();
    const auto Preview = Expanded.CanCommand(Waypoint);
    CHECK(Preview.Error == Expected.Error && Preview.Message == Expected.Message);
    CHECK(Expanded.StateHash() == Before);
    const auto Rejected = Expanded.ApplyCommand(Waypoint);
    CHECK(Rejected.Error == Expected.Error && Rejected.Message == Expected.Message);
    CHECK(Expanded.StateHash() == Before);
}
void StrategicAttackAndRoutes()
{
    auto Game=NewCampaign(); const int Own=Corvette(Game,0), Enemy=Corvette(Game,1);
    const auto Hash=Game.StateHash(); CHECK(!Game.DoAttack(0,Own,2).Ok()); CHECK(Game.StateHash()==Hash);
    CHECK(Game.DoAttack(0,Own,Enemy).Ok()); CHECK(Game.FindShip(Own)->AttackTargetShipId==Enemy);
    CHECK(Game.FindShip(Own)->OrderKind==EPaxCampaignOrderKind::Attack && Game.FindShip(Own)->TransitTicks>0);
    FPaxCampaign Resume; CHECK(FPaxCampaign::Deserialize(Game.Serialize(),Resume).Ok());
    for(int I=0;I<500 && !Game.FindShip(Own)->BattleId;++I) {Game.AdvanceTicks(1);Resume.AdvanceTicks(1);}
    CHECK(Game.FindShip(Own)->BattleId>0); CHECK(Game.FindShip(Own)->TargetShipId==Enemy);
    CHECK(Game.StateHash()==Resume.StateHash()); CHECK(Game.DoAttack(0,Own,Enemy).Ok());
    CHECK(Game.FindShip(Own)->TargetShipId==Enemy); CHECK(Game.ValidateState().Ok());
    const auto Routes=FGalaxyGenerator::GenerateRoutes(FGalaxyGenerator::Generate(42,8));
    for(const auto& System:Game.GetState().Systems)
    {
        std::set<int> Expected; for(const auto& R:Routes) {if(R.FromSystemId==System.Id) Expected.insert(R.ToSystemId); if(R.ToSystemId==System.Id) Expected.insert(R.FromSystemId);}
        const auto Neighbors=Game.GetNeighborSystemIds(System.Id); CHECK(!Neighbors.empty());
        CHECK(std::vector<int>(Expected.begin(),Expected.end())==Neighbors);
        for(int N:Neighbors) CHECK(Game.IsNeighborSystem(System.Id,N) && Game.IsNeighborSystem(N,System.Id));
    }
    CHECK(Game.GetNeighborSystemIds(999).empty()); CHECK(!Game.IsNeighborSystem(1,1));
}
void HumanSystemNames()
{
    FPaxCampaign Game; FPaxCampaignSetup Setup; Setup.SystemCount=32; CHECK(Game.NewGame(Setup).Ok());
    CHECK(Game.GetState().Systems.front().Name=="Sol"); std::set<std::string> Names;
    for(const auto& S:Game.GetState().Systems) {CHECK(S.Name.find("System_")==std::string::npos);Names.insert(S.Name);}
    CHECK(Names.size()==32); const_cast<FPaxCampaignState&>(Game.GetState()).Systems.front().Name="Rigel Personal";
    FPaxCampaign Copy; CHECK(FPaxCampaign::Deserialize(Game.Serialize(),Copy).Ok()); CHECK(Copy.GetState().Systems.front().Name=="Rigel Personal");
}
void NavigationCodecInvariants()
{
    auto Game=NewCampaign(); CHECK(Game.DoNavigate(0,1,2400,-1600).Ok()); Game.AdvanceTicks(2);
    const std::function<void(FPaxCampaignShip&)> Invalid[] = {
        [](FPaxCampaignShip& S){S.LocalX=-2147483647-1;}, [](FPaxCampaignShip& S){S.NavigationTargetY=12001;},
        [](FPaxCampaignShip& S){S.OrderKind=static_cast<EPaxCampaignOrderKind>(99);},
        [](FPaxCampaignShip& S){S.NavigationPlanetId=21;}, [](FPaxCampaignShip& S){S.bNavigationArrived=true;},
        [](FPaxCampaignShip& S){S.OrderKind=EPaxCampaignOrderKind::Attack;S.AttackTargetShipId=2;},
        [](FPaxCampaignShip& S){S.OrderKind=EPaxCampaignOrderKind::None;}
    };
    const auto Hash=Game.StateHash(); FPaxCampaign Destination=Game;
    for(const auto& Edit:Invalid)
    {
        auto Bad=Game; Edit(const_cast<FPaxCampaignState&>(Bad.GetState()).Ships.front());
        CHECK(!Bad.ValidateState().Ok()); CHECK(!FPaxCampaign::Deserialize(Bad.Serialize(),Destination).Ok()); CHECK(Destination.StateHash()==Hash);
    }
    std::vector<uint8_t> Legacy(std::begin(CampaignV1Fixture),std::end(CampaignV1Fixture));
    FPaxCampaign Migrated; CHECK(FPaxCampaign::Deserialize(Legacy,Migrated).Ok());
    CHECK(Migrated.GetState().Systems.front().Name.find("System_")==0); // Old saved names are not rewritten.
    auto Refit=NewCampaign(); Yard(Refit); const auto Design=Refit.DoDesign(0,"Refit after orbit",2,6,{1}); CHECK(Design.Ok());
    CHECK(Refit.DoNavigate(0,1,0,0,11).Ok()); Refit.AdvanceTicks(40); CHECK(Refit.DoRefit(0,11,1,Design.EntityId).Ok());
    CHECK(Refit.FindShip(1)->OrderKind==EPaxCampaignOrderKind::None);
    const auto Before=Refit.StateHash(); CHECK(!Refit.DoNavigate(0,1,0,0).Ok()); CHECK(Refit.StateHash()==Before);
    CHECK(Refit.ValidateState().Ok());
}

void CampaignOutcomes()
{
    using Outcome = EPaxCampaignOutcome;
    FPaxCampaign Game;
    CHECK(Game.GetOutcome(0)==Outcome::Ongoing);
    FPaxCampaignSetup Setup;
    Setup.bExpandedCatalog=true;
    Setup.PhysicalWorldVersion=1;
    Setup.CombatFeedbackVersion=1;
    Setup.ResearchPacingVersion=1;
    CHECK(Game.NewGame(Setup));

    const auto ExpectOutcomes=[&Game](Outcome Player, Outcome Opponent)
    {
        const auto Hash=Game.StateHash();
        CHECK(Game.GetOutcome(0)==Player && Game.GetOutcome(1)==Opponent);
        CHECK(Game.GetOutcome(-1)==Outcome::Ongoing);
        CHECK(Game.StateHash()==Hash);
        FPaxCampaign Restored;
        CHECK(FPaxCampaign::Deserialize(Game.Serialize(),Restored));
        CHECK(Restored.GetState().bActive && Restored.StateHash()==Hash);
        CHECK(Restored.GetOutcome(0)==Player && Restored.GetOutcome(1)==Opponent);
    };
    auto& State=const_cast<FPaxCampaignState&>(Game.GetState());
    ExpectOutcomes(Outcome::Ongoing,Outcome::Ongoing);

    FPaxCampaignShip* Ark=nullptr;
    for(auto& Ship:State.Ships)
    {
        if(Ship.OwnerEmpireId==0)
        {
            Ship.Hull=0;
            continue;
        }
        const auto* Design=Game.FindDesign(Ship.DesignId,Ship.DesignRevision);
        CHECK(Design);
        const auto* Hull=FPaxCampaignCatalog::Hull(Design->HullId);
        CHECK(Hull);
        if(Hull->Key=="sh_org_samenkapsel") Ark=&Ship;
        else Ship.Hull=0;
    }
    CHECK(Ark);
    const auto Routes=Game.GetNeighborSystemIds(Ark->SystemId);
    CHECK(!Routes.empty());
    CHECK(Game.DoMove(1,Ark->Id,Routes.front()));
    CHECK(Ark->TransitTicks>0);
    ExpectOutcomes(Outcome::Ongoing,Outcome::Ongoing);

    for(auto& Planet:State.Planets)
    {
        if(Planet.OwnerEmpireId!=1) continue;
        Planet.OwnerEmpireId=-1;
        Planet.Population=0;
        Planet.Buildings.clear();
        Planet.bDestroyed=true;
    }
    ExpectOutcomes(Outcome::Ongoing,Outcome::Ongoing); // The last colony ship is still in flight.

    Ark->Hull=0;
    Ark->DestinationSystemId=Ark->TransitTicks=Ark->TransitTotalTicks=0;
    ExpectOutcomes(Outcome::Victory,Outcome::Defeat);

    for(auto& Planet:State.Planets)
    {
        if(Planet.OwnerEmpireId!=0) continue;
        Planet.OwnerEmpireId=-1;
        Planet.Population=0;
        Planet.Buildings.clear();
    }
    ExpectOutcomes(Outcome::Draw,Outcome::Draw);

    auto Legacy=NewCampaign();
    for(auto& Ship:const_cast<FPaxCampaignState&>(Legacy.GetState()).Ships) Ship.Hull=0;
    for(auto& Planet:const_cast<FPaxCampaignState&>(Legacy.GetState()).Planets)
    {
        if(Planet.OwnerEmpireId!=1) continue;
        Planet.OwnerEmpireId=-1;
        Planet.Population=0;
        Planet.Buildings.clear();
    }
    CHECK(Legacy.GetOutcome(0)==Outcome::Ongoing && Legacy.GetOutcome(1)==Outcome::Ongoing);
}
void ExpiredFrontierRoundTrips()
{
    for (const int FreePortVersion : {0, 1})
    {
        FPaxCampaignSetup Setup;
        Setup.PlayerRace = *FPaxCampaignCatalog::RacePreset(2);
        Setup.bExpandedCatalog = true;
        Setup.PhysicalWorldVersion = Setup.CombatFeedbackVersion = Setup.ResearchPacingVersion = 1;
        Setup.SalvageVersion = Setup.FreeTravelVersion = Setup.RangeTacticsVersion = 1;
        Setup.EscortVersion = Setup.CombatBalanceVersion = Setup.FrontierSectorVersion = 1;
        Setup.FreePortVersion = FreePortVersion;
        FPaxCampaign Game;
        CHECK(Game.NewGame(Setup).Ok());
        CHECK(Game.FindEmpire(1)->bAI);
        const auto& Site = Game.GetState().FrontierSectors.front();
        CHECK(Site.State == EPaxFrontierSectorState::Pending);
        Game.AdvanceTicks(static_cast<uint32_t>(Site.DeadlineTick - 1));
        CHECK(Site.State == EPaxFrontierSectorState::Open);
        CHECK(Game.ValidateState().Ok());
        Game.AdvanceTicks(1);
        CHECK(Site.State == EPaxFrontierSectorState::Resolved && Site.Choice == EPaxFrontierSectorChoice::None);
        CHECK(Site.ResolvedTick == Site.DeadlineTick && !Site.bSuccess && Site.ResultStars == 0);
        CHECK(Game.ValidateState().Ok());
        const auto Save = Game.Serialize();
        CHECK(!Save.empty());
        FPaxCampaign Restored;
        CHECK(FPaxCampaign::Deserialize(Save, Restored).Ok());
        CHECK(Restored.StateHash() == Game.StateHash());
        Game.AdvanceTicks(40);
        Restored.AdvanceTicks(40);
        CHECK(Restored.StateHash() == Game.StateHash());

        auto& Corrupt = const_cast<FPaxCampaignState&>(Restored.GetState()).FrontierSectors.front();
        Corrupt.ResolvedTick = Corrupt.DeadlineTick - 1;
        CHECK(!Restored.ValidateState().Ok());
        Corrupt.ResolvedTick = Corrupt.DeadlineTick;
        Corrupt.ResultStars = 1;
        CHECK(!Restored.ValidateState().Ok());
    }
}
FPaxCampaignSetup GoalSetup(int Goal, int Difficulty, int Seed = 7)
{
    FPaxCampaignSetup Setup;
    Setup.bExpandedCatalog = true;
    Setup.PhysicalWorldVersion = 1;
    Setup.CombatFeedbackVersion = 1;
    Setup.ResearchPacingVersion = 1;
    Setup.SalvageVersion = 1;
    Setup.AstronomicalDaysPerSimSecondMillionths = FPaxCampaignSetup::CurrentAstronomicalDaysPerSimSecondMillionths;
    Setup.FreeTravelVersion = 1;
    Setup.RangeTacticsVersion = 1;
    Setup.EscortVersion = 1;
    Setup.CombatBalanceVersion = 1;
    Setup.FreePortVersion = 1;
    Setup.GalaxyFogOfWarVersion = 1;
    Setup.Seed = Seed; Setup.SystemCount = 8;
    Setup.CampaignGoal = Goal; Setup.AiDifficulty = Difficulty;
    return Setup;
}
bool IsGoalBuildingKey(const std::string& Key)
{
    return Key.find("labor") != std::string::npos || Key.find("mine") != std::string::npos || Key.find("kraft") != std::string::npos;
}
bool IsArkHullKey(const FPaxCampaignDesign* Design)
{
    if (!Design) return false;
    const auto* Hull = FPaxCampaignCatalog::Hull(Design->HullId);
    return Design->HullId == 1 || (Hull && (Hull->Key == "sh_kolonie" || Hull->Key == "sh_org_samenkapsel" || Hull->Key == "sh_kri_garten"));
}
void RivalGoalCadence()
{
    // The goal rival starts goal buildings exactly at its difficulty cadence (90/60/45 s).
    // Granting the Forschungszentrum technology makes a goal building available from tick 0,
    // so the first building job shows when the cadence actually fires.
    int FirstTicks[3] = {-1, -1, -1};
    for (int Difficulty = 0; Difficulty <= 2; ++Difficulty)
    {
        FPaxCampaign Game;
        CHECK(Game.NewGame(GoalSetup(2, Difficulty)).Ok());
        CHECK(Game.FindEmpire(1) && Game.FindEmpire(1)->bAI);
        const_cast<FPaxCampaignEmpire&>(*Game.FindEmpire(1)).CompletedTechIds.push_back(1051);
        for (int Tick = 1; Tick <= 1200 && FirstTicks[Difficulty] < 0; ++Tick)
        {
            Game.AdvanceTicks(1);
            for (const auto& Job : Game.GetState().Jobs)
            {
                if (Job.OwnerEmpireId != 1 || Job.Kind != EPaxCampaignJobKind::Building) continue;
                const auto* Definition = FPaxResearchCatalog::Building(Job.DefinitionId);
                if (Definition && IsGoalBuildingKey(Definition->Key)) { FirstTicks[Difficulty] = Tick; break; }
            }
        }
        std::printf("cadence difficulty %d first goal building tick %d\n", Difficulty, FirstTicks[Difficulty]);
        CHECK(FirstTicks[Difficulty] == FPaxCampaign::AiGoalInvestmentIntervalFor(Difficulty));
    }
    CHECK(FirstTicks[2] < FirstTicks[1] && FirstTicks[1] < FirstTicks[0]);
}
void RivalGoalTempo()
{
    // Research rate and resource income of the goal rival follow the difficulty tempo (80/100/120 %);
    // the player empire and Free play stay at 100 %.
    int64_t Rates[3] = {0, 0, 0}, PlayerRates[3] = {0, 0, 0}, FreeRates[3] = {0, 0, 0};
    int64_t Income[3] = {0, 0, 0};
    int64_t PlayerIncome[3] = {0, 0, 0};
    for (int Difficulty = 0; Difficulty <= 2; ++Difficulty)
    {
        FPaxCampaign Research;
        CHECK(Research.NewGame(GoalSetup(2, Difficulty)).Ok());
        Rates[Difficulty] = Research.GetResearchRateFPPerMinute(1);
        PlayerRates[Difficulty] = Research.GetResearchRateFPPerMinute(0);
        FPaxCampaign FreeGame;
        CHECK(FreeGame.NewGame(GoalSetup(0, Difficulty)).Ok());
        FreeRates[Difficulty] = FreeGame.GetResearchRateFPPerMinute(1);
        CHECK(FreeGame.GetResearchRateFPPerMinute(0) == PlayerRates[Difficulty]);
        FPaxCampaign Economy;
        CHECK(Economy.NewGame(GoalSetup(3, Difficulty)).Ok());
        CHECK(Economy.SetEmpireAI(1, false).Ok());
        const int64_t StartRival = Economy.FindEmpire(1)->Stock.Energy + Economy.FindEmpire(1)->Stock.Alloys + Economy.FindEmpire(1)->Stock.Influence;
        const int64_t StartPlayer = Economy.FindEmpire(0)->Stock.Energy + Economy.FindEmpire(0)->Stock.Alloys + Economy.FindEmpire(0)->Stock.Influence;
        Economy.AdvanceTicks(600);
        Income[Difficulty] = Economy.FindEmpire(1)->Stock.Energy + Economy.FindEmpire(1)->Stock.Alloys + Economy.FindEmpire(1)->Stock.Influence - StartRival;
        PlayerIncome[Difficulty] = Economy.FindEmpire(0)->Stock.Energy + Economy.FindEmpire(0)->Stock.Alloys + Economy.FindEmpire(0)->Stock.Influence - StartPlayer;
    }
    std::printf("tempo rates %lld/%lld/%lld player rates %lld free rates %lld/%lld/%lld income %lld/%lld/%lld player income %lld/%lld/%lld\n", (long long)Rates[0], (long long)Rates[1], (long long)Rates[2], (long long)PlayerRates[1], (long long)FreeRates[0], (long long)FreeRates[1], (long long)FreeRates[2], (long long)Income[0], (long long)Income[1], (long long)Income[2], (long long)PlayerIncome[0], (long long)PlayerIncome[1], (long long)PlayerIncome[2]);
    CHECK(Rates[0] * 100 == Rates[1] * 80 && Rates[2] * 100 == Rates[1] * 120);
    CHECK(PlayerRates[0] == PlayerRates[1] && PlayerRates[1] == PlayerRates[2]);
    CHECK(FreeRates[0] == FreeRates[1] && FreeRates[1] == FreeRates[2] && FreeRates[1] == Rates[1]);
    CHECK(PlayerIncome[0] == PlayerIncome[1] && PlayerIncome[1] == PlayerIncome[2]);
    CHECK(Income[0] < Income[1] && Income[1] < Income[2]);
    CHECK(Income[0] * 100 >= Income[1] * 75 && Income[0] * 100 <= Income[1] * 85);
    CHECK(Income[2] * 100 >= Income[1] * 110 && Income[2] * 100 <= Income[1] * 125);
}
void RivalGoalColonyTarget()
{
    FPaxCampaign Game;
    CHECK(Game.NewGame(GoalSetup(1, 1, 7)).Ok());
    const auto& State0 = Game.GetState();
    int32_t ArkId = 0, ArkSystem = 0;
    for (const auto& Ship : State0.Ships)
    {
        if (Ship.OwnerEmpireId != 1 || Ship.Hull <= 0) continue;
        if (IsArkHullKey(Game.FindDesign(Ship.DesignId, Ship.DesignRevision)))
        { ArkId = Ship.Id; ArkSystem = Ship.SystemId; break; }
    }
    CHECK(ArkId != 0 && ArkSystem != 0);
    auto SystemOwnedByRival = [&](int32_t SystemId) {
        for (const auto& Planet : State0.Planets) if (Planet.OwnerEmpireId == 1 && !Planet.bDestroyed && Planet.SystemId == SystemId) return true;
        return false;
    };
    CHECK(SystemOwnedByRival(ArkSystem));
    const int64_t ColonyClass = Game.GetEffectiveStat(1, "kolonieKlasse", -1);
    int32_t SameSystem = 0, ForeignReachable = 0;
    for (const auto& Planet : State0.Planets)
    {
        if (Planet.OwnerEmpireId >= 0 || Planet.bDestroyed) continue;
        if (Game.GetColonyClassRequirement(Planet.Id) > ColonyClass) continue;
        if (Planet.SystemId == ArkSystem) { if (!SameSystem) SameSystem = Planet.Id; }
        else if (!SystemOwnedByRival(Planet.SystemId) && Game.IsColonizationFrontier(1, Planet.SystemId) && Game.CanMove(1, ArkId, Planet.SystemId)) { if (!ForeignReachable) ForeignReachable = Planet.Id; }
    }
    CHECK(SameSystem != 0 && ForeignReachable != 0);
    std::printf("colony target: ark %d system %d own second planet %d foreign %d\n", ArkId, ArkSystem, SameSystem, ForeignReachable);
    // The second planet in the own system is colonizable right now, but the rule picks the new system.
    CHECK(Game.CanColonize(1, SameSystem, ArkId).Ok());
    const int32_t Chosen = Game.ChooseGoalColonyTarget(1, ArkId);
    CHECK(Chosen == ForeignReachable);
    CHECK(Chosen != SameSystem && !SystemOwnedByRival(Game.FindPlanet(Chosen)->SystemId));

    // Fallback without a reachable new system: the rule declines and the AI colonizes the
    // second planet in its own system.
    FPaxCampaign Fallback;
    CHECK(Fallback.NewGame(GoalSetup(1, 1, 7)).Ok());
    auto& FallbackState = const_cast<FPaxCampaignState&>(Fallback.GetState());
    for (auto& Planet : FallbackState.Planets)
        if (Planet.OwnerEmpireId < 0 && Planet.SystemId != ArkSystem) { Planet.OwnerEmpireId = 0; }
    CHECK(Fallback.ChooseGoalColonyTarget(1, ArkId) == 0);
    Fallback.AdvanceTicks(50);
    const auto* OwnSecond = Fallback.FindPlanet(SameSystem);
    CHECK(OwnSecond && OwnSecond->OwnerEmpireId == 1);
    CHECK(Fallback.FindShip(ArkId)->Hull == 0);

    // The AI uses the rule on its first AI tick: the idle ark navigates to the new system and
    // leaves the second planet in its own system untouched.
    FPaxCampaign Live;
    CHECK(Live.NewGame(GoalSetup(1, 1, 7)).Ok());
    Live.AdvanceTicks(50);
    const auto* LiveArk = Live.FindShip(ArkId);
    const auto* ChosenPlanet = Live.FindPlanet(ForeignReachable);
    CHECK(LiveArk && LiveArk->TransitTicks > 0 && LiveArk->DestinationSystemId == ChosenPlanet->SystemId);
    CHECK(Live.FindPlanet(SameSystem)->OwnerEmpireId == -1);
}
}

int main()
{
    int Failed = 0;
    const std::pair<const char*, std::function<void()>> Tests[] = {
        {"rival goal investment follows the difficulty cadence",RivalGoalCadence},
        {"goal colony ships prefer a new system over a second planet",RivalGoalColonyTarget},
        {"rival research and income follow the difficulty tempo",RivalGoalTempo},
        {"invalid commands are atomic",InvalidAtomic}, {"research gates and reactor power",GatesAndPower},
        {"paid timed immutable jobs and refits",JobsAndRevisions}, {"fixed ticks and independent races",TickAndRace},
        {"live combat deterministic continuation and retreat",Combat}, {"bounded complete atomic codec",Codec},
        {"flagship aura and meaningful tactics",FlagshipAndTactics}, {"paid AI colonization and continuous codec",AIColonizeAndContinuousCodec},
        {"queued builds reserve bounded ship capacity",ReservedCapacity}, {"paid refits reserve colony ships",RefitReservesColonyShip},
        {"allocator limits remain saveable",AllocatorLimits}, {"bounded historical participants preserve active combat",HistoricalParticipantBudget},
        {"strategic point movement and deterministic tween",StrategicNavigation}, {"planet following and format1 migration",PlanetNavigationAndMigration},
        {"atomic strategic group commands",AtomicStrategicGroups}, {"persistent attack and exact generator neighbors",StrategicAttackAndRoutes},
        {"human deterministic names preserve saved names",HumanSystemNames}, {"format1 navigation migration and continuation",LegacyNavigationMigration},
        {"cross system planet and point destinations persist",CrossSystemNavigation}, {"initial AI grace preserves paid progression",InitialAIAttackGrace},
        {"navigation codec invariants and refit exclusivity",NavigationCodecInvariants},
        {"campaign victory, defeat, draw and codec parity",CampaignOutcomes},
        {"unanswered frontier deadlines remain saveable and reject invalid results",ExpiredFrontierRoundTrips}
    };
    for (const auto& Test : Tests)
    {
        try { Test.second(); std::printf("PASS %s\n", Test.first); }
        catch (const std::exception& Error) { ++Failed; std::printf("FAIL %s: %s\n", Test.first, Error.what()); }
    }
    return Failed ? 1 : 0;
}
