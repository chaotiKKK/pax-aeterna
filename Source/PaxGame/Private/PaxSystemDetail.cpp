#include "PaxSystemDetail.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Logging/LogMacros.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/UObjectGlobals.h"

#include "PaxMaterialLibrary.h"

APaxSystemDetailActor::APaxSystemDetailActor()
{
	Root = CreateDefaultSubobject<USceneComponent>(TEXT("Root"));
	SetRootComponent(Root);
	PlanetsComponent = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Planets"));
	PlanetsComponent->SetupAttachment(Root);
	// Movable: Planeten entstehen zur Laufzeit (BuildPlanets).
	PlanetsComponent->SetMobility(EComponentMobility::Movable);
	PlanetsComponent->bUseDefaultCollision = true;

	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (SphereMesh.Succeeded())
	{
		PlanetsComponent->SetStaticMesh(SphereMesh.Object);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("PaxSystemDetail: Sphere-Mesh nicht gefunden"));
	}
}

void APaxSystemDetailActor::BuildPlanets(int32 SystemId, const FVector& StarPosition)
{
	PlanetPositions.Reset();
	PlanetOrbitRadii.Reset();
	PlanetMaterials.Reset();
	PlanetsComponent->ClearInstances();

	UStaticMesh* SphereMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (SphereMesh == nullptr)
	{
		UE_LOG(LogTemp, Error, TEXT("PaxSystemDetail: Sphere-Mesh nicht gefunden"));
		return;
	}
	PlanetsComponent->SetStaticMesh(SphereMesh);

	// Welttyp-Palette: Terran/Lava/Eis, Index = SystemId % 3.
	const FLinearColor Palette[3] = {
		FLinearColor(0.15f, 0.55f, 0.35f), // Terran
		FLinearColor(0.85f, 0.25f, 0.10f), // Lava
		FLinearColor(0.80f, 0.90f, 1.00f), // Eis
	};
	const int32 PaletteIndex = SystemId % 3;

	PlanetMaterial = UPaxMaterialLibrary::CreateEmissiveMID(this, Palette[PaletteIndex], TEXT("StarColor"));
	PlanetsComponent->SetMaterial(0, PlanetMaterial);
	PlanetMaterials.Add(PlanetMaterial);

	const float BaseAngle = 0.7f * static_cast<float>(SystemId % 16); // deterministische Bahnstreuung
	for (int32 Index = 0; Index < PlanetCount; ++Index)
	{
		const float OrbitRadius = BaseOrbitRadius * (Index + 1);
		const float Angle = BaseAngle + static_cast<float>(Index) * 2.1f;
		const FVector PlanetPosition(StarPosition.X + OrbitRadius * FMath::Cos(Angle),
		                         StarPosition.Y + OrbitRadius * FMath::Sin(Angle),
		                         StarPosition.Z);
		PlanetOrbitRadii.Add(OrbitRadius);
		PlanetPositions.Add(PlanetPosition);
		// Planetenradius ~6 m: bei nahem Kameraabstand deutlich sichtbar.
		PlanetsComponent->AddInstance(FTransform(FRotator::ZeroRotator, PlanetPosition, FVector(6.0f)));
	}
}

UMaterialInstanceDynamic* APaxSystemDetailActor::GetPlanetMaterial(int32 Index)
{
	return PlanetMaterials[static_cast<int32>(Index)];
}
