#include "Misc/AutomationTest.h"
#include "Tests/AutomationEditorCommon.h"
#include "PaxContextGesture.h"
#include "PaxOrbitCamera.h"
#include "Camera/CameraComponent.h"
#include "Engine/World.h"
#include <limits>

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxContextGestureTest, "Pax.Campaign.Hologram.ContextGesture",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxContextGestureTest::RunTest(const FString&)
{
    FPaxContextGesture Gesture;
    TestTrue(TEXT("A stray release does nothing"), Gesture.Release() == EPaxContextGestureResult::None);
    Gesture.Begin();
    TestTrue(TEXT("Press itself is pending, never already a rotation"), Gesture.IsActive() && !Gesture.IsOrbiting());
    TestFalse(TEXT("Small pointer jitter does not rotate"), Gesture.Move(FVector2D(2, 1)));
    TestTrue(TEXT("Short release emits exactly one context command"), Gesture.Release() == EPaxContextGestureResult::ContextClick);
    TestTrue(TEXT("Repeated release cannot repeat an order"), Gesture.Release() == EPaxContextGestureResult::None);
    Gesture.Begin(); Gesture.Move(FVector2D(4, 0));
    TestTrue(TEXT("Accumulated displacement past six pixels starts orbit"), Gesture.Move(FVector2D(3, 0)) && Gesture.IsOrbiting());
    Gesture.Move(FVector2D(-7, 0));
    TestTrue(TEXT("Returning to press position cannot turn an orbit into an attack"), Gesture.Release() == EPaxContextGestureResult::OrbitDrag);
    Gesture.Begin(true);
    TestTrue(TEXT("Alt-right is an immediate orbit gesture"), Gesture.IsOrbiting());
    TestTrue(TEXT("Alt-right without motion never sends a command"), Gesture.Release() == EPaxContextGestureResult::OrbitDrag);
    Gesture.Begin(); Gesture.Cancel();
    TestTrue(TEXT("Changing screens cancels a pending order"), Gesture.Release() == EPaxContextGestureResult::None);
    Gesture.Begin(); Gesture.Move(FVector2D(std::numeric_limits<double>::quiet_NaN(), 0));
    TestFalse(TEXT("Nonfinite input cannot contaminate a gesture"), Gesture.IsOrbiting());
    Gesture.BeginAt(FVector2D(900,400));
    TestTrue(TEXT("A real twenty-pixel drag is a rotation even when axis sensitivity is 0.07"),Gesture.MoveTo(FVector2D(920,400)));
    TestTrue(TEXT("An absolute pointer drag can never release as an attack"),Gesture.Release()==EPaxContextGestureResult::OrbitDrag);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxTouchCommandGestureTest, "Pax.Campaign.Input.TouchCommandGesture",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxTouchCommandGestureTest::RunTest(const FString&)
{
    FPaxTouchCommandGesture Gesture;
    const FVector2D Target(400, 300);
    const FVector2D DraggedTarget(430, 300);
    TestTrue(TEXT("A stray release cannot select or order"), Gesture.ReleaseAt(Target, 1.) == EPaxTouchCommandResult::None);
    Gesture.Begin(Target, 1.);
    TestTrue(TEXT("A quick tap selects"), Gesture.ReleaseAt(Target, 1.1) == EPaxTouchCommandResult::Select);
    Gesture.Begin(Target, 2.);
    TestFalse(TEXT("Small touch jitter preserves a stationary press"), Gesture.MoveTo(Target + FVector2D(2, 2)));
    TestTrue(TEXT("A stationary hold submits one command on release"), Gesture.ReleaseAt(Target, 2.6) == EPaxTouchCommandResult::Order);
    TestTrue(TEXT("A second release cannot repeat a command"), Gesture.ReleaseAt(Target, 2.7) == EPaxTouchCommandResult::None);
    Gesture.Begin(Target, 3.);
    TestTrue(TEXT("A significant move starts a drag"), Gesture.MoveTo(DraggedTarget));
    TestTrue(TEXT("A drag back to where it started cannot order"), Gesture.ReleaseAt(Target, 3.6) == EPaxTouchCommandResult::None);
    Gesture.Begin(Target, 4.);
    TestTrue(TEXT("A displaced release cancels even if UE emitted no move event"), Gesture.ReleaseAt(DraggedTarget, 4.6) == EPaxTouchCommandResult::None);
    Gesture.Begin(Target, 5.);
    Gesture.Cancel();
    TestTrue(TEXT("Pinch, HUD capture or changing screen cancels the hold"), Gesture.ReleaseAt(Target, 5.6) == EPaxTouchCommandResult::None);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxHoloCameraFlightTest, "Pax.Campaign.Hologram.CameraFlight",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxHoloCameraFlightTest::RunTest(const FString&)
{
    UWorld* World = FAutomationEditorCommonUtils::CreateNewMap(); if (!World) { return false; }
    auto* Rig = World->SpawnActor<APaxGalaxyCameraRig>(); auto* Orbit = Rig->GetOrbitComponent();
    Orbit->Focus(FVector::ZeroVector, 18000.f);
    Orbit->TransitionTo(FVector(3000, -500, 200), 12500.f, -35.f, 350.f, .6f);
    TestTrue(TEXT("Camera flight does not teleport on request"), Orbit->GetTarget().Equals(FVector::ZeroVector, .001));
    Orbit->TickComponent(.3f, LEVELTICK_All, nullptr);
    TestTrue(TEXT("Halfway flight has an intermediate target"), Orbit->GetTarget().X > 500 && Orbit->GetTarget().X < 2500);
    TestTrue(TEXT("Yaw uses the short arc across zero"), Orbit->GetYaw() > 340.f || Orbit->GetYaw() < 1.f);
    Orbit->TickComponent(.3f, LEVELTICK_All, nullptr);
    TestTrue(TEXT("Flight arrives at the requested stellar center"), Orbit->GetTarget().Equals(FVector(3000,-500,200), .01));
    TestTrue(TEXT("Reference perspective is exactly 35 degrees"), FMath::IsNearlyEqual(Orbit->GetPitch(), -35.f, .001f));
    TestTrue(TEXT("Flight preserves requested zoom"), FMath::IsNearlyEqual(Orbit->GetDistance(), 12500.f, .01f));
    TestTrue(TEXT("Real camera looks at flight target"), Rig->GetCameraComponent()->GetForwardVector().Equals(
        (Orbit->GetTarget()-Rig->GetCameraComponent()->GetComponentLocation()).GetSafeNormal(), .001));
    Orbit->TransitionTo(FVector(9000,0,0), 5000.f, -85.f, 20.f, 1.f);
    Orbit->TickComponent(.1f, LEVELTICK_All, nullptr);
    Orbit->Orbit(6.f, 2.f); const FVector Interrupted = Orbit->GetTarget(); const float Pitch=Orbit->GetPitch();
    Orbit->TickComponent(2.f, LEVELTICK_All, nullptr);
    TestTrue(TEXT("Direct drag cancels a flight rather than fighting the user"), Orbit->GetTarget().Equals(Interrupted, .001) && FMath::IsNearlyEqual(Orbit->GetPitch(), Pitch, .001f));
    Orbit->SetMinimumDistance(1500.f);
    Orbit->TransitionTo(FVector::ZeroVector, 100.f, -100.f, 0.f, .1f); Orbit->TickComponent(.1f, LEVELTICK_All, nullptr);
    TestTrue(TEXT("Smooth path respects the same near and pitch limits"), Orbit->GetDistance() >= 1500.f && Orbit->GetPitch() >= UPaxOrbitCameraComponent::MinPitch);
    Orbit->Focus(FVector::ZeroVector, 10000.f);
    Orbit->SmoothZoom(1.f);
    TestTrue(TEXT("Wheel zoom interpolates instead of snapping"), FMath::IsNearlyEqual(Orbit->GetDistance(),10000.f,.01f));
    Orbit->SmoothZoom(1.f); Orbit->TickComponent(.3f, LEVELTICK_All, nullptr);
    TestTrue(TEXT("Rapid wheel steps accumulate on the pending destination"), FMath::IsNearlyEqual(Orbit->GetDistance(),8100.f,.1f));
    return true;
}
