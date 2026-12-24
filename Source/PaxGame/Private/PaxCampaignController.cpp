#include "PaxGalaxyPlayerController.h"

#include "Blueprint/UserWidget.h"
#include "Camera/CameraComponent.h"
#include "Components/PrimitiveComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StreamableManager.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "Misc/CoreDelegates.h"
#include "PaxAppShellWidget.h"
#include "PaxAssetLibrary.h"
#include "PaxCampaignFlow.h"
#include "PaxCampaignSubsystem.h"
#include "PaxCampaignVisualsActor.h"
#include "PaxGalaxyGameMode.h"
#include "PaxGalaxyMapActor.h"
#include "PaxOrbitCamera.h"
#include "PaxSelection.h"
#include "PaxShipPreviewActor.h"
#include "PaxSystemDetail.h"
#include "PaxFleetSelectionWidget.h"
#include "PaxCursorWidget.h"
#include "PaxFleetGlyphsActor.h"
#include "PaxHoloTableActor.h"
#include "PaxHoloSystemWidget.h"
#include "PaxTitleSceneActor.h"
#include "PaxGameUserSettings.h"
#include "PaxRenderPipeline.h"
#include "Components/DirectionalLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Framework/Application/SlateApplication.h"
#include "InputCoreTypes.h"
#include "Widgets/SWidget.h"

bool APaxGalaxyPlayerController::IsCampaignMode() const
{
	return PaxCampaignFlow::IsEnabled(GetWorld());
}

UPaxCampaignSubsystem* APaxGalaxyPlayerController::CampaignSession() const
{
	UGameInstance* Instance = GetGameInstance();
	return Instance ? Instance->GetSubsystem<UPaxCampaignSubsystem>() : nullptr;
}

void APaxGalaxyPlayerController::RegisterSoftwareCursors()
{
	if (bSoftwareCursorsRegistered || !IsLocalController()) { return; }
	UWorld* World=GetWorld();
	UGameViewportClient* Viewport=World?World->GetGameViewport():nullptr;
	if (!Viewport) { return; }
	for (EMouseCursor::Type Type: UPaxCursorWidget::ThemedCursorTypes())
	{
		UPaxCursorWidget* Cursor=CreateWidget<UPaxCursorWidget>(this,UPaxCursorWidget::StaticClass());
		if (!Cursor) { continue; }
		Cursor->SetCursorType(Type);
		Viewport->SetSoftwareCursorWidget(Type,Cursor);
		SoftwareCursorWidgets.Add(Cursor);
	}
	bSoftwareCursorsRegistered=SoftwareCursorWidgets.Num()>0;
	UE_LOG(LogTemp,Display,TEXT("PAX_SOFTWARE_CURSORS registered=%d"),SoftwareCursorWidgets.Num());
}

void APaxGalaxyPlayerController::UnregisterSoftwareCursors()
{
	if (!bSoftwareCursorsRegistered) { return; }
	if (UWorld* World=GetWorld())
	{
		if (UGameViewportClient* Viewport=World->GetGameViewport())
		{
			for (EMouseCursor::Type Type: UPaxCursorWidget::ThemedCursorTypes())
			{ Viewport->SetSoftwareCursorWidget(Type,static_cast<UUserWidget*>(nullptr)); }
		}
	}
	SoftwareCursorWidgets.Reset();
	bSoftwareCursorsRegistered=false;
}

void APaxGalaxyPlayerController::BeginPlay()
{
	Super::BeginPlay();
	if (IsLocalController()) { RegisterSoftwareCursors(); }
	if (!IsCampaignMode()) { return; }
	bAutoManageActiveCameraTarget = false;
	if (UPaxCampaignSubsystem* Session = CampaignSession())
	{
		if (IsLocalController())
		{
			Session->SetLocalEmpireId(CampaignEmpireId);
			Session->OnCampaignReplaced.RemoveAll(this);
			Session->OnCampaignChanged.RemoveAll(this);
			Session->OnCampaignReplaced.AddUObject(this, &ThisClass::HandleCampaignReplaced);
			Session->OnCampaignChanged.AddUObject(this, &ThisClass::RefreshCampaignPresentation);
			FCoreDelegates::ApplicationWillDeactivateDelegate.AddUObject(this, &ThisClass::SetCampaignAppActive, false);
			FCoreDelegates::ApplicationHasReactivatedDelegate.AddUObject(this, &ThisClass::SetCampaignAppActive, true);
			FCoreDelegates::ApplicationWillEnterBackgroundDelegate.AddUObject(this, &ThisClass::SetCampaignAppForegrounded, false);
			FCoreDelegates::ApplicationHasEnteredForegroundDelegate.AddUObject(this, &ThisClass::SetCampaignAppForegrounded, true);
			EnsureCampaignShell();
			if (Session->HasActiveGame() && Session->IsNetworkSynchronized()) { HandleCampaignReplaced(); }
		}
	}
}

