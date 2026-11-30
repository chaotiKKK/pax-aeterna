#pragma once
#include "CoreMinimal.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "PaxControllerInputTestAdapters.generated.h"

class APlayerController;
class SOverlay;
class SGameLayerManager;
class SViewport;

/** Test-only engine boundary: no native window, mouse warp or viewport rendering. */
UCLASS(Transient)
class UPaxControllerTestViewportClient : public UGameViewportClient
{
    GENERATED_BODY()
public:
    void Configure(UWorld* TestWorld,UGameInstance* TestInstance);
    FVector2D TestMouse=FVector2D(900,400);
    virtual bool GetMousePosition(FVector2D& Position) const override;
    virtual void AddViewportWidgetContent(TSharedRef<SWidget> Content,int32 ZOrder=0) override;
    virtual void RemoveViewportWidgetContent(TSharedRef<SWidget> Content) override;
    virtual void AddViewportWidgetForPlayer(ULocalPlayer* Player,TSharedRef<SWidget> Content,int32 ZOrder) override;
    virtual void RemoveViewportWidgetForPlayer(ULocalPlayer* Player,TSharedRef<SWidget> Content) override;
    TSharedRef<SWidget> GetTestLayer();
    void EnableWidgetProjectionGeometry();
    void SetProjectionViewportSize(FIntPoint Size);
    /** Adds the real scene-viewport input surface below the HUD. */
    void EnableTouchInputGeometry();
    void SetTestController(APlayerController* InController) {TestController=InController;}
    int32 GetTouchEventCount() const {return TouchEventCount;}
    virtual bool InputTouch(FViewport* InViewport,const FTouchId TouchId,const ETouchType::Type Type,
        const FVector2D& TouchLocation,const float Force,const uint64 Timestamp) override;
    void ClearTestLayer();
private:
    TSharedPtr<SOverlay> TestLayer;
    TSharedPtr<SOverlay> TestRoot;
    TSharedPtr<SGameLayerManager> TestLayerManager;
    TSharedPtr<FSceneViewport> TestSizeViewport;
    TSharedPtr<SViewport> TouchViewport;
    TWeakObjectPtr<APlayerController> TestController;
    int32 TouchEventCount=0;
    FIntPoint ProjectionViewportSize=FIntPoint(1920,1080);
};

/** Keep actual controller order resolution while replacing only view projection. */
UCLASS(Transient)
class UPaxControllerTestLocalPlayer : public ULocalPlayer
{
    GENERATED_BODY()
public:
    FVector RayTarget=FVector::ZeroVector;
    FVector ProjectionOffset=FVector(0,0,20000);
    FRotator ProjectionRotation=FRotator(-90,0,0);
    float ProjectionFOV=60.f;
    virtual void InitOnlineSession() override {}
    virtual bool GetProjectionData(FViewport* Viewport,FSceneViewProjectionData& ProjectionData,int32 StereoViewIndex=INDEX_NONE) const override;
};
