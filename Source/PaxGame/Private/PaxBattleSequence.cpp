#include "PaxBattleSequence.h"

#include "Camera/CameraComponent.h"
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

	// Cinematic (Spec §4.5).
	constexpr float DefaultRoundDuration = 1.2f;
	constexpr float DollyDuration = 2.5f;
	constexpr int32 DebrisPerKill = 6;

	// Kamera-Dolly: Weitwinkel-Etablishing -> 3/4-Perspektive, leichte Handkamera.
	const FVector DollyStartOffset(-26000.0f, -2000.0f, 9000.0f);
	const FVector DollyEndOffset(-11000.0f, -7200.0f, 4200.0f);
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
	BattleCamera->PostProcessSettings.DepthOfFieldFocalDistance = 1200.0f;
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

	// Effekt-Material (additiv, warm) fuer Tracer/Impact/Truemmer.
	if (UMaterialInterface* EffectParent = UPaxMaterialLibrary::CreateEmissiveMaterial(this, TEXT("Color")))
	{
		if (UMaterialInstanceDynamic* EffectMID = UPaxMaterialLibrary::CreateEmissiveInstance(this, EffectParent, FLinearColor(1.0f, 0.78f, 0.35f), TEXT("Color")))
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
}

void APaxBattleSequenceActor::Play()
{
	if (!bBuilt)
	{
		BuildFleets();
	}
	Elapsed = 0.0f;
	PlayedRounds = 0;
	CameraDollyAlpha = 0.0f;
	bPlaying = true;
	UpdateCameraDolly();
}

void APaxBattleSequenceActor::SkipToEnd()
{
	const int32 RoundCount = GetRoundCount();
	if (RoundCount == 0)
	{
		bPlaying = false;
		return;
	}

	// Alle Runden als gespielt werten, ohne Effekte zu feuern.
	for (int32 Index = PlayedRounds; Index < RoundCount; ++Index)
	{
		CurrentAttackerHull = AttackerHullTrack[Index];
		CurrentDefenderHull = DefenderHullTrack[Index];
		OnRoundPlayed.Broadcast(Index);
	}

	Elapsed = Duration;
	PlayedRounds = RoundCount;
	CurrentAttackerHull = AttackerHullTrack[RoundCount - 1];
	CurrentDefenderHull = DefenderHullTrack[RoundCount - 1];
	UpdateFleetVisuals(CurrentAttackerHull, CurrentDefenderHull);

	// Zerstoerung am Ende melden (falls eine Seite auf 0 liegt).
	if (CurrentDefenderHull <= 0)
	{
		OnFleetDestroyed.Broadcast(true);
	}
	else if (CurrentAttackerHull <= 0)
	{
		OnFleetDestroyed.Broadcast(false);
	}

	CameraDollyAlpha = 1.0f;
	UpdateCameraDolly();
	bPlaying = false;
}

void APaxBattleSequenceActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);

	if (!bPlaying)
	{
		return;
	}

	Advance(DeltaSeconds * Speed);
}

void APaxBattleSequenceActor::Advance(float DeltaSeconds)
{
	const int32 RoundCount = GetRoundCount();
	if (RoundCount == 0)
	{
		bPlaying = false;
		return;
	}

	Elapsed += DeltaSeconds;
	UpdateCameraDolly();

	// Runde aus der Zeitachse ableiten (RoundDuration pro Runde).
	const int32 TargetRound = FMath::Clamp(static_cast<int32>(Elapsed / RoundDuration), 0, RoundCount - 1);
	if (TargetRound >= PlayedRounds)
	{
		for (int32 Index = PlayedRounds; Index <= TargetRound; ++Index)
		{
			CurrentAttackerHull = AttackerHullTrack[Index];
			CurrentDefenderHull = DefenderHullTrack[Index];
			UpdateFleetVisuals(CurrentAttackerHull, CurrentDefenderHull);

			// Treffer: Tracer + Impact-Quad + Funken (gepoolt).
			const FVector From = GetActorLocation() + FVector(-FormationOffset, 0.0f, 0.0f);
			const FVector To = GetActorLocation() + FVector(FormationOffset, 0.0f, 0.0f);
			SpawnTracer(From, To, true);
			SpawnImpact(GetActorLocation() + FVector(FormationOffset * 0.6f, FMath::FRandRange(-FormationSpread, FormationSpread), 0.0f));
			OnImpact.Broadcast();

			// Zerstoerung: 6 Truemmer an der getroffenen Seite.
			if (CurrentDefenderHull <= 0)
			{
				SpawnDebris(GetActorLocation() + FVector(FormationOffset, 0.0f, 0.0f));
				OnFleetDestroyed.Broadcast(true);
			}
			else if (CurrentAttackerHull <= 0)
			{
				SpawnDebris(GetActorLocation() + FVector(-FormationOffset, 0.0f, 0.0f));
				OnFleetDestroyed.Broadcast(false);
			}

			OnRoundPlayed.Broadcast(Index);
		}
		PlayedRounds = TargetRound + 1;
	}

	if (Elapsed >= Duration)
	{
		Elapsed = Duration;
		CameraDollyAlpha = 1.0f;
		UpdateCameraDolly();
		bPlaying = false;
		UE_LOG(LogTemp, Log, TEXT("PaxBattleSequence: Sequenz beendet (%d Runden, %d Effekte)"),
			PlayedRounds, EffectCursor);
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
	// Ein heller Punkt auf der Angriffslinie – sichtbarer "Schuss" (gepoolt).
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

void APaxBattleSequenceActor::SpawnImpact(const FVector& Location)
{
	if (EffectPool == nullptr)
	{
		return;
	}
	// Additive Huelle am Einschlagpunkt (gepooltes Quad, rotiert).
	EffectPool->AddInstance(FTransform(FRotator::ZeroRotator, Location, FVector(3.0f)));
	EffectCursor = (EffectCursor + 1) % EffectPoolSize;
	ActiveEffectCount = FMath::Min(EffectPool->GetInstanceCount(), EffectPoolSize);

	// Pool-Groesse stabil halten: aelteste Instanz entfernen, wenn ueber Budget.
	while (EffectPool->GetInstanceCount() > EffectPoolSize)
	{
		EffectPool->RemoveInstance(0);
	}
	ActiveEffectCount = FMath::Min(EffectPool->GetInstanceCount(), EffectPoolSize);
}

void APaxBattleSequenceActor::SpawnDebris(const FVector& Center)
{
	if (EffectPool == nullptr)
	{
		return;
	}

	// 6 Trueummer-Quad-Instanzen (gepoolt, wilde Rotation).
	for (int32 Index = 0; Index < DebrisPerKill; ++Index)
	{
		const FVector Jitter(
			FMath::FRandRange(-1.0f, 1.0f) * 900.0f,
			FMath::FRandRange(-1.0f, 1.0f) * 900.0f,
			FMath::FRandRange(-1.0f, 1.0f) * 900.0f);
		const FRotator Rot(FMath::FRandRange(0.0f, 360.0f), FMath::FRandRange(0.0f, 360.0f), FMath::FRandRange(0.0f, 360.0f));
		EffectPool->AddInstance(FTransform(Rot, Center + Jitter, FVector(0.8f)));
	}

	while (EffectPool->GetInstanceCount() > EffectPoolSize)
	{
		EffectPool->RemoveInstance(0);
	}
	ActiveEffectCount = FMath::Min(EffectPool->GetInstanceCount(), EffectPoolSize);
}