void APaxGalaxyPlayerController::PlayerTick(float DeltaTime)
{
	Super::PlayerTick(DeltaTime);
	if (!IsCampaignMode()) { return; }
	PumpCampaignNetwork(DeltaTime); // The facade pumps remote server controllers, whose PlayerTick is not called.
	if (IsLocalController())
	{
		EnsureCampaignShell(); RefreshCampaignPresentation(); TickGamepadControls(DeltaTime); UpdateCampaignPointer();
		ApplyKeyboardCamera(DeltaTime);
		RefreshPhysicalSystemPreload();
		RefreshCampaignJumpPreview();
		RefreshCampaignRouteVisuals();
		if (IsEdgeScrollEnabledOnThisPlatform() && IsCampaignAppAcceptingInput()
			&& TouchPositions.IsEmpty() && !bOrbitHeld && !bPanHeld && !IsCampaignPointerOverUi()
			&& (ActiveBattleViewId > 0 || AllowsStrategicInput()))
		{
			float MouseX = 0.f, MouseY = 0.f; int32 SizeX = 0, SizeY = 0;
			if (GetMousePosition(MouseX, MouseY))
			{
				GetViewportSize(SizeX, SizeY);
				if (SizeX > 0 && SizeY > 0) { ApplyEdgeScroll(DeltaTime, FVector2D(MouseX, MouseY), FVector2D(SizeX, SizeY)); }
			}
		}
		if (FollowedPlanetId && OrbitCamera && MapActor)
		{
			FVector Position;
			if (MapActor->GetPlanetPosition(FollowedPlanetId,Position)) { OrbitCamera->FollowTarget(Position); }
			else { FollowedPlanetId = 0; }
		}
	}
}

bool APaxGalaxyPlayerController::HasEditableKeyboardFocus() const
{
	if (!FSlateApplication::IsInitialized()) { return false; }
	for (TSharedPtr<SWidget> Widget = FSlateApplication::Get().GetKeyboardFocusedWidget(); Widget; Widget = Widget->GetParentWidget())
	{
		const FName Type = Widget->GetType();
		if (Type == TEXT("SEditableText") || Type == TEXT("SEditableTextBox")
			|| Type == TEXT("SMultiLineEditableText") || Type == TEXT("SMultiLineEditableTextBox")) { return true; }
	}
	return false;
}

FVector2D APaxGalaxyPlayerController::ComputeKeyboardPanDirection(bool bLeft, bool bRight, bool bUp, bool bDown)
{
	const FVector2D Direction((bRight ? 1.0 : 0.0) - (bLeft ? 1.0 : 0.0), (bUp ? 1.0 : 0.0) - (bDown ? 1.0 : 0.0));
	return Direction.IsNearlyZero() ? Direction : Direction.GetSafeNormal();
}

void APaxGalaxyPlayerController::OnCameraPanLeft() { NudgeKeyboardPan(FVector2D(-1.0, 0.0)); }
void APaxGalaxyPlayerController::OnCameraPanRight() { NudgeKeyboardPan(FVector2D(1.0, 0.0)); }
void APaxGalaxyPlayerController::OnCameraPanUp() { NudgeKeyboardPan(FVector2D(0.0, 1.0)); }
void APaxGalaxyPlayerController::OnCameraPanDown() { NudgeKeyboardPan(FVector2D(0.0, -1.0)); }
void APaxGalaxyPlayerController::OnCameraZoomIn() { NudgeKeyboardZoom(1.f); }
void APaxGalaxyPlayerController::OnCameraZoomOut() { NudgeKeyboardZoom(-1.f); }

void APaxGalaxyPlayerController::NudgeKeyboardPan(const FVector2D& Direction)
{
	if (!IsLocalController() || !IsCampaignAppAcceptingInput() || HasEditableKeyboardFocus()) { return; }
	const bool bMapInput = IsCampaignMode() ? (AllowsStrategicInput() || (ActiveBattleViewId > 0 && AllowsCampaignOrderInput())) : AllowsStrategicInput();
	if (!bMapInput) { return; }
	int32 SizeX = 0, SizeY = 0;
	GetViewportSize(SizeX, SizeY);
	if (SizeX <= 0 || SizeY <= 0) { return; }
	FollowedPlanetId = 0;
	const double Nudge = double(KeyboardPanNudgePixels) * FMath::Clamp(double(SizeY) / 1080.0, 0.6, 1.5);
	ApplyPanPixels(Direction.GetSafeNormal() * Nudge, FVector2D(SizeX, SizeY));
}

void APaxGalaxyPlayerController::NudgeKeyboardZoom(float Direction)
{
	if (!IsLocalController() || !IsCampaignAppAcceptingInput() || HasEditableKeyboardFocus()) { return; }
	const bool bMapInput = IsCampaignMode() ? (AllowsStrategicInput() || (ActiveBattleViewId > 0 && AllowsCampaignOrderInput())) : AllowsStrategicInput();
	if (!bMapInput) { return; }
	if (ActiveBattleViewId > 0 && CampaignVisuals) { CampaignVisuals->ZoomBattle(Direction); }
	else if (OrbitCamera)
	{
		if (IsCampaignMode()) { OrbitCamera->SmoothZoom(Direction); } else { OrbitCamera->Zoom(Direction); }
	}
	else { return; }
	// A held key repeats through ApplyKeyboardCamera after one repeat interval.
	KeyboardZoomHoldSeconds = 0.0001f;
}

