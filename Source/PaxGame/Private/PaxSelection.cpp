#include "PaxSelection.h"

#include "Components/StaticMeshComponent.h"
#include "Engine/EngineTypes.h"
#include "Engine/StaticMesh.h"
#include "GameFramework/Actor.h"
#include "Logging/LogMacros.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/UObjectGlobals.h"

#include "PaxMaterialLibrary.h"
#include "PaxGalaxyMapActor.h"

APaxSelectionRingActor::APaxSelectionRingActor()
{
	RingMesh = CreateDefaultSubobject<UStaticMeshComponent>(TEXT("RingMesh"));
	SetRootComponent(RingMesh);
	RingMesh->SetMobility(EComponentMobility::Static);
	RingMesh->bUseDefaultCollision = false;
	// Einzige Asset-Abhaengigkeit: Engine-BasicShape-Mesh.
	RingMesh->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")));
}

void APaxSelectionRingActor::SetRingScale(float XY, float Z)
{
	if (RingMesh != nullptr)
	{
		RingMesh->SetRelativeScale3D(FVector(XY, XY, Z));
	}
}

void UPaxSelectionComponent::Initialize(APaxGalaxyMapActor* InMap)
{
	Map = InMap;
}

bool UPaxSelectionComponent::SelectAtWorldPosition(const FVector& WorldPosition)
{
	if (Map == nullptr)
	{
		ClearSelection();
		return false;
	}

	int32 NearestIndex = INDEX_NONE;
	float NearestDistanceSq = SelectRadius * SelectRadius;
	const TArray<FVector>& Positions = Map->GetStarPositions();
	for (int32 Index = 0; Index < Positions.Num(); ++Index)
	{
		const float DistanceSq = FVector::DistSquared2D(WorldPosition, Positions[Index]);
		if (DistanceSq < NearestDistanceSq)
		{
			NearestDistanceSq = DistanceSq;
			NearestIndex = Index;
		}
	}

	if (NearestIndex == INDEX_NONE)
	{
		ClearSelection();
		return false;
	}

	SelectedSystemId = Map->GetStarSystemIds()[NearestIndex];
	UpdateSelectionRing(Map->GetStarPositions()[NearestIndex]);
	OnSystemSelected.Broadcast(SelectedSystemId);
	return true;
}

bool UPaxSelectionComponent::SelectAtWorldRay(const FVector& RayOrigin, const FVector& RayDirection)
{
	if (Map == nullptr || Map->GetStarsComponent() == nullptr)
	{
		ClearSelection();
		return false;
	}

	UWorld* World = Map->GetWorld();
	if (World == nullptr)
	{
		ClearSelection();
		return false;
	}

	FHitResult Hit;
	FCollisionQueryParams QueryParams;
	QueryParams.bTraceComplex = true;
	const FVector TraceEnd = RayOrigin + RayDirection * 500000.0f;
	if (!World->LineTraceSingleByChannel(Hit, RayOrigin, TraceEnd, ECC_Visibility, QueryParams) || Hit.Component == nullptr)
	{
		ClearSelection();
		return false;
	}

	const int32 InstanceIndex = Hit.Item;
	const TArray<int32>& SystemIds = Map->GetStarSystemIds();
	if (InstanceIndex < 0 || InstanceIndex >= SystemIds.Num())
	{
		ClearSelection();
		return false;
	}

	SelectedSystemId = SystemIds[InstanceIndex];
	UpdateSelectionRing(Map->GetStarPositions()[InstanceIndex]);
	OnSystemSelected.Broadcast(SelectedSystemId);
	return true;
}

void UPaxSelectionComponent::ClearSelection()
{
	SelectedSystemId = -1;
	if (SelectionRing != nullptr)
	{
		SelectionRing->Destroy();
		SelectionRing = nullptr;
	}
}

void UPaxSelectionComponent::UpdateSelectionRing(const FVector& StarPosition)
{
	// Idempotenz: alten Ring zerstoeren (falls vorhanden).
	if (SelectionRing != nullptr)
	{
		SelectionRing->Destroy();
		SelectionRing = nullptr;
	}

	if (Map == nullptr)
	{
		return;
	}

	UWorld* World = Map->GetWorld();
	if (World == nullptr)
	{
		return;
	}

	FActorSpawnParameters Params;
	APaxSelectionRingActor* Ring = World->SpawnActor<APaxSelectionRingActor>(APaxSelectionRingActor::StaticClass(), StarPosition, FRotator::ZeroRotator, Params);
	if (Ring == nullptr)
	{
		return;
	}
	Ring->SetRingScale(1.2f, 0.06f);

	// Emissive-Farbe ueber PaxMaterialLibrary (Parameter "StarColor") setzen.
	UMaterialInterface* RingMaterialParent = UPaxMaterialLibrary::CreateEmissiveMaterial(this, TEXT("StarColor"));
	UMaterialInstanceDynamic* RingMaterial = UPaxMaterialLibrary::CreateEmissiveInstance(this, RingMaterialParent, FLinearColor(0.1f, 0.9f, 1.0f), TEXT("StarColor"));
	if (RingMaterial != nullptr)
	{
		Ring->RingMesh->SetMaterial(0, RingMaterial);
		RingMaterial->SetVectorParameterValue(TEXT("StarColor"), FLinearColor(0.1f, 0.9f, 1.0f));
	}

	SelectionRing = Ring;
}
