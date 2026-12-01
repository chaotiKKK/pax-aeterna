#include "PaxBattleSequence.h"

#include "Camera/CameraComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/SceneComponent.h"
#include "Engine/StaticMesh.h"
#include "Logging/LogMacros.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "UObject/UObjectGlobals.h"

#include "PaxMaterialLibrary.h"
#include "PaxAssetLibrary.h"
#include "PaxGameAudioSubsystem.h"

namespace
{
	// Basis-Groessen: Schiff ~8 m, Formation ±40 m.
	constexpr float ShipScale = 8.0f;
	constexpr float FormationOffset = 4000.0f;
	constexpr float FormationSpread = 1200.0f;
	constexpr int32 ShipsPerSide = 3;

	// Cinematic (Spec §4.5).
	constexpr float DefaultRoundDuration = 1.2f;
	constexpr float DollyDuration = 2.5f;
	constexpr int32 DebrisPerKill = 6;

	// Kamera-Dolly: Weitwinkel-Etablishing -> 3/4-Perspektive, leichte Handkamera.
	const FVector DollyStartOffset(-17000.0f, -17000.0f, 16000.0f);
	const FVector DollyEndOffset(-9000.0f, -13000.0f, 9500.0f);
	const float HandCameraAmplitude = 55.0f;
	const float HandCameraFrequency = 1.7f;

	//doF f/2.8: Cine-Kamera, ca. 2.8 = Blende; wir nutzen die Engine-Symbolik.
	constexpr float CineFStop = 2.8f;
	constexpr float CineFocalLength = 35.0f;

	// Effekt-Pool (Spec §4.5: <= 200 Quads, 2-3 gepoolte Lichter).
	constexpr int32 PoolSize = 200;
	constexpr int32 LightPoolSize = 3;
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

	// Effekt-Pool: Tracer/Impact/Funken/Trueummer teilen sich ein Quad-ISM.
	EffectPool = CreateDefaultSubobject<UInstancedStaticMeshComponent>(TEXT("EffectPool"));
	EffectPool->SetupAttachment(BattleRoot);
	EffectPool->SetMobility(EComponentMobility::Movable);
	EffectPool->bUseDefaultCollision = false;
	EffectPool->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	BattleCamera = CreateDefaultSubobject<UCameraComponent>(TEXT("BattleCamera"));
	BattleCamera->SetupAttachment(BattleRoot);
	BattleCamera->SetMobility(EComponentMobility::Movable);
	BattleCamera->SetFieldOfView(50.0f);
	BattleCamera->PostProcessSettings.bOverride_DepthOfFieldFstop = true;
	BattleCamera->PostProcessSettings.DepthOfFieldFstop = CineFStop;
	BattleCamera->PostProcessSettings.bOverride_DepthOfFieldFocalDistance = true;
	BattleCamera->PostProcessSettings.DepthOfFieldFocalDistance = 0.0f;
	BattleCamera->PostProcessSettings.bOverride_DepthOfFieldSensorWidth = true;
	BattleCamera->PostProcessSettings.DepthOfFieldSensorWidth = 36.0f;