bool APaxGalaxyPlayerController::ApplyKeyboardCamera(float DeltaSeconds)
{
	if (!IsLocalController() || !IsCampaignAppAcceptingInput() || !FMath::IsFinite(DeltaSeconds) || DeltaSeconds <= 0.f) { return false; }
	if (HasEditableKeyboardFocus()) { KeyboardZoomHoldSeconds = 0.f; return false; }
	const bool bMapInput = IsCampaignMode() ? (AllowsStrategicInput() || (ActiveBattleViewId > 0 && AllowsCampaignOrderInput())) : AllowsStrategicInput();
	if (!bMapInput) { KeyboardZoomHoldSeconds = 0.f; return false; }
	bool bAny = false;
	const bool bZoomIn = IsInputKeyDown(EKeys::Add) || IsInputKeyDown(EKeys::Equals);
	const bool bZoomOut = IsInputKeyDown(EKeys::Subtract) || IsInputKeyDown(EKeys::Hyphen);
	if (bZoomIn == bZoomOut) { KeyboardZoomHoldSeconds = 0.f; }
	else
	{
		const bool bFirst = KeyboardZoomHoldSeconds <= 0.f;
		const float Previous = KeyboardZoomHoldSeconds;
		KeyboardZoomHoldSeconds += DeltaSeconds;
		if (bFirst || FMath::FloorToInt(Previous / KeyboardZoomRepeatSeconds) < FMath::FloorToInt(KeyboardZoomHoldSeconds / KeyboardZoomRepeatSeconds))
		{
			const float Direction = bZoomIn ? 1.f : -1.f;
			if (ActiveBattleViewId > 0 && CampaignVisuals) { CampaignVisuals->ZoomBattle(Direction); bAny = true; }
			else if (OrbitCamera)
			{
				if (IsCampaignMode()) { OrbitCamera->SmoothZoom(Direction); } else { OrbitCamera->Zoom(Direction); }
				bAny = true;
			}
		}
	}
	const FVector2D Pan = ComputeKeyboardPanDirection(
		IsInputKeyDown(EKeys::A) || IsInputKeyDown(EKeys::Left),
		IsInputKeyDown(EKeys::D) || IsInputKeyDown(EKeys::Right),
		IsInputKeyDown(EKeys::W) || IsInputKeyDown(EKeys::Up),
		IsInputKeyDown(EKeys::S) || IsInputKeyDown(EKeys::Down));
	if (!Pan.IsNearlyZero())
	{
		int32 SizeX = 0, SizeY = 0;
		GetViewportSize(SizeX, SizeY);
		if (SizeX > 0 && SizeY > 0)
		{
			FollowedPlanetId = 0;
			const double Pixels = double(PanPixelsPerSecond) * double(DeltaSeconds);
			if (ApplyPanPixels(Pan * Pixels, FVector2D(SizeX, SizeY))) { bAny = true; }
		}
	}
	return bAny;
}

void APaxGalaxyPlayerController::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	if (IsLocalController()) { UnregisterSoftwareCursors(); }
	ResetPhysicalSystemPreload();
	FCoreDelegates::ApplicationWillDeactivateDelegate.RemoveAll(this);
	FCoreDelegates::ApplicationHasReactivatedDelegate.RemoveAll(this);
	FCoreDelegates::ApplicationWillEnterBackgroundDelegate.RemoveAll(this);
	FCoreDelegates::ApplicationHasEnteredForegroundDelegate.RemoveAll(this);
	SetSceneRigTranslucencyMuted(false);
	if (UPaxCampaignSubsystem* Session = CampaignSession())
	{
		Session->OnCampaignChanged.RemoveAll(this);
		Session->OnCampaignReplaced.RemoveAll(this);
	}
	if (Selection) { Selection->OnSystemSelected.RemoveAll(this); }
	ResetLocalCampaignGestures();
	if (FleetSelectionHud) { FleetSelectionHud->RemoveFromParent(); FleetSelectionHud = nullptr; }
	if (AppShell)
	{
		AppShell->OnScreenChanged.RemoveAll(this);
		AppShell->OnDraftDesignChanged.RemoveAll(this);
		AppShell->OnPreviewInteraction.RemoveAll(this);
		AppShell->OnInspectorShipSelected.RemoveAll(this);
		AppShell->OnFleetGroupRequested.RemoveAll(this);
		AppShell->RemoveFromParent();
		AppShell = nullptr;
	}
	if (IsValid(ShipPreview)) { ShipPreview->Destroy(); ShipPreview = nullptr; }
	if (IsValid(CampaignVisuals)) { CampaignVisuals->Destroy(); CampaignVisuals = nullptr; }
	if (IsValid(FleetGlyphs)) { FleetGlyphs->Destroy(); FleetGlyphs = nullptr; }
	if (auto* Holo=BoundHoloSystem.Get())
	{ Holo->OnCameraPreset.RemoveAll(this);Holo->OnPlanetFocus.RemoveAll(this);Holo->OnLayersChanged.RemoveAll(this); }
	BoundHoloSystem.Reset();
	if (IsValid(HoloTable)) {HoloTable->Destroy();HoloTable=nullptr;}
	if (IsValid(TitleScene)) {TitleScene->Destroy();TitleScene=nullptr;}
	PreviousFrontEndViewTarget.Reset();
	PresentationPipeline.Reset();
	Super::EndPlay(EndPlayReason);
}

void APaxGalaxyPlayerController::EnsureCampaignShell()
{
	if (!IsCampaignMode() || !IsLocalController() || GetLocalPlayer() == nullptr || IsValid(AppShell)) { return; }
	UPaxCampaignSubsystem* Session = CampaignSession();
	if (!Session) { return; }
	AppShell = CreateWidget<UPaxAppShellWidget>(this, UPaxAppShellWidget::StaticClass());
	if (!AppShell) { return; }
	AppShell->OnScreenChanged.AddUObject(this, &ThisClass::HandleCampaignScreen);
	AppShell->OnDraftDesignChanged.AddUObject(this, &ThisClass::HandleDraftChanged);
	AppShell->OnPreviewInteraction.AddUObject(this, &ThisClass::HandlePreviewInteraction);
	AppShell->OnInspectorShipSelected.AddUObject(this, &ThisClass::HandleCampaignInspectorSelection);
	AppShell->OnFleetGroupRequested.AddUObject(this, &ThisClass::RequestCampaignFleetGroup);
	AppShell->OnSystemFocusRequested.AddWeakLambda(this,[this](int32 SystemId)
	{
		if(!AllowsStrategicInput()||!IsValid(MapActor)||!IsValid(Selection)
			||!MapActor->GetStarSystemIds().Contains(SystemId)){return;}
		Selection->SelectAtWorldPosition(MapActor->FindStarPositionById(SystemId));
		FocusSelectedSystem();
		RefreshCampaignPresentation();
	});
	AppShell->BindCampaign(Session);
	AppShell->AddToViewport(20);
	FleetSelectionHud = CreateWidget<UPaxFleetSelectionWidget>(this, UPaxFleetSelectionWidget::StaticClass());
	if (FleetSelectionHud) { FleetSelectionHud->AddToViewport(21); FleetSelectionHud->SetVisibility(ESlateVisibility::HitTestInvisible); }
	LastCampaignScreen = EPaxAppScreen::Title;
	AppShell->ShowScreen(Session->IsNetworkClient() && !Session->IsNetworkSynchronized()
		? EPaxAppScreen::Multiplayer : EPaxAppScreen::Title);
}

