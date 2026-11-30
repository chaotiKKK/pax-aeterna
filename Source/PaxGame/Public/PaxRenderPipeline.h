#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"

#include "PaxRenderSettings.h"

#include "PaxRenderPipeline.generated.h"

class UPostProcessComponent;

/**
 * Task 1 (M7): Post-Process-Pipeline (unbound).
 * Spawnt ein UPostProcessComponent mit den zentralen Render-Werten (Bloom, Exposure,
 * Vignette, Color Grading, Volumetrics). Eine Instanz pro Welt.
 */
UCLASS()
class PAXGAME_API APaxRenderPipelineActor : public AActor
{
	GENERATED_BODY()

public:
	APaxRenderPipelineActor();

	/** Spawnt die Pipeline in der Welt (idempotent: vorhandene wird wiederverwendet). */
	static APaxRenderPipelineActor* SpawnFor(UWorld* World);

	/** Post-Process-Komponente (fuer Tests). */
	UPostProcessComponent* GetPostProcessComponent() const { return PostProcess; }

	/** Wendet die zentralen Werte an (auch nach Spawn erneut aufrufbar). */
	void ApplySettings();

	/** Keep distant space decoration behind the view at astronomical zoom levels.
	 * Presentation only: never changes map, celestial or navigation coordinates. */
	void FrameBackdrop(const FVector& Focus,double CameraDistance);

	/** Wendet die zentralen Post-Process-Werte auf eine fremde Capture-Komponente an (Task 7). */
	static void ApplyToCapture(class USceneCaptureComponent2D* Capture);

protected:
	void BuildBackdrop();
	UPROPERTY(VisibleAnywhere)
	TObjectPtr<class UInstancedStaticMeshComponent> SkyStars;

	UPROPERTY(VisibleAnywhere)
	TObjectPtr<UPostProcessComponent> PostProcess;
};
