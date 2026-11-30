#include "PaxShipPreviewActor.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/StaticMeshComponent.h"
#include "ContentStreaming.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "HAL/PlatformTime.h"
#include "PaxRenderPipeline.h"
#include "PaxShipVisualComponent.h"
#include "RenderingThread.h"
#if WITH_EDITOR
#include "AssetCompilingManager.h"
#endif

APaxShipPreviewActor::APaxShipPreviewActor()
{
	PrimaryActorTick.bCanEverTick = true;
	PrimaryActorTick.bStartWithTickEnabled = false;
	PrimaryActorTick.bTickEvenWhenPaused = true;
	bReplicates = false;
	StageRoot = CreateDefaultSubobject<USceneComponent>(TEXT("PreviewRoot"));
	SetRootComponent(StageRoot);
	Visual = CreateDefaultSubobject<UPaxShipVisualComponent>(TEXT("ShipVisual"));
	Visual->SetupAttachment(StageRoot);
	Capture = CreateDefaultSubobject<USceneCaptureComponent2D>(TEXT("PreviewCapture"));
	Capture->SetupAttachment(StageRoot);
	Capture->bCaptureEveryFrame = false;
	Capture->bCaptureOnMovement = false;
	Capture->bAlwaysPersistRenderingState = true;
	Capture->PrimitiveRenderMode = ESceneCapturePrimitiveRenderMode::PRM_UseShowOnlyList;
	Capture->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
	Capture->FOVAngle = 35.0f;
	Capture->ShowFlags.SetFog(false);
	Capture->ShowFlags.SetAtmosphere(false);
	Capture->ShowFlags.SetMotionBlur(false);
	Capture->ShowFlags.SetVolumetricFog(false);
	KeyLight = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("PreviewKey"));
	KeyLight->SetupAttachment(StageRoot);
	KeyLight->SetMobility(EComponentMobility::Movable);
	KeyLight->SetIntensity(22.0f);
	KeyLight->SetForwardShadingPriority(3);
	KeyLight->SetLightColor(FLinearColor(1.0f, .93f, .83f));
	KeyLight->SetLightingChannels(false, true, false);
	KeyLight->SetRelativeRotation(FRotator(-40.0f, 135.0f, 0.0f));
	KeyLight->SetVisibility(false);
	FillLight = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("PreviewFill"));
	FillLight->SetupAttachment(StageRoot);
	FillLight->SetMobility(EComponentMobility::Movable);
	FillLight->SetIntensity(9.0f);
	FillLight->SetForwardShadingPriority(2);
	FillLight->SetLightColor(FLinearColor(.50f, .68f, 1.0f));
	FillLight->SetCastShadows(false);
	FillLight->SetLightingChannels(false, true, false);
	FillLight->SetRelativeRotation(FRotator(-20.0f, -50.0f, 0.0f));
	FillLight->SetVisibility(false);
	RimLight = CreateDefaultSubobject<UDirectionalLightComponent>(TEXT("PreviewRim"));
	RimLight->SetupAttachment(StageRoot);
	RimLight->SetMobility(EComponentMobility::Movable);
	RimLight->SetIntensity(14.0f);
	RimLight->SetForwardShadingPriority(1);
	RimLight->SetLightColor(FLinearColor(.65f, .78f, 1.0f));
	RimLight->SetCastShadows(false);
	RimLight->SetLightingChannels(false, true, false);
	RimLight->SetRelativeRotation(FRotator(-15.0f, 45.0f, 0.0f));
	RimLight->SetVisibility(false);
}

APaxShipPreviewActor* APaxShipPreviewActor::SpawnFor(UWorld* World, AActor* Owner)
{
	if (World == nullptr) { return nullptr; }
	FActorSpawnParameters Parameters;
	Parameters.Owner = Owner;
	Parameters.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	// Separate the hidden capture stage from tactical map screenshots and physics.
	return World->SpawnActor<APaxShipPreviewActor>(APaxShipPreviewActor::StaticClass(),
		FVector(0.0, 0.0, -250000.0), FRotator::ZeroRotator, Parameters);
}

void APaxShipPreviewActor::EnsureRenderTarget()
{
	if (RenderTarget != nullptr) { return; }
	RenderTarget = NewObject<UTextureRenderTarget2D>(this);
	RenderTarget->RenderTargetFormat = ETextureRenderTargetFormat::RTF_RGBA8;
	RenderTarget->ClearColor = FLinearColor(.008f, .015f, .028f, 1.0f);
	RenderTarget->bForceLinearGamma = false;
	RenderTarget->InitAutoFormat(1024, 640);
	RenderTarget->UpdateResourceImmediate(true);
	Capture->TextureTarget = RenderTarget;
	APaxRenderPipelineActor::ApplyToCapture(Capture);
}