void APaxGalaxyPlayerController::HandleCampaignReplaced()
{
	if (!IsCampaignMode() || !IsLocalController()) { return; }
	PendingCampaignMapDestination.Reset();
	ResetPhysicalSystemPreload();
	UPaxCampaignSubsystem* Session = CampaignSession();
	if (!Session || !Session->HasActiveGame() || !Session->IsNetworkSynchronized()) { RefreshCampaignPresentation(); return; }
	EnsureCampaignShell();
	ClearCampaignSelection();
	if (Selection) { Selection->ClearSelection(); Selection->OnSystemSelected.RemoveAll(this); }
	if (MapActor) { MapActor->UpdateSystemDetail(-1, BIG_NUMBER); }
	const FPaxCampaignState& State = Session->GetCampaign()->GetState();
	APaxGalaxyCameraRig* Rig = nullptr;
	UPaxSelectionComponent* NewSelection = nullptr;
	MapActor = APaxGalaxyGameMode::SpawnGalaxy(GetWorld(), State.Setup.Seed, State.Setup.SystemCount, Rig, NewSelection);
	SetOrbitCamera(Rig ? Rig->GetOrbitComponent() : nullptr);
	SetSelection(NewSelection);
	LastCampaignSystemId = 0;
	ActiveBattleViewId = 0;
	if (MapActor) { MapActor->BindCampaign(Session); MapActor->SetActorHiddenInGame(false); }
	if (Selection) { Selection->OnSystemSelected.AddUObject(this, &ThisClass::HandleCampaignSystemSelected); }
	if (!IsValid(CampaignVisuals))
	{
		FActorSpawnParameters Params; Params.Owner = this; Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		CampaignVisuals = GetWorld()->SpawnActor<APaxCampaignVisualsActor>(Params);
	}
	// Bind explicitly resets generations even when the same subsystem/map pointers are reused.
	if (CampaignVisuals) { CampaignVisuals->BindCampaign(Session, MapActor); CampaignVisuals->SetBattleView(0); }
	if (!IsValid(FleetGlyphs))
	{
		FActorSpawnParameters Params;Params.Owner=this;Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		FleetGlyphs=GetWorld()->SpawnActor<APaxFleetGlyphsActor>(Params);
	}
	if (FleetGlyphs) { FleetGlyphs->BindCampaign(Session,MapActor); }
	if (HoloTable) {HoloTable->BindCampaign(Session,MapActor,CampaignVisuals,OrbitCamera);}
	if (ShipPreview) { ShipPreview->SetPreviewActive(false); }
	if (Rig) { SetViewTarget(Rig); }
	if (AppShell)
	{
		AppShell->ShowScreen(EPaxAppScreen::Galaxy);
		for (const FPaxCampaignPlanet& Planet : State.Planets)
		{
			if (Planet.OwnerEmpireId == Session->GetPlayerEmpireId())
			{
				AppShell->SelectSystem(Planet.SystemId);
				if (Selection && MapActor) { Selection->SelectAtWorldPosition(MapActor->FindStarPositionById(Planet.SystemId)); }
				break;
			}
		}
	}
	// Loading a completed campaign resets the camera even while its result blocks map input.
	if (Session->HasEnded()) { FrameGalaxyOverview(); }
	else { ShowGalaxyOverview(); }
	RefreshCampaignPresentation();
}

void APaxGalaxyPlayerController::ResetPhysicalSystemPreload()
{
	if (PhysicalSystemPreload) PhysicalSystemPreload->CancelHandle();
	PhysicalSystemPreload.Reset();
	PreloadedSystemId = 0;
}

void APaxGalaxyPlayerController::RefreshPhysicalSystemPreload()
{
	const auto* Session = CampaignSession();
	const bool bCanRetain = Session && Session->HasActiveGame() && Session->IsNetworkSynchronized()
		&& AppShell && !AppShell->IsFrontEndPresentationActive() && AppShell->GetScreen() >= EPaxAppScreen::Galaxy
		&& MapActor && MapActor->IsPhysicalSystemModel();
	const int32 SelectedSystemId = bCanRetain ? AppShell->GetSelectedSystemId() : 0;
	if (SelectedSystemId == PreloadedSystemId) return;

	ResetPhysicalSystemPreload();
	if (SelectedSystemId <= 0 || !bCampaignAppForegrounded || AppShell->GetScreen() != EPaxAppScreen::Galaxy) return;
	PreloadedSystemId = SelectedSystemId;
	PhysicalSystemPreload = UPaxAssetLibrary::RequestPhysicalSystemAssets(*Session->GetCampaign(), SelectedSystemId);
}

