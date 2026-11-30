#include "Misc/AutomationTest.h"

#include "PaxAudioCueTiming.h"
#include "PaxShellActionButton.h"
#include "PaxUiMotion.h"
#include "PaxUiTheme.h"
#include "Components/ComboBoxString.h"

namespace
{
    struct FMotionScope
    {
        explicit FMotionScope(float Intensity) { PaxUiMotion::SetIntensityOverrideForTesting(Intensity); }
        ~FMotionScope() { PaxUiMotion::SetIntensityOverrideForTesting(-1.f); }
    };

    bool NearlyEqual(float A, float B, float Tolerance = .0005f)
    {
        return FMath::IsNearlyEqual(A, B, Tolerance);
    }
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxUiMotionStateLadderTest, "Pax.Campaign.Visual.UiMotion.StateLadder",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxUiMotionStateLadderTest::RunTest(const FString&)
{
    const FMotionScope Motion(1.f);
    const float Normal = PaxUiMotion::StateScale(false, false, true);
    const float Hover = PaxUiMotion::StateScale(true, false, true);
    const float Pressed = PaxUiMotion::StateScale(false, true, true);
    const float Disabled = PaxUiMotion::StateScale(true, true, false);
    TestEqual(TEXT("Resting plate keeps its authored size"), Normal, 1.f);
    TestTrue(TEXT("Hover grows the plate"), Hover > Normal);
    TestTrue(TEXT("Press sinks below rest"), Pressed < Normal);
    TestTrue(TEXT("Hover and press are visibly different states"), Hover - Pressed > .02f);
    TestEqual(TEXT("Disabled never animates"), Disabled, 1.f);

    TestEqual(TEXT("Resting plate sits flat"), PaxUiMotion::StateLift(false, false, true), 0.f);
    TestTrue(TEXT("Hover lifts toward the player"), PaxUiMotion::StateLift(true, false, true) < 0.f);
    TestTrue(TEXT("Press pushes away"), PaxUiMotion::StateLift(false, true, true) > 0.f);
    TestEqual(TEXT("Disabled lift is neutral"), PaxUiMotion::StateLift(true, true, false), 0.f);

    // A half-finished hover blend sits between rest and the full hover pose.
    const float MidScale = PaxUiMotion::StateScale(true, false, true, .5f);
    TestTrue(TEXT("Hover blend is eased in, not a hard swap"), MidScale > Normal && MidScale < Hover);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxUiMotionSharedTimingTest, "Pax.Campaign.Visual.UiMotion.SharedTiming",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxUiMotionSharedTimingTest::RunTest(const FString&)
{
    TestTrue(TEXT("Hover duration is authored once"), NearlyEqual(PaxUiMotion::DurationSeconds(EPaxMotion::Hover), .12f));
    TestTrue(TEXT("Order motion kinds repeat the cue table, not a literal"),
        NearlyEqual(PaxUiMotion::DurationSeconds(EPaxMotion::OrderAccepted), PaxAudioCueTiming::OrderAcceptedSeconds())
        && NearlyEqual(PaxUiMotion::DurationSeconds(EPaxMotion::OrderRejected), PaxAudioCueTiming::OrderRejectedSeconds()));
    TestTrue(TEXT("Press duration is authored once"), NearlyEqual(PaxUiMotion::DurationSeconds(EPaxMotion::Press), .09f));
    TestTrue(TEXT("Panel transition duration"), NearlyEqual(PaxUiMotion::DurationSeconds(EPaxMotion::Panel), .18f));
    TestTrue(TEXT("Tab transition duration"), NearlyEqual(PaxUiMotion::DurationSeconds(EPaxMotion::Tab), .14f));
    TestTrue(TEXT("Modal transition duration"), NearlyEqual(PaxUiMotion::DurationSeconds(EPaxMotion::Modal), .18f));
    for (uint8 Index = 0; Index < static_cast<uint8>(EPaxMotion::Count); ++Index)
    {
        TestTrue(TEXT("Every motion kind has a positive duration"),
            PaxUiMotion::DurationSeconds(static_cast<EPaxMotion>(Index)) > 0.f);
    }

    TestEqual(TEXT("Shared curve starts at zero"), PaxUiMotion::Ease(0.f), 0.f);
    TestEqual(TEXT("Shared curve ends at one"), PaxUiMotion::Ease(1.f), 1.f);
    const float Quarter = PaxUiMotion::Ease(.25f);
    const float Half = PaxUiMotion::Ease(.5f);
    const float ThreeQuarter = PaxUiMotion::Ease(.75f);
    TestTrue(TEXT("Shared curve is monotonic"), Quarter < Half && Half < ThreeQuarter);
    TestTrue(TEXT("Shared curve is ease-out"), Half > .5f);

    for (const EPaxMotion Kind : {EPaxMotion::Panel, EPaxMotion::Tab, EPaxMotion::Modal})
    {
        const float From = PaxUiMotion::TransitionFromOpacity(Kind);
        TestTrue(TEXT("Transition starts translucent"), From > 0.f && From < 1.f);
        TestEqual(TEXT("Blend starts at rest"), PaxUiMotion::Blend(Kind, 0.f), 0.f);
        TestEqual(TEXT("Blend settles exactly at the authored duration"),
            PaxUiMotion::Blend(Kind, PaxUiMotion::DurationSeconds(Kind)), 1.f);
    }
    TestTrue(TEXT("Modal enters further back than a panel"),
        PaxUiMotion::TransitionFromOpacity(EPaxMotion::Modal) < PaxUiMotion::TransitionFromOpacity(EPaxMotion::Panel));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxUiMotionOrderFlashTest, "Pax.Campaign.Visual.UiMotion.OrderFlashMatchesCue",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxUiMotionOrderFlashTest::RunTest(const FString&)
{
    const FMotionScope Motion(1.f);
    // Sight reads the cue table, so these assertions pin the flash to the sound itself
    // rather than to a second copy of the number that could drift from it.
    const float AcceptedCue = PaxAudioCueTiming::OrderAcceptedSeconds();
    const float RejectedCue = PaxAudioCueTiming::OrderRejectedSeconds();
    TestTrue(TEXT("Accepted flash lasts exactly its cue"),
        NearlyEqual(PaxUiMotion::OrderFlashSeconds(true), AcceptedCue));
    TestTrue(TEXT("Rejected flash lasts exactly its cue"),
        NearlyEqual(PaxUiMotion::OrderFlashSeconds(false), RejectedCue));
    TestTrue(TEXT("Both result cues are long enough to be seen"),
        AcceptedCue > .05f && RejectedCue > .05f);
    TestTrue(TEXT("The two outcomes do not share one length"), !NearlyEqual(AcceptedCue, RejectedCue));

        TestEqual(TEXT("Flash is at full strength on the result frame"), PaxUiMotion::OrderFlashAlpha(true, 0.f), 1.f);
    TestTrue(TEXT("Flash is still visible mid-cue"), PaxUiMotion::OrderFlashAlpha(true, AcceptedCue * .5f) > 0.f);
    TestEqual(TEXT("Flash ends exactly with the cue"), PaxUiMotion::OrderFlashAlpha(true, AcceptedCue), 0.f);
    TestTrue(TEXT("The reject sting is already running on the result frame"),
        PaxUiMotion::OrderFlashAlpha(false, 0.f) >= .99f);
    TestEqual(TEXT("The reject flash ends exactly with its own cue"),
        PaxUiMotion::OrderFlashAlpha(false, RejectedCue), 0.f);

    // Nothing parks off-origin or scaled: a line that is about to close stays neutral.
    TestEqual(TEXT("Scale returns to rest when the cue ends"),
        PaxUiMotion::OrderFlashScale(true, PaxUiMotion::OrderFlashSeconds(true)), 1.f);
    TestTrue(TEXT("The line is back on its origin when the cue ends"),
        PaxUiMotion::OrderFlashOffset(false, PaxUiMotion::OrderFlashSeconds(false)).IsNearlyZero());

    const FLinearColor Accepted = PaxUiMotion::OrderFlashTint(true, 1.f);
    const FLinearColor Rejected = PaxUiMotion::OrderFlashTint(false, 1.f);
    TestTrue(TEXT("Acceptance reads green"), Accepted.G > Accepted.R);
    TestTrue(TEXT("Rejection reads red"), Rejected.R > Rejected.G && Rejected.R > Rejected.B);
    TestTrue(TEXT("Rejection burns hotter and less blue than acceptance"),
        Rejected.R > Accepted.R && Rejected.B < Accepted.B);
    TestTrue(TEXT("The two outcomes are not the same colour"), !Accepted.Equals(Rejected, .01f));
    TestTrue(TEXT("Flash pulses outward"), PaxUiMotion::OrderFlashScale(true, 0.f) > 1.f);
    return true;
}

/**
 * The two order outcomes must be told apart without reading the text: acceptance is one
 * confident pulse that grows and lifts, rejection is a double sting that flickers,
 * recoils and shakes. The assertions are relative on purpose, so they keep holding when
 * the cue lengths in the audio table change.
 */
IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxUiMotionOrderFlashOutcomeTest, "Pax.Campaign.Visual.UiMotion.OrderFlashOutcomes",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxUiMotionOrderFlashOutcomeTest::RunTest(const FString&)
{
    const FMotionScope Motion(1.f);
    const float AcceptCue = PaxAudioCueTiming::OrderAcceptedSeconds();
    const float RejectCue = PaxAudioCueTiming::OrderRejectedSeconds();
    constexpr int32 Samples = 32;
    float AcceptBank = 0.f, RejectBank = 0.f;
    float PeakAcceptScale = 1.f, LowestRejectScale = 1.f;
    float PeakAcceptLift = 0.f, PeakRejectShake = 0.f;
    int32 AcceptRises = 0, RejectRises = 0;
    float PreviousAccept = 1.f, PreviousReject = 1.f;
    for (int32 Index = 0; Index < Samples; ++Index)
    {
        const float Step = (Index + .5f) / static_cast<float>(Samples);
        const float AgeAccept = AcceptCue * Step;
        const float AgeReject = RejectCue * Step;
        const float AcceptAlpha = PaxUiMotion::OrderFlashAlpha(true, AgeAccept);
        const float RejectAlpha = PaxUiMotion::OrderFlashAlpha(false, AgeReject);
        AcceptBank += AcceptAlpha;
        RejectBank += RejectAlpha;
        if (AcceptAlpha > PreviousAccept + .01f) { ++AcceptRises; }
        if (RejectAlpha > PreviousReject + .01f) { ++RejectRises; }
        PreviousAccept = AcceptAlpha;
        PreviousReject = RejectAlpha;
        PeakAcceptScale = FMath::Max(PeakAcceptScale, PaxUiMotion::OrderFlashScale(true, AgeAccept));
        LowestRejectScale = FMath::Min(LowestRejectScale, PaxUiMotion::OrderFlashScale(false, AgeReject));
        PeakAcceptLift = FMath::Min(PeakAcceptLift, PaxUiMotion::OrderFlashOffset(true, AgeAccept).Y);
        PeakRejectShake = FMath::Max(PeakRejectShake, FMath::Abs(PaxUiMotion::OrderFlashOffset(false, AgeReject).X));
    }

    TestEqual(TEXT("Acceptance never stutters back on"), AcceptRises, 0);
    TestTrue(TEXT("Rejection stings more than once inside its cue"), RejectRises >= 1);
    TestTrue(TEXT("Acceptance puts out more light than rejection"), AcceptBank > RejectBank * 1.4f);
    TestTrue(TEXT("Acceptance grows outward"), PeakAcceptScale > 1.02f);
    TestTrue(TEXT("Rejection recoils inward"), LowestRejectScale < .99f);
    TestTrue(TEXT("The two silhouettes are clearly apart"), PeakAcceptScale - LowestRejectScale > .05f);
    TestTrue(TEXT("Acceptance settles toward the player"), PeakAcceptLift < -1.f);
    TestTrue(TEXT("Rejection shakes sideways"), PeakRejectShake > 2.f);
    // Feedback may sting, but it may never throw the line out of the footer.
    TestTrue(TEXT("The shake stays inside a readable envelope"), PeakRejectShake <= 8.f);
    TestTrue(TEXT("The lift stays a settle, not a hop"), PeakAcceptLift >= -3.f);
    for (const float Share : {.1f, .35f, .6f, .85f})
    {
        TestTrue(TEXT("Rejection shakes horizontally only"),
            FMath::IsNearlyZero(PaxUiMotion::OrderFlashOffset(false, RejectCue * Share).Y));
        TestTrue(TEXT("Acceptance lifts vertically only"),
            FMath::IsNearlyZero(PaxUiMotion::OrderFlashOffset(true, AcceptCue * Share).X));
    }
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxUiMotionReducedTest, "Pax.Campaign.Visual.UiMotion.ReducedMotion",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxUiMotionReducedTest::RunTest(const FString&)
{
    const FMotionScope Motion(0.f);
    TestFalse(TEXT("Reduced motion disables the layer"), PaxUiMotion::MotionEnabled());
    TestEqual(TEXT("No scale without motion"), PaxUiMotion::StateScale(true, false, true), 1.f);
    TestEqual(TEXT("No sink without motion"), PaxUiMotion::StateScale(false, true, true), 1.f);
    TestEqual(TEXT("No lift without motion"), PaxUiMotion::StateLift(true, false, true), 0.f);
    TestEqual(TEXT("Surfaces appear instantly"), PaxUiMotion::Blend(EPaxMotion::Panel, 0.f), 1.f);
    TestEqual(TEXT("No flash pulse without motion"), PaxUiMotion::OrderFlashScale(true, 0.f), 1.f);
    TestEqual(TEXT("No recoil without motion"), PaxUiMotion::OrderFlashScale(false, 0.f), 1.f);
    TestTrue(TEXT("No shake without motion"),
        PaxUiMotion::OrderFlashOffset(false, PaxAudioCueTiming::OrderRejectedSeconds() * .25f).IsNearlyZero());
    TestTrue(TEXT("No lift without motion"),
        PaxUiMotion::OrderFlashOffset(true, PaxAudioCueTiming::OrderAcceptedSeconds() * .5f).IsNearlyZero());
    // The result must still be readable for the cue length: feedback survives the switch.
    TestTrue(TEXT("Flash still runs for its cue"), PaxUiMotion::OrderFlashAlpha(false, 0.f) > 0.f);
    TestTrue(TEXT("The reject sting is still felt with motion off"),
        PaxUiMotion::OrderFlashAlpha(false, PaxAudioCueTiming::OrderRejectedSeconds() * .57f) > .5f);
    TestTrue(TEXT("Colour alone still separates the outcomes"),
        !PaxUiMotion::OrderFlashTint(true, 1.f).Equals(PaxUiMotion::OrderFlashTint(false, 1.f), .01f));
    TestEqual(TEXT("Flash still ends with its cue"),
        PaxUiMotion::OrderFlashAlpha(false, PaxAudioCueTiming::OrderRejectedSeconds()), 0.f);
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxUiMotionButtonStyleTest, "Pax.Campaign.Visual.UiMotion.ButtonStates",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxUiMotionButtonStyleTest::RunTest(const FString&)
{
    UPaxShellActionButton* Button = NewObject<UPaxShellActionButton>();
    if (!TestNotNull(TEXT("Button object"), Button)) { return false; }
    Button->InitializeAction(TEXT("Ready"), 1);
    FPaxUiTheme::ApplyButton(Button, EPaxUiTone::Navigation, false);
    const FButtonStyle Resting = Button->GetStyle();
    const FLinearColor NormalFill = Resting.Normal.TintColor.GetSpecifiedColor();
    const FLinearColor HoverFill = Resting.Hovered.TintColor.GetSpecifiedColor();
    const FLinearColor PressedFill = Resting.Pressed.TintColor.GetSpecifiedColor();
    const FLinearColor DisabledFill = Resting.Disabled.TintColor.GetSpecifiedColor();
    TestTrue(TEXT("Hover fill differs from rest"), !NormalFill.Equals(HoverFill, .002f));
    TestTrue(TEXT("Pressed fill differs from hover"), !PressedFill.Equals(HoverFill, .002f));
    TestTrue(TEXT("Disabled fill differs from rest"), !DisabledFill.Equals(NormalFill, .002f));
    TestTrue(TEXT("Hover rim is brighter than rest"),
        Resting.Hovered.OutlineSettings.Color.GetSpecifiedColor().A
        > Resting.Normal.OutlineSettings.Color.GetSpecifiedColor().A);
    TestTrue(TEXT("Disabled drops the rim weight"), Resting.Disabled.OutlineSettings.Width <= 1.f);

    FPaxUiTheme::ApplyButton(Button, EPaxUiTone::Navigation, true);
    const FButtonStyle Selected = Button->GetStyle();
    TestTrue(TEXT("Selection is marked on the widget"), Button->IsSelectionMarked());
    TestTrue(TEXT("Selected outline is fully opaque"),
        Selected.Normal.OutlineSettings.Color.GetSpecifiedColor().A
        > Resting.Normal.OutlineSettings.Color.GetSpecifiedColor().A);
    TestTrue(TEXT("Selected outline is heavier"), Selected.Normal.OutlineSettings.Width > Resting.Normal.OutlineSettings.Width);
    TestTrue(TEXT("Selected face differs from resting face"),
        !Selected.Normal.TintColor.GetSpecifiedColor().Equals(NormalFill, .002f));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxUiMotionChoiceTest, "Pax.Campaign.Visual.UiMotion.ChoiceStates",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxUiMotionChoiceTest::RunTest(const FString&)
{
    UComboBoxString* Choice = NewObject<UComboBoxString>();
    if (!TestNotNull(TEXT("Choice object"), Choice)) { return false; }
    FPaxUiTheme::ApplyChoice(Choice);
    const FTableRowStyle Row = Choice->GetItemStyle();
    TestTrue(TEXT("Selected row differs from inactive row"),
        !Row.ActiveBrush.TintColor.GetSpecifiedColor().Equals(
            Row.InactiveBrush.TintColor.GetSpecifiedColor(), .002f));
    TestTrue(TEXT("Hovered row has a heavier rim than the resting row"),
        Row.ActiveHoveredBrush.OutlineSettings.Width > Row.ActiveBrush.OutlineSettings.Width);
    TestTrue(TEXT("Selected text is the accent colour"),
        !Row.SelectedTextColor.GetSpecifiedColor().Equals(
            Row.TextColor.GetSpecifiedColor(), .002f));
    // The combo button itself carries the same four states as every other button.
    const FButtonStyle ComboButton = Choice->GetWidgetStyle().ComboButtonStyle.ButtonStyle;
    TestTrue(TEXT("Combo button has a distinct hover state"),
        !ComboButton.Normal.TintColor.GetSpecifiedColor().Equals(
            ComboButton.Hovered.TintColor.GetSpecifiedColor(), .002f));
    return true;
}

IMPLEMENT_SIMPLE_AUTOMATION_TEST(FPaxUiMotionTransitionTest, "Pax.Campaign.Visual.UiMotion.TransitionCurve",
    EAutomationTestFlags::EditorContext | EAutomationTestFlags::EngineFilter)
bool FPaxUiMotionTransitionTest::RunTest(const FString&)
{
    const FMotionScope Motion(1.f);
    for (const EPaxMotion Kind : {EPaxMotion::Panel, EPaxMotion::Tab, EPaxMotion::Modal})
    {
        const float From = PaxUiMotion::TransitionFromOpacity(Kind);
        const float Duration = PaxUiMotion::DurationSeconds(Kind);
        float Previous = From;
        for (int32 Step = 1; Step <= 12; ++Step)
        {
            const float Age = Duration * static_cast<float>(Step) / 12.f;
            const float Opacity = FMath::Lerp(From, 1.f, PaxUiMotion::Blend(Kind, Age));
            TestTrue(TEXT("Surface opacity never moves backwards"), Opacity >= Previous - .0001f);
            TestTrue(TEXT("Surface is fully opaque at the end of its own duration"), Opacity <= 1.f + .0001f);
            Previous = Opacity;
        }
        TestEqual(TEXT("Transition settles opaque"),
            FMath::Lerp(From, 1.f, PaxUiMotion::Blend(Kind, Duration)), 1.f);
    }
    return true;
}
