#include "PaxLookDev.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/UObjectGlobals.h"

#include "PaxAssetLibrary.h"
#include "PaxMaterialLibrary.h"

namespace
{
	// Buehnen-Masse (UE-Einheiten, 1 uu = 1 cm).
	constexpr float StarScale = 400.0f;
	const float PlanetOrbit[3] = { 9000.0f, 14000.0f, 20000.0f };
	constexpr float ShipOffset = 5000.0f;

	const TCHAR* SpherePath = TEXT("/Engine/BasicShapes/Sphere.Sphere");

	const FLinearColor Concordia(0.21f, 0.78f, 1.0f);
	const FLinearColor Korrath(1.0f, 0.42f, 0.16f);
}

APaxLookDevActor::APaxLookDevActor()
{
	StageRoot = CreateDefaultSubobject<USceneComponent>(TEXT("LookDevRoot"));
	SetRootComponent(StageRoot);

	UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, SpherePath);

	Star = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Star"));
	Star->SetupAttachment(StageRoot);
	Star->SetMobility(EComponentMobility::Movable);
	Star->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (Sphere != nullptr) { Star->SetStaticMesh(Sphere); }

	Corona = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("Corona"));
	Corona->SetupAttachment(StageRoot);
	Corona->SetMobility(EComponentMobility::Movable);
	Corona->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (Sphere != nullptr) { Corona->SetStaticMesh(Sphere); }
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

UStaticMeshComponent* APaxLookDevActor::AddMesh(const FString& Name, UStaticMesh* Mesh, const FVector& Location,
	float Scale, UMaterialInterface* Material, const FRotator& Rotation)
{
	UStaticMeshComponent* Component = NewObject<UStaticMeshComponent>(this, *Name);
	if (Component == nullptr)
	{
		return nullptr;
	}

	Component->SetupAttachment(StageRoot);
	Component->SetMobility(EComponentMobility::Movable);
	Component->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	if (Mesh != nullptr)
	{
		Component->SetStaticMesh(Mesh);
	}
	else if (UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, SpherePath))
	{
		Component->SetStaticMesh(Sphere);
	}

	Component->RegisterComponent();
	Component->SetRelativeLocation(Location);
	Component->SetRelativeRotation(Rotation);
	Component->SetRelativeScale3D(FVector(Scale));

	if (Material != nullptr)
	{
		Component->SetMaterial(0, Material);
	}
	return Component;
}

void APaxLookDevActor::ClearStageMeshes()
{
	for (UStaticMeshComponent* Component : PlanetMeshes)
	{
		if (Component != nullptr) { Component->DestroyComponent(); }
	}
	PlanetMeshes.Reset();

	for (UStaticMeshComponent* Component : ShipMeshes)
	{
		if (Component != nullptr) { Component->DestroyComponent(); }
	}
	ShipMeshes.Reset();

	PlanetCount = 0;
	ShipCount = 0;
	ImportedMeshCount = 0;
}

void APaxLookDevActor::BuildStar()
{
	if (Star == nullptr)
	{
		return;
	}

	Star->SetRelativeScale3D(FVector(StarScale));
	if (UMaterialInstanceDynamic* MID = UPaxMaterialLibrary::CreateStarInstance(this, FLinearColor(1.0f, 0.82f, 0.55f), 12.0f))
	{
		Star->SetMaterial(0, MID);
	}

	if (Corona != nullptr)
	{
		Corona->SetRelativeScale3D(FVector(StarScale * 1.35f));
		if (UMaterialInstanceDynamic* MID = UPaxMaterialLibrary::CreateNebulaInstance(this, FLinearColor(1.0f, 0.45f, 0.18f), 0.35f))
		{
			Corona->SetMaterial(0, MID);
		}
	}

	StarCount = 1;
}

