#pragma once
#include "CoreMinimal.h"
#include "GameFramework/GameStateBase.h"
#include "PaxSectorSurvivalTypes.h"
#include "PaxSectorSurvivalGameState.generated.h"
class FPaxSectorSurvival;
DECLARE_MULTICAST_DELEGATE(FPaxSurvivalSnapshotChanged);

/** All entity arrays are server-owned replicated state; clients only present them. */
UCLASS()
class PAXGAME_API APaxSectorSurvivalGameState : public AGameStateBase
{
    GENERATED_BODY()
public:
    APaxSectorSurvivalGameState();
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    void Publish(const FPaxSectorSurvival& Simulation,const TArray<uint32>& InputSequences);
    const FPaxSurvivalNetPlayer* FindPlayer(int32 Id) const;
    FPaxSurvivalSnapshotChanged OnSnapshotChanged;
    UPROPERTY(ReplicatedUsing=OnRep_State) bool bLobby=true;
    UPROPERTY(Transient) bool bLocalCoop=false;
    UPROPERTY(ReplicatedUsing=OnRep_State) uint32 RunGeneration=0;
    UPROPERTY(ReplicatedUsing=OnRep_State) int32 SimulationRulesVersion=0;
    UPROPERTY(ReplicatedUsing=OnRep_State) EPaxSurvivalNetPhase Phase=EPaxSurvivalNetPhase::Inactive;
    UPROPERTY(ReplicatedUsing=OnRep_State) int32 Wave=0;
    UPROPERTY(ReplicatedUsing=OnRep_State) uint64 ServerTick=0;
    UPROPERTY(ReplicatedUsing=OnRep_State) int32 PhaseTicksRemaining=0;
    UPROPERTY(ReplicatedUsing=OnRep_State) int32 CompletedWaves=0;
    UPROPERTY(ReplicatedUsing=OnRep_State) bool bSoloPaused=false;
    UPROPERTY(ReplicatedUsing=OnRep_State) TArray<FPaxSurvivalNetPlayer> Players;
    UPROPERTY(ReplicatedUsing=OnRep_State) TArray<FPaxSurvivalNetEnemy> Enemies;
    UPROPERTY(ReplicatedUsing=OnRep_State) TArray<FPaxSurvivalNetSpawnTelegraph> SpawnTelegraphs;
    UPROPERTY(ReplicatedUsing=OnRep_State) TArray<FPaxSurvivalNetProjectile> Projectiles;
    UPROPERTY(ReplicatedUsing=OnRep_State) TArray<FPaxSurvivalNetLoot> Loot;
    UPROPERTY(ReplicatedUsing=OnRep_State) TArray<FPaxSurvivalNetEvent> Events;
    UPROPERTY(ReplicatedUsing=OnRep_State) TArray<FPaxSurvivalNetOffer> Shop;
private:
    UFUNCTION() void OnRep_State();
};
