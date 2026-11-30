#include "Misc/AutomationTest.h"
#include "Engine/World.h"
#include "Engine/Engine.h"
#include "Engine/GameInstance.h"
#include "Engine/NetworkDelegates.h"
#include "Engine/Player.h"
#include "Engine/StaticMesh.h"
#include "UObject/StrongObjectPtr.h"
#include "Camera/CameraComponent.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Kismet/GameplayStatics.h"
#include "SceneView.h"
#include "PaxSectorSurvivalGameMode.h"
#include "PaxSectorSurvivalGameState.h"
#include "PaxSectorSurvivalPlayerController.h"
#include "PaxSectorSurvivalWidget.h"
#include "PaxUiTheme.h"
#include "Blueprint/WidgetTree.h"
#include "Components/TextBlock.h"
#include "PaxSectorSurvivalPawn.h"
#include "PaxSectorSurvivalVisuals.h"
#include "PaxShipVisualComponent.h"
#include "PaxSurvivalShipPresentation.h"
#include "PaxSurvivalDangerFeedback.h"
#include "PaxRenderSettings.h"
#include "PaxControllerInputTestAdapters.h"
#include "Engine/LocalPlayer.h"
#include "Camera/PlayerCameraManager.h"
#include "Slate/SceneViewport.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PaxPlayerProfileSubsystem.h"
#include "Misc/Guid.h"
#include "Misc/Paths.h"
#include "Misc/ScopeExit.h"
#include "HAL/FileManager.h"
#include "UObject/GarbageCollection.h"
#include "UObject/Package.h"
#include <limits>

