#include "PaxGalaxyPlayerController.h"

#include "Components/InputComponent.h"
#include "InputCoreTypes.h"
#include "Logging/LogMacros.h"
#include "Math/UnrealMathUtility.h"
#include "PaxGalaxyMapActor.h"
#include "PaxOrbitCamera.h"
#include "PaxSelection.h"
#include "PaxAppShellWidget.h"
#include "PaxCampaignVisualsActor.h"
#include "PaxCampaignSubsystem.h"
#include "Engine/World.h"
#include "Framework/Commands/InputChord.h"
#include "HAL/PlatformTime.h"
#include "PaxPlayerInput.h"

namespace
{
	// Frame the outer 4500cm orbit and planet bounds inside the 1080p HUD opening.
	constexpr float SystemFocusDistance = 12500.0f;

	void FrameOrbitTarget(UPaxOrbitCameraComponent* Orbit, const FVector& Target, float Distance)
	{
		Orbit->Focus(Target,Distance);
	}
	double GetPickTraceDistance(const APaxGalaxyMapActor* Map)
	{
		return Map&&Map->IsPhysicalSystemModel()&&Map->GetFocusedSystemId()>0
			?FMath::Max(500000.,Map->GetSystemViewRadius()*12.):500000.;
	}
}

APaxGalaxyPlayerController::APaxGalaxyPlayerController()
{
	OverridePlayerInputClass=UPaxPlayerInput::StaticClass();
	// Galaxiekarte wird mit Maus (und Touch) bedient – Cursor immer sichtbar.
	bShowMouseCursor = true;
	LastCampaignScreen = EPaxAppScreen::Title;
}

