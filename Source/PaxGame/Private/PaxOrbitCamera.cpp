#include "PaxOrbitCamera.h"

#include "Camera/CameraComponent.h"
#include "Math/UnrealMathUtility.h"

UPaxOrbitCameraComponent::UPaxOrbitCameraComponent()
{
	PrimaryComponentTick.bCanEverTick = false;
}

void UPaxOrbitCameraComponent::Orbit(float YawDeltaDegrees, float PitchDeltaDegrees)
{
	// Yaw auf [0, 360) wrappen (Fmod + Korrektur statt FMath::Wrap).
	OrbitYaw = FMath::Fmod(OrbitYaw + YawDeltaDegrees, 360.0f);
	if (OrbitYaw < 0.0f)
	{
		OrbitYaw += 360.0f;
	}
	OrbitPitch = FMath::Clamp(OrbitPitch + PitchDeltaDegrees, MinPitch, MaxPitch);
}

void UPaxOrbitCameraComponent::Pan(float RightDelta, float ForwardDelta)
{
	// Panebene: Kamera-Rechts und projizierter Kamera-Vorwaerts aus dem Orbit-Yaw.
	const float YawRad = FMath::DegreesToRadians(OrbitYaw);
	const FVector Right(FMath::Sin(YawRad), FMath::Cos(YawRad), 0.0f);
	const FVector Forward(-Right.Y, Right.X, 0.0f);
	Target += Right * RightDelta + Forward * ForwardDelta;
}

void UPaxOrbitCameraComponent::Zoom(float Delta)
{
	Distance = FMath::Clamp(Distance * FMath::Pow(0.9f, Delta), MinDistance, MaxDistance);
}

void UPaxOrbitCameraComponent::Apply()
{
	const float YawRad = FMath::DegreesToRadians(OrbitYaw);
	const float PitchRad = FMath::DegreesToRadians(OrbitPitch);
	const FVector Offset(Distance * FMath::Cos(PitchRad) * FMath::Cos(YawRad),
	                     Distance * FMath::Cos(PitchRad) * FMath::Sin(YawRad),
	                     Distance * FMath::Sin(PitchRad));
	if (AActor* Owner = GetOwner())
	{
		if (UCameraComponent* Camera = Owner->FindComponentByClass<UCameraComponent>())
		{
			const FVector CameraLocation = Target + Offset;
			Camera->SetWorldLocation(CameraLocation);
			// Blick vom Kamerapunkt aufs Ziel (Rotation eines Richtungsvektors).
			Camera->SetWorldRotation((Target - CameraLocation).Rotation());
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
