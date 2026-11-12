#include "PaxGalaxyPlayerController.h"

#include "Components/InputComponent.h"
#include "Logging/LogMacros.h"
#include "Math/UnrealMathUtility.h"
#include "PaxGalaxyMapActor.h"
#include "PaxOrbitCamera.h"

APaxGalaxyPlayerController::APaxGalaxyPlayerController()
{
	// Galaxiekarte wird mit Maus (und Touch) bedient – Cursor immer sichtbar.
	bShowMouseCursor = true;
}

void APaxGalaxyPlayerController::SetupInputComponent()
{
	Super::SetupInputComponent();
	if (UInputComponent* Input = GetInputComponent())
	{
		// Legacy-Bindings (kein Enhanced Input, kein Asset-Zwang). Bindungen
		// laufen ueber den UInputComponent-Basistyp: UEnhancedInputComponent
		// loescht zwar die FName-Overloads, evaluiert die geerbten Legacy-
		// Bindings aber weiterhin (UEnhancedPlayerInput -> Super-Pfad).
		Input->BindAction(TEXT("PaxOrbitHold"), IE_Pressed, this, &ThisClass::OnOrbitPressed);
		Input->BindAction(TEXT("PaxOrbitHold"), IE_Released, this, &ThisClass::OnOrbitReleased);
		Input->BindAction(TEXT("PaxPanHold"), IE_Pressed, this, &ThisClass::OnPanPressed);
		Input->BindAction(TEXT("PaxPanHold"), IE_Released, this, &ThisClass::OnPanReleased);
		Input->BindAction(TEXT("PaxSelect"), IE_Pressed, this, &ThisClass::OnSelectPressed);
		Input->BindAction(TEXT("PaxScrollUp"), IE_Pressed, this, &ThisClass::OnScrollUp);
		Input->BindAction(TEXT("PaxScrollDown"), IE_Pressed, this, &ThisClass::OnScrollDown);
		Input->BindAxis(TEXT("PaxMouseX"), this, &ThisClass::OnMouseX);
		Input->BindAxis(TEXT("PaxMouseY"), this, &ThisClass::OnMouseY);
		// UE 5.8: EInputEvent kennt kein IE_Moved mehr; UPlayerInput::InputTouch
		// akkumuliert ETouchType::Moved unter IE_Repeat – Move-Binding also IE_Repeat.
		Input->BindTouch(IE_Pressed, this, &ThisClass::OnTouchPressed);
		Input->BindTouch(IE_Repeat, this, &ThisClass::OnTouchMoved);
		Input->BindTouch(IE_Released, this, &ThisClass::OnTouchReleased);
		BoundInputCount = 12; // 7 Actions + 2 Axes + 3 Touch
	}
}

void APaxGalaxyPlayerController::SetMapActor(APaxGalaxyMapActor* InMap)
{
	MapActor = InMap;
}

void APaxGalaxyPlayerController::SetOrbitCamera(UPaxOrbitCameraComponent* InOrbit)
{
	OrbitCamera = InOrbit;
}

void APaxGalaxyPlayerController::OnOrbitPressed()
{
	bOrbitHeld = true;
}

void APaxGalaxyPlayerController::OnOrbitReleased()
{
	bOrbitHeld = false;
}

void APaxGalaxyPlayerController::OnPanPressed()
{
	bPanHeld = true;
}

void APaxGalaxyPlayerController::OnPanReleased()
{
	bPanHeld = false;
}

void APaxGalaxyPlayerController::OnSelectPressed()
{
	// TODO(Task 6): ersetzt den Stub – DeprojectMousePositionToWorld ->
	// UPaxSelectionComponent::SelectAtWorldRay (Auswahl per Line Trace).
	UE_LOG(LogTemp, Log, TEXT("PaxSelect: (Implementierung folgt in Task 6)"));
}

void APaxGalaxyPlayerController::OnScrollUp()
{
	if (OrbitCamera != nullptr)
	{
		// Mausrad hoch = hineinzoomen (kleinere Distanz, 0.9^+1).
		OrbitCamera->Zoom(1.0f);
	}
}

void APaxGalaxyPlayerController::OnScrollDown()
{
	if (OrbitCamera != nullptr)
	{
		// Mausrad runter = herauszoomen (groessere Distanz, 0.9^-1).
		OrbitCamera->Zoom(-1.0f);
	}
}

