#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "PaxBattleSequence.generated.h"

class UCameraComponent;
class UInstancedStaticMeshComponent;
class UStaticMesh;
class UMaterialInstanceDynamic;

/**
 * 3D-Gefechtssequenz (Task 2/M5, erweitert Task 6/M7): spielt ein
 * Gefechtsprotokoll als sichtbare Bewegung zweier Flotten-Verbaende ab.
 *
 * Task 6 (Cinematic):
 * - Kamera-Dolly (2,5 s) vom Establishing-Weitwinkel in eine 3/4-Perspektive,
 *   leichte Handkamera, DoF f/2.8 (dezentes Bokeh) und Motion Blur.
 * - Effekt-Pool mit festem Budget (<= 200 aktive Quads/Tracer), gepoolte Lichter.
 * - Tracer, Einschlag-Blitz, Schild-Fresnel und 6 Trueummer pro zerstoertem Schiff.
 * - Timeline 1,2 s/Runde, Speed 1x/2x/4x, SkipToEnd.
 * - Events: OnRoundPlayed / OnImpact / OnFleetDestroyed (Dynamic Multicast).
 */
UCLASS()
class PAXGAME_API APaxBattleSequenceActor : public AActor
{
	GENERATED_BODY()

public:
	APaxBattleSequenceActor();

	/** Event: eine Runde wurde abgespielt (Parameter: Rundenindex ab 0). */
	DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FPaxRoundPlayed, int32, RoundIndex);
	UPROPERTY(BlueprintAssignable)
	FPaxRoundPlayed OnRoundPlayed;

	/** Event: ein Einschlag (Tracer-Impact) wurde abgespielt. */
	DECLARE_DYNAMIC_MULTICAST_DELEGATE(FPaxImpact);
	UPROPERTY(BlueprintAssignable)
	FPaxImpact OnImpact;

	/** Event: eine Seite wurde zerstoert (Parameter: true = Verteidiger zerstoert). */
	DECLARE_DYNAMIC_MULTICAST_DELEGATE_OneParam(FPaxDestroyed, bool, bDefender);
	UPROPERTY(BlueprintAssignable)
	FPaxDestroyed OnFleetDestroyed;

	DECLARE_DYNAMIC_MULTICAST_DELEGATE(FPaxSequenceFinished);
	UPROPERTY(BlueprintAssignable)
	FPaxSequenceFinished OnSequenceFinished;

	/** Starts or restarts playback; each playback completes at most once. */
	void Play();

	/** Springt an das Ende (Skip). */
	void SkipToEnd();

	/** Setzt die Simulationsgeschwindigkeit (1.0 = normal, max 4.0). */
	void SetSpeed(float InSpeed) { Speed = FMath::Clamp(InSpeed, 0.25f, 4.0f); }
	float GetSpeed() const { return Speed; }

	/** True, solange die Sequenz noch laeuft. */
	bool IsPlaying() const { return bPlaying; }

	/** Bisher abgelaufene Spielzeit (Sekunden). */
	float GetElapsed() const { return Elapsed; }

	/** Gesamtdauer der Sequenz (Sekunden). */
	float GetDuration() const { return Duration; }

	/** Projektiert die Spielzeit auf die Kamera-Dolly (0..1, 2,5 s). */
	float GetCameraDollyAlpha() const { return CameraDollyAlpha; }

	/** Anzahl der aktuell aktiven Effekt-Instanzen (Pool). */
	int32 GetActiveEffectCount() const { return ActiveEffectCount; }

	/** Effekt-Budget (Obergrenze des Pools). */
	int32 GetEffectBudget() const { return EffectPoolSize; }

	/** Runden-Takt in Sekunden (Spec §4.5: 1,2 s). */
	float GetRoundDuration() const { return RoundDuration; }

	/** Kamera-Dolly-Dauer in Sekunden (Spec §4.5: 2,5 s). */
	float GetCameraDollyDuration() const { return CameraDollyDuration; }

	/** Test-Haken: raeumt den Effekt-Pool. */
	void ResetEffectPool();

	/** Test-Haken: spielt die Timeline um DeltaSeconds vor (ohne Tick). */
	void AdvanceForTest(float DeltaSeconds) { Advance(DeltaSeconds); }

	/** Baut die Sequenz aus einem Protokoll (Runden) auf. */
	void BuildFromRounds(const TArray<int32>& AttackerHullAfter, const TArray<int32>& DefenderHullAfter,
		const TArray<int32>& AttackerShieldAfter, const TArray<int32>& DefenderShieldAfter,
		const TArray<bool>& bRetreated);

	/** Anzahl der gespielten Runden (fuer Tests/Anzeige). */
	int32 GetPlayedRounds() const { return PlayedRounds; }

	/** Aktuelle Huellenstaerken (fuer Tests/Anzeige). */
	int32 GetAttackerHull() const { return CurrentAttackerHull; }
	int32 GetDefenderHull() const { return CurrentDefenderHull; }

	/** Weltposition des Geschehens (Systemposition). */
	void SetBattleLocation(const FVector& InLocation);

	/** Kamera-Komponente (fuer PlayerController/View-Target). */
	UCameraComponent* GetCamera() const { return BattleCamera; }

