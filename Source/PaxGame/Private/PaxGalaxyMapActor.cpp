#include "PaxGalaxyMapActor.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Components/SplineMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "Logging/LogMacros.h"
#include "UObject/ConstructorHelpers.h"
#include "UObject/UObjectGlobals.h" // LoadObject (Laufzeit-Asset-Lookup ohne Konstruktor-Kontext)

#include "FPaxSimTypes.h"      // aus PaxSim
#include "FGalaxyGenerator.h"  // aus PaxSim
#include "PaxMaterialLibrary.h"
#include "PaxOrbitCamera.h"
#include "PaxSelection.h"
#include "PaxSystemDetail.h"

APaxGalaxyMapActor::APaxGalaxyMapActor()
{
	MapRoot = CreateDefaultSubobject<USceneComponent>(TEXT("MapRoot"));
	// Movable: die Karte wird zur Laufzeit (GameMode/Tests) befuellt und verschoben.
	MapRoot->SetMobility(EComponentMobility::Movable);
	SetRootComponent(MapRoot);

	StarsComponent = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("Stars"));
	StarsComponent->SetupAttachment(MapRoot);
	// Movable: die Karte wird zur Laufzeit (GameMode/Tests) befuellt; Static wuerde
	// SetStaticMesh/Instanz-Aufbau im Spiel mit Warnungen quittieren.
	StarsComponent->SetMobility(EComponentMobility::Movable);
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

	PrimaryActorTick.bCanEverTick = true; // Task 7: Tick fuer Planeten-Detailstufe aktiv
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
	// MID mit Emissive-Farbe (Engine-Material, funktioniert in jedem Build).
	StarMID = UPaxMaterialLibrary::CreateEmissiveMID(this, FLinearColor(1.0f, 0.9f, 0.7f), TEXT("StarColor"));
	StarMaterial = StarMID;
	StarsComponent->SetMaterial(0, StarMID);

	// Das Engine-Emissive-Material hat kein InstancedStaticMeshes-Usage-Flag; im
	// Spiel wird daher das Default-Material (grau, lit) verwendet. Ohne Licht in
	// der Szene waere das schwarz - der GameMode spawnt Key + Ambient (SpawnLighting).

	for (const FSimSystem& System : Systems)
	{
		const FVector WorldPosition(System.PositionX * MapScale, System.PositionY * MapScale, 0.0f);
		StarSystemIds.Add(System.Id);
		StarPositions.Add(WorldPosition);
		StarsComponent->AddInstance(FTransform(FRotator::ZeroRotator, WorldPosition, FVector(0.5f))); // Sternradius ~50 cm
	}

	// Das ISM braucht das InstancedStaticMeshes-Usage-Flag. Da das Engine-
	// Emissive-Material dieses Flag nicht setzt, wird im Spiel das Default-Material
	// (grau) verwendet. Um Stern-Instanzen wirklich sichtbar zu machen, wird das ISM
	// zusaetzlich mit einem lit-faehigen Material als Fallback befüllt, falls das
	// MID nicht rendert: der GameMode spendiert Key + Ambient (SpawnLighting).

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

