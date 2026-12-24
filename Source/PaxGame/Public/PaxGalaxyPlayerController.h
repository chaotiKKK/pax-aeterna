#pragma once

#include "CoreMinimal.h"
#include "Containers/Array.h"
#include "Containers/Map.h"
#include "Containers/Set.h"
#include "GameFramework/Actor.h"
#include "GameFramework/PlayerController.h"
#include "Misc/Optional.h"
#include "PaxCampaignNetCommand.h"
#include "PaxContextGesture.h"

#include "PaxGalaxyPlayerController.generated.h"

class APaxGalaxyMapActor;
class UPaxOrbitCameraComponent;
class UPaxSelectionComponent;
class UPaxCampaignSubsystem;
class UPaxAppShellWidget;
class APaxShipPreviewActor;
class APaxCampaignVisualsActor;
class UPaxFleetSelectionWidget;
class UPaxCursorWidget;
class APaxFleetGlyphsActor;
class APaxHoloTableActor;
class APaxTitleSceneActor;
class APaxRenderPipelineActor;
class ULightComponent;
class UPaxHoloSystemWidget;
enum class EPaxAppScreen : uint8;
struct FPaxGamepadInput;
struct FKeyEvent;
struct FStreamableHandle;

/**
 * Galaxie-Player-Controller (Task 5, M3): Legacy-Eingabe (Maus + Touch) auf der
 * Galaxiekarte. Maus: Orbit bei gehaltener RMB (PaxOrbitHold), Pan bei gehaltener
 * MMB (PaxPanHold), Zoom ueber Mausrad (PaxScrollUp/PaxScrollDown), Auswahl per
 * LMB (PaxSelect -> UPaxSelectionComponent, Task 6). Touch: 1 Finger = Orbit ueber
 * Bewegungs-Delta, 2 Finger = Zoom ueber Distanz-Delta (Pinch); Tap (Press+Release
 * ohne Ziehung) = Auswahl.
 * F oder Stern-Doppelklick = System fokussieren; Home = Galaxie-Ueberblick.
 * Bindings: 7 Actions + 2 Axes + 3 Touch-Ereignisse + 3 Navigationstasten = 15.
 */
UCLASS()
class PAXGAME_API APaxGalaxyPlayerController : public APlayerController
{
	GENERATED_BODY()

public:
	APaxGalaxyPlayerController();
	virtual void BeginPlay() override;
	virtual void PlayerTick(float DeltaTime) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
	virtual void GetLifetimeReplicatedProps(TArray<FLifetimeProperty>& OutLifetimeProps) const override;
	bool IsCampaignMode() const;
	UPaxAppShellWidget* GetAppShell() const { return AppShell; }
	/** Registers the themed software cursors on the local viewport (once per local controller). */
	void RegisterSoftwareCursors();
	int32 GetSoftwareCursorWidgetCountForTesting() const { return SoftwareCursorWidgets.Num(); }
	void SetCampaignEmpire(int32 EmpireId);
	int32 GetCampaignEmpire() const { return CampaignEmpireId; }
	void SendCampaignCommand(const FPaxCampaignCommand& Command);
	void RequestCampaignPause(bool bPaused);
	void SendCampaignSnapshot(const TArray<uint8>& Bytes);
	void RefreshCampaignPresentation();
	void RequestCampaignHome();
	void ShowCampaignSystem(int32 SystemId);
	/** Local selection is presentation only; group commands still validate on authority. */
	void SelectCampaignShips(const TArray<int32>& ShipIds, bool bAdditive = false);
	const TArray<int32>& GetCampaignSelectedShips() const { return SelectedCampaignShipIds; }
	/** Jump and supply preview for the current selection and the star under the cursor. */
	void RefreshCampaignJumpPreview();
	int32 GetCampaignJumpPreviewSystemId() const { return CampaignJumpPreviewSystemId; }
	const TArray<int32>& GetCampaignJumpPreviewReachable() const { return CampaignJumpPreviewReachable; }
	/** Multi-leg waypoint planning for one complete fleet. */
	bool BeginCampaignRoutePlan(int32 FleetNumber);
	void CancelCampaignRoutePlan(bool bFeedback = true);
	bool AddCampaignRouteWaypoint(int32 SystemId);
	bool ConfirmCampaignRoutePlan();
	bool FocusAiBorder(int32 EmpireId);
	bool FocusFrontierSector(int32 SystemId);
	bool FocusFreePortCorridor(int32 SystemId);
	bool IsCampaignRoutePlanning() const { return bCampaignRoutePlanning; }
	int32 GetCampaignRouteFleetNumber() const { return CampaignRouteFleetNumber; }
	const TArray<int32>& GetCampaignRouteWaypoints() const { return CampaignRouteWaypoints; }
	void RequestCampaignFleetGroup(int32 Number,bool bAssign);
	bool HandleGamepadButton(const FKeyEvent& Event, bool bPressed, int32 Seat);
	bool HandleGamepadAxis(FKey Key, const FPaxGamepadInput& Input, int32 Seat);
	void ReleaseGamepadSeat(int32 Seat);

