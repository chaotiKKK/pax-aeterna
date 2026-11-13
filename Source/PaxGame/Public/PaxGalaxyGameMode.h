#pragma once

#include "CoreMinimal.h"
#include "GameFramework/GameModeBase.h"

#include "PaxGalaxyGameMode.generated.h"

class APaxGalaxyMapActor;
class APaxGalaxyCameraRig;
class UPaxSelectionComponent;

/**
 * Galaxie-GameMode (Task 9, M3): spielbarer Einstieg.
 * StartPlay spawnt Galaxiekarte (Sterne + Routen), Orbit-Kamera-Rig und Auswahl und
 * setzt das Kamera-Rig als View-Target des PlayerControllers. Der Pawn entfaellt,
 * die Kamera kommt vollstaendig aus dem Rig.
 */
UCLASS()
class PAXGAME_API APaxGalaxyGameMode : public AGameModeBase
{
	GENERATED_BODY()

public:
	APaxGalaxyGameMode();

	virtual void StartPlay() override;

	/**
	 * Baut Galaxie, Kamera-Rig und Auswahl in die Welt (idempotent).
	 * Statisch, damit Automatiktests denselben Pfad wie der Spielstart pruefen.
	 *
	 * @param World            Ziel-Welt.
	 * @param Seed             Simulations-Seed (deterministisch).
	 * @param SystemCount      Anzahl Systeme.
	 * @param OutRig           Kamera-Rig (oder null).
	 * @param OutSelection     Auswahlkomponente (oder null).
	 * @return Galaxie-Map-Actor (oder null).
	 */
	static APaxGalaxyMapActor* SpawnGalaxy(UWorld* World, int32 Seed, int32 SystemCount,
		APaxGalaxyCameraRig*& OutRig, UPaxSelectionComponent*& OutSelection,
		float StartDistance = 90000.0f, float StartPitch = -55.0f);

	/** Simulations-Seed des Starts. */
	int32 GetGalaxySeed() const { return GalaxySeed; }

	/** Systemanzahl des Starts. */
	int32 GetGalaxySystemCount() const { return GalaxySystemCount; }

protected:
	/** Simulations-Seed (deterministisch, Default 42). */
	UPROPERTY(EditAnywhere, Category = "Pax|Galaxie")
	int32 GalaxySeed = 42;

	UPROPERTY(EditAnywhere, Category = "Pax|Galaxie")
	int32 GalaxySystemCount = 8;

	/** Startabstand der Kamera (cm) - sieht die komplette Karte. */
	UPROPERTY(EditAnywhere, Category = "Pax|Galaxie")
	float StartDistance = 90000.0f;

	/** Start-Pitch der Kamera (Grad, negativ = von oben). */
	UPROPERTY(EditAnywhere, Category = "Pax|Galaxie")
	float StartPitch = -55.0f;

	/** Spawn-Parameter: Kollision ignorieren (Karte liegt frei im Raum). */
	static FActorSpawnParameters MakeSpawnParameters();

	/** Key- und Ambient-Licht fuer die Szene (sonst schwarze Karte). */
	static void SpawnLighting(UWorld* World);

	UPROPERTY()
	TObjectPtr<APaxGalaxyMapActor> GalaxyMap;
};