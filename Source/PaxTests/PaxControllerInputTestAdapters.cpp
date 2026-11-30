#include "PaxControllerInputTestAdapters.h"
#include "Camera/CameraTypes.h"
#include "Math/InverseRotationMatrix.h"
#include "SceneView.h"
#include "Slate/SceneViewport.h"
#include "Slate/SGameLayerManager.h"
#include "Widgets/SOverlay.h"
#include "Widgets/SViewport.h"
#include "Widgets/DeclarativeSyntaxSupport.h"
#include "GameFramework/PlayerController.h"

namespace
{
    // WidgetLayoutLibrary's real screen/viewport conversion needs both the
    // painted game-layer host geometry and a pixel size. Never resize this
    // viewport: Resize/SetInitialSize would allocate rendering resources.
    class FPaxGeometryOnlyViewport final : public FSceneViewport
    {
    public:
        explicit FPaxGeometryOnlyViewport(const TSharedPtr<SViewport>& Widget) : FSceneViewport(Widget) {}
        static TSharedRef<FPaxGeometryOnlyViewport> Create(UGameViewportClient* Client,const TSharedPtr<SViewport>& Widget)
        {
            return FSceneViewport::Create<FPaxGeometryOnlyViewport>(TStrongPtrVariant<FViewportClient>(Client),Widget);
        }
        virtual FIntPoint GetSizeXY() const override {return GeometrySize;}
        void SetGeometrySize(FIntPoint Size) {GeometrySize=Size;}
        // The touch fixture binds the real input surface but never allocates a
        // render target or submits viewport work into the headless paint pass.
        virtual TUniquePtr<UE::Slate::FPaintScope> Paint(const FGeometry&,const FSlateRect&,
            FSlateWindowElementList&,const int32,const FWidgetStyle&,const bool) override {return nullptr;}
    private:
        FIntPoint GeometrySize=FIntPoint(1920,1080);
    };
}

void UPaxControllerTestViewportClient::Configure(UWorld* TestWorld,UGameInstance* TestInstance)
{
    World=TestWorld;GameInstance=TestInstance;bDisableWorldRendering=true;
    // Deliberately do not call UGameViewportClient::Init: it creates an audio
    // device and hardware cursor state, which this input fixture does not need.
    if(!TestWorld){Viewport=nullptr;TestSizeViewport.Reset();}
}
bool UPaxControllerTestViewportClient::GetMousePosition(FVector2D& Position) const {Position=TestMouse;return true;}
TSharedRef<SWidget> UPaxControllerTestViewportClient::GetTestLayer()
{
    if(!TestLayer){TestLayer=SNew(SOverlay);}
    // Touch fixtures expose the outer root that owns the scene viewport. Every
    // other fixture keeps the established manager-as-window-root geometry.
    if(TestRoot){return TestRoot.ToSharedRef();}
    if(TestLayerManager){return TestLayerManager.ToSharedRef();}
    return TestLayer.ToSharedRef();
}
void UPaxControllerTestViewportClient::EnableWidgetProjectionGeometry()
{
    GetTestLayer();
    if(!TestSizeViewport){TestSizeViewport=MakeShared<FPaxGeometryOnlyViewport>(TSharedPtr<SViewport>());}
    Viewport=TestSizeViewport.Get();
    static_cast<FPaxGeometryOnlyViewport*>(TestSizeViewport.Get())->SetGeometrySize(ProjectionViewportSize);
    if(!TestLayerManager)
    {
        // The manager supplies actual painted Slate geometry. Leaving its
        // SceneViewport unset keeps player-layout/debug-render paths dormant.
        // Game widgets live in this overlay, exactly as they do inside the
        // real SViewport, so an unhandled touch bubbles through the manager
        // back to SViewport::OnTouchStarted instead of stopping in the HUD.
        TestLayerManager=SNew(SGameLayerManager)[TestLayer.ToSharedRef()];
        // UE5.8 recommends Bind, which starts the real viewport lifecycle.
        // This isolated geometry fixture deliberately supplies no such client.
PRAGMA_DISABLE_DEPRECATION_WARNINGS
        SetGameLayerManager(TestLayerManager);
PRAGMA_ENABLE_DEPRECATION_WARNINGS
    }
}
void UPaxControllerTestViewportClient::SetProjectionViewportSize(FIntPoint Size)
{
    if(Size.X<=0||Size.Y<=0) {return;}
    ProjectionViewportSize=Size;
    if(TestSizeViewport) {static_cast<FPaxGeometryOnlyViewport*>(TestSizeViewport.Get())->SetGeometrySize(Size);}
}
void UPaxControllerTestViewportClient::EnableTouchInputGeometry()
{
    EnableWidgetProjectionGeometry();
    if(TouchViewport){return;}
    TouchEventCount=0;
    // This is the real Slate hit-test surface used on a phone: HUD widgets sit
    // above it, unhandled touches reach SViewport and become PlayerController
    // InputTouch events. No native window, render target or OS cursor is made.
    TouchViewport=SNew(SViewport).RenderDirectlyToWindow(true).ViewportSize(FVector2D(1920,1080));
    TestSizeViewport=FPaxGeometryOnlyViewport::Create(this,TouchViewport);
    Viewport=TestSizeViewport.Get();
    // Mirror the shipped hierarchy: root -> SViewport -> game layer -> HUD.
    // Touches the HUD leaves unhandled therefore bubble to SViewport and become
    // APlayerController::InputTouch calls. Non-touch fixtures never see this root.
    SAssignNew(TestRoot,SOverlay);
    if(TestLayerManager){TouchViewport->SetContent(TestLayerManager.ToSharedRef());}
    TestRoot->AddSlot(0)[TouchViewport.ToSharedRef()];
}

