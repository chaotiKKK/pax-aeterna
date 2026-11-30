#include "PaxLookDev.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/UObjectGlobals.h"

#include "PaxAssetLibrary.h"
#include "PaxMaterialLibrary.h"
#include "PaxSceneLighting.h"

namespace
{
	// Buehnen-Masse (UE-Einheiten, 1 uu = 1 cm).
	constexpr float StarScale = 24.0f;
	const float PlanetOrbit[3] = { 4800.0f, 9000.0f, 14000.0f };
	constexpr float ShipOffset = 5000.0f;

	const TCHAR* SpherePath = TEXT("/Engine/BasicShapes/Sphere.Sphere");

	const FLinearColor Concordia(0.21f, 0.78f, 1.0f);
	const FLinearColor Korrath(1.0f, 0.42f, 0.16f);

	// Task 7: moderate Stern-Emission; bei 12 frisst Bloom die Szene (251er-Weiss).
	constexpr float StarEmission = 3.0f;
	constexpr float CoronaDensity = 0.20f;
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
	const FPaxSceneLights Lights = PaxSceneLighting::EnsureForWorld(GetWorld());
	KeyLight = Lights.Key;
	FillLight = Lights.Fill;
	RimLight = Lights.Rim;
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
		for (int32 Slot=0; Slot<FMath::Max(1,Component->GetNumMaterials()); ++Slot) { Component->SetMaterial(Slot,Material); }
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

	// Nur die Karte zeigt Stern + Korona; Battle/Detail blenden sie aus.
	const bool bShowStar = (StageMode == 1);
	Star->SetRelativeScale3D(FVector(StarScale));
	Star->SetRelativeLocation(FVector::ZeroVector);
	Star->SetVisibility(bShowStar);
	if (Corona != nullptr)
	{
		Corona->SetRelativeScale3D(FVector(StarScale * 1.35f));
		Corona->SetVisibility(bShowStar);
	}
	if (UMaterialInstanceDynamic* MID = UPaxMaterialLibrary::CreateStarInstance(this, FLinearColor(1.0f, 0.82f, 0.55f), StarEmission))
	{
		Star->SetMaterial(0, MID);
	}

