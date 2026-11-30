#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PaxSystemProjection.h"

#include "PaxSystemDetail.generated.h"

class UPaxCampaignSubsystem;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UPrimitiveComponent;

/**
 * Planeten-Detail (Task 7/M3, PaxGame): 3 Planeten auf Bahnen um den ausgewaehlten
 * Stern, mit prozeduraler Welttyp-Farbe (Terran/Lava/Eis, Index = SystemId % 3).
 * Erscheint beim Hineinzoomen (CameraDistance < PlanetZoomThreshold des Map-Akers).
 */
UCLASS()
class PAXGAME_API APaxSystemDetailActor : public AActor
{
	GENERATED_BODY()

public:
	APaxSystemDetailActor();

	/**
	 * Baut die Planeten (SystemId + Sternposition) und wendet die Welttyp-Farbe an.
	 */
	void BuildPlanets(int32 SystemId, const FVector& StarPosition);
	void BindCampaign(UPaxCampaignSubsystem* InCampaign);
	int32 GetPlanetIdForComponent(const UPrimitiveComponent* Component) const;
	bool GetPlanetPosition(int32 PlanetId, FVector& OutWorld) const;
    bool GetPlanetSurfaceFrame(int32 PlanetId,FTransform& OutFrame,double& OutRadius) const;
    void SetPlanetInspection(int32 PlanetId);
    bool IncludesPlanetInInspection(int32 PlanetId) const;
	void RefreshAnimation();
	/** Toggles only the planetary orbit-line pool for the world layer filter. */
	void SetOrbitLinesVisible(bool bVisible);
	double GetAnimationSeconds() const;

	/** Weltpositionen der Planeten (cm), Start bei Sternposition + Bahnradius. */
	const TArray<FVector>& GetPlanetPositions() const { return PlanetPositions; }

	/** Bahnradien der Planeten (cm). */
	const TArray<float>& GetPlanetOrbitRadii() const { return PlanetOrbitRadii; }

	/** Emissive-Material-Instanz des Planeten 0 (Welttyp-Farbe). */
	UMaterialInstanceDynamic* GetPlanetMaterial(int32 Index);
	UInstancedStaticMeshComponent* GetStellarSurface() const {return LocalPhotosphere;}
    bool GetHabitableZoneRenderRadii(FVector2D& OutRadii) const;
    /** True only while a separate imported ring component exists for this body. */
    bool HasImportedPlanetRings(int32 PlanetId) const;

	/** Anzahl Planete. */
	static constexpr int32 PlanetCount = 3;

	/** Basis-Bahnradius (cm) pro Planet (Index + 1). */
	static constexpr float BaseOrbitRadius = 1500.0f;

protected:
	virtual void Tick(float DeltaSeconds) override;
    virtual void EndPlay(const EEndPlayReason::Type Reason) override;
    void RefreshPlanetState();
    void BuildPhysicalScene(int32 SystemId);
    void RefreshPhysicalAnimation();
    void RefreshPlanetInspection();
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> Root;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UInstancedStaticMeshComponent> PlanetsComponent;

	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> PlanetMaterial;

	UPROPERTY()
	TArray<FVector> PlanetPositions;

	UPROPERTY()
	TArray<float> PlanetOrbitRadii;

	UPROPERTY()
	TArray<UMaterialInstanceDynamic*> PlanetMaterials;
	UPROPERTY()
	TArray<TObjectPtr<class UStaticMeshComponent>> SurfaceMeshes;
	UPROPERTY()
	TArray<TObjectPtr<class UStaticMeshComponent>> ShellMeshes;
    UPROPERTY()
    TMap<int32,TObjectPtr<class UStaticMeshComponent>> ImportedPlanetRings;
    UPROPERTY()
    TArray<TObjectPtr<UMaterialInstanceDynamic>> ImportedStellarMaterials;
	UPROPERTY()
	TObjectPtr<class UInstancedStaticMeshComponent> OrbitLines;
	UPROPERTY()
	TObjectPtr<UPaxCampaignSubsystem> Campaign;
	TArray<int32> SurfacePlanetIds;
	TArray<int32> SurfaceOrbitIndices;
	TArray<int32> ShellOrbitIndices;
	TArray<float> ShellSpinMultipliers;
	UPROPERTY() TObjectPtr<class UInstancedStaticMeshComponent> Corona;
	UPROPERTY() TArray<TObjectPtr<class UInstancedStaticMeshComponent>> AsteroidBelts;
	UPROPERTY() TObjectPtr<class UStaticMeshComponent> Station;
	UPROPERTY() TObjectPtr<class UPointLightComponent> StarLight;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> CoronaMaterial;
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> LocalPhotosphere;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> PhotosphereMaterial;
    UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> HabitableZone;
    TArray<int32> PhysicalPlanetIds;
    int32 InspectedPlanetId=0;
    TArray<FTransform> PhysicalOrbitTransforms,PhysicalZoneTransforms;
    FPaxSystemProjection PhysicalProjection;
    FVector2D HabitableZoneRadii=FVector2D::ZeroVector;
    FTransform LastPhysicalCameraTransform;
    bool bPhysicalPresentation=false,bPhysicalCameraValid=false;
    bool bOrbitLinesRequestedVisible=true;
    uint8 OriginalStarLightUnits=0;
    bool bOriginalStarInverseSquare=true;
    float LastPhysicalFov=0.f;
    int32 LastPhysicalViewportWidth=0;
    UPROPERTY() TObjectPtr<class UStaticMeshComponent> NebulaPlane;
	int32 CurrentSystemId = 0;
	double LastAnimationSeconds = -1.;
    uint64 PlanetStructureSignature=0;
};