bool UPaxControllerTestViewportClient::InputTouch(FViewport* InViewport,const FTouchId TouchId,
    const ETouchType::Type Type,const FVector2D& TouchLocation,const float Force,const uint64 Timestamp)
{
    // Device-to-seat resolution is the only engine boundary replaced here; the
    // event itself still travels Slate -> SViewport -> APlayerController::InputTouch.
    ++TouchEventCount;
    return TestController.IsValid() && TestController->InputTouch(TouchId,Type,TouchLocation,Force,Timestamp);
}

void UPaxControllerTestViewportClient::AddViewportWidgetContent(TSharedRef<SWidget> Content,int32 ZOrder)
{if(!TestLayer){TestLayer=SNew(SOverlay);}TestLayer->AddSlot(ZOrder)[Content];}
void UPaxControllerTestViewportClient::RemoveViewportWidgetContent(TSharedRef<SWidget> Content)
{if(TestLayer){TestLayer->RemoveSlot(Content);}}
void UPaxControllerTestViewportClient::AddViewportWidgetForPlayer(ULocalPlayer* Player,TSharedRef<SWidget> Content,int32 ZOrder)
{(void)Player;AddViewportWidgetContent(Content,ZOrder);}
void UPaxControllerTestViewportClient::RemoveViewportWidgetForPlayer(ULocalPlayer* Player,TSharedRef<SWidget> Content)
{(void)Player;RemoveViewportWidgetContent(Content);}
void UPaxControllerTestViewportClient::ClearTestLayer()
{
    if(TestLayer){TestLayer->ClearChildren();}
PRAGMA_DISABLE_DEPRECATION_WARNINGS
    SetGameLayerManager(nullptr);
PRAGMA_ENABLE_DEPRECATION_WARNINGS
    TestLayerManager.Reset();TestRoot.Reset();TouchViewport.Reset();TestLayer.Reset();
    Viewport=nullptr;TestSizeViewport.Reset();TestController.Reset();
}

bool UPaxControllerTestLocalPlayer::GetProjectionData(FViewport* Viewport,FSceneViewProjectionData& ProjectionData,int32 StereoViewIndex) const
{
    (void)StereoViewIndex;
    const FIntPoint ViewportPixels=Viewport?Viewport->GetSizeXY():FIntPoint(1920,1080);
    if(ViewportPixels.X<=0||ViewportPixels.Y<=0) {return false;}
    FMinimalViewInfo View;View.Location=RayTarget+ProjectionOffset;View.Rotation=ProjectionRotation;View.FOV=ProjectionFOV;View.AspectRatio=float(ViewportPixels.X)/ViewportPixels.Y;
    ProjectionData.ViewOrigin=View.Location;
    ProjectionData.ViewRotationMatrix=FInverseRotationMatrix(View.Rotation)*FMatrix(
        FPlane(0,0,1,0),FPlane(1,0,0,0),FPlane(0,1,0,0),FPlane(0,0,0,1));
    ProjectionData.SetViewRectangle(FIntRect(FIntPoint::ZeroValue,ViewportPixels));ProjectionData.SetConstrainedViewRectangle(FIntRect(FIntPoint::ZeroValue,ViewportPixels));
    ProjectionData.ProjectionMatrix=View.CalculateProjectionMatrix();return true;
}