	if (Corona != nullptr)
	{
		if (UMaterialInstanceDynamic* MID = UPaxMaterialLibrary::CreateNebulaInstance(this, FLinearColor(1.0f, 0.45f, 0.18f), CoronaDensity))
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
	// Modus 1 + 3: Planeten bauen (Modus 3 = eine Welt + Hero-Schiff).

	const float Angles[3] = { 20.0f, 140.0f, 260.0f };
	const float Radii[3] = { 550.0f, 800.0f, 1100.0f };
	// Task 7: Karte = 3 Planeten, Detail = 1 Welt (Hero).
	const int32 PlanetTotal = (StageMode == 3) ? 1 : 3;

	for (int32 Index = 0; Index < PlanetTotal; ++Index)
	{
		const float Radians = FMath::DegreesToRadians(Angles[Index]);
		// Modus 1 und 3 nutzen dieselben Orbits; nur die Kamera unterscheidet.
		const FVector MapPositions[3] = {FVector(-8000.f,-2500.f,0.f),FVector(8000.f,6500.f,0.f),FVector(0.f,14000.f,0.f)};
		const FVector Location = StageMode == 3 ? FVector(0.f,0.f,0.f) : MapPositions[Index];

		const int32 PlanetType = StageMode == 3 ? 1 : Index;
		UStaticMesh* Mesh = UPaxAssetLibrary::LoadPlanetMesh(PlanetType);
		if (Mesh != nullptr) { ++ImportedMeshCount; }
		else { Mesh = Sphere; }

		const float Scale = (StageMode == 3 ? 1900.f : Radii[Index]) / FMath::Max(1.f,Mesh->GetBounds().BoxExtent.GetMax());
		UMaterialInstanceDynamic* Material = UPaxMaterialLibrary::CreatePlanetInstance(this, PlanetType);
		if (UStaticMeshComponent* Component = AddMesh(FString::Printf(TEXT("Planet%d"), Index), Mesh, Location, Scale, Material))
		{
			PlanetMeshes.Add(Component);
			if (PlanetType == 1)
			{
				if (UMaterialInterface* Atmosphere = UPaxMaterialLibrary::LoadMaster(TEXT("M_PaxAtmosphere")))
				{
					UMaterialInstanceDynamic* MID = UMaterialInstanceDynamic::Create(Atmosphere,this);
					MID->SetVectorParameterValue(TEXT("Color"),FLinearColor(.12f,.42f,1.f));
					MID->SetScalarParameterValue(TEXT("Density"),.65f);
					AddMesh(FString::Printf(TEXT("Atmosphere%d"),Index),Mesh,Location,Scale*1.04f,MID);
				}
			}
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
		// Hero-Mesh: PBR-Hull. Fallback (kein Mesh): leuchtende Kugel in
		// Fraktionsfarbe, damit die Formation im Capture sichtbar bleibt.
		UMaterialInterface* Material = UPaxMaterialLibrary::CreateHullInstance(
			this, FLinearColor(0.58f, 0.62f, 0.68f), Accent);
		UStaticMesh* Mesh = Preferred;
		if (Mesh == nullptr)
		{
			Mesh = Sphere;
			if (UMaterialInstanceDynamic* Glow = UPaxMaterialLibrary::CreateEmissiveMID(this, Accent, TEXT("Color")))
			{
				Material = Glow;
			}
		}

		if (UStaticMeshComponent* Component = AddMesh(Name, Mesh, Location, Scale, Material, Rotation))
		{
			ShipMeshes.Add(Component);
		}
	};

	if (StageMode == 2)
	{
		// Zwei Formationen (je 3 Kugeln), mittig im Blickfeld der Karte.
		const float Offsets[3] = { -2400.0f, 0.0f, 2400.0f };
		for (int32 Index = 0; Index < 3; ++Index)
		{
			AddShip(FString::Printf(TEXT("Concordia%d"), Index), CruiserMesh,
				FVector(-4000.0f, Offsets[Index], 0.0f), 2400.f/FMath::Max(1.f,(CruiserMesh ? CruiserMesh->GetBounds().BoxExtent.X*2.f : 100.f)), FRotator::ZeroRotator, Concordia);
			AddShip(FString::Printf(TEXT("Korrath%d"), Index), CorvetteMesh,
				FVector(4000.0f, Offsets[Index], 0.0f), 1800.f/FMath::Max(1.f,(CorvetteMesh ? CorvetteMesh->GetBounds().BoxExtent.X*2.f : 100.f)), FRotator(0.f,180.f,0.f), Korrath);
		}
	}
	else if (StageMode == 3)
	{
		// Detail: eine Welt + ein Hero-Schiff im Orbit.
		AddShip(TEXT("Hero"), CruiserMesh, FVector(-2000.0f, -3000.0f, 700.0f), 2600.f/FMath::Max(1.f,(CruiserMesh ? CruiserMesh->GetBounds().BoxExtent.X*2.f : 100.f)),
			FRotator(0.0f, 45.0f, 0.0f), Concordia);
	}
	else
	{
		AddShip(TEXT("Concordia"), CruiserMesh, FVector(-ShipOffset, 0.0f, 600.0f), 2400.f/FMath::Max(1.f,(CruiserMesh ? CruiserMesh->GetBounds().BoxExtent.X*2.f : 100.f)), FRotator::ZeroRotator, Concordia);
		AddShip(TEXT("Korrath"), CorvetteMesh, FVector(ShipOffset, 0.0f, 600.0f), 1800.f/FMath::Max(1.f,(CorvetteMesh ? CorvetteMesh->GetBounds().BoxExtent.X*2.f : 100.f)), FRotator(0.0f, 180.0f, 0.0f), Korrath);
	}

	ShipCount = ShipMeshes.Num();
}

void APaxLookDevActor::UpdateCamera()
{
	// Task 1/7 (M7): 3/4-Blick je Modus (Spec §3.4). Die Kamera schaut auf den
	// jeweiligen Fokus (bei Gefecht/Detail nicht auf den Ursprung!).
	FVector Focus = GetActorLocation();
	CameraLocation = GetActorLocation() + (StageMode == 2 ? FVector(-10500.f,-15500.f,14000.f)
		: StageMode == 3 ? FVector(-3500.f,-9500.f,5500.f) : FVector(0.f,-25000.f,25000.f));
	CameraRotation = (Focus - CameraLocation).Rotation();
	CameraRotation = (Focus - CameraLocation).Rotation();  // Blick auf den Fokus
}
