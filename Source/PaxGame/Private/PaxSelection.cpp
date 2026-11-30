#include "PaxSelection.h"

#include "Engine/World.h"

#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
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
	UInstancedStaticMeshComponent* Segments = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("RingMesh"));
	RingMesh = Segments;
	SetRootComponent(RingMesh);
	RingMesh->SetMobility(EComponentMobility::Movable);
	RingMesh->bUseDefaultCollision = false;
	RingMesh->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	RingMesh->SetGenerateOverlapEvents(false);
	RingMesh->SetCastShadow(false);
	Segments->SetStaticMesh(LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Cube.Cube")));

	// Keep the legacy 50cm-radius scale convention while leaving the center empty.
	constexpr int32 SegmentCount = 96;
	constexpr float Radius = 50.0f;
	constexpr float Stroke = 2.5f;
	const float SegmentLength = 2.0f * PI * Radius / SegmentCount * 1.05f;
	for (int32 Index = 0; Index < SegmentCount; ++Index)
	{
		const float Angle = 2.0f * PI * Index / SegmentCount;
		Segments->AddInstance(FTransform(FRotator(0.0f, FMath::RadiansToDegrees(Angle) + 90.0f, 0.0f),
			FVector(FMath::Cos(Angle) * Radius, FMath::Sin(Angle) * Radius, 0.0f),
			FVector(SegmentLength / 100.0f, Stroke / 100.0f, 1.0f)));
	}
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
	// Galaxy and isolated system photospheres have different instance indices.
	const int32 SystemId=Map->GetSystemForStarComponent(Hit.GetComponent(),Hit.Item);
	if (SystemId<=0)
	{
		ClearSelection();
		return false;
	}

	SelectedSystemId = SystemId;
	UpdateSelectionRing(Map->FindStarPositionById(SystemId));
	OnSystemSelected.Broadcast(SelectedSystemId);
	return true;
}

void UPaxSelectionComponent::ClearSelection()
{
	const bool bHadSelection = SelectedSystemId >= 0;
	SelectedSystemId = -1;
	if (SelectionRing != nullptr)
	{
		SelectionRing->Destroy();
		SelectionRing = nullptr;
	}
	if (bHadSelection) { OnSystemSelected.Broadcast(-1); }
}

void UPaxSelectionComponent::UpdateSelectionRing(const FVector& StarPosition)
{
	if (Map == nullptr)
	{
		return;
	}

	UWorld* World = Map->GetWorld();
	if (World == nullptr)
	{
		return;
	}
	float RingScale=12.f;
	const auto* Stars=Map->GetStarsComponent();FTransform StarTransform;
	const int32 StarIndex=Map->GetStarSystemIds().IndexOfByKey(SelectedSystemId);
	if (Stars&&Stars->GetStaticMesh()&&StarIndex!=INDEX_NONE&&Stars->GetInstanceTransform(StarIndex,StarTransform,true))
	{
		const double Radius=Stars->GetStaticMesh()->GetBounds().BoxExtent.GetMax()*StarTransform.GetScale3D().GetAbsMax();
		RingScale=FMath::Max(12.f,float(Radius*1.2/50.));
	}

	if (APaxSelectionRingActor* Existing = Cast<APaxSelectionRingActor>(SelectionRing); IsValid(Existing))
	{
		Existing->SetActorLocation(StarPosition);
		Existing->SetRingScale(RingScale,.1f);
		return;
	}
	SelectionRing = nullptr;
	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	APaxSelectionRingActor* Ring = World->SpawnActor<APaxSelectionRingActor>(APaxSelectionRingActor::StaticClass(), StarPosition, FRotator::ZeroRotator, Params);
	if (Ring == nullptr)
	{
		return;
	}
	Ring->SetRingScale(RingScale, 0.1f); // Clear the visible photosphere; preserve the legacy 600cm minimum.

	// Emissive-Farbe ueber PaxMaterialLibrary (Parameter "StarColor").
	UMaterialInstanceDynamic* RingMaterial = UPaxMaterialLibrary::CreateStarInstance(this, FLinearColor(0.1f, 0.9f, 1.0f), 4.0f);
	if (RingMaterial != nullptr)
	{
		Ring->RingMesh->SetMaterial(0, RingMaterial);
	}

	SelectionRing = Ring;
}