	if (UStaticMesh* SphereMesh = LoadObject<UStaticMesh>(nullptr, TEXT("/Engine/BasicShapes/Sphere.Sphere")))
	{
		AttackerFleet->SetStaticMesh(SphereMesh);
		DefenderFleet->SetStaticMesh(SphereMesh);
		EffectPool->SetStaticMesh(SphereMesh);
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
	UStaticMesh* Cruiser = UPaxAssetLibrary::LoadShipMesh(1);
	UStaticMesh* Corvette = UPaxAssetLibrary::LoadShipMesh(0);
	if (Cruiser) { AttackerFleet->SetStaticMesh(Cruiser); AttackerMeshScale = 2400.f / FMath::Max(1.f, Cruiser->GetBounds().BoxExtent.X * 2.f); }
	if (Corvette) { DefenderFleet->SetStaticMesh(Corvette); DefenderMeshScale = 1800.f / FMath::Max(1.f, Corvette->GetBounds().BoxExtent.X * 2.f); }
	AttackerFleet->SetCastShadow(true); DefenderFleet->SetCastShadow(true);
	AttackerFleet->SetCollisionEnabled(ECollisionEnabled::NoCollision);
	DefenderFleet->SetCollisionEnabled(ECollisionEnabled::NoCollision);

	// Angreifer links, Verteidiger rechts; je 3 Schiffe in Formation.
	for (int32 Index = 0; Index < ShipsPerSide; ++Index)
	{
		const float Spread = (static_cast<float>(Index) - 1.0f) * FormationSpread;
		AttackerFleet->AddInstance(FTransform(FRotator::ZeroRotator, FVector(-FormationOffset, Spread * 1.8f, 0.0f), FVector(AttackerMeshScale)));
		DefenderFleet->AddInstance(FTransform(FRotator(0.f, 180.f, 0.f), FVector(FormationOffset, Spread * 1.8f, 0.0f), FVector(DefenderMeshScale)));
	}

	// Fraktionsfarben (nur Sichtbarkeit, kein Gameplay-Effekt).
	if (UMaterialInterface* AttackerParent = UPaxMaterialLibrary::LoadMaster(TEXT("M_PaxHull")))
	{
		if (UMaterialInstanceDynamic* AttackerMID = UPaxMaterialLibrary::CreateHullInstance(this, FLinearColor(.62f, .67f, .74f), FLinearColor(.15f, .65f, 1.f)))
		{
			for (int32 Slot = 0; Slot < AttackerFleet->GetNumMaterials(); ++Slot) { AttackerFleet->SetMaterial(Slot, AttackerMID); }
		}
	}
	if (UMaterialInterface* DefenderParent = UPaxMaterialLibrary::LoadMaster(TEXT("M_PaxHull")))
	{
		if (UMaterialInstanceDynamic* DefenderMID = UPaxMaterialLibrary::CreateHullInstance(this, FLinearColor(.48f, .46f, .42f), FLinearColor(1.f, .34f, .08f)))
		{
			for (int32 Slot = 0; Slot < DefenderFleet->GetNumMaterials(); ++Slot) { DefenderFleet->SetMaterial(Slot, DefenderMID); }
		}
	}

	// Effekt-Material (additiv, warm) fuer Tracer/Impact/Truemmer.
	if (UMaterialInterface* EffectParent = UPaxMaterialLibrary::LoadMaster(TEXT("M_PaxStar")))
	{
		if (UMaterialInstanceDynamic* EffectMID = UPaxMaterialLibrary::CreateStarInstance(this, FLinearColor(1.0f, 0.6f, 0.22f), 8.0f))
		{
			EffectPool->SetMaterial(0, EffectMID);
		}
	}

	// Kamera-Startpose (Dolly-Alpha 0).
	UpdateCameraDolly();
}

void APaxBattleSequenceActor::BuildFromRounds(const TArray<int32>& InAttackerHullAfter, const TArray<int32>& InDefenderHullAfter,
	const TArray<int32>& InAttackerShieldAfter, const TArray<int32>& InDefenderShieldAfter,
	const TArray<bool>& InRetreated)
{
	++PlaybackGeneration;
	AttackerHullTrack = InAttackerHullAfter;
	DefenderHullTrack = InDefenderHullAfter;
	AttackerShieldTrack = InAttackerShieldAfter;
	DefenderShieldTrack = InDefenderShieldAfter;
	RetreatedTrack = InRetreated;

	const int32 RoundCount = GetRoundCount();
	RoundDuration = DefaultRoundDuration;
	Duration = FMath::Max(1.0f, static_cast<float>(RoundCount) * RoundDuration);
	PlayedRounds = 0;
	Elapsed = 0.0f;
	CameraDollyAlpha = 0.0f;
	bPlaying = false;
	bFinishedBroadcast = false;
	bSkippingToEnd = false;
	bDestructionBroadcast = false;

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
	ResetEffectPool();
}

void APaxBattleSequenceActor::ResetEffectPool()
{
	if (EffectPool != nullptr)
	{
		EffectPool->ClearInstances();
	}
	EffectCursor = 0;
	ActiveEffectCount = 0;
	EffectLifetimes.Reset();
}

void APaxBattleSequenceActor::Play()
{
	if (!bBuilt)
	{
		BuildFleets();
	}
	++PlaybackGeneration;
	ResetEffectPool();
	Elapsed = 0.0f;
	PlayedRounds = 0;
	CameraDollyAlpha = 0.0f;
	bPlaying = true;
	bFinishedBroadcast = false;
	bSkippingToEnd = false;
	bDestructionBroadcast = false;
	SetActorHiddenInGame(false);
	CurrentAttackerHull = BaseAttackerHull; CurrentDefenderHull = BaseDefenderHull;
	UpdateFleetVisuals(CurrentAttackerHull, CurrentDefenderHull);
	UpdateCameraDolly();
}

void APaxBattleSequenceActor::SkipToEnd()
{
	if (bFinishedBroadcast || bSkippingToEnd) { return; }
	TGuardValue<bool> SkipGuard(bSkippingToEnd, true);
	const uint64 Generation = PlaybackGeneration;
	bPlaying = false;
	const int32 RoundCount = GetRoundCount();
	if (RoundCount == 0)
	{
		FinishSequence();
		return;
	}

	// Alle Runden als gespielt werten, ohne Effekte zu feuern.
	while (PlayedRounds < RoundCount)
	{
		const int32 Index = PlayedRounds++;
		CurrentAttackerHull = AttackerHullTrack[Index];
		CurrentDefenderHull = DefenderHullTrack[Index];
		OnRoundPlayed.Broadcast(Index);
		if (Generation != PlaybackGeneration || IsActorBeingDestroyed()) { return; }
	}

	Elapsed = Duration;
	PlayedRounds = RoundCount;
	CurrentAttackerHull = AttackerHullTrack[RoundCount - 1];
	CurrentDefenderHull = DefenderHullTrack[RoundCount - 1];
	UpdateFleetVisuals(CurrentAttackerHull, CurrentDefenderHull);

	// Zerstoerung am Ende melden (falls eine Seite auf 0 liegt).
	if (!bDestructionBroadcast && CurrentDefenderHull <= 0)
	{
		bDestructionBroadcast = true;
		OnFleetDestroyed.Broadcast(true);
	}
	else if (!bDestructionBroadcast && CurrentAttackerHull <= 0)
	{
		bDestructionBroadcast = true;
		OnFleetDestroyed.Broadcast(false);
	}
	if (Generation != PlaybackGeneration || IsActorBeingDestroyed()) { return; }

	CameraDollyAlpha = 1.0f;
	UpdateCameraDolly();
	FinishSequence();
}

void APaxBattleSequenceActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	AgeEffects(DeltaSeconds);

