#include "PaxOrbitCamera.h"

#include "Camera/CameraComponent.h"
#include "Math/UnrealMathUtility.h"

UPaxOrbitCameraComponent::UPaxOrbitCameraComponent()
{
	PrimaryComponentTick.bCanEverTick = true;
	PrimaryComponentTick.bStartWithTickEnabled = false;
	PrimaryComponentTick.bTickEvenWhenPaused = true;
}

void UPaxOrbitCameraComponent::Orbit(float YawDeltaDegrees, float PitchDeltaDegrees)
{
	if (!FMath::IsFinite(YawDeltaDegrees) || !FMath::IsFinite(PitchDeltaDegrees)) { return; }
	CancelTransition();
	// Yaw auf [0, 360) wrappen (Fmod + Korrektur statt FMath::Wrap).
	OrbitYaw = FMath::Fmod(OrbitYaw + YawDeltaDegrees, 360.0f);
	if (OrbitYaw < 0.0f)
	{
		OrbitYaw += 360.0f;
	}
	OrbitPitch = FMath::Clamp(OrbitPitch + PitchDeltaDegrees, MinPitch, MaxPitch);
	Apply();
}

void UPaxOrbitCameraComponent::Pan(float RightDelta, float ForwardDelta)
{
	if (!FMath::IsFinite(RightDelta) || !FMath::IsFinite(ForwardDelta)) { return; }
	CancelTransition();
	// Panebene: Kamera-Rechts und projizierter Kamera-Vorwaerts aus dem Orbit-Yaw.
	const float YawRad = FMath::DegreesToRadians(OrbitYaw);
	const FVector Right(FMath::Sin(YawRad), FMath::Cos(YawRad), 0.0f);
	const FVector Forward(-Right.Y, Right.X, 0.0f);
	Target += Right * RightDelta + Forward * ForwardDelta;
	Apply();
}

void UPaxOrbitCameraComponent::Zoom(float Delta)
{
	if (!FMath::IsFinite(Delta)) { return; }
	CancelTransition();
	Distance = FMath::Clamp(Distance * FMath::Pow(0.9f, Delta), ActiveMinimumDistance, ActiveMaximumDistance);
	Apply();
}

void UPaxOrbitCameraComponent::SetMinimumDistance(float InMinimum)
{
	ActiveMinimumDistance = FMath::Clamp(InMinimum, MinDistance, ActiveMaximumDistance);
	Distance = FMath::Clamp(Distance, ActiveMinimumDistance, ActiveMaximumDistance);
	ToDistance = FMath::Clamp(ToDistance, ActiveMinimumDistance, ActiveMaximumDistance);
	ZoomBaseDistance = FMath::Clamp(ZoomBaseDistance, ActiveMinimumDistance, ActiveMaximumDistance);
	Apply();
}

void UPaxOrbitCameraComponent::SetDistanceBounds(double InMinimum,double InMaximum)
{
    if(!FMath::IsFinite(InMinimum)||!FMath::IsFinite(InMaximum)||InMinimum<=0.||InMaximum<InMinimum) return;
    ActiveMinimumDistance=float(FMath::Clamp(InMinimum,.01,1.e9));
    ActiveMaximumDistance=float(FMath::Clamp(InMaximum,double(ActiveMinimumDistance),1.e9));
    Distance=FMath::Clamp(Distance,ActiveMinimumDistance,ActiveMaximumDistance);
    ToDistance=FMath::Clamp(ToDistance,ActiveMinimumDistance,ActiveMaximumDistance);
    ZoomBaseDistance=FMath::Clamp(ZoomBaseDistance,ActiveMinimumDistance,ActiveMaximumDistance);Apply();
}

void UPaxOrbitCameraComponent::SetZoomBaseDistance(float BaseDistance)
{
	if (!FMath::IsFinite(BaseDistance) || BaseDistance <= 0.f) { return; }
	ZoomBaseDistance = FMath::Clamp(BaseDistance, ActiveMinimumDistance, ActiveMaximumDistance);
}

float UPaxOrbitCameraComponent::GetZoomScale() const
{
	return FMath::Clamp(ZoomBaseDistance / FMath::Max(Distance, 1.f), MinZoomScale, MaxZoomScale);
}

void UPaxOrbitCameraComponent::ZoomByRatio(float Ratio)
{
	if (!FMath::IsFinite(Ratio) || Ratio <= 0.f) { return; }
	CancelTransition();
	const float CurrentScale = FMath::Clamp(ZoomBaseDistance / FMath::Max(Distance, 1.f), MinZoomScale, MaxZoomScale);
	const float NextScale = FMath::Clamp(CurrentScale * Ratio, MinZoomScale, MaxZoomScale);
	Distance = FMath::Clamp(ZoomBaseDistance / NextScale, ActiveMinimumDistance, ActiveMaximumDistance);
	Apply();
}

void UPaxOrbitCameraComponent::Focus(const FVector& InTarget, float InDistance)
{
	if (InTarget.ContainsNaN() || !FMath::IsFinite(InDistance)) { return; }
	CancelTransition();
	Target = InTarget;
	Distance = FMath::Clamp(InDistance, ActiveMinimumDistance, ActiveMaximumDistance);
	ZoomBaseDistance = Distance;
	Apply();
}

