#include "PaxScreenshotLibrary.h"

#include "Components/DirectionalLightComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Components/SkyLightComponent.h"
#include "Engine/DirectionalLight.h"
#include "Engine/SceneCapture2D.h"
#include "Engine/SkyLight.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "EngineUtils.h"
#include "GameFramework/Actor.h"
#include "ImageUtils.h"
#include "Logging/LogMacros.h"

#include "PaxRenderPipeline.h"
#include "PaxRenderSettings.h"

namespace
{
	/** Task 7: minimale Welt-Beleuchtung fuer Headless-Captures (sonst schwarz). */
	void EnsureCaptureLighting(UWorld* World)
	{
		if (World == nullptr)
		{
			return;
		}

		FActorSpawnParameters Params;
		Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;

		bool bHasSun = false;
		bool bHasSky = false;
		for (TActorIterator<ADirectionalLight> It(World); It; ++It) { bHasSun = true; break; }
		for (TActorIterator<ASkyLight> It(World); It; ++It) { bHasSky = true; break; }

		if (!bHasSun)
		{
			if (ADirectionalLight* Sun = World->SpawnActor<ADirectionalLight>(ADirectionalLight::StaticClass(),
				FVector(0.0f, 0.0f, 20000.0f), FRotator(-48.0f, 35.0f, 0.0f), Params))
			{
				if (UDirectionalLightComponent* SunLight = Cast<UDirectionalLightComponent>(Sun->GetLightComponent()))
				{
					SunLight->SetIntensity(8.0f);
					SunLight->SetLightColor(FLinearColor(1.0f, 0.96f, 0.90f));
				}
			}
		}

		if (!bHasSky)
		{
			if (ASkyLight* Sky = World->SpawnActor<ASkyLight>(ASkyLight::StaticClass(),
				FVector::ZeroVector, FRotator::ZeroRotator, Params))
			{
				if (USkyLightComponent* SkyLight = Sky->GetLightComponent())
				{
					// SLS_CapturedScene: die Cubemap der Engine bleibt sonst schwarz.
					SkyLight->SourceType = ESkyLightSourceType::SLS_CapturedScene;
					SkyLight->bLowerHemisphereIsBlack = false;
					SkyLight->SetIntensity(2.5f);
					SkyLight->SetLightColor(FLinearColor(0.55f, 0.65f, 0.85f));
					SkyLight->RecaptureSky();
				}
			}
		}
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