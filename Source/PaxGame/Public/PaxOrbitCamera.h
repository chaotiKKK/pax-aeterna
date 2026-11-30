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

	/** Veraendert die Distanz exponentiell: Distance *= 0.9^Delta (Delta < 0 = raus), geklemmt. */
	void Zoom(float Delta);

	/** Positioniert die Kamera des Owners auf der Orbit-Sphaere und richtet sie aufs Ziel aus. */
	void Apply();
	void SetMinimumDistance(float InMinimum);
    void SetDistanceBounds(double InMinimum,double InMaximum);
	void Focus(const FVector& InTarget, float InDistance);
	void FollowTarget(const FVector& InTarget);
	void TransitionTo(const FVector& InTarget, float InDistance, float InPitch, float InYaw, float Duration = .65f);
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
private:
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