void APaxGalaxyPlayerController::ResetLocalCampaignGestures()
{
	CancelCampaignSelection();
	bOrbitHeld = bPanHeld = false;
	ContextGesture.Cancel();
	TouchGesture.Cancel();
	TouchPositions.Reset();
	LastTwoFingerDistance = 0.f;
}

void APaxGalaxyPlayerController::SetCampaignAppActive(bool bActive)
{
	bCampaignAppActive = bActive;
	ResetLocalCampaignGestures();
}

void APaxGalaxyPlayerController::SetCampaignAppForegrounded(bool bForegrounded)
{
	bCampaignAppForegrounded = bForegrounded;
	ResetLocalCampaignGestures();
}

void APaxGalaxyPlayerController::HandleCampaignScreen(EPaxAppScreen Screen)
{
	if (!AppShell || !IsLocalController()) { return; }
	const TOptional<int32> MapDestination = PendingCampaignMapDestination;
	PendingCampaignMapDestination.Reset();
	LastCampaignScreen = Screen;
	FollowedPlanetId = 0;
	ResetLocalCampaignGestures();
	bShowMouseCursor = true;
	if (Screen >= EPaxAppScreen::Galaxy)
	{
		FInputModeGameAndUI Input; Input.SetHideCursorDuringCapture(false); Input.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		SetInputMode(Input);
	}
	else
	{
		FInputModeUIOnly Input; Input.SetWidgetToFocus(AppShell->TakeWidget()); Input.SetLockMouseToViewportBehavior(EMouseLockMode::DoNotLock);
		SetInputMode(Input);
	}
	if (ShipPreview) { ShipPreview->SetPreviewActive(AppShell->WantsShipPreview()); }
	if (AppShell->WantsShipPreview()) { HandleDraftChanged(); }
	const bool bPlanetScreen = Screen == EPaxAppScreen::Planet;
	const auto* PlanetSession = bPlanetScreen && MapActor && MapActor->IsPhysicalSystemModel() ? CampaignSession() : nullptr;
	const auto* PhysicalPlanet = PlanetSession && PlanetSession->HasActiveGame()
		? PlanetSession->GetCampaign()->FindPlanet(AppShell->GetSelectedPlanetId()) : nullptr;
	if ((bPlanetScreen || Screen == EPaxAppScreen::Fleet) && Selection && MapActor)
	{
		const int32 SystemId = AppShell->GetSelectedSystemId();
		if (MapActor->GetStarSystemIds().Contains(SystemId))
		{
			Selection->SelectAtWorldPosition(MapActor->FindStarPositionById(SystemId));
			// Physical planet inspection enters its system directly and takes off from the current camera.
			if (!PhysicalPlanet || PhysicalPlanet->bDestroyed) { FocusSelectedSystem(); }
		}
	}
	if (Screen == EPaxAppScreen::Galaxy && MapDestination.IsSet() && AllowsStrategicInput())
	{
		// Front-end pages hide the map. The detail builder only runs once it is visible.
		if (MapActor && MapActor->IsHidden()) { MapActor->SetActorHiddenInGame(false); }
		if (MapDestination.GetValue() == 0) { FrameGalaxyOverview(); }
		else { ApplyCampaignSystemFocus(MapDestination.GetValue()); }
	}
	RefreshCampaignPresentation();
	if (bPlanetScreen) { FocusCampaignPlanet(AppShell->GetSelectedPlanetId()); }
	UpdateCampaignSelectionDisplay();
}