void APaxLookDevActor::BuildPlanets()
{
	ClearStageMeshes();

	UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, SpherePath);

	if (StageMode == 2)
	{
		// Gefecht: keine Planeten, nur Schiffe.
		PlanetCount = 0;
		return;
	}

	const float Angles[3] = { 20.0f, 140.0f, 260.0f };
	const float Scales[3] = { 5.0f, 7.0f, 9.0f };
	const int32 PlanetTotal = (StageMode == 3) ? 1 : 3;

	for (int32 Index = 0; Index < PlanetTotal; ++Index)
	{
		const float Radians = FMath::DegreesToRadians(Angles[Index]);
		const FVector Location = (StageMode == 3)
			? FVector(1400.0f, 600.0f, -200.0f)
			: FVector(FMath::Cos(Radians) * PlanetOrbit[Index], FMath::Sin(Radians) * PlanetOrbit[Index], 0.0f);
		const float Scale = (StageMode == 3) ? 16.0f : Scales[Index];

		UStaticMesh* Mesh = UPaxAssetLibrary::LoadPlanetMesh(Index);
		if (Mesh != nullptr) { ++ImportedMeshCount; }
		else { Mesh = Sphere; }

		UMaterialInstanceDynamic* Material = UPaxMaterialLibrary::CreatePlanetInstance(this, Index);
		if (UStaticMeshComponent* Component = AddMesh(FString::Printf(TEXT("Planet%d"), Index), Mesh, Location, Scale, Material))
		{
			PlanetMeshes.Add(Component);
		}
	}

	PlanetCount = PlanetMeshes.Num();
}

void APaxLookDevActor::BuildShips()
{
	if (StageMode == 0)
	{
		return;
	}

	UStaticMesh* Sphere = LoadObject<UStaticMesh>(nullptr, SpherePath);

	// Hero-Meshes: Kreuzer (Concordia) und Korvette (Korrath); Fallback Kugel.
	UStaticMesh* CruiserMesh = UPaxAssetLibrary::LoadShipMesh(1);
	UStaticMesh* CorvetteMesh = UPaxAssetLibrary::LoadShipMesh(0);
	if (CruiserMesh != nullptr) { ++ImportedMeshCount; }
	if (CorvetteMesh != nullptr) { ++ImportedMeshCount; }

	auto AddShip = [&](const FString& Name, UStaticMesh* Preferred, const FVector& Location, float Scale,
		const FRotator& Rotation, const FLinearColor& Accent)
	{
		UStaticMesh* Mesh = (Preferred != nullptr) ? Preferred : Sphere;
		UMaterialInstanceDynamic* Material = UPaxMaterialLibrary::CreateHullInstance(
			this, FLinearColor(0.32f, 0.35f, 0.40f), Accent);
		if (UStaticMeshComponent* Component = AddMesh(Name, Mesh, Location, Scale, Material, Rotation))
		{
			ShipMeshes.Add(Component);
		}
	};

	if (StageMode == 2)
	{
		// Zwei Formationen, die aufeinander zielen.
		const float Offsets[3] = { -900.0f, 0.0f, 900.0f };
		for (int32 Index = 0; Index < 3; ++Index)
		{
			AddShip(FString::Printf(TEXT("Concordia%d"), Index), CruiserMesh,
				FVector(-2600.0f, Offsets[Index], 300.0f), 8.0f, FRotator(0.0f, 0.0f, 0.0f), Concordia);
			AddShip(FString::Printf(TEXT("Korrath%d"), Index), CorvetteMesh,
				FVector(2600.0f, Offsets[Index], 300.0f), 8.0f, FRotator(0.0f, 180.0f, 0.0f), Korrath);
		}
	}
	else if (StageMode == 3)
	{
		AddShip(TEXT("Hero"), CruiserMesh, FVector(-700.0f, -200.0f, 120.0f), 22.0f, FRotator(0.0f, 25.0f, 0.0f), Concordia);
	}
	else
	{
		AddShip(TEXT("Concordia"), CruiserMesh, FVector(-ShipOffset, 0.0f, 600.0f), 10.0f, FRotator::ZeroRotator, Concordia);
		AddShip(TEXT("Korrath"), CorvetteMesh, FVector(ShipOffset, 0.0f, 600.0f), 10.0f, FRotator(0.0f, 180.0f, 0.0f), Korrath);
	}

	ShipCount = ShipMeshes.Num();
}

void APaxLookDevActor::UpdateCamera()
{
	// Task 1 (M7): 3/4-Blick je Modus (Spec §3.4).
	switch (StageMode)
	{
	case 2:
		CameraLocation = GetActorLocation() + FVector(0.0f, -14000.0f, 3200.0f);
		break;
	case 3:
		CameraLocation = GetActorLocation() + FVector(900.0f, -2600.0f, 700.0f);
		break;
	default:
		CameraLocation = GetActorLocation() + FVector(0.0f, -34000.0f, 14000.0f);
		break;
	}
	CameraRotation = (GetActorLocation() - CameraLocation).Rotation();
}
