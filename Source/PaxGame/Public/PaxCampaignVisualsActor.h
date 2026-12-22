#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PaxSharedCombatPresentation.h"
#include "PaxRigidDebrisPool.h"
#include "PaxHaptics.h"
#include "PaxCombatReadoutWidget.h"
#include "PaxCampaignVisualsActor.generated.h"

class UTextRenderComponent;
class UWidgetComponent;
class UStaticMeshComponent;

class APaxGalaxyMapActor;
class UPaxCampaignSubsystem;
class UPaxShipVisualComponent;
class UPrimitiveComponent;
class UInstancedStaticMeshComponent;
class UMaterialInstanceDynamic;
class UNiagaraSystem;
class UNiagaraComponent;
class UCameraComponent;
class UPaxDamageDirectionWidget;
struct FPaxCampaignShip;

/** Local presentation of actual campaign ships; never owns or advances simulation. */
UCLASS()
class PAXGAME_API APaxCampaignVisualsActor : public AActor
{
	GENERATED_BODY()
public:
	APaxCampaignVisualsActor();
	void BindCampaign(UPaxCampaignSubsystem* InCampaign, APaxGalaxyMapActor* InMap);
	/** Development spectator lens. It does not change campaign ownership or orders. */
	void SetObserverEmpireId(int32 EmpireId);
	void RefreshState();
	void SetBattleView(int32 BattleId);
	// Presentation-only aspect override for the three acceptance shapes. Zero
	// follows the real game viewport, which is the shipping path.
	void SetBattleFramingAspectRatioForTesting(float AspectRatio);
	bool IsBattleFramingAutomaticForTesting() const { return bAutomaticBattleFraming && !bBattleCameraPinned; }
	int32 GetBattleFramingTargetShipIdForTesting() const { return LastFramedTargetShipId; }
	const TArray<int32>& GetBattleFramingThreatShipIdsForTesting() const { return LastFramedThreatShipIds; }
	// The adaptive entry/target shot is a short eased camera move. These hooks
	// advance the same interpolation used by Tick while a test or capture keeps
	// the simulation paused; they never write campaign state.
	void AdvanceBattleCameraForTesting(float DeltaSeconds);
	void SettleBattleCameraForTesting();
	bool IsBattleCameraTravelActiveForTesting() const { return bBattleCameraTravelActive; }
	float GetBattleCameraTravelDurationForTesting() const { return BattleCameraTravelDuration; }
	float GetBattleCameraTravelElapsedForTesting() const { return BattleCameraTravelElapsed; }
	float GetBattleCameraTravelProgressForTesting() const;
	float GetBattleCameraTravelStartDistanceForTesting() const { return BattleCameraTravelStartDistance; }
	float GetBattleCameraTravelTargetDistanceForTesting() const { return BattleCameraTravelEndDistance; }
	float GetBattleCameraTravelSafeDistanceForTesting() const { return BattleCameraTravelSafeDistance; }
	FVector GetBattleCameraTravelStartFocusWorldPositionForTesting() const { return BattleCameraTravelStartFocusWorld; }
	FVector GetBattleCameraTravelTargetFocusWorldPositionForTesting() const { return BattleCameraTravelEndFocusWorld; }
	static constexpr float MinBattleZoomScale = 0.5f;
	static constexpr float MaxBattleZoomScale = 4.0f;
	void ZoomBattle(float Steps);
	/** Pinch 1:1: multipliziert den Zoomfaktor um Ratio und klemmt auf 0,5x..4x. */
	void ZoomBattleByRatio(float Ratio);
	float GetBattleZoomScale() const;
	float GetBattleZoomBaseDistance() const { return BattleZoomBaseDistance; }
	void OrbitBattle(float YawDelta,float PitchDelta);
	void PanBattle(float RightDelta,float ForwardDelta);
	/** Converts a screen-pixel pan into the right/forward world delta used by PanBattle. */
	static FVector2D BattlePanWorldFromPixels(const FVector2D& PixelDelta, const FVector2D& ViewportSize,
		float FieldOfViewDegrees, float DistanceCm, float PitchDegrees);
	/** Edge-scrolling step already expressed in screen pixels (positive right/up). */
	void PanBattlePixels(const FVector2D& PixelDelta, const FVector2D& ViewportSize);
	UCameraComponent* GetBattleCamera() const { return BattleCamera; }
	/** Fractions of the viewport covered by the two full-height battle rails. */
	void SetBattleViewportInsets(float LeftFraction, float RightFraction);
	void SetBattleViewportRightInset(float Fraction);
	float GetBattleViewportLeftInset() const { return BattleViewportLeftInset; }
	float GetBattleViewportRightInset() const { return BattleViewportRightInset; }
	FVector GetBattleFocusWorldPosition() const;
	int32 GetShipIdForComponent(UPrimitiveComponent* Component) const;
	bool GetShipWorldPosition(int32 ShipId, FVector& OutWorld) const;
	bool GetShipWorldBounds(int32 ShipId, FBox& OutWorld) const;
	bool GetShipDestinationWorldPosition(int32 ShipId, FVector& OutWorld) const;
	void SetSelectedShips(const TArray<int32>& ShipIds);
	void SetMovementVectorsVisible(bool bVisible);
	int32 GetSelectionMarkerCount() const { return VisibleSelectedShips; }
	int32 GetDestinationMarkerCount() const { return VisibleDestinations; }
	int32 GetLiveVisualCount() const;
	int32 GetEffectCount() const { return ActiveEffects; }
	// Hit layers (hull, shield, explosion) only exist once a PendingImpact slot has
	// resolved. The real battle capture gates its frame series on this, not on a wait.
	int32 GetActiveImpactCount() const;
	// Per-ship engine layer state for machine-checked capture evidence.
	FString DescribeEngineEmitters() const;
	// Highest instantaneous throttle over all ships: the capture gates its frozen
	// frame on real flight so thrust response is readable in that frame itself.
	double GetMaxEngineThrottle() const;
	double GetEngineThrottle(int32 ShipId) const { return EngineThrottle.FindRef(ShipId); }
	// Number of ships whose plume is clearly under way: the frame gate uses this so
	// the framing pair is captured with comparable thrust, not one flying ship.
	int32 CountEnginesAboveThrottle(double Threshold) const;
	// Documented capture device: parked ships get a deliberate framing spread so the
	// framing term is separable from the thrust term inside one frozen frame. It only
	// ever applies to idle ships; a ship under way always uses its real camera framing.
	void SetEngineFramingSpreadForTesting(int32 ShipId,double Factor) { EngineFramingSpreadForTesting.Add(ShipId,Factor); }
	UPROPERTY(Transient) TMap<int32,double> EngineFramingSpreadForTesting;
	// Single source of truth for the plume/wake sizing. Base extents are the authored
	// emitter volume times the layer's own component scale (no thrust, no hull term);
	// the derived extents add the hull-scaled reach. Keeping this pure lets the tests
	// pin the invariants without a running battle.
	struct FPaxEngineLayerExtents
	{
		FVector PlumeBase=FVector::ZeroVector, WakeBase=FVector::ZeroVector;
		FVector Plume=FVector::ZeroVector, Wake=FVector::ZeroVector;
		double WakeScaleX=0., PlumeScaleX=0., BehindCm=0.;
	};
	static FPaxEngineLayerExtents DeriveEngineLayerExtents(double HullLengthCm,double FramingCm,double Throttle,double WakeLevel);
	float GetBattlePunch() const { return BattleImpactPunch; }
	// Presentation-only impact diagnostics. No value here feeds simulation.
	float GetBattleShakeRemainingForTesting() const { return BattleShakeRemaining; }
	float GetBattleShakeAmplitudeForTesting() const { return BattleShakeAmplitudeCm; }
	FVector GetBattleShakeOffsetForTesting() const { return BattleShakeOffset; }
	float GetPresentationHitStopRemainingForTesting() const { return BattleHitStopRemaining; }
	int32 GetImpactShakeTriggerCountForTesting() const { return ImpactShakeTriggerCount; }
	int32 GetImpactHitStopTriggerCountForTesting() const { return ImpactHitStopTriggerCount; }
	int32 GetImpactHapticTriggerCountForTesting() const { return ImpactHapticTriggerCount; }
	int32 GetImpactAudioTriggerCountForTesting() const { return ImpactAudioTriggerCount; }
	float GetLastImpactHapticScaleForTesting() const { return LastImpactHapticScale; }
	int32 GetIncomingHapticTriggerCountForTesting() const { return IncomingHapticTriggerCount; }
	PaxHaptics::EKind GetLastIncomingHapticKindForTesting() const { return LastIncomingHapticKind; }
	float GetLastIncomingHapticPanForTesting() const { return LastIncomingHapticPan; }
	float GetLastIncomingHapticScaleForTesting() const { return LastIncomingHapticScale; }
	FString GetLastImpactAudioCueForTesting() const { return LastImpactAudioCue; }
	// Presentation-only shield failure evidence. The event is derived from the
	// authoritative ShieldOfflineUntilTick transition; these values never feed it.
	int32 GetShieldBreakTriggerCountForTesting() const { return ShieldBreakTriggerCount; }
	int32 GetShieldBreakAudioTriggerCountForTesting() const { return ShieldBreakAudioTriggerCount; }
	int32 GetShieldBreakHapticTriggerCountForTesting() const { return ShieldBreakHapticTriggerCount; }
	float GetLastShieldBreakHapticScaleForTesting() const { return LastShieldBreakHapticScale; }
	FString GetLastShieldBreakAudioCueForTesting() const { return LastShieldBreakAudioCue; }
	int32 GetLastShieldBreakShipIdForTesting() const { return LastShieldBreakShipId; }
	// True exactly on the observation that turns a live shield into an offline one.
	// A shield that was already offline is not a second break; one that expires on
	// this tick is online again and can break anew.
	static bool IsShieldBreakTransition(uint64 PreviousOfflineUntil,uint64 CurrentOfflineUntil,uint64 Tick);
	// The remaining combat telemetry cues are pure state transitions as well.
	// They are derived from the authoritative ship snapshot and never write it.
	// Shield recharge additionally requires an actual zero-to-positive shield
	// regeneration after the offline deadline; the timer alone is stale.
	static bool IsShieldRechargeTransition(int32 PreviousShield,int32 CurrentShield,uint64 CurrentOfflineUntil,uint64 Tick);
	static bool IsDotTick(int32 PreviousDotDamage,int32 CurrentDotDamage);
	static bool IsEmptyMagazineTransition(int32 PreviousAmmo,int32 CurrentAmmo);
	static bool IsCrewLoss(int32 PreviousCrew,int32 CurrentCrew);
	// A five-point swing or a crossing of the 50/25/10 warning bands.
	static bool IsMoraleShift(int32 PreviousMorale,int32 CurrentMorale);
	static bool IsAmmoLowTransition(int32 PreviousAmmo,int32 CurrentAmmo);
	// First learning step and the 25%/50% milestones, not every 5% increment.
	static bool IsShieldAdaptationTransition(int32 PreviousAdaptation,int32 CurrentAdaptation);
	void PresentShieldBreakForTesting(int32 ShipId);
	// Drives the production observer after the caller mutates a test fixture's
	// in-memory campaign snapshot. It only reads the domain.
	void ObserveFeedbackEffectsForTesting();
	int32 GetShieldRechargeAudioTriggerCountForTesting() const { return ShieldRechargeAudioTriggerCount; }
	int32 GetDotTickAudioTriggerCountForTesting() const { return DotTickAudioTriggerCount; }
	int32 GetEmptyMagazineAudioTriggerCountForTesting() const { return EmptyMagazineAudioTriggerCount; }
	int32 GetCrewLossAudioTriggerCountForTesting() const { return CrewLossAudioTriggerCount; }
	int32 GetMoraleShiftAudioTriggerCountForTesting() const { return MoraleShiftAudioTriggerCount; }
	int32 GetAmmoLowAudioTriggerCountForTesting() const { return AmmoLowAudioTriggerCount; }
	int32 GetShieldAdaptationAudioTriggerCountForTesting() const { return ShieldAdaptationAudioTriggerCount; }
	int32 GetMissAudioTriggerCountForTesting() const { return MissAudioTriggerCount; }
	FString GetLastCombatTelemetryAudioCueForTesting() const { return LastCombatTelemetryAudioCue; }
	bool GetLastImpactHeavyForTesting() const { return bLastImpactHeavy; }
	void AdvancePresentationForTesting(float DeltaSeconds) { Tick(DeltaSeconds); }
	// Advances the presentation layer only; use while the simulation is paused
	// so a captured burst sequence keeps animating without advancing the battle.
	// The copy's own clock has to run with it, otherwise every frame of a kill
	// series would show the damage number at the same age.
	void AdvancePresentationVisualsOnly(float DeltaSeconds)
	{
		const float Step = FMath::Max(0.f, DeltaSeconds);
		AdvanceEffects(Step);
		AdvanceCombatReadouts(Step);
	}
	void SetBattleDistanceForTesting(float DistanceCm);
	void SetBattleOrbitForTesting(float YawDegrees,float PitchDegrees);
	bool FocusBattleOnWorldPositionForTesting(const FVector& WorldPosition);
	bool OffsetBattleFocusTowardCameraForTesting(double Cm);
	void SuppressCampaignEffectsForTesting();
	void SetCaptureLookForTesting(bool bFlat);
	void SetFXOnlyBackdropForTesting(bool bFXOnly);
	void SpawnKillBurstForTesting(EPaxSharedCombatKind Family,const FVector& Position,double Radius,int32 TargetShipId=0,bool bShieldContact=false);
	int32 GetBurstGrowthCount() const { return BurstGrowth.Num(); }
	float GetBattleDistance() const { return BattleDistance; }
	float GetBurstDistanceScale() const { return BurstDistanceScale; }
	FString GetLastKillBurstName() const { return LastKillBurstName; }
	FString GetLastKillFamily() const { return LastKillFamily; }
	// Colour the last shock front was drawn with: proves the ship binding in tests.
	FLinearColor GetLastRippleTint() const { return LastRippleTint; }
	int32 GetActiveRippleCountForTesting() const;
	// Live damage/kill copy, read from the components the player actually sees.
	int32 GetActiveCombatReadoutCountForTesting() const;
	FString GetCombatReadoutTextForTesting(int32 Index) const;
	FLinearColor GetCombatReadoutColorForTesting(int32 Index) const;
	float GetCombatReadoutWorldSizeForTesting(int32 Index) const;
	int32 GetCombatReadoutFontSizeForTesting(int32 Index) const;
	FVector GetCombatReadoutPositionForTesting(int32 Index) const;
	float GetCombatReadoutHitPulseForTesting(int32 Index) const;
	int32 GetCombatReadoutTargetShipIdForTesting(int32 Index) const;
	int32 GetCombatReadoutDamageForTesting(int32 Index) const;
	uint64 GetCombatReadoutLastShotTickForTesting(int32 Index) const;
	// Current animated pose, read from the same values the widget paints.
	float GetCombatReadoutScaleForTesting(int32 Index) const;
	float GetCombatReadoutOpacityForTesting(int32 Index) const;
	FString GetCombatReadoutKindNameForTesting(int32 Index) const;
	// The live widget's shape mark, not a second copy of the spawn argument. It
	// proves the shield ring / hull brackets reached the copy the player sees.
	FString GetCombatReadoutMarkNameForTesting(int32 Index) const;
	// Screen-space bounds and the inspector-safe viewport rectangle, in pixels.
	// Both use the live battle camera and the current viewport; the bounds include
	// the copy's estimated text extents, not only its anchor pixel.
	FBox2D GetCombatReadoutSafeScreenAreaForTesting() const;
	FBox2D GetCombatReadoutScreenBoundsForTesting(int32 Index) const;
	// Test/capture entry points. They call the production spawn, priority and
	// clamping paths; they do not write campaign state.
	void SpawnCombatReadoutSafeAreaFixtureForTesting();
	// Capture fault hook: hide every live readout widget without ending the copy,
	// so the measured readout rectangles become empty.
	void HideCombatReadoutWidgetsForTesting();
	// Distance from the lens to the last drawn shock front: proves the near front is
	// in front of the hull instead of half buried in it.
	double GetLastRippleViewDepthCm() const { return LastRippleViewDepthCm; }
	// Drives one live-shield hit through the real layer selection.
	void SpawnShieldHitForTesting(const FVector& Position,double Radius,int32 ShipId);
	// Capture-only: the next real kill uses this weapon family, so a palette series
	// records one detonation on the wreck instead of a second burst beside it.
	void SetKillFamilyOverrideForTesting(EPaxSharedCombatKind Family) { KillFamilyOverride = Family; }
	int32 GetActiveBarrierRingCountForTesting() const;
	// Shield identity of a ship: the hull accent of its empire, lifted for additive FX.
	FLinearColor ShieldTintForShip(int32 ShipId) const;
	// Burst sizes are authored at the default battle framing. The curve keeps
	// their screen size inside a readable band across the whole 700..45000 cm zoom.
	static double DistanceScaleFor(double CameraDistanceCm);
	static constexpr double BurstReferenceDistanceCm = 20000.;
	// Closer than the reference the kill bloom may never fill the view.
	// A close zoom keeps the ignition core inside the hull silhouette instead of
	// letting the detonation swallow the ship it is killing.
	// Upper bound of the kill bloom as a share of the shock front's world radius: the
	// family colour has to stay inside the ring, otherwise the annulus is only a rim on a
	// bright ball and the ring stops being the shape that carries the kill.
	static constexpr double MaxKillShareOfRing = .58;
	// Authored world radius of the family bloom (glow sprite 2500 cm across), mirrored
	// here so the ring-relative bound can be expressed in the same units the spawn uses.
	static constexpr double PaxCampaignGlowRadiusCm = 1250.;
	// The instance layers (core flash, blast, shock discs) sit well inside the family
	// bloom, otherwise a close framing fills the ring interior with the shared warm
	// destruction and no family colour survives.
	static constexpr double MaxKillLayerShareOfRing = .18;
	// Only when the shock front is smaller than the detonation is the layer actually
	// resized; at the authored framing the ring is far wider and the tuned kill stands.
	static constexpr double MaxKillLayerRingGate = 2.5;
	static constexpr double MaxImpactScreenHalfHeight = 1.5;
	static constexpr double BurstMinDistanceScale = .02;
	static constexpr double BurstMaxDistanceScale = 3.2;
	// Closer than the authored framing the burst must give way faster than it grows
	// when zooming out, otherwise a close kill turns into a screen-filling ball.
	static constexpr double BurstNearDistanceExponent = 1.25;
	static constexpr double BurstFarDistanceExponent = .95;
	static constexpr float BurstDistanceSmoothingSpeed = 6.f;
	static constexpr int32 ExplosionVariantCount = 4;
	static constexpr int32 EffectCapacity = 200;
	/** Android uses half the effect budget (100 slots instead of 200). */
	static constexpr int32 ResolveEffectCapacity(bool bAndroid) { return bAndroid ? EffectCapacity / 2 : EffectCapacity; }
	int32 GetEffectCapacity() const { return ResolveEffectCapacity(PLATFORM_ANDROID != 0); }
	static constexpr float BattleFieldOfViewDegrees = 50.f;
	static constexpr float MaxBattlePunchDegrees = 2.6f;
	static constexpr float BattlePunchDecayDegreesPerSecond = 9.f;
	static constexpr int32 CombatReadoutCapacity = 16;
	// The readout layer owns its presentation table. Feedback code chooses the
	// kind; timing, lifetime, font and entrance weight live in one place.
	enum class EPaxCombatReadoutKind : uint8 { Intercept, ShieldHit, LightHit, HeavyHit, CriticalHit, ShieldBreak, Kill };
	void SpawnCombatReadoutForTesting(const FVector& Position,const FString& Label,
		EPaxCombatReadoutKind Kind,int32 TargetShipId=0,int32 Damage=0,
		const FLinearColor& Color=FLinearColor::Transparent);
	// Taking damage is a bigger event than dealing it: the player's own hull
	// adds a second, stronger lens impulse on top of the normal impact punch.
	static constexpr float PlayerImpactPunchDegrees = 1.f;
	static constexpr float PlayerLossPunchDegrees = .6f;
	// A compact, screen-space answer for incoming fire. Each marker is one
	// actual recorded hit on a player ship; the overlay draws an arc around the
	// ship and, when the shooter is outside the view, one chevron on the safe
	// viewport edge. Three markers is enough to read a crossfire without turning
	// the HUD into a second damage log.
	struct FPaxDamageDirectionMarker
	{
		int32 TargetShipId = 0;
		FVector SourceWorld = FVector::ZeroVector;
		FVector TargetWorld = FVector::ZeroVector;
		FVector2D ScreenDirection = FVector2D::ZeroVector;
		FLinearColor Color = FLinearColor::White;
		float Remaining = 0.f, Duration = 0.f;
		bool bShield = false;
		bool bSourceOffScreen = false;
	};
	static constexpr int32 DamageDirectionMarkerCapacity = 3;
	int32 GetDamageDirectionMarkerCountForTesting() const { return DamageDirectionMarkers.Num(); }
	const TArray<FPaxDamageDirectionMarker>& GetDamageDirectionMarkers() const { return DamageDirectionMarkers; }
	// Adds a marker through the production projection/clamping path. The return
	// value is the marker index after cap eviction, or INDEX_NONE when the target
	// is not a player ship.
	int32 SpawnIncomingDamageDirectionForTesting(const FVector& SourceWorld, int32 TargetShipId,
		bool bShield, float Duration = .9f);
	void ClearDamageDirectionsForTesting() { DamageDirectionMarkers.Reset(); }
protected:
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
private:
	enum class EEffectKind : uint8 { Kinetic, Energy, Plasma, Torpedo, Shield, Hull, Explosion, Engine, Count };
	struct FObservedShip
	{
		int32 Hull = 0, Shield = 0, Cooldown = 0, BattleId = 0, TargetId = 0;
		uint64 PlanetFireReady = 0, ShieldOfflineUntilTick = 0;
		int32 AssaultPlanetId = 0;
		bool bSiegingOrLanding = false;
		// Telemetry transitions consumed by the reactive audio layer.
		int32 Crew = 100, Morale = 100, Ammo = 100, DotDamage = 0;
		int32 ShieldAdaptationPercent = 0;
	};
	struct FPlanetAssaultSurface
	{
		FVector Center = FVector::ZeroVector;
		FVector Point = FVector::ZeroVector;
		FVector Outward = FVector::ZeroVector;
		double Radius = 0.0;
	};
	struct FRecordedImpact
	{
		int32 TargetShipId = 0;
		double Radius = 0.;
		bool bIntercepted = false;
		bool bShieldDamage = false;
		bool bHullDamage = false;
		// Actual capped values from the recorded shot; presentation only.
		int32 ShieldDamage = 0, HullDamage = 0;
		bool bCritical = false;
		// Authority fire tick of the recorded shot. Presentation may consume a
		// salvo several frames late; this keeps the salvo window in game time.
		uint64 FireTick = 0;
		// Muzzle position from the same authoritative shot. Only the direction
		// overlay consumes it; it never feeds anything back into the simulation.
		FVector SourceWorld = FVector::ZeroVector;
		bool bHasSource = false;

