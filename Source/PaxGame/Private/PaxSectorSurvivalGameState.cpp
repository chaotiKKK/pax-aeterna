#include "PaxSectorSurvivalGameState.h"
#include "FPaxSectorSurvival.h"
#include "Net/UnrealNetwork.h"

APaxSectorSurvivalGameState::APaxSectorSurvivalGameState()
{
    bReplicates=true;bAlwaysRelevant=true;SetNetUpdateFrequency(15.f);SetMinNetUpdateFrequency(15.f);
}
const FPaxSurvivalNetPlayer* APaxSectorSurvivalGameState::FindPlayer(int32 Id) const
{return Players.FindByPredicate([Id](const auto& P){return P.Id==Id;});}
void APaxSectorSurvivalGameState::OnRep_State(){OnSnapshotChanged.Broadcast();}
void APaxSectorSurvivalGameState::Publish(const FPaxSectorSurvival& Simulation,const TArray<uint32>& InputSequences)
{
    if(!HasAuthority())return;
    const auto& Source=Simulation.GetState();
    SimulationRulesVersion=FPaxSectorSurvival::RulesVersion;
    Phase=static_cast<EPaxSurvivalNetPhase>(Source.Phase);Wave=Source.Wave;ServerTick=Source.ElapsedTicks;
    PhaseTicksRemaining=Source.PhaseTicksRemaining;CompletedWaves=Source.CompletedWaves;
    Players.Reset();Shop.Reset();
    for(const auto& P:Source.Players)
    {
        auto& N=Players.AddDefaulted_GetRef();N.Id=P.Id;N.ArchetypeId=P.ArchetypeId;
        N.Position=FVector(P.Position.X,P.Position.Y,0.);N.Health=P.Health;N.MaxHealth=P.MaxHealth;
        N.Shield=P.Shield;N.MaxShield=P.MaxShield;N.Currency=P.Currency;N.XP=P.XP;N.Level=P.Level;
        N.Kills=P.Kills;N.ReviveTicks=P.ReviveTicks;N.bConnected=P.bConnected;N.bDowned=P.bDowned;N.bReady=P.bReady;
        N.MoveSpeed=Simulation.GetMoveSpeed(P.Id);
        N.AbilityCooldownTicks=P.AbilityCooldownTicks;
        N.RerollPrice=Simulation.GetRerollPrice(P.Id);
        N.InputSequence=InputSequences.IsValidIndex(P.Id-1)?InputSequences[P.Id-1]:0;
        for(int32 Slot=0;Slot<int32(P.Weapons.size());++Slot)
        {const auto& W=P.Weapons[Slot];auto& Weapon=N.Weapons.AddDefaulted_GetRef();Weapon.WeaponId=W.WeaponId;Weapon.Tier=W.Tier;Weapon.SellPrice=Simulation.GetWeaponSellPrice(P.Id,Slot);}
        for(int32 Item:P.Items)N.Items.Add(Item);
        for(const auto& O:P.Offers)
        {
            auto& Offer=Shop.AddDefaulted_GetRef();Offer.PlayerId=P.Id;Offer.Id=O.Id;Offer.DefinitionId=O.DefinitionId;
            Offer.Tier=O.Tier;Offer.Price=O.Price;Offer.Kind=uint8(O.Kind);Offer.bSold=O.bSold;
        }
    }
    Enemies.Reset();
    for(const auto& E:Source.Enemies)
    {auto& N=Enemies.AddDefaulted_GetRef();N.Id=E.Id;N.DefinitionId=E.DefinitionId;N.Position=FVector(E.Position.X,E.Position.Y,0.);N.Health=E.Health;N.MaxHealth=E.MaxHealth;
        N.AttackWindupTicks=E.AttackWindupTicks;N.AttackDirection=FVector(E.AttackDirection.X,E.AttackDirection.Y,0.);}
    SpawnTelegraphs.Reset();
    for(const auto& T:Source.SpawnTelegraphs)
    {
        auto& N=SpawnTelegraphs.AddDefaulted_GetRef();
        N.Id=T.Id;N.DefinitionId=T.DefinitionId;N.Position=FVector(T.Position.X,T.Position.Y,0.);
        N.ArrivalTick=T.ArrivalTick;
    }
    Projectiles.Reset();
    for(const auto& P:Source.Projectiles)
    {
        auto& N=Projectiles.AddDefaulted_GetRef();N.Id=P.Id;N.OwnerPlayerId=P.OwnerPlayerId;N.DefinitionId=P.DefinitionId;
        N.Position=FVector(P.Position.X,P.Position.Y,45.);N.Velocity=FVector(P.Velocity.X,P.Velocity.Y,0.);
        N.Radius=P.Radius;N.bHostile=P.bHostile;
    }
    Loot.Reset();
    for(const auto& P:Source.Pickups)
    {auto& N=Loot.AddDefaulted_GetRef();N.Id=P.Id;N.Position=FVector(P.Position.X,P.Position.Y,20.);N.Currency=P.Currency;N.XP=P.XP;}
    Events.Reset();
    for(const auto& E:Simulation.GetEvents())
    {
        auto& N=Events.AddDefaulted_GetRef();N.Sequence=E.Sequence;N.ServerTick=E.ServerTick;N.Kind=uint8(E.Kind);
        N.PlayerId=E.PlayerId;N.EntityId=E.EntityId;N.DefinitionId=E.DefinitionId;
        N.Position=FVector(E.Position.X,E.Position.Y,55.);N.OtherPosition=FVector(E.OtherPosition.X,E.OtherPosition.Y,55.);
        N.Amount=E.Amount;N.bHeavy=E.bHeavy;
    }
}
void APaxSectorSurvivalGameState::GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const
{
    Super::GetLifetimeReplicatedProps(OutLifetimeProps);
    DOREPLIFETIME(APaxSectorSurvivalGameState,bLobby);DOREPLIFETIME(APaxSectorSurvivalGameState,Phase);
    DOREPLIFETIME(APaxSectorSurvivalGameState,RunGeneration);
    DOREPLIFETIME(APaxSectorSurvivalGameState,SimulationRulesVersion);
    DOREPLIFETIME(APaxSectorSurvivalGameState,Wave);DOREPLIFETIME(APaxSectorSurvivalGameState,ServerTick);
    DOREPLIFETIME(APaxSectorSurvivalGameState,PhaseTicksRemaining);DOREPLIFETIME(APaxSectorSurvivalGameState,CompletedWaves);
    DOREPLIFETIME(APaxSectorSurvivalGameState,bSoloPaused);DOREPLIFETIME(APaxSectorSurvivalGameState,Players);
    DOREPLIFETIME(APaxSectorSurvivalGameState,SpawnTelegraphs);
    DOREPLIFETIME(APaxSectorSurvivalGameState,Enemies);DOREPLIFETIME(APaxSectorSurvivalGameState,Projectiles);
    DOREPLIFETIME(APaxSectorSurvivalGameState,Loot);DOREPLIFETIME(APaxSectorSurvivalGameState,Events);
    DOREPLIFETIME(APaxSectorSurvivalGameState,Shop);
}
