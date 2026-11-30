#pragma once
#include "CoreMinimal.h"
#include "GameFramework/Pawn.h"
#include "PaxSectorSurvivalPawn.generated.h"
class UCameraComponent;
class USkeletalMeshComponent;
class UStaticMeshComponent;
class UAnimationAsset;
class UPaxShipVisualComponent;
class UInstancedStaticMeshComponent;
struct FPaxSurvivalNetPlayer;

/** Local movement prediction changes presentation only; GameState remains authority. */
UCLASS()
class PAXGAME_API APaxSectorSurvivalPawn : public APawn
{
    GENERATED_BODY()
public:
    APaxSectorSurvivalPawn();
    virtual void Tick(float DeltaSeconds) override;
    virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& Out) const override;
    void AssignPlayer(int32 Id);
    int32 GetSurvivalPlayerId() const { return SurvivalPlayerId; }
    void AddHeavyImpact(float Strength);
    void AddHitStop(int32 Frames);
    UCameraComponent* GetSurvivalCamera() const { return Camera; }
    bool GetWeaponMuzzle(int32 WeaponId,FTransform& OutWorld) const;
private:
    UPROPERTY() TObjectPtr<UPaxShipVisualComponent> ShipVisual;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> IdentityRing;
    UPROPERTY() TObjectPtr<USkeletalMeshComponent> Body;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> StaticBody;
    UPROPERTY() TObjectPtr<UCameraComponent> Camera;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> WeaponMeshes;
    UPROPERTY() TObjectPtr<UAnimationAsset> IdleAnimation;
    UPROPERTY() TObjectPtr<UAnimationAsset> MoveAnimation;
    UPROPERTY(Replicated) int32 SurvivalPlayerId=0;
    int32 LoadedArchetype=0,HitStopFrames=0;
    TArray<int32> LoadedWeaponIds;
    TArray<int32> CanonicalWeaponIds;
    bool bUsingCanonical=false;
    bool bMoving=false;
    float ShakeSeconds=0.f,ShakeStrength=0.f;
    // Captured once from the authored render settings. Each live update composes
    // the low-hull warning from this fixed base.
    float AuthoredVignette=0.f;
    float DangerSeconds=0.f;
    uint64 LastSnapshotTick=0;
    uint32 PresentedRunGeneration=0;
    FVector AuthoritativePosition=FVector::ZeroVector,Correction=FVector::ZeroVector;
    FVector SharedCameraCenter=FVector::ZeroVector;
    float SharedCameraWidth=8000.f;
    bool bHasSharedCameraFrame=false;
    void LoadPresentation(const FPaxSurvivalNetPlayer& Player);
};
