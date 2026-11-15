#include "PaxLookDev.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/UObjectGlobals.h"

#include "PaxMaterialLibrary.h"

namespace
{
	// Buehnen-Masse (cm): Stern 20 m, Planeten 8..14 m, Schiffe 8 m.
	constexpr float StarScale = 400.0f;
	constexpr float PlanetOrbit[3] = { 9000.0f, 14000.0f, 20000.0f };
	constexpr float ShipOffset = 5000.0f;

	const TCHAR* SpherePath = TEXT("/Engine/BasicShapes/Sphere.Sphere");
}

APaxLookDevActor::APaxLookDevActor()
{
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("LookDevRoot"));
	SetRootComponent(Root);

	UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, SpherePath);

	Star = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Star"));
	Star->SetupAttachment(Root);
	Star->SetMobility(EComponentMobility::Movable);
	Star->bUseDefaultCollision = false;
	if (Sphere != nullptr) { Star->SetStaticMesh(Sphere); }

	Corona = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Corona"));
	Corona->SetupAttachment(Root);
	Corona->SetMobility(EComponentMobility::Movable);
	Corona->bUseDefaultCollision = false;
	if (Sphere != nullptr) { Corona->SetStaticMesh(Sphere); }

	Planets = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Planets"));
	Planets->SetupAttachment(Root);
	Planets->SetMobility(EComponentMobility::Movable);
	Planets->bUseDefaultCollision = false;
	if (Sphere != nullptr) { Planets->SetStaticMesh(Sphere); }

	Ships = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Ships"));
	Ships->SetupAttachment(Root);
	Ships->SetMobility(EComponentMobility::Movable);
	Ships->bUseDefaultCollision = false;
	if (Sphere != nullptr) { Ships->SetStaticMesh(Sphere); }
}

APaxLookDevActor* APaxLookDevActor::BuildStage(UWorld* World, int32 Mode)
{
	if (World == nullptr)
	{
		return nullptr;
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	APaxLookDevActor* Stage = World->SpawnActor<APaxLookDevActor>(APaxLookDevActor::StaticClass(),
		FVector::ZeroVector, FRotator::ZeroRotator, Params);
	if (Stage == nullptr)
	{
		return nullptr;
	}

	Stage->StageMode = Mode;
	Stage->RebuildStage();
	return Stage;
}

void APaxLookDevActor::RebuildStage()
{
	if (bBuilt)
	{
		return;
	}
	bBuilt = true;

	BuildStar();
	BuildPlanets();
	BuildShips();
	UpdateCamera();
}

void APaxLookDevActor::BuildStar()
{
	if (Star == nullptr)
	{
		return;
	}

	Star->SetWorldScale3D(FVector(StarScale));

	// Task 1 (M7): Stern = warmer Emissive-Kern (Spec §3.2: Sterne als Hauptlichtquelle).
	if (UMaterialInterface* Parent = UPaxMaterialLibrary::CreateEmissiveMaterial(this, TEXT("Color")))
	{
		if (UMaterialInstanceDynamic* MID = UPaxMaterialLibrary::CreateEmissiveInstance(this, Parent,
			FLinearColor(1.0f, 0.82f, 0.55f), TEXT("Color")))
		{
			Star->SetMaterial(0, MID);
		}
	}

	if (Corona != nullptr)
	{
		Corona->SetWorldScale3D(FVector(StarScale * 1.35f));
		if (UMaterialInterface* Parent = UPaxMaterialLibrary::CreateEmissiveMaterial(this, TEXT("Color")))
		{
			if (UMaterialInstanceDynamic* MID = UPaxMaterialLibrary::CreateEmissiveInstance(this, Parent,
				FLinearColor(1.0f, 0.55f, 0.25f), TEXT("Color")))
			{
				Corona->SetMaterial(0, MID);
			}
		}
	}

	StarCount = (Star != nullptr) ? 1 : 0;
}

void APaxLookDevActor::BuildPlanets()
{
	if (Planets == nullptr)
	{
		return;
	}

	Planets->ClearInstances();

	// Task 1 (M7): drei Welttypen (Fels, Ozean, Gas) mit eigenen Paletten.
	const FLinearColor Palette[3] = {
		FLinearColor(0.55f, 0.42f, 0.32f), // Fels
		FLinearColor(0.20f, 0.55f, 0.85f), // Ozean
		FLinearColor(0.85f, 0.72f, 0.45f)  // Gas
	};
	const float Scales[3] = { 5.0f, 7.0f, 9.0f };
	const float Angles[3] = { 20.0f, 140.0f, 260.0f };

	UMaterialInterface* Parent = UPaxMaterialLibrary::CreateEmissiveMaterial(this, TEXT("Color"));

	for (int32 Index = 0; Index < 3; ++Index)
	{
		const float Radians = FMath::DegreesToRadians(Angles[Index]);
		const FVector Pos(FMath::Cos(Radians) * PlanetOrbit[Index], FMath::Sin(Radians) * PlanetOrbit[Index], 0.0f);
		Planets->AddInstance(FTransform(FRotator::ZeroRotator, Pos, FVector(Scales[Index])));

		if (Parent != nullptr)
		{
			if (UMaterialInstanceDynamic* MID = UPaxMaterialLibrary::CreateEmissiveInstance(this, Parent, Palette[Index], TEXT("Color")))
			{
				Planets->SetMaterial(Index, MID);
			}
		}
	}

	PlanetCount = 3;
}

void APaxLookDevActor::BuildShips()
{
	if (Ships == nullptr)
	{
		return;
	}

	Ships->ClearInstances();

	// Task 1 (M7): Concordia (Cyan) gegen Korrath (Orange) – Fraktionscodierung (Spec §3.1).
	const FLinearColor Concordia(0.21f, 0.78f, 1.0f);
	const FLinearColor Korrath(1.0f, 0.42f, 0.16f);

	Ships->AddInstance(FTransform(FRotator::ZeroRotator, FVector(-ShipOffset, 0.0f, 600.0f), FVector(10.0f)));
	Ships->AddInstance(FTransform(FRotator::ZeroRotator, FVector(ShipOffset, 0.0f, 600.0f), FVector(10.0f)));

	UMaterialInterface* Parent = UPaxMaterialLibrary::CreateEmissiveMaterial(this, TEXT("Color"));
	if (Parent != nullptr)
	{
		if (UMaterialInstanceDynamic* A = UPaxMaterialLibrary::CreateEmissiveInstance(this, Parent, Concordia, TEXT("Color")))
		{
			Ships->SetMaterial(0, A);
		}
		if (UMaterialInstanceDynamic* B = UPaxMaterialLibrary::CreateEmissiveInstance(this, Parent, Korrath, TEXT("Color")))
		{
			Ships->SetMaterial(1, B);
		}
	}

	ShipCount = 2;
}

void APaxLookDevActor::UpdateCamera()
{
	// Task 1 (M7): 3/4-Blick von schrg unten auf die Buehne (Spec §3.4).
	CameraLocation = GetActorLocation() + FVector(0.0f, -34000.0f, 14000.0f);
	CameraRotation = (GetActorLocation() - CameraLocation).Rotation();
}