	if (!bPlaying)
	{
		return;
	}

	Advance(DeltaSeconds * Speed);
}

void APaxBattleSequenceActor::Advance(float DeltaSeconds)
{
	if (!bPlaying || bFinishedBroadcast || bSkippingToEnd) { return; }
	const uint64 Generation = PlaybackGeneration;
	const int32 RoundCount = GetRoundCount();
	if (RoundCount == 0)
	{
		FinishSequence();
		return;
	}

	Elapsed += DeltaSeconds;
	UpdateCameraDolly();

	// Runde aus der Zeitachse ableiten (RoundDuration pro Runde).
	const int32 TargetRound = FMath::Clamp(static_cast<int32>(Elapsed / RoundDuration), 0, RoundCount - 1);
	while (PlayedRounds <= TargetRound)
	{
		const int32 Index = PlayedRounds++;
		CurrentAttackerHull = AttackerHullTrack[Index];
		CurrentDefenderHull = DefenderHullTrack[Index];
		UpdateFleetVisuals(CurrentAttackerHull, CurrentDefenderHull);

		// Commit progress before callbacks: listeners may Skip, replace, or replay.
		OnRoundPlayed.Broadcast(Index);
		if (Generation != PlaybackGeneration || !bPlaying || IsActorBeingDestroyed()) { return; }

		// The battle-start notification announces the engagement; this quieter
		// notification opens each presented round, including the first.
		if (auto* Audio = UPaxGameAudioSubsystem::Get(this)) { Audio->NotifyRoundStart(Index); }

		const FVector From(-FormationOffset, 0.0f, 0.0f);
		const FVector To(FormationOffset, 0.0f, 0.0f);
		SpawnTracer(From, To, true);
		SpawnImpact(FVector(FormationOffset, FMath::Sin(Index * 2.1f) * FormationSpread, 0.0f));
		OnImpact.Broadcast();
		if (Generation != PlaybackGeneration || !bPlaying || IsActorBeingDestroyed()) { return; }

		if (!bDestructionBroadcast && CurrentDefenderHull <= 0)
		{
			bDestructionBroadcast = true;
			SpawnDebris(FVector(FormationOffset, 0.0f, 0.0f));
			OnFleetDestroyed.Broadcast(true);
		}
		else if (!bDestructionBroadcast && CurrentAttackerHull <= 0)
		{
			bDestructionBroadcast = true;
			SpawnDebris(FVector(-FormationOffset, 0.0f, 0.0f));
			OnFleetDestroyed.Broadcast(false);
		}
		if (Generation != PlaybackGeneration || !bPlaying || IsActorBeingDestroyed()) { return; }
	}

	if (Elapsed >= Duration)
	{
		Elapsed = Duration;
		CameraDollyAlpha = 1.0f;
		UpdateCameraDolly();
		UE_LOG(LogTemp, Log, TEXT("PaxBattleSequence: Sequenz beendet (%d Runden, %d Effekte)"),
			PlayedRounds, EffectCursor);
		FinishSequence();
	}
}

