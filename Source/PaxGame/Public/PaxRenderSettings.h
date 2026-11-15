#pragma once

#include "CoreMinimal.h"
#include "Engine/EngineTypes.h"
#include "Kismet/BlueprintFunctionLibrary.h"

#include "PaxRenderSettings.generated.h"

/**
 * Zentrale Render-Werte (Task 1/M7, Spec §3.2/§4.1).
 * Eine Quelle fuer Spiel, LookDev-Buehne und Tests, damit Labor und Spiel nie driften.
 */
USTRUCT(BlueprintType)
struct FPaxRenderSettings
{
	GENERATED_BODY()

	/** Bloom-Intensitaet (Convolution). */
	UPROPERTY(EditAnywhere, Category = "Pax|Render") float BloomIntensity = 0.35f;

	/** Bloom-Schwelle (Werte < 0 = convolution bloom). */
	UPROPERTY(EditAnywhere, Category = "Pax|Render") float BloomThreshold = -1.0f;

	/** Manuelle Belichtung (EV100); Auto-Exposure bleibt aus. */
	UPROPERTY(EditAnywhere, Category = "Pax|Render") float ExposureEV100 = 9.5f;

	/** Vignette 0..1. */
	UPROPERTY(EditAnywhere, Category = "Pax|Render") float Vignette = 0.35f;

	/** Saettigung (1.0 = neutral). */
	UPROPERTY(EditAnywhere, Category = "Pax|Render") float Saturation = 1.10f;

	/** Kontrast (1.0 = neutral). */
	UPROPERTY(EditAnywhere, Category = "Pax|Render") float Contrast = 1.05f;

	/** Motion Blur (0 = aus; im Gefecht 0.2). */
	UPROPERTY(EditAnywhere, Category = "Pax|Render") float MotionBlur = 0.0f;

	/** Volumetrische Streuung. */
	UPROPERTY(EditAnywhere, Category = "Pax|Render") float VolumetricScattering = 0.6f;

	/** Volumetrische Anisotropie. */
	UPROPERTY(EditAnywhere, Category = "Pax|Render") float VolumetricAnisotropy = 0.3f;
};

/**
 * Task 1 (M7): Zugriff auf die Render-Werte.
 */
UCLASS()
class PAXGAME_API UPaxRenderSettingsLibrary : public UBlueprintFunctionLibrary
{
	GENERATED_BODY()

public:
	/** Verbindliche Render-Werte (einzige Quelle). */
	static const FPaxRenderSettings& Get();
};