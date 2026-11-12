#include "PaxGalaxyMapActor.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Logging/LogMacros.h"
#include "UObject/ConstructorHelpers.h"

#include "FPaxSimTypes.h"      // aus PaxSim
#include "FGalaxyGenerator.h"  // aus PaxSim
#include "PaxMaterialLibrary.h"

APaxGalaxyMapActor::APaxGalaxyMapActor()
{
	MapRoot = CreateDefaultSubobject<USceneComponent>(TEXT("MapRoot"));
	MapRoot->SetMobility(EComponentMobility::Static); // Karte ist statisch (keine Mobility-Mismatch-Warnung beim Ankoppeln der Stern-Instanzen)
	SetRootComponent(MapRoot);

	StarsComponent = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Stars"));
	StarsComponent->SetupAttachment(MapRoot);
	StarsComponent->SetMobility(EComponentMobility::Static);
	StarsComponent->bUseDefaultCollision = true;

	// Einzige Asset-Abhaengigkeit: Engine-Basis-Form (Regel: keine eigenen Assets).
	static ConstructorHelpers::FObjectFinder<UStaticMesh> SphereMesh(TEXT("/Engine/BasicShapes/Sphere.Sphere"));
	if (SphereMesh.Succeeded())
	{
		StarsComponent->SetStaticMesh(SphereMesh.Object);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("PaxGalaxyMap: Sphere-Mesh nicht gefunden"));
	}

	PrimaryActorTick.bCanEverTick = false;
}

void APaxGalaxyMapActor::BeginPlay()
{
	Super::BeginPlay();

	if (!bBuilt)
	{
		BuildGalaxy(GalaxySeed, 8);
	}
}

void APaxGalaxyMapActor::BuildGalaxy(int32 Seed, int32 SystemCount)
{
	// Idempotenz: alte Instanzen verwerfen.
	StarSystemIds.Reset();
	StarPositions.Reset();
	StarsComponent->ClearInstances();
	GalaxySeed = Seed;

	const std::vector<FSimSystem> Systems = FGalaxyGenerator::Generate(Seed, SystemCount);
	StarMaterial = UPaxMaterialLibrary::CreateEmissiveMaterial(this, TEXT("StarColor"));
	StarsComponent->SetMaterial(0, UPaxMaterialLibrary::CreateEmissiveInstance(this, StarMaterial, FLinearColor(1.0f, 0.9f, 0.7f), TEXT("StarColor")));

	for (const FSimSystem& System : Systems)
	{
		const FVector WorldPosition(System.PositionX * MapScale, System.PositionY * MapScale, 0.0f);
		StarSystemIds.Add(System.Id);
		StarPositions.Add(WorldPosition);
		StarsComponent->AddInstance(FTransform(FRotator::ZeroRotator, WorldPosition, FVector(0.5f))); // Sternradius ~50 cm
	}

	bBuilt = true;
}

FVector APaxGalaxyMapActor::FindStarPositionById(int32 SystemId) const
{
	const int32 Index = StarSystemIds.IndexOfByKey(SystemId);
	if (Index == INDEX_NONE)
	{
		UE_LOG(LogTemp, Warning, TEXT("PaxGalaxyMap: System-Id %d nicht gefunden"), SystemId);
		return FVector::ZeroVector;
	}
	return StarPositions[Index];
}
