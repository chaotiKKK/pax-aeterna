#include "PaxBattleSequence.h"

#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Logging/LogMacros.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/UObjectGlobals.h"

#include "PaxMaterialLibrary.h"

namespace
{
	// Basis-Groessen: Schiff ~8 m, Formation ±40 m.
	constexpr float ShipScale = 8.0f;
	constexpr float FormationOffset = 4000.0f;
	constexpr float FormationSpread = 1200.0f;
	constexpr int32 ShipsPerSide = 3;
}

APaxBattleSequenceActor::APaxBattleSequenceActor()
{
	BattleRoot = CreateDefaultSubobject<USceneComponent>(TEXT("BattleRoot"));
	SetRootComponent(BattleRoot);

	AttackerFleet = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("AttackerFleet"));
	AttackerFleet->SetupAttachment(BattleRoot);
	AttackerFleet->SetMobility(EComponentMobility::Movable);
	AttackerFleet->bUseDefaultCollision = false;

	DefenderFleet = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("DefenderFleet"));
	DefenderFleet->SetupAttachment(BattleRoot);
	DefenderFleet->SetMobility(EComponentMobility::Movable);
	DefenderFleet->bUseDefaultCollision = false;

	if (UStaticMesh* SphereMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")))
	{
		AttackerFleet->SetStaticMesh(SphereMesh);
		DefenderFleet->SetStaticMesh(SphereMesh);
	}
	else
	{
		UE_LOG(LogTemp, Warning, TEXT("PaxBattleSequence: Sphere-Mesh nicht gefunden"));
	}

	PrimaryActorTick.bCanEverTick = true;
}

void APaxBattleSequenceActor::SetBattleLocation(const FVector& InLocation)
{
	SetActorLocation(InLocation);
}

void APaxBattleSequenceActor::BeginPlay()
{
	Super::BeginPlay();
	BuildFleets();
}

void APaxBattleSequenceActor::BuildFleets()
{
	if (bBuilt)
	{
		return;
	}
	bBuilt = true;

	AttackerFleet->ClearInstances();
	DefenderFleet->ClearInstances();

	// Angreifer links, Verteidiger rechts; je 3 Schiffe in Formation.
	for (int32 Index = 0; Index < ShipsPerSide; ++Index)
	{
		const float Spread = (static_cast<float>(Index) - 1.0f) * FormationSpread;
		AttackerFleet->AddInstance(FTransform(FRotator::ZeroRotator, FVector(-FormationOffset, Spread, 0.0f), FVector(ShipScale)));
		DefenderFleet->AddInstance(FTransform(FRotator::ZeroRotator, FVector(FormationOffset, Spread, 0.0f), FVector(ShipScale)));
	}

	// Fraktionsfarben (nur Sichtbarkeit, kein Gameplay-Effekt).
	if (UMaterialInterface* AttackerParent = UPaxMaterialLibrary::CreateEmissiveMaterial(this, TEXT("Color")))
	{
		if (UMaterialInstanceDynamic* AttackerMID = UPaxMaterialLibrary::CreateEmissiveInstance(this, AttackerParent, FLinearColor(0.25f, 0.55f, 1.0f), TEXT("Color")))
		{
			AttackerFleet->SetMaterial(0, AttackerMID);
		}
	}
	if (UMaterialInterface* DefenderParent = UPaxMaterialLibrary::CreateEmissiveMaterial(this, TEXT("Color")))
	{
		if (UMaterialInstanceDynamic* DefenderMID = UPaxMaterialLibrary::CreateEmissiveInstance(this, DefenderParent, FLinearColor(1.0f, 0.35f, 0.15f), TEXT("Color")))
		{
			DefenderFleet->SetMaterial(0, DefenderMID);
		}
	}
}

void APaxBattleSequenceActor::BuildFromRounds(const TArray<int32>& InAttackerHullAfter, const TArray<int32>& InDefenderHullAfter,
	const TArray<int32>& InAttackerShieldAfter, const TArray<int32>& InDefenderShieldAfter,
	const TArray<bool>& InRetreated)
{
	AttackerHullTrack = InAttackerHullAfter;
	DefenderHullTrack = InDefenderHullAfter;
	AttackerShieldTrack = InAttackerShieldAfter;
	DefenderShieldTrack = InDefenderShieldAfter;
	RetreatedTrack = InRetreated;

	const int32 RoundCount = AttackerHullTrack.Num();
	Duration = FMath::Max(1.0f, static_cast<float>(RoundCount) * RoundDuration);
	PlayedRounds = 0;
	Elapsed = 0.0f;
	bPlaying = false;

	// Basis-Huellen fuer die Visual-Skalierung: hoechster Wert der Zeitachse.
	int32 MaxAttacker = 1;
	int32 MaxDefender = 1;
	for (int32 Hull : AttackerHullTrack) { MaxAttacker = FMath::Max(MaxAttacker, Hull); }
	for (int32 Hull : DefenderHullTrack) { MaxDefender = FMath::Max(MaxDefender, Hull); }
	BaseAttackerHull = MaxAttacker;
	BaseDefenderHull = MaxDefender;
	CurrentAttackerHull = MaxAttacker;
	CurrentDefenderHull = MaxDefender;

	BuildFleets();
	UpdateFleetVisuals(CurrentAttackerHull, CurrentDefenderHull);
}

