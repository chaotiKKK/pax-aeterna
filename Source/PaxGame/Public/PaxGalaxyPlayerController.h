#pragma once

#include "CoreMinimal.h"
#include "Containers/Array.h"
#include "Containers/Map.h"
#include "Containers/Set.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"

#include "PaxGalaxyPlayerController.generated.h"

class APaxGalaxyMapActor;
class UPaxOrbitCameraComponent;
class UPaxSelectionComponent;

/**
 * Galaxie-Player-Controller (Task 5, M3): Legacy-Eingabe (Maus + Touch) auf der
 * Galaxiekarte. Maus: Orbit bei gehaltener RMB (PaxOrbitHold), Pan bei gehaltener
 * MMB (PaxPanHold), Zoom ueber Mausrad (PaxScrollUp/PaxScrollDown), Auswahl per
 * LMB (PaxSelect -> UPaxSelectionComponent, Task 6). Touch: 1 Finger = Orbit ueber
 * Bewegungs-Delta, 2 Finger = Zoom ueber Distanz-Delta (Pinch); Tap (Press+Release
 * ohne Ziehung) = Auswahl.
 * Bindings: 7 Actions + 2 Axes + 3 Touch-Ereignisse = 12.
 */
UCLASS()
class PAXGAME_API APaxGalaxyPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	APaxGalaxyPlayerController();

	/**
	 * Legt alle Legacy-Bindings an (7 Actions + 2 Axes + 3 Touch). Ohne
	 * Spieler-Pawn explizit aufrufbar (Automatiktests).
	 */
	virtual void SetupInputComponent() override;

	/**
	 * Eingabekomponente des Controllers. UE 5.8 bietet auf APlayerController
	 * keinen GetInputComponent-Getter mehr (API-Drift); AActor::InputComponent
	 * ist oeffentlich, daher liefert diese Methode es direkt.
	 */
	UInputComponent* GetInputComponent() const { return InputComponent; }

	/** Setzt den Galaxie-Map-Actor (Ziel fuer Auswahl ab Task 6). */
	void SetMapActor(APaxGalaxyMapActor* InMap);

	/** Setzt die Orbit-Kamera, auf die alle Bewegungen wirken. */
	void SetOrbitCamera(UPaxOrbitCameraComponent* InOrbit);

	/** Setzt die Auswahlkomponente (fuer LMB-Auswahl aus Task 6). */
	void SetSelection(UPaxSelectionComponent* InSelection);

	/** Auswahlkomponente der Galaxiekarte. */
	UPaxSelectionComponent* GetSelection() const;

	/** Anzahl der angelegten Eingabe-Bindings (fuer Automatiktests). */
	int32 GetBoundInputCount() const { return BoundInputCount; }

	/** Empfindlichkeiten: Orbit in Grad pro Axis-Einheit/Pixel, Pan in cm pro Axis-Einheit, Pinch-Zoom pro Pixel. */
	static constexpr float OrbitSensitivity = 0.35f;
	static constexpr float PanSensitivity = 40.0f;
	static constexpr float TouchZoomSensitivity = 0.05f;

protected:
	// --- Maus-Handler ---
	void OnOrbitPressed();
	void OnOrbitReleased();
	void OnPanPressed();
	void OnPanReleased();
	void OnSelectPressed();
	void OnScrollUp();
	void OnScrollDown();
	void OnMouseX(float Value);
	void OnMouseY(float Value);

	// --- Touch-Handler (Signatur des Legacy-BindTouch) ---
	void OnTouchPressed(ETouchIndex::Type FingerIndex, FVector Location);
	void OnTouchMoved(ETouchIndex::Type FingerIndex, FVector Location);
	void OnTouchReleased(ETouchIndex::Type FingerIndex, FVector Location);

	/** Ziel der Auswahl ab Task 6 (Stub in Task 5). */
	UPROPERTY()
	TObjectPtr<APaxGalaxyMapActor> MapActor;

	/** Orbit-Kamera, auf die Orbit/Pan/Zoom wirken. */
	UPROPERTY()
	TObjectPtr<UPaxOrbitCameraComponent> OrbitCamera;

	/** Auswahlkomponente (Map + Selection, Task 6). */
	UPROPERTY()
	TObjectPtr<UPaxSelectionComponent> Selection;

	/** Anzahl Bindings (7 Actions + 2 Axes + 3 Touch = 12). */
	int32 BoundInputCount = 0;

	/** Halte-Zustaende: RMB = Orbit, MMB = Pan (Maus-Achsen wirken nur bei gehaltener Taste). */
	bool bOrbitHeld = false;
	bool bPanHeld = false;

	/** Touch: Ziehung erkannt? (Tap = Press+Release ohne Ziehung -> Auswahl). */
	bool bTouchMoved = false;

	/**
	 * Touch-Zustand (nur Laufzeit): letzter Position-Cache, aktive Finger und
	 * zuletzt berechnete Zwei-Finger-Distanz (Pinch). Positions-Speicher je
	 * Finger fuer korrekte Pinch-Distanz ueber beide Finger.
	 */
	FVector2D LastTouchPos = FVector2D::ZeroVector;
	TSet<uint64> ActiveTouchIndices;
	float LastTwoFingerDistance = 0.0f;
	TMap<uint64, FVector2D> TouchPositions;
};
