#include "PaxRenderPipeline.h"

#include "Components/ExponentialHeightFogComponent.h"
#include "Components/PostProcessComponent.h"
#include "Components/SceneCaptureComponent2D.h"
#include "Engine/ExponentialHeightFog.h"
#include "Engine/World.h"
#include "EngineUtils.h"

APaxRenderPipelineActor::APaxRenderPipelineActor()
{
	// Task 1 (M7): eigene Wurzel, damit die Komponente nicht willkuerlich gewaehlt wird.
	USceneComponent* Root = CreateDefaultSubobject<USceneComponent>(TEXT("RenderRoot"));
	SetRootComponent(Root);

	PostProcess = CreateDefaultSubobject<UPostProcessComponent>(TEXT("PostProcess"));
	PostProcess->SetupAttachment(Root);
	PostProcess->bUnbound = true;
	PostProcess->Priority = 10.0f;
	PostProcess->BlendWeight = 1.0f;

	// Task 1 (M7): Werte schon im Konstruktor setzen, damit ein direkt gespawnter Actor
	// (ohne BeginPlay, z. B. in Automation-Tests) korrekt aussieht.
	ApplySettings();
}

APaxRenderPipelineActor* APaxRenderPipelineActor::SpawnFor(UWorld* World)
{
	if (World == nullptr)
	{
		return nullptr;
	}

	for (TActorIterator<APaxRenderPipelineActor> It(World); It; ++It)
	{
		return *It;
	}

	// Task 1 (M7): Volumetrics brauchen einen HeightFog in der Welt.
	bool bHasFog = false;
	for (TActorIterator<AExponentialHeightFog> It(World); It; ++It)
	{
		bHasFog = true;
		break;
	}
	if (!bHasFog)
	{
		FActorSpawnParameters FogParams;
		FogParams.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
		World->SpawnActor<AExponentialHeightFog>(AExponentialHeightFog::StaticClass(),
			FVector(0.0f, 0.0f, 4000.0f), FRotator::ZeroRotator, FogParams);
	}

	FActorSpawnParameters Params;
	Params.SpawnCollisionHandlingOverride = ESpawnActorCollisionHandlingMethod::AlwaysSpawn;
	APaxRenderPipelineActor* Pipeline = World->SpawnActor<APaxRenderPipelineActor>(
		APaxRenderPipelineActor::StaticClass(), FVector::ZeroVector, FRotator::ZeroRotator, Params);
	if (Pipeline != nullptr)
	{
		// Fog wurde evtl. erst jetzt gespawnt -> Werte erneut anwenden.
		Pipeline->ApplySettings();
	}
	return Pipeline;
}

void APaxRenderPipelineActor::ApplySettings()
{
	if (PostProcess == nullptr)
	{
		return;
	}

	const FPaxRenderSettings& R = UPaxRenderSettingsLibrary::Get();

	FPostProcessSettings& S = PostProcess->Settings;

	S.bOverride_BloomIntensity = true;
	S.BloomIntensity = R.BloomIntensity;
	S.bOverride_BloomThreshold = true;
	S.BloomThreshold = R.BloomThreshold;

	S.bOverride_AutoExposureMethod = true;
	S.AutoExposureMethod = EAutoExposureMethod::AEM_Manual;
	S.bOverride_AutoExposureBias = true;
	S.AutoExposureBias = R.ExposureEV100;

	S.bOverride_VignetteIntensity = true;
	S.VignetteIntensity = R.Vignette;

	S.bOverride_ColorSaturation = true;
	S.ColorSaturation = FVector4(R.Saturation, R.Saturation, R.Saturation, 1.0);
	S.bOverride_ColorContrast = true;
	S.ColorContrast = FVector4(R.Contrast, R.Contrast, R.Contrast, 1.0);

	S.bOverride_MotionBlurAmount = true;
	S.MotionBlurAmount = R.MotionBlur;

	// Task 1 (M7): Volumetrics haengen am ExponentialHeightFog, nicht am Post-Process.
	if (UWorld* World = GetWorld())
	{
		for (TActorIterator<AExponentialHeightFog> It(World); It; ++It)
		{
			if (UExponentialHeightFogComponent* Fog = It->GetComponent())
			{
				Fog->SetVolumetricFog(true);
				Fog->SetVolumetricFogScatteringDistribution(R.VolumetricAnisotropy);
				Fog->SetVolumetricFogExtinctionScale(FMath::Clamp(R.VolumetricScattering, 0.1f, 10.0f));
				Fog->SetFogDensity(0.02f);
				Fog->SetFogHeightFalloff(0.2f);
			}
			break;
		}
	}
}

void APaxRenderPipelineActor::ApplyToCapture(USceneCaptureComponent2D* Capture)
{
	if (Capture == nullptr)
	{
		return;
	}

	const FPaxRenderSettings& R = UPaxRenderSettingsLibrary::Get();
	FPostProcessSettings& S = Capture->PostProcessSettings;

	S.bOverride_BloomIntensity = true;
	S.BloomIntensity = R.BloomIntensity;
	S.bOverride_BloomThreshold = true;
	S.BloomThreshold = R.BloomThreshold;

	S.bOverride_AutoExposureMethod = true;
	S.AutoExposureMethod = EAutoExposureMethod::AEM_Manual;
	S.bOverride_AutoExposureBias = true;
	S.AutoExposureBias = R.ExposureEV100;

	S.bOverride_VignetteIntensity = true;
	S.VignetteIntensity = R.Vignette;

	S.bOverride_ColorSaturation = true;
	S.ColorSaturation = FVector4(R.Saturation, R.Saturation, R.Saturation, 1.0);
	S.bOverride_ColorContrast = true;
	S.ColorContrast = FVector4(R.Contrast, R.Contrast, R.Contrast, 1.0);

	S.bOverride_MotionBlurAmount = true;
	S.MotionBlurAmount = R.MotionBlur;

	Capture->PostProcessBlendWeight = 1.0f;
}