void APaxGalaxyPlayerController::RefreshCampaignPresentation()
{
	if (!IsCampaignMode() || !IsLocalController()) { return; }
	RefreshFrontEndPresentation();
	UPaxCampaignSubsystem* Session = CampaignSession();
	if (!Session) { return; }
	const bool bReady = Session->HasActiveGame() && Session->IsNetworkSynchronized();
	const bool bWorldVisible = bReady && AppShell && !AppShell->IsFrontEndPresentationActive() && AppShell->GetScreen() >= EPaxAppScreen::Galaxy;
	const FPaxCampaign* Domain = bReady ? Session->GetCampaign() : nullptr;
	const FPaxCampaignBattle* Battle = bWorldVisible && AppShell->GetScreen() == EPaxAppScreen::Battle
		? Domain->FindBattle(AppShell->GetSelectedBattleId()) : nullptr;
	const int32 DesiredBattleId = Battle && Battle->bActive ? Battle->Id : 0;
	const bool bStrategicMapVisible = bWorldVisible && DesiredBattleId==0;
	SetSceneRigTranslucencyMuted((AppShell&&AppShell->IsFrontEndPresentationActive())
		||(bWorldVisible&&MapActor&&MapActor->IsPhysicalSystemModel()&&MapActor->GetFocusedSystemId()>0));
	if (!PresentationPipeline.IsValid())
	{
		if (TActorIterator<APaxRenderPipelineActor> It(GetWorld()); It) { PresentationPipeline = *It; }
	}
	if (auto* Pipeline=PresentationPipeline.Get())
	{
		const bool Physical=bWorldVisible&&MapActor&&MapActor->IsPhysicalSystemModel()&&OrbitCamera;
		Pipeline->FrameBackdrop(Physical?OrbitCamera->GetTarget():FVector::ZeroVector,Physical?OrbitCamera->GetDistance():110000.);
	}
	RefreshHoloPresentation();
	if (MapActor)
	{
		if (MapActor->IsHidden()!=!bStrategicMapVisible) { MapActor->SetActorHiddenInGame(!bStrategicMapVisible); }
		if (MapActor->GetActorEnableCollision()!=(DesiredBattleId==0)) { MapActor->SetActorEnableCollision(DesiredBattleId==0); }
		if (auto* Detail=MapActor->GetSystemDetail())
		{
			int32 InspectPlanet=0;
			if (bStrategicMapVisible && AppShell->GetScreen()==EPaxAppScreen::Planet && MapActor->IsPhysicalSystemModel()
				&& OrbitCamera && !MapActor->ShouldShowSystemGuides())
			{
				const int32 Target=AppShell->GetSelectedPlanetId();
				FTransform Surface;
				double Radius=0.;
				// Keep system context during transit to a different body.
				if (Detail->GetPlanetSurfaceFrame(Target,Surface,Radius)
					&& FVector::DistSquared(Surface.GetLocation(),OrbitCamera->GetTarget())<=FMath::Square(Radius))
				{
					InspectPlanet=Target;
				}
			}
			Detail->SetPlanetInspection(InspectPlanet);
		}
	}
	if (bReady && AppShell && MapActor && Selection)
	{
		const int32 SystemId = AppShell->GetSelectedSystemId();
		if (SystemId != LastCampaignSystemId && MapActor->GetStarSystemIds().Contains(SystemId))
		{
			LastCampaignSystemId = SystemId;
			Selection->SelectAtWorldPosition(MapActor->FindStarPositionById(SystemId));
		}
	}
	if (Selection)
	{
		if (auto* Ring=Selection->GetSelectionRing(); IsValid(Ring)&&Ring->IsHidden()!=!bStrategicMapVisible)
		{Ring->SetActorHiddenInGame(!bStrategicMapVisible);}
	}
	if (!bReady)
	{
		if (ShipPreview) { ShipPreview->SetPreviewActive(false); }
		if (CampaignVisuals) { CampaignVisuals->SetActorHiddenInGame(true); CampaignVisuals->SetBattleView(0); }
		if (FleetGlyphs) { FleetGlyphs->SetOverviewVisible(false); FleetGlyphs->SetSystemVisible(false); }
		if (ActiveBattleViewId && OrbitCamera && GetViewTarget() == CampaignVisuals) { SetViewTarget(OrbitCamera->GetOwner()); }
		ActiveBattleViewId = 0;
		return;
	}
	if (!CampaignVisuals) { return; }
	CampaignVisuals->SetActorHiddenInGame(!bWorldVisible);
	if (FleetGlyphs)
	{
		const bool bOrderView=DesiredBattleId==0 && AppShell && AppShell->AllowsOrderInput() && MapActor;
		FleetGlyphs->SetOverviewVisible(bOrderView && MapActor->GetFocusedSystemId()<=0);
		FleetGlyphs->SetSystemVisible(bOrderView && Domain->GetState().Setup.bExpandedCatalog && MapActor->GetFocusedSystemId()>0);
	}
	// A renderer cut (for example an observer transition) can invalidate the
	// lens while the UI still selects the same battle. The cached ID alone
	// cannot prove that the requested presentation camera is still owned.
	const bool bBattleLensLost=DesiredBattleId>0&&(!CampaignVisuals->GetBattleCamera()
		||!CampaignVisuals->GetBattleCamera()->IsActive()||GetViewTarget()!=CampaignVisuals);
	if (DesiredBattleId != ActiveBattleViewId || bBattleLensLost)
	{
		ActiveBattleViewId = DesiredBattleId;
		CampaignVisuals->SetBattleView(DesiredBattleId);
		if (DesiredBattleId && CampaignVisuals->GetBattleCamera() && CampaignVisuals->GetBattleCamera()->IsActive()) { SetViewTarget(CampaignVisuals); }
		else if (OrbitCamera && GetViewTarget() == CampaignVisuals) { SetViewTarget(OrbitCamera->GetOwner()); }
	}
	// The orders panel is drawn over the world, so the battle lens has to reserve
	// its width. Re-evaluated every tick to follow live viewport resizes.
	if (DesiredBattleId>0 && AppShell && AppShell->GetScreen()==EPaxAppScreen::Battle)
	{
		CampaignVisuals->SetBattleViewportInsets(AppShell->GetBattleViewportLeftInsetFraction(),
			AppShell->GetBattleViewportRightInsetFraction());
	}
	else { CampaignVisuals->SetBattleViewportInsets(0.f,0.f); }
}

void APaxGalaxyPlayerController::RefreshFrontEndPresentation()
{
	const bool bActive=AppShell&&AppShell->IsFrontEndPresentationActive();
	const UPaxGameUserSettings* Settings=UPaxGameUserSettings::GetPaxSettings();
	if (bActive&&!IsValid(TitleScene)&&GetWorld())
	{
		FActorSpawnParameters Params;Params.Owner=this;Params.SpawnCollisionHandlingOverride=ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		TitleScene=GetWorld()->SpawnActor<APaxTitleSceneActor>(APaxTitleSceneActor::StaticClass(),FVector(0.,0.,-500000.),FRotator::ZeroRotator,Params);
	}
	if (!IsValid(TitleScene)) {if (AppShell) {AppShell->SetTitleSceneVisible(false);} return;}
	if (bActive)
	{
		if (!TitleScene->IsPresentationActive()) {PreviousFrontEndViewTarget=GetViewTarget();}
		TitleScene->SetPresentationActive(true,Settings&&Settings->GetReducedMenuMotion());
		if (GetViewTarget()!=TitleScene) {SetViewTarget(TitleScene);}
		AppShell->SetTitleSceneVisible(GetViewTarget()==TitleScene&&TitleScene->HasOrbitalScene());
	}
	else if (TitleScene->IsPresentationActive())
	{
		if (AppShell) {AppShell->SetTitleSceneVisible(false);}
		TitleScene->SetPresentationActive(false);
		if (GetViewTarget()==TitleScene)
		{
			if (OrbitCamera&&IsValid(OrbitCamera->GetOwner())) {SetViewTarget(OrbitCamera->GetOwner());}
			else if (PreviousFrontEndViewTarget.IsValid()&&PreviousFrontEndViewTarget.Get()!=TitleScene) {SetViewTarget(PreviousFrontEndViewTarget.Get());}
		}
		PreviousFrontEndViewTarget.Reset();
	}
}

