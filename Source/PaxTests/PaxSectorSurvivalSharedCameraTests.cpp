#include "Misc/AutomationTest.h"
#include "PaxControllerInputTestAdapters.h"
#include "PaxGamepadSubsystem.h"
#include "PaxLocalCoopSubsystem.h"
#include "PaxPlayerProfileSubsystem.h"
#include "PaxSectorSurvivalGameMode.h"
#include "PaxSectorSurvivalGameState.h"
#include "PaxSectorSurvivalPlayerController.h"
#include "PaxSectorSurvivalWidget.h"
#include "PaxSectorSurvivalPawn.h"
#include "PaxSectorSurvivalVisuals.h"
#include "PaxShipVisualComponent.h"
#include "PaxSurvivalSharedCamera.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/StaticMesh.h"
#include "SceneView.h"
#include "Slate/SceneViewport.h"
#include "Blueprint/WidgetTree.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/NetworkDelegates.h"
#include "Engine/World.h"
#include "Framework/Application/SlateApplication.h"
#include "HAL/FileManager.h"
#include "HAL/PlatformProcess.h"
#include "Input/Events.h"
#include "InputCoreTypes.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "UObject/StrongObjectPtr.h"
#include "UObject/Package.h"
#include "UObject/UObjectIterator.h"
#include "Widgets/SVirtualWindow.h"

