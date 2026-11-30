#include "PaxScreenshotLibrary.h"

#include "Components/MeshComponent.h"
#include "ContentStreaming.h"
#include "RenderingThread.h"
#if WITH_EDITOR
#include "AssetCompilingManager.h"
#endif
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/SceneCapture2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "ImageUtils.h"
#include "Logging/LogMacros.h"

#include "PaxRenderPipeline.h"
#include "PaxRenderSettings.h"
#include "PaxSceneLighting.h"

namespace
{
	/** Captures use the same rig as the actual game, without an additional key. */
	void EnsureCaptureLighting(UWorld* World)
	{
		PaxSceneLighting::EnsureForWorld(World);
	}
}

bool UPaxScreenshotLibrary::CaptureViewToPngInternal(UWorld* World, const FVector& CameraLocation, const FRotator& CameraRotation,
	const FString& FilePath, int32 Width, int32 Height, float FovDegrees, bool bApplyRenderPipeline)
{
	if (World == nullptr)
	{
		UE_LOG(LogTemp, Error, TEXT("PaxScreenshotLibrary: CaptureViewToPng ohne World"));
		return false;
	}
	if (FilePath.Len() == 0)
	{
		UE_LOG(LogTemp, Error, TEXT("PaxScreenshotLibrary: CaptureViewToPng ohne Dateipfad"));
		return false;
	}

	UTextureRenderTarget2D* RenderTarget = NewObject<UTextureRenderTarget2D>(World, UTextureRenderTarget2D::StaticClass());
	if (RenderTarget == nullptr)
	{
		UE_LOG(LogTemp, Error, TEXT("PaxScreenshotLibrary: Render-Target konnte nicht erstellt werden"));
		return false;
	}

	// Explizites RGBA8-Format, exakte Aufloesung; InitAutoFormat waehlt HDR16F,
	// was FImageUtils nicht zuverlaessig ausliest.
	RenderTarget->RenderTargetFormat = ETextureRenderTargetFormat::RTF_RGBA8;
	RenderTarget->bForceLinearGamma = false;
	RenderTarget->ClearColor = FLinearColor::Black;
	RenderTarget->InitCustomFormat(static_cast<uint32>(Width), static_cast<uint32>(Height),
		PF_B8G8R8A8, /*bInForceLinearGamma*/ false);

	FActorSpawnParameters SpawnParams;
	SpawnParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	ASceneCapture2D* CaptureActor = World->SpawnActor<ASceneCapture2D>(ASceneCapture2D::StaticClass(),
		CameraLocation, CameraRotation, SpawnParams);
	if (CaptureActor == nullptr)
	{
		UE_LOG(LogTemp, Error, TEXT("PaxScreenshotLibrary: SceneCapture2D konnte nicht erzeugt werden"));
		return false;
	}

	USceneCaptureComponent2D* CaptureComponent = CaptureActor->GetCaptureComponent2D();
	if (CaptureComponent == nullptr)
	{
		CaptureActor->Destroy();
		UE_LOG(LogTemp, Error, TEXT("PaxScreenshotLibrary: SceneCapture2D Component fehlt"));
		return false;
	}

	CaptureComponent->bAlwaysPersistRenderingState = true;
	// Task 7: einmalig rendern. CaptureSceneAuto setzt intern den Event-Flag,
	// den der Renderer in derselben Frame-Pipeline abarbeitet (zuverlaessiger
	// als ein direktes CaptureScene() im Headless-Modus).
	CaptureComponent->bCaptureEveryFrame = false;
	CaptureComponent->bCaptureOnMovement = false;
	CaptureComponent->SetVisibility(true);
	CaptureComponent->ProjectionType = ECameraProjectionMode::Perspective;
	CaptureComponent->FOVAngle = FovDegrees;
	CaptureComponent->CaptureSource = ESceneCaptureSource::SCS_FinalColorLDR;
	CaptureComponent->TextureTarget = RenderTarget;
	CaptureComponent->ShowFlags.SetMotionBlur(false);
	CaptureActor->SetActorLocation(CameraLocation);
	CaptureActor->SetActorRotation(CameraRotation);

	if (bApplyRenderPipeline)
	{
		EnsureCaptureLighting(World);
		APaxRenderPipelineActor::SpawnFor(World);
		APaxRenderPipelineActor::ApplyToCapture(CaptureComponent);
		// Editor-created worlds have no interactive warm-up. Wait for actual shader,
		// mesh and texture resources rather than accepting gray/low-mip placeholders.
#if WITH_EDITOR
		FAssetCompilingManager::Get().FinishAllCompilation();
#endif
		for (TActorIterator<AActor> It(World); It; ++It)
		{
			TArray<UMeshComponent*> Meshes; It->GetComponents(Meshes);
			for (UMeshComponent* Mesh : Meshes) { Mesh->PrestreamTextures(5.f,true); }
		}
		IStreamingManager::Get().StreamAllResources(5.f);
		FlushRenderingCommands();
		UE_LOG(LogTemp,Display,TEXT("PaxCapture: asset compilation and resident texture requests completed"));
	}

	// Zweimal rendern: das erste Bild dient als Temporal-/Lumen-Seed.
	CaptureComponent->CaptureScene();
	CaptureComponent->CaptureScene();

	FImage Image;
	if (FImageUtils::GetRenderTargetImage(RenderTarget, Image))
	{
		const bool bSaved = FImageUtils::SaveImageByExtension(*FilePath, Image);
		CaptureActor->Destroy();
		if (bSaved)
		{
			return true;
		}
		UE_LOG(LogTemp, Error, TEXT("PaxScreenshotLibrary: SaveImageByExtension fehlgeschlagen"));
	}
	else
	{
		UE_LOG(LogTemp, Error, TEXT("PaxScreenshotLibrary: GetRenderTargetImage fehlgeschlagen"));
	}

	CaptureActor->Destroy();
	return false;
}

bool UPaxScreenshotLibrary::CaptureViewToPng(UWorld* World, const FVector& CameraLocation, const FRotator& CameraRotation, const FString& FilePath)
{
	return CaptureViewToPngInternal(World, CameraLocation, CameraRotation, FilePath,
		DefaultWidth, DefaultHeight, 90.0f, false);
}

bool UPaxScreenshotLibrary::CaptureViewToPngHD(UWorld* World, const FVector& CameraLocation, const FRotator& CameraRotation, const FString& FilePath)
{
	return CaptureViewToPngInternal(World, CameraLocation, CameraRotation, FilePath,
		1920, 1080, 60.0f, true);
}
