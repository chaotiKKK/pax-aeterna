#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PaxRigidDebrisPool.h"
#include "PaxSectorSurvivalVisuals.generated.h"
class UInstancedStaticMeshComponent;
class USkeletalMesh;
class USkeletalMeshComponent;
class UAnimSequence;
class APaxSectorSurvivalGameState;
class USoundBase;
class UNiagaraSystem;
class UStaticMeshComponent;

/** Persistent ISM pools: no per-enemy, projectile, loot or hit Actor spawning. */
UCLASS()
class PAXGAME_API APaxSectorSurvivalVisuals : public AActor
{
    GENERATED_BODY()
public:
    APaxSectorSurvivalVisuals();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaSeconds) override;
private:
    UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> EnemyPools;
    UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> EnemyHitPools;
    // Bounded skeletal pools on this one actor: animated enemies never add Actors.
    UPROPERTY() TArray<TObjectPtr<USkeletalMeshComponent>> EnemySkeletons;
    UPROPERTY() TArray<TObjectPtr<USkeletalMesh>> EnemySkeletonMeshes;
    UPROPERTY() TArray<TObjectPtr<UAnimSequence>> EnemyIdle;
    UPROPERTY() TArray<TObjectPtr<UAnimSequence>> EnemyMove;
    UPROPERTY() TArray<TObjectPtr<UAnimSequence>> EnemyAttack;
    UPROPERTY() TArray<TObjectPtr<UAnimSequence>> EnemyHit;
    UPROPERTY() TArray<TObjectPtr<UAnimSequence>> EnemyDeath;
    UPROPERTY() TObjectPtr<UNiagaraSystem> AmbientDust;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> SpawnWarnings;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> AttackWarnings;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> HostileRims;
    UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> ProjectilePools;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> LootPool;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> FlashPool;
    UPROPERTY() TArray<TObjectPtr<UInstancedStaticMeshComponent>> PropPools;
    UPROPERTY() TArray<TObjectPtr<USoundBase>> FireSounds;
    UPROPERTY() TArray<TObjectPtr<USoundBase>> HitSounds;
    UPROPERTY() TArray<TObjectPtr<UNiagaraSystem>> FireEffects;
    UPROPERTY() TArray<TObjectPtr<UNiagaraSystem>> HitEffects;
    UPROPERTY() TArray<TObjectPtr<UNiagaraSystem>> MuzzleDetailEffects;
    UPROPERTY() TArray<TObjectPtr<UNiagaraSystem>> ImpactDetailEffects;
    UPROPERTY() TArray<TObjectPtr<UNiagaraSystem>> DeathEffects;
    UPROPERTY() TArray<TObjectPtr<UNiagaraSystem>> TrailEffects;
    UPROPERTY() TObjectPtr<UNiagaraSystem> ShieldEffect;
    UPROPERTY() TObjectPtr<UNiagaraSystem> TracerEffect;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Floor;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> OutsideBackdrop;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> DeckLines;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> BoundaryLines;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> BeamPaths;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> ArcPaths;
    struct FWeaponPath
    {
        FVector Start,End;
        uint64 Seed=0;
        float Remaining=0.f;
        bool bArc=false,bFirstFrame=true;
    };
    struct FArcChain { uint64 Tick=0;FVector End=FVector::ZeroVector; };
    TArray<FWeaponPath> WeaponPaths;
    TArray<FTransform> BeamInstances,ArcInstances;
    TArray<FTransform> AttackWarningInstances;
    TMap<int32,FArcChain> ArcChains;
    TMap<int32,FVector> SmoothedEnemies,SmoothedProjectiles;
    FPaxRigidDebrisPool RigidDebris;
    TMap<int32,int32> PreviousEnemyDefinitions;
    int32 EnemyDebrisFactions[7] = {};
    TMap<int32,float> EnemyHitSeconds;
    TMap<int32,float> EnemyAttackSeconds;
    TMap<int32,int32> EnemySkeletonSlots;
    TArray<uint8> EnemyAnimStates;
    TSet<int32> SkeletalTypesLogged;
    struct FEnemyDeathPose { int32 Slot=INDEX_NONE;float Remaining=0.f; };
    TArray<FEnemyDeathPose> EnemyDeathPoses;
    TMap<int32,float> EnemyFacing;
    uint64 LastEventSequence=0;
    uint32 PresentedRunGeneration=0;
    int32 HitStopFrames=0;
    float FlashSeconds=0.f;
    int32 TrailBudget=0;
    double NextHitStopSeconds=0.;
    double PresentedBoundaryWidth=12.;
    static constexpr int32 SkinnedEnemySlots=10;
    USkeletalMeshComponent* AcquireEnemySkeleton(int32 Type,int32 EnemyId);
    void ReleaseEnemySkeleton(int32 Slot,bool bDeath);
    void LoadAssets();
    void UpdateBoundaryPresentation();
    void PresentEvents(const APaxSectorSurvivalGameState& State);
    void UpdateSpawnWarnings(const APaxSectorSurvivalGameState& State);
    void UpdateAttackWarnings(const APaxSectorSurvivalGameState& State);
    void AddWeaponPath(FVector Start,FVector End,bool bArc,uint64 Seed,float Duration=0.f);
    void UpdateWeaponPaths(float DeltaSeconds,const APaxSectorSurvivalGameState& State);
};
