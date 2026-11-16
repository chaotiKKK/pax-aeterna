#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "PaxDemoRoundActor.generated.h"

class APaxGalaxyMapActor;
class APaxGalaxyCameraRig;
class UPaxSelectionComponent;
class UPaxSessionSubsystem;
class UPaxHudWidget;
class APaxBattleSequenceActor;

/** Phase einer Demo-Runde. */
UENUM(BlueprintType)
enum class EPaxDemoPhase : uint8
{
	/** Karte + Session aufgebaut, Spieler kann planen. */
	Planning,
	/** Planung abgeschlossen, wartet auf Gefechts-Start. */
	Ready,
	/** Gefecht laeuft (3D-Sequenz). */
	Battle,
	/** Gefecht gelaufen, Ergebnis steht. */
	Result
};

/**
 * Task 1 (Demo): Automatischer Zuschauer-Lauf einer kompletten Runde.
 *
 * Der Actor baut die Galaxiekarte + Session (wie der Spielstart), fuehrt geplante
 * Schritte aus (Bauen), startet das Gefecht als 3D-Sequenz und beendet den Zyklus.
 * Die Kamera ist die Battle-Cam; das Tempo ist auf 0,25x gedrosselt, damit ein
 * Zuschauer der kompletten Runde folgen kann.
 */
UCLASS()
class PAXGAME_API APaxDemoRoundActor : public AActor
{
	GENERATED_BODY()

public:
	APaxDemoRoundActor();

	/** Baut Karte, Session, Kamera und HUD (Planungs-Phase). */
	void BuildPlanning();

	/** Baut ein Gebäude ( simulated ) - fuer den Zuschauer sichtbar. */
	void Build();

	/** Beendet die Planung (Phase -> Ready). */
	void EndPlanning();

	/** Startet das Gefecht (Phase -> Battle). */
	void StartBattle();

	/** Beendet den Zyklus (Phase -> Planning, naechste Runde). */
	void EndCycle();

	/** Kamera-Dolly der Battle-Cam (fuer Tests/Anzeige). */
	float GetCameraDollyAlpha() const;

	/** Test-Haken: Sequenz ans Ende springen und Phase -> Result. */
	void SkipToEnd();

	EPaxDemoPhase GetPhase() const { return Phase; }
	UPaxSessionSubsystem* GetSession() const { return Session; }
	APaxGalaxyMapActor* GetGalaxyMap() const { return GalaxyMap; }
	APaxBattleSequenceActor* GetSequence() const { return Sequence; }

protected:
	/** Event: eine Runde wurde gespielt. */
	UFUNCTION()
	void HandleRoundPlayed(int32 RoundIndex);

	/** Event: eine Seite wurde zerstoert (Phase -> Result). */
	UFUNCTION()
	void HandleFleetDestroyed(bool bDefender);

	UPROPERTY()
	TObjectPtr<APaxGalaxyMapActor> GalaxyMap;

	UPROPERTY()
	TObjectPtr<APaxGalaxyCameraRig> Rig;

	UPROPERTY()
	TObjectPtr<UPaxSelectionComponent> Selection;

	UPROPERTY()
	TObjectPtr<UPaxSessionSubsystem> Session;

	UPROPERTY()
	TObjectPtr<UPaxHudWidget> Hud;

	UPROPERTY()
	TObjectPtr<APaxBattleSequenceActor> Sequence;

	EPaxDemoPhase Phase = EPaxDemoPhase::Planning;
};