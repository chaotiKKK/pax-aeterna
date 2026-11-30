#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PaxRigidDebrisPool.h"
#include "PaxTitleSceneActor.generated.h"

class UCameraComponent;
class UStaticMeshComponent;
class UInstancedStaticMeshComponent;
class UDirectionalLightComponent;
class UNiagaraComponent;

/** One full-viewport front-end camera; no second SceneCapture or campaign clock. */
UCLASS(NotPlaceable,Transient)
class PAXGAME_API APaxTitleSceneActor : public AActor
{
    GENERATED_BODY()
public:
    enum class EAmbientPhase : uint8
    {
        Quiet, TransportApproach, TransportDocked, TransportDeparture, RaiderApproach, Defense, RaiderRetreat
    };

    APaxTitleSceneActor();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaTime) override;
    virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;
    void SetPresentationActive(bool bActive,bool bReducedMotion=false);
    bool IsPresentationActive() const { return bPresentationActive; }
    double GetPresentationSeconds() const { return PresentationSeconds; }
    UCameraComponent* GetPresentationCamera() const { return Camera; }
    UStaticMeshComponent* GetPlanet() const { return Planet; }
    UStaticMeshComponent* GetClouds() const { return Clouds; }
    UStaticMeshComponent* GetAtmosphere() const { return Atmosphere; }
    UStaticMeshComponent* GetStation() const { return Station; }
    UStaticMeshComponent* GetTransport() const { return Transport; }
    UStaticMeshComponent* GetRaider() const { return Raider; }
    UStaticMeshComponent* GetDefensePulse() const { return DefensePulse; }
    EAmbientPhase GetAmbientPhase() const { return AmbientPhase; }
    EAmbientPhase GetTrafficPhase() const { return TrafficPhase; }
private:
    friend class FPaxStationMountedTitleCameraTest;
    void BuildScene();
    void UpdateScene();
    void UpdateFraming(double AspectRatio);
    void UpdateAmbientScene();
    void UpdateCameraImpact(double RaidSeconds);
    void AnimateDockedCargo(double CycleSeconds);
    void InitializeRaidVisuals();
    void AnimateRaid(double CycleSeconds, double PreviousCycleSeconds);
    void ClearRaidVisuals();
    UPROPERTY() TObjectPtr<USceneComponent> Stage;
    UPROPERTY() TObjectPtr<USceneComponent> StationFrame;
    UPROPERTY() TObjectPtr<UCameraComponent> Camera;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Planet;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Clouds;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Atmosphere;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Station;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> DefenseTurret;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> SecondDefenseTurret;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Transport;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> Raider;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> WingRaider;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> RaiderExhaust;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> WingExhaust;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> DefensePulse;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> SecondDefensePulse;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> RaiderPulse;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> DefensePulseCore;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> SecondDefensePulseCore;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> RaiderPulseCore;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> DefenseMuzzle;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> SecondDefenseMuzzle;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> RaiderMuzzle;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> ImpactCore;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> ImpactRing;
    UPROPERTY() TObjectPtr<UNiagaraComponent> RuptureBurst;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> Stars;
    UPROPERTY() TObjectPtr<UDirectionalLightComponent> KeyLight;
    UPROPERTY() TObjectPtr<UDirectionalLightComponent> FillLight;
    bool bBuilt=false;
    bool bPresentationActive=false;
    bool bReduceMotion=false;
    double PresentationSeconds=0.;
    double LastRaidUpdateSeconds=0.;
    double FramedAspectRatio=0.;
    FVector CameraBaseRelativeLocation=FVector::ZeroVector;
    FRotator CameraBaseRelativeRotation=FRotator::ZeroRotator;
    TOptional<FTransform> CargoDockPose;
    FPaxRigidDebrisPool RaidDebris;
    EAmbientPhase AmbientPhase=EAmbientPhase::Quiet;
    EAmbientPhase TrafficPhase=EAmbientPhase::Quiet;
};
