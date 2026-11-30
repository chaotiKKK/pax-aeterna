#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "FPaxResearchCatalog.h"
#include "PaxBuildingVisualsActor.generated.h"

class UPaxCampaignSubsystem;
class APaxSystemDetailActor;
class UInstancedStaticMeshComponent;
class UStaticMesh;
struct FPaxBuildingRenderRecord
{
    int32 PlanetId=0,DefinitionId=0,Ordinal=0,OwnerEmpireId=0,InstanceIndex=INDEX_NONE;
    EPaxResearchBuildingScope Scope=EPaxResearchBuildingScope::Planet;
    uint64 BatchKey=0;
    float MeshScale=1.f;
};

/** Projects completed campaign construction; absent assets never become substitute buildings. */
UCLASS()
class PAXGAME_API APaxBuildingVisualsActor : public AActor
{
    GENERATED_BODY()
public:
    APaxBuildingVisualsActor();
    void BindCampaign(UPaxCampaignSubsystem* InCampaign,APaxSystemDetailActor* InDetail,int32 InSystemId);
    void RefreshState();
    void RefreshAnimation();
    static FString BuildingMeshPath(int32 DefinitionId);
    static FString OptionalBuildingMeshPath(int32 DefinitionId);
    int32 GetPlannedCount(EPaxResearchBuildingScope Scope) const;
    int32 GetRenderedCount(EPaxResearchBuildingScope Scope) const;
    bool GetBuildingWorldTransform(int32 PlanetId,int32 DefinitionId,int32 Ordinal,FTransform& Out) const;
    uint64 GetStructureRevision() const {return StructureRevision;}
#if WITH_DEV_AUTOMATION_TESTS
    void UseStockBuildingMeshesForTesting() {bUseStockMeshesForTesting=true;}
#endif
protected:
    virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> BuildingRoot;
    UPROPERTY() TObjectPtr<UPaxCampaignSubsystem> Campaign;
    UPROPERTY() TObjectPtr<APaxSystemDetailActor> Detail;
    int32 SystemId=0;
    uint64 StructureRevision=0;
private:
    void HandleCampaignReplaced();
    void ClearInstances();
    UStaticMesh* ResolveMesh(int32 DefinitionId);
    UInstancedStaticMeshComponent* FindOrCreateBatch(int32 DefinitionId,int32 EmpireId);
    UPROPERTY() TMap<uint64,TObjectPtr<UInstancedStaticMeshComponent>> Batches;
    UPROPERTY() TMap<int32,TObjectPtr<UStaticMesh>> MeshCache;
#if WITH_DEV_AUTOMATION_TESTS
    bool bUseStockMeshesForTesting=false;
#endif
    TArray<FPaxBuildingRenderRecord> Records;
    TMap<uint64,TArray<FTransform>> Transforms;
    TSet<int32> MissingAssets;
    int32 PlannedCounts[3]={0,0,0};
    uint64 LastSignature=0;
    double LastSeconds=-1.;
    FTransform LastDetailTransform;
};
