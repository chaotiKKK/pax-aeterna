#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PaxRigidDebrisPool.h"
#include "PaxTitleSceneActor.generated.h"

class UCameraComponent;
class UStaticMeshComponent;
class UInstancedStaticMeshComponent;
class UDirectionalLightComponent;
class UMaterialInstanceDynamic;
class UNiagaraComponent;

/** One full-viewport front-end camera; no second SceneCapture or campaign clock. */
UCLASS(NotPlaceable,Transient)
class PAXGAME_API APaxTitleSceneActor : public AActor
{
    GENERATED_BODY()
public:
    enum class EAmbientPhase : uint8
    {
        Quiet, RaiderApproach, Defense, RaiderRetreat
    };
    enum class ETrafficPhase : uint8
    {
        Hidden, WarpIn, Approach, Docked, Undock, Depart, WarpOut
    };

    // Visible planetary rotation and a slightly faster cloud drift (degrees per
    // presentation second). The title must read as a living orbit, not a still.
    static constexpr double PlanetSpinDegreesPerSecond = 1.15;
    static constexpr double CloudSpinDegreesPerSecond = 1.55;
    static constexpr int32 TrafficCount = 2;
    static constexpr int32 BeaconCount = 12;

    APaxTitleSceneActor();
    virtual void BeginPlay() override;
    virtual void Tick(float DeltaTime) override;
    virtual void CalcCamera(float DeltaTime, FMinimalViewInfo& OutResult) override;
    void SetPresentationActive(bool bActive,bool bReducedMotion=false);
    bool HasOrbitalScene() const;
    bool IsPresentationActive() const { return bPresentationActive; }
    double GetPresentationSeconds() const { return PresentationSeconds; }
    UCameraComponent* GetPresentationCamera() const { return Camera; }
    UStaticMeshComponent* GetPlanet() const { return Planet; }
    UStaticMeshComponent* GetClouds() const { return Clouds; }
    UStaticMeshComponent* GetAtmosphere() const { return Atmosphere; }
    UStaticMeshComponent* GetStation() const { return Station; }
    UStaticMeshComponent* GetRaider() const { return Raider; }
    UStaticMeshComponent* GetDefensePulse() const { return DefensePulse; }
    EAmbientPhase GetAmbientPhase() const { return AmbientPhase; }

    // Front-end station beacons and docking traffic (read-only for presentation tests).
    int32 GetBeaconCount() const { return BeaconMeshes.Num(); }
    UStaticMeshComponent* GetBeacon(int32 Index) const { return BeaconMeshes.IsValidIndex(Index) ? BeaconMeshes[Index].Get() : nullptr; }
    float GetBeaconPulse(int32 Index) const { return BeaconPulses.IsValidIndex(Index) ? BeaconPulses[Index] : 0.f; }
    int32 GetTrafficCount() const { return TrafficHullMeshes.Num(); }
    UStaticMeshComponent* GetTrafficHull(int32 Index) const { return TrafficHullMeshes.IsValidIndex(Index) ? TrafficHullMeshes[Index].Get() : nullptr; }
    UStaticMeshComponent* GetTrafficTrail(int32 Index) const { return TrafficTrailMeshes.IsValidIndex(Index) ? TrafficTrailMeshes[Index].Get() : nullptr; }
    UStaticMeshComponent* GetTrafficFlash(int32 Index) const { return TrafficFlashMeshes.IsValidIndex(Index) ? TrafficFlashMeshes[Index].Get() : nullptr; }
    ETrafficPhase GetTrafficPhase(int32 Index) const;
    float GetTrafficBayActivity(int32 Index) const;
    double GetTrafficLocalTime(int32 Index) const;
private:
    friend class FPaxStationMountedTitleCameraTest;
    struct FBeaconState
    {
        float Radius = 2.f;
        float Phase = 0.f;
        float Speed = 1.f;
        float BaseIntensity = 7.f;
        bool bBay = false;
        int32 BayIndex = -1;
    };
    struct FTrafficState
    {
        double Cycle = 30.;
        double PhaseShift = 0.;
        double WarpInEnd = 1.1;
        double ApproachEnd = 7.0;
        double DockedEnd = 15.4;
        double UndockEnd = 16.6;
        double DepartEnd = 22.0;
        double WarpOutEnd = 23.0;
        double ShipRadius = 34.;
        FVector WarpInPoint = FVector::ZeroVector;
        FVector ApproachStart = FVector::ZeroVector;
        FVector DockPoint = FVector::ZeroVector;
        FVector UndockStart = FVector::ZeroVector;
        FVector DepartEndPoint = FVector::ZeroVector;
        FVector WarpOutPoint = FVector::ZeroVector;
        FVector ApproachBow = FVector::ZeroVector;
        FVector DepartBow = FVector::ZeroVector;
        FVector DockFacing = FVector::ForwardVector;
        double BankPhase = 0.;
    };

    void BuildScene();
    void UpdateScene();
    void UpdateFraming(double AspectRatio);
    void UpdateAmbientScene();
    void UpdateBeacons(double Seconds);
    void UpdateTrafficScene(double Seconds);
    void EvaluateTraffic(int32 Index, double Seconds, ETrafficPhase& OutPhase, double& OutProgress,
        FVector& OutPosition, FVector& OutDirection, double& OutStretch, double& OutHullLength) const;
    void InitializeBeacons();
    void InitializeTraffic();
    void ClearTrafficVisuals();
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
    UPROPERTY() TObjectPtr<UStaticMeshComponent> DefenseCruiser;
    UPROPERTY() TObjectPtr<UStaticMeshComponent> SecondDefenseCruiser;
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
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> BeaconMeshes;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> BeaconMaterials;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> TrafficHullMeshes;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> TrafficTrailMeshes;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> TrafficFlashMeshes;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> TrafficTrailMaterials;
    UPROPERTY() TArray<TObjectPtr<UMaterialInstanceDynamic>> TrafficFlashMaterials;
    TArray<FBeaconState> BeaconStates;
    TArray<float> BeaconPulses;
    TArray<FTrafficState> TrafficStates;
    bool bBuilt=false;
    bool bPresentationActive=false;
    bool bReduceMotion=false;
    bool bTrafficAudioPrimed=false;
    int64 LastWarpInCycle[TrafficCount] = {0, 0};
    int64 LastWarpOutCycle[TrafficCount] = {0, 0};
    double PresentationSeconds=0.;
    double LastRaidUpdateSeconds=0.;
    double FramedAspectRatio=0.;
    FPaxRigidDebrisPool RaidDebris;
    EAmbientPhase AmbientPhase=EAmbientPhase::Quiet;
};
