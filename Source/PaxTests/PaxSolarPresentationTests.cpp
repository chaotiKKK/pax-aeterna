#include "Misc/AutomationTest.h"
#include "Tests/AutomationEditorCommon.h"
#include "Camera/CameraActor.h"
#include "Camera/CameraComponent.h"
#include "Camera/PlayerCameraManager.h"
#include "Components/InstancedStaticMeshComponent.h"
#include "Components/PointLightComponent.h"
#include "Engine/GameInstance.h"
#include "Engine/StaticMesh.h"
#include "Engine/World.h"
#include "GameFramework/PlayerController.h"
#include "Materials/Material.h"
#include "Materials/MaterialInstanceDynamic.h"
#include "PaxCampaignSubsystem.h"
#include "PaxGalaxyMapActor.h"
#include "PaxSystemDetail.h"
#include "UObject/Script.h"
#include "UObject/StrongObjectPtr.h"

namespace
{
UInstancedStaticMeshComponent* SolarCorona(APaxSystemDetailActor* Detail)
{
    TArray<UInstancedStaticMeshComponent*> Components;
    Detail->GetComponents(Components);
    for (auto* Component:Components) if (Component->GetFName()==TEXT("StarCorona")) return Component;
    return nullptr;
}
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxSolarPresentationTest,"Pax.Campaign.Visual.SolarPresentation",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxSolarPresentationTest::RunTest(const FString& Parameters)
{
    FEditorScriptExecutionGuard ScriptExecution;
    UWorld* World=FAutomationEditorCommonUtils::CreateNewMap(); if (!World) return false;
    UGameInstance* Instance=NewObject<UGameInstance>(GetTransientPackage());
    TStrongObjectPtr<UPaxCampaignSubsystem> Session(NewObject<UPaxCampaignSubsystem>(Instance));
    FPaxCampaignSetup Setup; Setup.Seed=42; Setup.SystemCount=8; Setup.bExpandedCatalog=true;
    if (!Session->NewCampaign(Setup)) return false;
    Session->SetAutoPauseMaskForTesting(0); Session->SetMenuPaused(false); Session->SetUserPaused(false);
    auto* Map=World->SpawnActor<APaxGalaxyMapActor>();
    Map->BuildGalaxy(Setup.Seed,Setup.SystemCount); Map->BindCampaign(Session.Get());
    auto* Stars=Map->GetStarsComponent();
    auto* Surface=Cast<UMaterialInstanceDynamic>(Stars->GetMaterial(0));
    TestTrue(TEXT("Expanded photospheres use the new solar surface master"),Surface && Surface->GetMaterial()->GetPathName().Contains(TEXT("/M_PaxSolarSurface.")));
    TestEqual(TEXT("Per-instance spectra are deterministically seeded from the campaign"),Stars->InstancingRandomSeed,Setup.Seed);
    FTransform Star; Stars->GetInstanceTransform(0,Star,false);
    const double MeshRadius=Stars->GetStaticMesh()->GetBounds().BoxExtent.GetMax();
    TestTrue(TEXT("Expanded photosphere retains its established 950cm radius"),FMath::IsNearlyEqual(Star.GetScale3D().GetMax()*MeshRadius,950.,.01));
    auto* PC=World->SpawnActor<APlayerController>();
    if (!TestNotNull(TEXT("The real camera controller is available"),PC)) return false;
    if (World->GetFirstPlayerController()!=PC) World->AddController(PC);
    if (!PC->PlayerCameraManager)
    {PC->PlayerCameraManager=World->SpawnActor<APlayerCameraManager>();PC->PlayerCameraManager->InitializeFor(PC);}
    PC->bAutoManageActiveCameraTarget=false;
    auto* FirstCamera=World->SpawnActor<ACameraActor>();
    auto* PausedCamera=World->SpawnActor<ACameraActor>();
    if (!FirstCamera || !PausedCamera) return false;
    const FVector StarPosition=Map->FindStarPositionById(1);
    FirstCamera->SetActorLocation(StarPosition+FVector(-8500.,-5500.,7000.));
    FirstCamera->SetActorRotation((StarPosition-FirstCamera->GetActorLocation()).Rotation());
    PausedCamera->SetActorLocation(StarPosition+FVector(6000.,9000.,4200.));
    PausedCamera->SetActorRotation((StarPosition-PausedCamera->GetActorLocation()).Rotation());
    PC->SetViewTarget(FirstCamera);PC->PlayerCameraManager->UpdateCamera(0.f);
    TestTrue(TEXT("The fixture uses the world's actual active camera"),World->GetFirstPlayerController()==PC && PC->GetViewTarget()==FirstCamera);
    auto* Detail=World->SpawnActor<APaxSystemDetailActor>();
    Detail->BindCampaign(Session.Get()); Detail->BuildPlanets(1,Map->FindStarPositionById(1));
    auto* Corona=SolarCorona(Detail);
    if (!TestNotNull(TEXT("The existing corona pool is present"),Corona)) return false;
    TestEqual(TEXT("The expanded corona is one soft annulus"),Corona->GetInstanceCount(),1);
    TestTrue(TEXT("Halo geometry uses the actual engine plane rather than solid beams"),Corona->GetStaticMesh() && Corona->GetStaticMesh()->GetPathName()==TEXT("/Engine/BasicShapes/Plane.Plane"));
    auto* Halo=Cast<UMaterialInstanceDynamic>(Corona->GetMaterial(0));
    TestTrue(TEXT("Expanded halo uses its own additive solar material"),Halo && Halo->GetMaterial()->GetPathName().Contains(TEXT("/M_PaxSolarHalo.")) && Halo->GetMaterial()->GetBlendMode()==BLEND_Additive && Halo->GetMaterial()->TwoSided);
    TestTrue(TEXT("The halo never affects picking or shadows"),Corona->GetCollisionEnabled()==ECollisionEnabled::NoCollision && !Corona->CastShadow);
    auto CoronaNormal=[Corona]()
    {
        FTransform Plane;
        return Corona->GetInstanceTransform(0,Plane,true) ? Plane.GetRotation().GetAxisZ() : FVector::ZeroVector;
    };
    auto FacesCamera=[&CoronaNormal](const ACameraActor* Camera)
    {return FMath::Abs(FVector::DotProduct(CoronaNormal(),Camera->GetCameraComponent()->GetForwardVector()))>.9999;};
    TestTrue(TEXT("The annulus faces the actual active view-target camera"),FacesCamera(FirstCamera));
    Session->AdvanceForTesting(1.25); Detail->RefreshAnimation(); static_cast<AActor*>(Map)->Tick(.016f);
    const float Seconds=float(Detail->GetAnimationSeconds());
    TestTrue(TEXT("The simulation actually advanced before checking solar flow"),Seconds>=1.25f);
    TestTrue(TEXT("Surface convection uses the actual simulation time"),Surface && FMath::IsNearlyEqual(Surface->K2_GetScalarParameterValue(TEXT("SimTime")),Seconds,.001f));
    TestTrue(TEXT("Halo flow uses the same simulation time"),Halo && FMath::IsNearlyEqual(Halo->K2_GetScalarParameterValue(TEXT("SimTime")),Seconds,.001f));
    Session->SetUserPaused(true); Session->AdvanceForTesting(3.); Detail->RefreshAnimation(); static_cast<AActor*>(Map)->Tick(3.f);
    TestTrue(TEXT("Paused surface and halo retain their simulation phase"),Surface && Halo &&
        FMath::IsNearlyEqual(Surface->K2_GetScalarParameterValue(TEXT("SimTime")),Seconds,.001f) &&
        FMath::IsNearlyEqual(Halo->K2_GetScalarParameterValue(TEXT("SimTime")),Seconds,.001f));
    const FVector BeforeCameraChange=CoronaNormal();
    PC->SetViewTarget(PausedCamera);PC->PlayerCameraManager->UpdateCamera(0.f);
    TestTrue(TEXT("A different real view-target camera is active while the simulation is paused"),PC->GetViewTarget()==PausedCamera &&
        FMath::Abs(FVector::DotProduct(FirstCamera->GetCameraComponent()->GetForwardVector(),PausedCamera->GetCameraComponent()->GetForwardVector()))<.9);
    Detail->RefreshAnimation();
    TestTrue(TEXT("The paused annulus follows the actual new camera before the simulation-time early return"),FacesCamera(PausedCamera));
    TestTrue(TEXT("Changing the paused camera actually changes the annulus orientation"),
        FMath::Abs(FVector::DotProduct(BeforeCameraChange,CoronaNormal()))<.9);
    TestTrue(TEXT("Camera-facing leaves the paused simulation and halo phase unchanged"),Halo &&
        FMath::IsNearlyEqual(float(Detail->GetAnimationSeconds()),Seconds,.001f) &&
        FMath::IsNearlyEqual(Halo->K2_GetScalarParameterValue(TEXT("SimTime")),Seconds,.001f));
    Detail->BuildPlanets(1,Map->FindStarPositionById(1));
    TestTrue(TEXT("Rebuilding a system reuses the corona component and exactly one halo instance"),SolarCorona(Detail)==Corona && Corona->GetInstanceCount()==1);
    TestTrue(TEXT("The rebuilt annulus still faces the actual paused camera"),FacesCamera(PausedCamera));
    TArray<UPointLightComponent*> Lights; Detail->GetComponents(Lights);
    TestEqual(TEXT("Solar presentation retains the existing single local light"),Lights.Num(),1);

    auto* LegacyMap=World->SpawnActor<APaxGalaxyMapActor>(); LegacyMap->BuildGalaxy(42,8);
    auto* LegacyMaterial=LegacyMap->GetStarsComponent()->GetMaterial(0);
    TestTrue(TEXT("Legacy map stars keep their existing material"),LegacyMaterial && LegacyMaterial->GetMaterial()->GetPathName().Contains(TEXT("/M_PaxStar.")));
    LegacyMap->GetStarsComponent()->GetInstanceTransform(0,Star,false);
    TestTrue(TEXT("Legacy photospheres retain their 350cm radius"),FMath::IsNearlyEqual(Star.GetScale3D().GetMax()*MeshRadius,350.,.01));
    auto* Legacy=World->SpawnActor<APaxSystemDetailActor>(); Legacy->BuildPlanets(1,FVector(300000,0,0));
    auto* LegacyCorona=SolarCorona(Legacy);
    TestTrue(TEXT("Legacy demo corona geometry is preserved"),LegacyCorona && LegacyCorona->GetInstanceCount()==18 && LegacyCorona->GetStaticMesh()->GetPathName()==TEXT("/Engine/BasicShapes/Cube.Cube"));
    return true;
}