bool APaxShipPreviewActor::SetDesign(int32 HullId, int32 CoreId, const TArray<int32>& ModuleIds, const FLinearColor& Accent)
{
	const bool bGeometryChanged = GeometryHullId != HullId || GeometryCoreId != CoreId || GeometryModuleIds != ModuleIds;
	const bool bUnchanged = RenderTarget != nullptr && Capture->ShowOnlyComponents.Num() > 0
		&& !bGeometryChanged && Visual->MatchesDesign(HullId, CoreId, ModuleIds, Accent);
	Visual->SetPreviewMode(true);
	if (!Visual->SetDesign(HullId, CoreId, ModuleIds, Accent)) { return false; }
	EnsureRenderTarget();
	if (bUnchanged) { return true; }
	if (bGeometryChanged)
	{
		GeometryHullId = HullId;
		GeometryCoreId = CoreId;
		GeometryModuleIds = ModuleIds;
		bNeedsResourceWarmup = true;
	}
	Capture->ClearShowOnlyComponents();
	for (UStaticMeshComponent* Mesh : Visual->GetMeshes()) { Capture->ShowOnlyComponent(Mesh); }
	ZoomFactor = 1.0f;
	UpdateCamera();
	bDirty = true;
	return true;
}

void APaxShipPreviewActor::RotatePreview(float YawDelta, float PitchDelta)
{
	OrbitYaw = FMath::Fmod(OrbitYaw + YawDelta, 360.0f);
	OrbitPitch = FMath::Clamp(OrbitPitch + PitchDelta, -10.0f, 75.0f);
	UpdateCamera();
	bDirty = true;
}

void APaxShipPreviewActor::ZoomPreview(float Steps)
{
	ZoomFactor = FMath::Clamp(ZoomFactor * FMath::Pow(.85f, Steps), .6f, 2.5f);
	UpdateCamera();
	bDirty = true;
}

void APaxShipPreviewActor::UpdateCamera()
{
	const FBox Bounds = Visual->GetLocalVisualBounds();
	if (!Bounds.IsValid) { return; }
	const FVector Center = Bounds.GetCenter();
	const double Aspect = RenderTarget && RenderTarget->SizeY > 0 ? double(RenderTarget->SizeX) / RenderTarget->SizeY : 1.6;
	const double NarrowHalfFovTangent = FMath::Tan(FMath::DegreesToRadians(Capture->FOVAngle * .5f)) / FMath::Max(1.,Aspect);
	const double Distance = FMath::Max(300.0, Bounds.GetExtent().Size() * 1.30 /
		NarrowHalfFovTangent) * ZoomFactor;
	const FVector Location = Center + FRotator(OrbitPitch, OrbitYaw, 0.0f).Vector() * Distance;
	Capture->SetRelativeLocation(Location);
	Capture->SetRelativeRotation((Center - Location).Rotation());
}

void APaxShipPreviewActor::SetPreviewActive(bool bInActive)
{
	if (bActive == bInActive) { return; }
	bActive = bInActive;
	KeyLight->SetVisibility(bActive);
	FillLight->SetVisibility(bActive);
	RimLight->SetVisibility(bActive);
	SetActorTickEnabled(bActive);
	if (bActive) { bDirty = true; }
}

bool APaxShipPreviewActor::CaptureIfNeeded(bool bForce)
{
	if (!bActive || !bDirty || RenderTarget == nullptr || Visual->GetPartCount() == 0) { return false; }
	const double Now = FPlatformTime::Seconds();
	if (!bForce && LastCaptureTime >= 0.0 && Now - LastCaptureTime < 1.0 / 30.0) { return false; }
	const bool bWarmupCapture = bNeedsResourceWarmup;
	if (bNeedsResourceWarmup)
	{
		// A cold LoadObject can return before shader/mesh compilation or texture
		// residency completes. Do not cache a gray placeholder as the idle image.
#if WITH_EDITOR
		FAssetCompilingManager::Get().FinishAllCompilation();
#endif
		for (UStaticMeshComponent* Mesh : Visual->GetMeshes()) { Mesh->PrestreamTextures(5.0f, true); }
		IStreamingManager::Get().StreamAllResources(5.0f);
		FlushRenderingCommands();
		bNeedsResourceWarmup = false;
		++ResourceWarmupCount;
	}
	if (bWarmupCapture) { Capture->CaptureScene(); } // Seed temporal state only for changed geometry.
	Capture->CaptureScene();
	LastCaptureTime = Now;
	bDirty = false;
	++CaptureCount;
	return true;
}

void APaxShipPreviewActor::Tick(float DeltaSeconds)
{
	Super::Tick(DeltaSeconds);
	CaptureIfNeeded();
}

void APaxShipPreviewActor::EndPlay(const EEndPlayReason::Type EndPlayReason)
{
	SetPreviewActive(false);
	Capture->ClearShowOnlyComponents();
	Capture->TextureTarget = nullptr;
	RenderTarget = nullptr;
	Visual->Clear();
	GeometryHullId = GeometryCoreId = 0;
	GeometryModuleIds.Reset();
	bNeedsResourceWarmup = false;
	Super::EndPlay(EndPlayReason);
}
