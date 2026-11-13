#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "PaxGalaxyMapActor.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UMaterialInterface;
class USceneComponent;
class USplineMeshComponent;
class UPaxOrbitCameraComponent;
class UPaxSelectionComponent;
class APaxSystemDetailActor;

/**
 * Galaxiekarte: Stern-Instanzen aus den PaxSim-Positionen (Task 2, M3).
 * Skala: 1 normalisierte Sim-Einheit = 50000 UE-cm (50 m).
 */
UCLASS()
class PAXGAME_API APaxGalaxyMapActor : public AActor
{
	GENERATED_BODY()

public:
	APaxGalaxyMapActor();

	/**
	 * Baut (idempotent) die Sterne aus FGalaxyGenerator::Generate(Seed, SystemCount)
	 * als Instanzen auf dem Stern-Mesh (Skalierung 0.5, Radius ~50 cm).
	 */
	void BuildGalaxy(int32 Seed, int32 SystemCount);

	/** Weltpositionen der Sterne (cm), parallel zu den System-Ids. */
	const TArray<FVector>& GetStarPositions() const { return StarPositions; }

	/** Sim-System-Ids der Sterne, parallel zu den Positionen. */
	const TArray<int32>& GetStarSystemIds() const { return StarSystemIds; }

	/** Instanz-Komponente der Sterne. */
	UInstancedStaticMeshComponent* GetStarsComponent() const { return StarsComponent; }

	/** Weltposition des Sterns mit dieser Sim-Id, oder FVector::ZeroVector falls unbekannt. */
	FVector FindStarPositionById(int32 SystemId) const;

	/**
	 * Baut (idempotent) die Sprungrouten aus FGalaxyGenerator::GenerateRoutes(GalaxySeed)
	 * auf: eine USplineMeshComponent pro Kante (Cylinder-Mesh, Forward-Axis X,
	 * Start/End an den Sternpositionen, Emissive-Instanz in kühlem Blau).
	 */
	void BuildRoutes();

	/** Entfernt alle Routen-Spline-Meshes. */
	void ClearRoutes();

	/** Spline-Meshes der Routen, eine Komponente pro Kante. */
	const TArray<TObjectPtr<USplineMeshComponent>>& GetRouteSplineMeshes() const { return RouteSplineMeshes; }

	/**
	 * Setzt die Orbit-Kamera, die die Planeten-Detailstufe steuert (Task 7).
	 */
	void SetOrbitCamera(UPaxOrbitCameraComponent* InCamera);

	/**
	 * Setzt die Auswahlkomponente, die die Detailstufe ueber Tick steuert (Task 7).
	 */
	void SetSelection(UPaxSelectionComponent* InSelection);

	/**
	 * Aktueller Planeten-Detail-Actor (null, wenn keine Detailstufe aktiv).
	 */
	APaxSystemDetailActor* GetSystemDetail() const;

	/**
	 * Koellt die Planeten-Detailstufe anhand des Abstands zur ausgewaehlten Sonne
	 * (nah < PlanetZoomThreshold -> Detail aktiv).
	 */
	void UpdateSystemDetail(int32 SelectedSystemId, float CameraDistanceToSelectedStar);

	/** Skala: 1 normale Sim-Einheit = 50000 UE-cm. */
	static constexpr float MapScale = 50000.0f;

protected:
	virtual void BeginPlay() override;

	virtual void Tick(float DeltaSeconds) override;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> MapRoot;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UInstancedStaticMeshComponent> StarsComponent;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> StarMaterial;

	/** MID der Sterne (Emissive-Farbe, von BuildGalaxy gesetzt). */
	UPROPERTY()
	TObjectPtr<UMaterialInstanceDynamic> StarMID;

	/** Emissive-Instanz der Sprungrouten (kuehles Blau, BuildRoutes). */
	UPROPERTY()
	TObjectPtr<UMaterialInterface> RouteMaterial;

	UPROPERTY()
	TArray<TObjectPtr<USplineMeshComponent>> RouteSplineMeshes;

	UPROPERTY()
	TArray<FVector> StarPositions;

	UPROPERTY()
	TArray<int32> StarSystemIds;

	UPROPERTY()
	int32 GalaxySeed = 42;

	/** Idempotenz: verhindert Doppelbau (BuildGalaxy/BeginPlay). */
	bool bBuilt = false;

	/** Orbit-Kamera, die die Planeten-Detailstufe ueber Tick steuert (Task 7). */
	UPROPERTY()
	TObjectPtr<UPaxOrbitCameraComponent> OrbitCamera;

	/** Auswahlkomponente, die die Detailstufe ueber Tick steuert (Task 7). */
	UPROPERTY()
	TObjectPtr<UPaxSelectionComponent> Selection;

	/** Aktueller Planeten-Detail-Actor (Task 7). */
	UPROPERTY()
	TObjectPtr<APaxSystemDetailActor> SystemDetail;

	/** Planeten-Detailstufe aktiv, wenn die Kamera nahe genug an den Stern ran (Task 7). */
	static constexpr float PlanetZoomThreshold = 6000.0f;
};