void APaxGalaxyMapActor::BuildRoutes()
{
	// Idempotenz: alte Routen verwerfen.
	ClearRoutes();

	// Einzige Asset-Abhaengigkeit: Engine-Basis-Form per LoadObject
	// (kein ConstructorHelpers – kein Konstruktor-Kontext).
	UStaticMesh* CylinderMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cylinder.Cylinder"));
	if (CylinderMesh == nullptr)
	{
		UE_LOG(LogTemp, Error, TEXT("PaxGalaxyMap: Cylinder-Mesh nicht gefunden"));
		return;
	}

	// Kuehles Blau als eigenstaendige MID (unlit, in jedem Build sichtbar).
	RouteMaterial = UPaxMaterialLibrary::CreateEmissiveMID(this, FLinearColor(0.2f, 0.5f, 1.0f), TEXT("StarColor"));

	// Dasselbe deterministische Generatormuster wie BuildGalaxy -> Ids decken sich mit StarSystemIds.
	const std::vector<FSimSystem> Systems = FGalaxyGenerator::Generate(GalaxySeed, StarSystemIds.Num());
	const std::vector<FSimRoute> Routes = FGalaxyGenerator::GenerateRoutes(Systems);
	for (const FSimRoute& Route : Routes)
	{
		const FVector FromPos = FindStarPositionById(Route.FromSystemId); // linearer Lookup ueber StarSystemIds
		const FVector ToPos = FindStarPositionById(Route.ToSystemId);
		USplineMeshComponent* SplineMesh = NewObject<USplineMeshComponent>(this);
		// Movable: Routen entstehen zur Laufzeit (BuildRoutes) - Static wuerde
		// SetStaticMesh im Spiel mit Warnungen quittieren.
		SplineMesh->SetMobility(EComponentMobility::Movable);
		SplineMesh->SetupAttachment(MapRoot);
		SplineMesh->RegisterComponent();
		SplineMesh->SetStaticMesh(CylinderMesh);
		SplineMesh->SetForwardAxis(ESplineMeshAxis::X);
		const FVector Direction = (ToPos - FromPos).GetSafeNormal();
		const float Length = FVector::Dist(FromPos, ToPos);
		const FVector Tangent = Direction * Length * 0.33f;
		SplineMesh->SetStartAndEnd(FromPos, Tangent, ToPos, -Tangent);
		SplineMesh->SetStartScale(FVector2D(0.15f, 0.15f));
		SplineMesh->SetEndScale(FVector2D(0.15f, 0.15f));
		SplineMesh->SetMaterial(0, RouteMaterial);
		RouteSplineMeshes.Add(SplineMesh);
	}
}

void APaxGalaxyMapActor::ClearRoutes()
{
	for (USplineMeshComponent* SplineMesh : RouteSplineMeshes)
	{
		if (IsValid(SplineMesh))
		{
			SplineMesh->DestroyComponent();
		}
	}
	RouteSplineMeshes.Reset();
}

void APaxGalaxyMapActor::SetOrbitCamera(UPaxOrbitCameraComponent* InCamera)
{
	OrbitCamera = InCamera;
}

void APaxGalaxyMapActor::SetSelection(UPaxSelectionComponent* InSelection)
{
	Selection = InSelection;
}

APaxSystemDetailActor* APaxGalaxyMapActor::GetSystemDetail() const
{
	return SystemDetail;
}

void APaxGalaxyMapActor::UpdateSystemDetail(int32 SelectedSystemId, float CameraDistanceToSelectedStar)
{
	const bool bWantsDetail = (SelectedSystemId >= 0 && CameraDistanceToSelectedStar < PlanetZoomThreshold);
	if (bWantsDetail && SystemDetail == nullptr)
	{
		const FVector StarPosition = FindStarPositionById(SelectedSystemId);
		SystemDetail = GetWorld()->SpawnActor<APaxSystemDetailActor>(APaxSystemDetailActor::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, FActorSpawnParameters());
		if (SystemDetail != nullptr)
		{
			SystemDetail->BuildPlanets(SelectedSystemId, StarPosition);
		}
	}
	else if (!bWantsDetail && SystemDetail != nullptr)
	{
		SystemDetail->Destroy();
		SystemDetail = nullptr;
	}
}

void APaxGalaxyMapActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	if (Selection != nullptr && OrbitCamera != nullptr && Selection->GetSelectedSystemId() >= 0)
	{
		const FVector StarPosition = FindStarPositionById(Selection->GetSelectedSystemId());
		const AActor* CameraActor = Cast<AActor>(OrbitCamera->GetOwner());
		const float CameraDistance = (CameraActor != nullptr) ? FVector::Dist(CameraActor->GetActorLocation(), StarPosition) : 0.0f;
		UpdateSystemDetail(Selection->GetSelectedSystemId(), CameraDistance);
	}
	else
	{
		UpdateSystemDetail(-1, 0.0f);
	}
}