void APaxGalaxyPlayerController::SetSceneRigTranslucencyMuted(bool bMuted)
{
	if (bMuted==bSceneRigTranslucencyMuted&&(!bMuted||!SceneRigTranslucency.IsEmpty())) {return;}
	bSceneRigTranslucencyMuted=bMuted;
	if (!bMuted)
	{
		for (const auto& Saved:SceneRigTranslucency)
		{if (auto* Light=Saved.Key.Get()) {Light->SetAffectTranslucentLighting(Saved.Value);}}
		SceneRigTranslucency.Reset();return;
	}
	if (!GetWorld()) {return;}
	// Deferred translucent cloud lighting cannot isolate primitive lighting
	// channels. Temporarily exclude only our tagged three-light presentation rig;
	// keep each original flag and leave title/preview lights and assets alone.
	for (TActorIterator<ADirectionalLight> It(GetWorld());It;++It)
	{
		if (!It->Tags.Contains(FName(TEXT("PaxLighting.Rig")))) {continue;}
		TInlineComponentArray<UDirectionalLightComponent*> Lights;
		It->GetComponents(Lights);
		for (auto* Light:Lights)
		{
			if (!IsValid(Light)) {continue;}
			SceneRigTranslucency.Emplace(TWeakObjectPtr<ULightComponent>(Light),bool(Light->bAffectTranslucentLighting));
			Light->SetAffectTranslucentLighting(false);
		}
	}
}

void APaxGalaxyPlayerController::HandleDraftChanged()
{
	if (!IsCampaignMode() || !IsLocalController() || !AppShell || !AppShell->WantsShipPreview()) { return; }
	UPaxCampaignSubsystem* Session = CampaignSession();
	if (!Session || !Session->HasActiveGame() || !Session->IsNetworkSynchronized()) { return; }
	if (!IsValid(ShipPreview)) { ShipPreview = APaxShipPreviewActor::SpawnFor(GetWorld(), this); }
	if (!ShipPreview) { return; }
	const FPaxCampaignDesign& Draft = AppShell->GetDraftDesign();
	TArray<int32> Modules; for (int32 Id : Draft.ModuleIds) { Modules.Add(Id); }
	const FLinearColor Accent = Session->GetPlayerEmpireId() == 0 ? FLinearColor(.21f,.78f,1.f) : FLinearColor(1.f,.42f,.16f);
	if (ShipPreview->SetDesign(Draft.HullId, Draft.CoreId, Modules, Accent)) { AppShell->SetShipPreview(ShipPreview->GetRenderTarget()); }
	ShipPreview->SetPreviewActive(true);
}

void APaxGalaxyPlayerController::HandlePreviewInteraction(float YawDelta, float ZoomDelta)
{
	if (AppShell && AppShell->WantsShipPreview() && ShipPreview)
	{
		if (!FMath::IsNearlyZero(YawDelta)) { ShipPreview->RotatePreview(YawDelta); }
		if (!FMath::IsNearlyZero(ZoomDelta)) { ShipPreview->ZoomPreview(ZoomDelta); }
	}
}