void APaxGalaxyPlayerController::SetupInputComponent()
{
	if (GetInputComponent() != nullptr && BoundInputComponent.Get() == GetInputComponent()) { return; }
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
		Input->BindKey(EKeys::F, IE_Pressed, this, &ThisClass::FocusSelectedSystem);
		Input->BindKey(EKeys::Home, IE_Pressed, this, &ThisClass::ShowGalaxyOverview);
		Input->BindKey(EKeys::LeftMouseButton, IE_DoubleClick, this, &ThisClass::OnSelectDoubleClicked);
		BoundInputComponent = Input;
		BoundInputCount = 15; // 7 Actions + 2 Axes + 3 Touch + 3 navigation keys
		if (IsCampaignMode())
		{
			Input->BindAction(TEXT("PaxSelect"), IE_Released, this, &ThisClass::OnSelectReleased);
			Input->BindKey(FInputChord(EKeys::LeftMouseButton, true, false, false, false), IE_Pressed, this, &ThisClass::OnSelectPressed);
			Input->BindKey(FInputChord(EKeys::LeftMouseButton, true, false, false, false), IE_Released, this, &ThisClass::OnSelectReleased);
			Input->BindKey(FInputChord(EKeys::RightMouseButton, false, false, true, false), IE_Pressed, this, &ThisClass::OnOrbitPressed);
			Input->BindKey(FInputChord(EKeys::RightMouseButton, false, false, true, false), IE_Released, this, &ThisClass::OnOrbitReleased);
			Input->BindKey(EKeys::Escape, IE_Pressed, this, &ThisClass::OnCampaignMenu);
			Input->BindKey(EKeys::SpaceBar, IE_Pressed, this, &ThisClass::OnCampaignPause);
			BoundInputCount += 7;
			BindCampaignFleetInput(Input);
		}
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

void APaxGalaxyPlayerController::SetSelection(UPaxSelectionComponent* InSelection)
{
	Selection = InSelection;
}

void APaxGalaxyPlayerController::FocusSelectedSystem()
{
	if (!AllowsStrategicInput()) { return; }
	if (!IsValid(MapActor) || !IsValid(OrbitCamera) || !IsValid(Selection)) { return; }
	const int32 SystemId = Selection->GetSelectedSystemId();
	if (!MapActor->GetStarSystemIds().Contains(SystemId)) { return; }
	FollowedPlanetId = 0;
	const auto* Session = CampaignSession();
	const bool Expanded=Session && Session->HasActiveGame() && Session->GetCampaign()->GetState().Setup.bExpandedCatalog;
	if (Session && Session->HasActiveGame()
		&& !Session->GetCampaign()->IsSystemDiscovered(Session->GetPlayerEmpireId(),SystemId))
	{
		// A charted coordinate can be selected before scouting, but it has no local
		// stage yet. Retiring the previous system prevents its planets and controls
		// from being presented as if they belonged to the unexplored destination.
		MapActor->LeaveSystemView();
		OrbitCamera->SetDistanceBounds(500.f,150000.f);
		OrbitCamera->Orbit(0.f,-55.f-OrbitCamera->GetPitch());
		FrameOrbitTarget(OrbitCamera,MapActor->FindStarPositionById(SystemId),55000.f);
		return;
	}
	if(MapActor->IsPhysicalSystemModel())
    {
        MapActor->EnterSystemView(SystemId);OrbitCamera->SetDistanceBounds(50.,FMath::Max(150000.,MapActor->GetSystemViewRadius()*8.));
        OrbitCamera->Orbit(0.f,-35.f-OrbitCamera->GetPitch());
        FrameOrbitTarget(OrbitCamera,MapActor->FindStarPositionById(SystemId),float(MapActor->GetSystemCameraDistance()));return;
    }
	OrbitCamera->SetMinimumDistance(Expanded ? 1500.f : 500.f);
	if (Expanded) { OrbitCamera->Orbit(0.f,-35.f-OrbitCamera->GetPitch()); }
	FrameOrbitTarget(OrbitCamera, MapActor->FindStarPositionById(SystemId), SystemFocusDistance);
}

void APaxGalaxyPlayerController::FocusCampaignPlanet(int32 PlanetId)
{
	if (!IsValid(MapActor) || !IsValid(OrbitCamera)) { return; }
	if(MapActor->IsPhysicalSystemModel())
    {
        const auto* Session=CampaignSession();const auto* Planet=Session&&Session->HasActiveGame()?Session->GetCampaign()->FindPlanet(PlanetId):nullptr;
        if(!Planet||Planet->bDestroyed)return;
        if (MapActor->GetFocusedSystemId() != Planet->SystemId) { MapActor->EnterSystemView(Planet->SystemId); }
        // Do not let the next presentation refresh overwrite this explicit
        // planet focus merely because entering the system changed its revision.
        LastHoloProjectionRevision=MapActor->GetProjectionRevision();
        FVector Position;if(!MapActor->GetPlanetPosition(PlanetId,Position))return;
        FollowedPlanetId=PlanetId;
        const double Radius=MapActor->GetPlanetDisplayRadius(PlanetId);
        OrbitCamera->SetDistanceBounds(20.,FMath::Max(150000.,MapActor->GetSystemViewRadius()*8.));
        OrbitCamera->TransitionTo(Position,float(FMath::Max(20.,Radius*4.)),-35.f,OrbitCamera->GetYaw());return;
    }
	FVector Position;
	if (!MapActor->GetPlanetPosition(PlanetId,Position)) { return; }
	FollowedPlanetId = PlanetId;
	OrbitCamera->SetMinimumDistance(650.f);
	OrbitCamera->TransitionTo(Position,2000.f,-35.f,OrbitCamera->GetYaw());
}

void APaxGalaxyPlayerController::ShowGalaxyOverview()
{
	if (IsCampaignMode() && AppShell && AppShell->GetScreen() != EPaxAppScreen::Galaxy)
	{
		const auto* Session = CampaignSession();
		if (!IsLocalController() || !Session || !Session->HasActiveGame() || !Session->IsNetworkSynchronized()
			|| AppShell->IsGamepadModalOpen()) { return; }
		PendingCampaignMapDestination = 0;
		AppShell->ShowScreen(EPaxAppScreen::Galaxy);
		return;
	}
	if (!AllowsStrategicInput()) { return; }
	FrameGalaxyOverview();
	if (AppShell) { RefreshCampaignPresentation(); }
}

void APaxGalaxyPlayerController::FrameGalaxyOverview()
{
	if (!IsValid(OrbitCamera)) { return; }
	FollowedPlanetId = 0;
	if (IsValid(MapActor)) { MapActor->LeaveSystemView(); }
	OrbitCamera->SetDistanceBounds(500.,150000.);
	OrbitCamera->Orbit(0.0f, -55.0f - OrbitCamera->GetPitch());
	FrameOrbitTarget(OrbitCamera, FVector::ZeroVector, 110000.0f);
}

UPaxSelectionComponent* APaxGalaxyPlayerController::GetSelection() const
{
	return Selection;
}

void APaxGalaxyPlayerController::OnOrbitPressed()
{
	if (IsCampaignMode())
	{
		if (!AllowsCampaignOrderInput() || IsCampaignPointerOverUi()) { return; }
		if (!AllowsStrategicInput() && ActiveBattleViewId<=0) { return; }
		float X=0.f,Y=0.f;
		if (!GetMousePosition(X,Y)) {return;}
		CancelCampaignSelection();
		ContextCursor=FVector2D(X,Y);
		ContextGesture.BeginAt(ContextCursor,IsInputKeyDown(EKeys::LeftAlt) || IsInputKeyDown(EKeys::RightAlt));
		bOrbitHeld = ContextGesture.IsOrbiting();
		return;
	}
	if (!AllowsStrategicInput()) { return; }
	bOrbitHeld = true;
}

void APaxGalaxyPlayerController::OnOrbitReleased()
{
	// Key releases can be dispatched before the frame's axis callbacks.
	// Include the final pointer position before deciding whether to issue an order.
	if (IsCampaignMode() && ContextGesture.IsActive()) {ProcessCampaignOrbitCursor();}
	bOrbitHeld = false;
	if (IsCampaignMode() && ContextGesture.Release()==EPaxContextGestureResult::ContextClick)
	{
		if (bCampaignRoutePlanning) { ConfirmCampaignRoutePlan(); return; }
		if (AllowsCampaignOrderInput() && !IsCampaignPointerOverUi()) { IssueCampaignContextOrder(); }
	}
}

void APaxGalaxyPlayerController::OnPanPressed()
{
	if(ActiveBattleViewId>0 && AllowsCampaignOrderInput() && !IsCampaignPointerOverUi()) {bPanHeld=true;return;}
	if (!AllowsStrategicInput()) { return; }
	if (IsCampaignMode() && IsCampaignPointerOverUi()) { return; }
	bPanHeld = true;
	FollowedPlanetId = 0;
}

void APaxGalaxyPlayerController::OnPanReleased()
{
	bPanHeld = false;
}

void APaxGalaxyPlayerController::OnSelectPressed()
{
	if (IsCampaignMode()) { BeginCampaignSelection(); return; }
	if (!AllowsStrategicInput()) { return; }
	if (Selection != nullptr)
	{
		FVector RayOrigin, RayDirection;
		if (!DeprojectMousePositionToWorld(RayOrigin, RayDirection))
		{
			return;
		}
		if (IsCampaignMode() && TryCampaignObjectSelection(RayOrigin, RayDirection)) { return; }
		Selection->SelectAtWorldRay(RayOrigin, RayDirection);
	}
}

void APaxGalaxyPlayerController::OnSelectReleased()
{
	if (IsCampaignMode()) { EndCampaignSelection(); }
}

void APaxGalaxyPlayerController::OnSelectDoubleClicked()
{
	if (IsCampaignMode())
	{
		CancelCampaignSelection();
		if (!AllowsCampaignOrderInput() || IsCampaignPointerOverUi()) { return; }
		FVector Origin, Direction;
		if (!DeprojectMousePositionToWorld(Origin, Direction)) { return; }
		FHitResult Hit; FCollisionQueryParams Query; Query.bTraceComplex = true;
		if (CampaignVisuals && GetWorld()->LineTraceSingleByChannel(Hit, Origin, Origin + Direction * GetPickTraceDistance(MapActor), ECC_Visibility, Query))
		{
			const int32 ShipId = CampaignVisuals->GetShipIdForComponent(Hit.GetComponent());
			if (ShipId > 0)
			{
				SelectCampaignShips({ShipId});
				if (SelectedCampaignShipIds.Contains(ShipId) && AppShell) { AppShell->SelectShip(ShipId); }
				return;
			}
		}
		if (TryCampaignObjectSelection(Origin, Direction)) { return; }
		if (Selection && Selection->SelectAtWorldRay(Origin, Direction)) { FocusSelectedSystem(); }
		return;
	}
	if (!AllowsStrategicInput()) { return; }
	FVector RayOrigin, RayDirection;
	if (IsCampaignMode() && DeprojectMousePositionToWorld(RayOrigin, RayDirection)
		&& TryCampaignObjectSelection(RayOrigin, RayDirection)) { return; }
	if (IsValid(Selection) && DeprojectMousePositionToWorld(RayOrigin, RayDirection)
		&& Selection->SelectAtWorldRay(RayOrigin, RayDirection))
	{
		FocusSelectedSystem();
	}
}

void APaxGalaxyPlayerController::OnScrollUp()
{
	if(ActiveBattleViewId>0 && CampaignVisuals && AllowsCampaignOrderInput() && !IsCampaignPointerOverUi()) {CampaignVisuals->ZoomBattle(1.f);return;}
	if (!AllowsStrategicInput()) { return; }
	if (IsCampaignMode() && IsCampaignPointerOverUi()) { return; }
	if (OrbitCamera != nullptr)
	{
		// Mausrad hoch = hineinzoomen (kleinere Distanz, 0.9^+1).
		if (IsCampaignMode()) { OrbitCamera->SmoothZoom(1.f); } else { OrbitCamera->Zoom(1.f); }
	}
}

void APaxGalaxyPlayerController::OnScrollDown()
{
	if(ActiveBattleViewId>0 && CampaignVisuals && AllowsCampaignOrderInput() && !IsCampaignPointerOverUi()) {CampaignVisuals->ZoomBattle(-1.f);return;}
	if (!AllowsStrategicInput()) { return; }
	if (IsCampaignMode() && IsCampaignPointerOverUi()) { return; }
	if (OrbitCamera != nullptr)
	{
		// Mausrad runter = herauszoomen (groessere Distanz, 0.9^-1).
		if (IsCampaignMode()) { OrbitCamera->SmoothZoom(-1.f); } else { OrbitCamera->Zoom(-1.f); }
	}
}

void APaxGalaxyPlayerController::OnMouseX(float Value)
{
	if (ProcessCampaignOrbitCursor()) {return;}
	if(ActiveBattleViewId>0 && CampaignVisuals && AllowsCampaignOrderInput())
	{if(bOrbitHeld)CampaignVisuals->OrbitBattle(Value*OrbitSensitivity,0);else if(bPanHeld)CampaignVisuals->PanBattle(-Value*PanSensitivity,0);return;}
	if (!AllowsStrategicInput()) { return; }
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
	if (ProcessCampaignOrbitCursor()) {return;}
	if(ActiveBattleViewId>0 && CampaignVisuals && AllowsCampaignOrderInput())
	{if(bOrbitHeld)CampaignVisuals->OrbitBattle(0,Value*OrbitSensitivity);else if(bPanHeld)CampaignVisuals->PanBattle(0,-Value*PanSensitivity);return;}
	if (!AllowsStrategicInput()) { return; }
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
	const bool bCampaign = IsCampaignMode();
	const bool bAllowed = bCampaign ? AllowsCampaignOrderInput() : AllowsStrategicInput();
	if (!bAllowed || (bCampaign && IsCampaignTouchOverUi(TouchPos)))
	{
		TouchGesture.Cancel();
		return;
	}
	// Slate may consume a release over the HUD. A fresh press reuses that finger index.
	if (TouchPositions.Remove(TouchId) > 0) { LastTwoFingerDistance = 0.f; }
	if (TouchPositions.IsEmpty()) { TouchGesture.Begin(TouchPos, FPlatformTime::Seconds()); }
	else { TouchGesture.Cancel(); }
	TouchPositions.Add(TouchId, TouchPos);
}

void APaxGalaxyPlayerController::OnTouchMoved(ETouchIndex::Type FingerIndex, FVector Location)
{
	const uint64 TouchId = static_cast<uint64>(FingerIndex);
	const FVector2D TouchPos(Location.X, Location.Y);
	FVector2D* PreviousPos = TouchPositions.Find(TouchId);
	if (!PreviousPos) { return; }
	const FVector2D Delta = TouchPos - *PreviousPos;
	*PreviousPos = TouchPos;
	const bool bCampaign = IsCampaignMode();
	const bool bAllowed = bCampaign ? AllowsCampaignOrderInput() : AllowsStrategicInput();
	if (!bAllowed || (bCampaign && IsCampaignTouchOverUi(TouchPos)))
	{
		TouchGesture.Cancel();
		LastTwoFingerDistance = 0.f;
		return;
	}

	if (TouchPositions.Num() >= 2)
	{
		auto First = TouchPositions.CreateConstIterator();
		auto Second = First;
		++Second;
		const float Distance = FVector2D::Distance(First.Value(), Second.Value());
		if (LastTwoFingerDistance > 0.f)
		{
			const float Zoom = (Distance - LastTwoFingerDistance) * TouchZoomSensitivity;
			if (ActiveBattleViewId > 0 && CampaignVisuals) { CampaignVisuals->ZoomBattle(Zoom); }
			else if (OrbitCamera) { OrbitCamera->Zoom(Zoom); }
		}
		LastTwoFingerDistance = Distance;
	}
	else if (TouchGesture.MoveTo(TouchPos))
	{
		if (ActiveBattleViewId > 0 && CampaignVisuals)
		{ CampaignVisuals->OrbitBattle(Delta.X * OrbitSensitivity, -Delta.Y * OrbitSensitivity); }
		else if (OrbitCamera) { OrbitCamera->Orbit(Delta.X * OrbitSensitivity, Delta.Y * OrbitSensitivity); }
	}
}

void APaxGalaxyPlayerController::OnTouchReleased(ETouchIndex::Type FingerIndex, FVector Location)
{
	if (TouchPositions.Remove(static_cast<uint64>(FingerIndex)) == 0) { return; }
	LastTwoFingerDistance = 0.f;
	if (!TouchPositions.IsEmpty()) { return; }
	const FVector2D TouchPos(Location.X, Location.Y);
	const EPaxTouchCommandResult Gesture = TouchGesture.ReleaseAt(TouchPos, FPlatformTime::Seconds());
	if (Gesture == EPaxTouchCommandResult::None) { return; }
	const bool bCampaign = IsCampaignMode();
	const bool bAllowed = bCampaign ? AllowsCampaignOrderInput() : AllowsStrategicInput();
	if (!bAllowed || (bCampaign && IsCampaignTouchOverUi(TouchPos))) { return; }
	if (bCampaign && Gesture == EPaxTouchCommandResult::Order)
	{
		IssueCampaignContextOrder(&TouchPos);
		return;
	}
	FVector RayOrigin, RayDirection;
	if (!DeprojectScreenPositionToWorld(Location.X, Location.Y, RayOrigin, RayDirection)) { return; }
	if (bCampaign && TryCampaignObjectSelection(RayOrigin, RayDirection, &TouchPos)) { return; }
	if (bCampaign && ActiveBattleViewId > 0)
	{
		SelectCampaignShips({});
		return;
	}
	if (Selection && AllowsStrategicInput()) { Selection->SelectAtWorldRay(RayOrigin, RayDirection); }
}
