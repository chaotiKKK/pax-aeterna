#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "FPaxPhysicalWorld.h"
#include "PaxHoloTableActor.generated.h"

class UPaxCampaignSubsystem;
class APaxGalaxyMapActor;
class APaxCampaignVisualsActor;
class UPaxOrbitCameraComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UStaticMesh;

/** Local, bounded holographic guides; simulation and completed buildings remain authoritative. */
UCLASS()
class PAXGAME_API APaxHoloTableActor : public AActor
{
    GENERATED_BODY()
public:
    APaxHoloTableActor();
    void BindCampaign(UPaxCampaignSubsystem* InCampaign, APaxGalaxyMapActor* InMap,
        APaxCampaignVisualsActor* InVisuals, UPaxOrbitCameraComponent* InOrbit);
    void RefreshPresentation();
    void SetLayers(bool bOrbits, bool bResources, bool bSensors, bool bVectors);
    int32 GetGridLineCount() const;
    int32 GetPlanetPinCount() const { return IsHidden()?0:PlanetPinCount; }
    int32 GetShipPinCount() const { return IsHidden()?0:ShipPinCount; }
    int32 GetGasRingCount() const { return IsHidden()?0:GasRingCount; }
    int32 GetAsteroidCount() const;
    int32 GetSubOrbitCount() const { return IsHidden()||!bShowOrbits?0:SubOrbitCount; }
    int32 GetCityLightCount() const;
    bool GetPlanetPinFoot(int32 PlanetId, FVector& OutWorld) const;
    bool GetAsteroidAnchor(FVector& OutWorld) const;
    uint64 GetStructureRevision() const { return StructureRevision; }
    uint64 GetStaticGuideRevision() const { return StaticGuideRevision; }
    int32 GetBodySymbolCount() const;
    int32 GetShipSymbolCount() const;
    // Below the expanded photosphere's 950cm radius, leaving a visible gravity pin.
    static constexpr float GridElevation = -1250.f;
    static constexpr int32 AsteroidCapacity = 72;
protected:
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> TableRoot;
    UPROPERTY() TObjectPtr<UPaxCampaignSubsystem> Campaign;
    UPROPERTY() TObjectPtr<APaxGalaxyMapActor> Map;
    UPROPERTY() TObjectPtr<APaxCampaignVisualsActor> Visuals;
    UPROPERTY() TObjectPtr<UPaxOrbitCameraComponent> Orbit;
    UPROPERTY() TMap<FName,TObjectPtr<UInstancedStaticMeshComponent>> Batches;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> DroneMaterial;
private:
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> AsteroidFallbackMaterial;
    void ConfigureResources();
    void SetBeltAsteroidMesh(UStaticMesh* MeshyMesh);
    void ClearPresentation();
    void ApplyLayerVisibility();
    void HandleCampaignChanged();
    void HandleCampaignReplaced();
    void Publish(FName Name,const TArray<FTransform>& Transforms);
    void RefreshPhysicalPresentation();
    TMap<int32,FVector> PinFeet;
    TMap<FName,TArray<FTransform>> WorkingTransforms;
    TArray<FPaxPhysicalOrbit> AsteroidOrbits;
    FVector AsteroidAnchor=FVector::ZeroVector;
    bool bHasAsteroidAnchor=false,bResourcesReady=false,bStateDirty=true;
    bool bShowOrbits=true,bShowResources=true,bShowSensors=false,bShowVectors=true;
    int32 CurrentSystemId=0,PlanetPinCount=0,ShipPinCount=0,GasRingCount=0,SubOrbitCount=0;
    uint64 StructureRevision=0;
    uint64 StaticGuideRevision=0;
    double LastSeconds=-1.;
    FTransform LastMapTransform;
    FTransform LastPhysicalView;
    uint64 LastProjectionRevision=MAX_uint64;
    float LastPhysicalFov=0.f;
    int32 LastPhysicalViewportWidth=0;
};
