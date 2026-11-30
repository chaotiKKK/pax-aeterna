#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PaxFleetGlyphsActor.generated.h"

class UPaxCampaignSubsystem;
class APaxGalaxyMapActor;
class UPrimitiveComponent;
class UStaticMesh;
class UStaticMeshComponent;
class UTextRenderComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;

struct FPaxFleetGlyphRecord
{
    int32 EmpireId=0,Number=0,SystemId=0,DestinationSystemId=0,TotalAlive=0;
    TArray<int32> ShipIds;
};

/** Strategic badges for actual fleet/location cohorts; detail ships remain authoritative. */
UCLASS()
class PAXGAME_API APaxFleetGlyphsActor : public AActor
{
    GENERATED_BODY()
public:
    APaxFleetGlyphsActor();
    void BindCampaign(UPaxCampaignSubsystem* InCampaign,APaxGalaxyMapActor* InMap);
    void SetOverviewVisible(bool bVisible);
    /** Optional expanded-system cohorts; disabled unless explicitly requested. */
    void SetSystemVisible(bool bVisible);
    void SetSelectedShips(const TArray<int32>& ShipIds);
    void RefreshState();
    bool ResolveFleetHit(const UPrimitiveComponent* Component,int32& OutFleetNumber,TArray<int32>& OutOwnShipIds) const;
    bool ResolveFleetTarget(const UPrimitiveComponent* Component,int32& OutRepresentativeShipId) const;
    bool GetGlyphWorldLocation(int32 EmpireId,int32 Number,int32 SystemId,FVector& OutWorld) const;
    bool GetGlyphWorldLocationForShip(int32 ShipId,FVector& OutWorld) const;
    int32 GetGlyphCount() const;
protected:
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> GlyphRoot;
    UPROPERTY() TObjectPtr<UPaxCampaignSubsystem> Campaign;
    UPROPERTY() TObjectPtr<APaxGalaxyMapActor> Map;
    bool bOverviewRequested=true;
    bool bSystemRequested=false;
private:
    void HandleCampaignReplaced();
    void UpdatePresentation();
    void EnsurePool(int32 Count);
    bool CanShowOverview() const;
    bool CanShowSystem() const;
    bool CanShowAny() const;
    bool CohortContainsLiveShip(const FPaxFleetGlyphRecord& Record,int32 ShipId) const;
    UPROPERTY() TObjectPtr<UStaticMesh> BadgeMesh;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> BadgeFill;
    UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> SelectedFill;
    UPROPERTY() TArray<TObjectPtr<UStaticMeshComponent>> Markers;
    UPROPERTY() TArray<TObjectPtr<UTextRenderComponent>> Labels;
    UPROPERTY() TMap<int32,TObjectPtr<UInstancedStaticMeshComponent>> Edges;
    TMap<int32,TArray<FTransform>> EdgePoses;
    TMap<TWeakObjectPtr<UPrimitiveComponent>,int32> HitLookup;
    TMap<int32,int32> ShipIndices;
    TSet<int32> SelectedShips;
    TArray<FPaxFleetGlyphRecord> Records;
    uint64 LastSignature=0;
    uint64 LastProjectionRevision=MAX_uint64;
    double LastSeconds=-1.;
    FTransform LastCameraTransform,LastMapTransform;
    float LastFov=0;
    int32 LastViewWidth=0;
    int32 LastFocusedSystemId=0;
    bool bLastSystemPresentation=false;
    bool bPresentationDirty=true,bLastVisible=false;
};