void UPaxOrbitCameraComponent::FollowTarget(const FVector& InTarget)
{
	if (InTarget.ContainsNaN()) { return; }
	if (bTransition) { ToTarget = InTarget; return; }
	if (Target.Equals(InTarget,.001)) { return; }
	Target = InTarget;
	Apply();
}

void UPaxOrbitCameraComponent::CancelTransition()
{
	bTransition = false;
	SetComponentTickEnabled(false);
}

void UPaxOrbitCameraComponent::TransitionTo(const FVector& InTarget, float InDistance, float InPitch, float InYaw, float Duration)
{
	StartTransition(InTarget, InDistance, InPitch, InYaw, Duration, true);
}

void UPaxOrbitCameraComponent::StartTransition(const FVector& InTarget, float InDistance, float InPitch, float InYaw,
	float Duration, bool bSetZoomBase)
{
	if (InTarget.ContainsNaN() || !FMath::IsFinite(InDistance) || !FMath::IsFinite(InPitch)
		|| !FMath::IsFinite(InYaw) || !FMath::IsFinite(Duration)) { return; }
	FromTarget = Target; ToTarget = InTarget;
	FromDistance = Distance; ToDistance = FMath::Clamp(InDistance,ActiveMinimumDistance,ActiveMaximumDistance);
	if (bSetZoomBase) { ZoomBaseDistance = ToDistance; }
	FromPitch = OrbitPitch; ToPitch = FMath::Clamp(InPitch,MinPitch,MaxPitch);
	FromYaw = OrbitYaw; ToYaw = FromYaw + FMath::FindDeltaAngleDegrees(FromYaw,InYaw);
	TransitionElapsed = 0.f; TransitionDuration = FMath::Clamp(Duration,.01f,5.f);
	bTransition = true; SetComponentTickEnabled(true);
}

void UPaxOrbitCameraComponent::TickComponent(float DeltaTime, ELevelTick TickType, FActorComponentTickFunction* TickFunction)
{
	Super::TickComponent(DeltaTime, TickType, TickFunction);
	if (!bTransition || !FMath::IsFinite(DeltaTime) || DeltaTime <= 0.f) { return; }
	TransitionElapsed = FMath::Min(TransitionElapsed+DeltaTime,TransitionDuration);
	const float T = TransitionElapsed/TransitionDuration;
	// Ease-Out (quadratisch): schnell anlaufend, sanft ausrollend, ohne Ueberschwingen.
	const float A = 1.f - (1.f - T) * (1.f - T);
	Target = FMath::Lerp(FromTarget,ToTarget,double(A));
	Distance = FMath::Clamp(FMath::Lerp(FromDistance,ToDistance,A),ActiveMinimumDistance,ActiveMaximumDistance);
	OrbitPitch = FMath::Clamp(FMath::Lerp(FromPitch,ToPitch,A),MinPitch,MaxPitch);
	OrbitYaw = FMath::Fmod(FMath::Lerp(FromYaw,ToYaw,A)+360.f,360.f);
	Apply();
	if (T >= 1.f) { CancelTransition(); }
}

void UPaxOrbitCameraComponent::SmoothZoom(float Steps)
{
	if (!FMath::IsFinite(Steps)) { return; }
	const float PendingDistance = bTransition ? ToDistance : Distance;
	const float PendingScale = FMath::Clamp(ZoomBaseDistance / FMath::Max(PendingDistance, 1.f), MinZoomScale, MaxZoomScale);
	const float NextScale = FMath::Clamp(PendingScale * FMath::Pow(.9f, -Steps), MinZoomScale, MaxZoomScale);
	const float NextDistance = FMath::Clamp(ZoomBaseDistance / NextScale, ActiveMinimumDistance, ActiveMaximumDistance);
	StartTransition(bTransition ? ToTarget : Target, NextDistance, bTransition ? ToPitch : OrbitPitch,
		bTransition ? ToYaw : OrbitYaw, .18f, false);
}

void UPaxOrbitCameraComponent::Apply()
{
	const float YawRad = FMath::DegreesToRadians(OrbitYaw);
	const float PitchRad = FMath::DegreesToRadians(OrbitPitch);
	const FVector Offset(Distance * FMath::Cos(PitchRad) * FMath::Cos(YawRad),
	                     Distance * FMath::Cos(PitchRad) * FMath::Sin(YawRad),
	                     -Distance * FMath::Sin(PitchRad));
	if (AActor* Owner = GetOwner())
	{
		if (UCameraComponent* Camera = Owner->FindComponentByClass<UCameraComponent>())
		{
			const FVector CameraLocation = Target + Offset;
			Camera->SetWorldLocationAndRotation(CameraLocation, (-Offset).Rotation());
		}
	}
}

APaxGalaxyCameraRig::APaxGalaxyCameraRig()
{
	RigRoot = CreateDefaultSubobject<USceneComponent>(TEXT("RigRoot"));
	SetRootComponent(RigRoot);

	CameraComponent = CreateDefaultSubobject<UCameraComponent>(TEXT("Camera"));
	CameraComponent->SetupAttachment(RigRoot);

	OrbitComponent = CreateDefaultSubobject<UPaxOrbitCameraComponent>(TEXT("Orbit"));

	PrimaryActorTick.bCanEverTick = false;
}

void APaxGalaxyCameraRig::BeginPlay()
{
	Super::BeginPlay();
	if (OrbitComponent != nullptr)
	{
		OrbitComponent->Apply();
	}
}