	UFUNCTION(Server, Reliable) void ServerCampaignCommand(FPaxCampaignNetCommand Command);
	UFUNCTION(Server, Reliable) void ServerCampaignPause(bool bPaused);
	UFUNCTION(Client, Reliable) void ClientCampaignIdentity(int32 EmpireId);
	UFUNCTION(Client, Reliable) void ClientCampaignResult(bool bSuccess, const FString& Message);
	UFUNCTION(Client, Reliable) void ClientCampaignSnapshotChunk(int32 TransferId, int32 ChunkIndex,
		int32 ChunkCount, int32 TotalBytes, const TArray<uint8>& Bytes);

	/**
	 * Legt alle Legacy-Bindings einmal pro Eingabekomponente an. Ohne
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

	/** Frames the selected star and its planets in the strategic camera. */
	void FocusSelectedSystem();
	void FocusCampaignPlanet(int32 PlanetId);

	/** Restores the galaxy overview without rebuilding the scene. */
	void ShowGalaxyOverview();

	/** Selects a star system without moving the camera. Double-click or F focuses it. */
	void SelectCampaignStar(int32 SystemId, bool bAllowInspector = true);
	/** WASD/arrow keys pan the strategic map, +/− zoom it. Ignores keys while typing. */
	bool ApplyKeyboardCamera(float DeltaSeconds);
	/** Keyboard pan direction (right, up) in [-1..1]; normalized for diagonals. */
	static FVector2D ComputeKeyboardPanDirection(bool bLeft, bool bRight, bool bUp, bool bDown);

	/** Auswahlkomponente der Galaxiekarte. */
	UPaxSelectionComponent* GetSelection() const;

	/** Anzahl der angelegten Eingabe-Bindings (fuer Automatiktests). */
	int32 GetBoundInputCount() const { return BoundInputCount; }

	/** Empfindlichkeiten: Orbit in Grad pro Axis-Einheit, Legacy-Pan in cm; Pinch ist 1:1 normiert. */
	static constexpr float OrbitSensitivity = 0.35f;
	static constexpr float PanSensitivity = 40.0f;
	static constexpr float TouchZoomSensitivity = 0.05f; // Legacy-Konstante; Pinch nutzt ZoomByRatio 1:1.
	static constexpr float DragStartPixels = 12.0f;
	static constexpr float PanPixelsPerSecond = 600.0f;

	/** Spec 4/9.2/9.3: PC edge scrolling, 8 px zone at 500 px/s; disabled on Android. */
	static constexpr float EdgeScrollZonePixels = 8.0f;
	static constexpr float EdgeScrollPixelsPerSecond = 500.0f;
	/** Held +/− keys repeat one zoom notch at this interval, matching SmoothZoom's transition. */
	static constexpr float KeyboardZoomRepeatSeconds = 0.18f;
	/** One pan-key tap nudges the map by this many pixels (scaled with the viewport height). */
	static constexpr float KeyboardPanNudgePixels = 48.0f;
	/** Pure platform rule: Android always disables edge scrolling; PC follows the option. */
	static bool ResolveEdgeScrollEnabled(bool bAndroid, bool bPreferenceEnabled);
	static bool IsEdgeScrollEnabledOnThisPlatform();
	/** Returns (right, up) camera-pan direction in (-1..1); zero inside the zone or when disabled. */
	static FVector2D ComputeEdgeScrollDirection(const FVector2D& Pointer, const FVector2D& ViewportSize, bool bEnabled);
	/** Applies screen-pixel pan (positive right/up) to the active galaxy or battle camera. */
	bool ApplyPanPixels(const FVector2D& PixelDelta, const FVector2D& ViewportSize);
	/** Applies a mouse drag in screen pixels with 1:1 grab mapping (positive cursor right/down). */
	bool ApplyDragPanPixels(const FVector2D& CursorDeltaPixels, const FVector2D& ViewportSize);
	/** Converts a sensitivity-scaled legacy axis value back to actual screen pixels. */
	float GetMouseAxisPixels(float AxisValue, FKey AxisKey) const;
	/** Applies one edge-scroll step to the active galaxy or battle camera. Returns true when it moved. */
	bool ApplyEdgeScroll(float DeltaSeconds, const FVector2D& Pointer, const FVector2D& ViewportSize);

protected:
	// --- Maus-Handler ---
	void OnOrbitPressed();
	void OnOrbitReleased();
	void OnPanPressed();
	void OnPanReleased();
	void OnSelectPressed();
	void OnSelectReleased();
	void OnSelectDoubleClicked();
	void OnScrollUp();
	void OnScrollDown();
	void OnMouseX(float Value);
	void OnMouseY(float Value);
	void OnCampaignMenu();
	void OnCampaignPause();
	void OnCameraPanLeft();
	void OnCameraPanRight();
	void OnCameraPanUp();
	void OnCameraPanDown();
	void OnCameraZoomIn();
	void OnCameraZoomOut();
	bool AllowsStrategicInput() const;
	bool AllowsCampaignOrderInput() const;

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

