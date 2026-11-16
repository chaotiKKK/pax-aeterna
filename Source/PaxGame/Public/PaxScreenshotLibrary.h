#pragma once

#include "CoreMinimal.h"
#include "UObject/Object.h"

#include "PaxScreenshotLibrary.generated.h"

class UWorld;

/**
 * Headless-Screenshots (Task 8/M3): SceneCapture2D -> UTextureRenderTarget2D -> FImage -> PNG.
 * Ermöglicht Captures ohne sichtbaren Game-Viewport (Editor-Headless, Automation-Tests, Android-Beweis).
 */
UCLASS()
class PAXGAME_API UPaxScreenshotLibrary : public UObject
{
	GENERATED_BODY()

private:
	/** Gemeinsamer Capture-Kern (beliebige Aufloesung, optional mit Post-Process). */
	static bool CaptureViewToPngInternal(UWorld* World, const FVector& CameraLocation, const FRotator& CameraRotation,
		const FString& FilePath, int32 Width, int32 Height, float FovDegrees, bool bApplyRenderPipeline);

public:
	static constexpr int32 DefaultWidth = 1280;
	static constexpr int32 DefaultHeight = 720;

	/**
	 * Captures a PNG from an explicit camera view into a file on disk.
	 *
	 * @param World           World, in dem das SceneCapture rendert.
	 * @param CameraLocation  Kamera-Position (UE-Koordinaten, cm).
	 * @param CameraRotation Kamera-Rotation (Look-At).
	 * @param FilePath        Absolute Pfad der PNG-Datei (z.B. F:\PaxAeterna\Saved\Screenshots\Map.png).
	 * @return true bei Erfolg, false bei Misserfolg.
	 */
	static bool CaptureViewToPng(UWorld* World, const FVector& CameraLocation, const FRotator& CameraRotation, const FString& FilePath);

	/** Wie CaptureViewToPng, aber mit 1920x1080, engerem FOV und Render-Pipeline (M7 Task 7). */
	static bool CaptureViewToPngHD(UWorld* World, const FVector& CameraLocation, const FRotator& CameraRotation, const FString& FilePath);
};
