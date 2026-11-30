#include "FPaxSectorSurvival.h"

#include <algorithm>
#include <cstdlib>
#include <iostream>
#include <limits>
#include <set>
#include <stdexcept>

#define CHECK(X) do { if (!(X)) throw std::runtime_error(#X); } while (false)

namespace
{
void CatalogAndSetup()
{
    CHECK(FPaxSectorSurvival::ExperienceThreshold(0)==0);
    CHECK(FPaxSectorSurvival::ExperienceThreshold(1)==19);
    CHECK(FPaxSectorSurvival::ExperienceThreshold(2)==48);
    CHECK(FPaxSectorSurvival::ExperienceThreshold(79)==32311);
    const auto& Roles=FPaxSurvivalCatalog::Archetypes();
    CHECK(Roles.size()==30 && FPaxSurvivalCatalog::Weapons().size()==15 && FPaxSurvivalCatalog::Abilities().size()==3);
    CHECK(FPaxSurvivalCatalog::Items().size()==210 && FPaxSurvivalCatalog::Enemies().size()==7);
    std::set<EPaxSurvivalWeaponPattern> Patterns;
    for (const auto& Weapon:FPaxSurvivalCatalog::Weapons()) Patterns.insert(Weapon.Pattern);
    CHECK(Patterns.size()==15);
    for (int32_t Family=1;Family<=30;++Family)
        for (int32_t Tier=1;Tier<=7;++Tier)
        {
            const auto* Item=FPaxSurvivalCatalog::Item(Family*10+Tier);
            CHECK(Item && Item->FamilyId==Family && Item->Tier==Tier && Item->Value>0);
        }
    CHECK(FPaxSectorSurvival::WaveDurationSeconds(1)==20);
    CHECK(FPaxSectorSurvival::WaveDurationSeconds(24)==90);
    for(int32_t Wave=2;Wave<=24;++Wave) CHECK(FPaxSectorSurvival::WaveDurationSeconds(Wave)>FPaxSectorSurvival::WaveDurationSeconds(Wave-1));
    FPaxSectorSurvival Game;
    FPaxSurvivalSetup Setup;
    Setup.ArchetypeIds[0]=2;
    CHECK(!Game.Start(Setup));
    Setup.UnlockedIds[0]={2};
    CHECK(Game.Start(Setup));
    const auto Hash=Game.StateHash();
    Setup.PlayerCount=5;
    CHECK(!Game.Start(Setup) && Game.StateHash()==Hash);
}

FPaxSurvivalInput Steering(const FPaxSurvivalState& State,int32_t Id)
{
    const auto& Player=State.Players[Id-1];
    const int32_t Phase=(State.ElapsedTicks/26+Id-1)%4;
    const FPaxSurvivalPoint Ring[]={{7400,5400},{-7400,5400},{-7400,-5400},{7400,-5400}};
    auto Target=Ring[Phase];
    // Steer tangentially around the nearest danger, with room at the perimeter.
    const auto Distance=[&](FPaxSurvivalPoint P){ const int64_t X=P.X-Player.Position.X,Y=P.Y-Player.Position.Y;return X*X+Y*Y; };
    if (!State.Enemies.empty())
    {
        const auto Closest=std::min_element(State.Enemies.begin(),State.Enemies.end(),[&](const auto& A,const auto& B){return Distance(A.Position)<Distance(B.Position);});
        if(Distance(Closest->Position)<1100LL*1100)
        {
            const int32_t X=Player.Position.X-Closest->Position.X,Y=Player.Position.Y-Closest->Position.Y;
            Target={std::clamp(Player.Position.X+X*4,-7600,7600),std::clamp(Player.Position.Y+Y*4,-5650,5650)};
        }
    }
    return {std::clamp(Target.X-Player.Position.X,-1000,1000),std::clamp(Target.Y-Player.Position.Y,-1000,1000),0,0,false};
}

void FirstWaveAndIndividualShop()
{
    FPaxSectorSurvival Game, Peer;
    FPaxSurvivalSetup Setup;
    Setup.PlayerCount=2;
    CHECK(Game.Start(Setup) && Peer.Start(Setup));
    CHECK(!Game.SetInput(1,{1001,0,0,0,false}));
    CHECK(Game.GetState().PhaseTicksRemaining==600);
    CHECK(Game.GetRerollPrice(1)==-1 && Game.GetWeaponSellPrice(1,0)==-1);
    for(int32_t Tick=0;Tick<600;++Tick)
    {
        for(int32_t Id:{1,2})
        {
            const auto Input=Steering(Game.GetState(),Id);
            CHECK(Game.SetInput(Id,Input) && Peer.SetInput(Id,Input));
        }
        Game.AdvanceTicks();Peer.AdvanceTicks();
        CHECK(Game.StateHash()==Peer.StateHash());
        CHECK(Game.GetState().Enemies.size()<=FPaxSectorSurvival::EnemyCap);
        CHECK(Game.GetState().Projectiles.size()<=FPaxSectorSurvival::ProjectileCap);
    }
    CHECK(Game.GetState().Phase==EPaxSurvivalPhase::Shop && Game.GetState().Wave==1);
    const auto& Players=Game.GetState().Players;
    CHECK(Players[0].Offers.size()>=4 && Players[1].Offers.size()>=4);
    const auto OtherCurrency=Players[1].Currency;
    const auto Offer=std::find_if(Players[0].Offers.begin(),Players[0].Offers.end(),[&](const auto& Item){
        return Item.Kind!=EPaxSurvivalOfferKind::Repair && Item.Price<=Players[0].Currency;
    });
    CHECK(Offer!=Players[0].Offers.end());
    const int32_t OfferId=Offer->Id, OtherOfferId=Players[1].Offers.front().Id;
    CHECK(!Game.Buy(1,OtherOfferId));
    CHECK(Game.Buy(1,OfferId));
    CHECK(!Game.Buy(1,OfferId) && Players[1].Currency==OtherCurrency);
    CHECK(Game.GetWeaponSellPrice(2,0)==-1 && Game.GetRerollPrice(2)==4);
    const int32_t GuestRerollPrice=Game.GetRerollPrice(2);
    CHECK(Game.Reroll(2) && Players[1].Currency==OtherCurrency-GuestRerollPrice);
    CHECK(Game.GetRerollPrice(2)==6);
    CHECK(Game.SetReady(1,true) && Game.GetState().Phase==EPaxSurvivalPhase::Shop);
    CHECK(!Game.Reroll(1));
    Game.AdvanceTicks(200);
    CHECK(Game.GetState().Phase==EPaxSurvivalPhase::Shop);
    CHECK(Game.SetReady(2,true));
    CHECK(Game.GetState().Phase==EPaxSurvivalPhase::Wave && Game.GetState().Wave==2);
    CHECK(Game.GetState().PhaseTicksRemaining==FPaxSectorSurvival::WaveDurationSeconds(2)*FPaxSectorSurvival::TicksPerSecond);
}

FPaxSurvivalInput TacticalPilot(const FPaxSurvivalState& State,int32_t Id);

void OpeningHordeWaitsForWarning()
{
    FPaxSectorSurvival Game;
    CHECK(Game.Start(FPaxSurvivalSetup{}));
    Game.AdvanceTicks();
    CHECK(Game.GetState().ElapsedTicks==1);
    CHECK(Game.GetState().Enemies.empty());
    CHECK(Game.GetState().Projectiles.empty());
    const auto Warnings=Game.GetState().SpawnTelegraphs;
    CHECK(Warnings.size()==3);
    const auto Position=Game.GetState().Players.front().Position;
    for(const auto& Entry:Warnings)
    {
        const int64_t X=Entry.Position.X-Position.X,Y=Entry.Position.Y-Position.Y;
        CHECK(X*X+Y*Y>=2200LL*2200 && X*X+Y*Y<=3100LL*3100);
        CHECK(Entry.ArrivalTick==Game.GetState().ElapsedTicks+FPaxSectorSurvival::SpawnTelegraphTicks);
    }

    auto MovedWarning=Game;
    auto& ReplayWarnings=const_cast<FPaxSurvivalState&>(MovedWarning.GetState()).SpawnTelegraphs;
    ++ReplayWarnings.front().ArrivalTick;
    CHECK(MovedWarning.StateHash()!=Game.StateHash());

    Game.AdvanceTicks(FPaxSectorSurvival::SpawnTelegraphTicks-1);
    CHECK(Game.GetState().ElapsedTicks==21 && Game.GetState().Enemies.empty());
    // Isolate the overlapping-arrival edge case even if the pilot stops on the marked point.
    auto& Pilot=const_cast<FPaxSurvivalState&>(Game.GetState()).Players.front();
    Pilot.Position=Warnings.front().Position;
    Game.AdvanceTicks();
    CHECK(Game.GetState().ElapsedTicks==22 && Game.GetState().Enemies.size()==3);
    CHECK(Game.GetState().SpawnTelegraphs.empty());
    for(const auto& Warning:Warnings)
    {
        const auto Arrived=std::find_if(Game.GetState().Enemies.begin(),Game.GetState().Enemies.end(),
            [&](const auto& Enemy){return Enemy.Id==Warning.Id;});
        CHECK(Arrived!=Game.GetState().Enemies.end() && Arrived->DefinitionId==Warning.DefinitionId);
        CHECK(Arrived->Position.X==Warning.Position.X && Arrived->Position.Y==Warning.Position.Y);
        CHECK(Arrived->SpawnGraceTicks>0);
    }
    CHECK(Game.GetState().Players.front().Health==Game.GetState().Players.front().MaxHealth);
    CHECK(Game.GetState().Players.front().Shield==Game.GetState().Players.front().MaxShield);
}

void OpeningWaveHasRealHordeDensity()
{
    FPaxSectorSurvival Game;
    CHECK(Game.Start(FPaxSurvivalSetup{}));
    std::set<int32_t> Arrived;
    size_t Peak=0;
    while(Game.GetState().Phase==EPaxSurvivalPhase::Wave)
    {
        const auto& State=Game.GetState();
        CHECK(Game.SetInput(1,TacticalPilot(State,1)));
        Game.AdvanceTicks();
        Peak=std::max(Peak,State.Enemies.size());
        for(const auto& Enemy:State.Enemies)Arrived.insert(Enemy.Id);
        CHECK(State.SpawnTelegraphs.size()<=FPaxSectorSurvival::SpawnTelegraphCap);
        CHECK(State.SpawnTelegraphs.size()+State.Enemies.size()<=FPaxSectorSurvival::EnemyCap);
    }
    CHECK(Game.GetState().Phase==EPaxSurvivalPhase::Shop && Game.GetState().ElapsedTicks==600);
    CHECK(Arrived.size()>=60 && Arrived.size()<=85);
    CHECK(Peak>=10 && Game.GetState().SpawnTelegraphs.empty());
    const auto& Pilot=Game.GetState().Players.front();
    CHECK(std::any_of(Pilot.Offers.begin(),Pilot.Offers.end(),[&](const auto& Offer) {
        return Offer.Kind==EPaxSurvivalOfferKind::Item && Offer.Price<=Pilot.Currency;
    }));
    std::cout<<"OPENING HORDE | "<<Arrived.size()<<" real arrivals | "<<Peak<<" living peak | "
        <<Pilot.Kills<<" destroyed | "<<Pilot.Currency<<" alloys at first shop"<<std::endl;
}

void ManualAimKeepsTheFullWeaponRange()
{
    FPaxSectorSurvival Game;
    CHECK(Game.Start(FPaxSurvivalSetup{}));
    auto& State=const_cast<FPaxSurvivalState&>(Game.GetState());
    State.Enemies.push_back({10001,1,{2800,0},90,90,0,0,0,20});
    Game.AdvanceTicks();
    CHECK(State.Projectiles.empty());
    CHECK(Game.SetInput(1,{0,0,1000,0,true}));
    Game.AdvanceTicks();
    CHECK(!State.Projectiles.empty() && State.Projectiles.front().Velocity.X>0);
    Game.AdvanceTicks(11);
    CHECK(State.Enemies.front().Health<90);

    using Pattern=EPaxSurvivalWeaponPattern;
    CHECK(FPaxSectorSurvival::GetAutoAcquireRange(Pattern::Beam,5232,155)==2200);
    CHECK(FPaxSectorSurvival::GetAutoAcquireRange(Pattern::Orbit,1920,310)==1920);
    CHECK(FPaxSectorSurvival::GetAutoAcquireRange(Pattern::Cryo,1742,1320)==1320);
    for(int32_t Archetype:{21,3})
    {
        FPaxSectorSurvival Beam;
        FPaxSurvivalSetup Setup;
        Setup.ArchetypeIds[0]=Archetype;Setup.UnlockedIds[0]={Archetype};
        CHECK(Beam.Start(Setup));
        auto& BeamState=const_cast<FPaxSurvivalState&>(Beam.GetState());
        const auto Position=BeamState.Players.front().Position;
        BeamState.Enemies.push_back({10001,1,{Position.X+4900,Position.Y},90,90,0,0,0,20});
        Beam.AdvanceTicks();
        CHECK(Beam.GetEvents().size()==1 && BeamState.Enemies.front().Health==90);
        CHECK(Beam.SetInput(1,{0,0,1000,0,true}));
        Beam.AdvanceTicks();
        CHECK((BeamState.Enemies.front().Health<90)==(Archetype==3));
    }
}

void PrismBossShowsALockedDodgeWindow()
{
    FPaxSectorSurvival Game;
    CHECK(Game.Start(FPaxSurvivalSetup{}));
    auto& State=const_cast<FPaxSurvivalState&>(Game.GetState());
    State.Players.front().Weapons.clear();
    State.SpawnTelegraphs.clear();
    const FPaxSurvivalPoint OriginalTarget=State.Players.front().Position;
    const FPaxSurvivalPoint BossPosition{OriginalTarget.X+3000,OriginalTarget.Y};
    State.Enemies.push_back({10001,6,BossPosition,650,650,0,0,0,0});

    Game.AdvanceTicks();
    auto FindBoss=[&]() -> FPaxSurvivalEnemy& {
        const auto It=std::find_if(State.Enemies.begin(),State.Enemies.end(),[](const auto& Enemy){return Enemy.Id==10001;});
        CHECK(It!=State.Enemies.end());
        return *It;
    };
    CHECK(FindBoss().AttackWindupTicks==36);
    const auto LockedDirection=FindBoss().AttackDirection;
    CHECK(LockedDirection.X<0 && LockedDirection.Y==0);
    CHECK(std::count_if(State.Projectiles.begin(),State.Projectiles.end(),[](const auto& Shot){return Shot.bHostile&&Shot.DefinitionId==6;})==0);

    State.Players.front().Position={OriginalTarget.X,OriginalTarget.Y+1800};
    Game.AdvanceTicks(35);
    CHECK(FindBoss().AttackWindupTicks==1);
    CHECK(FindBoss().AttackDirection.X==LockedDirection.X&&FindBoss().AttackDirection.Y==LockedDirection.Y);
    CHECK(std::count_if(State.Projectiles.begin(),State.Projectiles.end(),[](const auto& Shot){return Shot.bHostile&&Shot.DefinitionId==6;})==0);

    Game.AdvanceTicks();
    std::vector<FPaxSurvivalProjectile> Salvo;
    for(const auto& Shot:State.Projectiles)if(Shot.bHostile&&Shot.DefinitionId==6)Salvo.push_back(Shot);
    CHECK(FindBoss().AttackWindupTicks==0 && FindBoss().AttackTicks==52);
    CHECK(Salvo.size()==3);
    CHECK(Salvo[0].Velocity.X<0&&Salvo[0].Velocity.Y>0);
    CHECK(Salvo[1].Velocity.X<0&&Salvo[1].Velocity.Y==0);
    CHECK(Salvo[2].Velocity.X<0&&Salvo[2].Velocity.Y<0);
}

void CoOpScalesAndPositionsStayBounded()
{
    FPaxSectorSurvival Solo,Coop;
    FPaxSurvivalSetup Setup;
    CHECK(Solo.Start(Setup));
    Setup.PlayerCount=4;
    CHECK(Coop.Start(Setup));
    CHECK(Coop.SetConnected(3,false) && Coop.SetConnected(4,false));
    Solo.AdvanceTicks(1+FPaxSectorSurvival::SpawnTelegraphTicks);Coop.AdvanceTicks(1+FPaxSectorSurvival::SpawnTelegraphTicks);
    CHECK(Solo.GetState().PhaseTicksRemaining==Coop.GetState().PhaseTicksRemaining);
    CHECK(Solo.GetState().Enemies.size()<Coop.GetState().Enemies.size());
    CHECK(Solo.GetState().Enemies.front().MaxHealth<Coop.GetState().Enemies.front().MaxHealth);
    CHECK(Coop.SetInput(1,{1000,1000,0,0,false}));
    for (int32_t I=0;I<120;++I) Coop.AdvanceTicks();
    const auto P=Coop.GetState().Players.front().Position;
    CHECK(std::abs(P.X)<=FPaxSectorSurvival::ArenaHalfWidth && std::abs(P.Y)<=FPaxSectorSurvival::ArenaHalfHeight);
}
void RejoinsCannotResetExistingBuild()
{
    FPaxSectorSurvival Game;
    FPaxSurvivalSetup Setup; Setup.PlayerCount=4;
    CHECK(Game.Start(Setup));
    for(int32_t Id=1;Id<=4;++Id) CHECK(Game.SetConnected(Id,false));
    const auto Before=Game.StateHash();
    Game.AdvanceTicks(900);
    CHECK(Game.StateHash()==Before);
    CHECK(!Game.SetJoiningArchetype(2,2));
    CHECK(Game.SetJoiningArchetype(2,2,{2}));
    CHECK(Game.SetConnected(2,true));
    CHECK(Game.GetMoveSpeed(2)>0);
    CHECK(Game.GetState().Players[1].Weapons.front().WeaponId==6);
    Game.AdvanceTicks(3);
    CHECK(Game.SetConnected(2,false));
    CHECK(!Game.SetJoiningArchetype(2,1));
    CHECK(Game.SetConnected(2,true));
    CHECK(Game.GetState().Players[1].ArchetypeId==2);
}

bool HasEvent(const FPaxSectorSurvival& Game,EPaxSurvivalEventKind Kind,int32_t PlayerId)
{
    return std::any_of(Game.GetEvents().begin(),Game.GetEvents().end(),[&](const auto& Entry) {
        return Entry.Kind==Kind && Entry.PlayerId==PlayerId;
    });
}

void ManualAimAndHitJournal()
{
    FPaxSectorSurvival Auto,Manual;
    FPaxSurvivalSetup Setup;
    CHECK(Auto.Start(Setup) && Manual.Start(Setup));
    CHECK(Manual.SetInput(1,{0,0,0,-1000,true}));
    Auto.AdvanceTicks();
    Manual.AdvanceTicks();
    CHECK(Auto.GetState().Projectiles.empty() && !HasEvent(Auto,EPaxSurvivalEventKind::Shot,1));
    CHECK(Manual.GetState().Projectiles.size()==1 && HasEvent(Manual,EPaxSurvivalEventKind::Shot,1));
    const auto First=Manual.GetState().Projectiles.front();
    CHECK(First.Velocity.X==0 && First.Velocity.Y<0 && First.OwnerPlayerId==1);
    auto& State=const_cast<FPaxSurvivalState&>(Manual.GetState());
    constexpr int32_t TestEnemyId=10001;
    State.Enemies.push_back({TestEnemyId,1,{First.Position.X,First.Position.Y-330},33,33,0});
    Manual.AdvanceTicks(2);
    const auto Hit=std::find_if(Manual.GetEvents().begin(),Manual.GetEvents().end(),[](const auto& Entry) {
        return Entry.Kind==EPaxSurvivalEventKind::Hit && Entry.EntityId==TestEnemyId;
    });
    CHECK(Hit!=Manual.GetEvents().end() && Hit->PlayerId==1 && Hit->DefinitionId==1 && Hit->Amount>0);
}

void DownedRescueAndDefeat()
{
    const auto IncomingShot=[](FPaxSectorSurvival& Game) {
        // Inject one hit to isolate the downing transition from enemy spawn timing.
        auto& State=const_cast<FPaxSurvivalState&>(Game.GetState());
        auto& Pilot=State.Players.front();
        Pilot.Health=1;
        Pilot.Shield=0;
        State.Projectiles.push_back({10001,0,3,Pilot.Position,{},82,true,4,70});
    };

    FPaxSectorSurvival Coop;
    FPaxSurvivalSetup Setup;
    Setup.PlayerCount=2;
    CHECK(Coop.Start(Setup));
    IncomingShot(Coop);
    Coop.AdvanceTicks();
    const auto& Patient=Coop.GetState().Players.front();
    CHECK(Patient.bDowned && Patient.Health==0 && HasEvent(Coop,EPaxSurvivalEventKind::Downed,1));
    CHECK(Coop.SetInput(1,{1000,0,0,0,false}));
    const auto Immobilized=Patient.Position;
    Coop.AdvanceTicks(73);
    CHECK(Patient.bDowned && Patient.Position.X==Immobilized.X && Patient.Position.Y==Immobilized.Y);
    Coop.AdvanceTicks();
    CHECK(!Patient.bDowned && Patient.Health>0 && HasEvent(Coop,EPaxSurvivalEventKind::Revived,1));
    CHECK(Coop.GetState().Phase==EPaxSurvivalPhase::Wave && Coop.GetState().PhaseTicksRemaining==525);

    FPaxSectorSurvival Solo;
    Setup.PlayerCount=1;
    CHECK(Solo.Start(Setup));
    IncomingShot(Solo);
    Solo.AdvanceTicks();
    CHECK(Solo.GetState().Phase==EPaxSurvivalPhase::Defeat && HasEvent(Solo,EPaxSurvivalEventKind::Defeat,0));
    const auto Frozen=Solo.StateHash();
    Solo.AdvanceTicks(600);
    CHECK(Solo.StateHash()==Frozen && Solo.GetEarnedUnlockIds(1).empty());
}

FPaxSurvivalInput TacticalPilot(const FPaxSurvivalState& State,int32_t Id)
{
    const auto& Ship=State.Players[Id-1];
    constexpr FPaxSurvivalPoint Directions[]={{1000,0},{924,383},{707,707},{383,924},{0,1000},{-383,924},{-707,707},{-924,383},
        {-1000,0},{-924,-383},{-707,-707},{-383,-924},{0,-1000},{383,-924},{707,-707},{924,-383},{0,0}};
    FPaxSurvivalInput Input;
    int64_t Best=std::numeric_limits<int64_t>::min();
    for(const auto Aim:Directions)
    {
        const auto PositionAt=[&](int32_t Milliseconds) {
            return FPaxSurvivalPoint{
                std::clamp(Ship.Position.X+Aim.X*Milliseconds/1000,-8052,8052),
                std::clamp(Ship.Position.Y+Aim.Y*Milliseconds/1000,-6004,6004)};
        };
        const auto DistanceSq=[](FPaxSurvivalPoint A,FPaxSurvivalPoint B) {
            const int64_t X=A.X-B.X,Y=A.Y-B.Y;
            return X*X+Y*Y;
        };
        const auto Next=PositionAt(850);
        int64_t Score=(Aim.X||Aim.Y)?280:0;
        Score-=DistanceSq(Next,{(Id%2?-1:1)*1000,0})/100000;
        for(const auto& Enemy:State.Enemies)
        {
            const int64_t Distance=DistanceSq(Next,Enemy.Position);
            if(Distance<3000LL*3000)
            {
                if(Distance<710LL*710) Score-=140000;
                const bool Ranged=Enemy.DefinitionId==3||Enemy.DefinitionId==6||Enemy.DefinitionId==7;
                Score-=int64_t{Ranged?110000000:420000000}/std::max<int64_t>(9000,Distance);
            }
        }
        for(const auto& Round:State.Projectiles)
        {
            if(!Round.bHostile || DistanceSq(Ship.Position,Round.Position)>4700LL*4700) continue;
            for(const int Ticks:{3,6,9,12})
            {
                const auto Position=PositionAt(82*Ticks);
                const auto Distance=DistanceSq(Position,{Round.Position.X+Round.Velocity.X*Ticks,Round.Position.Y+Round.Velocity.Y*Ticks});
                if(Distance<410LL*410) Score-=80000;
                else if(Distance<950LL*950) Score-=285000000LL/Distance;
            }
        }
        int64_t RewardRange=3800LL*3800;
        int64_t InitialRewardRange=RewardRange;
        for(const auto& Drop:State.Pickups)
        {
            RewardRange=std::min(RewardRange,DistanceSq(Next,Drop.Position));
            InitialRewardRange=std::min(InitialRewardRange,DistanceSq(Ship.Position,Drop.Position));
        }
        Score+=(InitialRewardRange-RewardRange)/380;
        if(Score>Best) {Best=Score;Input.MoveX=Aim.X;Input.MoveY=Aim.Y;}
    }
    return Input;
}

template<class TGame>
void RacialAbilitiesHaveDistinctEffectsAndCooldowns(TGame& Game)
{
    if constexpr (requires(TGame& Simulation) { Simulation.ActivateAbility(1); })
    {
        FPaxSurvivalSetup Setup;
        Setup.PlayerCount=3;
        Setup.ArchetypeIds={1,11,21,1};
        CHECK(Game.Start(Setup));
        auto& State=const_cast<FPaxSurvivalState&>(Game.GetState());
        auto& Terran=State.Players[0];
        auto& Organic=State.Players[1];
        auto& Crystal=State.Players[2];
        Terran.Position={-5000,-3000};Organic.Position={0,0};Crystal.Position={4000,3000};

        Terran.Shield=0;
        Organic.Health=40;
        const FPaxSurvivalPoint TerranTarget{Terran.Position.X+700,Terran.Position.Y};
        const FPaxSurvivalPoint OrganicTarget{Organic.Position.X+350,Organic.Position.Y};
        const FPaxSurvivalPoint CrystalTarget{Crystal.Position.X+1000,Crystal.Position.Y};
        const FPaxSurvivalPoint CrystalBycatch{Crystal.Position.X+1000,Crystal.Position.Y+700};
        State.Enemies.push_back({9001,1,TerranTarget,500,500,0,0,0,0});
        State.Enemies.push_back({9002,1,OrganicTarget,500,500,0,0,0,0});
        State.Enemies.push_back({9003,1,CrystalTarget,500,500,0,0,0,0});
        State.Enemies.push_back({9004,1,CrystalBycatch,500,500,0,0,0,0});
        CHECK(Game.SetInput(3,{0,0,1000,0,true}));

        const FPaxSurvivalPoint BeforeTerranTarget=State.Enemies[0].Position;
        const int32_t BeforeOrganicHealth=Organic.Health;
        const int32_t BeforeCrystalTarget=State.Enemies[2].Health;
        const int32_t BeforeCrystalBycatch=State.Enemies[3].Health;

        CHECK(Game.ActivateAbility(1));
        CHECK(Terran.Shield>0);
        CHECK(State.Enemies[0].Position.X!=BeforeTerranTarget.X
            ||State.Enemies[0].Position.Y!=BeforeTerranTarget.Y);
        CHECK(!Game.ActivateAbility(1));

        CHECK(Game.ActivateAbility(2));
        CHECK(Organic.Health>BeforeOrganicHealth);
        CHECK(State.Enemies[1].SlowTicks>0);
        CHECK(!Game.ActivateAbility(2));
        CHECK(!Game.ActivateAbility(1));

        CHECK(Game.ActivateAbility(3));
        CHECK(State.Enemies[2].Health<BeforeCrystalTarget);
        CHECK(State.Enemies[3].Health==BeforeCrystalBycatch);
        CHECK(!Game.ActivateAbility(3));
        CHECK(!Game.ActivateAbility(1));
        CHECK(Terran.AbilityCooldownTicks==360&&Organic.AbilityCooldownTicks==420&&Crystal.AbilityCooldownTicks==330);
        CHECK(std::count_if(Game.GetEvents().begin(),Game.GetEvents().end(),[](const auto& Entry) {
            return Entry.Kind==EPaxSurvivalEventKind::AbilityActivated;
        })==3);
        Game.AdvanceTicks();
        CHECK(Terran.AbilityCooldownTicks==359&&Organic.AbilityCooldownTicks==419&&Crystal.AbilityCooldownTicks==329);
    }
    else
    {
        CHECK(false);
    }
}

struct FFullRunResult
{
    uint64_t Hash;
    int32_t CompletedWaves, Kills, Collected, PeakWeapons;
    bool bLimitHandled;
};

FFullRunResult PlayFullRun(int32_t Players)
{
    FPaxSectorSurvival Game;
    FPaxSurvivalSetup Setup;Setup.PlayerCount=Players;
    CHECK(Game.Start(Setup));
    uint64_t LastEvent=0;
    int32_t Collected=0,PeakWeapons=0;
    bool LimitHandled=false;
    while(Game.GetState().Phase==EPaxSurvivalPhase::Wave || Game.GetState().Phase==EPaxSurvivalPhase::Shop)
    {
        const auto& State=Game.GetState();
        if(State.Phase==EPaxSurvivalPhase::Wave)
        {
            const int32_t InitialWave=State.Wave;
            const auto Limit=FPaxSectorSurvival::WaveDurationSeconds(InitialWave)*FPaxSectorSurvival::TicksPerSecond;
            CHECK(State.PhaseTicksRemaining>0 && State.PhaseTicksRemaining<=Limit);
            for(int32_t Id=1;Id<=Players;++Id) CHECK(Game.SetInput(Id,TacticalPilot(State,Id)));
            Game.AdvanceTicks();
            for(const auto& Entry:Game.GetEvents())
                if(Entry.Sequence>LastEvent)
                {LastEvent=Entry.Sequence;Collected+=Entry.Kind==EPaxSurvivalEventKind::Pickup?1:0;}
            CHECK(State.Enemies.size()<=FPaxSectorSurvival::EnemyCap && State.Projectiles.size()<=FPaxSectorSurvival::ProjectileCap
                && State.Pickups.size()<=FPaxSectorSurvival::PickupCap);
            continue;
        }
        for(int32_t Id=1;Id<=Players;++Id)
        {
            const auto& Unit=State.Players[Id-1];
            for(int32_t Pass=0;Pass<2;++Pass)
            {
                for(const auto& Offer:Unit.Offers)
                    if(!Offer.bSold && Offer.Kind==EPaxSurvivalOfferKind::Repair && Unit.Health+24<Unit.MaxHealth)
                        Game.Buy(Id,Offer.Id);
                for(auto It=Unit.Offers.rbegin();It!=Unit.Offers.rend();++It)
                {
                    const auto& Offer=*It;
                    if(Offer.bSold || Offer.Kind!=EPaxSurvivalOfferKind::Weapon) continue;
                    if(Unit.Weapons.size()==FPaxSectorSurvival::MaxWeapons)
                    {
                        const bool Merge=std::any_of(Unit.Weapons.begin(),Unit.Weapons.end(),[&](const auto& Slot)
                        {return Slot.WeaponId==Offer.DefinitionId && Slot.Tier==Offer.Tier && Slot.Tier<5;});
                        if(!Merge && Unit.Currency>=Offer.Price)
                        {
                            const auto Result=Game.Buy(Id,Offer.Id);
                            CHECK(Result.Error==EPaxSurvivalError::Slots);
                            LimitHandled=true;
                            continue;
                        }
                    }
                    Game.Buy(Id,Offer.Id);
                }
                for(const auto& Offer:Unit.Offers)
                    if(!Offer.bSold && Offer.Kind==EPaxSurvivalOfferKind::Item) Game.Buy(Id,Offer.Id);
                if(Pass==0 && Unit.Currency>=25) Game.Reroll(Id);
            }
            CHECK(Unit.Weapons.size()<=FPaxSectorSurvival::MaxWeapons);
            PeakWeapons=std::max(PeakWeapons,static_cast<int32_t>(Unit.Weapons.size()));
        }
        for(int32_t Id=1;Id<=Players;++Id) CHECK(Game.SetReady(Id,true));
    }
    const auto& Result=Game.GetState();
    int32_t Kills=0;
    for(const auto& Unit:Result.Players) Kills+=Unit.Kills;
    std::cout<<"SEED 42 | "<<Players<<" pilots | "<<Result.CompletedWaves<<" waves | "<<Result.ElapsedTicks<<" ticks | "
        <<Kills<<" destroyed | "<<Collected<<" pickups | "<<PeakWeapons<<" weapons | "<<Game.StateHash()<<std::endl;
    CHECK(Result.Phase==EPaxSurvivalPhase::Victory && Result.CompletedWaves==24);
    CHECK(!Game.GetEarnedUnlockIds(1).empty());
    const auto Frozen=Game.StateHash();
    Game.AdvanceTicks(10);
    CHECK(Game.StateHash()==Frozen);
    return {Frozen,Result.CompletedWaves,Kills,Collected,PeakWeapons,LimitHandled};
}

void CompleteSeededRunAndCappedBuilds()
{
    const auto Solo=PlayFullRun(1);
    CHECK(Solo.Kills>75 && Solo.Collected>28 && Solo.PeakWeapons==6 && Solo.bLimitHandled);
    const auto Coop=PlayFullRun(2);
    CHECK(Coop.Kills>Solo.Kills && Coop.PeakWeapons==6 && Coop.bLimitHandled);
    CHECK(PlayFullRun(2).Hash==Coop.Hash);
}

}

int main()
{
    try
    {
        CatalogAndSetup();
        OpeningHordeWaitsForWarning();
        OpeningWaveHasRealHordeDensity();
        ManualAimKeepsTheFullWeaponRange();
        PrismBossShowsALockedDodgeWindow();
        FirstWaveAndIndividualShop();
        CoOpScalesAndPositionsStayBounded();
        RejoinsCannotResetExistingBuild();
        ManualAimAndHitJournal();
        DownedRescueAndDefeat();
        FPaxSectorSurvival AbilityGame;
        RacialAbilitiesHaveDistinctEffectsAndCooldowns(AbilityGame);
        CompleteSeededRunAndCappedBuilds();
        std::cout<<"PASS catalog, timer, targeting, rescue, defeat, economy, loadout limits and deterministic victory\n";
        return 0;
    }
    catch (const std::exception& Error)
    {
        std::cerr<<"FAIL sector survival: "<<Error.what()<<'\n';
        return 1;
    }
}