namespace
{
class FSharedCameraViewport final : public FSceneViewport
{
public:
    explicit FSharedCameraViewport(FIntPoint InSize):FSceneViewport(TSharedPtr<SViewport>()),Size(InSize){}
    virtual FIntPoint GetSizeXY() const override{return Size;}
private:
    FIntPoint Size;
};
struct FCouchFixture
{
    TStrongObjectPtr<UGameInstance> Instance;
    TStrongObjectPtr<UPaxControllerTestViewportClient> Viewport;
    TSharedPtr<SVirtualWindow> Window;
    TSharedPtr<FSharedCameraViewport> Surface;
    TSharedPtr<SWidget> PriorFocus;
    UWorld* World=nullptr;
    UWorld* PriorWorld=GWorld;
    UGameViewportClient* PriorViewport=GEngine?GEngine->GameViewport:nullptr;
    FNetDelegates::FReceivedNetworkEncryptionToken PriorToken=FNetDelegates::OnReceivedNetworkEncryptionToken;
    FNetDelegates::FReceivedNetworkEncryptionAck PriorAck=FNetDelegates::OnReceivedNetworkEncryptionAck;
    FNetDelegates::FReceivedNetworkEncryptionFailure PriorFailure=FNetDelegates::OnReceivedNetworkEncryptionFailure;
    APaxSectorSurvivalGameMode* Mode=nullptr;
    FString ProfileFile;
    bool Initialize(FIntPoint Size)
    {
        if(!GEngine||!FSlateApplication::IsInitialized())return false;
        PriorFocus=FSlateApplication::Get().GetKeyboardFocusedWidget();
        Instance.Reset(NewObject<UGameInstance>(GEngine));
        Instance->InitializeStandalone(MakeUniqueObjectName(GetTransientPackage(),UWorld::StaticClass(),TEXT("PaxCouchFixture")));
        World=Instance->GetWorld();if(!World)return false;
        auto* Profile=Instance->GetSubsystem<UPaxPlayerProfileSubsystem>();
        if(!Profile)return false;
        ProfileFile=FPaths::ProjectSavedDir()/TEXT("Automation/CouchCoop")/(FGuid::NewGuid().ToString(EGuidFormats::Digits)+TEXT(".profile"));
        Profile->SetProfilePathForTesting(ProfileFile);
        auto* Baseline=NewObject<UPaxPlayerProfileSubsystem>(Instance.Get());
        if(!Profile->DecodeProfile(Baseline->EncodeProfile()))return false;
        Viewport.Reset(NewObject<UPaxControllerTestViewportClient>(GEngine));Viewport->Configure(World,Instance.Get());
        Surface=MakeShared<FSharedCameraViewport>(Size);Viewport->Viewport=Surface.Get();
        Instance->GetWorldContext()->GameViewport=Viewport.Get();GEngine->GameViewport=Viewport.Get();
        Window=SNew(SVirtualWindow).Size(FVector2D(Size.X,Size.Y));Window->SetContent(Viewport->GetTestLayer());
        FSlateApplication::Get().RegisterVirtualWindow(Window.ToSharedRef());
        FURL Url;Url.AddOption(TEXT("game=/Script/PaxGame.PaxSectorSurvivalGameMode"));
        Url.AddOption(TEXT("SurvivalCouchPlayers=2"));Url.AddOption(TEXT("SurvivalGuestArchetype=11"));
        World->SetGameMode(Url);World->InitializeActorsForPlay(Url);
        Mode=Cast<APaxSectorSurvivalGameMode>(World->GetAuthGameMode());
        FString Error;
        if(!Mode||!Instance->CreateLocalPlayer(FPlatformUserId::CreateFromInternalId(0),Error,true))return false;
        World->BeginPlay();Viewport->LayoutPlayers();
        World->Tick(LEVELTICK_All,.001f);
        return World->GetTimeSeconds()>0.;
    }
    ~FCouchFixture()
    {
        if(World)World->EndPlay(EEndPlayReason::Quit);
        if(Instance)
        {
            if(auto* Coop=Instance->GetSubsystem<UPaxLocalCoopSubsystem>())Coop->EndSession();
            for(auto* Player:Instance->GetLocalPlayers())if(Player&&Player->PlayerController)Player->PlayerController->Destroy();
        }
        if(Viewport)Viewport->ClearTestLayer();
        if(Window&&FSlateApplication::IsInitialized())FSlateApplication::Get().UnregisterVirtualWindow(Window.ToSharedRef());
        if(Instance)Instance->Shutdown();
        if(World&&GEngine){World->DestroyWorld(false);GEngine->DestroyWorldContext(World);}
        if(Viewport){Viewport->Viewport=nullptr;Viewport->Configure(nullptr,nullptr);}
        if(GEngine)GEngine->GameViewport=PriorViewport;
        GWorld=PriorWorld;
        FNetDelegates::OnReceivedNetworkEncryptionToken=PriorToken;
        FNetDelegates::OnReceivedNetworkEncryptionAck=PriorAck;
        FNetDelegates::OnReceivedNetworkEncryptionFailure=PriorFailure;
        if(FSlateApplication::IsInitialized())
        {
            FSlateApplication::Get().ClearKeyboardFocus();
            if(PriorFocus)FSlateApplication::Get().SetKeyboardFocus(PriorFocus);
        }
        if(!ProfileFile.IsEmpty())IFileManager::Get().Delete(*ProfileFile,false,true);
    }
};


FBox RenderedShipBounds(APaxSectorSurvivalPawn& Pawn)
{
    FBox Bounds(ForceInit);
    if(auto* Ship=Pawn.FindComponentByClass<UPaxShipVisualComponent>())
        for(const auto& Part:Ship->GetMeshes())if(Part&&Part->IsVisible()&&Part->GetStaticMesh())Bounds+=Part->CalcBounds(Part->GetComponentTransform()).GetBox();
    TArray<UStaticMeshComponent*> Meshes;Pawn.GetComponents(Meshes);
    for(auto* Mesh:Meshes)if(Mesh->GetFName()==TEXT("SurvivalPlayerIdentityRing")&&Mesh->IsVisible()&&Mesh->GetStaticMesh())Bounds+=Mesh->CalcBounds(Mesh->GetComponentTransform()).GetBox();
    return Bounds;
}
FBox2D Pixels(const FBox& Bounds,const FSceneViewProjectionData& Projection)
{
    FBox2D Result(ForceInit);if(!Bounds.IsValid)return Result;
    for(int32 Corner=0;Corner<8;++Corner)
    {
        const FVector Point((Corner&1)?Bounds.Max.X:Bounds.Min.X,(Corner&2)?Bounds.Max.Y:Bounds.Min.Y,(Corner&4)?Bounds.Max.Z:Bounds.Min.Z);
        FVector2D Pixel;if(FSceneView::ProjectWorldToScreen(Point,Projection.GetConstrainedViewRect(),Projection.ComputeViewProjectionMatrix(),Pixel))Result+=Pixel;
    }
    return Result;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSurvivalSharedCameraTest,"Pax.Survival.Presentation.TwoRealLocalPlayersSharePaddedCamera",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxSurvivalSharedCameraTest::RunTest(const FString&)
{
    for(const FIntPoint Size:{FIntPoint(1920,1080),FIntPoint(1552,720)})for(int32 Steps:{40,160})
    {
        FCouchFixture F;if(!TestTrue(TEXT("Two real local players enter the owned couch arena"),F.Initialize(Size)))return false;
        auto* Coop=F.Instance->GetSubsystem<UPaxLocalCoopSubsystem>();
        auto* Host=Coop?Coop->GetSeatController(1):nullptr;auto* Guest=Coop?Coop->GetSeatController(2):nullptr;
        if(!TestTrue(TEXT("Primary and secondary local player IDs are actual distinct authority seats"),Host&&Guest&&Host->GetLocalSurvivalPlayerId()==1&&Guest->GetLocalSurvivalPlayerId()==2))return false;
        Host->PlayerTick(1.f/30.f);Guest->PlayerTick(1.f/30.f);F.Mode->StartRun(42,1);
        const auto* State=F.Mode->GetSurvivalState();if(!TestTrue(TEXT("The real two-seat mission started"),State&&State->bLocalCoop&&!State->bLobby))return false;
        for(auto* PC:{Host,Guest})
        {
            FPaxSurvivalInputPacket Input;Input.Sequence=State->FindPlayer(PC->GetLocalSurvivalPlayerId())->InputSequence+1;
            Input.MoveX=PC==Host?1.f:-1.f;Input.MoveY=Input.MoveX;
            if(!TestTrue(TEXT("Each owning controller admits its own opposite movement"),F.Mode->AdmitInput(PC,Input)))return false;
        }
        for(int32 Tick=0;Tick<Steps;++Tick)F.Mode->Tick(1.f/30.f);
        const auto* One=State->FindPlayer(1);const auto* Two=State->FindPlayer(2);
        if(!TestTrue(TEXT("Both authoritative ships remain living and connected"),One&&Two&&One->bConnected&&Two->bConnected&&!One->bDowned&&!Two->bDowned))return false;
        if(Steps==160)TestTrue(TEXT("The test really reaches opposite physical corners without a camera leash"),One->Position.X>7900.&&One->Position.Y>5900.&&Two->Position.X<-7900.&&Two->Position.Y<-5900.);
        else TestTrue(TEXT("Moderate movement is separated but has not reached the arena corners"),FVector::Dist2D(FVector(One->Position),FVector(Two->Position))>3000.&&FMath::Abs(One->Position.X)<7900.);
        auto* Primary=Cast<APaxSectorSurvivalPawn>(Host->GetPawn());auto* Secondary=Cast<APaxSectorSurvivalPawn>(Guest->GetPawn());
        if(!Primary||!Secondary)return false;
        const uint64 Hash=F.Mode->GetSimulation().StateHash();
        Secondary->Tick(.001f);Primary->Tick(.001f);F.Viewport->LayoutPlayers();Host->SetViewTarget(Primary);Host->PlayerCameraManager->UpdateCamera(.016f);
        auto* Local=Host->GetLocalPlayer();FSceneViewProjectionData Projection;
        if(!TestTrue(TEXT("Unmodified LocalPlayer computes the real shared camera projection"),Local&&Local->GetProjectionData(F.Surface.Get(),Projection)))return false;
        TestTrue(TEXT("No split-screen: only primary has the full viewport, guest camera is inactive"),F.Viewport->IsSplitscreenForceDisabled()&&Local->Origin.IsNearlyZero()&&Local->Size.Equals(FVector2D(1.,1.))&&Guest->GetLocalPlayer()->Size.IsNearlyZero()&&!Secondary->GetSurvivalCamera()->IsActive());
        TestTrue(TEXT("Manual projection and overhead pose remain enabled on the primary"),!Primary->GetSurvivalCamera()->bAutoCalculateOrthoPlanes&&!Primary->GetSurvivalCamera()->bUpdateOrthoPlanes&&Primary->GetSurvivalCamera()->GetComponentRotation().Pitch<-85.);
        for(auto* Pawn:{Primary,Secondary})
        {
            const FBox2D Ship=Pixels(RenderedShipBounds(*Pawn),Projection);
            AddInfo(FString::Printf(TEXT("%dx%d steps%d seat%d actual hull+ring pixels=%s/%s width%.2f"),Size.X,Size.Y,Steps,Pawn->GetSurvivalPlayerId(),*Ship.Min.ToString(),*Ship.Max.ToString(),Primary->GetSurvivalCamera()->OrthoWidth));
            TestTrue(TEXT("Every actual rendered ship and its team ring clears the screen edges and shared Wave HUD"),Ship.bIsValid&&Ship.Min.X>=20.&&Ship.Max.X<=Size.X-20.&&Ship.Min.Y>=Size.Y*.12+20.&&Ship.Max.Y<=Size.Y*.88-20.);
        }
        if(Steps==160)
        {
            FMinimalViewInfo View;Primary->GetSurvivalCamera()->GetCameraView(0.f,View);
            const FVector Direction=View.Rotation.Vector(),Center=View.Location-Direction*(View.Location.Z/Direction.Z);
            TestTrue(TEXT("When a shared view exceeds both physical arena axes it centers them instead of clamping against reversed limits"),FMath::Abs(Center.X)<1.&&FMath::Abs(Center.Y)<1.&&View.OrthoWidth>20000.f);
        }
        TestEqual(TEXT("Shared camera fit and presentation never mutate authority"),F.Mode->GetSimulation().StateHash(),Hash);
        // This last transition is an explicitly labelled replicated-life fixture,
        // used only to prove the camera gate. Domain entities are not rewritten.
        auto* Mutable=F.Mode->GetSurvivalState();for(auto& Player:Mutable->Players)if(Player.Id==2)Player.bDowned=true;
        Primary->Tick(.001f);
        TestEqual(TEXT("One living local pilot returns to the unchanged solo framing width"),Primary->GetSurvivalCamera()->OrthoWidth,8000.f);
        TestEqual(TEXT("Life-gate presentation leaves simulation state untouched"),F.Mode->GetSimulation().StateHash(),Hash);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSurvivalSharedCameraSmoothing,"Pax.Survival.Presentation.SharedCameraContractsSmoothlyWithoutLosingPilots",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxSurvivalSharedCameraSmoothing::RunTest(const FString&)
{
    const FIntPoint Size(1920,1080);
    const TArray<FVector> Far={FVector(8000,6000,0),FVector(-8000,-6000,0)};
    const TArray<FVector> Near={FVector(1200,500,0),FVector(-1200,-500,0)};
    const auto Wide=FPaxSurvivalSharedCamera::Fit(Far,Size,{},.016f,true);
    auto Frame=FPaxSurvivalSharedCamera::Fit(Near,Size,Wide,.016f,false);
    TestTrue(TEXT("Returning together narrows the view without a one-frame snap"),Frame.OrthoWidth<Wide.OrthoWidth&&Frame.OrthoWidth>8000.f);
    for(int32 Tick=0;Tick<180;++Tick)Frame=FPaxSurvivalSharedCamera::Fit(Near,Size,Frame,1.f/30.f,false);
    TestTrue(TEXT("Close pilots settle back to the solo width"),FMath::Abs(Frame.OrthoWidth-8000.f)<1.);
    const auto Expanded=FPaxSurvivalSharedCamera::Fit(Far,Size,Frame,.016f,false);
    TestTrue(TEXT("Outward movement immediately provides enough view to prevent a pilot disappearing"),Expanded.OrthoWidth>=Wide.OrthoWidth-.1f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSurvivalSharedCameraClip,"Pax.Survival.Presentation.SharedCameraKeepsActualShipsInsideDepthPlanes",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxSurvivalSharedCameraClip::RunTest(const FString&)
{
    FCouchFixture F;if(!TestTrue(TEXT("Actual two-local-player projection fixture"),F.Initialize(FIntPoint(1920,1080))))return false;
    auto* Coop=F.Instance->GetSubsystem<UPaxLocalCoopSubsystem>();
    auto* Host=Coop?Coop->GetSeatController(1):nullptr;auto* Guest=Coop?Coop->GetSeatController(2):nullptr;
    if(!Host||!Guest)return false;
    Host->PlayerTick(1.f/30.f);Guest->PlayerTick(1.f/30.f);F.Mode->StartRun(42,1);
    auto* State=F.Mode->GetSurvivalState();
    for(auto* PC:{Host,Guest})
    {
        FPaxSurvivalInputPacket Input;Input.Sequence=State->FindPlayer(PC->GetLocalSurvivalPlayerId())->InputSequence+1;
        Input.MoveX=PC==Host?1.f:-1.f;
        if(!TestTrue(TEXT("Actual authority moves the two ships in opposite depth directions"),F.Mode->AdmitInput(PC,Input)))return false;
    }
    for(int32 Tick=0;Tick<20;++Tick)F.Mode->Tick(1.f/30.f);
    auto* Primary=Cast<APaxSectorSurvivalPawn>(Host->GetPawn());auto* Secondary=Cast<APaxSectorSurvivalPawn>(Guest->GetPawn());
    if(!Primary||!Secondary)return false;
    Secondary->Tick(.001f);Primary->Tick(.001f);Host->SetViewTarget(Primary);
    const uint64 Hash=F.Mode->GetSimulation().StateHash();auto* Camera=Primary->GetSurvivalCamera();
    const float ProductionWidth=Camera->OrthoWidth;const bool ProductionHeight=Camera->bUseCameraHeightAsViewTarget;
    const auto InsideDepth=[&](const FSceneViewProjectionData& Projection)
    {
        bool bInside=true;
        for(auto* Pawn:{Primary,Secondary})
        {
            const FBox Bounds=RenderedShipBounds(*Pawn);if(!Bounds.IsValid)return false;
            double MinZ=1.e20,MaxZ=-1.e20;
            for(int32 Corner=0;Corner<8;++Corner)
            {
                const FVector Point((Corner&1)?Bounds.Max.X:Bounds.Min.X,(Corner&2)?Bounds.Max.Y:Bounds.Min.Y,(Corner&4)?Bounds.Max.Z:Bounds.Min.Z);
                const FVector4 Clip=Projection.ComputeViewProjectionMatrix().TransformFVector4(FVector4(Point,1.));
                if(Clip.W<=0.){bInside=false;continue;}
                const double Z=Clip.Z/Clip.W;MinZ=FMath::Min(MinZ,Z);MaxZ=FMath::Max(MaxZ,Z);
                bInside=bInside&&Z>=0.&&Z<=1.;
            }
            AddInfo(FString::Printf(TEXT("width%.0f heightCorrection%d seat%d actualWorldZ[%.2f,%.2f] clipZ[%.6f,%.6f] viewOrigin=%s"),Camera->OrthoWidth,Camera->bUseCameraHeightAsViewTarget?1:0,Pawn->GetSurvivalPlayerId(),Bounds.Min.Z,Bounds.Max.Z,MinZ,MaxZ,*Projection.ViewOrigin.ToString()));
        }
        return bInside;
    };
    TestFalse(TEXT("Production manual camera disables height-based plane recentering"),ProductionHeight);
    TestEqual(TEXT("Finite authored far plane remains bounded"),Camera->OrthoFarClipPlane,12000.f);
    for(float Width:{8000.f,10000.f,15000.f,20000.f})
    {
        Camera->OrthoWidth=Width;Camera->SetUseCameraHeightAsViewTarget(true);Host->PlayerCameraManager->UpdateCamera(.016f);
        FSceneViewProjectionData Old;
        if(!TestTrue(TEXT("Actual LocalPlayer computes controlled prior height correction"),Host->GetLocalPlayer()->GetProjectionData(F.Surface.Get(),Old)))return false;
        if(Width>=10000.f)TestFalse(TEXT("Controlled old height heuristic puts an actual ship hull outside the depth planes at shared widths"),InsideDepth(Old));
        Camera->SetUseCameraHeightAsViewTarget(ProductionHeight);Host->PlayerCameraManager->UpdateCamera(.016f);
        FSceneViewProjectionData Projection;
        if(!TestTrue(TEXT("Actual LocalPlayer computes production depth projection"),Host->GetLocalPlayer()->GetProjectionData(F.Surface.Get(),Projection)))return false;
        TestTrue(TEXT("Both actual ship hulls and elevated team rings remain inside the finite near/far planes"),InsideDepth(Projection));
    }
    Camera->OrthoWidth=ProductionWidth;Camera->SetUseCameraHeightAsViewTarget(ProductionHeight);
    TestEqual(TEXT("Depth-plane validation leaves authoritative state untouched"),F.Mode->GetSimulation().StateHash(),Hash);
    return true;
}
