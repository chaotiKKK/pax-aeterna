#pragma once

#include "CoreMinimal.h"
#include "Components/ActorComponent.h"
#include "GameFramework/Actor.h"

#include "PaxOrbitCamera.generated.h"

class UCameraComponent;
class USceneComponent;

/**
 * Orbit-Kamera (Task 4, M3): Positioniert eine Kamera auf einer Sphaere um ein Ziel.
 * Orbit (Yaw/Pitch), Pan (Panebene) und Zoom (exponentiell) mit Klemmen;
 * Aenderungen werden sofort auf die UCameraComponent des Owners angewandt.
 * Negativer Pitch blickt von oberhalb der Kartenebene auf das Ziel.
 */
UCLASS()
class PAXGAME_API UPaxOrbitCameraComponent : public UActorComponent
{
	GENERATED_BODY()

public:
	UPaxOrbitCameraComponent();

	/**
	 * Dreht den Orbit: Yaw-Delta auf [0, 360) gewrappt (Fmod + Korrektur),
	 * Pitch-Delta auf [MinPitch, MaxPitch] geklemmt (beide in Grad).
	 */
	void Orbit(float YawDeltaDegrees, float PitchDeltaDegrees);

	/**
	 * Verschiebt das Ziel in der Panebene: Kamera-Rechts und projizierter
	 * Kamera-Vorwaerts aus dem Orbit-Yaw (immer flach auf Z=0).
	 */
	void Pan(float RightDelta, float ForwardDelta);

	/** Absolute Zoom-Klemme der Spielerkamera: Zoomfaktor 0,5x bis 4x um den Basisabstand. */
	static constexpr float MinZoomScale = 0.5f;
	static constexpr float MaxZoomScale = 4.0f;
	static constexpr float FocusTransitionSeconds = 0.25f;

	/** Veraendert die Distanz exponentiell: Distance *= 0.9^Delta (Delta < 0 = raus), geklemmt. */
	void Zoom(float Delta);
	/** Skaliert den Zoomfaktor 1:1 um Ratio (z.B. Pinch) und klemmt auf 0,5x..4x. */
	void ZoomByRatio(float Ratio);
	void SetZoomBaseDistance(float BaseDistance);
	float GetZoomBaseDistance() const { return ZoomBaseDistance; }
	/** Aktueller Zoomfaktor = Basisabstand / Distanz, geklemmt auf 0,5..4. */
	float GetZoomScale() const;

	/** Positioniert die Kamera des Owners auf der Orbit-Sphaere und richtet sie aufs Ziel aus. */
	void Apply();
	void SetMinimumDistance(float InMinimum);
    void SetDistanceBounds(double InMinimum,double InMaximum);
	void Focus(const FVector& InTarget, float InDistance);
	void FollowTarget(const FVector& InTarget);
	void TransitionTo(const FVector& InTarget, float InDistance, float InPitch, float InYaw, float Duration = FocusTransitionSeconds);
	void SmoothZoom(float Steps);
	virtual void TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction) override;

	float GetDistance() const { return Distance; }
    float GetMaximumDistance() const {return ActiveMaximumDistance;}
	float GetYaw() const { return OrbitYaw; }
	float GetPitch() const { return OrbitPitch; }
	const FVector& GetTarget() const { return Target; }

	/** Klemm-Konstanten (Scale-Konvention der Galaxiekarte: 500..150000 cm). */
	static constexpr float MinDistance = 500.0f;
	static constexpr float MaxDistance = 150000.0f;
	static constexpr float MinPitch = -85.0f;
	static constexpr float MaxPitch = 85.0f;

protected:
	/** Orbit-Zentrum in Weltkoordinaten. */
	UPROPERTY()
	FVector Target = FVector::ZeroVector;

	/** Orbit-Yaw in Grad, gewrappt auf [0, 360). */
	UPROPERTY()
	float OrbitYaw = 0.0f;

	/** Orbit-Pitch in Grad, geklemmt auf [MinPitch, MaxPitch] (negativ = von oben). */
	UPROPERTY()
	float OrbitPitch = -30.0f;

	/** Abstand Kamera-Ziel in cm, geklemmt auf [MinDistance, MaxDistance]. */
	UPROPERTY()
	float Distance = 60000.0f;
	float ActiveMinimumDistance = MinDistance;
    float ActiveMaximumDistance = MaxDistance;
    float ZoomBaseDistance = 60000.0f;
private:
	void StartTransition(const FVector& InTarget, float InDistance, float InPitch, float InYaw, float Duration, bool bSetZoomBase);
	void CancelTransition();
	bool bTransition = false;
	FVector FromTarget = FVector::ZeroVector, ToTarget = FVector::ZeroVector;
	float FromDistance = 0.f, ToDistance = 0.f;
	float FromPitch = 0.f, ToPitch = 0.f, FromYaw = 0.f, ToYaw = 0.f;
	float TransitionElapsed = 0.f, TransitionDuration = .65f;
};

/**
 * Kamera-Rig (Task 4, M3): Root mit UCameraComponent + UPaxOrbitCameraComponent.
 * BeginPlay uebertraegt die Startpose (Apply).
 */
UCLASS()
class PAXGAME_API APaxGalaxyCameraRig : public AActor
{
	GENERATED_BODY()

public:
	APaxGalaxyCameraRig();

	UCameraComponent* GetCameraComponent() const { return CameraComponent; }
	UPaxOrbitCameraComponent* GetOrbitComponent() const { return OrbitComponent; }

protected:
	virtual void BeginPlay() override;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<USceneComponent> RigRoot;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UCameraComponent> CameraComponent;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UPaxOrbitCameraComponent> OrbitComponent;
};