		bool HasFeedback() const { return bIntercepted || bShieldDamage || bHullDamage; }
	};
	struct FEffectSlot
	{
		FTransform Transform = FTransform::Identity;
		FVector From = FVector::ZeroVector, To = FVector::ZeroVector;
		float Remaining = 0.0f;
		float Duration = 0.0f;
		float ArcHeight = 0.f;
		int32 PoolInstance = 0;
		int32 LandingShipId = 0;
		EEffectKind Kind = EEffectKind::Kinetic;
		bool bSpark = false;
		bool bProjectile = false;
		// A shockwave disc that opens from StartCm to EndCm in world centimetres.
		bool bRipple = false;
		double RippleStartCm = 0.0, RippleEndCm = 0.0;
		FRecordedImpact PendingImpact;
	};
	struct FShipPose
	{
		FVector Position = FVector::ZeroVector;
		FRotator Rotation = FRotator::ZeroRotator;
		bool bInitialized = false;
	};
	void HandleCampaignReplaced();
	void ClearVisuals();
	void EnsureEffectPool();
	void EnsureFeedbackEffectPool();
	void ClearEffects();
	void AdvanceEffects(float SimSeconds);
	void AddEffect(const FTransform& LocalTransform, float Duration, bool bSpark);
	void AddBeam(const FVector& FromWorld, const FVector& ToWorld);
	void AddSpark(const FVector& WorldPosition, bool bDestroyed);
	FVector SystemPosition(int32 SystemId) const;
	FVector ShipPosition(const FPaxCampaignShip& Ship, bool bBattleParticipant, double Fraction);
	void ObserveEffects();
	void ObserveLegacyEffects();
	void ObserveFeedbackEffects();
	void ObservePlanetAssaults();
	void RefreshPlanetLandings(int32 FocusedSystemId);
	bool GetPlanetAssaultSurface(int32 PlanetId, const FVector& ShipWorld, FPlanetAssaultSurface& Out) const;
	void PrimeShotCursor();
	FEffectSlot* AddFeedbackEffect(EEffectKind Kind,const FVector& FromWorld,const FVector& ToWorld,
		const FVector& Scale,float Duration,bool bProjectile=false,bool bSpark=false,float ArcHeight=0.f,int32 LandingShipId=0);
	// One impact described once. bShieldContact is the only switch between a live
	// shield answer and a hull detonation; it gates the shield-only layers so a hull
	// kill never shows a barrier that is not there.
	struct FPaxImpactFeedback
	{
		EEffectKind Kind = EEffectKind::Hull;
		FVector Position = FVector::ZeroVector;
		double Radius = 0.;
		EPaxSharedCombatKind Family = EPaxSharedCombatKind::Explosion;
		int32 TargetShipId = 0;
		bool bShieldContact = false;
		// Actual capped damage and the recorded critical flag. Presentation only:
		// they let one hit speak louder than a graze without changing the shot.
		int32 Damage = 0;
		bool bCritical = false;
	};
	void AddFeedbackImpact(const FPaxImpactFeedback& Impact);
	void SpawnKillFeedback(const FPaxImpactFeedback& Impact,double Radius,double Framing);
	void SpawnHitFeedback(const FPaxImpactFeedback& Impact,double Radius,double Framing);
	double CurrentFraming() const;
	bool IsOnViewAxis(const FVector& Position,double Framing) const;
	EPaxSharedCombatKind KillingWeaponKind(int32 TargetShipId) const;
	void AddBattlePunch(float Degrees);
	// One presentation-only impact pulse. Audio and the readout are handled by the
	// caller; this method owns only shake, hitstop and the pad pulse. A player hit
	// passes bPlayHaptic=false because its directional material profile is played
	// by PlayIncomingHitHaptic instead.
	void TriggerCombatImpact(int32 TotalDamage,bool bCritical,bool bPlayHaptic=true);
	void PlayIncomingHitHaptic(bool bShieldOnly,bool bCritical,float Pan,float Severity);
	void AdvanceCombatImpact(float DeltaSeconds);
	void ApplyCombatImpactPreferences();
	void ResetCombatImpactMotion();
	void EnsureCampaignEffects();
	void SpawnCampaignBurst(TObjectPtr<UNiagaraSystem>& Slot,const TCHAR* Path,const FVector& Position,
		double Scale,double OccluderRadius=0.,int32 HitTargetShipId=0);
	UFUNCTION() void OnCampaignBurstFinished(UNiagaraComponent* Component);
	void RetireCampaignHitBursts(int32 TargetShipId=0);
	void UpdateEngineTrail(int32 ShipId,USceneComponent* Ship,bool bVisible);
	void ReleaseEngineTrail(int32 ShipId);
	void PresentRecordedImpact(const FRecordedImpact& Impact, const FVector& Position);
	// One visible, audible and haptic failure moment for the ship whose barrier
	// just went offline. Reads the shipping state, writes nothing back.
	void PresentShieldBreak(const FPaxCampaignShip& Ship, const FVector& Position, uint64 UntilTick);
	int32 AddIncomingDamageDirection(const FVector& SourceWorld, int32 TargetShipId, bool bShield,
		float Duration = .9f, FVector2D* OutScreenDirection = nullptr);
	void AdvanceDamageDirectionMarkers(float DeltaSeconds);
	bool ProjectWorldToViewport(const FVector& WorldPosition, FVector2D& OutScreen) const;
	void SeparateBattleShipVisuals();
	FVector BattleVisualOffset(int32 ShipId) const;
	void EnsureDamageDirectionWidget();
	UInstancedStaticMeshComponent* EffectPool(EEffectKind Kind) const;
	FVector ShotWorldPosition(int32 BattleId,int32 X,int32 Y) const;
	void ClampBattlePan();
	void UpdateBattleCamera();
	void UpdateBattleBackdropPlanet();
	// Frames the live participants of the selected battle, not just the system
	// centre, and reserves the inspector width. Automatic only: an explicit
	// orbit/zoom/pan or a capture pin wins.
	bool FrameBattleForObservation();
	bool TryFrameBattleForObservation();
	// Entry/target framing: all living friendly participants plus the actual
	// current target and the nearest direct threats. It never overrides a manual
	// orbit/zoom/pan or an explicit observer/capture pin.
	bool FrameAdaptiveBattleForCombat(bool bAnimate);
	void BeginBattleCameraTravel(const FVector& TargetPan, float TargetDistance, float TravelSafeDistance);
	void AdvanceBattleCameraTravel(float DeltaSeconds);
	void CancelBattleCameraTravel();
	double ComputeBattleTravelSafeDistance(const FBox& Bounds, const FVector& StartFocus,
		const FVector& EndFocus, double Aspect) const;
	void UpdateAdaptiveBattleFraming();
	bool BuildAdaptiveBattleFrame(TArray<int32>& OutShips, int32& OutTargetShipId,
		TArray<int32>& OutThreatShipIds) const;
	double BattleViewportAspect() const;
	void UpdateSelectionMarkers();
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> VisualRoot;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> BattleFocus;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UCameraComponent> BattleCamera;
	// A distant, non-colliding world mass gives the sparse tactical volume a
	// readable horizon instead of leaving the adaptive shot in empty space.
	UPROPERTY(VisibleAnywhere) TObjectPtr<UStaticMeshComponent> BattleBackdropPlanet;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UInstancedStaticMeshComponent> Effects;
	UPROPERTY(VisibleAnywhere) TArray<TObjectPtr<UInstancedStaticMeshComponent>> EffectPools;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UInstancedStaticMeshComponent> SelectionMarkers;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UInstancedStaticMeshComponent> DestinationMarkers;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UInstancedStaticMeshComponent> BattleFocusMarkers;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UInstancedStaticMeshComponent> BattleEscortLinks;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UInstancedStaticMeshComponent> BattleEscortWarnings;
	UPROPERTY(Transient) TObjectPtr<UPaxCampaignSubsystem> Campaign;
	int32 ObserverEmpireOverride = INDEX_NONE;
	UPROPERTY(Transient) TObjectPtr<APaxGalaxyMapActor> Map;
	UPROPERTY(Transient) TMap<int32, TObjectPtr<UPaxShipVisualComponent>> ShipVisuals;
	// Presentation-only displacements; authoritative positions and saves remain unchanged.
	TMap<int32, FVector> BattleVisualOffsets;
	UPROPERTY(Transient) TObjectPtr<UNiagaraSystem> ExplosionEffect;
	UPROPERTY(Transient) TObjectPtr<UNiagaraSystem> ImpactEffect;
	// A shield stop reads as a cool barrier ripple, never as hull damage.
	UPROPERTY(Transient) TObjectPtr<UNiagaraSystem> ShieldImpactEffect;
	// One authored kill palette per weapon family: a railgun kill must not read
	// as a laser kill. Index order is Kinetic, Energy, Plasma, Torpedo.
	UPROPERTY(Transient) TArray<TObjectPtr<UNiagaraSystem>> FamilyExplosionEffects;
	// Close range gets its own authored size tier: the particle size in this library
	// is authored in world centimetres and does not follow the spawn scale.
	UPROPERTY(Transient) TArray<TObjectPtr<UNiagaraSystem>> FamilyNearExplosionEffects;
	UPROPERTY(Transient) TObjectPtr<UNiagaraSystem> EngineEffect;
	UPROPERTY(Transient) TMap<int32, TObjectPtr<UNiagaraComponent>> EngineTrails;
	// The wake is a second emitter: the plume has to stay small at the nozzle while
	// the trail reads as a streak behind the hull, otherwise both collapse into one
	// blob at the stern and neither can be measured on its own.
	UPROPERTY(Transient) TMap<int32, TObjectPtr<UNiagaraComponent>> EngineWakes;
	// Throttle and wake level are presentation state derived from the ship's real
	// commanded speed; they drive the plume length and the wake build-up/decay and
	// are exported per ship so the two layers can be checked without pixels.
	UPROPERTY(Transient) TMap<int32, double> EngineThrottle;
	UPROPERTY(Transient) TMap<int32, double> EngineWakeLevel;
	// Peaks over the run: the captured frame is frozen, so the instant a paused ship
	// shows no thrust. The peaks are what prove the plume/wake respond to motion.
	UPROPERTY(Transient) TMap<int32, double> EngineThrottlePeak;
	UPROPERTY(Transient) TMap<int32, double> EngineWakePeak;
	// Component-specific evidence: the documented WorldBounds of a Niagara component
	// is the bounds of the whole system, not of one emitter, so the plugin layers are
	// derived from their authored emitter volume, their own component scale and the
	// shadowed hull length instead of reporting a system-wide box.
	UPROPERTY(Transient) TMap<int32, FVector> EnginePlumeBaseExtent;
	UPROPERTY(Transient) TMap<int32, FVector> EngineWakeBaseExtent;
	UPROPERTY(Transient) TMap<int32, FVector> EnginePlumeExtent;
	UPROPERTY(Transient) TMap<int32, FVector> EngineWakeExtent;
	UPROPERTY(Transient) TMap<int32, FVector> EnginePlumePos;
	UPROPERTY(Transient) TMap<int32, FVector> EngineWakePos;
	UPROPERTY(Transient) TMap<int32, FVector> EngineWakeForward;
	UPROPERTY(Transient) TMap<int32, double> EngineHullLength;
	// Throttle is sampled from the authority's battle coordinates per simulation tick,
	// not from frame-to-frame movement: a paused frame repeats the last tick's value
	// instead of decaying to idle, so the frozen capture shows real thrust.
	UPROPERTY(Transient) TMap<int32, FVector> EngineBattleSample;
	UPROPERTY(Transient) TMap<int32, int64> EngineBattleSampleTick;
	UPROPERTY(Transient) TMap<int32, double> EngineBattleSpeed;
	UPROPERTY(Transient) TMap<int32, double> EngineFramingCm;
	// Real camera framing before the documented capture spread, and the spread itself,
	// so a reader can always tell authored framing from a capture device.
	UPROPERTY(Transient) TMap<int32, double> EngineCameraFramingCm;
	UPROPERTY(Transient) TMap<int32, double> EngineFramingSpread;
	TMap<int32, FObservedShip> Observed;
	TMap<int32,FShipPose> ShipPoses;
	TMap<TWeakObjectPtr<UPrimitiveComponent>, int32> HullHitLookup;
	// Spawned campaign bursts grow over their short life so a shockwave ring reads
	// as an expanding ripple instead of a static sprite.
	struct FBurstGrowth
	{
		TWeakObjectPtr<UNiagaraComponent> Component;
		FVector BaseScale = FVector::OneVector;
		double SpawnSeconds = 0.;
		float Duration = .8f, Growth = .8f;
		int32 HitTargetShipId = 0;
		bool bGrowthComplete = false;
	};
	TArray<FBurstGrowth> BurstGrowth;
	void AdvanceBurstGrowth();
	// World-centimetre shock front: a flat ring quad whose radius is animated.
	struct FWorldRipple
	{
		double SpawnSeconds = 0., Duration = 1., StartCm = 0., EndCm = 0.;
		// Depth of the anchor relative to the battle distance; the live re-derivation
		// of the far end has to use the same depth or the front jumps on reframing.
		double DepthShare = 1.;
		FVector Location = FVector::ZeroVector;
		float Remaining = 0.f;
		int32 Instance = 0;
		bool bActive = false;
	};
	TObjectPtr<UInstancedStaticMeshComponent> RippleDiscs;
	TArray<FWorldRipple> Ripples;
	bool bRipplesReady = false;
	void EnsureRippleDiscs();
	void SpawnWorldRipple(const FVector& Position,double StartCm,double EndCm,double Seconds,
		FLinearColor Tint,double DepthShare=1.);
	void AdvanceWorldRipples();
	// The barrier ring is its own component: an opaque-ish ring of its own material,
	// drawn outside the shock-front band (0,75-0,95 of the framing) so it can never
	// take the front's anchor and never covers the detonation core.
	UPROPERTY() TObjectPtr<UInstancedStaticMeshComponent> BarrierDiscs;
	UPROPERTY() TObjectPtr<UMaterialInstanceDynamic> BarrierMaterial;
	TArray<FWorldRipple> BarrierRipples;
	void EnsureBarrierDiscs();
	void SpawnBarrierRing(const FVector& Position,double StartCm,double EndCm,double Seconds,FLinearColor Tint);
	void AdvanceBarrierRings();
	void DiscardBarrierRings();
	void DiscardWorldRipples();
	struct FCombatReadout
	{
		FString Label;
		// Source is the lane-placed impact anchor before safe-area clamping. It stays
		// fixed while the copy rises, so a camera move cannot accumulate offsets.
		FVector SourcePosition = FVector::ZeroVector;
		FVector Position = FVector::ZeroVector;
		FLinearColor Color = FLinearColor::White;
		// Age is time since spawn; Delay is the entrance hold. All visual timing
		// comes from EPaxCombatReadoutKind, not from per-copy copies of the style.
		float Age = 0.f, Delay = 0.f, FramingCm = 0.f;
		// The exact pose painted this frame. Bounds and capture evidence use these
		// values, so an overshoot cannot be measured at its settled size by mistake.
		float CurrentScale = 1.f, CurrentOpacity = 1.f;
		int32 Lane = 0;
		EPaxCombatReadoutKind Kind = EPaxCombatReadoutKind::LightHit;
		// Colour-independent shield/hull identity carried into the widget's paint.
		EPaxCombatReadoutMark Mark = EPaxCombatReadoutMark::None;
		// Aggregation identity: normal hits on the same target within the short
		// window update this copy instead of producing another number.
		int32 TargetShipId = 0;
		int32 Damage = 0;
		// Fire tick of the newest recorded hit in this aggregate. Unlike Age it is
		// unaffected by how late the presentation layer consumes the shot journal.
		uint64 LastShotTick = 0;
		float HitPulse = 0.f;
		bool bActive = false;
	};
	const FCombatReadout* ActiveCombatReadout(int32 Index) const;
	void EnsureCombatReadouts();
	void SpawnCombatReadout(const FVector& Position, const FString& Label, const FLinearColor& Color,
		EPaxCombatReadoutKind Kind,int32 TargetShipId=0,int32 Damage=0,uint64 FireTick=0,
		EPaxCombatReadoutMark Mark=EPaxCombatReadoutMark::None);
	void AdvanceCombatReadouts(float DeltaSeconds);
	void LayoutLargeBattleReadouts();
	void ClearCombatReadouts();
	bool IsPlayerShip(int32 ShipId) const;
	TArray<FPaxDamageDirectionMarker> DamageDirectionMarkers;
	UPROPERTY() TObjectPtr<UPaxDamageDirectionWidget> DamageDirectionWidget;
	int32 KillingEmpireFor(int32 TargetShipId) const;
	// Screen-space UMG widgets: bright Slate text, no depth occlusion, constant
	// readable size. The world anchor and lanes still come from the simulation view.
	UPROPERTY() TArray<TObjectPtr<UWidgetComponent>> CombatReadoutWidgets;
	TArray<FCombatReadout> CombatReadouts;
	TArray<FEffectSlot> EffectSlots;
	int32 ShieldRechargeAudioTriggerCount = 0, DotTickAudioTriggerCount = 0;
	int32 EmptyMagazineAudioTriggerCount = 0, CrewLossAudioTriggerCount = 0;
	int32 MoraleShiftAudioTriggerCount = 0;
	int32 AmmoLowAudioTriggerCount = 0, ShieldAdaptationAudioTriggerCount = 0;
	int32 MissAudioTriggerCount = 0;
	FString LastCombatTelemetryAudioCue;
	TSet<int32> SelectedParticipants;
	TSet<int32> PresentedDeaths;
	FPaxRigidDebrisPool RigidDebris;
	uint64 ObservedTick = 0;
	uint64 LastShotSequence = 0;
	uint64 LastVisualEventSequence = 0;
	uint64 LastMapProjectionRevision = 0;
	int32 SelectedBattleId = 0;
	float BattleDistance = 20000.f;
	float BattleZoomBaseDistance = 20000.f;
	float BattleViewportLeftInset = 0.f;
	float BattleViewportRightInset = 0.f;
	bool bBattleCameraPinned = false;
	bool bNeedsObserverBattleFraming = false;
	bool bAutomaticBattleFraming = false;
	bool bAdaptiveBattleFraming = false;
	bool bNeedsAdaptiveBattleFraming = false;
	bool bBattleCameraTravelActive = false;
	bool bBattleBackdropHiddenForFX = false;
	float BattleCameraTravelElapsed = 0.f;
	float BattleCameraTravelDuration = .58f;
	float BattleCameraTravelStartDistance = 0.f, BattleCameraTravelEndDistance = 0.f;
	float BattleCameraTravelSafeDistance = 0.f;
	FVector BattleCameraTravelStartPan = FVector::ZeroVector, BattleCameraTravelEndPan = FVector::ZeroVector;
	FVector BattleCameraTravelStartFocusWorld = FVector::ZeroVector;
	FVector BattleCameraTravelEndFocusWorld = FVector::ZeroVector;
	FBox LastAdaptiveFramingBounds;
	bool bHasAdaptiveFramingBounds = false;
	int32 LastFramedTargetShipId = INDEX_NONE;
	TArray<int32> LastFramedThreatShipIds;
	float BattleFramingAspectRatioForTesting = 0.f;
	float BurstDistanceScale = 1.f;
	FString LastKillBurstName, LastKillFamily;
	FLinearColor LastRippleTint=FLinearColor(.42f,.78f,1.f,1.f);
	double LastRippleViewDepthCm=0.;
	EPaxSharedCombatKind KillFamilyOverride = EPaxSharedCombatKind::Explosion;
	float BattleYaw = 235.f;
	float BattlePitch = 35.f;
	FVector BattlePan = FVector::ZeroVector;
	int32 ActiveEffects = 0;
	float BattleImpactPunch = 0.f;
	float BattleShakeRemaining = 0.f, BattleShakeDuration = 0.f;
	float BattleShakeAmplitudeCm = 0.f, BattleShakeAngleDegrees = 0.f;
	float BattleShakePhase = 0.f, BattleHitStopRemaining = 0.f;
	FVector BattleShakeOffset = FVector::ZeroVector;
	FRotator BattleShakeRotation = FRotator::ZeroRotator;
	int32 ImpactShakeTriggerCount = 0, ImpactHitStopTriggerCount = 0;
	int32 ImpactHapticTriggerCount = 0, ImpactAudioTriggerCount = 0;
	int32 IncomingHapticTriggerCount = 0;
	int32 ShieldBreakTriggerCount = 0, ShieldBreakAudioTriggerCount = 0, ShieldBreakHapticTriggerCount = 0;
	int32 LastShieldBreakShipId = 0;
	float LastImpactHapticScale = 0.f, LastShieldBreakHapticScale = 0.f;
	float LastIncomingHapticPan = 0.f, LastIncomingHapticScale = 0.f;
	PaxHaptics::EKind LastIncomingHapticKind = PaxHaptics::EKind::Count;
	FString LastImpactAudioCue, LastShieldBreakAudioCue;
	bool bLastImpactHeavy = false;
	int32 NextEffectSlot = 0;
	bool bObserved = false;
	bool bRefreshing = false;
	bool bRichEffectPool = false;
	float PresentationDelta = 0.f;
	TArray<int32> SelectedShipIds;
	int32 VisibleSelectedShips = 0;
	int32 VisibleDestinations = 0;
	bool bMarkerMaterialsReady = false;
};
