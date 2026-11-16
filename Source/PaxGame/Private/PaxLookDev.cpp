#include "PaxLookDev.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/SkyLightComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Engine/SkyLight.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "EngineUtils.h"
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

	// Task 7: Buehnen-Licht. Sterne sind emissive, Planeten/Schiffe brauchen PBR-Licht.
	constexpr float KeyIntensity = 22.0f;
	constexpr float FillIntensity = 9.0f;
	constexpr float RimIntensity = 14.0f;
	const FLinearColor KeyColor(1.0f, 0.94f, 0.86f);
	const FLinearColor FillColor(0.55f, 0.72f, 1.0f);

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

	// Task 7: Key + Fill. Ohne Licht bleiben die PBR-Buehnen schwarz.
	KeyLight = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("KeyLight"));
	KeyLight->SetupAttachment(StageRoot);
	KeyLight->SetMobility(EComponentMobility::Movable);
	KeyLight->SetIntensity(KeyIntensity);
	KeyLight->SetLightColor(KeyColor);
	KeyLight->SetWorldRotation(FRotator(-35.0f, 200.0f, 0.0f));

	FillLight = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("FillLight"));
	FillLight->SetupAttachment(StageRoot);
	FillLight->SetMobility(EComponentMobility::Movable);
	FillLight->SetIntensity(FillIntensity);
	FillLight->SetLightColor(FillColor);
	FillLight->SetWorldRotation(FRotator(-25.0f, 215.0f, 0.0f));

	// Task 7: Rim-Light aus dem Kamera-Raum, damit Silhouetten im Gefecht lesen.
	RimLight = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("RimLight"));
	RimLight->SetupAttachment(StageRoot);
	RimLight->SetMobility(EComponentMobility::Movable);
	RimLight->SetIntensity(RimIntensity);
	RimLight->SetLightColor(FLinearColor(0.75f, 0.85f, 1.0f));
	RimLight->SetWorldRotation(FRotator(-20.0f, 150.0f, 0.0f));
}

APaxLookDevActor* APaxLookDevActor::BuildStage(UWorld* World, int32 Mode)
{
	if (World == nullptr)
	{
		return nullptr;
	}

	// Task 7: Ambient (SkyLight) verhindert schwarze Schattenseiten.
	bool bHasSky = false;
	for (TActorIterator<ASkyLight> It(World); It; ++It) { bHasSky = true; break; }
	if (!bHasSky)
	{
		FActorSpawnParameters SkyParams;
		SkyParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		if (ASkyLight* Sky = World->SpawnActor<ASkyLight>(ASkyLight::StaticClass(),
			FVector::ZeroVector, FRotator::ZeroRotator, SkyParams))
		{
			if (USkyLightComponent* SkyComp = Sky->GetLightComponent())
			{
				// SLS_CapturedScene statt SLS_SpecifiedCubemap: die Engine-Default-
				// Cubemap liefert im Headless-Modus kein Licht.
				SkyComp->SetIntensity(1.8f);
				SkyComp->SetLightColor(FLinearColor(0.45f, 0.58f, 0.82f));
				SkyComp->SourceType = ESkyLightSourceType::SLS_CapturedScene;
				SkyComp->bLowerHemisphereIsBlack = false;
				SkyComp->RecaptureSky();
			}
		}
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
	const float Scales[3] = { 5.0f, 7.0f, 9.0f };
	// Task 7: Karte = 3 Planeten, Detail = 1 Welt (Hero).
	const int32 PlanetTotal = (StageMode == 3) ? 1 : 3;

	for (int32 Index = 0; Index < PlanetTotal; ++Index)
	{
		const float Radians = FMath::DegreesToRadians(Angles[Index]);
		// Modus 1 und 3 nutzen dieselben Orbits; nur die Kamera unterscheidet.
		const FVector Location(FMath::Cos(Radians) * PlanetOrbit[Index],
			FMath::Sin(Radians) * PlanetOrbit[Index], 0.0f);
		const float Scale = Scales[Index];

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
		const float Offsets[3] = { -6000.0f, 0.0f, 6000.0f };
		for (int32 Index = 0; Index < 3; ++Index)
		{
			AddShip(FString::Printf(TEXT("Concordia%d"), Index), nullptr,
				FVector(-8000.0f, Offsets[Index], 0.0f), 40.0f, FRotator::ZeroRotator, Concordia);
			AddShip(FString::Printf(TEXT("Korrath%d"), Index), nullptr,
				FVector(8000.0f, Offsets[Index], 0.0f), 40.0f, FRotator::ZeroRotator, Korrath);
		}
	}
	else if (StageMode == 3)
	{
		// Detail: eine Welt + ein Hero-Schiff im Orbit.
		AddShip(TEXT("Hero"), nullptr, FVector(9000.0f, 0.0f, 1200.0f), 26.0f,
			FRotator(0.0f, 45.0f, 0.0f), Concordia);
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
	// Task 1/7 (M7): 3/4-Blick je Modus (Spec §3.4). Die Kamera schaut auf den
	// jeweiligen Fokus (bei Gefecht/Detail nicht auf den Ursprung!).
	FVector Focus = GetActorLocation();
	CameraLocation = GetActorLocation() + FVector(0.0f, -34000.0f, 14000.0f);
	CameraRotation = (Focus - CameraLocation).Rotation();
	CameraRotation = (Focus - CameraLocation).Rotation();  // Blick auf den Fokus
}