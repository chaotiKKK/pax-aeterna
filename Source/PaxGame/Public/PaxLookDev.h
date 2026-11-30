#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "PaxLookDev.generated.h"

class UDirectionalLightComponent;
class UMaterialInterface;
class UStaticMesh;
class UStaticMeshComponent;

/**
 * Task 1–2 (M7): LookDev-Buehne – Art-Direction-Labor ohne gemalte Maps.
 * Modi: 1 = Galaxiekarte (Stern, Planeten, Schiffe), 2 = Gefecht (zwei Flotten),
 * 3 = HUD/Detail (eine Welt, ein Schiff). Wird zur Laufzeit aus Code gebaut.
 *
 * Meshes kommen aus /Game/Pax (Blender-Import); fehlen sie, wird die
 * Engine-Kugel genutzt. Materialien kommen aus den Master-Materialien mit
 * Emissive-Fallback (Task 3).
 */
UCLASS()
class PAXGAME_API APaxLookDevActor : public AActor
{
	GENERATED_BODY()

public:
	APaxLookDevActor();

	/** Baut die Buehne in der Welt und liefert den Actor (Modus 1/2/3). */
	static APaxLookDevActor* BuildStage(UWorld* World, int32 Mode);

	/** Baut die Buehne auf dem aktuellen Actor (idempotent). */
	void RebuildStage();

	int32 GetStarCount() const { return StarCount; }
	int32 GetPlanetCount() const { return PlanetCount; }
	int32 GetShipCount() const { return ShipCount; }
	int32 GetMode() const { return StageMode; }

	/** Anzahl der Meshes, die aus /Game/Pax geladen wurden (0 = Fallback). */
	int32 GetImportedMeshCount() const { return ImportedMeshCount; }

	FVector GetCameraLocation() const { return CameraLocation; }
	FRotator GetCameraRotation() const { return CameraRotation; }

protected:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> StageRoot;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Star;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Corona;

	/** Shared world key light; the stage does not create a parallel light rig. */
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UDirectionalLightComponent> KeyLight;

	/** Shared shadowless fill light. */
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UDirectionalLightComponent> FillLight;

	/** Shared shadowless rim light for readable silhouettes. */
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UDirectionalLightComponent> RimLight;

	/** Planeten (je Welttyp ein Mesh, sonst Kugel). */
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> PlanetMeshes;

	/** Schiffe (Hero-Meshes aus Blender, sonst Kugel). */
	UPROPERTY()
	TArray<TObjectPtr<UStaticMeshComponent>> ShipMeshes;

	int32 StageMode = 0;
	int32 StarCount = 0;
	int32 PlanetCount = 0;
	int32 ShipCount = 0;
	int32 ImportedMeshCount = 0;
	bool bBuilt = false;

	FVector CameraLocation = FVector::ZeroVector;
	FRotator CameraRotation = FRotator::ZeroRotator;

	/** Baut Stern + Korona. */
	void BuildStar();
	/** Baut Planeten (3 Welttypen) auf Orbits. */
	void BuildPlanets();
	/** Baut zwei Fraktions-Schlachtschiffe. */
	void BuildShips();
	/** Setzt Kamera auf einen 3/4-Blick auf die Buehne. */
	void UpdateCamera();

	/** Erzeugt eine Mesh-Komponente mit Material; liefert sie zurueck. */
	UStaticMeshComponent* AddMesh(const FString& Name, UStaticMesh* Mesh, const FVector& Location,
		float Scale, UMaterialInterface* Material, const FRotator& Rotation = FRotator::ZeroRotator);

	/** Raeumt Planeten/Schiffe auf (Rebuild). */
	void ClearStageMeshes();
};
