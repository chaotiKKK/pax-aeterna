#include "Misc/AutomationTest.h"
#include "Tests/AutomationEditorCommon.h"
#include "Engine/World.h"
#include "Camera/CameraComponent.h"
#include "PaxOrbitCamera.h"

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxCameraInspectionTest,"Pax.Campaign.Camera.CelestialInspection",
    EAutomationTestFlags::EditorContext|EAutomationTestFlags::EngineFilter)
bool FPaxCameraInspectionTest::RunTest(const FString& Parameters)
{
    UWorld* World=FAutomationEditorCommonUtils::CreateNewMap();if(!World)return false;
    auto* Rig=World->SpawnActor<APaxGalaxyCameraRig>();auto* Orbit=Rig->GetOrbitComponent();
    Orbit->SetMinimumDistance(1500.f);Orbit->Focus(FVector(15000,20000,0),300.f);
    TestEqual(TEXT("Expanded sun focus stays outside the 950cm photosphere"),Orbit->GetDistance(),1500.f);
    Orbit->Zoom(100.f);TestEqual(TEXT("Mouse-wheel zoom respects the celestial safety distance"),Orbit->GetDistance(),1500.f);
    Orbit->SetMinimumDistance(650.f);Orbit->Focus(FVector(16500,20000,120),2000.f);
    const FVector Before=Rig->GetCameraComponent()->GetComponentLocation();
    Orbit->FollowTarget(Orbit->GetTarget()+FVector(20,30,0));
    TestTrue(TEXT("Planet inspection follows orbital movement without changing zoom"),Rig->GetCameraComponent()->GetComponentLocation().Equals(Before+FVector(20,30,0),.01));
    TestEqual(TEXT("Tracking preserves inspection distance"),Orbit->GetDistance(),2000.f);
    const FVector Crossing=Orbit->GetTarget();
    Orbit->TransitionTo(Crossing+FVector(100,0,0),1600.f,-35.f,Orbit->GetYaw(),.6f);
    Orbit->FollowTarget(Crossing);
    Orbit->TickComponent(.6f,LEVELTICK_All,nullptr);
    TestTrue(TEXT("A tracked planet passing through the current camera target still replaces the old flight destination"),
        Orbit->GetTarget().Equals(Crossing,.01));
    Orbit->SetMinimumDistance(500.f);Orbit->Focus(FVector::ZeroVector,110000.f);
    TestTrue(TEXT("Galaxy overview restores its own target and scale"),Orbit->GetTarget().IsZero()&&Orbit->GetDistance()==110000.f);
    return true;
}