void APaxBattleSequenceActor::Play()
{
	if (!bBuilt)
	{
		BuildFleets();
	}
	Elapsed = 0.0f;
	PlayedRounds = 0;
	bPlaying = true;
}

void APaxBattleSequenceActor::SkipToEnd()
{
	const int32 RoundCount = AttackerHullTrack.Num();
	if (RoundCount == 0)
	{
		bPlaying = false;
		return;
	}
	Elapsed = Duration;
	PlayedRounds = RoundCount;
	CurrentAttackerHull = AttackerHullTrack[RoundCount - 1];
	CurrentDefenderHull = DefenderHullTrack[RoundCount - 1];
	UpdateFleetVisuals(CurrentAttackerHull, CurrentDefenderHull);
	bPlaying = false;
}

void APaxBattleSequenceActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!bPlaying)
	{
		return;
	}

	Elapsed += DeltaSeconds * Speed;
	const int32 RoundCount = AttackerHullTrack.Num();
	if (RoundCount == 0)
	{
		bPlaying = false;
		return;
	}

	// Runde aus der Zeitachse ableiten (RoundDuration pro Runde).
	const int32 TargetRound = FMath::Clamp(static_cast<int32>(Elapsed / RoundDuration), 0, RoundCount - 1);
	if (TargetRound >= PlayedRounds)
	{
		CurrentAttackerHull = AttackerHullTrack[TargetRound];
		CurrentDefenderHull = DefenderHullTrack[TargetRound];
		UpdateFleetVisuals(CurrentAttackerHull, CurrentDefenderHull);

		const FVector From = GetActorLocation() + FVector(-FormationOffset, 0.0f, 0.0f);
		const FVector To = GetActorLocation() + FVector(FormationOffset, 0.0f, 0.0f);
		SpawnTracer(From, To, true);

		PlayedRounds = TargetRound + 1;
	}

	if (Elapsed >= Duration)
	{
		bPlaying = false;
		UE_LOG(LogTemp, Log, TEXT("PaxBattleSequence: Sequenz beendet (%d Runden)"), PlayedRounds);
	}
}

void APaxBattleSequenceActor::UpdateFleetVisuals(int32 AttackerHull, int32 DefenderHull)
{
	if (!AttackerFleet || !DefenderFleet)
	{
		return;
	}

	// Skalierung schrumpft mit der Huelle (Radius ~8 m * Anteil).
	const float AttackerScale = ShipScale * FMath::Clamp(static_cast<float>(AttackerHull) / static_cast<float>(BaseAttackerHull), 0.15f, 1.0f);
	const float DefenderScale = ShipScale * FMath::Clamp(static_cast<float>(DefenderHull) / static_cast<float>(BaseDefenderHull), 0.15f, 1.0f);

	for (int32 Index = 0; Index < ShipsPerSide; ++Index)
	{
		const float Spread = (static_cast<float>(Index) - 1.0f) * FormationSpread;
		AttackerFleet->UpdateInstanceTransform(Index, FTransform(FRotator::ZeroRotator,
			FVector(-FormationOffset, Spread, 0.0f), FVector(AttackerScale)), /*bWorldSpace*/ false, /*bMarkRenderStateDirty*/ true, /*bTeleport*/ true);
		DefenderFleet->UpdateInstanceTransform(Index, FTransform(FRotator::ZeroRotator,
			FVector(FormationOffset, Spread, 0.0f), FVector(DefenderScale)), /*bWorldSpace*/ false, /*bMarkRenderStateDirty*/ true, /*bTeleport*/ true);
	}
}

void APaxBattleSequenceActor::SpawnTracer(const FVector& From, const FVector& To, bool bFromAttacker)
{
	// Ein heller Punkt auf der Angriffslinie – sichtbarer "Schuss".
	UInstancedStaticMeshComponent* Comp = bFromAttacker ? AttackerFleet : DefenderFleet;
	if (Comp == nullptr)
	{
		return;
	}
	const FVector Mid = (From + To) * 0.5f;
	const FVector Dir = (To - From).GetSafeNormal();
	const float Jitter = FMath::FRandRange(-1.0f, 1.0f) * 1500.0f;
	Comp->AddInstance(FTransform(FRotator::ZeroRotator, Mid + Dir * Jitter, FVector(2.0f)));
}