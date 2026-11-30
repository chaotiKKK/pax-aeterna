#include "PaxSectorSurvivalSceneDiagnostics.h"
#include "PaxSectorSurvivalPlayerController.h"
#include "PaxSectorSurvivalPawn.h"
#include "PaxSectorSurvivalVisuals.h"
#include "PaxShipVisualComponent.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/StaticMeshComponent.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/GameViewportClient.h"
#include "Engine/LocalPlayer.h"
#include "Engine/StaticMesh.h"
#include "EngineUtils.h"
#include "SceneView.h"
#include "UnrealClient.h"

namespace
{
FString Vector(const FVector& V){return FString::Printf(TEXT("[%.4f,%.4f,%.4f]"),V.X,V.Y,V.Z);}
FString RectText(const FBox2D& B){return B.bIsValid?FString::Printf(TEXT("[%.3f,%.3f,%.3f,%.3f]"),B.Min.X,B.Min.Y,B.Max.X,B.Max.Y):TEXT("null");}
FBox2D Project(const FBox& Bounds,const FSceneViewProjectionData& Data)
{
    FBox2D Pixels(ForceInit);if(!Bounds.IsValid)return Pixels;
    for(int32 Corner=0;Corner<8;++Corner)
    {
        const FVector P((Corner&1)?Bounds.Max.X:Bounds.Min.X,(Corner&2)?Bounds.Max.Y:Bounds.Min.Y,(Corner&4)?Bounds.Max.Z:Bounds.Min.Z);
        FVector2D Pixel;if(FSceneView::ProjectWorldToScreen(P,Data.GetConstrainedViewRect(),Data.ComputeViewProjectionMatrix(),Pixel))Pixels+=Pixel;
    }
    return Pixels;
}
}
FString PaxSurvivalSceneDiagnostics(APaxSectorSurvivalPlayerController& PC,FIntPoint Size)
{
    auto* Pawn=Cast<APaxSectorSurvivalPawn>(PC.GetPawn());auto* Camera=Pawn?Pawn->GetSurvivalCamera():nullptr;
    if(!Pawn||!Camera)return TEXT("{\"available\":false}");
    FMinimalViewInfo ComponentView;Camera->GetCameraView(0.f,ComponentView);
    const FMinimalViewInfo ManagerView=PC.PlayerCameraManager?PC.PlayerCameraManager->GetCameraCacheView():ComponentView;
    FSceneViewProjectionData Data;auto* Local=PC.GetLocalPlayer();const auto* Client=PC.GetGameInstance()?PC.GetGameInstance()->GetGameViewportClient():nullptr;
    const bool bProjection=Local&&Client&&Client->Viewport&&Local->GetProjectionData(Client->Viewport,Data);
    FBox Floor(ForceInit),Hero(ForceInit),Identity(ForceInit);int32 HostileRimInstances=0;
    for(TActorIterator<APaxSectorSurvivalVisuals> It(PC.GetWorld());It;++It)
    {
        TArray<UStaticMeshComponent*> Meshes;It->GetComponents(Meshes);
        for(auto* Mesh:Meshes)
        {
            if(Mesh->GetFName()==TEXT("SurvivalArenaFloor")&&Mesh->GetStaticMesh())Floor=Mesh->CalcBounds(Mesh->GetComponentTransform()).GetBox();
            if(Mesh->GetFName()==TEXT("SurvivalHostileRims"))if(auto* Instances=Cast<UInstancedStaticMeshComponent>(Mesh))HostileRimInstances+=Instances->GetInstanceCount();
        }
    }
    if(auto* Ship=Pawn->FindComponentByClass<UPaxShipVisualComponent>())
        for(const auto& Mesh:Ship->GetMeshes())if(Mesh&&Mesh->IsVisible()&&Mesh->GetStaticMesh())Hero+=Mesh->CalcBounds(Mesh->GetComponentTransform()).GetBox();
    TArray<UStaticMeshComponent*> PlayerMeshes;Pawn->GetComponents(PlayerMeshes);
    for(auto* Mesh:PlayerMeshes)if(Mesh->GetFName()==TEXT("SurvivalPlayerIdentityRing")&&Mesh->IsVisible()&&Mesh->GetStaticMesh())Identity=Mesh->CalcBounds(Mesh->GetComponentTransform()).GetBox();
    const FBox2D FloorPixels=bProjection?Project(Floor,Data):FBox2D(ForceInit),HeroPixels=bProjection?Project(Hero,Data):FBox2D(ForceInit);
    const bool bCoverage=FloorPixels.bIsValid&&FloorPixels.Min.X<=2.&&FloorPixels.Min.Y<=2.&&FloorPixels.Max.X>=Size.X-2.&&FloorPixels.Max.Y>=Size.Y-2.;
    const FVector Forward=ComponentView.Rotation.Vector();
    const FVector ComponentCenter=FMath::Abs(Forward.Z)>.01?ComponentView.Location-Forward*(ComponentView.Location.Z/Forward.Z):FVector::ZeroVector;
    FVector ActualCenter=FVector::ZeroVector;
    if(bProjection)
    {
        FVector Origin,Direction;FSceneView::DeprojectScreenToWorld(FVector2D(Size.X*.5,Size.Y*.5),Data.GetConstrainedViewRect(),Data.ComputeViewProjectionMatrix().Inverse(),Origin,Direction);
        if(FMath::Abs(Direction.Z)>.01)ActualCenter=Origin-Direction*(Origin.Z/Direction.Z);
    }
    return FString::Printf(TEXT("{\"available\":true,\"requestFrame\":\"%llu\",\"captureFreezesWorld\":false,\"controllerLocal\":%s,\"pawnControllerLocal\":%s,\"pawnPosition\":%s,\"componentPosition\":%s,\"componentRotation\":%s,\"componentGroundCenter\":%s,\"orthoWidth\":%.3f,\"nearPlane\":%.3f,\"farPlane\":%.3f,\"autoOrthoPlanes\":%s,\"updateOrthoPlanes\":%s,\"cameraManagerPosition\":%s,\"cameraManagerRotation\":%s,\"actualLocalProjection\":%s,\"renderViewOrigin\":%s,\"renderGroundCenter\":%s,\"floorWorldMin\":%s,\"floorWorldMax\":%s,\"floorPixels\":%s,\"floorCoversViewport\":%s,\"heroPixels\":%s,\"playerIdentityPixels\":%s,\"hostileRimInstances\":%d}"),
        static_cast<unsigned long long>(GFrameCounter),PC.IsLocalController()?TEXT("true"):TEXT("false"),Pawn->GetController()&&Pawn->GetController()->IsLocalController()?TEXT("true"):TEXT("false"),
        *Vector(Pawn->GetActorLocation()),*Vector(ComponentView.Location),*Vector(FVector(ComponentView.Rotation.Pitch,ComponentView.Rotation.Yaw,ComponentView.Rotation.Roll)),*Vector(ComponentCenter),ComponentView.OrthoWidth,ComponentView.OrthoNearClipPlane,ComponentView.OrthoFarClipPlane,
        ComponentView.bAutoCalculateOrthoPlanes?TEXT("true"):TEXT("false"),ComponentView.bUpdateOrthoPlanes?TEXT("true"):TEXT("false"),*Vector(ManagerView.Location),*Vector(FVector(ManagerView.Rotation.Pitch,ManagerView.Rotation.Yaw,ManagerView.Rotation.Roll)),
        bProjection?TEXT("true"):TEXT("false"),*Vector(bProjection?Data.ViewOrigin:FVector::ZeroVector),*Vector(ActualCenter),*Vector(Floor.IsValid?Floor.Min:FVector::ZeroVector),*Vector(Floor.IsValid?Floor.Max:FVector::ZeroVector),*RectText(FloorPixels),bCoverage?TEXT("true"):TEXT("false"),*RectText(HeroPixels),*RectText(bProjection?Project(Identity,Data):FBox2D(ForceInit)),HostileRimInstances);
}
