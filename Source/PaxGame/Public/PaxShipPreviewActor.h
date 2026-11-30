#pragma once

#include "CoreMinimal.h"
#include "GameFramework/Actor.h"
#include "PaxShipPreviewActor.generated.h"

class UPaxShipVisualComponent;
class USceneCaptureComponent2D;
class UTextureRenderTarget2D;
class UDirectionalLightComponent;

/** On-demand packaged-game preview. It does not pause or mutate the campaign. */
UCLASS()
class PAXGAME_API APaxShipPreviewActor : public AActor
{
	GENERATED_BODY()
public:
	APaxShipPreviewActor();
	static APaxShipPreviewActor* SpawnFor(UWorld* World, AActor* Owner = nullptr);
	bool SetDesign(int32 HullId, int32 CoreId, const TArray<int32>& ModuleIds, const FLinearColor& Accent);
	void RotatePreview(float YawDelta, float PitchDelta = 0.0f);
	void ZoomPreview(float Steps);
	void SetPreviewActive(bool bActive);
	bool IsPreviewActive() const { return bActive; }
	UTextureRenderTarget2D* GetRenderTarget() const { return RenderTarget; }
	UPaxShipVisualComponent* GetVisual() const { return Visual; }
	int32 GetCaptureCount() const { return CaptureCount; }
	int32 GetResourceWarmupCount() const { return ResourceWarmupCount; }
	/** Explicit hook for deterministic acceptance; inactive previews never capture. */
	bool CaptureIfNeeded(bool bForce = false);
protected:
	virtual void Tick(float DeltaSeconds) override;
	virtual void EndPlay(const EEndPlayReason::Type EndPlayReason) override;
private:
	void UpdateCamera();
	void EnsureRenderTarget();
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneComponent> StageRoot;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UPaxShipVisualComponent> Visual;
	UPROPERTY(VisibleAnywhere) TObjectPtr<USceneCaptureComponent2D> Capture;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UDirectionalLightComponent> KeyLight;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UDirectionalLightComponent> FillLight;
	UPROPERTY(VisibleAnywhere) TObjectPtr<UDirectionalLightComponent> RimLight;
	UPROPERTY(Transient) TObjectPtr<UTextureRenderTarget2D> RenderTarget;
	float OrbitYaw = -45.0f;
	float OrbitPitch = 25.0f;
	float ZoomFactor = 1.0f;
	double LastCaptureTime = -1.0;
	bool bActive = false;
	bool bDirty = false;
	bool bNeedsResourceWarmup = false;
	int32 CaptureCount = 0;
	int32 ResourceWarmupCount = 0;
	int32 GeometryHullId = 0;
	int32 GeometryCoreId = 0;
	TArray<int32> GeometryModuleIds;
};
