#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "PaxSystemDetail.generated.h"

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

	/** Weltpositionen der Planeten (cm), Start bei Sternposition + Bahnradius. */
	const TArray<FVector>& GetPlanetPositions() const { return PlanetPositions; }

	/** Bahnradien der Planeten (cm). */
	const TArray<float>& GetPlanetOrbitRadii() const { return PlanetOrbitRadii; }

	/** Emissive-Material-Instanz des Planeten 0 (Welttyp-Farbe). */
	UMaterialInstanceDynamic* GetPlanetMaterial(int32 Index);

	/** Anzahl Planete. */
	static constexpr int32 PlanetCount = 3;

	/** Basis-Bahnradius (cm) pro Planet (Index + 1). */
	static constexpr float BaseOrbitRadius = 1500.0f;

protected:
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
};
