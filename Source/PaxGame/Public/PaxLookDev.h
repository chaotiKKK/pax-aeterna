#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "PaxLookDev.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMeshComponent;

/**
 * Task 1–2 (M7): LookDev-Buehne – Art-Direction-Labor ohne gemalte Maps.
 * Modi: 1 = Galaxiekarte (Stern, Planeten, Schiffe), 2 = Gefecht (zwei Flotten),
 * 3 = HUD (nur Kamera/Rahmen). Wird zur Laufzeit aus Code gebaut.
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

	FVector GetCameraLocation() const { return CameraLocation; }
	FRotator GetCameraRotation() const { return CameraRotation; }

protected:
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Star;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UStaticMeshComponent> Corona;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UInstancedStaticMeshComponent> Planets;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UInstancedStaticMeshComponent> Ships;

	int32 StageMode = 0;
	int32 StarCount = 0;
	int32 PlanetCount = 0;
	int32 ShipCount = 0;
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
};