namespace
{
struct FSharedSurvivalWorld
{
    TStrongObjectPtr<UWorld> World;
    TStrongObjectPtr<UGameInstance> Instance;
    APaxSectorSurvivalGameMode* Mode=nullptr;
    APaxSectorSurvivalPlayerController* PC=nullptr;
    bool bEngineContext=false;
    UWorld* PriorWorld=GWorld;
    FString ProfileFile;
    FNetDelegates::FReceivedNetworkEncryptionToken PriorToken=FNetDelegates::OnReceivedNetworkEncryptionToken;
    FNetDelegates::FReceivedNetworkEncryptionAck PriorAck=FNetDelegates::OnReceivedNetworkEncryptionAck;
    FNetDelegates::FReceivedNetworkEncryptionFailure PriorFailure=FNetDelegates::OnReceivedNetworkEncryptionFailure;
    FSharedSurvivalWorld(int32 Archetype,bool bInEngineContext=false):bEngineContext(bInEngineContext)
    {
        if(bEngineContext)
        {
            // A real UWorld::Tick needs a real GameInstance-owned engine world
            // context. A bare NewObject<GameInstance> has GetWorld()==nullptr.
            Instance.Reset(NewObject<UGameInstance>(GEngine));
            Instance->InitializeStandalone(MakeUniqueObjectName(GetTransientPackage(),UWorld::StaticClass(),TEXT("PaxEdgeProjection")));
            World.Reset(Instance->GetWorld());
            ProfileFile=FPaths::ProjectSavedDir()/TEXT("Automation/EdgeProjection")/(FGuid::NewGuid().ToString(EGuidFormats::Digits)+TEXT(".profile"));
            if(auto* Profile=Instance->GetSubsystem<UPaxPlayerProfileSubsystem>())Profile->SetProfilePathForTesting(ProfileFile);
        }
        else
        {
            const auto Init=UWorld::InitializationValues().AllowAudioPlayback(false).CreatePhysicsScene(false).CreateNavigation(false).CreateAISystem(false);
            World.Reset(UWorld::CreateWorld(EWorldType::Game,false,NAME_None,nullptr,false,ERHIFeatureLevel::Num,&Init));
            Instance.Reset(NewObject<UGameInstance>());World->SetGameInstance(Instance.Get());
        }
        FURL URL;URL.AddOption(TEXT("game=/Script/PaxGame.PaxSectorSurvivalGameMode"));World->SetGameMode(URL);World->InitializeActorsForPlay(URL);
        Mode=Cast<APaxSectorSurvivalGameMode>(World->GetAuthGameMode());PC=World->SpawnActor<APaxSectorSurvivalPlayerController>();
        PC->SetPlayer(NewObject<UPlayer>(Instance.Get()));Mode->PostLogin(PC);Mode->StartRun(42,Archetype);
    }
    ~FSharedSurvivalWorld()
    {
        if(bEngineContext&&World.IsValid())World->EndPlay(EEndPlayReason::Quit);
        if(bEngineContext&&Instance.IsValid())Instance->Shutdown();
        if(World.IsValid()){World->DestroyWorld(false);if(bEngineContext&&GEngine)GEngine->DestroyWorldContext(World.Get());}
        if(bEngineContext)
        {
            GWorld=PriorWorld;FNetDelegates::OnReceivedNetworkEncryptionToken=PriorToken;FNetDelegates::OnReceivedNetworkEncryptionAck=PriorAck;FNetDelegates::OnReceivedNetworkEncryptionFailure=PriorFailure;
            if(!ProfileFile.IsEmpty())IFileManager::Get().Delete(*ProfileFile,false,true);
        }
    }
};
UInstancedStaticMeshComponent* Pool(APaxSectorSurvivalVisuals* Visuals,const TCHAR* Name)
{
    TArray<UInstancedStaticMeshComponent*> Components;Visuals->GetComponents(Components);
    for(auto* Component:Components)if(Component->GetFName()==FName(Name))return Component;return nullptr;
}
// Only the OS/render target is absent. LocalPlayer projection is NOT overridden:
// the production camera-manager POV and UE orthographic-origin updates execute.
class FSurvivalProjectionViewport final : public FSceneViewport
{
public:
    explicit FSurvivalProjectionViewport(FIntPoint InSize):FSceneViewport(TSharedPtr<SViewport>()),Size(InSize){}
    virtual FIntPoint GetSizeXY() const override{return Size;}
private:
    FIntPoint Size;
};
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSurvivalEdgeProjection,"Pax.Survival.Presentation.RealLocalPlayerProjectionCoversExtremeEdges",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxSurvivalEdgeProjection::RunTest(const FString&)
{
    if(!GEngine)return false;
    // The twelve standalone worlds destroy their contexts before returning. Collect
    // them here so their render scenes do not accumulate with subsequent fixtures.
    ON_SCOPE_EXIT { CollectGarbage(RF_NoFlags, true); };
    for(int32 Archetype:{1,11,21})for(const FIntPoint Size:{FIntPoint(1920,1080),FIntPoint(1552,720)})for(int32 Sign:{-1,1})
    {
        FSharedSurvivalWorld F(Archetype,true);
        TStrongObjectPtr<UPaxControllerTestViewportClient> Viewport(NewObject<UPaxControllerTestViewportClient>(GEngine));
        Viewport->Configure(F.World.Get(),F.Instance.Get());
        F.Instance->GetWorldContext()->GameViewport=Viewport.Get();
        TSharedPtr<FSurvivalProjectionViewport> Surface=MakeShared<FSurvivalProjectionViewport>(Size);Viewport->Viewport=Surface.Get();
        TStrongObjectPtr<ULocalPlayer> Local(NewObject<ULocalPlayer>(GEngine));Local->ViewportClient=Viewport.Get();F.PC->SetPlayer(Local.Get());
        ON_SCOPE_EXIT
        {
            Local->PlayerController = nullptr;
            Local->ViewportClient = nullptr;
            F.Instance->GetWorldContext()->GameViewport = nullptr;
            Viewport->ClearTestLayer();
            Viewport->Configure(nullptr, nullptr);
        };
        Local->Origin=FVector2D::ZeroVector;Local->Size=FVector2D(1.,1.);
        TestTrue(TEXT("Real LocalPlayer owns the full-sized viewport and controller"),Local->PlayerController==F.PC&&Local->ViewportClient==Viewport.Get()&&Surface->GetSizeXY()==Size);
        auto* Pawn=Cast<APaxSectorSurvivalPawn>(F.PC->GetPawn());if(!TestNotNull(TEXT("Actual possessed Survival pawn"),Pawn))return false;
        FPaxSurvivalInputPacket Input;Input.Sequence=1;Input.MoveX=float(Sign);Input.MoveY=float(Sign);
        if(!TestTrue(TEXT("Actual owned diagonal movement is accepted"),F.Mode->AdmitInput(F.PC,Input)))return false;
        for(int32 Tick=0;Tick<160;++Tick)F.Mode->Tick(1.f/30.f);
        const auto* Player=F.Mode->GetSurvivalState()->FindPlayer(1);
        if(!TestTrue(TEXT("Authority reached the real arena corner"),Player&&FMath::Abs(Player->Position.X)>7900.&&FMath::Abs(Player->Position.Y)>5900.))return false;
        // ULocalPlayer::GetViewPoint calls PC::GetPlayerViewPoint, which uses
        // a camera cache only after the owning world has a positive game time.
        // Ticking only GameMode leaves TimeSeconds at zero and projects the
        // Pawn origin/zero rotation instead of the real camera.
        F.World->Tick(LEVELTICK_All,.001f);
        TestTrue(TEXT("The real camera world has advanced past its uninitialised zero-time state"),F.World->GetTimeSeconds()>0.);
        Pawn->Tick(.001f);
        F.PC->SetViewTarget(Pawn);
        if(!TestNotNull(TEXT("Real PlayerCameraManager"),F.PC->PlayerCameraManager.Get()))return false;
        auto* Visuals=F.World->SpawnActor<APaxSectorSurvivalVisuals>();Visuals->DispatchBeginPlay();
        FBox Floor(ForceInit);TArray<UStaticMeshComponent*> Meshes;Visuals->GetComponents(Meshes);
        for(auto* Mesh:Meshes)if(Mesh->GetFName()==TEXT("SurvivalArenaFloor")&&Mesh->GetStaticMesh())Floor=Mesh->CalcBounds(Mesh->GetComponentTransform()).GetBox();
        if(!TestTrue(TEXT("Actual physical floor mesh bounds exist"),Floor.IsValid!=0))return false;
        FBox Backdrop(ForceInit),PlayerBounds(ForceInit);
        for(auto* Mesh:Meshes)if(Mesh->GetFName()==TEXT("SurvivalOutsideBackdrop")&&Mesh->GetStaticMesh())Backdrop=Mesh->CalcBounds(Mesh->GetComponentTransform()).GetBox();
        auto* Ship=Pawn->FindComponentByClass<UPaxShipVisualComponent>();
        if(Ship)for(const auto& Mesh:Ship->GetMeshes())if(Mesh&&Mesh->IsVisible()&&Mesh->GetStaticMesh())PlayerBounds+=Mesh->CalcBounds(Mesh->GetComponentTransform()).GetBox();
        TArray<UStaticMeshComponent*> OwnMeshes;Pawn->GetComponents(OwnMeshes);
        for(auto* Mesh:OwnMeshes)if(Mesh->GetFName()==TEXT("SurvivalPlayerIdentityRing")&&Mesh->IsVisible()&&Mesh->GetStaticMesh())PlayerBounds+=Mesh->CalcBounds(Mesh->GetComponentTransform()).GetBox();
        const auto ProjectBounds=[&](const FBox& Bounds,const FSceneViewProjectionData& Projection)
        {
            FBox2D Pixels(ForceInit);if(!Bounds.IsValid)return Pixels;
            for(int32 Corner=0;Corner<8;++Corner)
            {FVector2D Pixel;const FVector Point((Corner&1)?Bounds.Max.X:Bounds.Min.X,(Corner&2)?Bounds.Max.Y:Bounds.Min.Y,(Corner&4)?Bounds.Max.Z:Bounds.Min.Z);if(FSceneView::ProjectWorldToScreen(Point,Projection.GetConstrainedViewRect(),Projection.ComputeViewProjectionMatrix(),Pixel))Pixels+=Pixel;}
            return Pixels;
        };
        const auto CoversFloor=[&](const FSceneViewProjectionData& Projection)
        {
            FBox2D Ground(ForceInit);
            for(int32 Corner=0;Corner<8;++Corner)
            {FVector2D Pixel;const FVector Point((Corner&1)?Floor.Max.X:Floor.Min.X,(Corner&2)?Floor.Max.Y:Floor.Min.Y,(Corner&4)?Floor.Max.Z:Floor.Min.Z);if(FSceneView::ProjectWorldToScreen(Point,Projection.GetConstrainedViewRect(),Projection.ComputeViewProjectionMatrix(),Pixel))Ground+=Pixel;}
            return Ground.bIsValid&&Ground.Min.X<=2.&&Ground.Min.Y<=2.&&Ground.Max.X>=Size.X-2.&&Ground.Max.Y>=Size.Y-2.;
        };
        auto* Camera=Pawn->GetSurvivalCamera();const bool AutoPlanes=Camera->bAutoCalculateOrthoPlanes,UpdatePlanes=Camera->bUpdateOrthoPlanes,UseHeight=Camera->bUseCameraHeightAsViewTarget;
        Camera->bAutoCalculateOrthoPlanes=true;Camera->bUpdateOrthoPlanes=true;Camera->SetUseCameraHeightAsViewTarget(true);
        F.PC->PlayerCameraManager->UpdateCamera(.016f);
        FSceneViewProjectionData OldProjection;
        if(!TestTrue(TEXT("Valid production LocalPlayer projection with the controlled old flags"),Local->GetProjectionData(Surface.Get(),OldProjection)))return false;
        TestFalse(TEXT("Controlled old auto-ortho flags reproduce the real uncovered edge"),CoversFloor(OldProjection));
        Camera->bAutoCalculateOrthoPlanes=AutoPlanes;Camera->bUpdateOrthoPlanes=UpdatePlanes;Camera->SetUseCameraHeightAsViewTarget(UseHeight);
        F.PC->PlayerCameraManager->UpdateCamera(.016f);
        FSceneViewProjectionData Projection;
        if(!TestTrue(TEXT("Production LocalPlayer generated the actual orthographic projection"),Local->GetProjectionData(Surface.Get(),Projection)))return false;
        const FMatrix VP=Projection.ComputeViewProjectionMatrix();
        const FIntRect Rect=Projection.GetConstrainedViewRect();
        TestTrue(TEXT("Production disables automatic recentering for its manually framed camera"),!AutoPlanes&&!UpdatePlanes);
        const FBox2D BackdropPixels=ProjectBounds(Backdrop,Projection),ShipPixels=ProjectBounds(PlayerBounds,Projection);
        TestTrue(TEXT("Physical play floor remains the exact authoritative arena"),Floor.Min.Equals(FVector(-8192.,-6144.,-12.),.1)&&Floor.Max.Equals(FVector(8192.,6144.,-12.),.1));
        TestTrue(TEXT("Separate scenery covers the deliberate visual rim without expanding the physical floor"),BackdropPixels.bIsValid&&BackdropPixels.Min.X<=0.&&BackdropPixels.Min.Y<=0.&&BackdropPixels.Max.X>=Size.X&&BackdropPixels.Max.Y>=Size.Y);
        TestTrue(TEXT("Entire rendered hull and team ring stay inside the viewport and clear the Wave HUD"),ShipPixels.bIsValid&&ShipPixels.Min.X>=20.&&ShipPixels.Max.X<=Size.X-20.&&ShipPixels.Min.Y>=Size.Y*.12+20.&&ShipPixels.Max.Y<=Size.Y*.88-20.);
        FMinimalViewInfo Component;Camera->GetCameraView(0.f,Component);
        const FVector Forward=Component.Rotation.Vector();
        const FVector ComponentCenter=Component.Location-Forward*(Component.Location.Z/Forward.Z);
        FVector RayOrigin,RayDirection;FSceneView::DeprojectScreenToWorld(FVector2D(Size.X*.5,Size.Y*.5),Rect,VP.Inverse(),RayOrigin,RayDirection);
        const FVector RenderCenter=RayOrigin-RayDirection*(RayOrigin.Z/RayDirection.Z);
        AddInfo(FString::Printf(TEXT("%dx%d sign%d worldTime%.4f cameraCache%.4f componentCenter=%s renderCenter=%s hullPixels=%s/%s"),Size.X,Size.Y,Sign,F.World->GetTimeSeconds(),F.PC->PlayerCameraManager->GetCameraCacheTime(),*ComponentCenter.ToString(),*RenderCenter.ToString(),*ShipPixels.Min.ToString(),*ShipPixels.Max.ToString()));
        TestTrue(TEXT("Actual LocalPlayer view preserves the manually clamped camera ground center"),ComponentCenter.Equals(RenderCenter,.2));
        // The false-positive predecessor projected from CameraComponent only.
        // Also require actual player screen placement to move off center when
        // the camera clamp reaches an edge, instead of silently following him.
        FVector2D Hero;FSceneView::ProjectWorldToScreen(Pawn->GetActorLocation(),Rect,VP,Hero);
        TestTrue(TEXT("The actual view preserves the deliberate edge-camera offset"),FMath::Abs(Hero.X-Size.X*.5)>Size.X*.15);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSurvivalSharedPlayers,"Pax.Survival.Presentation.SharedRacialShipsAndCamera",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxSurvivalSharedPlayers::RunTest(const FString&)
{
    const int32 Archetypes[]={1,11,21};const int32 Hulls[]={3009,3051,3034};
    for(int32 Index=0;Index<3;++Index)
    {
        FPaxResolvedShipVisual FullLoadout;FString ResolveError;
        TestTrue(TEXT("Every racial hull supports all six canonical weapon hardpoints"),FPaxSurvivalShipPresentation::ResolvePlayer(Archetypes[Index],{1,2,3,4,5,6},FullLoadout,ResolveError));
        for(int32 Weapon=1;Weapon<=15;++Weapon)
        {
            FPaxModuleVisualRecipe Recipe;
            TestTrue(TEXT("Every arena weapon resolves to an existing racial campaign weapon module"),FPaxSurvivalShipPresentation::ResolveWeapon(Weapon,Archetypes[Index],Recipe)&&Recipe.bWeapon&&Recipe.AssetPath.StartsWith(TEXT("/Game/Pax/Ships/Modules/")));
        }
        FSharedSurvivalWorld F(Archetypes[Index]);auto* Pawn=Cast<APaxSectorSurvivalPawn>(F.PC->GetPawn());
        if(!TestNotNull(TEXT("Actual authoritative Survival pawn"),Pawn))return false;
        const uint64 Hash=F.Mode->GetSimulation().StateHash();Pawn->Tick(.001f);
        auto* Ship=Pawn->FindComponentByClass<UPaxShipVisualComponent>();
        if(!TestNotNull(TEXT("Survival reuses the actual campaign/designer ship component"),Ship))return false;
        TestEqual(TEXT("The canonical racial hull is resolved"),Ship->GetHullId(),Hulls[Index]);
        TestTrue(TEXT("Canonical core and actual starting weapon are assembled"),Ship->GetPartCount()>=3);
        FBox Bounds(ForceInit);
        for(const auto& Mesh:Ship->GetMeshes())if(Mesh&&Mesh->IsVisible()&&Mesh->GetStaticMesh())
        {
            const FString Path=Mesh->GetStaticMesh()->GetPathName();
            const bool bOptionalStarter=Mesh==Ship->GetMeshes()[0]&&Path==FPaxShipVisualCatalog::OptionalHullAssetPath(Hulls[Index]);
            const bool bOptionalWeapon=FullLoadout.Parts.ContainsByPredicate([&](const FPaxResolvedShipPart& Part)
            {
                return Part.bWeapon&&Path==FPaxShipVisualCatalog::OptionalModuleAssetPath(Part.ModuleId,FullLoadout.Style);
            });
            TestTrue(FString::Printf(TEXT("Preferred mesh comes from the shared stock roster or an exact optional hull/module: %s"),*Path),
                     Path.StartsWith(TEXT("/Game/Pax/Ships/"))||bOptionalStarter||bOptionalWeapon);
            Bounds+=Mesh->CalcBounds(Mesh->GetComponentTransform()).GetBox();
        }
        TestTrue(TEXT("The rendered assembly has a readable footprint near the real player diameter"),Bounds.IsValid&&Bounds.GetSize().GetMax()>=260.&&Bounds.GetSize().GetMax()<=305.);
        auto* Camera=Pawn->GetSurvivalCamera();FMinimalViewInfo View;Camera->GetCameraView(0.f,View);
        TestTrue(TEXT("Stable camera is almost overhead and orthographic"),View.ProjectionMode==ECameraProjectionMode::Orthographic&&View.Rotation.Pitch<=-85.&&View.OrthoWidth>=7500.f&&View.OrthoWidth<=8500.f);
        FMatrix V,P,VP;UGameplayStatics::CalculateViewProjectionMatricesFromMinimalView(View,TOptional<FMatrix>(),V,P,VP);
        FBox2D Pixels(ForceInit);
        for(int32 Corner=0;Corner<8;++Corner)
        {const FVector Point((Corner&1)?Bounds.Max.X:Bounds.Min.X,(Corner&2)?Bounds.Max.Y:Bounds.Min.Y,(Corner&4)?Bounds.Max.Z:Bounds.Min.Z);FVector2D Pixel;if(FSceneView::ProjectWorldToScreen(Point,FIntRect(0,0,1920,1080),VP,Pixel))Pixels+=Pixel;}
        TestTrue(TEXT("Actual camera and rendered component bounds project to a clear 6–8 percent hero silhouette"),Pixels.bIsValid&&Pixels.GetSize().GetMax()>=60.&&Pixels.GetSize().GetMax()<=92.);
        TestEqual(TEXT("Ship reuse and camera presentation cannot mutate the simulation"),F.Mode->GetSimulation().StateHash(),Hash);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSurvivalTelegraphVisual,"Pax.Survival.Presentation.AuthoritativeSpawnWarningBoundsAndClear",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxSurvivalTelegraphVisual::RunTest(const FString&)
{
    FSharedSurvivalWorld F(1);F.Mode->Tick(1.f/30.f);auto* State=F.Mode->GetSurvivalState();
    if(!TestTrue(TEXT("Real authority first publishes a warning before an enemy arrives"),!State->SpawnTelegraphs.IsEmpty()&&State->Enemies.IsEmpty()))return false;
    const auto Warning=State->SpawnTelegraphs[0];const uint64 Hash=F.Mode->GetSimulation().StateHash();
    auto* Visuals=F.World->SpawnActor<APaxSectorSurvivalVisuals>();Visuals->DispatchBeginPlay();Visuals->Tick(.001f);
    auto* Rings=Pool(Visuals,TEXT("SurvivalSpawnWarnings"));if(!TestNotNull(TEXT("Retained red warning ring pool"),Rings))return false;
    TestEqual(TEXT("Each authoritative warning has one complete thin ring"),Rings->GetInstanceCount(),State->SpawnTelegraphs.Num()*24);
    FVector Center=FVector::ZeroVector;
    for(int32 Index=0;Index<24&&Index<Rings->GetInstanceCount();++Index)
    {FTransform Transform;Rings->GetInstanceTransform(Index,Transform,true);Center+=Transform.GetLocation();TestTrue(TEXT("Warning segments remain on the arena floor"),FMath::Abs(Transform.GetLocation().Z-6.)<1.);}
    Center/=24.;TestTrue(TEXT("Rendered warning is centered at the real pending arrival position"),FVector::Dist2D(Center,FVector(Warning.Position))<1.);
    TestEqual(TEXT("Drawing warnings does not advance or alter the sim"),F.Mode->GetSimulation().StateHash(),Hash);
    while(State->ServerTick<Warning.ArrivalTick)F.Mode->Tick(1.f/30.f);
    TestTrue(TEXT("The same authoritative ID actually arrives after the warning"),State->Enemies.ContainsByPredicate([&](const auto& Enemy){return Enemy.Id==Warning.Id;}));
    Visuals->Tick(.001f);
    TestEqual(TEXT("Expired warnings leave no extra ring instances"),Rings->GetInstanceCount(),State->SpawnTelegraphs.Num()*24);
    // A replicated phase-only fixture checks the presentation clear gate; no
    // domain field, timer, pending spawn or authoritative entity is changed.
    const uint64 ArrivedHash=F.Mode->GetSimulation().StateHash();State->Phase=EPaxSurvivalNetPhase::Shop;Visuals->Tick(.001f);
    TestEqual(TEXT("Shop clears all arena danger rings immediately"),Rings->GetInstanceCount(),0);
    TestEqual(TEXT("The clear gate leaves authority untouched"),F.Mode->GetSimulation().StateHash(),ArrivedHash);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSurvivalSharedEnemies,"Pax.Survival.Presentation.SharedEnemyPoolAndHitFlash",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxSurvivalSharedEnemies::RunTest(const FString&)
{
    FSharedSurvivalWorld F(1);
    for(int32 Step=0;Step<120&&F.Mode->GetSurvivalState()->Enemies.IsEmpty();++Step)F.Mode->Tick(1.f/30.f);
    auto* State=F.Mode->GetSurvivalState();if(!TestTrue(TEXT("A real enemy arrived after its authoritative warning"),!State->Enemies.IsEmpty()))return false;
    const auto Enemy=State->Enemies[0];const uint64 Hash=F.Mode->GetSimulation().StateHash();
    auto* Visuals=F.World->SpawnActor<APaxSectorSurvivalVisuals>();Visuals->DispatchBeginPlay();Visuals->Tick(.001f);
    auto* Enemies=Pool(Visuals,TEXT("SurvivalEnemies1"));
    if(!TestNotNull(TEXT("Retained enemy ISM component"),Enemies)||!TestNotNull(TEXT("Canonical enemy hull mesh"),Enemies->GetStaticMesh().Get()))return false;
    TestEqual(TEXT("Scrapper uses the existing campaign fighter silhouette"),Enemies->GetStaticMesh()->GetPathName(),FString(TEXT("/Game/Pax/Ships/Styles/Industrial/SM_sh_jaeger.SM_sh_jaeger")));
    if(auto* Material=Cast<UMaterialInstanceDynamic>(Enemies->GetMaterial(0)))
    {const auto Tint=Material->K2_GetVectorParameterValue(TEXT("BaseColor"));TestTrue(TEXT("Hostile armor has a darker warm body tint instead of white armor"),Tint.R<.3f&&Tint.R>Tint.G*2.&&Tint.R>Tint.B*2.);}
    auto* Rims=Pool(Visuals,TEXT("SurvivalHostileRims"));
    if(TestNotNull(TEXT("Retained hostile team rim pool"),Rims))TestEqual(TEXT("Every living enemy has one steady hostile perimeter"),Rims->GetInstanceCount(),State->Enemies.Num()*12);
    // This presentation-only injected replicated event is deliberately labelled;
    // the spawned enemy and authority are real and are never rewritten.
    FPaxSurvivalNetEvent Hit;Hit.Sequence=MAX_uint32;Hit.ServerTick=State->ServerTick;Hit.Kind=uint8(EPaxSurvivalEventKind::Hit);Hit.PlayerId=1;Hit.EntityId=Enemy.Id;Hit.DefinitionId=1;Hit.Position=Enemy.Position;State->Events.Add(Hit);
    Visuals->Tick(.001f);auto* Flashes=Pool(Visuals,TEXT("SurvivalEnemyHitBodies1"));
    if(!TestNotNull(TEXT("Persistent full-body hit flash pool"),Flashes))return false;
    TestTrue(TEXT("Confirmed enemy damage flashes the actual hull rather than a disconnected sprite"),Flashes->GetInstanceCount()==1&&Flashes->GetStaticMesh()==Enemies->GetStaticMesh());
    FTransform BodyTransform,FlashTransform;
    if(Enemies->GetInstanceTransform(0,BodyTransform,true)&&Flashes->GetInstanceTransform(0,FlashTransform,true))
        TestTrue(TEXT("White hull flash stays on the damaged enemy"),FVector::Dist2D(BodyTransform.GetLocation(),FlashTransform.GetLocation())<1.);
    Visuals->Tick(.2f);TestEqual(TEXT("Full-body flash expires locally without a stale event replay"),Flashes->GetInstanceCount(),0);
    TestEqual(TEXT("Pooling and hit feedback cannot alter authority"),F.Mode->GetSimulation().StateHash(),Hash);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSurvivalTeamIdentity,"Pax.Survival.Presentation.CanonicalShipTeamIdentityHasArea",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxSurvivalTeamIdentity::RunTest(const FString&)
{
    for(int32 Archetype:{1,11,21})
    {
        FSharedSurvivalWorld F(Archetype);auto* Pawn=Cast<APaxSectorSurvivalPawn>(F.PC->GetPawn());Pawn->Tick(.001f);
        const uint64 Hash=F.Mode->GetSimulation().StateHash();
        UInstancedStaticMeshComponent* Identity=nullptr;TArray<UInstancedStaticMeshComponent*> Components;Pawn->GetComponents(Components);
        for(auto* Component:Components)if(Component->GetFName()==TEXT("SurvivalPlayerIdentityRing"))Identity=Component;
        if(!TestNotNull(TEXT("Stable friendly identity ring on the actual player pawn"),Identity))return false;
        TestTrue(TEXT("The friendly marker is registered, visible and has a complete perimeter"),Identity->IsRegistered()&&Identity->IsVisible()&&Identity->GetStaticMesh()&&Identity->GetInstanceCount()==24);
        FMinimalViewInfo View;Pawn->GetSurvivalCamera()->GetCameraView(0.f,View);FMatrix V,P,VP;UGameplayStatics::CalculateViewProjectionMatricesFromMinimalView(View,TOptional<FMatrix>(),V,P,VP);
        FBox2D Pixels(ForceInit);
        for(int32 Index=0;Index<Identity->GetInstanceCount();++Index)
        {
            FTransform Transform;Identity->GetInstanceTransform(Index,Transform,true);const FBox Bounds=Identity->GetStaticMesh()->GetBoundingBox().TransformBy(Transform);
            for(int32 Corner=0;Corner<8;++Corner)
            {FVector2D Pixel;const FVector Point((Corner&1)?Bounds.Max.X:Bounds.Min.X,(Corner&2)?Bounds.Max.Y:Bounds.Min.Y,(Corner&4)?Bounds.Max.Z:Bounds.Min.Z);if(FSceneView::ProjectWorldToScreen(Point,FIntRect(0,0,1920,1080),VP,Pixel))Pixels+=Pixel;}
        }
        TestTrue(TEXT("Identification has area in both screen axes, even when a canonical hull is thin"),Pixels.bIsValid&&Pixels.GetSize().X>=60.&&Pixels.GetSize().Y>=60.);
        auto* Ship=Pawn->FindComponentByClass<UPaxShipVisualComponent>();
        auto* Material=Ship&&!Ship->GetMeshes().IsEmpty()?Cast<UMaterialInstanceDynamic>(Ship->GetMeshes()[0]->GetMaterial(0)):nullptr;
        if(TestNotNull(TEXT("Player keeps a local canonical hull MID"),Material))
        {const auto Tint=Material->K2_GetVectorParameterValue(TEXT("BaseColor"));TestTrue(TEXT("Player armor has a cyan identity tint instead of white armor"),Tint.G>Tint.R*1.5&&Tint.B>Tint.R*1.5);}
        TestEqual(TEXT("Team identification cannot change the run"),F.Mode->GetSimulation().StateHash(),Hash);
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSurvivalLowHullDangerFeedback,"Pax.Survival.Presentation.LowHullDangerFeedback",EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxSurvivalLowHullDangerFeedback::RunTest(const FString&)
{
    using F=FPaxSurvivalDangerFeedback;
    const float Base=UPaxRenderSettingsLibrary::Get().Vignette;
    // Break caught: a warning that starts too late, saturates too early or
    // reports a finite value outside its documented band.
    TestEqual(TEXT("A healthy hull has no warning"),F::Severity(1.f),0.f);
    TestEqual(TEXT("The band opens exactly at the readable threshold"),F::Severity(F::WarningHullFraction),0.f);
    TestEqual(TEXT("Critical damage reaches full severity"),F::Severity(F::CriticalHullFraction),1.f);
    TestEqual(TEXT("A destroyed hull cannot exceed full severity"),F::Severity(0.f),1.f);
    TestEqual(TEXT("Non-finite hull values never produce a warning"),F::Severity(std::numeric_limits<float>::quiet_NaN()),0.f);
    const float Mid=F::Severity((F::WarningHullFraction+F::CriticalHullFraction)*.5f);
    TestTrue(TEXT("The ramp is linear through the middle of the band"),Mid>.45f&&Mid<.55f);
    TestTrue(TEXT("Severity rises as hull falls"),F::Severity(.30f)<F::Severity(.25f)&&F::Severity(.25f)<F::Severity(.18f));
    // Break caught: a pump that pops on entry, ignores reduced motion or runs
    // past the vignette range.
    TestEqual(TEXT("A healthy lens keeps the authored vignette exactly"),F::VignetteIntensity(1.f,1.7f,true,Base),Base);
    TestEqual(TEXT("The pulse rests on entry instead of popping"),F::VignetteIntensity(F::CriticalHullFraction,0.f,true,Base),Base+F::CriticalVignetteAdd);
    TestTrue(TEXT("Reduced motion keeps the steady warning without breathing"),
        FMath::IsNearlyEqual(F::VignetteIntensity(.18f,0.f,false,Base),F::VignetteIntensity(.18f,.47f,false,Base)));
    float Min=1.f,Max=0.f;
    for(int32 Index=0;Index<240;++Index)
    {const float V=F::VignetteIntensity(.10f,Index/120.f,true,Base);Min=FMath::Min(Min,V);Max=FMath::Max(Max,V);}
    TestTrue(TEXT("A critical hull breathes visibly"),Max-Min>F::PulseVignetteAdd*.8f);
    TestTrue(TEXT("The warning always stays inside the vignette range"),Min>=0.f&&Max<=1.f);
    TestTrue(TEXT("Healthy screen edges stay untinted"),F::VignetteTint(1.f).Equals(FLinearColor::Black,.001f));
    TestTrue(TEXT("Critical screen edges turn hot coral"),F::VignetteTint(0.f).Equals(FLinearColor(1.f,.18f,.12f),.001f));
    TestTrue(TEXT("The edge tint deepens as hull falls"),F::VignetteTint(.05f).R>F::VignetteTint(.30f).R);
    const FLinearColor Authored(.55f,.70f,.85f),Danger(.90f,.20f,.30f);
    TestTrue(TEXT("The HUD hull colour is untouched above the band"),F::HealthTint(Authored,.6f,Danger).Equals(Authored,.001f));
    TestTrue(TEXT("The HUD hull colour is still authored at the band edge"),F::HealthTint(Authored,F::WarningHullFraction,Danger).Equals(Authored,.001f));
    TestTrue(TEXT("The HUD hull colour reaches the danger tone at critical hull"),F::HealthTint(Authored,F::CriticalHullFraction,Danger).Equals(Danger,.001f));
    const FLinearColor MidHud=F::HealthTint(Authored,.25f,Danger);
    TestTrue(TEXT("A mid-band HUD warning is warm instead of an olive mix"),MidHud.R>.75f&&MidHud.R>MidHud.G*1.5f);
    // Break caught: the live pawn camera ignoring the curve or writing a tint
    // that does not belong to the current hull.
    FSharedSurvivalWorld World(1);
    auto* Pawn=Cast<APaxSectorSurvivalPawn>(World.PC->GetPawn());
    if(!TestNotNull(TEXT("Actual authoritative Survival pawn"),Pawn))return false;
    World.Mode->Tick(1.f/30.f);Pawn->Tick(.016f);
    const auto* Pilot=World.Mode->GetSurvivalState()->FindPlayer(1);
    if(!TestNotNull(TEXT("Live replicated pilot state"),Pilot))return false;
    // Presentation fixture only: this snapshot is restored before the authority
    // hash check, so the HUD can be exercised at a low hull without a gameplay
    // shortcut.
    auto* MutablePilot=World.Mode->GetSurvivalState()->Players.FindByPredicate(
        [](const FPaxSurvivalNetPlayer& Entry){return Entry.Id==1;});
    if(!TestNotNull(TEXT("Writable presentation snapshot for the HUD check"),MutablePilot))return false;
    auto* Camera=Pawn->GetSurvivalCamera();
    if(!TestNotNull(TEXT("Actual Survival camera"),Camera))return false;
    const float Hull=Pilot->MaxHealth>0?float(Pilot->Health)/float(Pilot->MaxHealth):0.f;
    const float Steady=F::SteadyVignetteAdd(Hull);
    TestTrue(TEXT("The live camera owns the low-hull vignette"),
        Camera->PostProcessSettings.bOverride_VignetteIntensity&&Camera->PostProcessSettings.bOverride_VignetteColor);
    if(Hull>=F::WarningHullFraction)
        TestEqual(TEXT("A healthy live camera keeps the authored vignette base exactly"),
            Camera->PostProcessSettings.VignetteIntensity,Base);
    TestTrue(TEXT("The live vignette is the authored base plus the current hull warning"),
        Camera->PostProcessSettings.VignetteIntensity>=Base+Steady-.001f
        &&Camera->PostProcessSettings.VignetteIntensity<=FMath::Min(1.f,Base+Steady+F::PulseVignetteAdd+.001f));
    TestTrue(TEXT("The live edge tint matches the current severity"),
        Camera->PostProcessSettings.VignetteColor.Equals(F::VignetteTint(Hull),.001f));
    TestTrue(TEXT("The live warning runs on a real hull"),Pilot->Health>0);

    // The HUD and the lens must read the same low-hull state. Mutating this
    // presentation snapshot deliberately does not touch the simulation.
    const int32 AuthoredHealth=Pilot->Health;
    const FLinearColor AuthoredHud=FPaxUiTheme::MetricColor(EPaxUiMetric::Health);
    MutablePilot->Health=FMath::Max(1,Pilot->MaxHealth/5);
    const float LowHull=float(MutablePilot->Health)/float(MutablePilot->MaxHealth);
    Pawn->Tick(.016f);
    TStrongObjectPtr<UPaxSectorSurvivalWidget> Hud(CreateWidget<UPaxSectorSurvivalWidget>(World.Instance.Get(),UPaxSectorSurvivalWidget::StaticClass()));
    if(TestNotNull(TEXT("Actual Survival HUD"),Hud.Get()))
    {
        Hud->InitWithController(World.PC);Hud->TakeWidget();Hud->RefreshView();
        auto* HealthText=Cast<UTextBlock>(Hud->WidgetTree->FindWidget(TEXT("SurvivalHealthValue")));
        if(TestNotNull(TEXT("HUD hull readout"),HealthText))
            TestTrue(TEXT("HUD hull text uses the same interpolated danger tone as the bar"),
                HealthText->GetColorAndOpacity().GetSpecifiedColor().Equals(
                    F::HealthTint(AuthoredHud,LowHull,FPaxUiTheme::Coral()),.001f));
    }
    TestTrue(TEXT("The live camera leaves the authored base once the HUD is in danger"),
        Camera->PostProcessSettings.VignetteIntensity>Base);
    MutablePilot->Health=AuthoredHealth;
    const uint64 Hash=World.Mode->GetSimulation().StateHash();
    Pawn->Tick(.016f);
    TestEqual(TEXT("Danger presentation cannot change authoritative simulation state"),World.Mode->GetSimulation().StateHash(),Hash);
    return true;
}