void APaxBattleSequenceActor::UpdateCameraDolly()
{
	// 2,5 s Dolly vom Weitwinkel in die 3/4-Perspektive (EaseOut).
	const float Raw = (CameraDollyDuration > 0.0f) ? FMath::Clamp(Elapsed / CameraDollyDuration, 0.0f, 1.0f) : 1.0f;
	CameraDollyAlpha = 1.0f - FMath::Pow(1.0f - Raw, 3.0f);

	if (BattleCamera == nullptr)
	{
		return;
	}

	// Leichte Handkamera (kleine, langsame Wackler).
	const float T = Elapsed;
	const FVector Hand(
		FMath::Sin(T * HandCameraFrequency * 0.7f) * HandCameraAmplitude,
		FMath::Cos(T * HandCameraFrequency * 0.9f) * HandCameraAmplitude * 0.6f,
		FMath::Sin(T * HandCameraFrequency * 1.3f) * HandCameraAmplitude * 0.35f);

	const FVector Offset = FMath::Lerp(DollyStartOffset, DollyEndOffset, CameraDollyAlpha) + Hand;
	BattleCamera->SetRelativeLocation(Offset);
	BattleCamera->SetRelativeRotation((FVector::ZeroVector - Offset).Rotation());
}

void APaxBattleSequenceActor::UpdateFleetVisuals(int32 AttackerHull, int32 DefenderHull)
{
	if (!AttackerFleet || !DefenderFleet)
	{
		return;
	}

	// Skalierung schrumpft mit der Huelle (Radius ~8 m * Anteil).
	const float AttackerScale = AttackerHull > 0 ? AttackerMeshScale : 0.0f;
	const float DefenderScale = DefenderHull > 0 ? DefenderMeshScale : 0.0f;

	for (int32 Index = 0; Index < ShipsPerSide; ++Index)
	{
		const float Spread = (static_cast<float>(Index) - 1.0f) * FormationSpread;
		AttackerFleet->UpdateInstanceTransform(Index, FTransform(FRotator::ZeroRotator,
			FVector(-FormationOffset, Spread * 1.8f, 0.0f), FVector(AttackerScale)), false, Index == ShipsPerSide - 1, true);
		DefenderFleet->UpdateInstanceTransform(Index, FTransform(FRotator(0.f, 180.f, 0.f),
			FVector(FormationOffset, Spread * 1.8f, 0.0f), FVector(DefenderScale)), false, Index == ShipsPerSide - 1, true);
	}
}

void APaxBattleSequenceActor::SpawnTracer(const FVector& From, const FVector& To, bool bFromAttacker)
{
 const FVector Direction = To - From;
 AddEffect(FTransform(Direction.Rotation(), (From + To) * .5f,
  FVector(Direction.Size() / 100.f, .065f, .065f)), .18f);
}
void APaxBattleSequenceActor::SpawnImpact(const FVector& Location)
{ AddEffect(FTransform(FRotator::ZeroRotator, Location, FVector(1.7f)), .28f); }
void APaxBattleSequenceActor::SpawnDebris(const FVector& Center)
{
 FRandomStream Random(42 + PlayedRounds);
 for (int32 Index = 0; Index < DebrisPerKill; ++Index)
 {
  const FVector Offset(Random.FRandRange(-800.f,800.f), Random.FRandRange(-800.f,800.f), Random.FRandRange(-250.f,250.f));
  AddEffect(FTransform(FRotator(0.f, Index * 53.f, 0.f), Center + Offset, FVector(.2f, .08f, .12f)), .65f);
 }
}
void APaxBattleSequenceActor::AddEffect(const FTransform& Transform, float Lifetime)
{
 if (!EffectPool) { return; }
 if (EffectPool->GetInstanceCount() >= EffectPoolSize)
 { RemoveEffect(0); }
 if (EffectPool->GetInstanceCount() >= EffectPoolSize) { return; }
 EffectPool->AddInstance(Transform); EffectLifetimes.Add(Lifetime);
 ActiveEffectCount = EffectPool->GetInstanceCount();
 EffectCursor = (EffectCursor + 1) % EffectPoolSize;
}
void APaxBattleSequenceActor::AgeEffects(float DeltaSeconds)
{
 for (int32 Index = EffectLifetimes.Num() - 1; Index >= 0; --Index)
 {
  EffectLifetimes[Index] -= DeltaSeconds;
  if (EffectLifetimes[Index] <= 0.f)
   { RemoveEffect(Index); }
 }
 ActiveEffectCount = EffectLifetimes.Num();
}
void APaxBattleSequenceActor::RemoveEffect(int32 Index)
{
 if (!EffectPool || !EffectLifetimes.IsValidIndex(Index)) { return; }
 const bool bSwap = EffectPool->SupportsRemoveSwap();
 if (!EffectPool->RemoveInstance(Index)) { return; }
 if (bSwap) { EffectLifetimes.RemoveAtSwap(Index); }
 else { EffectLifetimes.RemoveAt(Index); }
}
void APaxBattleSequenceActor::FinishSequence()
{
 if (bFinishedBroadcast) { return; }
 bPlaying = false; bFinishedBroadcast = true; ResetEffectPool();
 OnSequenceFinished.Broadcast();
}
