#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "PaxGalaxyMapActor.generated.h"

class UInstancedStaticMeshComponent;
class UMaterialInterface;
class USceneComponent;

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

	/** Skala: 1 normalisierte Sim-Einheit = 50000 UE-cm. */
	static constexpr float MapScale = 50000.0f;

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> MapRoot;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UInstancedStaticMeshComponent> StarsComponent;

	UPROPERTY()
	TObjectPtr<UMaterialInterface> StarMaterial;

	UPROPERTY()
	TArray<FVector> StarPositions;

	UPROPERTY()
	TArray<int32> StarSystemIds;

	UPROPERTY()
	int32 GalaxySeed = 42;

	/** Idempotenz: verhindert Doppelbau (BuildGalaxy/BeginPlay). */
	bool bBuilt = false;
};
