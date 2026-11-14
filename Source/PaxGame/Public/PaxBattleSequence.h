#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "PaxBattleSequence.generated.h"

class UInstancedStaticMeshComponent;
class UStaticMesh;
class UMaterialInstanceDynamic;

/**
 * 3D-Gefechtssequenz (Task 2/M5, PaxGame): spielt ein Gefechtsprotokoll als
 * sichtbare Bewegung zweier Flotten-Verbände ab – Angriffslinien, Blitze,
 * Sektoreneruptionen. Keine Assets ausser Engine-Basisformen; die Sequenz ist
 * per Zeitachse (Playback) steuerbar (Play/Pause/Speed/Skip).
 */
UCLASS()
class PAXGAME_API APaxBattleSequenceActor : public AActor
{
	GENERATED_BODY()

public:
	APaxBattleSequenceActor();

	/** Startet die Sequenz (idempotent). */
	void Play();

	/** Springt an das Ende (Skip). */
	void SkipToEnd();

	/** Setzt die Simulationsgeschwindigkeit (1.0 = normal). */
	void SetSpeed(float InSpeed) { Speed = FMath::Clamp(InSpeed, 0.25f, 4.0f); }

	/** True, solange die Sequenz noch laeuft. */
	bool IsPlaying() const { return bPlaying; }

	/** Bisher abgelaufene Spielzeit (Sekunden). */
	float GetElapsed() const { return Elapsed; }

	/** Gesamtdauer der Sequenz (Sekunden). */
	float GetDuration() const { return Duration; }

	/** Baut die Sequenz aus einem Protokoll (Runden) auf. */
	void BuildFromRounds(const TArray<int32>& AttackerHullAfter, const TArray<int32>& DefenderHullAfter,
		const TArray<int32>& AttackerShieldAfter, const TArray<int32>& DefenderShieldAfter,
		const TArray<bool>& bRetreated);

	/** Anzahl der gespielten Runden (für Tests/Anzeige). */
	int32 GetPlayedRounds() const { return PlayedRounds; }

	/** Aktuelle Hüllenstärken (für Tests/Anzeige). */
	int32 GetAttackerHull() const { return CurrentAttackerHull; }
	int32 GetDefenderHull() const { return CurrentDefenderHull; }

	/** Weltposition des Geschehens (Systemposition). */
	void SetBattleLocation(const FVector& InLocation);

protected:
	virtual void Tick(float DeltaSeconds) override;
	virtual void BeginPlay() override;

	/** Baut die Flotten-Visuals (je 3 Schiffe pro Seite) als Instanzen. */
	void BuildFleets();

	/** Setzt die Hüllen-Visualisierung (Skalierung) je Seite. */
	void UpdateFleetVisuals(int32 AttackerHull, int32 DefenderHull);

	/** Erzeugt einen kurzen Lichtblitz an der Angriffslinie. */
	void SpawnTracer(const FVector& From, const FVector& To, bool bFromAttacker);

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> BattleRoot;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UInstancedStaticMeshComponent> AttackerFleet;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UInstancedStaticMeshComponent> DefenderFleet;

	/** Zeitachse: Hüllenverlauf je Runde (Index = Runde). */
	TArray<int32> AttackerHullTrack;
	TArray<int32> DefenderHullTrack;
	TArray<int32> AttackerShieldTrack;
	TArray<int32> DefenderShieldTrack;
	TArray<bool> RetreatedTrack;

	/** Laufzeit */
	float Elapsed = 0.0f;
	float Duration = 1.0f;
	float Speed = 1.0f;
	float RoundDuration = 1.2f;
	int32 PlayedRounds = 0;
	int32 CurrentAttackerHull = 0;
	int32 CurrentDefenderHull = 0;
	bool bPlaying = false;
	bool bBuilt = false;

	/** Basis-Hüllenstärke für die Visual-Skalierung. */
	int32 BaseAttackerHull = 1;
	int32 BaseDefenderHull = 1;
};