	/** Anzahl der eigenen Bindings einschliesslich Fokus/Ueberblick. */
	int32 BoundInputCount = 0;
	TWeakObjectPtr<UInputComponent> BoundInputComponent;

	/** Halte-Zustaende: RMB = Orbit, MMB = Pan (Maus-Achsen wirken nur bei gehaltener Taste). */
	bool bOrbitHeld = false;
	bool bPanHeld = false;
	FPaxContextGesture ContextGesture;
	FVector2D ContextCursor = FVector2D::ZeroVector;

	FPaxTouchCommandGesture TouchGesture;
	/** Positions of active fingers and the last pinch distance. */
	float LastTwoFingerDistance = 0.0f;
	TMap<uint64, FVector2D> TouchPositions;

private:
    /** Single entry for an order outcome: plays the cue and flashes the UI region. */
    void PublishOrderResult(bool bAccepted);
	friend class UPaxCampaignSubsystem;
	UPaxCampaignSubsystem* CampaignSession() const;
	void EnsureCampaignShell();
	void BindCampaignFleetInput(UInputComponent* Input);
	void HandleCampaignReplaced();
	void HandleCampaignScreen(EPaxAppScreen Screen);
	void ApplyCampaignSystemFocus(int32 SystemId);
	void FrameGalaxyOverview();
	void RefreshPhysicalSystemPreload();
	void ResetPhysicalSystemPreload();
	void ResetLocalCampaignGestures();
	void SetCampaignAppActive(bool bActive);
	void SetCampaignAppForegrounded(bool bForegrounded);
	bool IsCampaignAppAcceptingInput() const { return bCampaignAppActive && bCampaignAppForegrounded; }
	void HandleDraftChanged();
	void HandlePreviewInteraction(float YawDelta, float ZoomDelta);
	bool TryCampaignObjectSelection(const FVector& RayOrigin, const FVector& RayDirection, const FVector2D* TouchPosition = nullptr);
	bool IsCampaignPointerOverUi() const;
	bool IsCampaignTouchOverUi(const FVector2D& ScreenPosition) const;
	void BeginCampaignSelection();
	void BeginCampaignSelectionAt(const FVector2D& Position, bool bAdditive);
	void EndCampaignSelection();
	void EndCampaignSelectionAt(const FVector2D& Position, bool bExplicitPosition);
	void TickGamepadControls(float DeltaTime);
	bool CanUseGamepadMap() const;
	void ActivateGamepadMap(int32 Seat);
	void UpdateCampaignPointer();
	void CancelCampaignSelection();
	void IssueCampaignContextOrder(const FVector2D* TouchPosition = nullptr);
	int32 ResolveCampaignJumpPreviewSystem(const FVector2D& ScreenPosition) const;
	int32 ResolveCampaignRouteFleetNumber() const;
	void RefreshCampaignRouteVisuals();
	void UpdateCampaignSelectionDisplay();
	void ClearCampaignSelection();
	void CampaignOrderFeedback(const FString& Message);
	void HandleCampaignInspectorSelection(int32 ShipId);
	void RefreshHoloPresentation();
	void FocusCampaignStar(int32 SystemId);
	void RefreshFrontEndPresentation();
	void SetSceneRigTranslucencyMuted(bool bMuted);
	void HandleHoloCameraPreset(int32 Preset);
	bool ProcessCampaignOrbitCursor();
	int32 FindCampaignShipNearCursor() const;
	int32 FindCampaignShipNearScreenPosition(const FVector2D& Position) const;
	int32 FindCampaignShipCalloutAtScreenPosition(const FVector2D& Position) const;
	bool HasEditableKeyboardFocus() const;
	void NudgeKeyboardPan(const FVector2D& Direction);
	void NudgeKeyboardZoom(float Direction);
	float KeyboardZoomHoldSeconds = 0.f;
	bool ShipProjectsInFrontOfPlanet(int32 ShipId, int32 PlanetId, const FVector& Origin, const FVector& Direction) const;
	int32 FollowedPlanetId = 0;
	bool AllowNetworkRequest();
	void PumpCampaignNetwork(float DeltaTime);
	UFUNCTION() void HandleCampaignSystemSelected(int32 SystemId);
	UFUNCTION() void OnRep_CampaignEmpire();
	UPROPERTY() TObjectPtr<UPaxAppShellWidget> AppShell;
	UPROPERTY() TObjectPtr<APaxShipPreviewActor> ShipPreview;
	UPROPERTY() TObjectPtr<APaxCampaignVisualsActor> CampaignVisuals;
	UPROPERTY() TObjectPtr<UPaxFleetSelectionWidget> FleetSelectionHud;
	UPROPERTY() TArray<TObjectPtr<UPaxCursorWidget>> SoftwareCursorWidgets;
	bool bSoftwareCursorsRegistered=false;
	void UnregisterSoftwareCursors();
	UPROPERTY() TObjectPtr<APaxFleetGlyphsActor> FleetGlyphs;
	UPROPERTY() TObjectPtr<APaxHoloTableActor> HoloTable;
	UPROPERTY() TObjectPtr<APaxTitleSceneActor> TitleScene;
	TWeakObjectPtr<AActor> PreviousFrontEndViewTarget;
	TWeakObjectPtr<APaxRenderPipelineActor> PresentationPipeline;
	TArray<TPair<TWeakObjectPtr<ULightComponent>,bool>> SceneRigTranslucency;
	bool bSceneRigTranslucencyMuted=false;
	TWeakObjectPtr<UPaxHoloSystemWidget> BoundHoloSystem;
	TArray<int32> SelectedCampaignShipIds;
	static constexpr double MarqueeDistance = 6.;
	FVector2D CampaignDragStart = FVector2D::ZeroVector;
	FVector2D CampaignDragEnd = FVector2D::ZeroVector;
	FVector2D GamepadCursor = FVector2D::ZeroVector;
	int32 CampaignJumpPreviewSystemId = 0;
	TArray<int32> CampaignJumpPreviewReachable;
	uint64 CampaignJumpPreviewSignature = 0;
	bool bCampaignRoutePlanning = false;
	int32 CampaignRouteFleetNumber = 0;
	TArray<int32> CampaignRouteWaypoints;
	int32 GamepadMapSeat = 0;
	int32 GamepadSelectionSeat = 0;
	bool bCampaignAppActive = true;
	bool bCampaignAppForegrounded = true;
	bool bCampaignSelecting = false;
	bool bCampaignMarquee = false;
	bool bCampaignAdditive = false;
	FString LastCampaignOrderFeedback;
	double CampaignFeedbackUntil = 0.0;
	UPROPERTY(ReplicatedUsing=OnRep_CampaignEmpire) int32 CampaignEmpireId = 0;
	EPaxAppScreen LastCampaignScreen;
	// Zero requests the overview; positive IDs request an individual system.
	TOptional<int32> PendingCampaignMapDestination;
	int32 LastCampaignSystemId = 0;
	int32 PreloadedSystemId = 0;
	TSharedPtr<FStreamableHandle> PhysicalSystemPreload;
	int32 ActiveBattleViewId = 0;
    uint64 LastHoloProjectionRevision=MAX_uint64;
	double RequestWindowTime = 0.0;
	int32 RequestsInWindow = 0;
	int32 OutgoingTransferId = 0;
	int32 IncomingTransferId = 0;
	int32 LastCompletedTransferId = 0;
	int32 IncomingChunkCount = 0;
	int32 IncomingTotalBytes = 0;
	TArray<uint8> IncomingSnapshot;
	TBitArray<> IncomingChunks;
	TArray<uint8> LastSentSnapshot;
	TArray<uint8> OutgoingSnapshot;
	TArray<uint8> NextOutgoingSnapshot;
	int32 OutgoingChunkIndex = 0;
	double OutgoingByteBudget = 0.0;
};