protected:
	virtual void Tick(float DeltaSeconds) override;
	virtual void BeginPlay() override;

	/** Baut die Flotten-Visuals (je 3 Schiffe pro Seite) als Instanzen. */
	void BuildFleets();

	/** Setzt die Huellen-Visualisierung (Skalierung) je Seite. */
	void UpdateFleetVisuals(int32 AttackerHull, int32 DefenderHull);

	/** Erzeugt einen kurzen Lichtblitz an der Angriffslinie. */
	void SpawnTracer(const FVector& From, const FVector& To, bool bFromAttacker);

	/** Einschlag-Quad am Ziel (gepoolt). */
	void SpawnImpact(const FVector& Location);

	/** 6 Trueummer an einer zerstoerten Seite (gepoolt). */
	void SpawnDebris(const FVector& Center);

	/** Kamera-Dolly aus der Spielzeit ableiten (2,5 s, EaseOut). */
	void UpdateCameraDolly();

	/** Gemeinsame Simulationslogik fuer Tick und Tests. */
	void Advance(float DeltaSeconds);
	void FinishSequence();
	void AddEffect(const FTransform& Transform, float Lifetime);
	void AgeEffects(float DeltaSeconds);
	void RemoveEffect(int32 Index);

	/** Anzahl der Runden (0, wenn leer). */
	int32 GetRoundCount() const { return AttackerHullTrack.Num(); }

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> BattleRoot;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UInstancedStaticMeshComponent> AttackerFleet;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UInstancedStaticMeshComponent> DefenderFleet;

	/** Effekt-Pool (Tracer/Impact/Funken/Trueummer teilen sich ein Quad-ISM). */
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UInstancedStaticMeshComponent> EffectPool;

	/** Kamera (Task 6): Dolly + DoF. */
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UCameraComponent> BattleCamera;

	/** Zeitachse: Huellenverlauf je Runde (Index = Runde). */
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
	float CameraDollyDuration = 2.5f;
	float CameraDollyAlpha = 0.0f;
	int32 PlayedRounds = 0;
	int32 CurrentAttackerHull = 0;
	int32 CurrentDefenderHull = 0;
	bool bPlaying = false;
	bool bBuilt = false;
	bool bFinishedBroadcast = false;
	bool bSkippingToEnd = false;
	bool bDestructionBroadcast = false;
	uint64 PlaybackGeneration = 0;
	float AttackerMeshScale = 1.0f;
	float DefenderMeshScale = 1.0f;
	TArray<float> EffectLifetimes;

	/** Effekt-Pool: feste Anzahl Instanzen, Cursor rotiert (kein Wachsen). */
	static constexpr int32 EffectPoolSize = 200;
	int32 EffectCursor = 0;
	int32 ActiveEffectCount = 0;

	/** Basis-Huellenstaerke fuer die Visual-Skalierung. */
	int32 BaseAttackerHull = 1;
	int32 BaseDefenderHull = 1;
};