bool APaxGalaxyPlayerController::TryCampaignObjectSelection(const FVector& RayOrigin, const FVector& RayDirection, const FVector2D* TouchPosition)
{
	if (!AllowsCampaignOrderInput() || !AppShell || !GetWorld()
        || (TouchPosition ? IsCampaignTouchOverUi(*TouchPosition) : IsCampaignPointerOverUi())) { return false; }
	float MouseX=0.f,MouseY=0.f;
	const FVector2D Screen=TouchPosition?*TouchPosition:(GetMousePosition(MouseX,MouseY)?FVector2D(MouseX,MouseY):FVector2D(-1,-1));
	if(const int32 Card=FindCampaignShipCalloutAtScreenPosition(Screen);Card>0)
	{
		const auto* Session=CampaignSession();const auto* Ship=Session->GetCampaign()->FindShip(Card);
		if(!TouchPosition||(Ship&&Ship->OwnerEmpireId==Session->GetPlayerEmpireId()))SelectCampaignShips({Card});
		return true;
	}
	FHitResult Hit; FCollisionQueryParams Params; Params.bTraceComplex = true;
    const bool Physical=MapActor&&MapActor->IsPhysicalSystemModel()&&MapActor->GetFocusedSystemId()>0&&ActiveBattleViewId<=0;
    const double Distance=Physical?FMath::Max(500000.,MapActor->GetSystemViewRadius()*12.):500000.;
    const bool HitObject=GetWorld()->LineTraceSingleByChannel(Hit, RayOrigin, RayOrigin + RayDirection.GetSafeNormal()*Distance, ECC_Visibility, Params);
    int32 FleetNumber=0;TArray<int32> FleetShips;
    if(HitObject&&FleetGlyphs&&FleetGlyphs->ResolveFleetHit(Hit.GetComponent(),FleetNumber,FleetShips))
    {SelectCampaignShips(FleetShips);AppShell->SetSelectedFleetNumber(FleetNumber);return true;}
	if (HitObject&&CampaignVisuals)
	{
		const int32 ShipId = CampaignVisuals->GetShipIdForComponent(Hit.GetComponent());
		if (ShipId > 0)
		{
			const auto* Session = CampaignSession();
			const auto* Ship = Session->GetCampaign()->FindShip(ShipId);
			if (!TouchPosition || (Ship && Ship->OwnerEmpireId == Session->GetPlayerEmpireId()))
			{ SelectCampaignShips({ShipId}); }
			return true;
		}
	}
	if (HitObject&&MapActor && MapActor->GetSystemDetail())
	{
		const int32 PlanetId = MapActor->GetSystemDetail()->GetPlanetIdForComponent(Hit.GetComponent());
		if (PlanetId > 0)
		{
			const int32 Nearby=Physical && TouchPosition ? FindCampaignShipNearScreenPosition(*TouchPosition) : 0;
			if (Nearby>0 && ShipProjectsInFrontOfPlanet(Nearby,PlanetId,RayOrigin,RayDirection))
			{
				const auto* Session=CampaignSession();
				const auto* Ship=Session->GetCampaign()->FindShip(Nearby);
				if (Ship && Ship->OwnerEmpireId==Session->GetPlayerEmpireId()) { SelectCampaignShips({Nearby}); }
				return true;
			}
			AppShell->ShowPlanet(PlanetId);
			return true;
		}
	}
    int32 StarSystem = HitObject && MapActor ? MapActor->GetSystemForStarComponent(Hit.GetComponent(), Hit.Item) : 0;
    if (StarSystem <= 0 && !Physical && ActiveBattleViewId <= 0 && MapActor && AppShell->GetScreen() == EPaxAppScreen::Galaxy)
    { StarSystem = MapActor->PickStarSystemAtScreenPosition(Screen); }
    if (StarSystem > 0 && AllowsStrategicInput())
    {
        FocusCampaignStar(StarSystem);
        return true;
    }
    if (TouchPosition)
    {
        const int32 LinkedSystem = HitObject && MapActor ? MapActor->GetLinkedSystemForComponent(Hit.GetComponent()) : 0;
        if (LinkedSystem > 0 && AllowsStrategicInput())
        {
            AppShell->SelectSystem(LinkedSystem);
            if (Selection) { Selection->SelectAtWorldPosition(MapActor->FindStarPositionById(LinkedSystem)); }
            FocusSelectedSystem();
            return true;
        }
        const auto* Session = CampaignSession();
        const auto* Ship = Session->GetCampaign()->FindShip(FindCampaignShipNearScreenPosition(*TouchPosition));
        int32 PlanetId=0;
        bool Star=false;
        if(Physical) {MapActor->PickSystemBody(RayOrigin,RayDirection,PlanetId,Star);}
        if (Ship && Ship->OwnerEmpireId == Session->GetPlayerEmpireId() && !Star
            && (!PlanetId || ShipProjectsInFrontOfPlanet(Ship->Id,PlanetId,RayOrigin,RayDirection)))
        {
            SelectCampaignShips({Ship->Id});
            return true;
        }
    }
    if(Physical)
    {
        int32 PlanetId=0;bool Star=false;
        if(MapActor->PickSystemBody(RayOrigin,RayDirection,PlanetId,Star))
        {
            if(PlanetId>0) {AppShell->ShowPlanet(PlanetId);return true;}
            if(Star && AllowsStrategicInput())
            {
                FocusCampaignStar(MapActor->GetFocusedSystemId());
                return true;
            }
        }
    }
	return false;
}

void APaxGalaxyPlayerController::HandleCampaignSystemSelected(int32 SystemId)
{
	if (AppShell && SystemId > 0) { LastCampaignSystemId = SystemId; AppShell->SelectSystem(SystemId); }
	else if (AppShell) { LastCampaignSystemId = AppShell->GetSelectedSystemId(); }
}

bool APaxGalaxyPlayerController::AllowsStrategicInput() const
{
	if (!IsCampaignMode()) { return true; }
	const UPaxCampaignSubsystem* Session = CampaignSession();
	return IsCampaignAppAcceptingInput() && IsLocalController() && Session && Session->HasActiveGame()
		&& Session->IsNetworkSynchronized() && AppShell && AppShell->AllowsMapInput();
}

void APaxGalaxyPlayerController::OnCampaignMenu()
{
	if (!IsCampaignMode() || !IsLocalController()) { return; }
	if (bCampaignRoutePlanning) { CancelCampaignRoutePlan(); return; }
	EnsureCampaignShell();
	if (!AppShell || AppShell->DismissCampaignOutcomeIfOpen()) { return; }
	const UPaxCampaignSubsystem* Session = CampaignSession();
	AppShell->ShowScreen(AppShell->GetScreen() < EPaxAppScreen::Galaxy && Session && Session->HasActiveGame() && Session->IsNetworkSynchronized()
		? EPaxAppScreen::Galaxy : EPaxAppScreen::Title);
}

void APaxGalaxyPlayerController::OnCampaignPause()
{
	if (IsCampaignMode() && AppShell) { AppShell->ToggleCampaignPause(); }
}

void APaxGalaxyPlayerController::RequestCampaignHome()
{
	const UPaxCampaignSubsystem* Session = CampaignSession();
	if (!IsCampaignMode() || !Session || !Session->HasActiveGame() || !Session->IsNetworkSynchronized()
		|| !AppShell || !MapActor || !Selection) { return; }
	for (const FPaxCampaignPlanet& Planet : Session->GetCampaign()->GetState().Planets)
	{
		if (Planet.OwnerEmpireId != Session->GetPlayerEmpireId()) { continue; }
		ShowCampaignSystem(Planet.SystemId);
		return;
	}
	AppShell->ShowScreen(EPaxAppScreen::Galaxy);
}
