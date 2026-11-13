#include "PaxScreenshotLibrary.h"

#include "Engine/SceneCapture2D.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/TextureRenderTarget2D.h"
#include "Engine/World.h"
#include "GameFramework/Actor.h"
#include "ImageUtils.h"
#include "Logging/LogMacros.h"

bool UPaxScreenshotLibrary::CaptureViewToPng(UWorld* World, const FVector& CameraLocation, const FRotator& CameraRotation, const FString& FilePath)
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
	RenderTarget->InitAutoFormat(static_cast<uint32>(DefaultWidth), static_cast<uint32>(DefaultHeight));

	FActorSpawnParameters SpawnParams;
	ASceneCapture2D* CaptureActor = World->SpawnActor<ASceneCapture2D>(ASceneCapture2D::StaticClass(), CameraLocation, CameraRotation, SpawnParams);
	if (CaptureActor == nullptr)
	{
		UE_LOG(LogTemp, Error, TEXT("PaxScreenshotLibrary: SceneCapture2D konnte nicht erzeugt werden"));
		return false;
	}
	USceneCaptureComponent2D* CaptureComponent = CaptureActor->GetCaptureComponent2D();
	if (CaptureComponent == nullptr)
	{
		CaptureActor->Destroy();
		RenderTarget = nullptr;
		UE_LOG(LogTemp, Error, TEXT("PaxScreenshotLibrary: SceneCapture2D Component fehlt"));
		return false;
	}
	CaptureComponent->ProjectionType = ECameraProjectionMode::Perspective;
	CaptureComponent->FOVAngle = 90.0f;
	CaptureComponent->CaptureSource = ESceneCaptureSource::SCS_SceneColorHDR;
	CaptureComponent->TextureTarget = RenderTarget;
	CaptureActor->SetActorLocation(CameraLocation);
	CaptureActor->SetActorRotation(CameraRotation);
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
	}
	CaptureActor->Destroy();
	return false;
}