void APaxGalaxyPlayerController::OnMouseX(float Value)
{
	if (OrbitCamera == nullptr)
	{
		return;
	}
	if (bOrbitHeld)
	{
		// RMB gehalten: Mausbewegung rechts dreht den Orbit nach rechts.
		OrbitCamera->Orbit(Value * OrbitSensitivity, 0.0f);
	}
	else if (bPanHeld)
	{
		// MMB gehalten: Pan in der Panebene (Grab-Gefuehl: Ziel bewegt sich
		// der Mausbewegung entgegen).
		OrbitCamera->Pan(-Value * PanSensitivity, 0.0f);
	}
}

void APaxGalaxyPlayerController::OnMouseY(float Value)
{
	if (OrbitCamera == nullptr)
	{
		return;
	}
	if (bOrbitHeld)
	{
		// RMB gehalten: Mausbewegung hoch neigt die Kamera ueber die Karte.
		OrbitCamera->Orbit(0.0f, Value * OrbitSensitivity);
	}
	else if (bPanHeld)
	{
		OrbitCamera->Pan(0.0f, -Value * PanSensitivity);
	}
}

void APaxGalaxyPlayerController::OnTouchPressed(ETouchIndex::Type FingerIndex, FVector Location)
{
	const uint64 TouchId = static_cast<uint64>(FingerIndex);
	const FVector2D TouchPos(Location.X, Location.Y);
	ActiveTouchIndices.Add(TouchId);
	TouchPositions.Add(TouchId, TouchPos);
	LastTouchPos = TouchPos;
}

void APaxGalaxyPlayerController::OnTouchMoved(ETouchIndex::Type FingerIndex, FVector Location)
{
	if (OrbitCamera == nullptr)
	{
		return;
	}
	const uint64 TouchId = static_cast<uint64>(FingerIndex);
	const FVector2D TouchPos(Location.X, Location.Y);
	FVector2D* PreviousPos = TouchPositions.Find(TouchId);
	if (PreviousPos == nullptr)
	{
		// Move ohne vorheriges Press (Randfall): nur Position seeden, kein Delta.
		TouchPositions.Add(TouchId, TouchPos);
		LastTouchPos = TouchPos;
		return;
	}

	if (ActiveTouchIndices.Num() >= 2)
	{
		// Zwei aktive Finger: Distanz-Delta zwischen beiden -> Pinch-Zoom.
		FVector2D First = FVector2D::ZeroVector;
		FVector2D Second = FVector2D::ZeroVector;
		bool bFirst = false;
		bool bSecond = false;
		for (const TPair<uint64, FVector2D>& Touch : TouchPositions)
		{
			if (!bFirst)
			{
				First = Touch.Value;
				bFirst = true;
			}
			else if (!bSecond)
			{
				Second = Touch.Value;
				bSecond = true;
			}
		}
		if (bFirst && bSecond)
		{
			const float Distance = FVector2D::Distance(First, Second);
			if (LastTwoFingerDistance > 0.0f)
			{
				// Finger auseinander (Distanz wächst) = hineinzoomen.
				OrbitCamera->Zoom((Distance - LastTwoFingerDistance) * TouchZoomSensitivity);
			}
			LastTwoFingerDistance = Distance;
		}
	}
	else
	{
		// Ein aktiver Finger: Bewegungs-Delta -> Orbit (Ziehen dreht die Kamera).
		const FVector2D Delta = TouchPos - *PreviousPos;
		OrbitCamera->Orbit(Delta.X * OrbitSensitivity, Delta.Y * OrbitSensitivity);
	}

	*PreviousPos = TouchPos;
	LastTouchPos = TouchPos;
}

void APaxGalaxyPlayerController::OnTouchReleased(ETouchIndex::Type FingerIndex, FVector Location)
{
	const uint64 TouchId = static_cast<uint64>(FingerIndex);
	ActiveTouchIndices.Remove(TouchId);
	TouchPositions.Remove(TouchId);
	LastTwoFingerDistance = 0.0f; // Pinch abgebrochen: Zoom-Delta-Referenz zuruecksetzen
	// Touch-Zustand leeren: der naechste Move/Press mit verbleibenden Fingern
	// seedet neu und vermeidet Spruenge (kein Orbit-Delta aus veralteter Position).
	TouchPositions.Reset();
	LastTouchPos = FVector2D::ZeroVector;
}
