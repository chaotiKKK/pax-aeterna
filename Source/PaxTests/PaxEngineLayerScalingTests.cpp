#include "Misc/AutomationTest.h"

#include "PaxCampaignVisualsActor.h"

#if WITH_DEV_AUTOMATION_TESTS

namespace
{
using FPaxLayerExtents = APaxCampaignVisualsActor::FPaxEngineLayerExtents;

// Two ships of the same class seen at the framings the capture reports, and one at
// full throttle: the pair with equal throttle isolates the framing contribution.
constexpr double NearHullCm = 338.;
constexpr double NearFramingCm = 17281.;
constexpr double DepthFramingCm = 23273.;
constexpr double IdleWakeLevel = .1;
// The captured frame: two parked ships of the same class, one of them rendered at the
// documented 1.35 capture spread, plus one ship at full throttle.
constexpr double CaptureCameraFramingCm = 17281.;
constexpr double CaptureFramingSpread = 1.35;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxEngineLayerScalingTest,
    "Pax.Campaign.Visual.EngineLayerScaling",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)

bool FPaxEngineLayerScalingTest::RunTest(const FString& Parameters)
{
    const FPaxLayerExtents IdleNear = APaxCampaignVisualsActor::DeriveEngineLayerExtents(
        NearHullCm, NearFramingCm, 0., IdleWakeLevel);
    const FPaxLayerExtents IdleDepth = APaxCampaignVisualsActor::DeriveEngineLayerExtents(
        NearHullCm, DepthFramingCm, 0., IdleWakeLevel);
    const FPaxLayerExtents FullThrottle = APaxCampaignVisualsActor::DeriveEngineLayerExtents(
        NearHullCm, NearFramingCm, 1., .9);

    // A plume is a nozzle effect: never a kilometre, never below a fraction of the hull.
    TestTrue(TEXT("An idle plume spans between a third and a few hull lengths"),
        IdleNear.Plume.X > NearHullCm * .3 && IdleNear.Plume.X < NearHullCm * 4.);
    TestTrue(TEXT("A full-throttle plume stays inside a sane hull-length band"),
        FullThrottle.Plume.X > NearHullCm * .3 && FullThrottle.Plume.X < NearHullCm * 6.);

    // Thrust must be readable in the numbers, not just in the pixels.
    TestTrue(TEXT("Full throttle stretches the plume well beyond idle"),
        FullThrottle.Plume.X >= IdleNear.Plume.X * 1.4);
    TestTrue(TEXT("Full throttle also lengthens the wake"),
        FullThrottle.Wake.X > IdleNear.Wake.X * 1.2);

    // The wake always trails behind and is the longer layer.
    TestTrue(TEXT("The wake is always longer than the plume"), FullThrottle.Wake.X > FullThrottle.Plume.X);
    TestTrue(TEXT("The wake is always longer than the plume at idle"), IdleNear.Wake.X > IdleNear.Plume.X);
    TestTrue(TEXT("The wake sits behind the nozzle"), FullThrottle.BehindCm > 0.);
    TestTrue(TEXT("The wake offset stays a small share of the framing"),
        FullThrottle.BehindCm < NearFramingCm * .05);

    // Framing alone, with identical throttle, must move both extents clearly.
    TestTrue(TEXT("Deeper framing grows the plume by at least a fifth at equal throttle"),
        IdleDepth.Plume.X >= IdleNear.Plume.X * 1.2);
    TestTrue(TEXT("Deeper framing grows the wake by at least a fifth at equal throttle"),
        IdleDepth.Wake.X >= IdleNear.Wake.X * 1.2);

    // Base extents carry only authored volume x component scale: doubling the hull
    // must not touch them, while the derived extent does grow with the hull.
    const FPaxLayerExtents BigHull = APaxCampaignVisualsActor::DeriveEngineLayerExtents(
        NearHullCm * 2., NearFramingCm, 0., IdleWakeLevel);
    TestEqual(TEXT("Base plume extent ignores the hull length"), BigHull.PlumeBase.X, IdleNear.PlumeBase.X);
    TestEqual(TEXT("Base wake extent ignores the hull length"), BigHull.WakeBase.X, IdleNear.WakeBase.X);
    TestTrue(TEXT("Derived plume extent follows the hull length"), BigHull.Plume.X > IdleNear.Plume.X);
    TestTrue(TEXT("Derived wake extent follows the hull length"), BigHull.Wake.X > IdleNear.Wake.X);
    // The pair the capture actually reports: same hull, same idle throttle, framing
    // 17281 vs its 1.35x spread partner - both extents must move by at least a fifth.
    const FPaxLayerExtents CaptureNear = APaxCampaignVisualsActor::DeriveEngineLayerExtents(
        NearHullCm, CaptureCameraFramingCm, 0., IdleWakeLevel);
    const FPaxLayerExtents CaptureWide = APaxCampaignVisualsActor::DeriveEngineLayerExtents(
        NearHullCm, CaptureCameraFramingCm * CaptureFramingSpread, 0., IdleWakeLevel);
    TestTrue(TEXT("Capture framing pair: plume extents differ by at least a fifth"),
        CaptureWide.Plume.X >= CaptureNear.Plume.X * 1.2);
    TestTrue(TEXT("Capture framing pair: wake extents differ by at least a fifth"),
        CaptureWide.Wake.X >= CaptureNear.Wake.X * 1.2);
    TestTrue(TEXT("Capture framing pair: same idle plume stays short of the flying one"),
        APaxCampaignVisualsActor::DeriveEngineLayerExtents(343., 23273., 1., .9).Plume.X
            > CaptureWide.Plume.X * 1.2);
    return true;
}

#endif
